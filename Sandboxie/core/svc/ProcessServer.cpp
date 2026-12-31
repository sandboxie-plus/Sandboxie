/*
 * Copyright 2004-2020 Sandboxie Holdings, LLC 
 * Copyright 2020-2023 David Xanatos, xanasoft.com
 *
 * This program is free software: you can redistribute it and/or modify
 *   it under the terms of the GNU General Public License as published by
 *   the Free Software Foundation, either version 3 of the License, or
 *   (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *   GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *   along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

//---------------------------------------------------------------------------
// Process Server -- using PipeServer
//---------------------------------------------------------------------------

#include "stdafx.h"

#include <wtsapi32.h>
#include <userenv.h>
#include "ProcessServer.h"
#include "Processwire.h"
#include "DriverAssist.h"
#include "GuiServer.h"
#include "GuiWire.h"
#include "FileServer.h"
#include "misc.h"
#include "common/defines.h"
#include "common/my_version.h"
#include "core/dll/sbiedll.h"
#include "core/drv/api_defs.h"
#include <sddl.h>
#include "sbieiniserver.h"
#include "common/program_control_rule.h"
#include "common/program_control_runtime.h"
#include "RuntimeRuleHelpers.h"

#define SECONDS(n64)            (((LONGLONG)n64) * 10000000L)
#define MINUTES(n64)            (SECONDS(n64) * 60)

extern "C"
{

WINBASEAPI BOOL WINAPI QueryFullProcessImageNameW(HANDLE hProcess, DWORD dwFlags, LPWSTR lpExeName, PDWORD lpdwSize);

NTSYSCALLAPI NTSTATUS NTAPI NtGetNextThread(HANDLE ProcessHandle, HANDLE ThreadHandle, ACCESS_MASK DesiredAccess, ULONG HandleAttributes, ULONG Flags, PHANDLE NewThreadHandle);

NTSYSCALLAPI NTSTATUS NTAPI NtSuspendProcess(_In_ HANDLE ProcessHandle);
NTSYSCALLAPI NTSTATUS NTAPI NtResumeProcess(_In_ HANDLE ProcessHandle);
}

static BOOLEAN ProcessServer_UseRuleExtensions(const WCHAR* boxname)
{
    return SbieApi_QueryConfBool(boxname, L"UseForceBreakoutRuleExtensions", FALSE) ? TRUE : FALSE;
}

static BOOLEAN ProcessServer_AreBreakoutRulesEnabled(const WCHAR* boxname)
{
    return SbieApi_QueryConfBool(boxname, L"DisableBreakoutRules", FALSE) ? FALSE : TRUE;
}

static BOOLEAN ProcessServer_AreForceRulesEnabled(const WCHAR* boxname)
{
    return SbieApi_QueryConfBool(boxname, L"DisableForceRules", FALSE) ? FALSE : TRUE;
}

static BOOLEAN ProcessServer_UseRuleExtensionsForCandidate(
    BOOLEAN source_use_rule_extensions,
    const WCHAR* boxname)
{
    if (!source_use_rule_extensions)
        return FALSE;

    return ProcessServer_UseRuleExtensions(boxname);
}

static int ProcessServer_BreakoutMatchImage(const WCHAR* pattern, const WCHAR* imageName, void* context)
{
    return SbieDll_MatchImage(pattern, imageName, (const WCHAR*)context) ? 1 : 0;
}

static void ProcessServer_AdjustBreakoutFolderRule(WCHAR* value, void* context)
{
    ProgramControl_TrimTrailingBackslashes(value);
    if (*value != L'*')
        SbieDll_TranslateNtToDosPath(value);
}

static void ProcessServer_AdjustBreakoutDocumentRule(WCHAR* value, void* context)
{
    (void)context;
    if (value && *value != L'*')
        SbieDll_TranslateNtToDosPath(value);
}

static void ProcessServer_RuntimeCopyMatch(
    const SBIE_RT_MATCH* match,
    BOOLEAN* outHasTarget,
    WCHAR* outTarget,
    size_t outTargetCch,
    BOOLEAN* outHasPriority,
    LONG* outPriority)
{
    const WCHAR* targetBox = NULL;
    if (outHasTarget)
        *outHasTarget = FALSE;
    if (outTarget && outTargetCch)
        outTarget[0] = L'\0';
    if (outHasPriority)
        *outHasPriority = FALSE;
    if (outPriority)
        *outPriority = -1;

    if (!match || !match->matched)
        return;

    if (ProgramControl_RuntimeGetApplicableTargetBox(match, &targetBox)) {
        if (outHasTarget)
            *outHasTarget = TRUE;
        if (outTarget && outTargetCch)
            wcscpy_s(outTarget, outTargetCch, targetBox);
    }

    if (outHasPriority)
        *outHasPriority = match->has_priority ? TRUE : FALSE;
    if (outPriority)
        *outPriority = match->has_priority ? (LONG)match->priority : -1;
}

static bool ProcessServer_GetBreakoutProcessMatch(
    const WCHAR* boxname, const WCHAR* imageName, const WCHAR* appPath, ULONG appPathLen,
    WCHAR* outTarget, size_t outTargetCch,
    BOOLEAN* outHasTarget,
    BOOLEAN* outHasPriority, LONG* outPriority,
    BOOLEAN* evaluationFailed, BOOLEAN* disabledTarget = NULL)
{
    const BOOLEAN use_rule_extensions = ProcessServer_UseRuleExtensions(boxname);
    POOL* pool;
    SBIE_RT_RULESET ruleset;
    SBIE_RT_MATCH force_process_match;
    SBIE_RT_MATCH force_children_match;
    SBIE_RT_MATCH breakout_process_match;

    ProcessServer_RuntimeCopyMatch(NULL, outHasTarget, outTarget, outTargetCch, outHasPriority, outPriority);

    if (!boxname || !*boxname || !imageName || !*imageName || !appPath || !appPathLen)
        return false;

    pool = Pool_Create();
    if (!pool) {
        *evaluationFailed = TRUE;
        return false;
    }

    ProgramControl_RuntimeInitRuleset(&ruleset, pool);
    ProgramControl_RuntimeInitMatch(&force_process_match);
    ProgramControl_RuntimeInitMatch(&force_children_match);
    ProgramControl_RuntimeInitMatch(&breakout_process_match);

    if (!SbieSvc_LoadRuntimeRulesetForSetting(
            boxname,
            L"BreakoutProcess",
            use_rule_extensions ? 1 : 0,
            NULL,
            NULL,
            &ruleset)) {
        *evaluationFailed = TRUE;
        ProgramControl_RuntimeFreeRuleset(&ruleset);
        Pool_Delete(pool);
        return false;
    }

    BOOLEAN matched =
        ProgramControl_RuntimeMatchProcess(
            &ruleset,
            imageName,
            appPath,
            ProcessServer_BreakoutMatchImage,
            (void*)boxname,
            &force_process_match,
            &force_children_match,
            &breakout_process_match) ? TRUE : FALSE;
    if (disabledTarget && breakout_process_match.disabled_target_matched)
        *disabledTarget = TRUE;
    if (breakout_process_match.evaluation_failed) {
        *evaluationFailed = TRUE;
        ProgramControl_RuntimeFreeRuleset(&ruleset);
        Pool_Delete(pool);
        return false;
    }

    ProcessServer_RuntimeCopyMatch(&breakout_process_match, outHasTarget, outTarget, outTargetCch, outHasPriority, outPriority);
    ProgramControl_RuntimeFreeRuleset(&ruleset);
    Pool_Delete(pool);

    return matched ? true : false;
}

static bool ProcessServer_GetBreakoutFolderTarget(
    const WCHAR* boxname, const WCHAR* imageName, const WCHAR* appPath, ULONG appDirLen,
    HANDLE sourceProcessId, BOOLEAN* hostPathKnown, BOOLEAN* hostPathResult,
    WCHAR* outTarget, size_t outTargetCch,
    BOOLEAN* outHasPriority, LONG* outPriority,
    BOOLEAN* evaluationFailed, BOOLEAN* disabledTarget = NULL)
{
    const BOOLEAN use_rule_extensions = ProcessServer_UseRuleExtensions(boxname);
    POOL* pool;
    SBIE_RT_RULESET ruleset;
    SBIE_RT_MATCH breakout_folder_match;
    BOOLEAN hasTarget = FALSE;

    if (outTarget && outTargetCch)
        outTarget[0] = L'\0';
    if (outHasPriority)
        *outHasPriority = FALSE;
    if (outPriority)
        *outPriority = -1;

    if (!boxname || !*boxname || !imageName || !*imageName || !appPath || !appDirLen)
        return false;

    pool = Pool_Create();
    if (!pool) {
        *evaluationFailed = TRUE;
        return false;
    }

    ProgramControl_RuntimeInitRuleset(&ruleset, pool);
    ProgramControl_RuntimeInitMatch(&breakout_folder_match);

    if (!SbieSvc_LoadRuntimeRulesetForSetting(
            boxname,
            L"BreakoutFolder",
            use_rule_extensions ? 1 : 0,
            ProcessServer_AdjustBreakoutFolderRule,
            NULL,
            &ruleset)) {
        *evaluationFailed = TRUE;
        ProgramControl_RuntimeFreeRuleset(&ruleset);
        Pool_Delete(pool);
        return false;
    }

    BOOLEAN matched =
        SbieSvc_MatchBreakoutFolderRules(
            &ruleset,
            imageName,
            ProcessServer_BreakoutMatchImage,
            (void*)boxname,
            appPath,
            appDirLen,
            use_rule_extensions,
            sourceProcessId,
            hostPathKnown,
            hostPathResult,
            &breakout_folder_match);
    if (disabledTarget && breakout_folder_match.disabled_target_matched)
        *disabledTarget = TRUE;
    if (breakout_folder_match.evaluation_failed) {
        *evaluationFailed = TRUE;
        ProgramControl_RuntimeFreeRuleset(&ruleset);
        Pool_Delete(pool);
        return false;
    }

    ProcessServer_RuntimeCopyMatch(&breakout_folder_match, &hasTarget, outTarget, outTargetCch, outHasPriority, outPriority);
    ProgramControl_RuntimeFreeRuleset(&ruleset);
    Pool_Delete(pool);
    return matched ? true : false;
}

static bool ProcessServer_GetBreakoutDocumentMatch(
    const WCHAR* boxname,
    const WCHAR* imageName,
    const WCHAR* docPath,
    ULONG docPathLen,
    BOOLEAN* outHasPriority,
    LONG* outPriority,
    BOOLEAN* outHasTarget,
    WCHAR* outTarget,
    size_t outTargetCch,
    ULONG* outLevel,
    BOOLEAN* evaluationFailed, BOOLEAN* disabledTarget = NULL)
{
    const BOOLEAN use_rule_extensions = ProcessServer_UseRuleExtensions(boxname);
    POOL* pool;
    SBIE_RT_RULESET ruleset;
    SBIE_RT_MATCH breakout_document_match;

    ProcessServer_RuntimeCopyMatch(NULL, outHasTarget, outTarget, outTargetCch, outHasPriority, outPriority);
    if (outLevel)
        *outLevel = 2;

    if (!boxname || !*boxname || !imageName || !*imageName || !docPath || !docPathLen)
        return false;

    pool = Pool_Create();
    if (!pool) {
        *evaluationFailed = TRUE;
        return false;
    }

    ProgramControl_RuntimeInitRuleset(&ruleset, pool);
    ProgramControl_RuntimeInitMatch(&breakout_document_match);

    if (!SbieSvc_LoadRuntimeRulesetForSetting(
            boxname,
            L"BreakoutDocument",
            use_rule_extensions ? 1 : 0,
            ProcessServer_AdjustBreakoutDocumentRule,
            NULL,
            &ruleset)) {
        *evaluationFailed = TRUE;
        ProgramControl_RuntimeFreeRuleset(&ruleset);
        Pool_Delete(pool);
        return false;
    }

    BOOLEAN matched =
        ProgramControl_RuntimeMatchDocument(
            &ruleset,
            imageName,
            ProcessServer_BreakoutMatchImage,
            (void*)boxname,
            docPath,
            docPathLen,
            &breakout_document_match) ? TRUE : FALSE;
    if (disabledTarget && breakout_document_match.disabled_target_matched)
        *disabledTarget = TRUE;
    if (breakout_document_match.evaluation_failed) {
        *evaluationFailed = TRUE;
        ProgramControl_RuntimeFreeRuleset(&ruleset);
        Pool_Delete(pool);

        return false;
    }

    ProcessServer_RuntimeCopyMatch(&breakout_document_match, outHasTarget, outTarget, outTargetCch, outHasPriority, outPriority);
    if (outLevel && breakout_document_match.matched)
        *outLevel = breakout_document_match.level;
    ProgramControl_RuntimeFreeRuleset(&ruleset);
    Pool_Delete(pool);
    if (!matched && !use_rule_extensions)
        return SbieDll_CheckPatternInList(docPath, docPathLen, boxname, L"BreakoutDocument") ? true : false;
    return matched ? true : false;
}

static bool ProcessServer_GetForceProcessMatch(
    const WCHAR* boxName,
    const WCHAR* imageName,
    const WCHAR* appPath,
    ULONG appPathLen,
    BOOLEAN use_rule_extensions,
    BOOLEAN *outHasPriority,
    LONG *outPriority,
    BOOLEAN* evaluationFailed)
{
    POOL* pool;
    SBIE_RT_RULESET ruleset;
    SBIE_RT_MATCH force_process_match;
    SBIE_RT_MATCH force_children_match;
    SBIE_RT_MATCH breakout_process_match;

    if (outHasPriority)
        *outHasPriority = FALSE;
    if (outPriority)
        *outPriority = -1;

    if (!boxName || !*boxName || !imageName || !*imageName || !appPath || !appPathLen)
        return false;

    pool = Pool_Create();
    if (!pool) {
        *evaluationFailed = TRUE;
        return false;
    }

    ProgramControl_RuntimeInitRuleset(&ruleset, pool);
    ProgramControl_RuntimeInitMatch(&force_process_match);
    ProgramControl_RuntimeInitMatch(&force_children_match);
    ProgramControl_RuntimeInitMatch(&breakout_process_match);

    if (!SbieSvc_LoadRuntimeRulesetForSetting(
            boxName,
            L"ForceProcess",
            use_rule_extensions ? 1 : 0,
            NULL,
            NULL,
            &ruleset)) {
        *evaluationFailed = TRUE;
        ProgramControl_RuntimeFreeRuleset(&ruleset);
        Pool_Delete(pool);
        return false;
    }

    ProgramControl_RuntimeMatchProcess(
            &ruleset,
            imageName,
            appPath,
            ProcessServer_BreakoutMatchImage,
            (void*)boxName,
            &force_process_match,
            &force_children_match,
            &breakout_process_match);
    if (force_process_match.evaluation_failed) {
        *evaluationFailed = TRUE;
        ProgramControl_RuntimeFreeRuleset(&ruleset);
        Pool_Delete(pool);
        return false;
    }

    if (outHasPriority)
        *outHasPriority = force_process_match.has_priority ? TRUE : FALSE;
    if (outPriority)
        *outPriority = force_process_match.has_priority ? (LONG)force_process_match.priority : -1;

    ProgramControl_RuntimeFreeRuleset(&ruleset);
    Pool_Delete(pool);
    return force_process_match.matched ? true : false;
}

static bool ProcessServer_GetForceFolderMatch(
    const WCHAR* boxName,
    const WCHAR* imageName,
    const WCHAR* appPath,
    ULONG appDirLen,
    BOOLEAN use_rule_extensions,
    BOOLEAN* outHasPriority,
    LONG* outPriority,
    BOOLEAN* evaluationFailed)
{
    POOL* pool;
    SBIE_RT_RULESET ruleset;
    SBIE_RT_MATCH force_folder_match;
    SBIE_RT_MATCH breakout_folder_match;

    if (outHasPriority)
        *outHasPriority = FALSE;
    if (outPriority)
        *outPriority = -1;

    if (!boxName || !*boxName || !imageName || !*imageName || !appPath || !appDirLen)
        return false;

    pool = Pool_Create();
    if (!pool) {
        *evaluationFailed = TRUE;
        return false;
    }

    ProgramControl_RuntimeInitRuleset(&ruleset, pool);
    ProgramControl_RuntimeInitMatch(&force_folder_match);
    ProgramControl_RuntimeInitMatch(&breakout_folder_match);

    if (!SbieSvc_LoadRuntimeRulesetForSetting(
            boxName,
            L"ForceFolder",
            use_rule_extensions ? 1 : 0,
            ProcessServer_AdjustBreakoutFolderRule,
            NULL,
            &ruleset)) {
        *evaluationFailed = TRUE;
        ProgramControl_RuntimeFreeRuleset(&ruleset);
        Pool_Delete(pool);
        return false;
    }

    ProgramControl_RuntimeMatchFolder(
            &ruleset,
            imageName,
            ProcessServer_BreakoutMatchImage,
            (void*)boxName,
            appPath,
            appDirLen,
            &force_folder_match,
            &breakout_folder_match);
    if (force_folder_match.evaluation_failed) {
        *evaluationFailed = TRUE;
        ProgramControl_RuntimeFreeRuleset(&ruleset);
        Pool_Delete(pool);
        return false;
    }

    if (outHasPriority)
        *outHasPriority = force_folder_match.has_priority ? TRUE : FALSE;
    if (outPriority)
        *outPriority = force_folder_match.has_priority ? (LONG)force_folder_match.priority : -1;

    ProgramControl_RuntimeFreeRuleset(&ruleset);
    Pool_Delete(pool);
    return force_folder_match.matched ? true : false;
}

static BOOLEAN ProcessServer_CheckForceChildrenMatch(
    const WCHAR* boxName,
    const WCHAR* callerImageName,
    const WCHAR* callerImagePath,
    ULONG callerDirLen,
    BOOLEAN use_rule_extensions,
    BOOLEAN *outHasPriority,
    LONG *outPriority,
    BOOLEAN* evaluationFailed,
    BOOLEAN *outInspected = NULL)
{
    SBIE_RT_RULESET ruleset;
    SBIE_RT_MATCH force_process_match;
    SBIE_RT_MATCH force_children_match;
    SBIE_RT_MATCH breakout_process_match;
    POOL* pool;

    if (outInspected)
        *outInspected = FALSE;
    if (outHasPriority)
        *outHasPriority = FALSE;
    if (outPriority)
        *outPriority = -1;

    if (!boxName || !callerImageName || !*callerImageName || !callerImagePath || !*callerImagePath)
        return FALSE;

    UNREFERENCED_PARAMETER(callerDirLen);

    pool = Pool_Create();
    if (!pool) {
        *evaluationFailed = TRUE;
        return FALSE;
    }

    ProgramControl_RuntimeInitRuleset(&ruleset, pool);
    ProgramControl_RuntimeInitMatch(&force_process_match);
    ProgramControl_RuntimeInitMatch(&force_children_match);
    ProgramControl_RuntimeInitMatch(&breakout_process_match);

    if (!SbieSvc_LoadRuntimeRulesetForSetting(
            boxName,
            L"ForceChildren",
            use_rule_extensions ? 1 : 0,
            NULL,
            NULL,
            &ruleset)) {
        *evaluationFailed = TRUE;
        ProgramControl_RuntimeFreeRuleset(&ruleset);
        Pool_Delete(pool);
        return FALSE;
    }

    ProgramControl_RuntimeMatchProcess(
            &ruleset,
            callerImageName,
            callerImagePath,
            ProcessServer_BreakoutMatchImage,
            (void*)boxName,
            &force_process_match,
            &force_children_match,
            &breakout_process_match);
    if (outInspected)
        *outInspected = force_children_match.evaluation_failed ? FALSE : TRUE;

    if (force_children_match.evaluation_failed) {
        *evaluationFailed = TRUE;
        ProgramControl_RuntimeFreeRuleset(&ruleset);
        Pool_Delete(pool);
        return FALSE;
    }

    if (outHasPriority)
        *outHasPriority = force_children_match.has_priority ? TRUE : FALSE;
    if (outPriority)
        *outPriority = force_children_match.has_priority ? (LONG)force_children_match.priority : -1;

    ProgramControl_RuntimeFreeRuleset(&ruleset);
    Pool_Delete(pool);
    return force_children_match.matched ? TRUE : FALSE;
}

static BOOLEAN ProcessServer_QueryForceChildrenLineage(
    const WCHAR* boxname,
    ULONG caller_pid,
    BOOLEAN* outInspectionComplete,
    BOOLEAN* outHasPriority,
    LONG* outPriority,
    BOOLEAN* evaluationFailed)
{
    HANDLE process_handle;
    BOOLEAN matched = FALSE;
    BOOLEAN inspection_complete = FALSE;
    BOOLEAN has_priority = FALSE;
    LONG best_priority = -1;

    if (outInspectionComplete)
        *outInspectionComplete = FALSE;
    if (outHasPriority)
        *outHasPriority = FALSE;
    if (outPriority)
        *outPriority = -1;

    if (!boxname || !*boxname || !caller_pid)
        return FALSE;

    process_handle = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, caller_pid);
    if (!process_handle)
        return FALSE;

    for (ULONG depth = 0; depth < 8 && process_handle; ++depth) {
        BOOLEAN process_inspected = FALSE;
        LONG process_priority = -1;
        PROCESS_BASIC_INFORMATION process_info;
        ULONG return_length = 0;

        WCHAR image_path[MAX_PATH] = { 0 };
        DWORD image_path_len = ARRAYSIZE(image_path);
        BOOLEAN process_has_priority = FALSE;
        BOOLEAN process_match = FALSE;
        if (QueryFullProcessImageNameW(process_handle, 0, image_path, &image_path_len)) {
            const WCHAR* image_name = wcsrchr(image_path, L'\\');
            image_name = image_name ? image_name + 1 : image_path;
            process_match = ProcessServer_CheckForceChildrenMatch(
                boxname, image_name, image_path, 0,
                ProcessServer_UseRuleExtensions(boxname), &process_has_priority, &process_priority,
                evaluationFailed, &process_inspected);
        }
        if (process_match) {
            matched = TRUE;
            if (process_has_priority &&
                (!has_priority || process_priority < best_priority)) {
                has_priority = TRUE;
                best_priority = process_priority;
            }
        }
        if (!process_inspected)
            break;

        ULONG process_flags = (ULONG)SbieApi_QueryProcessInfo(
            (HANDLE)(ULONG_PTR)GetProcessId(process_handle), 0);
        if (process_match && process_flags && !(process_flags & SBIE_FLAG_FORCED_CHILD_PROCESS)) {
            // A matching non-inherited process is the origin of this force lineage.
            inspection_complete = TRUE;
            break;
        }

        if (!NT_SUCCESS(NtQueryInformationProcess(
                process_handle,
                ProcessBasicInformation,
                &process_info,
                sizeof(process_info),
                &return_length)))
            break;

        ULONG parent_pid = (ULONG)(ULONG_PTR)process_info.InheritedFromUniqueProcessId;
        if (!parent_pid) {
            inspection_complete = TRUE;
            break;
        }
        if (parent_pid == caller_pid)
            break;

        HANDLE parent_handle = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, parent_pid);
        if (!parent_handle)
            break;

        FILETIME process_created, parent_created, exited, kernel_time, user_time;
        if (!GetProcessTimes(process_handle, &process_created, &exited, &kernel_time, &user_time) ||
            !GetProcessTimes(parent_handle, &parent_created, &exited, &kernel_time, &user_time) ||
            CompareFileTime(&parent_created, &process_created) >= 0) {
            // A reused parent PID does not establish a force-lineage boundary.
            CloseHandle(parent_handle);
            break;
        }

        WCHAR parent_box[BOXNAME_COUNT] = { 0 };
        NTSTATUS parent_status = SbieApi_QueryProcess(
                (HANDLE)(ULONG_PTR)parent_pid,
                parent_box,
                NULL,
                NULL,
                NULL);
        if (!NT_SUCCESS(parent_status)) {
            // STATUS_INVALID_CID also covers terminated sandboxed processes.
            // A failed query does not prove an outside-box boundary.
            CloseHandle(parent_handle);
            break;
        }
        if (_wcsicmp(parent_box, boxname) != 0) {
            CloseHandle(parent_handle);
            inspection_complete = TRUE;
            break;
        }

        CloseHandle(process_handle);
        process_handle = parent_handle;
    }

    if (process_handle)
        CloseHandle(process_handle);

    if (outInspectionComplete)
        *outInspectionComplete = inspection_complete;
    if (outHasPriority)
        *outHasPriority = has_priority;
    if (outPriority)
        *outPriority = has_priority ? best_priority : -1;

    return matched;
}

typedef struct _PROCESSSERVER_BOX_ENABLED_CACHE_ENTRY {
    WCHAR boxname[BOXNAME_COUNT];
    LONG status;
    struct _PROCESSSERVER_BOX_ENABLED_CACHE_ENTRY* next;
} PROCESSSERVER_BOX_ENABLED_CACHE_ENTRY;

typedef struct _PROCESSSERVER_BREAKOUT_RELEVANCE_CACHE_ENTRY {
    WCHAR boxname[BOXNAME_COUNT];
    BOOLEAN has_breakout_rules;
    BOOLEAN rules_complete;
    BOOLEAN use_rule_extensions;
    POOL* pool;
    SBIE_RT_RULESET ruleset;
    struct _PROCESSSERVER_BREAKOUT_RELEVANCE_CACHE_ENTRY* next;
} PROCESSSERVER_BREAKOUT_RELEVANCE_CACHE_ENTRY;

static LONG ProcessServer_IsBoxEnabledCached(
    const WCHAR* boxname,
    const WCHAR* sid,
    ULONG session_id,
    PROCESSSERVER_BOX_ENABLED_CACHE_ENTRY** cache_head)
{
    PROCESSSERVER_BOX_ENABLED_CACHE_ENTRY* entry;

    if (!boxname || !*boxname)
        return STATUS_INVALID_PARAMETER;

    if (cache_head) {
        entry = *cache_head;
        while (entry) {
            if (_wcsicmp(entry->boxname, boxname) == 0)
                return entry->status;
            entry = entry->next;
        }
    }

    LONG status = SbieApi_Call(API_IS_BOX_ENABLED, 3, (ULONG_PTR)boxname, (ULONG_PTR)sid, (ULONG_PTR)session_id);

    if (cache_head) {
        entry = (PROCESSSERVER_BOX_ENABLED_CACHE_ENTRY*)HeapAlloc(GetProcessHeap(), 0, sizeof(PROCESSSERVER_BOX_ENABLED_CACHE_ENTRY));
        if (entry) {
            wcscpy(entry->boxname, boxname);
            entry->status = status;
            entry->next = *cache_head;
            *cache_head = entry;
        }
    }

    return status;
}

static void ProcessServer_FreeBoxEnabledCache(PROCESSSERVER_BOX_ENABLED_CACHE_ENTRY* cache_head)
{
    while (cache_head) {
        PROCESSSERVER_BOX_ENABLED_CACHE_ENTRY* next = cache_head->next;
        HeapFree(GetProcessHeap(), 0, cache_head);
        cache_head = next;
    }
}

static BOOLEAN ProcessServer_HasBreakoutRulesCached(
    const WCHAR* boxname,
    PROCESSSERVER_BREAKOUT_RELEVANCE_CACHE_ENTRY** cache_head)
{
    PROCESSSERVER_BREAKOUT_RELEVANCE_CACHE_ENTRY* entry;

    if (!boxname || !*boxname)
        return FALSE;

    if (cache_head) {
        for (entry = *cache_head; entry; entry = entry->next) {
            if (_wcsicmp(entry->boxname, boxname) == 0)
                return entry->has_breakout_rules;
        }
    }

    BOOLEAN has_breakout_rules = FALSE;
    BOOLEAN use_rule_extensions = ProcessServer_UseRuleExtensions(boxname);
    if (ProcessServer_AreBreakoutRulesEnabled(boxname)) {
        // Only proven absence permits skipping policy evaluation.
        const WCHAR* settings[] = { L"BreakoutProcess", L"BreakoutFolder", L"BreakoutDocument" };
        WCHAR probe[2];
        for (ULONG i = 0; i < ARRAYSIZE(settings); ++i) {
            if (SbieApi_QueryConfAsIs(boxname, settings[i], 0, probe, sizeof(probe)) != STATUS_RESOURCE_NAME_NOT_FOUND) {
                has_breakout_rules = TRUE;
                break;
            }
        }
    }

    if (cache_head) {
        entry = (PROCESSSERVER_BREAKOUT_RELEVANCE_CACHE_ENTRY*)HeapAlloc(
            GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(PROCESSSERVER_BREAKOUT_RELEVANCE_CACHE_ENTRY));
        if (entry) {
            wcscpy(entry->boxname, boxname);
            entry->has_breakout_rules = has_breakout_rules;
            entry->rules_complete = !has_breakout_rules;
            entry->use_rule_extensions = use_rule_extensions;
            if (has_breakout_rules) {
                entry->pool = Pool_Create();
                if (entry->pool) {
                    ProgramControl_RuntimeInitRuleset(&entry->ruleset, entry->pool);
                    entry->rules_complete =
                        SbieSvc_LoadRuntimeRulesetForSetting(boxname, L"BreakoutProcess",
                            use_rule_extensions ? 1 : 0, NULL, NULL, &entry->ruleset) &&
                        SbieSvc_LoadRuntimeRulesetForSetting(boxname, L"BreakoutFolder",
                            use_rule_extensions ? 1 : 0, ProcessServer_AdjustBreakoutFolderRule, NULL, &entry->ruleset) &&
                        SbieSvc_LoadRuntimeRulesetForSetting(boxname, L"BreakoutDocument",
                            use_rule_extensions ? 1 : 0, ProcessServer_AdjustBreakoutDocumentRule, NULL, &entry->ruleset);
                    if (!entry->rules_complete) {
                        ProgramControl_RuntimeFreeRuleset(&entry->ruleset);
                        Pool_Delete(entry->pool);
                        entry->pool = NULL;
                    }
                }
            }
            entry->next = *cache_head;
            *cache_head = entry;
        }
    }

    return has_breakout_rules;
}
static void ProcessServer_FreeBreakoutRelevanceCache(PROCESSSERVER_BREAKOUT_RELEVANCE_CACHE_ENTRY* cache_head)
{
    while (cache_head) {
        PROCESSSERVER_BREAKOUT_RELEVANCE_CACHE_ENTRY* next = cache_head->next;
        if (cache_head->pool) {
            ProgramControl_RuntimeFreeRuleset(&cache_head->ruleset);
            Pool_Delete(cache_head->pool);
        }
        HeapFree(GetProcessHeap(), 0, cache_head);
        cache_head = next;
    }
}

static PROCESSSERVER_BREAKOUT_RELEVANCE_CACHE_ENTRY* ProcessServer_GetBreakoutRuleCacheEntry(
    const WCHAR* boxname,
    PROCESSSERVER_BREAKOUT_RELEVANCE_CACHE_ENTRY** cache_head)
{
    PROCESSSERVER_BREAKOUT_RELEVANCE_CACHE_ENTRY* entry;

    if (!boxname || !*boxname || !cache_head)
        return NULL;

    entry = *cache_head;
    while (entry) {
        if (_wcsicmp(entry->boxname, boxname) == 0)
            return entry;
        entry = entry->next;
    }

    ProcessServer_HasBreakoutRulesCached(boxname, cache_head);

    entry = *cache_head;
    while (entry) {
        if (_wcsicmp(entry->boxname, boxname) == 0)
            return entry;
        entry = entry->next;
    }

    return NULL;
}

static BOOLEAN ProcessServer_GetCachedBreakoutProcessMatch(
    const PROCESSSERVER_BREAKOUT_RELEVANCE_CACHE_ENTRY* cache,
    const WCHAR* imageName,
    const WCHAR* appPath,
    ULONG appPathLen,
    WCHAR* outTarget,
    size_t outTargetCch,
    BOOLEAN* outHasTarget,
    BOOLEAN* outHasPriority,
    LONG* outPriority,
    BOOLEAN* evaluationFailed)
{
    SBIE_RT_MATCH force_process_match;
    SBIE_RT_MATCH force_children_match;
    SBIE_RT_MATCH breakout_process_match;

    ProcessServer_RuntimeCopyMatch(NULL, outHasTarget, outTarget, outTargetCch, outHasPriority, outPriority);

    if (!cache || !imageName || !*imageName || !appPath || !appPathLen)
        return FALSE;

    ProgramControl_RuntimeInitMatch(&force_process_match);
    ProgramControl_RuntimeInitMatch(&force_children_match);
    ProgramControl_RuntimeInitMatch(&breakout_process_match);

    BOOLEAN matched = ProgramControl_RuntimeMatchProcess(
            &cache->ruleset,
            imageName,
            appPath,
            ProcessServer_BreakoutMatchImage,
            (void*)cache->boxname,
            &force_process_match,
            &force_children_match,
            &breakout_process_match) ? TRUE : FALSE;
    if (breakout_process_match.evaluation_failed) {
        *evaluationFailed = TRUE;
        return FALSE;
    }

    if (!matched)
        return FALSE;

    if (!breakout_process_match.matched)
        return FALSE;

    ProcessServer_RuntimeCopyMatch(&breakout_process_match, outHasTarget, outTarget, outTargetCch, outHasPriority, outPriority);
    return TRUE;
}

static BOOLEAN ProcessServer_GetCachedBreakoutFolderMatch(
    const PROCESSSERVER_BREAKOUT_RELEVANCE_CACHE_ENTRY* cache,
    const WCHAR* imageName,
    const WCHAR* appPath,
    ULONG appDirLen,
    HANDLE sourceProcessId,
    BOOLEAN* hostPathKnown,
    BOOLEAN* hostPathResult,
    BOOLEAN* outHasTarget,
    WCHAR* outTarget,
    size_t outTargetCch,
    BOOLEAN* outHasPriority,
    LONG* outPriority,
    BOOLEAN* evaluationFailed)
{
    SBIE_RT_MATCH breakout_folder_match;
    BOOLEAN hasTarget = FALSE;

    if (outHasTarget)
        *outHasTarget = FALSE;
    if (outTarget && outTargetCch)
        outTarget[0] = L'\0';
    if (outHasPriority)
        *outHasPriority = FALSE;
    if (outPriority)
        *outPriority = -1;

    if (!cache || !imageName || !*imageName || !appPath || !appDirLen)
        return FALSE;

    ProgramControl_RuntimeInitMatch(&breakout_folder_match);

    BOOLEAN matched = SbieSvc_MatchBreakoutFolderRules(
            &cache->ruleset,
            imageName,
            ProcessServer_BreakoutMatchImage,
            (void*)cache->boxname,
            appPath,
            appDirLen,
            cache->use_rule_extensions,
            sourceProcessId,
            hostPathKnown,
            hostPathResult,
            &breakout_folder_match);
    if (breakout_folder_match.evaluation_failed) {
        *evaluationFailed = TRUE;
        return FALSE;
    }

    if (!matched)
        return FALSE;

    if (!breakout_folder_match.matched)
        return FALSE;

    ProcessServer_RuntimeCopyMatch(&breakout_folder_match, &hasTarget, outTarget, outTargetCch, outHasPriority, outPriority);
    if (outHasTarget)
        *outHasTarget = hasTarget ? TRUE : FALSE;
    return TRUE;
}

static BOOLEAN ProcessServer_GetCachedBreakoutDocumentMatch(
    const PROCESSSERVER_BREAKOUT_RELEVANCE_CACHE_ENTRY* cache,
    const WCHAR* imageName,
    const WCHAR* docPath,
    ULONG docPathLen,
    BOOLEAN* outHasPriority,
    LONG* outPriority,
    BOOLEAN* outHasTarget,
    WCHAR* outTarget,
    size_t outTargetCch,
    ULONG* outLevel,
    BOOLEAN* evaluationFailed)
{
    SBIE_RT_MATCH breakout_document_match;

    ProcessServer_RuntimeCopyMatch(NULL, outHasTarget, outTarget, outTargetCch, outHasPriority, outPriority);
    if (outLevel)
        *outLevel = 2;

    if (!cache || !imageName || !*imageName || !docPath || !docPathLen)
        return FALSE;

    ProgramControl_RuntimeInitMatch(&breakout_document_match);

    BOOLEAN matched = ProgramControl_RuntimeMatchDocument(
            &cache->ruleset,
            imageName,
            ProcessServer_BreakoutMatchImage,
            (void*)cache->boxname,
            docPath,
            docPathLen,
            &breakout_document_match) ? TRUE : FALSE;
    if (breakout_document_match.evaluation_failed) {
        *evaluationFailed = TRUE;
        return FALSE;
    }

    if (!matched) {
        if (!ProcessServer_UseRuleExtensions(cache->boxname) &&
            cache->ruleset.breakout_document.count &&
            SbieDll_CheckPatternInList(docPath, docPathLen, cache->boxname, L"BreakoutDocument")) {
            if (outHasTarget)
                *outHasTarget = FALSE;
            if (outHasPriority)
                *outHasPriority = FALSE;
            if (outPriority)
                *outPriority = -1;
            return TRUE;
        }
        return FALSE;
    }

    if (!breakout_document_match.matched)
        return FALSE;

    ProcessServer_RuntimeCopyMatch(&breakout_document_match, outHasTarget, outTarget, outTargetCch, outHasPriority, outPriority);
    if (outLevel)
        *outLevel = breakout_document_match.level;
    return TRUE;
}

static BOOLEAN ProcessServer_GetBreakoutState(
    const WCHAR* boxname,
    ULONG callerPid,
    const WCHAR* launchImageName,
    const WCHAR* folderScopeImage,
    WCHAR* launchPath,
    ULONG launchDirLen,
    const WCHAR* docPath,
    ULONG docPathLen,
    BOOLEAN allowDocumentBreakout,
    PROCESSSERVER_BREAKOUT_RELEVANCE_CACHE_ENTRY** breakout_rule_cache,
    BOOLEAN* ioHostPathKnown,
    BOOLEAN* ioHostPathResult,
    BOOLEAN* outBreakoutProcess,
    BOOLEAN* outBreakoutFolder,
    BOOLEAN* outBreakoutDocument,
    BOOLEAN* outBreakoutHasTarget,
    WCHAR* outBreakoutTarget,
    size_t outBreakoutTargetCch,
    BOOLEAN* outBreakoutHasPriority,
    LONG* outBreakoutPriority)
{
    PROCESSSERVER_BREAKOUT_RELEVANCE_CACHE_ENTRY* cache;
    const ULONG launchPathLen = (ULONG)wcslen(launchPath);
    BOOLEAN evaluation_failed = FALSE;
    BOOLEAN breakout_process = FALSE;
    BOOLEAN breakout_folder = FALSE;
    BOOLEAN breakout_document = FALSE;
    BOOLEAN breakout_process_has_target = FALSE;
    BOOLEAN breakout_folder_has_target = FALSE;
    BOOLEAN breakout_document_has_target = FALSE;
    BOOLEAN breakout_process_has_priority = FALSE;
    LONG breakout_process_priority = -1;
    BOOLEAN breakout_folder_has_priority = FALSE;
    LONG breakout_folder_priority = -1;
    BOOLEAN breakout_document_has_priority = FALSE;
    LONG breakout_document_priority = -1;
    ULONG breakout_document_level = 2;
    WCHAR breakout_process_target[BOXNAME_COUNT] = { 0 };
    WCHAR breakout_folder_target[BOXNAME_COUNT] = { 0 };
    WCHAR breakout_document_target[BOXNAME_COUNT] = { 0 };

    if (outBreakoutProcess)
        *outBreakoutProcess = FALSE;
    if (outBreakoutFolder)
        *outBreakoutFolder = FALSE;
    if (outBreakoutDocument)
        *outBreakoutDocument = FALSE;
    if (outBreakoutHasTarget)
        *outBreakoutHasTarget = FALSE;
    if (outBreakoutTarget && outBreakoutTargetCch)
        outBreakoutTarget[0] = L'\0';
    if (outBreakoutHasPriority)
        *outBreakoutHasPriority = FALSE;
    if (outBreakoutPriority)
        *outBreakoutPriority = -1;

    cache = ProcessServer_GetBreakoutRuleCacheEntry(boxname, breakout_rule_cache);
    if (cache && !cache->rules_complete)
        cache = NULL;
    if (!cache) {
        if (!ProcessServer_AreBreakoutRulesEnabled(boxname))
            return TRUE;

        breakout_process = ProcessServer_GetBreakoutProcessMatch(
            boxname,
            launchImageName,
            launchPath,
            launchPathLen,
            breakout_process_target,
            BOXNAME_COUNT,
            &breakout_process_has_target,
            &breakout_process_has_priority,
            &breakout_process_priority,
            &evaluation_failed) ? TRUE : FALSE;
        if (breakout_process) {
            if (ioHostPathKnown && ioHostPathResult) {
                if (!*ioHostPathKnown) {
                    *ioHostPathResult = IsHostPath((HANDLE)(ULONG_PTR)callerPid, launchPath) ? TRUE : FALSE;
                    *ioHostPathKnown = TRUE;
                }
                breakout_process = *ioHostPathResult;
            }
            else {
                breakout_process = IsHostPath((HANDLE)(ULONG_PTR)callerPid, launchPath) ? TRUE : FALSE;
            }
        }

        breakout_folder = ProcessServer_GetBreakoutFolderTarget(
            boxname,
            folderScopeImage,
            launchPath,
            launchDirLen,
            (HANDLE)(ULONG_PTR)callerPid,
            ioHostPathKnown,
            ioHostPathResult,
                breakout_folder_target,
                BOXNAME_COUNT,
                &breakout_folder_has_priority,
                &breakout_folder_priority,
                &evaluation_failed) ? TRUE : FALSE;
    }
    else {
        if (!cache->has_breakout_rules)
            return TRUE;

        breakout_process = ProcessServer_GetCachedBreakoutProcessMatch(
            cache,
            launchImageName,
            launchPath,
            launchPathLen,
            NULL,
            0,
            NULL,
            NULL,
            NULL,
            &evaluation_failed) ? TRUE : FALSE;
        if (breakout_process) {
            if (ioHostPathKnown && ioHostPathResult) {
                if (!*ioHostPathKnown) {
                    *ioHostPathResult = IsHostPath((HANDLE)(ULONG_PTR)callerPid, launchPath) ? TRUE : FALSE;
                    *ioHostPathKnown = TRUE;
                }
                breakout_process = *ioHostPathResult;
            }
            else {
                breakout_process = IsHostPath((HANDLE)(ULONG_PTR)callerPid, launchPath) ? TRUE : FALSE;
            }
        }

        breakout_folder = ProcessServer_GetCachedBreakoutFolderMatch(
            cache,
            folderScopeImage,
            launchPath,
            launchDirLen,
            (HANDLE)(ULONG_PTR)callerPid,
            ioHostPathKnown,
            ioHostPathResult,
            NULL,
            NULL,
            0,
            NULL,
            NULL,
            &evaluation_failed) ? TRUE : FALSE;

        if (breakout_process) {
            breakout_process = ProcessServer_GetCachedBreakoutProcessMatch(
                cache,
                launchImageName,
                launchPath,
                launchPathLen,
                breakout_process_target,
                BOXNAME_COUNT,
                &breakout_process_has_target,
                &breakout_process_has_priority,
                &breakout_process_priority,
                &evaluation_failed) ? TRUE : FALSE;
        }

        if (breakout_folder)
            breakout_folder = ProcessServer_GetCachedBreakoutFolderMatch(
                cache,
                folderScopeImage,
                launchPath,
                launchDirLen,
                (HANDLE)(ULONG_PTR)callerPid,
                ioHostPathKnown,
                ioHostPathResult,
                &breakout_folder_has_target,
                breakout_folder_target,
                BOXNAME_COUNT,
                &breakout_folder_has_priority,
                &breakout_folder_priority,
                &evaluation_failed) ? TRUE : FALSE;
    }

    if (!breakout_process) {
        breakout_process_has_target = FALSE;
        breakout_process_target[0] = L'\0';
        breakout_process_has_priority = FALSE;
        breakout_process_priority = -1;
    }

    if (allowDocumentBreakout && docPath && docPathLen) {
        BOOLEAN cand_has_priority = FALSE;
        LONG cand_priority = -1;
        ULONG cand_level = 2;
        BOOLEAN cand_has_target = FALSE;
        WCHAR cand_target[BOXNAME_COUNT] = { 0 };

        if ((cache && ProcessServer_GetCachedBreakoutDocumentMatch(
                cache,
                folderScopeImage,
                docPath,
                docPathLen,
                &cand_has_priority,
                &cand_priority,
                &cand_has_target,
                cand_target,
                BOXNAME_COUNT,
                &cand_level,
                &evaluation_failed)) ||
            (!cache && ProcessServer_GetBreakoutDocumentMatch(
                boxname,
                folderScopeImage,
                docPath,
                docPathLen,
                &cand_has_priority,
                &cand_priority,
                &cand_has_target,
                cand_target,
                BOXNAME_COUNT,
                &cand_level,
                &evaluation_failed))) {
            breakout_document = TRUE;
            breakout_document_has_priority = cand_has_priority;
            breakout_document_priority = cand_priority;
            breakout_document_level = cand_level;
            breakout_document_has_target = cand_has_target;
            if (cand_has_target)
                wcscpy(breakout_document_target, cand_target);
            else
                breakout_document_target[0] = L'\0';
        }

        if (_wcsicmp(folderScopeImage, launchImageName) != 0) {
            cand_has_priority = FALSE;
            cand_priority = -1;
            cand_level = 2;
            cand_has_target = FALSE;
            cand_target[0] = L'\0';

            if ((cache && ProcessServer_GetCachedBreakoutDocumentMatch(
                    cache,
                    launchImageName,
                    docPath,
                    docPathLen,
                    &cand_has_priority,
                    &cand_priority,
                    &cand_has_target,
                    cand_target,
                    BOXNAME_COUNT,
                    &cand_level,
                    &evaluation_failed)) ||
            (!cache && ProcessServer_GetBreakoutDocumentMatch(
                    boxname,
                    launchImageName,
                    docPath,
                    docPathLen,
                    &cand_has_priority,
                    &cand_priority,
                    &cand_has_target,
                    cand_target,
                    BOXNAME_COUNT,
                    &cand_level,
                    &evaluation_failed))) {
                if (!breakout_document || ProgramControl_ShouldReplaceTargetMatch(
                        breakout_document ? 1 : 0,
                        breakout_document_has_priority ? 1 : 0,
                        breakout_document_priority,
                        breakout_document_level,
                        cand_has_priority ? 1 : 0,
                        cand_priority,
                        cand_level)) {
                    breakout_document = TRUE;
                    breakout_document_has_priority = cand_has_priority;
                    breakout_document_priority = cand_priority;
                    breakout_document_level = cand_level;
                    breakout_document_has_target = cand_has_target;
                    if (cand_has_target)
                        wcscpy(breakout_document_target, cand_target);
                    else
                        breakout_document_target[0] = L'\0';
                }
            }
        }
    }

    // BreakoutDocument may authorize an explicit exe+document launch, but a
    // document rule must not make an executable inside the sandbox eligible.
    if (breakout_document) {
        if (ioHostPathKnown && ioHostPathResult) {
            if (!*ioHostPathKnown) {
                *ioHostPathResult = IsHostPath((HANDLE)(ULONG_PTR)callerPid, launchPath) ? TRUE : FALSE;
                *ioHostPathKnown = TRUE;
            }
            breakout_document = *ioHostPathResult;
        }
        else {
            breakout_document = IsHostPath((HANDLE)(ULONG_PTR)callerPid, launchPath) ? TRUE : FALSE;
        }

        if (!breakout_document) {
            breakout_document_has_target = FALSE;
            breakout_document_target[0] = L'\0';
            breakout_document_has_priority = FALSE;
            breakout_document_priority = -1;
        }
    }

    if (evaluation_failed)
        return FALSE;

    if (outBreakoutProcess)
        *outBreakoutProcess = breakout_process;
    if (outBreakoutFolder)
        *outBreakoutFolder = breakout_folder;
    if (outBreakoutDocument)
        *outBreakoutDocument = breakout_document;

    if (outBreakoutHasTarget || (outBreakoutTarget && outBreakoutTargetCch)) {
        enum {
            BREAKOUT_WIN_NONE = 0,
            BREAKOUT_WIN_PROCESS,
            BREAKOUT_WIN_FOLDER,
            BREAKOUT_WIN_DOCUMENT
        } breakout_winner = BREAKOUT_WIN_NONE;
        BOOLEAN winner_has_target = FALSE;
        const WCHAR* winner_target = NULL;

        if (breakout_process || breakout_folder) {
            if (breakout_process && breakout_folder) {
                if (breakout_process_has_priority != breakout_folder_has_priority)
                    breakout_winner = breakout_process_has_priority ? BREAKOUT_WIN_PROCESS : BREAKOUT_WIN_FOLDER;
                else if (breakout_process_has_priority && breakout_folder_has_priority) {
                    if (breakout_process_priority < breakout_folder_priority)
                        breakout_winner = BREAKOUT_WIN_PROCESS;
                    else if (breakout_process_priority > breakout_folder_priority)
                        breakout_winner = BREAKOUT_WIN_FOLDER;
                    else
                        breakout_winner = BREAKOUT_WIN_PROCESS;
                }
                else {
                    breakout_winner = BREAKOUT_WIN_PROCESS;
                }
            }
            else {
                breakout_winner = breakout_process ? BREAKOUT_WIN_PROCESS : BREAKOUT_WIN_FOLDER;
            }
        }

        if (breakout_document) {
            if (breakout_winner == BREAKOUT_WIN_NONE) {
                breakout_winner = BREAKOUT_WIN_DOCUMENT;
            }
            else {
                BOOLEAN current_has_priority = FALSE;
                LONG current_priority = -1;

                if (breakout_winner == BREAKOUT_WIN_PROCESS) {
                    current_has_priority = breakout_process_has_priority;
                    current_priority = breakout_process_priority;
                }
                else if (breakout_winner == BREAKOUT_WIN_FOLDER) {
                    current_has_priority = breakout_folder_has_priority;
                    current_priority = breakout_folder_priority;
                }

                if (ProgramControl_IsPrimaryPreferredByPriority(
                        breakout_document_has_priority ? breakout_document_priority : -1,
                        current_has_priority ? current_priority : -1,
                        1))
                    breakout_winner = BREAKOUT_WIN_DOCUMENT;
            }
        }

        if (breakout_winner == BREAKOUT_WIN_PROCESS) {
            winner_has_target = breakout_process_has_target;
            winner_target = breakout_process_target;
        }
        else if (breakout_winner == BREAKOUT_WIN_FOLDER) {
            winner_has_target = breakout_folder_has_target;
            winner_target = breakout_folder_target;
        }
        else if (breakout_winner == BREAKOUT_WIN_DOCUMENT) {
            winner_has_target = breakout_document_has_target;
            winner_target = breakout_document_target;
        }

        if (outBreakoutHasTarget)
            *outBreakoutHasTarget = winner_has_target;

        if (winner_has_target && winner_target && outBreakoutTarget && outBreakoutTargetCch)
            wcscpy(outBreakoutTarget, winner_target);
    }

    if (outBreakoutHasPriority || outBreakoutPriority) {
        BOOLEAN breakout_has_priority = FALSE;
        LONG breakout_priority = -1;

        if (breakout_process_has_priority || breakout_folder_has_priority) {
            if (breakout_process_has_priority && breakout_folder_has_priority)
                breakout_priority = (breakout_process_priority < breakout_folder_priority) ? breakout_process_priority : breakout_folder_priority;
            else if (breakout_process_has_priority)
                breakout_priority = breakout_process_priority;
            else
                breakout_priority = breakout_folder_priority;

            breakout_has_priority = TRUE;
        }

        if (breakout_document_has_priority && (!breakout_has_priority || breakout_document_priority < breakout_priority)) {
            breakout_has_priority = TRUE;
            breakout_priority = breakout_document_priority;
        }

        if (outBreakoutHasPriority)
            *outBreakoutHasPriority = breakout_has_priority;
        if (outBreakoutPriority)
            *outBreakoutPriority = breakout_priority;
    }
    return TRUE;
}

static SBIE_POLICY_DECISION ProcessServer_ResolveProcessPolicy(
    BOOLEAN caller_forced_by_children,
    BOOLEAN source_equals_candidate_box,
    BOOLEAN force_process_match,
    BOOLEAN force_folder_match,
    BOOLEAN force_children_match,
    BOOLEAN breakout_process_match,
    BOOLEAN breakout_folder_match,
    BOOLEAN breakout_document_match,
    BOOLEAN breakout_has_target,
    BOOLEAN force_has_priority,
    LONG force_priority,
    BOOLEAN breakout_has_priority,
    LONG breakout_priority)
{
    SBIE_RULE_MATCH_SET matches;
    SBIE_POLICY_INPUT in;

    memzero(&matches, sizeof(matches));
    memzero(&in, sizeof(in));

    matches.force_process_match = force_process_match ? 1 : 0;
    matches.force_folder_match = force_folder_match ? 1 : 0;
    matches.force_children_match = force_children_match ? 1 : 0;
    matches.breakout_process_match = breakout_process_match ? 1 : 0;
    matches.breakout_folder_match = breakout_folder_match ? 1 : 0;
    matches.breakout_document_match = breakout_document_match ? 1 : 0;
    matches.breakout_has_target = breakout_has_target ? 1 : 0;

    in.context_kind = SBIE_CTX_SANDBOXED_PROCESS_START;
    in.caller_forced_by_children = caller_forced_by_children ? 1 : 0;
    in.source_equals_candidate_box = source_equals_candidate_box ? 1 : 0;

    // Priority arbitration: only breakout-with-lower-priority wins over force;
    // default (no priority) is force wins.
    return SbiePolicy_ResolveWithPriorities(
        &in,
        &matches,
        FALSE,
        force_has_priority ? 1 : 0,
        force_priority,
        breakout_has_priority ? 1 : 0,
        breakout_priority);
}

static void ProcessServer_AssignForceWinner(
    BOOLEAN source_equals_candidate_box,
    BOOLEAN candidate_has_priority,
    LONG candidate_priority,
    const WCHAR* candidate_box,
    BOOLEAN* out_have_winner,
    BOOLEAN* out_winner_source_equals,
    BOOLEAN* out_winner_has_priority,
    LONG* out_winner_priority,
    WCHAR* out_winner_box)
{
    *out_have_winner = TRUE;
    *out_winner_source_equals = source_equals_candidate_box;
    *out_winner_has_priority = candidate_has_priority;
    *out_winner_priority = candidate_priority;
    wcscpy(out_winner_box, candidate_box);
}

// Returns TRUE only when caller should stop scanning remaining boxes.
static BOOLEAN ProcessServer_UpdateForceWinnerAndCheckStop(
    BOOLEAN use_rule_extensions,
    BOOLEAN source_equals_candidate_box,
    BOOLEAN candidate_has_priority,
    LONG candidate_priority,
    const WCHAR* candidate_box,
    BOOLEAN* out_have_winner,
    BOOLEAN* out_winner_source_equals,
    BOOLEAN* out_winner_has_priority,
    LONG* out_winner_priority,
    WCHAR* out_winner_box)
{
    if (!use_rule_extensions) {
        if (!*out_have_winner) {
            ProcessServer_AssignForceWinner(
                source_equals_candidate_box,
                candidate_has_priority,
                candidate_priority,
                candidate_box,
                out_have_winner,
                out_winner_source_equals,
                out_winner_has_priority,
                out_winner_priority,
                out_winner_box);
        }

        // Legacy behavior: first force winner across boxes.
        return TRUE;
    }

    if (ProgramControl_ShouldReplacePriorityWinner(
            *out_have_winner ? 1 : 0,
            *out_winner_has_priority ? 1 : 0,
            *out_winner_priority,
            candidate_has_priority ? 1 : 0,
            candidate_priority)) {
        ProcessServer_AssignForceWinner(
            source_equals_candidate_box,
            candidate_has_priority,
            candidate_priority,
            candidate_box,
            out_have_winner,
            out_winner_source_equals,
            out_winner_has_priority,
            out_winner_priority,
            out_winner_box);
    }

    return FALSE;
}

//---------------------------------------------------------------------------
// Constructor
//---------------------------------------------------------------------------


ProcessServer::ProcessServer(PipeServer *pipeServer)
{
    pipeServer->Register(MSGID_PROCESS, this, Handler);
}


//---------------------------------------------------------------------------
// Handler
//---------------------------------------------------------------------------


MSG_HEADER *ProcessServer::Handler(void *_this, MSG_HEADER *msg)
{
    ProcessServer *pThis = (ProcessServer *)_this;

    if (msg->msgid == MSGID_PROCESS_CHECK_INIT_COMPLETE)
        return pThis->CheckInitCompleteHandler();

    if (msg->msgid == MSGID_PROCESS_KILL_ONE)
        return pThis->KillOneHandler(msg);

    if (msg->msgid == MSGID_PROCESS_KILL_ALL)
        return pThis->KillAllHandler(msg);

    if (msg->msgid == MSGID_PROCESS_SET_DEVICE_MAP)
        return pThis->SetDeviceMap(msg);

    if (msg->msgid == MSGID_PROCESS_OPEN_DEVICE_MAP)
        return pThis->OpenDeviceMap(msg);

    if (msg->msgid == MSGID_PROCESS_RUN_SANDBOXED)
        return pThis->RunSandboxedHandler(msg);

    if (msg->msgid == MSGID_PROCESS_RUN_UPDATER)
        return pThis->RunUpdaterHandler(msg);

    if (msg->msgid == MSGID_PROCESS_GET_INFO)
        return pThis->ProcInfoHandler(msg);

    if (msg->msgid == MSGID_PROCESS_SUSPEND_RESUME_ONE)
        return pThis->SuspendOneHandler(msg);

    if (msg->msgid == MSGID_PROCESS_SUSPEND_RESUME_ALL)
        return pThis->SuspendAllHandler(msg);

    return NULL;
}


//---------------------------------------------------------------------------
// CheckInitCompleteHandler
//---------------------------------------------------------------------------


MSG_HEADER *ProcessServer::CheckInitCompleteHandler()
{
    ULONG status = STATUS_SUCCESS;
    if (! DriverAssist::IsDriverReady())
        status = STATUS_DEVICE_NOT_READY;
    return SHORT_REPLY(status);
}


//---------------------------------------------------------------------------
// KillProcess
//---------------------------------------------------------------------------


BOOL ProcessServer::KillProcess(ULONG ProcessId)
{
    ULONG LastError = 0;
    BOOL ok = FALSE;
    HANDLE hProcess = OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, ProcessId);
    if (! hProcess)
        LastError = GetLastError() * 10000;
    else {

        //
        // Before terminating any process, check if still its a sandboxed process as PID's get reused,
        // but not as long as a handle is open, hence checking after OpenProcess remains valid until CloseHandle
        // 
        // also check if process was marked as critical process
        //

        if (!SbieApi_QueryProcessInfo((HANDLE)(ULONG_PTR)ProcessId, 0))
            ok = TRUE;
        else {

            NTSTATUS status;
            ULONG breakOnTermination;
            status = NtQueryInformationProcess(hProcess, ProcessBreakOnTermination, &breakOnTermination, sizeof(ULONG), NULL);
            if (NT_SUCCESS(status) && !breakOnTermination) {

                ok = TerminateProcess(hProcess, DBG_TERMINATE_PROCESS);
                if (!ok)
                    LastError = GetLastError();
            }
        }
        CloseHandle(hProcess);
    }

    if (!ok)
        ok = NT_SUCCESS(SbieApi_Call(API_KILL_PROCESS, 1, ProcessId));

    //WCHAR txt[512]; wsprintf(txt, L"Killing Process Id %d --> %d/%d\n", ProcessId, ok, LastError); OutputDebugString(txt);
    return ok;
}


//---------------------------------------------------------------------------
// KillOneHandler
//---------------------------------------------------------------------------


MSG_HEADER *ProcessServer::KillOneHandler(MSG_HEADER *msg)
{
    HANDLE CallerProcessId;
    ULONG TargetSessionId;
    WCHAR TargetBoxName[BOXNAME_COUNT];
    ULONG CallerSessionId;
    WCHAR CallerBoxName[BOXNAME_COUNT];
    NTSTATUS status;

    //
    // parse request packet
    //

    PROCESS_KILL_ONE_REQ *req = (PROCESS_KILL_ONE_REQ *)msg;
    if (req->h.length < sizeof(PROCESS_KILL_ONE_REQ))
        return SHORT_REPLY(STATUS_INVALID_PARAMETER);

    //
    // get session id and box name for target process
    //

    status = SbieApi_QueryProcess((HANDLE)(ULONG_PTR)req->pid, TargetBoxName,
                                  NULL, NULL, &TargetSessionId);

    if (status != STATUS_SUCCESS)
        return SHORT_REPLY(status);

    //
    // get session id for caller.  if sandboxed, get also box name
    //

    CallerProcessId = (HANDLE)(ULONG_PTR)PipeServer::GetCallerProcessId();

    status = SbieApi_QueryProcess(CallerProcessId, CallerBoxName,
                                  NULL, NULL, &CallerSessionId);

    if (status == STATUS_INVALID_CID) {

        CallerBoxName[0] = L'\0';

        CallerSessionId = PipeServer::GetCallerSessionId();

    } else if (status != STATUS_SUCCESS)
        return SHORT_REPLY(status);

    //
    // match session id and box name
    //

    if (CallerSessionId != TargetSessionId && !PipeServer::IsCallerAdmin())
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    if (CallerBoxName[0] && _wcsicmp(CallerBoxName, TargetBoxName) != 0)
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    //
    // kill target process
    //

    if (KillProcess(req->pid))
        status = STATUS_SUCCESS;
    else
        status = STATUS_UNSUCCESSFUL;

    return SHORT_REPLY(status);
}


//---------------------------------------------------------------------------
// KillAllHandler
//---------------------------------------------------------------------------


MSG_HEADER *ProcessServer::KillAllHandler(MSG_HEADER *msg)
{
    HANDLE CallerProcessId;
    ULONG TargetSessionId;
    WCHAR TargetBoxName[BOXNAME_COUNT];
    ULONG CallerSessionId;
    WCHAR CallerBoxName[BOXNAME_COUNT];
    BOOLEAN TerminateJob;
    NTSTATUS status;

    //
    // parse request packet
    //

    PROCESS_KILL_ALL_REQ *req = (PROCESS_KILL_ALL_REQ *)msg;
    if (req->h.length < sizeof(PROCESS_KILL_ALL_REQ))
        return SHORT_REPLY(STATUS_INVALID_PARAMETER);

    req->boxname[ARRAYSIZE(req->boxname) - 1] = L'\0';

    TargetSessionId = req->session_id;
    wcscpy(TargetBoxName, req->boxname);
    if (! TargetBoxName[0])
        return SHORT_REPLY(STATUS_INVALID_PARAMETER);

    //
    // get session id for caller.  if sandboxed, get also box name
    //

    CallerProcessId = (HANDLE)(ULONG_PTR)PipeServer::GetCallerProcessId();

    status = SbieApi_QueryProcess(CallerProcessId, CallerBoxName,
                                  NULL, NULL, &CallerSessionId);

    if (status == STATUS_INVALID_CID) {

        CallerBoxName[0] = L'\0';

        CallerSessionId = PipeServer::GetCallerSessionId();

    } else if (status != STATUS_SUCCESS)
        return SHORT_REPLY(status);

    if (status != STATUS_INVALID_CID) // if this is true the caller is boxed, should be rpcss
        TerminateJob = FALSE; // if rpcss requests box termination, don't use the job method, fix-me: we get some stuck request in the queue
    else if (!SbieApi_QueryConfBool(TargetBoxName, L"NoAddProcessToJob", FALSE) && !SbieApi_QueryConfBool(TargetBoxName, L"NoSecurityIsolation", FALSE))
        TerminateJob = SbieApi_QueryConfBool(TargetBoxName, L"TerminateJobObject", FALSE);

    //
    // match session id and box name
    //

    if (TargetSessionId == -1)
        TargetSessionId = CallerSessionId;
    else if (CallerSessionId != TargetSessionId && !PipeServer::IsCallerAdmin())
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    if (CallerBoxName[0] && _wcsicmp(CallerBoxName, TargetBoxName) != 0)
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    //
    // kill target processes
    //

    status = KillAllHelper(TargetBoxName, TargetSessionId, TerminateJob);

    return SHORT_REPLY(status);
}


//---------------------------------------------------------------------------
// KillAllHelper
//---------------------------------------------------------------------------


NTSTATUS ProcessServer::KillAllHelper(const WCHAR *BoxName, ULONG SessionId, BOOLEAN TerminateJob)
{
    NTSTATUS status;
    ULONG retries, i;
    const ULONG pids_len = 512;
    ULONG pids[pids_len];
    ULONG count;

    if (TerminateJob) {

        //
        // try killing the entire job in one go first
        //

        GUI_KILL_JOB_REQ data;
        data.msgid = GUI_KILL_JOB;
        if (BoxName) wcscpy(data.boxname, BoxName);
        else data.boxname[0] = L'\0';

        GuiServer::GetInstance()->SendMessageToSlave(SessionId, &data, sizeof(data));

        //
        // as fallback and for the case where jobs are not used run the manual termination
        // 
    }

    
    for (retries = 0; retries < 10; ) {

        count = pids_len;
        status = SbieApi_EnumProcessEx(BoxName, FALSE, SessionId, pids, &count);
        if (status != STATUS_SUCCESS)
            break;
        if (count == 0)
            break;

        if (count < pids_len)
            retries++;

        if (retries) {
            if (retries >= 10 - 1) {
                status = STATUS_UNSUCCESSFUL;
                break;
            }
            Sleep(100);
        }

        for (i = 0; i < count; ++i)
            KillProcess(pids[i]);
    }

    return status;
}


//---------------------------------------------------------------------------
// SetDeviceMap
//---------------------------------------------------------------------------


MSG_HEADER *ProcessServer::SetDeviceMap(MSG_HEADER *msg)
{
    //
    // 32-bit process on 64-bit Windows can't set its own device map
    // due to an error in the wow64 api layer, so we offer a request
    // to set the device map for it.  see also core/dll/file_init.c
    //

    PROCESS_SET_DEVICE_MAP_REQ *req = (PROCESS_SET_DEVICE_MAP_REQ *)msg;
    if (req->h.length < sizeof(PROCESS_SET_DEVICE_MAP_REQ))
        return SHORT_REPLY(STATUS_INVALID_PARAMETER);

    HANDLE CallerProcessId = (HANDLE)(ULONG_PTR)PipeServer::GetCallerProcessId();

    if (! SbieApi_QueryProcessInfo((HANDLE)(ULONG_PTR)CallerProcessId, 0))
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    NTSTATUS status = STATUS_SUCCESS;
    HANDLE CallerProcessHandle = OpenProcess(
                    PROCESS_SET_INFORMATION | PROCESS_DUP_HANDLE,
                    FALSE, (ULONG)(ULONG_PTR)CallerProcessId);
    if (! CallerProcessHandle)
        status = RtlNtStatusToDosError(GetLastError());
    else {

        PROCESS_DEVICEMAP_INFORMATION info;
        BOOL ok = DuplicateHandle(
            CallerProcessHandle, (HANDLE)(ULONG_PTR)req->DirectoryHandle,
            NtCurrentProcess(), &info.Set.DirectoryHandle,
            DIRECTORY_TRAVERSE, FALSE, 0);
        if (! ok)
            status = RtlNtStatusToDosError(GetLastError());
        else {

            status = NtSetInformationProcess(
                        CallerProcessHandle, ProcessDeviceMap,
                        &info, sizeof(info.Set));

            NtClose(info.Set.DirectoryHandle);
        }

        NtClose(CallerProcessHandle);
    }

    return SHORT_REPLY(status);
}


//---------------------------------------------------------------------------
// OpenDeviceMap
//---------------------------------------------------------------------------


MSG_HEADER *ProcessServer::OpenDeviceMap(MSG_HEADER *msg)
{
    //
    // the process may not be able to open the device map it needs.
    // one possible scenario is logging into an Administrator account
    // and then starting a process in a sandbox with Drop Rights.
    // this helper service can open the device map for the caller.
    //

    PROCESS_OPEN_DEVICE_MAP_REQ *req = (PROCESS_OPEN_DEVICE_MAP_REQ *)msg;
    if (req->h.length < sizeof(PROCESS_OPEN_DEVICE_MAP_REQ))
        return SHORT_REPLY(STATUS_INVALID_PARAMETER);

    HANDLE CallerProcessId = (HANDLE)(ULONG_PTR)PipeServer::GetCallerProcessId();

    if (! SbieApi_QueryProcessInfo((HANDLE)(ULONG_PTR)CallerProcessId, 0))
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    NTSTATUS status = STATUS_SUCCESS;
    HANDLE LocalDirectoryHandle;
    UNICODE_STRING objname;
    OBJECT_ATTRIBUTES objattrs;

    RtlInitUnicodeString(&objname, req->DirectoryName);
    InitializeObjectAttributes(
        &objattrs, &objname, OBJ_CASE_INSENSITIVE, NULL, NULL);

    status = NtOpenDirectoryObject(
                &LocalDirectoryHandle, DIRECTORY_TRAVERSE, &objattrs);

    if (NT_SUCCESS(status)) {

        HANDLE CallerProcessHandle = OpenProcess(PROCESS_DUP_HANDLE
                        | PROCESS_VM_OPERATION | PROCESS_VM_WRITE,
                        FALSE, (ULONG)(ULONG_PTR)CallerProcessId);
        if (! CallerProcessHandle)
            status = RtlNtStatusToDosError(GetLastError());
        else {

            HANDLE RemoteDirectoryHandle;
            BOOL ok = DuplicateHandle(
                NtCurrentProcess(), LocalDirectoryHandle,
                CallerProcessHandle, (HANDLE *)&RemoteDirectoryHandle,
                DIRECTORY_TRAVERSE, FALSE, 0);
            if (! ok)
                status = RtlNtStatusToDosError(GetLastError());
            else {

                ok = WriteProcessMemory(
                    CallerProcessHandle, (void *)req->DirectoryHandlePtr,
                    &RemoteDirectoryHandle, sizeof(HANDLE), NULL);
                if (! ok)
                    status = RtlNtStatusToDosError(GetLastError());
            }

            NtClose(CallerProcessHandle);
        }

        NtClose(LocalDirectoryHandle);
    }

    return SHORT_REPLY(status);
}


//---------------------------------------------------------------------------
// RunSandboxedHandler
//---------------------------------------------------------------------------


MSG_HEADER *ProcessServer::RunSandboxedHandler(MSG_HEADER *msg)
{
    //
    // validate request structure
    //

    ULONG err, lvl;

    PROCESS_RUN_SANDBOXED_REQ *req = (PROCESS_RUN_SANDBOXED_REQ *)msg;
    if (req->h.length < sizeof(PROCESS_RUN_SANDBOXED_REQ))
        return SHORT_REPLY(STATUS_INVALID_PARAMETER);

    req->boxname[ARRAYSIZE(req->boxname) - 1] = L'\0';

    WCHAR *cmd = RunSandboxedCopyString(&req->h, req->cmd_ofs, req->cmd_len);
    WCHAR *dir = RunSandboxedCopyString(&req->h, req->dir_ofs, req->dir_len);
    WCHAR *env = RunSandboxedCopyString(&req->h, req->env_ofs, req->env_len);

    PROCESS_INFORMATION piReply;
    memzero(&piReply, sizeof(PROCESS_INFORMATION));

    /*if (env && req->devmap[0]) {

        WCHAR *env2 = RunSandboxedCopyDeviceMap(env, req->devmap[0]);
        HeapFree(GetProcessHeap(), 0, env);
        env = env2;
    }*/

    //
    // execute request, we start by opening the calling process
    //

    if (cmd && dir && env) {

        ULONG CallerPid = PipeServer::GetCallerProcessId();

        HANDLE CallerProcessHandle = OpenProcess(
           PROCESS_QUERY_INFORMATION | PROCESS_DUP_HANDLE, FALSE, CallerPid);

        if (CallerProcessHandle) {

            //
            // if caller is sandboxed, its pid number determines the
            // BoxNameOrModelPid parameter for the API_START_PROCESS
            // call.  a caller outside the sandbox specifies a boxname
            //

            LONG_PTR BoxNameOrModelPid;
            bool CallerInSandbox;
            WCHAR boxname[BOXNAME_COUNT] = { 0 };
            WCHAR sid[96];
            ULONG session_id;
            BOOL FilterHandles = FALSE;
            BOOLEAN host_path_known = FALSE;
            BOOLEAN host_path_result = FALSE;
            PROCESSSERVER_BOX_ENABLED_CACHE_ENTRY* box_enabled_cache = NULL;
            PROCESSSERVER_BREAKOUT_RELEVANCE_CACHE_ENTRY* breakout_relevance_cache = NULL;

            if (SbieApi_QueryProcessInfo((HANDLE)(ULONG_PTR)CallerPid, 0)) {
                CallerInSandbox = true;
                SbieApi_QueryProcess((HANDLE)(ULONG_PTR)CallerPid, boxname, NULL, sid, &session_id);
                BoxNameOrModelPid = -(LONG_PTR)(LONG)CallerPid;
                //if ((req->si_flags & 0x80000000) != 0) { // bsession0 - this is only allowed for unsandboxed processes
                //    lvl = 0xFF;
                //    err = ERROR_NOT_SUPPORTED;
                //    goto end;
                //}
            } else {
                CallerInSandbox = false;
                if (*req->boxname == L'-') {
                    int Pid = _wtoi(req->boxname + 1);
                    SbieApi_QueryProcess((HANDLE)(ULONG_PTR)Pid, boxname, NULL, sid, &session_id);
                    BoxNameOrModelPid = -Pid;
                } else {
                    BoxNameOrModelPid = (LONG_PTR)req->boxname;
                    wcscpy(boxname, req->boxname);
                }
            }

#ifndef DRV_BREAKOUT
            if (CallerInSandbox && wcscmp(req->boxname, L"*UNBOXED*") == 0) {

                //ULONG flags = 0;
                //if (!NT_SUCCESS(SbieApi_Call(API_QUERY_DRIVER_INFO, 2, 0, (ULONG_PTR)&flags)) || (flags & SBIE_FEATURE_FLAG_CERTIFIED) == 0) {
                //    ULONG SessionId = PipeServer::GetCallerSessionId();
                //    const WCHAR* strings[] = { boxname, L"Breakout*", NULL };
                //    SbieApi_LogMsgExt(SessionId, 6004, strings);
                //    lvl = 0x66;
                //    err = ERROR_NOT_SUPPORTED;
                //    goto end;
                //} 

                WCHAR* cmd_start = cmd;
                while (*cmd_start == L' ' || *cmd_start == L'\t')
                    ++cmd_start;

                WCHAR* lpApplicationName = cmd_start;
                WCHAR* ptr = NULL;
                WCHAR saved_sep = L'\0';
                WCHAR* args_start = NULL;

                if (*lpApplicationName == L'\"') {
                    ++lpApplicationName;
                    ptr = wcschr(lpApplicationName, L'\"');
                }
                else {
                    ptr = lpApplicationName;
                    while (*ptr && *ptr != L' ' && *ptr != L'\t')
                        ++ptr;
                }

                if (ptr) {
                    saved_sep = *ptr;
                    *ptr = L'\0'; // end cmd where lpApplicationName ends

                    args_start = ptr;
                    if (saved_sep != L'\0')
                        ++args_start;

                    const WCHAR* docPath = NULL;
                    ULONG docPathLen = 0;
                    if (args_start && *args_start) {
                        WCHAR* arg = args_start;
                        while (*arg == L' ' || *arg == L'\t')
                            ++arg;
                        if (*arg) {
                            const WCHAR* argEnd;
                            if (*arg == L'"') {
                                docPath = arg + 1;
                                argEnd = wcschr(docPath, L'"');
                                if (!argEnd)
                                    argEnd = docPath + wcslen(docPath);
                            }
                            else {
                                docPath = arg;
                                argEnd = docPath;
                                while (*argEnd && *argEnd != L' ' && *argEnd != L'\t')
                                    ++argEnd;
                            }
                            docPathLen = (ULONG)(argEnd - docPath);
                            if (!docPathLen)
                                docPath = NULL;
                        }
                    }

                    WCHAR* lpProgram = wcsrchr(lpApplicationName, L'\\');
                    if (lpProgram) {
                        WCHAR CallerImagePath[MAX_PATH] = { 0 };
                        DWORD CallerImagePathLen = MAX_PATH;
                        const WCHAR* callerProgram = NULL;
                        const WCHAR* callerImageSlash = NULL;
                        ULONG callerImageDirLen = 0;

                        if (QueryFullProcessImageNameW(CallerProcessHandle, 0, CallerImagePath, &CallerImagePathLen)) {
                            callerImageSlash = wcsrchr(CallerImagePath, L'\\');
                            if (callerImageSlash && callerImageSlash[1]) {
                                callerProgram = callerImageSlash + 1;
                                callerImageDirLen = (ULONG)(callerImageSlash - CallerImagePath);
                            } else {
                                callerProgram = NULL;
                            }
                        }

                        const WCHAR* folderScopeImage = callerProgram ? callerProgram : (lpProgram + 1);
                        const BOOLEAN allow_document_breakout = ProcessServer_UseRuleExtensions(boxname) ||
                            (callerProgram && SbieDll_GetSettingsForName_bool(boxname, callerProgram,
                                L"BreakoutDocumentProcess", FALSE));

                        // check if the process/directory is configured for breakout
                        // if its a BreakoutProcess or BreakoutFolder we must also test if the path is not in the sandbox itself
                        //

                        BOOLEAN evaluation_failed = FALSE;
                        BOOLEAN process_disabled_target = FALSE;
                        BOOLEAN folder_disabled_target = FALSE;
                        BOOLEAN document_disabled_target = FALSE;
                        const BOOLEAN breakout_rules_enabled = ProcessServer_AreBreakoutRulesEnabled(boxname);
                        bool breakout_process = false;
                        BOOLEAN breakout_process_has_target = FALSE;
                        BOOLEAN breakout_process_has_priority = FALSE;
                        LONG breakout_process_priority = -1;
                        WCHAR breakout_process_target[BOXNAME_COUNT] = { 0 };

                        if (breakout_rules_enabled) {
                            breakout_process = ProcessServer_GetBreakoutProcessMatch(
                                boxname,
                                lpProgram + 1,
                                lpApplicationName,
                                (ULONG)wcslen(lpApplicationName),
                                breakout_process_target,
                                BOXNAME_COUNT,
                                &breakout_process_has_target,
                                &breakout_process_has_priority,
                                &breakout_process_priority,
                                &evaluation_failed, &process_disabled_target);
                        }
                        if (!breakout_rules_enabled)
                            breakout_process = false;
                        if (breakout_process) {
                            if (!host_path_known) {
                                host_path_result = IsHostPath((HANDLE)(ULONG_PTR)CallerPid, lpApplicationName) ? TRUE : FALSE;
                                host_path_known = TRUE;
                            }
                            breakout_process = host_path_result ? true : false;
                        }
                        if (!breakout_process) {
                            breakout_process_has_target = FALSE;
                            breakout_process_target[0] = L'\0';
                            breakout_process_has_priority = FALSE;
                            breakout_process_priority = -1;
                        }
                        bool breakout_folder = false;
                        BOOLEAN breakout_folder_has_priority = FALSE;
                        LONG breakout_folder_priority = -1;
                        WCHAR breakout_folder_target[BOXNAME_COUNT] = { 0 };
                        if (breakout_rules_enabled) {
                            breakout_folder = ProcessServer_GetBreakoutFolderTarget(
                                boxname,
                                folderScopeImage,
                                lpApplicationName,
                                (ULONG)(lpProgram - lpApplicationName),
                                (HANDLE)(ULONG_PTR)CallerPid,
                                &host_path_known,
                                &host_path_result,
                                breakout_folder_target,
                                BOXNAME_COUNT,
                                &breakout_folder_has_priority,
                                &breakout_folder_priority,
                                &evaluation_failed, &folder_disabled_target);
                        }
                        if (!breakout_rules_enabled)
                            breakout_folder = false;
                        bool breakout_document = false;
                        BOOLEAN breakout_document_has_priority = FALSE;
                        LONG breakout_document_priority = -1;
                        ULONG breakout_document_level = 2;

                        if (allow_document_breakout && breakout_rules_enabled && docPath && docPathLen) {
                            BOOLEAN cand_has_priority = FALSE;
                            LONG cand_priority = -1;
                            ULONG cand_level = 2;
                            BOOLEAN cand_has_target = FALSE;
                            WCHAR cand_target[BOXNAME_COUNT] = { 0 };

                            if (ProcessServer_GetBreakoutDocumentMatch(
                                    boxname,
                                    folderScopeImage,
                                    docPath,
                                    docPathLen,
                                    &cand_has_priority,
                                    &cand_priority,
                                    &cand_has_target,
                                    cand_target,
                                    BOXNAME_COUNT,
                                    &cand_level,
                                    &evaluation_failed, &document_disabled_target)) {
                                breakout_document = true;
                                breakout_document_has_priority = cand_has_priority;
                                breakout_document_priority = cand_priority;
                                breakout_document_level = cand_level;
                            }

                            if (_wcsicmp(folderScopeImage, lpProgram + 1) != 0) {
                                cand_has_priority = FALSE;
                                cand_priority = -1;
                                cand_level = 2;
                                cand_has_target = FALSE;
                                cand_target[0] = L'\0';

                                if (ProcessServer_GetBreakoutDocumentMatch(
                                        boxname,
                                        lpProgram + 1,
                                        docPath,
                                        docPathLen,
                                        &cand_has_priority,
                                        &cand_priority,
                                        &cand_has_target,
                                        cand_target,
                                        BOXNAME_COUNT,
                                        &cand_level,
                                        &evaluation_failed, &document_disabled_target)) {
                                    if (!breakout_document || ProgramControl_ShouldReplaceTargetMatch(
                                            breakout_document ? 1 : 0,
                                            breakout_document_has_priority ? 1 : 0,
                                            breakout_document_priority,
                                            breakout_document_level,
                                            cand_has_priority ? 1 : 0,
                                            cand_priority,
                                            cand_level)) {
                                        breakout_document = true;
                                        breakout_document_has_priority = cand_has_priority;
                                        breakout_document_priority = cand_priority;
                                        breakout_document_level = cand_level;
                                    }
                                }
                            }
                        }

                        if (evaluation_failed) {
                            lvl = 0;
                            err = ERROR_NOT_SUPPORTED;
                            goto end;
                        }

                        // BreakoutDocument may authorize an explicit exe+document
                        // launch, but the executable must independently be host-backed.
                        if (breakout_document) {
                            if (!host_path_known) {
                                host_path_result = IsHostPath((HANDLE)(ULONG_PTR)CallerPid, lpApplicationName) ? TRUE : FALSE;
                                host_path_known = TRUE;
                            }
                            if (!host_path_result) {
                                breakout_document = false;
                                breakout_document_has_priority = FALSE;
                                breakout_document_priority = -1;
                            }
                        }

                        // Check eligible source matches before any ordinary breakout or Force destination wins.
                        if ((breakout_process && process_disabled_target) ||
                                (breakout_folder && folder_disabled_target) ||
                                (breakout_document && document_disabled_target)) {
                            lvl = 0;
                            err = ERROR_NOT_SUPPORTED;
                            goto end;
                        }

                        if (breakout_process || breakout_folder || breakout_document) {

                            //
                            // this is a breakout process, it is allowed to leave the sandbox
                            //

                            WCHAR SourceBox[BOXNAME_COUNT];
                            wcscpy(SourceBox, boxname);
                            ULONG CallerProcessFlags = (ULONG)SbieApi_QueryProcessInfo((HANDLE)(ULONG_PTR)CallerPid, 0);

                            // Extract breakout priority for numeric arbitration.
                            // Must be done before the ForceChildren check so the priority can influence it.
                            BOOLEAN breakout_has_priority = FALSE;
                            LONG breakout_priority = -1;

                            if (breakout_process_has_priority || breakout_folder_has_priority) {
                                if (breakout_process_has_priority && breakout_folder_has_priority)
                                    breakout_priority = (breakout_process_priority < breakout_folder_priority) ? breakout_process_priority : breakout_folder_priority;
                                else if (breakout_process_has_priority)
                                    breakout_priority = breakout_process_priority;
                                else
                                    breakout_priority = breakout_folder_priority;

                                breakout_has_priority = TRUE;
                            }

                            if (breakout_document_has_priority && (!breakout_has_priority || breakout_document_priority < breakout_priority)) {
                                breakout_has_priority = TRUE;
                                breakout_priority = breakout_document_priority;
                            }

                            // Recover priorities only from the caller and its same-box lineage.
                            if (CallerInSandbox && ProcessServer_AreForceRulesEnabled(SourceBox)) {
                                BOOLEAN inspection_complete = FALSE;
                                BOOLEAN evaluation_failed = FALSE;
                                BOOLEAN source_fc_has_priority = FALSE;
                                LONG source_fc_priority = -1;
                                BOOLEAN source_fc_match = ProcessServer_QueryForceChildrenLineage(
                                    SourceBox, CallerPid, &inspection_complete,
                                    &source_fc_has_priority, &source_fc_priority, &evaluation_failed);

                                if (evaluation_failed) {
                                    lvl = 0;
                                    err = ERROR_NOT_SUPPORTED;
                                    goto end;
                                }

                                if ((CallerProcessFlags & SBIE_FLAG_FORCED_CHILD_PROCESS) &&
                                    (!inspection_complete || !source_fc_match)) {
                                    // The inherited flag remains authoritative if lineage is unavailable.
                                    source_fc_match = TRUE;
                                    source_fc_has_priority = TRUE;
                                    source_fc_priority = 0;
                                }

                                if (source_fc_match && !SbiePolicy_ShouldPrioritizeBreakout(
                                        FALSE,
                                        source_fc_has_priority ? 1 : 0,
                                        source_fc_priority,
                                        breakout_has_priority ? 1 : 0,
                                        breakout_priority)) {
                                    lvl = 0;
                                    err = ERROR_NOT_SUPPORTED;
                                    goto end;
                                }
                            }

                            BoxNameOrModelPid = 0;
                            FilterHandles = TRUE;

                            //
                            // check if it should end up in another box
                            //

                            bool explicit_target_invalid = false;

                            if (BoxNameOrModelPid == 0) {
                                WCHAR BoxName[BOXNAME_COUNT];
                                int index = -1;
                                BOOLEAN have_force_winner = FALSE;
                                BOOLEAN winner_source_equals = FALSE;
                                BOOLEAN winner_has_priority = FALSE;
                                LONG winner_priority = -1;
                                BOOLEAN source_use_rule_extensions = ProcessServer_UseRuleExtensions(SourceBox);
                                WCHAR winner_box[BOXNAME_COUNT] = { 0 };
                                BOOLEAN have_breakout_target = FALSE;
                                BOOLEAN breakout_target_has_priority = FALSE;
                                LONG breakout_target_priority = -1;
                                WCHAR breakout_target_box[BOXNAME_COUNT] = { 0 };

                                while (1) {
                                    SBIE_POLICY_DECISION decision;
                                    BOOLEAN force_process_match = FALSE;
                                    BOOLEAN force_folder_match = FALSE;
                                    BOOLEAN force_children_match = FALSE;
                                    BOOLEAN force_process_has_priority = FALSE;
                                    LONG force_process_priority = -1;
                                    BOOLEAN force_folder_has_priority = FALSE;
                                    LONG force_folder_priority = -1;
                                    BOOLEAN force_children_has_priority = FALSE;
                                    LONG force_children_priority = -1;
                                    BOOLEAN force_has_priority = FALSE;
                                    LONG force_priority = -1;
                                    BOOLEAN source_equals_candidate_box;
                                    BOOLEAN candidate_force_rules_enabled;
                                    BOOLEAN candidate_use_rule_extensions;
                                    BOOLEAN candidate_breakout_process;
                                    BOOLEAN candidate_breakout_folder;
                                    BOOLEAN candidate_breakout_document;
                                    BOOLEAN candidate_breakout_has_target;
                                    BOOLEAN candidate_breakout_has_priority;
                                    LONG candidate_breakout_priority;
                                    WCHAR candidate_target_box[BOXNAME_COUNT] = { 0 };

                                    index = SbieApi_EnumBoxesEx(index, BoxName, TRUE);
                                    if (index == -1)
                                        break;
                                    if (!NT_SUCCESS(ProcessServer_IsBoxEnabledCached(BoxName, sid, session_id, &box_enabled_cache)))
                                        continue;

                                    source_equals_candidate_box = (_wcsicmp(SourceBox, BoxName) == 0) ? TRUE : FALSE;
                                    candidate_force_rules_enabled = ProcessServer_AreForceRulesEnabled(BoxName);
                                    candidate_use_rule_extensions = ProcessServer_UseRuleExtensionsForCandidate(
                                        source_use_rule_extensions,
                                        BoxName);

                                    if (candidate_force_rules_enabled) {
                                        BOOLEAN evaluation_failed = FALSE;
                                        force_process_match = ProcessServer_GetForceProcessMatch(
                                            BoxName,
                                            lpProgram + 1,
                                            lpApplicationName,
                                            (ULONG)wcslen(lpApplicationName),
                                            candidate_use_rule_extensions,
                                            &force_process_has_priority,
                                            &force_process_priority,
                                            &evaluation_failed);
                                        force_folder_match = ProcessServer_GetForceFolderMatch(
                                            BoxName,
                                            folderScopeImage,
                                            lpApplicationName,
                                            (ULONG)(lpProgram - lpApplicationName),
                                            candidate_use_rule_extensions,
                                            &force_folder_has_priority,
                                            &force_folder_priority,
                                            &evaluation_failed) ? TRUE : FALSE;

                                        if (callerProgram && callerImageDirLen) {
                                            force_children_match = ProcessServer_CheckForceChildrenMatch(
                                                BoxName,
                                                callerProgram,
                                                CallerImagePath,
                                                callerImageDirLen,
                                                candidate_use_rule_extensions,
                                                &force_children_has_priority,
                                                &force_children_priority,
                                                &evaluation_failed);
                                        }

                                        if (evaluation_failed) {
                                            lvl = 0;
                                            err = ERROR_NOT_SUPPORTED;
                                            goto end;
                                        }
                                    }

                                    // Extract best force priority: ForceProcess by name/path, ForceFolder by path,
                                    // and ForceChildren by caller image/name.
                                    if (force_process_match && force_process_has_priority) {
                                        force_has_priority = TRUE;
                                        force_priority = force_process_priority;
                                    }
                                    if (force_folder_match && force_folder_has_priority &&
                                        (!force_has_priority || force_folder_priority < force_priority)) {
                                        force_has_priority = TRUE;
                                        force_priority = force_folder_priority;
                                    }
                                    if (force_children_match && force_children_has_priority && (!force_has_priority || force_children_priority < force_priority)) {
                                        force_has_priority = TRUE;
                                        force_priority = force_children_priority;
                                    }

                                    if (!source_use_rule_extensions) {
                                        // Legacy mode: keep breakout evaluation scoped to the source box.
                                        // Other candidate boxes are force-only candidates.
                                        candidate_breakout_process = source_equals_candidate_box ? breakout_process : FALSE;
                                        candidate_breakout_folder = source_equals_candidate_box ? breakout_folder : FALSE;
                                        candidate_breakout_document = source_equals_candidate_box ? breakout_document : FALSE;
                                        candidate_breakout_has_target = FALSE;
                                        candidate_target_box[0] = L'\0';
                                        candidate_breakout_has_priority = FALSE;
                                        candidate_breakout_priority = -1;
                                    }
                                    else {
                                        // Stage 1 (cheap): evaluate force-side match set first.
                                        // If no force rule matched and the candidate has no breakout
                                        // settings at all, stage 2 breakout evaluation cannot affect
                                        // the outcome for this candidate.
                                        if (!force_process_match && !force_folder_match && !force_children_match) {
                                            if (!ProcessServer_HasBreakoutRulesCached(BoxName, &breakout_relevance_cache))
                                                continue;
                                        }

                                        // Stage 2 (expensive): full breakout-side evaluation only
                                        // for candidates that can influence final routing.
                                        if (!ProcessServer_GetBreakoutState(
                                            BoxName,
                                            CallerPid,
                                            lpProgram + 1,
                                            folderScopeImage,
                                            lpApplicationName,
                                            (ULONG)(lpProgram - lpApplicationName),
                                            docPath,
                                            docPathLen,
                                            allow_document_breakout,
                                            &breakout_relevance_cache,
                                            &host_path_known,
                                            &host_path_result,
                                            &candidate_breakout_process,
                                            &candidate_breakout_folder,
                                            &candidate_breakout_document,
                                            &candidate_breakout_has_target,
                                            candidate_target_box,
                                            BOXNAME_COUNT,
                                            &candidate_breakout_has_priority,
                                            &candidate_breakout_priority)) {
                                            lvl = 0;
                                            err = ERROR_NOT_SUPPORTED;
                                            goto end;
                                        }
                                    }

                                    decision = ProcessServer_ResolveProcessPolicy(
                                        FALSE,
                                        source_equals_candidate_box,
                                        force_process_match,
                                        force_folder_match,
                                        force_children_match,
                                        candidate_breakout_process,
                                        candidate_breakout_folder,
                                        candidate_breakout_document,
                                        candidate_breakout_has_target,
                                        force_has_priority,
                                        force_priority,
                                        candidate_breakout_has_priority,
                                        candidate_breakout_priority);

                                    if (decision == SBIE_DECISION_BREAKOUT_TARGET_BOX) {
                                        if (!NT_SUCCESS(ProcessServer_IsBoxEnabledCached(candidate_target_box, sid, session_id, &box_enabled_cache))) {
                                            explicit_target_invalid = true;
                                            continue;
                                        }

                                        if (_wcsicmp(SourceBox, candidate_target_box) == 0) {
                                            explicit_target_invalid = true;
                                            continue;
                                        }

                                        if (ProgramControl_ShouldReplacePriorityWinner(
                                                have_breakout_target ? 1 : 0,
                                                breakout_target_has_priority ? 1 : 0,
                                                breakout_target_priority,
                                                candidate_breakout_has_priority ? 1 : 0,
                                                candidate_breakout_priority)) {
                                            have_breakout_target = TRUE;
                                            breakout_target_has_priority = candidate_breakout_has_priority;
                                            breakout_target_priority = candidate_breakout_priority;
                                            wcscpy(breakout_target_box, candidate_target_box);
                                        }

                                        // Continue enumeration so a force winner or a
                                        // stronger TargetBox candidate can participate in
                                        // the final arbitration below.
                                        continue;
                                    }

                                    if (decision == SBIE_DECISION_FORCE_SAME_BOX ||
                                        decision == SBIE_DECISION_FORCE_OTHER_BOX) {

                                        if (ProcessServer_UpdateForceWinnerAndCheckStop(
                                                source_use_rule_extensions,
                                                source_equals_candidate_box,
                                                force_has_priority,
                                                force_priority,
                                                BoxName,
                                                &have_force_winner,
                                                &winner_source_equals,
                                                &winner_has_priority,
                                                &winner_priority,
                                                winner_box)) {
                                            break;
                                        }
                                    }
                                }

                                if (BoxNameOrModelPid == 0 && source_use_rule_extensions) {
                                    BOOLEAN source_breakout_has_target = FALSE;
                                    BOOLEAN source_breakout_has_priority = FALSE;
                                    LONG source_breakout_priority = -1;
                                    WCHAR source_target_box[BOXNAME_COUNT] = { 0 };

                                    if (!ProcessServer_GetBreakoutState(
                                        SourceBox,
                                        CallerPid,
                                        lpProgram + 1,
                                        folderScopeImage,
                                        lpApplicationName,
                                        (ULONG)(lpProgram - lpApplicationName),
                                        docPath,
                                        docPathLen,
                                        allow_document_breakout,
                                        &breakout_relevance_cache,
                                        &host_path_known,
                                        &host_path_result,
                                        NULL,
                                        NULL,
                                        NULL,
                                        &source_breakout_has_target,
                                        source_target_box,
                                        BOXNAME_COUNT,
                                        &source_breakout_has_priority,
                                        &source_breakout_priority)) {
                                        lvl = 0;
                                        err = ERROR_NOT_SUPPORTED;
                                        goto end;
                                    }

                                    if (source_breakout_has_target) {
                                        if (!NT_SUCCESS(ProcessServer_IsBoxEnabledCached(source_target_box, sid, session_id, &box_enabled_cache)) ||
                                                _wcsicmp(SourceBox, source_target_box) == 0) {
                                            explicit_target_invalid = true;
                                        }
                                        else if (ProgramControl_ShouldReplacePriorityWinner(
                                                have_breakout_target ? 1 : 0,
                                                breakout_target_has_priority ? 1 : 0,
                                                breakout_target_priority,
                                                source_breakout_has_priority ? 1 : 0,
                                                source_breakout_priority)) {
                                            have_breakout_target = TRUE;
                                            breakout_target_has_priority = source_breakout_has_priority;
                                            breakout_target_priority = source_breakout_priority;
                                            wcscpy(breakout_target_box, source_target_box);
                                        }
                                    }
                                }

                                // Resolve the best force and TargetBox candidates only
                                // after enumeration. A force match from an earlier box
                                // must not overwrite a stronger explicit target.
                                BOOLEAN breakout_target_wins = have_breakout_target;
                                if (have_force_winner && have_breakout_target) {
                                    breakout_target_wins = SbiePolicy_ShouldPrioritizeBreakout(
                                        FALSE,
                                        winner_has_priority ? 1 : 0,
                                        winner_priority,
                                        breakout_target_has_priority ? 1 : 0,
                                        breakout_target_priority) ? TRUE : FALSE;
                                }

                                if (breakout_target_wins) {
                                    BoxNameOrModelPid = (LONG_PTR)boxname;
                                    wcscpy(boxname, breakout_target_box);
                                }
                                else if (have_force_winner) {
                                    if (winner_source_equals) {

                                        // Deny breakout; DLL will create the process normally in the sandbox.
                                        lvl = 0;
                                        err = ERROR_NOT_SUPPORTED;
                                        goto end;
                                    }

                                    // Force to the selected other box.
                                    BoxNameOrModelPid = (LONG_PTR)boxname;
                                    wcscpy(boxname, winner_box);
                                }

                                // If an explicit breakout target is configured but invalid,
                                // deny breakout and take the normal boxed process creation route.
                                if (BoxNameOrModelPid == 0 && explicit_target_invalid) {
                                    lvl = 0;
                                    err = ERROR_NOT_SUPPORTED;
                                    goto end;
                                }

                            }

                        }
                    }
                    // restore cmd
                    *ptr = saved_sep;
                }
            }
#endif

            HANDLE PrimaryTokenHandle = RunSandboxedGetToken(
                        CallerProcessHandle, CallerInSandbox, boxname, cmd, (HANDLE)(ULONG_PTR)CallerPid);

            if (PrimaryTokenHandle) {

                //
                // copy STARTUPINFO parameters from caller
                //

                STARTUPINFO si;
                PROCESS_INFORMATION pi;

                memzero(&pi, sizeof(PROCESS_INFORMATION));
                memzero(&si, sizeof(STARTUPINFO));
                si.cb = sizeof(STARTUPINFO);
                si.dwFlags = req->si_flags;
                si.wShowWindow = (USHORT)req->si_show_window;

                //
                // notify the driver and start the new process, then
                // duplicate the handle into the caller process
                //

                if (RunSandboxedStartProcess(
                        PrimaryTokenHandle, BoxNameOrModelPid,
                        cmd, dir, env, &FilterHandles, req->creation_flags, &si, &pi)) {

                    if (RunSandboxedDupAndCloseHandles(
                            CallerProcessHandle, FilterHandles, req->creation_flags,
                            &pi, &piReply)) {

                        err = 0;
                        lvl = 0;

                    } else {

                        err = GetLastError();
                        lvl = 0x55;
                    }

                } else {

                    err = GetLastError();
                    lvl = 0x44;
                }

                CloseHandle(PrimaryTokenHandle);

            } else {

                err = GetLastError();
                lvl = 0x33;
            }

        end:
            ProcessServer_FreeBreakoutRelevanceCache(breakout_relevance_cache);
            ProcessServer_FreeBoxEnabledCache(box_enabled_cache);
            CloseHandle(CallerProcessHandle);

        } else {

            err = GetLastError();
            lvl = 0x22;
        }

    } else {

        err = ERROR_INVALID_PARAMETER;
        lvl = 0x11;
    }

    //
    // finish
    //

    if (env)
        HeapFree(GetProcessHeap(), 0, env);
    if (dir)
        HeapFree(GetProcessHeap(), 0, dir);
    if (cmd)
        HeapFree(GetProcessHeap(), 0, cmd);

    if (lvl) {

        bool show_msg = true;
        if (lvl == 0x44 && (err == ERROR_COUNTER_TIMEOUT))
            show_msg = false;

        if (show_msg) {
            ULONG SessionId = PipeServer::GetCallerSessionId();
            SbieApi_LogEx(SessionId, 2337, L"[%02X / %d]", lvl, err);
        }
    }

    PROCESS_RUN_SANDBOXED_RPL *rpl = (PROCESS_RUN_SANDBOXED_RPL *)
                            LONG_REPLY(sizeof(PROCESS_RUN_SANDBOXED_RPL));
    if (rpl) {
        rpl->h.status    = err;
        rpl->hProcess    = (ULONG64)(ULONG_PTR)piReply.hProcess;
        rpl->hThread     = (ULONG64)(ULONG_PTR)piReply.hThread;
        rpl->dwProcessId = piReply.dwProcessId;
        rpl->dwThreadId  = piReply.dwThreadId;
    }
    return (MSG_HEADER *)rpl;
}


//---------------------------------------------------------------------------
// RunSandboxedCopyString
//---------------------------------------------------------------------------


WCHAR *ProcessServer::RunSandboxedCopyString(
    MSG_HEADER *msg, ULONG ofs, ULONG len)
{
    len *= sizeof(WCHAR);

    if (    ofs         <= PIPE_MAX_DATA_LEN
        &&  len         <= PIPE_MAX_DATA_LEN
        &&  (ofs + len) <= msg->length) {

        WCHAR *buffer = (WCHAR *)HeapAlloc(GetProcessHeap(), 0, len + 4);
        if (buffer) {

            if (len)
                memcpy(buffer, (UCHAR *)msg + ofs, len);
            buffer[len / sizeof(WCHAR)] = L'\0';

            return buffer;
        }
    }

    return NULL;
}


//---------------------------------------------------------------------------
// RunSandboxedCopyDeviceMap
//---------------------------------------------------------------------------


/*WCHAR *ProcessServer::RunSandboxedCopyDeviceMap(
    const WCHAR *env, const WCHAR *devmap)
{
    // see also core/dll/file_init.c
    const WCHAR *_ENV_VAR_DEV_MAP = L"00000000_" SBIE L"_DEVICE_MAP";

    ULONG env_len = 0;
    const WCHAR *env_ptr = env;
    while (*env_ptr) {
        env_len += wcslen(env_ptr) + 1;
        env_ptr += env_len;
    }
    ++env_len;

    ULONG env_var_name_len = wcslen(_ENV_VAR_DEV_MAP);
    ULONG env_var_data_len = wcslen(devmap);

    ULONG env2_len = env_var_name_len + env_var_data_len + 8 + env_len;
    WCHAR *env2 = HeapAlloc(GetProcessHeap(), 0, env2_len * sizeof(WCHAR));
    if (env2) {

        WCHAR *env2_ptr = env2;
        wmemcpy(env2_ptr, _ENV_VAR_DEV_MAP, env_var_name_len);
        env2_ptr += env_var_name_len;
        *env2_ptr = L'=';
    }

    return env2;
}*/


//---------------------------------------------------------------------------
// ProcessServer__RunRpcssAsSystem
//---------------------------------------------------------------------------


bool ProcessServer__RunRpcssAsSystem(const WCHAR* boxname, BOOLEAN CompartmentMode)
{
    if (SbieApi_QueryConfBool(boxname, L"RunRpcssAsSystem", FALSE))
        return true;
    // OriginalToken BEGIN
    if (CompartmentMode || SbieApi_QueryConfBool(boxname, L"OriginalToken", FALSE)) {
    // OriginalToken END
    
        //
        // if we run MSIServer as system we need to run the sandboxed Rpcss as system to or else it will fail
        //

        if (SbieApi_QueryConfBool(boxname, L"MsiInstallerExemptions", FALSE) || SbieApi_QueryConfBool(boxname, L"RunServicesAsSystem", FALSE))
            return TRUE;
    }
    return FALSE;
}


//---------------------------------------------------------------------------
// RunSandboxedGetToken
//---------------------------------------------------------------------------


HANDLE ProcessServer::RunSandboxedGetToken(
    HANDLE CallerProcessHandle, bool CallerInSandbox, const WCHAR *boxname, const WCHAR* cmd, HANDLE CallerPid)
{
    const ULONG TOKEN_RIGHTS = TOKEN_QUERY          | TOKEN_DUPLICATE
                             | TOKEN_ADJUST_DEFAULT | TOKEN_ADJUST_SESSIONID
                             | TOKEN_ADJUST_GROUPS  | TOKEN_ASSIGN_PRIMARY;

    HANDLE OldTokenHandle = NULL;
    HANDLE NewTokenHandle;
    ULONG LastError;
    BOOL ok;
    bool ShouldAdjustSessionId = true;
    bool ShouldAdjustDacl = false;

    ULONG64 ProcessFlags = SbieApi_QueryProcessInfo(CallerPid, 0);
    BOOLEAN CompartmentMode = (ProcessFlags & SBIE_FLAG_APP_COMPARTMENT) != 0;

    if (CallerInSandbox) {

        if ((wcscmp(cmd, L"*RPCSS*") == 0 /* || wcscmp(cmd, L"*DCOM*") == 0 */)) {
            
            if (ProcessServer__RunRpcssAsSystem(boxname, CompartmentMode)) {

                //
                // use our system token
                //

                ok = OpenProcessToken(
                    GetCurrentProcess(), TOKEN_RIGHTS, &OldTokenHandle);

                ShouldAdjustDacl = true;
            }
            else {

                //
                // use the session token
                //

                ULONG SessionId = PipeServer::GetCallerSessionId();

                ok = WTSQueryUserToken(SessionId, &OldTokenHandle);

                ShouldAdjustSessionId = false;
            }

            if (! ok)
                return NULL;

        }
        else
        // OriginalToken BEGIN
        if (!CompartmentMode && !SbieApi_QueryConfBool(boxname, L"OriginalToken", FALSE))
        // OriginalToken END
        {
            //
            // use its thread token
            //

            HANDLE ThreadHandle = OpenThread(THREAD_QUERY_INFORMATION, FALSE,
                                            PipeServer::GetCallerThreadId());
            if (! ThreadHandle)
                return NULL;

            ok = OpenThreadToken(
                        ThreadHandle, TOKEN_RIGHTS, TRUE, &OldTokenHandle);
            LastError = GetLastError();

            CloseHandle(ThreadHandle);

            if (! ok) {
                SetLastError(LastError);
                return NULL;
            }

        }
    }
    else
    {
        typedef LONG (WINAPI *P_GetApplicationUserModelId)(
                HANDLE hProcess, UINT32 * applicationUserModelIdLength, PWSTR applicationUserModelId);

        static P_GetApplicationUserModelId pGetApplicationUserModelId = (P_GetApplicationUserModelId)-1;
        if ((UINT_PTR)pGetApplicationUserModelId == -1)
            pGetApplicationUserModelId = (P_GetApplicationUserModelId)GetProcAddress(_Kernel32, "GetApplicationUserModelId");
         
        if (pGetApplicationUserModelId) {
        
            //
            // when the calling application is a modern app, we can't use its token
            //

            UINT32 length = 0;
            LONG rc = pGetApplicationUserModelId(CallerProcessHandle, &length, NULL);
            if (rc != APPMODEL_ERROR_NO_APPLICATION)
            {
                //
                // use session token
                //

                ULONG SessionId = PipeServer::GetCallerSessionId();

                ok = WTSQueryUserToken(SessionId, &OldTokenHandle);

                if (!ok)
                    return NULL;

                ShouldAdjustSessionId = false;
            }
        }
    }

    if (! OldTokenHandle) {

        //
        // caller is not sandboxed, or a sandboxed caller did not ask
        // for a special token, so use process token
        //

        ok = OpenProcessToken(
                    CallerProcessHandle, TOKEN_RIGHTS, &OldTokenHandle);
        if (! ok)
            return NULL;
    }

    //
    // duplicate the token into a new primary token,
    // then adjust session and default DACL
    //

    ok = DuplicateTokenEx(OldTokenHandle, TOKEN_ADJUST_PRIVILEGES | TOKEN_RIGHTS, NULL,
                          SecurityIdentification, TokenPrimary,
                          &NewTokenHandle);
    if (! ok)
        NewTokenHandle = NULL;

    if (ok && ShouldAdjustSessionId) {

        ULONG SessionId = PipeServer::GetCallerSessionId();
        ok = SetTokenInformation(NewTokenHandle, TokenSessionId,
                                 &SessionId, sizeof(ULONG));
    }

    if (ok && ShouldAdjustDacl) {

        //
        // if caller is sandboxed and asked for a system token,
        // then we want to adjust the DACL in the new token
        //

		//if (SbieApi_QueryConfBool(boxname, L"ExposeBoxedSystem", FALSE))
		//	ok = RunSandboxedSetDacl(CallerProcessHandle, NewTokenHandle, GENERIC_ALL, TRUE);
        //else if (SbieApi_QueryConfBool(boxname, L"AdjustBoxedSystem", TRUE))
            // OriginalToken BEGIN
            if(!CompartmentMode && !SbieApi_QueryConfBool(boxname, L"OriginalToken", FALSE))
            // OriginalToken END
			ok = RunSandboxedSetDacl(CallerProcessHandle, NewTokenHandle, GENERIC_READ, FALSE);
    
        if (ok && SbieApi_QueryConfBool(boxname, L"StripSystemPrivileges", TRUE)) {

            ok = RunSandboxedStripPrivileges(NewTokenHandle);
        }
    }

    if (! ok) {
        LastError = GetLastError();
        if (NewTokenHandle) {
            CloseHandle(NewTokenHandle);
            NewTokenHandle = NULL;
        }
    }

    CloseHandle(OldTokenHandle);

    if (! ok)
        SetLastError(LastError);

    return NewTokenHandle;
}


//---------------------------------------------------------------------------
// RunSandboxedSetDacl
//---------------------------------------------------------------------------


BOOL ProcessServer::RunSandboxedSetDacl(
    HANDLE CallerProcessHandle, HANDLE NewTokenHandle, DWORD AccessMask, bool useUserSID, HANDLE idProcess)
{
    static UCHAR AnonymousLogonSid[12] = {
        1,                                      // Revision
        1,                                      // SubAuthorityCount
        0,0,0,0,0,5, // SECURITY_NT_AUTHORITY   // IdentifierAuthority
        SECURITY_ANONYMOUS_LOGON_RID,0,0,0      // SubAuthority
    };

    extern UCHAR SandboxieSid[12];

    ULONG LastError;
	HANDLE hToken;
	ULONG len;
    BOOL ok;

    //
    // When SbieSvc launches a service process as SYSTEM, make sure the
    // default DACL of the new process includes the caller's SID.  This
    // resolves a problem where a client MsiExec invokes the service
    // MsiExec, which in turn invokes a custom action MsiExec process,
    // and the client MsiExec fails to open the custom action process.
    //

    UCHAR *WorkSpace = (UCHAR *)HeapAlloc(GetProcessHeap(), 0, 8192);
    if (! WorkSpace)
        return FALSE;

	TOKEN_GROUPS	   *pLogOn = (TOKEN_GROUPS *)WorkSpace;
    TOKEN_USER         *pUser = (TOKEN_USER *)WorkSpace;
    TOKEN_DEFAULT_DACL *pDacl = (TOKEN_DEFAULT_DACL *)(WorkSpace + 512);
	PSID pSid;

    //
    // get the token for the calling process, extract the user SID
    //

    

    ok = OpenProcessToken(CallerProcessHandle, TOKEN_QUERY, &hToken);
    LastError = GetLastError();

    if (! ok)
        goto finish;

	if (useUserSID)
	{
		ok = GetTokenInformation(hToken, TokenUser, pUser, 512, &len);
		LastError = GetLastError();

        if (ok && idProcess != NULL) // this is used when starting a service
        {
            //
            // in Sandboxie version 4, the primary process token is going to be
            // the anonymous token which isn't very useful here, so get the
            // textual SID string and convert it into a SID value
            //

            //
            // since Sandboxie version 5.57 instead of using the anonymous SID 
            // we can use box specific custom SIDs,
            // when comparing we skip the revision and the SubAuthorityCount
            // also we compare only the domain portion of the SID as the rest 
            // will be different for each box
            //
           
            if (memcmp(pUser->User.Sid, AnonymousLogonSid, sizeof(AnonymousLogonSid)) == 0
             || memcmp(((UCHAR*)pUser->User.Sid) + 2, SandboxieSid, 10) == 0) {

                PSID TempSid;
                WCHAR SidString[96];
                SbieApi_QueryProcess(idProcess, NULL, NULL, SidString, NULL);
                if (SidString[0]) {
                    if (ConvertStringSidToSid(SidString, &TempSid)) {
                        memcpy(pUser + 1, TempSid, GetLengthSid(TempSid));
                        pUser->User.Sid = (PSID)(pUser + 1);
                        LocalFree(TempSid);
                    }
                }
            }
        }

		pSid = pUser->User.Sid;
	}
	else
	{
		ok = GetTokenInformation(hToken, TokenLogonSid, pLogOn, 512, &len);
		LastError = GetLastError();

		pSid = pLogOn->Groups[0].Sid; // use the LogonSessionId token
	}

    CloseHandle(hToken);

    if (! ok)
        goto finish;

    //
    // extract the default DACL, update it and store it back
    //

    ok = GetTokenInformation(
            NewTokenHandle, TokenDefaultDacl, pDacl, (8192 - 512), &len);
    LastError = GetLastError();

    if (! ok)
        goto finish;

    PACL pAcl = pDacl->DefaultDacl;

    pAcl->AclSize += sizeof(ACCESS_ALLOWED_ACE)
                   - sizeof(DWORD)              // minus SidStart member
                   + (WORD)GetLengthSid(pSid);

    AddAccessAllowedAce(pAcl, ACL_REVISION, AccessMask, pSid);

    ok = SetTokenInformation(
            NewTokenHandle, TokenDefaultDacl, pDacl, (8192 - 512));
    LastError = GetLastError();

    //
    // finish
    //

finish:

    HeapFree(GetProcessHeap(), HEAP_GENERATE_EXCEPTIONS, WorkSpace);

    if (! ok)
        SetLastError(LastError);
    return ok;
}


//---------------------------------------------------------------------------
// RunSandboxedStripPrivilege
//---------------------------------------------------------------------------


BOOL ProcessServer::RunSandboxedStripPrivilege(HANDLE NewTokenHandle, LPCWSTR lpName)
{
    LUID luid;

    if (!LookupPrivilegeValue(NULL, lpName, &luid))
        return FALSE;

    TOKEN_PRIVILEGES NewState;
    NewState.PrivilegeCount = 1;
    NewState.Privileges[0].Luid = luid;
    NewState.Privileges[0].Attributes = SE_PRIVILEGE_REMOVED; // Note: A once removed pivilege can not be re added!

    NTSTATUS status = NtAdjustPrivilegesToken(NewTokenHandle, FALSE, &NewState, sizeof(NewState), (PTOKEN_PRIVILEGES)NULL, 0);

    return NT_SUCCESS(status); // STATUS_SUCCESS or STATUS_NOT_ALL_ASSIGNED when the privilege wasn't there in the first place, which is also passes NT_SUCCESS
}


//---------------------------------------------------------------------------
// RunSandboxedStripPrivilege
//---------------------------------------------------------------------------


BOOL ProcessServer::RunSandboxedStripPrivileges(HANDLE NewTokenHandle)
{
    BOOLEAN ok = RunSandboxedStripPrivilege(NewTokenHandle, SE_TCB_NAME);           // security critical
    if (ok) ok = RunSandboxedStripPrivilege(NewTokenHandle, SE_CREATE_TOKEN_NAME);  // usually not held, but in case
    //if (ok) ok = RunSandboxedStripPrivilege(NewTokenHandle, SE_ASSIGNPRIMARYTOKEN_NAME);
    return ok;
}


//---------------------------------------------------------------------------
// RunSandboxedStartProcess
//---------------------------------------------------------------------------


BOOL ProcessServer::RunSandboxedStartProcess(
    HANDLE PrimaryTokenHandle, LONG_PTR BoxNameOrModelPid,
    WCHAR *cmd, const WCHAR *dir, WCHAR *env, 
    BOOL* FilterHandles, ULONG crflags,
    STARTUPINFO *si, PROCESS_INFORMATION *pi)
{
    HANDLE ImpersonationTokenHandle = NULL;
    ULONG LastError;
    BOOL ok = TRUE;
    bool CmdAltered = false;
    bool StartProgramInSandbox = true;
    bool FakeAdmin = false;

    if (crflags & CREATE_SECURE_PROCESS)
    {
        FakeAdmin = true;
        crflags &= ~CREATE_SECURE_PROCESS;
    }

    //
    // create the new process in the target session using the token handle
    //

    ULONG crflags2 = crflags & (CREATE_NO_WINDOW | CREATE_SUSPENDED
                |   HIGH_PRIORITY_CLASS | ABOVE_NORMAL_PRIORITY_CLASS
                |   BELOW_NORMAL_PRIORITY_CLASS | IDLE_PRIORITY_CLASS
                |   CREATE_UNICODE_ENVIRONMENT);
    if (crflags2 != crflags) {

        ok = FALSE;
        LastError = ERROR_INVALID_PARAMETER;
        
    } else {

        // RunSandboxedDupAndCloseHandles will un-suspend if necessary
        crflags2 |= CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT;

        const WCHAR* service = NULL;

#ifndef DRV_BREAKOUT
        if (BoxNameOrModelPid == 0) { // breakout process
            StartProgramInSandbox = false;
            *FilterHandles = TRUE;
        } else
#endif

        // check if special request to run Start.exe outside the sandbox
        if (wcscmp(cmd, L"*COMSRV*") == 0 && BoxNameOrModelPid < 0) {
            cmd = RunSandboxedComServer((ULONG) -BoxNameOrModelPid);
            if (! cmd) {
                SetLastError(ERROR_ACCESS_DENIED);
                return FALSE;
            }
            dir = NULL;
            CmdAltered = true;
            StartProgramInSandbox = false;
            *FilterHandles = TRUE;
        }

        // check if we are starting rpcss or dcomlaunch
        else if ((service = wcscmp(cmd, L"*RPCSS*") == 0 ? L"RpcSs" : NULL, service) 
              /*|| (service = wcscmp(cmd, L"*DCOM*") == 0 ? L"DcomLaunch" : NULL, service)*/) {
            WCHAR program[64];
            wcscpy(program, SANDBOXIE);
            wcscat(program, service);
            wcscat(program, L".exe");

            WCHAR homedir[MAX_PATH];
            SbieApi_GetHomePath(NULL, 0, homedir, MAX_PATH);

            cmd = (WCHAR *)HeapAlloc(GetProcessHeap(), 0, 512 * sizeof(WCHAR));
            if (! cmd) {
                SetLastError(ERROR_ACCESS_DENIED);
                return FALSE;
            }
            _snwprintf(cmd, 512, L"\"%s\\%s\"", homedir, program);
            dir = NULL;
            CmdAltered = true;
        }

        // for certain usecases it may be desirable to run a sandbox in session 0
        // to start a process in that session we use a unused flag bit in STARTUPINFOW::dwFlags
        // if this bit is set we start a process based on our SYSTEM own token, security whise this is
        // similar to running boxed services with "RunServicesAsSystem=y" hence to mitigate potential
        // issues it is recommended to activate "DropAdminRights=y" for boxed using this feature
        // Note: BoxNameOrModelPid > 0 is only true when the caller is not sandboxed
        //bool bSession0 = (BoxNameOrModelPid > 0) && ((si->dwFlags & 0x80000000) != 0);
        //if (bSession0) {
        //    OpenProcessToken(GetCurrentProcess(), TOKEN_IMPERSONATE | TOKEN_QUERY | TOKEN_DUPLICATE | STANDARD_RIGHTS_READ, &PrimaryTokenHandle);
        //}

        // impersonate caller in case they have a different device map
        // with different drive mappings
        ok = DuplicateToken(PrimaryTokenHandle,
                            SecurityImpersonation,
                            &ImpersonationTokenHandle);

        //if (bSession0) {
        //    CloseHandle(PrimaryTokenHandle);
        //    PrimaryTokenHandle = NULL;
        //}

        if (ok)
            ok = SetThreadToken(NULL, ImpersonationTokenHandle);

        if (ok) {

            // create new process
            ok = CreateProcessAsUser(
                    PrimaryTokenHandle, NULL, cmd, NULL, NULL, FALSE,
                    crflags2, env, dir, si, pi);
            LastError = GetLastError();
        }
    }

    //
    // if creation was successful, notify driver of the new process.
    // this is necessary because in cross session process creation,
    // the new process is a child of winlogon.exe, making it difficult
    // to associate the new process with this service, so it is best
    // that we tell the driver exactly which process we created
    //

    if (ok) {

        if (BoxNameOrModelPid > 0) { // > 0 BoxName, 0 break out, < 0 PID

            ok = SetThreadToken(NULL, ImpersonationTokenHandle);
            if (! ok)
                LastError = GetLastError();
        }

        if (ok && StartProgramInSandbox) {

            LONG rc;
            if(FakeAdmin)
                rc = SbieApi_Call(API_START_PROCESS, 3,
                                      (ULONG_PTR)BoxNameOrModelPid, (ULONG_PTR)pi->dwProcessId, TRUE);
            else
                rc = SbieApi_Call(API_START_PROCESS, 2,
                                      (ULONG_PTR)BoxNameOrModelPid, (ULONG_PTR)pi->dwProcessId);
            if (rc != 0) {

                LastError = RtlNtStatusToDosError(rc);
                ok = FALSE;
            }
        }

        if (! ok) {
            SetThreadToken(NULL, NULL);
            TerminateProcess(pi->hProcess, 1);
            CloseHandle(pi->hThread);
            CloseHandle(pi->hProcess);
        }
    }

    SetThreadToken(NULL, NULL);
    if (ImpersonationTokenHandle)
        CloseHandle(ImpersonationTokenHandle);

    if (CmdAltered)
        HeapFree(GetProcessHeap(), 0, cmd);

    if (! ok)
        SetLastError(LastError);
    return ok;
}


//---------------------------------------------------------------------------
// RunSandboxedComServer
//---------------------------------------------------------------------------


WCHAR *ProcessServer::RunSandboxedComServer(ULONG CallerProcessId)
{
    const HANDLE CallerPid = (HANDLE)(ULONG_PTR)CallerProcessId;

    // make sure caller is a COM server process,
    // see also Custom_ComServer in core/dll/custom.c

    const ULONG _FlagsOn    = SBIE_FLAG_FORCED_PROCESS
                            | SBIE_FLAG_PROTECTED_PROCESS;
    const ULONG _FlagsOff   = SBIE_FLAG_IMAGE_FROM_SANDBOX
                            | SBIE_FLAG_PROCESS_IN_PCA_JOB;
    ULONG CallerProcessFlags =
                (ULONG)SbieApi_QueryProcessInfo(CallerPid, 0);

    if ((CallerProcessFlags & (_FlagsOn | _FlagsOff)) != _FlagsOn)
        return NULL;

    WCHAR CallerBoxName[BOXNAME_COUNT];
    if (0 != SbieApi_QueryProcess(
                            CallerPid, CallerBoxName, NULL, NULL, NULL))
        return NULL;

    //
    // create a new command line:
    // SbieSvc.exe SANDBOXIE_ComProxy_ComServer:BoxName
    //

#ifdef _WIN64
    ULONG ntdll32_base = (ULONG)SbieApi_QueryProcessInfo(CallerPid, 'nt32');
#else
    const ULONG ntdll32_base = 0;
#endif _WIN64

    const ULONG cmd_len = (MAX_PATH + 128) * sizeof(WCHAR);
    WCHAR *cmd = (WCHAR *)HeapAlloc(GetProcessHeap(), 0, cmd_len);
    if (! cmd)
        return NULL;
    cmd[0] = L'\"';
    SbieApi_GetHomePath(NULL, 0, &cmd[1], MAX_PATH);
    if (ntdll32_base)
        wcscat(cmd, L"\\32");
    wcscat(cmd, L"\\" SBIESVC_EXE L"\" " SANDBOXIE L"_ComProxy_ComServer:");
    wcscat(cmd, CallerBoxName);

    return cmd;
}


//---------------------------------------------------------------------------
// RunSandboxedDupAndCloseHandles
//---------------------------------------------------------------------------


BOOL ProcessServer::RunSandboxedDupAndCloseHandles(
    HANDLE CallerProcessHandle, BOOL FilterHandles, ULONG crflags,
    PROCESS_INFORMATION *piInput, PROCESS_INFORMATION *piReply)
{
    ULONG LastError;
    BOOL ok = TRUE;

    if (!FilterHandles) {      // *COMSRV* case or breakout process

        if (! SbieApi_QueryProcessInfo( // check is sandboxed
                    (HANDLE)(ULONG_PTR)piInput->dwProcessId, 0)) {

            SetLastError(ERROR_PROCESS_ABORTED);
            ok = FALSE;
        }
    }

    if (ok) {
        // Note: PROCESS_SUSPEND_RESUME is enough to start a debugging session which will give a full access handle in the first debug event (diversenok)
        DWORD dwRead =  STANDARD_RIGHTS_READ | SYNCHRONIZE |
                        PROCESS_VM_READ | PROCESS_QUERY_INFORMATION | //PROCESS_SUSPEND_RESUME | unlike THREAD_SUSPEND_RESUME this one is dangerous
                        PROCESS_QUERY_LIMITED_INFORMATION;
        ok = DuplicateHandle(GetCurrentProcess(), piInput->hProcess,
                             CallerProcessHandle, &piReply->hProcess,
                             FilterHandles ? dwRead : 0, FALSE, FilterHandles ? 0 : DUPLICATE_SAME_ACCESS);
    }
    if (ok) {
        DWORD dwRead =  STANDARD_RIGHTS_READ | SYNCHRONIZE |
                        THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION | THREAD_SUSPEND_RESUME | 
                        THREAD_QUERY_LIMITED_INFORMATION;
        ok = DuplicateHandle(GetCurrentProcess(), piInput->hThread,
                             CallerProcessHandle, &piReply->hThread,
                             FilterHandles ? dwRead : 0, FALSE, FilterHandles ? 0 : DUPLICATE_SAME_ACCESS);
    }

    if (ok) {
        if (! (crflags & CREATE_SUSPENDED)) {
            if (ResumeThread(piInput->hThread) == -1)
                ok = FALSE;
        }
    }

    if (ok) {

        piReply->dwProcessId = piInput->dwProcessId;
        piReply->dwThreadId  = piInput->dwThreadId;

    } else {

        LastError = GetLastError();
        TerminateProcess(piInput->hProcess, 1);
    }

    CloseHandle(piInput->hThread);
    CloseHandle(piInput->hProcess);

    if (! ok)
        SetLastError(LastError);
    return ok;
}


//---------------------------------------------------------------------------
// RunUpdaterHandler
//---------------------------------------------------------------------------


MSG_HEADER *ProcessServer::RunUpdaterHandler(MSG_HEADER *msg)
{
    //
    // validate request structure
    //

    ULONG err, lvl;

    PROCESS_RUN_UPDATER_REQ *req = (PROCESS_RUN_UPDATER_REQ *)msg;
    if (req->h.length < sizeof(PROCESS_RUN_UPDATER_REQ))
        return SHORT_REPLY(STATUS_INVALID_PARAMETER);

    if (!(   req->cmd_ofs                           <= PIPE_MAX_DATA_LEN
        &&  (req->cmd_len * sizeof(WCHAR))          <= PIPE_MAX_DATA_LEN
        &&  (req->cmd_ofs + (req->cmd_len * sizeof(WCHAR))) <= req->h.length))
        return SHORT_REPLY(ERROR_INVALID_PARAMETER);

    ULONG CallerPid = PipeServer::GetCallerProcessId();
    ULONG CallerSession = PipeServer::GetCallerSessionId();
    
    //
    // only unsandboxed signed programs are allowed to use this mechanism
    //

    if(SbieApi_QueryProcessInfo((HANDLE)(ULONG_PTR)CallerPid, 0))
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

#ifndef WITH_DEBUG
    if (!PipeServer::IsCallerSigned())
        return SHORT_REPLY(STATUS_INVALID_SIGNATURE);
#endif

    //
    // create full updater command line
    //

    ULONG len = MAX_PATH * 2 + req->cmd_len;
    WCHAR *cmd = (WCHAR*)HeapAlloc(GetProcessHeap(), 0, len * sizeof(WCHAR));

    cmd[0] = L'\"';
    GetModuleFileName(NULL, &cmd[1], MAX_PATH);
    WCHAR *ptr = wcsrchr(cmd, L'\\');
    if (ptr)
        ptr[1] = L'\0';
    wcscat(cmd, L"UpdUtil.exe\" ");
    ptr = wcschr(cmd, L'\0');

    memcpy(ptr, ((UCHAR *)&req->h) + req->cmd_ofs, req->cmd_len * sizeof(WCHAR));
    ptr[req->cmd_len] = L'\0';

    //
    // execute request
    //

    PROCESS_INFORMATION piReply;
    memzero(&piReply, sizeof(PROCESS_INFORMATION));

    //
    // we start by opening the calling process
    //

    HANDLE CallerProcessHandle = OpenProcess(
        PROCESS_QUERY_INFORMATION | PROCESS_DUP_HANDLE, FALSE, CallerPid);

    if (CallerProcessHandle) {

        HANDLE PrimaryTokenHandle = NULL;

        if (req->elevate == 2) {

            //
            // run as system, works also for non administrative users
            //

            const ULONG TOKEN_RIGHTS = TOKEN_QUERY          | TOKEN_DUPLICATE
                                        | TOKEN_ADJUST_DEFAULT | TOKEN_ADJUST_SESSIONID
                                        | TOKEN_ADJUST_GROUPS  | TOKEN_ASSIGN_PRIMARY;

            BOOL ok = OpenProcessToken(GetCurrentProcess(), TOKEN_RIGHTS, &PrimaryTokenHandle);

            if (ok) {
                HANDLE hNewToken;
                ok = DuplicateTokenEx(
                    PrimaryTokenHandle, TOKEN_RIGHTS, NULL, SecurityAnonymous,
                    TokenPrimary, &hNewToken);
                if (ok) {
                    CloseHandle(PrimaryTokenHandle);
                    PrimaryTokenHandle = hNewToken;
                }
            }

            if (ok) {
                ok = SetTokenInformation(PrimaryTokenHandle, TokenSessionId, &CallerSession, sizeof(ULONG));
            }

        } else {

            //
            // get calling user's token
            //

            WTSQueryUserToken(CallerSession, &PrimaryTokenHandle);

            if (req->elevate == 1 && !SbieIniServer::TokenIsAdmin(PrimaryTokenHandle, true)) {

                //
                // run elevated as the current user, if the user is not in the admin group
                // this will fail, and the process started as normal user
                //

                ULONG returnLength;
                TOKEN_LINKED_TOKEN linkedToken = {0};
                NtQueryInformationToken(PrimaryTokenHandle, (TOKEN_INFORMATION_CLASS)TokenLinkedToken,
                    &linkedToken, sizeof(TOKEN_LINKED_TOKEN), &returnLength);

                CloseHandle(PrimaryTokenHandle);
                PrimaryTokenHandle = linkedToken.LinkedToken;                
            }
        }

        if (PrimaryTokenHandle) {

            //
            // copy STARTUPINFO parameters from caller
            //

            STARTUPINFO si;
            PROCESS_INFORMATION pi;

            memzero(&pi, sizeof(PROCESS_INFORMATION));
            memzero(&si, sizeof(STARTUPINFO));
            si.cb = sizeof(STARTUPINFO);
            si.dwFlags = STARTF_FORCEOFFFEEDBACK;
            si.wShowWindow = SW_SHOWNORMAL;

            if (CreateProcessAsUser(PrimaryTokenHandle, NULL, cmd, NULL, NULL, FALSE, 
                CREATE_SUSPENDED, NULL, NULL, &si, &pi)) {

                //
                // FilterHandles = TRUE to prevent privilege escalation in case 
                // a signed but hijacked agent requested the start of a utility process
                // and would subsequenty try to hijack the utility process.
                //

                if (RunSandboxedDupAndCloseHandles( // resumes the process if needed
                        CallerProcessHandle, TRUE, 0, &pi, &piReply)) {

                    err = 0;
                    lvl = 0;

                } else {

                    err = GetLastError();
                    lvl = 0x55;
                }

            } else {

                err = GetLastError();
                lvl = 0x44;
            }


            CloseHandle(PrimaryTokenHandle);

        } else {

            err = GetLastError();
            lvl = 0x33;
        }

        CloseHandle(CallerProcessHandle);

    } else {

        err = GetLastError();
        lvl = 0x22;
    }

    HeapFree(GetProcessHeap(), 0, cmd);

    PROCESS_RUN_UPDATER_RPL *rpl = (PROCESS_RUN_UPDATER_RPL *)
                            LONG_REPLY(sizeof(PROCESS_RUN_UPDATER_RPL));
    if (rpl) {
        rpl->h.status    = err;
        rpl->hProcess    = (ULONG64)(ULONG_PTR)piReply.hProcess;
        rpl->hThread     = (ULONG64)(ULONG_PTR)piReply.hThread;
        rpl->dwProcessId = piReply.dwProcessId;
        rpl->dwThreadId  = piReply.dwThreadId;
    }
    return (MSG_HEADER *)rpl;
}

//---------------------------------------------------------------------------
// GetPebString
//---------------------------------------------------------------------------

typedef enum _PEB_OFFSET
{
	PhpoCurrentDirectory,
	PhpoDllPath,
	PhpoImagePathName,
	PhpoCommandLine,
	PhpoWindowTitle,
	PhpoDesktopInfo,
	PhpoShellInfo,
	PhpoRuntimeData,
	PhpoTypeMask = 0xffff,
	PhpoWow64 = 0x10000
} PEB_OFFSET;

typedef struct _STRING32
{
	USHORT Length;
	USHORT MaximumLength;
	ULONG Buffer;
} UNICODE_STRING32, * PUNICODE_STRING32;

//typedef struct _STRING64 {
//  USHORT Length;
//  USHORT MaximumLength;
//  PVOID64 Buffer;
//} UNICODE_STRING64, * PUNICODE_STRING64;

//// PROCESS_BASIC_INFORMATION for pure 32 and 64-bit processes
//typedef struct _PROCESS_BASIC_INFORMATION {
//    PVOID Reserved1;
//    PVOID PebBaseAddress;
//    PVOID Reserved2[2];
//    ULONG_PTR UniqueProcessId;
//    PVOID Reserved3;
//} PROCESS_BASIC_INFORMATION;

// PROCESS_BASIC_INFORMATION for 32-bit process on WOW64
typedef struct _PROCESS_BASIC_INFORMATION_WOW64 {
    PVOID Reserved1[2];
    PVOID64 PebBaseAddress;
    PVOID Reserved2[4];
    ULONG_PTR UniqueProcessId[2];
    PVOID Reserved3[2];
} PROCESS_BASIC_INFORMATION_WOW64;

typedef NTSTATUS (NTAPI *_NtQueryInformationProcess)(IN HANDLE ProcessHandle, ULONG ProcessInformationClass,
    OUT PVOID ProcessInformation, IN ULONG ProcessInformationLength, OUT PULONG ReturnLength OPTIONAL );

//typedef NTSTATUS (NTAPI *_NtReadVirtualMemory)(IN HANDLE ProcessHandle, IN PVOID BaseAddress,
//    OUT PVOID Buffer, IN SIZE_T Size, OUT PSIZE_T NumberOfBytesRead);

typedef NTSTATUS (NTAPI *_NtWow64ReadVirtualMemory64)(IN HANDLE ProcessHandle,IN PVOID64 BaseAddress,
    OUT PVOID Buffer, IN ULONG64 Size, OUT PULONG64 NumberOfBytesRead);

std::wstring GetPebString(HANDLE ProcessHandle, PEB_OFFSET Offset)
{
	BOOL is64BitOperatingSystem;
	BOOL isWow64Process = FALSE;
#ifdef _WIN64
	is64BitOperatingSystem = TRUE;
#else // ! _WIN64
    static bool IsWow64 = false;
	static bool init = false;
	if (!init)
	{
		ULONG_PTR wow64;
		if (NT_SUCCESS(NtQueryInformationProcess(NtCurrentProcess(), ProcessWow64Information, &wow64, sizeof(ULONG_PTR), NULL))) {
			IsWow64 = !!wow64;
		}
		init = true;
	}

    isWow64Process = IsWow64;
	is64BitOperatingSystem = isWow64Process;
#endif _WIN64

	BOOL isTargetWow64Process = FALSE;
	IsWow64Process(ProcessHandle, &isTargetWow64Process);
	BOOL isTarget64BitProcess = is64BitOperatingSystem && !isTargetWow64Process;

	ULONG processParametersOffset = isTarget64BitProcess ? 0x20 : 0x10;

	ULONG offset = 0;
	switch (Offset)
	{
	case PhpoCurrentDirectory:	offset = isTarget64BitProcess ? 0x38 : 0x24; break;
	case PhpoCommandLine:		offset = isTarget64BitProcess ? 0x70 : 0x40; break;
	default:
		return L"";
	}

	std::wstring s;
	if (isTargetWow64Process) // OS : 64Bit, Cur : 32 or 64, Tar: 32bit
	{
		PVOID peb32;
		if (!NT_SUCCESS(NtQueryInformationProcess(ProcessHandle, ProcessWow64Information, &peb32, sizeof(PVOID), NULL))) 
			return L"";

		ULONG procParams;
		if (!NT_SUCCESS(NtReadVirtualMemory(ProcessHandle, (PVOID)((ULONG64)peb32 + processParametersOffset), &procParams, sizeof(ULONG), NULL)))
			return L"";

		UNICODE_STRING32 us;
		if (!NT_SUCCESS(NtReadVirtualMemory(ProcessHandle, (PVOID)(procParams + offset), &us, sizeof(UNICODE_STRING32), NULL)))
			return L"";

		if ((us.Buffer == 0) || (us.Length == 0))
			return L"";

		s.resize(us.Length / 2);
		if (!NT_SUCCESS(NtReadVirtualMemory(ProcessHandle, (PVOID)us.Buffer, (PVOID)s.c_str(), s.length() * 2, NULL)))
			return L"";
	}
	else if (isWow64Process) //Os : 64Bit, Cur 32, Tar 64
	{
		static _NtQueryInformationProcess query = (_NtQueryInformationProcess)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtWow64QueryInformationProcess64");
		static _NtWow64ReadVirtualMemory64 read = (_NtWow64ReadVirtualMemory64)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtWow64ReadVirtualMemory64");

        PROCESS_BASIC_INFORMATION_WOW64 pbi;
		if (!NT_SUCCESS(query(ProcessHandle, ProcessBasicInformation, &pbi, sizeof(PROCESS_BASIC_INFORMATION_WOW64), NULL))) 
			return L"";
        
		ULONGLONG procParams;
		if (!NT_SUCCESS(read(ProcessHandle, (PVOID64)((ULONGLONG)pbi.PebBaseAddress + processParametersOffset), &procParams, sizeof(ULONGLONG), NULL)))
			return L"";

		UNICODE_STRING64 us;
		if (!NT_SUCCESS(read(ProcessHandle, (PVOID64)(procParams + offset), &us, sizeof(UNICODE_STRING64), NULL)))
			return L"";

		if ((us.Buffer == 0) || (us.Length == 0))
			return L"";
		
		s.resize(us.Length / 2);
		if (!NT_SUCCESS(read(ProcessHandle, (PVOID64)us.Buffer, (PVOID64)s.c_str(), s.length() * 2, NULL)))
			return L"";
	}
	else // Os,Cur,Tar : 64 or 32
	{
		PROCESS_BASIC_INFORMATION pbi;
		if (!NT_SUCCESS(NtQueryInformationProcess(ProcessHandle, ProcessBasicInformation, &pbi, sizeof(PROCESS_BASIC_INFORMATION), NULL))) 
			return L"";

		ULONG_PTR procParams;
		if (!NT_SUCCESS(NtReadVirtualMemory(ProcessHandle, (PVOID)((ULONG64)pbi.PebBaseAddress + processParametersOffset), &procParams, sizeof(ULONG_PTR), NULL)))
			return L"";

		UNICODE_STRING us;
		if (!NT_SUCCESS(NtReadVirtualMemory(ProcessHandle, (PVOID)(procParams + offset), &us, sizeof(UNICODE_STRING), NULL)))
			return L"";

		if ((us.Buffer == 0) || (us.Length == 0))
			return L"";
		
		s.resize(us.Length / 2);
		if (!NT_SUCCESS(NtReadVirtualMemory(ProcessHandle, (PVOID)us.Buffer, (PVOID)s.c_str(), s.length() * 2, NULL)))
			return L"";
	}

    return s;
}


//---------------------------------------------------------------------------
// ProcInfoHandler
//---------------------------------------------------------------------------


MSG_HEADER *ProcessServer::ProcInfoHandler(MSG_HEADER *msg)
{
    HANDLE CallerProcessId;
    //ULONG CallerSessionId;

    //
    // parse request packet
    //

    PROCESS_GET_INFO_REQ *req = (PROCESS_GET_INFO_REQ *)msg;
    if (req->h.length < sizeof(PROCESS_GET_INFO_REQ))
        return SHORT_REPLY(STATUS_INVALID_PARAMETER);

    //
    // get session id for caller.
    //

    CallerProcessId = (HANDLE)(ULONG_PTR)PipeServer::GetCallerProcessId();
    //CallerSessionId = PipeServer::GetCallerSessionId();

    //
    // only unsandboxed programs are allowed to use this mechanism
    //

    if(SbieApi_QueryProcessInfo((HANDLE)(ULONG_PTR)CallerProcessId, 0))
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    ULONG TargetSessionId = (ULONG)-1;
    if (! ProcessIdToSessionId(req->dwProcessId, &TargetSessionId)
            || (TargetSessionId != PipeServer::GetCallerSessionId()
                    && ! PipeServer::IsCallerAdmin()))
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    HANDLE ProcessHandle = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, req->dwProcessId);
	if (ProcessHandle == NULL) // try with less rights
		ProcessHandle = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, req->dwProcessId);
	if (ProcessHandle == NULL) // try with even less rights
		ProcessHandle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, req->dwProcessId);
    if (!ProcessHandle)
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    ULONG dwParentId = -1;
    union
	{
		ULONG Flags;
		struct
		{
			ULONG
				IsWoW64 : 1,
				IsElevated : 1,
				IsSystem : 1,
				IsRestricted : 1,
				IsAppContainer : 1,
				IsFakeAdmin : 1,
				Spare : 26;
		};
	} Info;
    Info.Flags = 0;
    BOOLEAN bSuspended = FALSE;
    std::wstring ImagePath;
    std::wstring CommandLine;
    std::wstring WorkingDir;

    if (req->dwInfoClasses & SBIE_PROCESS_BASIC_INFO)
    {
	    PROCESS_BASIC_INFORMATION BasicInformation;
	    NTSTATUS status = NtQueryInformationProcess(ProcessHandle, ProcessBasicInformation, &BasicInformation, sizeof(PROCESS_BASIC_INFORMATION), NULL);
	    if (NT_SUCCESS(status))
		    dwParentId = (ULONG)BasicInformation.InheritedFromUniqueProcessId;

	    BOOL isTargetWow64Process = FALSE;
	    if(IsWow64Process(ProcessHandle, &isTargetWow64Process))
	        Info.IsWoW64 = isTargetWow64Process;

        // check original token
	    HANDLE TokenHandle = (HANDLE)SbieApi_QueryProcessInfo((HANDLE)req->dwProcessId, 'ptok');
	    if (!TokenHandle) // app compartment type box
		    NtOpenProcessToken(ProcessHandle, TOKEN_QUERY, &TokenHandle);
	    if (TokenHandle)
	    {
		    ULONG returnLength;

		    TOKEN_ELEVATION_TYPE elevationType;
		    if (NT_SUCCESS(NtQueryInformationToken(TokenHandle, (TOKEN_INFORMATION_CLASS)TokenElevationType, &elevationType, sizeof(TOKEN_ELEVATION_TYPE), &returnLength))) {
			    Info.IsElevated = elevationType == TokenElevationTypeFull;
		    }

            SID SeLocalSystemSid = { SID_REVISION, 1, SECURITY_NT_AUTHORITY, { SECURITY_LOCAL_SYSTEM_RID } };

		    BYTE tokenUserBuff[0x80] = { 0 };
		    if (NT_SUCCESS(NtQueryInformationToken(TokenHandle, TokenUser, tokenUserBuff, sizeof(tokenUserBuff), &returnLength))){
			    Info.IsSystem = EqualSid(((PTOKEN_USER)tokenUserBuff)->User.Sid, &SeLocalSystemSid);
		    }

		    ULONG restricted;
		    if (NT_SUCCESS(NtQueryInformationToken(TokenHandle, (TOKEN_INFORMATION_CLASS)TokenIsRestricted, &restricted, sizeof(ULONG), &returnLength))) {
			    Info.IsRestricted = !!restricted;
		    }
		
            BYTE appContainerBuffer[0x80];
            if (NT_SUCCESS(NtQueryInformationToken(TokenHandle, (TOKEN_INFORMATION_CLASS)TokenAppContainerSid, appContainerBuffer, sizeof(appContainerBuffer), &returnLength))) {
                PTOKEN_APPCONTAINER_INFORMATION appContainerInfo = (PTOKEN_APPCONTAINER_INFORMATION)appContainerBuffer;
			    Info.IsAppContainer = appContainerInfo->TokenAppContainer != NULL;
            }

		    CloseHandle(TokenHandle);
	    }

        ULONG64 ProcessFlags = SbieApi_QueryProcessInfo((HANDLE)req->dwProcessId, 0);
        if ((ProcessFlags & SBIE_FLAG_FAKE_ADMIN) != 0)
            Info.IsFakeAdmin = 1;

        // check sandboxed token
        /*TokenHandle = (HANDLE)SbieApi_QueryProcessInfo((HANDLE)req->dwProcessId, 'ptok');
	    NtOpenProcessToken(ProcessHandle, TOKEN_QUERY, &TokenHandle);
        if (TokenHandle)
	    {
		    ULONG returnLength;

            // Check SID group memberships
            extern UCHAR SandboxieAdminSid[16];
            NTSTATUS status = NtQueryInformationToken(TokenHandle, TokenGroups, nullptr, 0, &returnLength);
            if (status == STATUS_BUFFER_TOO_SMALL || status == STATUS_BUFFER_OVERFLOW) {
                PTOKEN_GROUPS tokenGroups = (PTOKEN_GROUPS)HeapAlloc(GetProcessHeap(), 0, returnLength);
                if (tokenGroups) {
                    status = NtQueryInformationToken(TokenHandle, TokenGroups, tokenGroups, returnLength, &returnLength);
                    if (NT_SUCCESS(status)) {
                        for (DWORD i = 0; i < tokenGroups->GroupCount; ++i) {
                            PSID sid = tokenGroups->Groups[i].Sid;
                            if (sid && IsValidSid(sid) && EqualSid(sid, (PSID)SandboxieAdminSid) && (tokenGroups->Groups[i].Attributes & SE_GROUP_ENABLED)) {
                                Info.IsFakeAdmin = 1;
                                break;
                            }
                        }
                    }
                    HeapFree(GetProcessHeap(), 0, tokenGroups);
                }
            }

		    CloseHandle(TokenHandle);
	    }*/
    }

    if (req->dwInfoClasses & SBIE_PROCESS_EXEC_INFO)
    {
	    int iSuspended = 0;
	    int iRunning = 0;

	    for (HANDLE hThread = NULL;;)
	    {
		    HANDLE nNextThread = NULL;
		    NTSTATUS status = NtGetNextThread(ProcessHandle, hThread, THREAD_QUERY_INFORMATION | THREAD_SUSPEND_RESUME, 0, 0, &nNextThread);
		    if (hThread) NtClose(hThread);
		    if (!NT_SUCCESS(status))
			    break;
		    hThread = nNextThread;

		    ULONG IsTerminated = 0;
		    if (!NT_SUCCESS(NtQueryInformationThread(hThread, ThreadIsTerminated, &IsTerminated, sizeof(ULONG), NULL)) || IsTerminated)
			    continue;

		    ULONG SuspendCount = 0;
		    status = NtQueryInformationThread(hThread, (THREADINFOCLASS)35/*ThreadSuspendCount*/, &SuspendCount, sizeof(ULONG), NULL);
		    if (status == STATUS_INVALID_INFO_CLASS) { // windows 7
			    SuspendCount = SuspendThread(hThread);
			    ResumeThread(hThread);
		    }
		    if (SuspendCount > 0)
			    iSuspended++;
		    else
			    iRunning++;
        }

	    bSuspended = iSuspended > 0 && iRunning == 0;
    }

    if (req->dwInfoClasses & SBIE_PROCESS_PATHS_INFO)
    {
        TCHAR filename[MAX_PATH];
        DWORD dwSize = MAX_PATH;
        if (QueryFullProcessImageNameW(ProcessHandle, 0, filename, &dwSize))
            ImagePath = filename;

        // Windows 8.1 and later
#define ProcessCommandLineInformation ((PROCESSINFOCLASS)60)
        ULONG returnLength = 0;
        NTSTATUS status = NtQueryInformationProcess(ProcessHandle, ProcessCommandLineInformation, NULL, 0, &returnLength);
        if (!(status != STATUS_BUFFER_OVERFLOW && status != STATUS_BUFFER_TOO_SMALL && status != STATUS_INFO_LENGTH_MISMATCH))
        {
            PUNICODE_STRING commandLine = (PUNICODE_STRING)malloc(returnLength);
            if (commandLine) {
                status = NtQueryInformationProcess(ProcessHandle, ProcessCommandLineInformation, commandLine, returnLength, &returnLength);
                if (NT_SUCCESS(status) && commandLine->Buffer != NULL &&
                        (commandLine->Length % sizeof(WCHAR)) == 0)
                    CommandLine.assign(commandLine->Buffer, commandLine->Length / sizeof(WCHAR));
            }
            free(commandLine);
        }
#undef ProcessCommandLineInformation

        if (CommandLine.empty()) // fall back to the Win 7 method - requires PROCESS_VM_READ
            CommandLine = GetPebString(ProcessHandle, PhpoCommandLine);

        WorkingDir = GetPebString(ProcessHandle, PhpoCurrentDirectory);
    }

    CloseHandle(ProcessHandle);

    PROCESS_INFO_RPL *rpl = (PROCESS_INFO_RPL *) LONG_REPLY(sizeof(PROCESS_INFO_RPL) 
        + (ImagePath.length() + 1 + CommandLine.length() + 1 + WorkingDir.length() + 1) * sizeof(WCHAR));
    
    if (rpl) {

        rpl->h.status   = STATUS_SUCCESS;

        rpl->dwParentId = dwParentId;
        rpl->dwInfo     = Info.Flags;
        rpl->bSuspended = bSuspended;

        WCHAR* ptr = (WCHAR*)((ULONG_PTR)rpl + sizeof(PROCESS_INFO_RPL));
        rpl->app_ofs = 0;
        rpl->app_len = ImagePath.length();
        if (rpl->app_len > 0) {
            rpl->app_ofs = (ULONG)((UCHAR*)ptr - (UCHAR*)rpl);
            wmemcpy(ptr, ImagePath.c_str(), rpl->app_len + 1);

            ptr += rpl->app_len + 1;
        }
        rpl->cmd_ofs = 0;
        rpl->cmd_len = CommandLine.length();
        if (rpl->cmd_len > 0) {
            rpl->cmd_ofs = (ULONG)((UCHAR*)ptr - (UCHAR*)rpl);
            wmemcpy(ptr, CommandLine.c_str(), rpl->cmd_len + 1);

            ptr += rpl->cmd_len + 1;
        }
        rpl->dir_ofs = 0;
        rpl->dir_len = WorkingDir.length();
        if (rpl->dir_len > 0) {
            rpl->dir_ofs = (ULONG)((UCHAR*)ptr - (UCHAR*)rpl);
            wmemcpy(ptr, WorkingDir.c_str(), rpl->dir_len + 1);

            ptr += rpl->dir_len + 1;
        }
    }
    return (MSG_HEADER *)rpl;
}


//---------------------------------------------------------------------------
// SuspendOneHandler
//---------------------------------------------------------------------------


MSG_HEADER *ProcessServer::SuspendOneHandler(MSG_HEADER *msg)
{
    HANDLE CallerProcessId;
    ULONG TargetSessionId;
    WCHAR TargetBoxName[BOXNAME_COUNT];
    ULONG CallerSessionId;
    NTSTATUS status;

    //
    // parse request packet
    //

    PROCESS_SUSPEND_RESUME_ONE_REQ *req = (PROCESS_SUSPEND_RESUME_ONE_REQ *)msg;
    if (req->h.length < sizeof(PROCESS_SUSPEND_RESUME_ONE_REQ))
        return SHORT_REPLY(STATUS_INVALID_PARAMETER);

    //
    // get session id and box name for target process
    //

    status = SbieApi_QueryProcess((HANDLE)(ULONG_PTR)req->pid, TargetBoxName,
                                  NULL, NULL, &TargetSessionId);

    if (status != STATUS_SUCCESS)
        return SHORT_REPLY(status);

    //
    // get session id for caller.
    //

    CallerProcessId = (HANDLE)(ULONG_PTR)PipeServer::GetCallerProcessId();
    CallerSessionId = PipeServer::GetCallerSessionId();

    //
    // only unsandboxed programs are allowed to use this mechanism
    //

    if(SbieApi_QueryProcessInfo((HANDLE)(ULONG_PTR)CallerProcessId, 0))
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    //
    // match session id and box name
    //

    if (CallerSessionId != TargetSessionId && !PipeServer::IsCallerAdmin())
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    //
    // suspend/resume target process
    //

    HANDLE hProcess = OpenProcess(PROCESS_SUSPEND_RESUME, FALSE, req->pid);

    if (req->suspend)
        status = NtSuspendProcess(hProcess);
    else 
        status = NtResumeProcess(hProcess);

    CloseHandle(hProcess);

    return SHORT_REPLY(status);
}


//---------------------------------------------------------------------------
// SuspendAllHandler
//---------------------------------------------------------------------------


MSG_HEADER *ProcessServer::SuspendAllHandler(MSG_HEADER *msg)
{
    HANDLE CallerProcessId;
    ULONG TargetSessionId;
    WCHAR TargetBoxName[BOXNAME_COUNT];
    ULONG CallerSessionId;
    //BOOLEAN FreezeJob;
    //NTSTATUS status;

    //
    // parse request packet
    //

    PROCESS_SUSPEND_RESUME_ALL_REQ *req = (PROCESS_SUSPEND_RESUME_ALL_REQ *)msg;
    if (req->h.length < sizeof(PROCESS_SUSPEND_RESUME_ALL_REQ))
        return SHORT_REPLY(STATUS_INVALID_PARAMETER);

    req->boxname[ARRAYSIZE(req->boxname) - 1] = L'\0';

    TargetSessionId = req->session_id;
    wcscpy(TargetBoxName, req->boxname);
    if (! TargetBoxName[0])
        return SHORT_REPLY(STATUS_INVALID_PARAMETER);

    //
    // get session id for caller.
    //

    CallerProcessId = (HANDLE)(ULONG_PTR)PipeServer::GetCallerProcessId();
    CallerSessionId = PipeServer::GetCallerSessionId();

    //
    // only unsandboxed programs are allowed to use this mechanism
    //

    if(SbieApi_QueryProcessInfo((HANDLE)(ULONG_PTR)CallerProcessId, 0))
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    //FreezeJob = FALSE;

    //
    // match session id and box name
    //

    if (TargetSessionId == -1)
        TargetSessionId = CallerSessionId;
    else if (CallerSessionId != TargetSessionId && !PipeServer::IsCallerAdmin())
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    //
    // suspend/resume target processes
    //

    ULONG pid_count = 0;
    SbieApi_EnumProcessEx(TargetBoxName, FALSE, TargetSessionId, NULL, &pid_count); // query count
    pid_count += 128;

    ULONG* pids = (ULONG*)HeapAlloc(GetProcessHeap(), HEAP_GENERATE_EXCEPTIONS, sizeof(ULONG) * pid_count);
    SbieApi_EnumProcessEx(TargetBoxName, FALSE, TargetSessionId, pids, &pid_count); // query pids

    for (ULONG i = 0; i < pid_count; ++i) {

        DWORD pids_i = pids[i];

        HANDLE hProcess = OpenProcess(PROCESS_SUSPEND_RESUME, FALSE, pids_i);
        if (hProcess) {

            if (req->suspend)
                NtSuspendProcess(hProcess);
            else
                NtResumeProcess(hProcess);

            CloseHandle(hProcess);
        }
    }
    
    HeapFree(GetProcessHeap(), HEAP_GENERATE_EXCEPTIONS, pids);

    return SHORT_REPLY(STATUS_SUCCESS);
}
