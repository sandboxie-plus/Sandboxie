/*
 * Copyright 2022 David Xanatos, xanasoft.com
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
// User Proxy Server
//---------------------------------------------------------------------------

#include "stdafx.h"

#include "PipeServer.h"
#include "UserServer.h"
#include "QueueWire.h"
#include "UserWire.h"
#include "core/dll/sbiedll.h"
#include "core/drv/api_defs.h"
#include "common/my_version.h"
#include "common/program_control_rule.h"
#include "common/program_control_runtime.h"
#include <stdlib.h>
#include <sddl.h>
#include <aclapi.h>
#include <wtsapi32.h>
#include <userenv.h>
#include <shellapi.h>
#include "misc.h"
#include "core/drv/verify.h"
#include "RuntimeRuleHelpers.h"

extern "C" {
WINBASEAPI BOOL WINAPI QueryFullProcessImageNameW(
    HANDLE hProcess, DWORD dwFlags, LPWSTR lpExeName, PDWORD lpdwSize);
}

#define PATTERN XPATTERN
extern "C" {
#include "common/pattern.h"
} // extern "C"


//---------------------------------------------------------------------------
// Defines
//---------------------------------------------------------------------------


#define MAX_RPL_BUF_SIZE    32768


//---------------------------------------------------------------------------
// Structures and Types
//---------------------------------------------------------------------------


typedef struct _USER_WORKER {

    LIST_ELEM list_elem;

    HANDLE hProcess;

    ULONG session_id;

} USER_WORKER;


//---------------------------------------------------------------------------
// Variables
//---------------------------------------------------------------------------

static int UserServer_MatchImage(const WCHAR* pattern, const WCHAR* imageName, void* context)
{
    return SbieDll_MatchImage(pattern, imageName, (const WCHAR*)context) ? 1 : 0;
}

static WCHAR* UserServer_GetReqStringByOffset(const void* req_buf, ULONG req_len, ULONG offset)
{
    WCHAR* s;
    ULONG max_chars;
    ULONG i;

    if (!req_buf || offset == 0 || offset >= req_len)
        return NULL;

    if (offset % sizeof(WCHAR) != 0)
        return NULL;

    s = (WCHAR*)(((UCHAR*)req_buf) + offset);
    max_chars = (req_len - offset) / sizeof(WCHAR);
    if (max_chars == 0)
        return NULL;

    for (i = 0; i < max_chars; ++i) {
        if (s[i] == L'\0')
            return s;
    }

    return NULL;
}

static void UserServer_AdjustFolderRule(WCHAR* value, void* context)
{
    (void)context;
    ProgramControl_TrimTrailingBackslashes(value);
    if (value && *value != L'*')
        SbieDll_TranslateNtToDosPath(value);
}

static void UserServer_AdjustDocumentRule(WCHAR* value, void* context)
{
    (void)context;
    if (value && *value != L'*')
        SbieDll_TranslateNtToDosPath(value);
}

static BOOLEAN UserServer_UseRuleExtensions(const WCHAR* boxname, const WCHAR* setting)
{
    if (!ProgramControl_IsRuleExtensionSetting(setting))
        return TRUE;

    return SbieApi_QueryConfBool(boxname, L"UseForceBreakoutRuleExtensions", FALSE) ? TRUE : FALSE;
}

static BOOLEAN UserServer_AreBreakoutRulesEnabled(const WCHAR* boxname)
{
    return SbieApi_QueryConfBool(boxname, L"DisableBreakoutRules", FALSE) ? FALSE : TRUE;
}

static BOOLEAN UserServer_AreForceRulesEnabled(const WCHAR* boxname)
{
    return SbieApi_QueryConfBool(boxname, L"DisableForceRules", FALSE) ? FALSE : TRUE;
}

static void UserServer_RuntimeCopyMatch(
    const SBIE_RT_MATCH* match,
    BOOLEAN* outHasTarget,
    WCHAR* outTarget,
    ULONG outTargetCch,
    LONG* outPriority,
    BOOLEAN* outHasMatch,
    ULONG* outLevel)
{
    const WCHAR* target_box = NULL;

    if (outHasTarget)
        *outHasTarget = FALSE;
    if (outTarget && outTargetCch)
        outTarget[0] = L'\0';
    if (outPriority)
        *outPriority = -1;
    if (outHasMatch)
        *outHasMatch = FALSE;
    if (outLevel)
        *outLevel = (ULONG)-1;

    if (!match || !match->matched)
        return;

    if (ProgramControl_RuntimeGetApplicableTargetBox(match, &target_box)) {
        if (outHasTarget)
            *outHasTarget = TRUE;
        if (outTarget && outTargetCch)
            wcscpy_s(outTarget, outTargetCch, target_box);
    }
    if (outPriority)
        *outPriority = match->has_priority ? (LONG)match->priority : -1;
    if (outHasMatch)
        *outHasMatch = TRUE;
    if (outLevel)
        *outLevel = (ULONG)match->level;
}

struct USERSERVER_BREAKOUT_RULE_LIST_SCOPE {
    POOL* pool;
    SBIE_RT_RULESET ruleset;
    BOOLEAN breakout_document_cache_complete;
    BOOLEAN breakout_folder_cache_complete;

    USERSERVER_BREAKOUT_RULE_LIST_SCOPE()
        : pool(NULL), breakout_document_cache_complete(FALSE), breakout_folder_cache_complete(FALSE)
    {
        pool = Pool_Create();
        if (pool)
            ProgramControl_RuntimeInitRuleset(&ruleset, pool);
    }

    ~USERSERVER_BREAKOUT_RULE_LIST_SCOPE()
    {
        if (pool) {
            ProgramControl_RuntimeFreeRuleset(&ruleset);
            Pool_Delete(pool);
        }
    }
};

static BOOLEAN UserServer_GetBreakoutDocumentTarget(
    const WCHAR* boxname, const WCHAR* imageName, const WCHAR* path, ULONG length,
    WCHAR* outTarget, ULONG outTargetCch, LONG* outPriority, BOOLEAN* outHasMatch, ULONG* outLevel,
    BOOLEAN* evaluationFailed, BOOLEAN* disabledTarget)
{
    BOOLEAN use_rule_extensions;
    POOL* pool;
    SBIE_RT_RULESET ruleset;
    SBIE_RT_MATCH breakout_document_match;
    BOOLEAN has_target = FALSE;

    if (!boxname || !imageName || !path || !outTarget || outTargetCch == 0)
        return FALSE;

    use_rule_extensions = UserServer_UseRuleExtensions(boxname, L"BreakoutDocument");
    pool = Pool_Create();
    if (!pool) {
        *evaluationFailed = TRUE;
        UserServer_RuntimeCopyMatch(NULL, NULL, outTarget, outTargetCch, outPriority, outHasMatch, outLevel);
        return FALSE;
    }

    ProgramControl_RuntimeInitRuleset(&ruleset, pool);
    ProgramControl_RuntimeInitMatch(&breakout_document_match);

    BOOLEAN rules_loaded = SbieSvc_LoadRuntimeRulesetForSetting(
            boxname,
            L"BreakoutDocument",
            use_rule_extensions ? 1 : 0,
            UserServer_AdjustDocumentRule,
            NULL,
            &ruleset) ? TRUE : FALSE;
    if (rules_loaded &&
        ProgramControl_RuntimeMatchDocument(
            &ruleset,
            imageName,
            UserServer_MatchImage,
            (void*)boxname,
            path,
            length,
            &breakout_document_match) &&
        !breakout_document_match.evaluation_failed && breakout_document_match.matched) {
        UserServer_RuntimeCopyMatch(&breakout_document_match, &has_target, outTarget, outTargetCch, outPriority, outHasMatch, outLevel);
    }
    else {
        UserServer_RuntimeCopyMatch(NULL, &has_target, outTarget, outTargetCch, outPriority, outHasMatch, outLevel);
    }
    if (breakout_document_match.disabled_target_matched)
        *disabledTarget = TRUE;
    if (!rules_loaded || breakout_document_match.evaluation_failed)
        *evaluationFailed = TRUE;

    ProgramControl_RuntimeFreeRuleset(&ruleset);
    Pool_Delete(pool);
    return has_target;
}

static void UserServer_UpdateBreakoutDocumentWinner(
    const WCHAR* boxname,
    const WCHAR* scopeImage,
    const WCHAR* path,
    ULONG path_len,
    BOOLEAN* ioMatch,
    LONG* ioPriority,
    ULONG* ioLevel,
    BOOLEAN* ioHasTarget,
    WCHAR* ioTarget,
    ULONG ioTargetCch,
    BOOLEAN* evaluationFailed, BOOLEAN* disabledTarget)
{
    LONG cand_priority = -1;
    ULONG cand_level = (ULONG)-1;
    BOOLEAN cand_match = FALSE;
    WCHAR cand_target[BOXNAME_COUNT] = { 0 };
    BOOLEAN cand_has_target;

    if (!scopeImage || !*scopeImage || !ioMatch || !ioPriority || !ioLevel || !ioHasTarget || !ioTarget || ioTargetCch == 0)
        return;

    cand_has_target = UserServer_GetBreakoutDocumentTarget(
        boxname,
        scopeImage,
        path,
        path_len,
        cand_target,
        _countof(cand_target),
        &cand_priority,
        &cand_match,
        &cand_level,
        evaluationFailed, disabledTarget);

    if (cand_match && ProgramControl_ShouldReplaceTargetMatch(
            *ioMatch ? 1 : 0,
            (*ioPriority >= 0) ? 1 : 0,
            *ioPriority,
            *ioLevel,
            (cand_priority >= 0) ? 1 : 0,
            cand_priority,
            cand_level)) {
        *ioMatch = TRUE;
        *ioPriority = cand_priority;
        *ioLevel = cand_level;
        *ioHasTarget = cand_has_target;
        if (cand_has_target)
            wcscpy_s(ioTarget, ioTargetCch, cand_target);
        else
            ioTarget[0] = L'\0';
    }
}

static BOOLEAN UserServer_GetCachedBreakoutDocumentTarget(
    const WCHAR* boxname,
    const SBIE_RT_RULESET* ruleset,
    const WCHAR* imageName,
    const WCHAR* path,
    ULONG length,
    WCHAR* outTarget,
    ULONG outTargetCch,
    LONG* outPriority,
    BOOLEAN* outHasMatch,
    ULONG* outLevel,
    BOOLEAN* evaluationFailed, BOOLEAN* disabledTarget)
{
    SBIE_RT_MATCH breakout_document_match;
    BOOLEAN has_target = FALSE;

    if (!imageName || !*imageName || !path || !outTarget || outTargetCch == 0)
        return FALSE;

    UserServer_RuntimeCopyMatch(NULL, &has_target, outTarget, outTargetCch, outPriority, outHasMatch, outLevel);
    ProgramControl_RuntimeInitMatch(&breakout_document_match);

    if (ruleset &&
        ProgramControl_RuntimeMatchDocument(
            ruleset,
            imageName,
            UserServer_MatchImage,
            (void*)boxname,
            path,
            length,
            &breakout_document_match) &&
        !breakout_document_match.evaluation_failed && breakout_document_match.matched) {
        UserServer_RuntimeCopyMatch(&breakout_document_match, &has_target, outTarget, outTargetCch, outPriority, outHasMatch, outLevel);
    }
    if (breakout_document_match.disabled_target_matched)
        *disabledTarget = TRUE;
    if (!ruleset || breakout_document_match.evaluation_failed)
        *evaluationFailed = TRUE;

    return has_target;
}

static void UserServer_UpdateCachedBreakoutDocumentWinner(
    const WCHAR* boxname,
    const SBIE_RT_RULESET* ruleset,
    const WCHAR* scopeImage,
    const WCHAR* path,
    ULONG path_len,
    BOOLEAN* ioMatch,
    LONG* ioPriority,
    ULONG* ioLevel,
    BOOLEAN* ioHasTarget,
    WCHAR* ioTarget,
    ULONG ioTargetCch,
    BOOLEAN* evaluationFailed, BOOLEAN* disabledTarget)
{
    LONG cand_priority = -1;
    ULONG cand_level = (ULONG)-1;
    BOOLEAN cand_match = FALSE;
    WCHAR cand_target[BOXNAME_COUNT] = { 0 };
    BOOLEAN cand_has_target;

    if (!scopeImage || !*scopeImage || !ioMatch || !ioPriority || !ioLevel || !ioHasTarget || !ioTarget || ioTargetCch == 0)
        return;

    cand_has_target = UserServer_GetCachedBreakoutDocumentTarget(
        boxname,
        ruleset,
        scopeImage,
        path,
        path_len,
        cand_target,
        _countof(cand_target),
        &cand_priority,
        &cand_match,
        &cand_level,
        evaluationFailed, disabledTarget);

    if (cand_match && ProgramControl_ShouldReplaceTargetMatch(
            *ioMatch ? 1 : 0,
            (*ioPriority >= 0) ? 1 : 0,
            *ioPriority,
            *ioLevel,
            (cand_priority >= 0) ? 1 : 0,
            cand_priority,
            cand_level)) {
        *ioMatch = TRUE;
        *ioPriority = cand_priority;
        *ioLevel = cand_level;
        *ioHasTarget = cand_has_target;
        if (cand_has_target)
            wcscpy_s(ioTarget, ioTargetCch, cand_target);
        else
            ioTarget[0] = L'\0';
    }
}

static BOOLEAN UserServer_GetCachedBreakoutFolderResult(
    const WCHAR* boxname,
    const SBIE_RT_RULESET* ruleset,
    const WCHAR* imageName,
    const WCHAR* appPath,
    ULONG appDirLen,
    BOOLEAN use_rule_extensions,
    HANDLE sourceProcessId,
    BOOLEAN* hostPathKnown,
    BOOLEAN* hostPathResult,
    LONG* outPriority,
    BOOLEAN* outHasMatch,
    BOOLEAN* outHasTarget,
    WCHAR* outTarget,
    ULONG outTargetCch,
    BOOLEAN* evaluationFailed, BOOLEAN* disabledTarget)
{
    SBIE_RT_MATCH breakout_folder_match;
    BOOLEAN has_target = FALSE;

    if (outPriority)
        *outPriority = -1;
    if (outHasMatch)
        *outHasMatch = FALSE;
    if (outHasTarget)
        *outHasTarget = FALSE;
    if (outTarget && outTargetCch)
        outTarget[0] = L'\0';

    if (!ruleset || !imageName || !*imageName || !appPath || !*appPath || !appDirLen)
        return FALSE;

    ProgramControl_RuntimeInitMatch(&breakout_folder_match);

    BOOLEAN matched = SbieSvc_MatchBreakoutFolderRules(
            ruleset,
            imageName,
            UserServer_MatchImage,
            (void*)boxname,
            appPath,
            appDirLen,
            use_rule_extensions,
            sourceProcessId,
            hostPathKnown,
            hostPathResult,
            &breakout_folder_match);
    if (breakout_folder_match.disabled_target_matched)
        *disabledTarget = TRUE;
    if (breakout_folder_match.evaluation_failed)
        *evaluationFailed = TRUE;
    if (!matched || breakout_folder_match.evaluation_failed || !breakout_folder_match.matched)
        return FALSE;

    has_target = ProgramControl_RuntimeGetApplicableTargetBox(
        &breakout_folder_match, NULL) ? TRUE : FALSE;
    if (outHasMatch)
        *outHasMatch = TRUE;
    if (outPriority)
        *outPriority = breakout_folder_match.has_priority ? (LONG)breakout_folder_match.priority : -1;
    if (outHasTarget)
        *outHasTarget = has_target;
    if (has_target && outTarget && outTargetCch) {
        const WCHAR* target_box = NULL;
        ProgramControl_RuntimeGetApplicableTargetBox(&breakout_folder_match, &target_box);
        wcscpy_s(outTarget, outTargetCch, target_box);
    }

    return TRUE;
}

// Scans ForceFolder rules to find if any match the directory containing path.
// Returns TRUE if a match is found, and sets *outPriority to the Priority=N
// value of the best-matching rule (-1 if no Priority= was specified).
static BOOLEAN UserServer_GetForceFolderPriority(
    const WCHAR* boxname, const WCHAR* imageName, const WCHAR* path, ULONG path_len,
    LONG* outPriority, BOOLEAN* evaluationFailed)
{
    ULONG dir_len;
    WCHAR* dir_path;
    BOOLEAN use_rule_extensions;
    BOOLEAN has_priority = FALSE;
    LONG best_priority = -1;

    // Find the directory length (characters before the last backslash).
    dir_len = 0;
    {
        const WCHAR* p = path;
        const WCHAR* end = path + path_len;
        while (p < end && *p) {
            if (*p == L'\\')
                dir_len = (ULONG)(p - path);
            ++p;
        }
    }

    if (!dir_len)
        return FALSE;

    if (outPriority)
        *outPriority = -1;

    use_rule_extensions = UserServer_UseRuleExtensions(boxname, L"ForceFolder");

    dir_path = (WCHAR*)HeapAlloc(GetProcessHeap(), 0, (dir_len + 1) * sizeof(WCHAR));
    if (!dir_path) {
        *evaluationFailed = TRUE;
        return FALSE;
    }

    memcpy(dir_path, path, dir_len * sizeof(WCHAR));
    dir_path[dir_len] = L'\0';

    {
        POOL* pool = Pool_Create();
        SBIE_RT_RULESET ruleset;
        SBIE_RT_MATCH force_folder_match;
        SBIE_RT_MATCH breakout_folder_match;
        BOOLEAN found = FALSE;

        if (pool) {
            ProgramControl_RuntimeInitRuleset(&ruleset, pool);
            ProgramControl_RuntimeInitMatch(&force_folder_match);
            ProgramControl_RuntimeInitMatch(&breakout_folder_match);

            BOOLEAN rules_loaded = SbieSvc_LoadRuntimeRulesetForSetting(
                    boxname,
                    L"ForceFolder",
                    use_rule_extensions ? 1 : 0,
                    UserServer_AdjustFolderRule,
                    NULL,
                    &ruleset) ? TRUE : FALSE;
            if (rules_loaded &&
                ProgramControl_RuntimeMatchFolder(
                    &ruleset,
                    imageName,
                    UserServer_MatchImage,
                    (void*)boxname,
                    dir_path,
                    dir_len,
                    &force_folder_match,
                    &breakout_folder_match) &&
                !force_folder_match.evaluation_failed && force_folder_match.matched) {
                found = TRUE;
                has_priority = force_folder_match.has_priority ? TRUE : FALSE;
                best_priority = force_folder_match.has_priority ? (LONG)force_folder_match.priority : -1;
            }
            if (!rules_loaded || force_folder_match.evaluation_failed)
                *evaluationFailed = TRUE;

            ProgramControl_RuntimeFreeRuleset(&ruleset);
            Pool_Delete(pool);
        }
        else
            *evaluationFailed = TRUE;

        if (outPriority)
            *outPriority = has_priority ? best_priority : -1;

        HeapFree(GetProcessHeap(), 0, dir_path);
        return found;
    }
}

// Scans BreakoutFolder rules to find if any match the handler directory.
// Returns TRUE if a match is found, and sets *outPriority to the Priority=N
// value of the best-matching rule (-1 if no Priority= was specified).
static BOOLEAN UserServer_GetBreakoutFolderPriority(
    const WCHAR* boxname, const WCHAR* imageName, const WCHAR* appPath, ULONG appDirLen,
    BOOLEAN use_rule_extensions, HANDLE sourceProcessId,
    BOOLEAN* hostPathKnown, BOOLEAN* hostPathResult,
    LONG* outPriority, BOOLEAN* evaluationFailed, BOOLEAN* disabledTarget)
{
    BOOLEAN has_priority = FALSE;
    LONG best_priority = -1;
    BOOLEAN found;

    if (outPriority)
        *outPriority = -1;

    if (!boxname || !imageName || !*imageName || !appPath || !*appPath || !appDirLen)
        return FALSE;

    {
        POOL* pool = Pool_Create();
        SBIE_RT_RULESET ruleset;
        SBIE_RT_MATCH breakout_folder_match;

        found = FALSE;
        if (pool) {
            ProgramControl_RuntimeInitRuleset(&ruleset, pool);
            ProgramControl_RuntimeInitMatch(&breakout_folder_match);

            BOOLEAN rules_loaded = SbieSvc_LoadRuntimeRulesetForSetting(
                    boxname,
                    L"BreakoutFolder",
                    use_rule_extensions ? 1 : 0,
                    UserServer_AdjustFolderRule,
                    NULL,
                    &ruleset) ? TRUE : FALSE;
            if (rules_loaded &&
                SbieSvc_MatchBreakoutFolderRules(
                    &ruleset,
                    imageName,
                    UserServer_MatchImage,
                    (void*)boxname,
                    appPath,
                    appDirLen,
                    use_rule_extensions,
                    sourceProcessId,
                    hostPathKnown,
                    hostPathResult,
                    &breakout_folder_match) &&
                !breakout_folder_match.evaluation_failed && breakout_folder_match.matched) {
                found = TRUE;
                has_priority = breakout_folder_match.has_priority ? TRUE : FALSE;
                best_priority = breakout_folder_match.has_priority ? (LONG)breakout_folder_match.priority : -1;
            }
            if (breakout_folder_match.disabled_target_matched)
                *disabledTarget = TRUE;
            if (!rules_loaded || breakout_folder_match.evaluation_failed)
                *evaluationFailed = TRUE;

            ProgramControl_RuntimeFreeRuleset(&ruleset);
            Pool_Delete(pool);
        }
        else
            *evaluationFailed = TRUE;
    }

    if (outPriority)
        *outPriority = has_priority ? best_priority : -1;

    return found;
}

static BOOLEAN UserServer_GetBreakoutFolderTarget(
    const WCHAR* boxname, const WCHAR* imageName, const WCHAR* appPath, ULONG appDirLen,
    BOOLEAN use_rule_extensions, HANDLE sourceProcessId,
    BOOLEAN* hostPathKnown, BOOLEAN* hostPathResult,
    WCHAR* outTarget, ULONG outTargetCch, BOOLEAN* evaluationFailed, BOOLEAN* disabledTarget)
{
    POOL* pool;
    SBIE_RT_RULESET ruleset;
    SBIE_RT_MATCH breakout_folder_match;
    BOOLEAN has_target = FALSE;

    if (!outTarget || outTargetCch == 0)
        return FALSE;

    outTarget[0] = L'\0';

    if (!boxname || !imageName || !*imageName || !appPath || !*appPath || !appDirLen)
        return FALSE;

    pool = Pool_Create();
    if (!pool) {
        *evaluationFailed = TRUE;
        return FALSE;
    }

    ProgramControl_RuntimeInitRuleset(&ruleset, pool);
    ProgramControl_RuntimeInitMatch(&breakout_folder_match);

    BOOLEAN rules_loaded = SbieSvc_LoadRuntimeRulesetForSetting(
            boxname,
            L"BreakoutFolder",
            use_rule_extensions ? 1 : 0,
            UserServer_AdjustFolderRule,
            NULL,
            &ruleset) ? TRUE : FALSE;
    if (rules_loaded &&
        SbieSvc_MatchBreakoutFolderRules(
            &ruleset,
            imageName,
            UserServer_MatchImage,
            (void*)boxname,
            appPath,
            appDirLen,
            use_rule_extensions,
            sourceProcessId,
            hostPathKnown,
            hostPathResult,
            &breakout_folder_match) &&
        !breakout_folder_match.evaluation_failed && breakout_folder_match.matched) {
        const WCHAR* target_box = NULL;
        if (ProgramControl_RuntimeGetApplicableTargetBox(&breakout_folder_match, &target_box)) {
            wcscpy_s(outTarget, outTargetCch, target_box);
            has_target = TRUE;
        }
    }
    if (breakout_folder_match.disabled_target_matched)
        *disabledTarget = TRUE;
    if (!rules_loaded || breakout_folder_match.evaluation_failed)
        *evaluationFailed = TRUE;

    ProgramControl_RuntimeFreeRuleset(&ruleset);
    Pool_Delete(pool);
    return has_target;
}

// Scans ForceProcess rules to check if any match the given image name.
// Returns TRUE if a match is found, and sets *outPriority to the Priority=N
// value of the best-matching rule (-1 if no Priority= was specified).
static BOOLEAN UserServer_QueryImageRuleMatch(
    const WCHAR* boxname, const WCHAR* setting, const WCHAR* imageName,
    const WCHAR* appPath, ULONG appPathLen,
    LONG* outPriority, WCHAR* outTarget, ULONG outTargetCch, BOOLEAN* evaluationFailed, BOOLEAN* disabledTarget)
{
    BOOLEAN use_rule_extensions;
    const WCHAR* matchPath;
    ULONG matchPathLen;
    POOL* pool;
    SBIE_RT_RULESET ruleset;
    SBIE_RT_MATCH force_process_match;
    SBIE_RT_MATCH force_children_match;
    SBIE_RT_MATCH breakout_process_match;
    SBIE_RT_MATCH* selected_match;

    if (!boxname || !setting || !imageName)
        return FALSE;

    use_rule_extensions = UserServer_UseRuleExtensions(boxname, setting);

    matchPath = (appPath && *appPath) ? appPath : imageName;
    matchPathLen = appPathLen;
    if (!matchPathLen)
        matchPathLen = (ULONG)wcslen(matchPath);

    if (outPriority)
        *outPriority = -1;
    if (outTarget && outTargetCch > 0)
        outTarget[0] = L'\0';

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
            boxname,
            setting,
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
            imageName,
            matchPath,
            UserServer_MatchImage,
            (void*)boxname,
            &force_process_match,
            &force_children_match,
            &breakout_process_match);

    if (_wcsicmp(setting, L"ForceProcess") == 0)
        selected_match = &force_process_match;
    else if (_wcsicmp(setting, L"ForceChildren") == 0)
        selected_match = &force_children_match;
    else
        selected_match = &breakout_process_match;

    if (selected_match->disabled_target_matched)
        *disabledTarget = TRUE;
    if (selected_match->evaluation_failed)
        *evaluationFailed = TRUE;
    if (selected_match->evaluation_failed || !selected_match->matched) {
        ProgramControl_RuntimeFreeRuleset(&ruleset);
        Pool_Delete(pool);
        return FALSE;
    }

    if (outPriority)
        *outPriority = selected_match->has_priority ? (LONG)selected_match->priority : -1;
    if (outTarget && outTargetCch > 0) {
        const WCHAR* target_box = NULL;
        if (ProgramControl_RuntimeGetApplicableTargetBox(selected_match, &target_box))
            wcscpy_s(outTarget, outTargetCch, target_box);
    }

    ProgramControl_RuntimeFreeRuleset(&ruleset);
    Pool_Delete(pool);
    return TRUE;
}

// The inherited flag does not retain the ForceChildren rule that caused it.
// Match the caller and same-box ancestors to recover the applicable priority.
static BOOLEAN UserServer_QueryForceChildrenProcess(
    const WCHAR* boxname,
    const SBIE_RT_RULESET* ruleset,
    HANDLE process_handle,
    BOOLEAN* outInspected,
    LONG* outPriority,
    BOOLEAN* evaluationFailed)
{
    WCHAR image_path[MAX_PATH] = { 0 };
    DWORD image_path_len = ARRAYSIZE(image_path);
    const WCHAR* image_name;
    const WCHAR* slash;
    const WCHAR* other_slash;
    SBIE_RT_MATCH force_children_match;

    if (outInspected)
        *outInspected = FALSE;
    if (outPriority)
        *outPriority = -1;

    if (!ruleset || !process_handle ||
        !QueryFullProcessImageNameW(process_handle, 0, image_path, &image_path_len))
        return FALSE;

    slash = wcsrchr(image_path, L'\\');
    other_slash = wcsrchr(image_path, L'/');
    if (other_slash && (!slash || other_slash > slash))
        slash = other_slash;
    image_name = (slash && slash[1]) ? slash + 1 : image_path;
    if (!*image_name)
        return FALSE;

    ProgramControl_RuntimeInitMatch(&force_children_match);
    int process_match_result = ProgramControl_RuntimeMatchProcess(
            ruleset,
            image_name,
            image_path,
            UserServer_MatchImage,
            (void*)boxname,
            NULL,
            &force_children_match,
            NULL);
    if (force_children_match.evaluation_failed) {
        *evaluationFailed = TRUE;
        return FALSE;
    }
    if (outInspected)
        *outInspected = TRUE;
    if (!process_match_result || !force_children_match.matched)
        return FALSE;

    if (outPriority && force_children_match.has_priority)
        *outPriority = (LONG)force_children_match.priority;

    return TRUE;
}

static BOOLEAN UserServer_QueryForceChildrenLineage(
    const WCHAR* boxname,
    ULONG caller_pid,
    const SBIE_RT_RULESET* ruleset,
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

    if (!boxname || !*boxname || !caller_pid || !ruleset)
        return FALSE;

    process_handle = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, caller_pid);
    if (!process_handle)
        return FALSE;

    for (ULONG depth = 0; depth < 8 && process_handle; ++depth) {
        BOOLEAN process_inspected = FALSE;
        LONG process_priority = -1;
        PROCESS_BASIC_INFORMATION process_info;
        ULONG return_length = 0;

        BOOLEAN process_match = UserServer_QueryForceChildrenProcess(
                boxname,
                ruleset, process_handle, &process_inspected, &process_priority, evaluationFailed);
        if (process_match) {
            matched = TRUE;
            if (process_priority >= 0 &&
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

static void UserServer_SelectBreakoutProcessFolderWinner(
    BOOLEAN bp_match,
    LONG bp_priority,
    const WCHAR* bp_targetBox,
    BOOLEAN bf_match,
    LONG bf_priority,
    BOOLEAN bf_has_target,
    const WCHAR* bf_targetBox,
    BOOLEAN* outMatch,
    LONG* outPriority,
    BOOLEAN* outHasTarget,
    WCHAR* outTargetBox,
    ULONG outTargetCch)
{
    if (!outMatch || !outPriority || !outHasTarget || !outTargetBox || outTargetCch == 0)
        return;

    *outMatch = FALSE;
    *outPriority = -1;
    *outHasTarget = FALSE;
    outTargetBox[0] = L'\0';

    if (!bp_match && !bf_match)
        return;

    *outMatch = TRUE;

    BOOLEAN winner_is_bp;
    if (bp_match && bf_match)
        winner_is_bp = ProgramControl_IsPrimaryPreferredByPriority(bp_priority, bf_priority, 1) ? TRUE : FALSE;
    else
        winner_is_bp = bp_match ? TRUE : FALSE;

    if (winner_is_bp) {
        *outPriority = bp_priority;
        if (bp_targetBox && *bp_targetBox) {
            *outHasTarget = TRUE;
            wcscpy_s(outTargetBox, outTargetCch, bp_targetBox);
        }
    }
    else {
        *outPriority = bf_priority;
        if (bf_has_target && bf_targetBox && *bf_targetBox) {
            *outHasTarget = TRUE;
            wcscpy_s(outTargetBox, outTargetCch, bf_targetBox);
        }
    }
}

static ULONG UserServer_MapLaunchFailureStatusFromLastError(void)
{
    DWORD err = GetLastError();

    if (err == ERROR_FILE_NOT_FOUND)
        return STATUS_OBJECT_NAME_NOT_FOUND;
    if (err == ERROR_PATH_NOT_FOUND || err == ERROR_INVALID_DRIVE)
        return STATUS_OBJECT_PATH_NOT_FOUND;
    if (err == ERROR_NO_ASSOCIATION)
        return (ULONG)HRESULT_FROM_WIN32(ERROR_NO_ASSOCIATION);

    return STATUS_UNSUCCESSFUL;
}

static BOOLEAN UserServer_ShouldFallbackToSourceOnLaunchFailure(ULONG status)
{
    return (
        status == STATUS_OBJECT_NAME_NOT_FOUND ||
        status == STATUS_OBJECT_PATH_NOT_FOUND ||
        status == (ULONG)HRESULT_FROM_WIN32(ERROR_NO_ASSOCIATION)
    ) ? TRUE : FALSE;
}

static BOOLEAN UserServer_IsLikelyFileSystemPath(const WCHAR* path)
{
    if (!path || !*path)
        return FALSE;

    // Drive-qualified DOS path, e.g. C:\foo
    if ((((path[0] >= L'A' && path[0] <= L'Z') || (path[0] >= L'a' && path[0] <= L'z')) &&
         path[1] == L':' &&
         (path[2] == L'\\' || path[2] == L'/')))
        return TRUE;

    // UNC path, e.g. \\server\share
    if ((path[0] == L'\\' && path[1] == L'\\') ||
        (path[0] == L'/' && path[1] == L'/'))
        return TRUE;

    // NT-style path prefixes used by some callers.
    if ((path[0] == L'\\' && path[1] == L'?' && path[2] == L'?' && path[3] == L'\\') ||
        (path[0] == L'\\' && path[1] == L'?' && path[2] == L'\\'))
        return TRUE;

    return FALSE;
}

static const WCHAR* UserServer_GetValidatedLaunchPath(
    WCHAR* launchPath,
    const WCHAR* createdImage,
    HANDLE callerProcess)
{
    const WCHAR* slash;
    const WCHAR* otherSlash;
    const WCHAR* launchImage;
    DWORD attrs;

    if (!launchPath || !*launchPath)
        return NULL;

    if (!UserServer_IsLikelyFileSystemPath(launchPath))
        return NULL;

    slash = wcsrchr(launchPath, L'\\');
    otherSlash = wcsrchr(launchPath, L'/');
    if (otherSlash && (!slash || otherSlash > slash))
        slash = otherSlash;
    launchImage = (slash && slash[1]) ? (slash + 1) : launchPath;
    if (!launchImage || !*launchImage)
        return NULL;

    // The image field is only a consistency check. The executable basename
    // used for policy comes from the validated launch path below.
    if (createdImage && *createdImage && _wcsicmp(launchImage, createdImage) != 0)
        return NULL;

    attrs = GetFileAttributesW(launchPath);
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY))
        return NULL;

    // A document rule may authorize an explicit executable, but it must be a
    // host-backed executable, not a path supplied from the caller's sandbox.
    if (!IsHostPath(callerProcess, launchPath))
        return NULL;

    return launchPath;
}

static BOOLEAN UserServer_ShouldFallbackToSourceOnHostMissingPath(const WCHAR* path)
{
    DWORD attrs;
    DWORD err;

    if (!UserServer_IsLikelyFileSystemPath(path))
        return FALSE;

    attrs = GetFileAttributesW(path);
    if (attrs != INVALID_FILE_ATTRIBUTES)
        return FALSE;

    err = GetLastError();
    return (err == ERROR_FILE_NOT_FOUND ||
            err == ERROR_PATH_NOT_FOUND ||
            err == ERROR_INVALID_DRIVE) ? TRUE : FALSE;
}

static BOOLEAN UserServer_ResolveAssociatedHandler(
    const WCHAR* docPath,
    WCHAR* outImage,
    ULONG outImageCch,
    WCHAR* outPath,
    ULONG outPathCch)
{
    typedef HRESULT (WINAPI *P_AssocQueryStringW)(DWORD, DWORD, LPCWSTR, LPCWSTR, LPWSTR, DWORD*);
    HMODULE hShlwapi;
    P_AssocQueryStringW pAssocQuery;
    DWORD len;
    HRESULT hr;

    if (!outImage || outImageCch == 0 || !outPath || outPathCch == 0)
        return FALSE;

    outImage[0] = L'\0';
    outPath[0] = L'\0';

    if (!docPath || !*docPath)
        return FALSE;

    hShlwapi = GetModuleHandleW(L"shlwapi.dll");
    if (!hShlwapi)
        hShlwapi = LoadLibraryW(L"shlwapi.dll");
    if (!hShlwapi)
        return FALSE;

    pAssocQuery = (P_AssocQueryStringW)GetProcAddress(hShlwapi, "AssocQueryStringW");
    if (!pAssocQuery)
        return FALSE;

    len = 0;
    // ASSOCF_NONE = 0, ASSOCSTR_EXECUTABLE = 2
    hr = pAssocQuery(0, 2, docPath, NULL, NULL, &len);
    if (!((hr == E_POINTER || hr == S_FALSE) && len > 0))
        return FALSE;

    {
        WCHAR* handlerPath = (WCHAR*)HeapAlloc(GetProcessHeap(), 0, len * sizeof(WCHAR));
        if (!handlerPath)
            return FALSE;

        hr = pAssocQuery(0, 2, docPath, NULL, handlerPath, &len);
        if (SUCCEEDED(hr) && handlerPath[0]) {
            const WCHAR* slash;
            wcscpy_s(outPath, outPathCch, handlerPath);
            slash = wcsrchr(handlerPath, L'\\');
            wcscpy_s(outImage, outImageCch, slash ? slash + 1 : handlerPath);
        }

        HeapFree(GetProcessHeap(), 0, handlerPath);
    }

    return (outImage[0] != L'\0' && outPath[0] != L'\0') ? TRUE : FALSE;
}

static ULONG UserServer_OpenDocumentInTargetBox(
    const WCHAR* targetBox,
    const WCHAR* launchPath,
    const WCHAR* path,
    const WCHAR* lpDirectory)
{
    const DWORD TOKEN_RIGHTS = TOKEN_QUERY | TOKEN_DUPLICATE | TOKEN_ASSIGN_PRIMARY | TOKEN_ADJUST_DEFAULT | TOKEN_ADJUST_SESSIONID | TOKEN_ADJUST_GROUPS;
    WCHAR homePath[MAX_PATH];
    WCHAR startExe[MAX_PATH];
    STARTUPINFO si;
    PROCESS_INFORMATION pi;
    WCHAR* cmdline;
    size_t cmdlineCch;
    HANDLE hOldToken = NULL;
    HANDLE hNewToken = NULL;
    LPVOID env = NULL;
    BOOL ok;
    LONG status;

    status = SbieApi_GetHomePath(NULL, 0, homePath, MAX_PATH);
    if (status != 0)
        return status;

    if (swprintf_s(startExe, _countof(startExe), L"%s\\%s", homePath, START_EXE) < 0)
        return STATUS_BUFFER_TOO_SMALL;

    cmdlineCch = wcslen(startExe) + wcslen(targetBox) + wcslen(path)
        + _countof(L"\"\" /box: /ignore_breakout \"\"");
    if (launchPath && *launchPath)
        cmdlineCch += wcslen(launchPath) + 4;
    cmdline = (WCHAR*)HeapAlloc(GetProcessHeap(), 0, cmdlineCch * sizeof(WCHAR));
    if (!cmdline)
        return STATUS_INSUFFICIENT_RESOURCES;

    if (launchPath && *launchPath) {
        if (swprintf_s(
                cmdline, cmdlineCch, L"\"%s\" /box:%s /ignore_breakout \"%s\" \"%s\"",
                startExe, targetBox, launchPath, path) < 0) {
            HeapFree(GetProcessHeap(), 0, cmdline);
            return STATUS_BUFFER_TOO_SMALL;
        }
    }
    else if (swprintf_s(
            cmdline, cmdlineCch, L"\"%s\" /box:%s /ignore_breakout \"%s\"", startExe, targetBox, path) < 0) {
        HeapFree(GetProcessHeap(), 0, cmdline);
        return STATUS_BUFFER_TOO_SMALL;
    }

    ok = OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE, &hOldToken);
    if (!ok) {
        HeapFree(GetProcessHeap(), 0, cmdline);
        return STATUS_ACCESS_DENIED;
    }

    ok = DuplicateTokenEx(
            hOldToken, TOKEN_RIGHTS, NULL, SecurityAnonymous, TokenPrimary, &hNewToken);
    if (!ok) {
        CloseHandle(hOldToken);
        HeapFree(GetProcessHeap(), 0, cmdline);
        return STATUS_ACCESS_DENIED;
    }

    ok = CreateEnvironmentBlock(&env, hNewToken, FALSE);
    if (!ok)
        env = NULL;

    memzero(&si, sizeof(STARTUPINFO));
    memzero(&pi, sizeof(PROCESS_INFORMATION));
    si.cb = sizeof(STARTUPINFO);
    si.dwFlags = STARTF_FORCEOFFFEEDBACK;
    si.lpDesktop = L"WinSta0\\Default";

    DWORD flags = 0;
    if (env)
        flags |= CREATE_UNICODE_ENVIRONMENT;
    ok = CreateProcessAsUser(
        hNewToken, startExe, cmdline, NULL, NULL, FALSE,
        flags, env, (lpDirectory && lpDirectory[0]) ? lpDirectory : homePath, &si, &pi);

    if (env)
        DestroyEnvironmentBlock(env);
    CloseHandle(hNewToken);
    CloseHandle(hOldToken);

    HeapFree(GetProcessHeap(), 0, cmdline);
    if (!ok)
        return UserServer_MapLaunchFailureStatusFromLastError();

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return STATUS_SUCCESS;
}

// Opens a document unboxed by adding this worker process to the DFP
// (Disable Force Process) list, then calling ShellExecuteEx. Any document
// handler (e.g. notepad++.exe) spawned as a direct child inherits DFP via
// Process_NotifyProcess_Create, so ForceProcess rules are skipped for it.
static ULONG UserServer_OpenDocumentUnboxed(
    const WCHAR* launchPath,
    const WCHAR* path,
    const WCHAR* lpDirectory)
{
    // Add this worker process to DFP. When ShellExecuteEx creates the document
    // handler (e.g. notepad++.exe) as a direct child, the driver propagates DFP
    // to it and skips any matching ForceProcess rules.
    ULONG dfp_state = DISABLE_JUST_THIS_PROCESS;
    SbieApi_DisableForceProcess(&dfp_state, NULL);

    SHELLEXECUTEINFO shex;
    WCHAR* quotedParam = NULL;
    const WCHAR* shellParams = NULL;
    memzero(&shex, sizeof(SHELLEXECUTEINFO));
    shex.cbSize = sizeof(SHELLEXECUTEINFO);
    shex.fMask = 0;
    shex.hwnd = NULL;
    shex.lpVerb = L"open";

    if (launchPath && *launchPath) {
        size_t pathLen = wcslen(path);
        quotedParam = (WCHAR*)HeapAlloc(GetProcessHeap(), 0, (pathLen + 3) * sizeof(WCHAR));
        if (!quotedParam)
            return STATUS_INSUFFICIENT_RESOURCES;

        // Keep the document path as one argv token for handlers when it contains spaces.
        quotedParam[0] = L'"';
        wmemcpy(quotedParam + 1, path, pathLen);
        quotedParam[pathLen + 1] = L'"';
        quotedParam[pathLen + 2] = L'\0';
        shellParams = quotedParam;
    }

    shex.lpFile = (launchPath && *launchPath) ? launchPath : path;
    shex.lpParameters = shellParams;
    shex.lpDirectory = lpDirectory;
    shex.nShow = SW_SHOWNORMAL;
    shex.hInstApp = NULL;

    typedef BOOL (*P_ShellExecuteEx)(void *);
    HMODULE shell32 = GetModuleHandleW(L"shell32.dll");
    if (!shell32)
        shell32 = LoadLibraryW(L"shell32.dll");
    P_ShellExecuteEx pShellExecuteEx = shell32
        ? (P_ShellExecuteEx)GetProcAddress(shell32, "ShellExecuteExW")
        : NULL;
    if (!pShellExecuteEx) {
        if (quotedParam)
            HeapFree(GetProcessHeap(), 0, quotedParam);
        return STATUS_ENTRYPOINT_NOT_FOUND;
    }

    if (pShellExecuteEx(&shex)) {
        if (quotedParam)
            HeapFree(GetProcessHeap(), 0, quotedParam);
        return STATUS_SUCCESS;
    }

    if (quotedParam)
        HeapFree(GetProcessHeap(), 0, quotedParam);
    return UserServer_MapLaunchFailureStatusFromLastError();
}

//---------------------------------------------------------------------------
// Constructor
//---------------------------------------------------------------------------


UserServer::UserServer()
{
    InitializeCriticalSection(&m_WorkersLock);
    List_Init(&m_WorkersList);
    m_QueueEvent = CreateEvent(NULL, FALSE, FALSE, NULL);

    // worker data
    m_QueueName = NULL;
    m_ParentPid = 0;
    m_SessionId = 0;
}

UserServer::~UserServer()
{
	// cleanup CS
	DeleteCriticalSection(&m_WorkersLock);
}


//---------------------------------------------------------------------------
// UserServer
//---------------------------------------------------------------------------


UserServer *UserServer::GetInstance()
{
    static UserServer *_instance = NULL;
    if (! _instance)
        _instance = new UserServer();
    return _instance;
}


//---------------------------------------------------------------------------
// StartWorker
//---------------------------------------------------------------------------

volatile HANDLE UserServer__hParentProcess = NULL;

_FX VOID UserServer__APC(ULONG_PTR hParent)
{
    UserServer__hParentProcess = (HANDLE)hParent;
}

ULONG UserServer::StartWorker(ULONG session_id)
{
    const ULONG TOKEN_RIGHTS = TOKEN_QUERY          | TOKEN_DUPLICATE
                             | TOKEN_ADJUST_DEFAULT | TOKEN_ADJUST_SESSIONID
                             | TOKEN_ADJUST_GROUPS  | TOKEN_ASSIGN_PRIMARY;
    HANDLE hOldToken = NULL;
    HANDLE hNewToken = NULL;
    LPVOID env = NULL;
    ULONG status;
    BOOL ok = TRUE;

    //
    // m_WorkersLock is created for this list in the constructor but was
    // never actually taken anywhere, so two concurrent MSGID_QUEUE_STARTUP
    // requests for the same session both walked to the same worker and both
    // ran CloseHandle and HeapFree on it.  hold it across the whole
    // function, which also stops two workers being created for one session
    //

    EnterCriticalSection(&m_WorkersLock);

    //
    // terminate an existing worker process that stopped functioning
    //

    USER_WORKER *worker = (USER_WORKER *)List_Head(&m_WorkersList);
    while (worker) {

        USER_WORKER *worker_next = (USER_WORKER *)List_Next(worker);

        if (worker->session_id == session_id) {

            TerminateProcess(worker->hProcess, 1);
            CloseHandle(worker->hProcess);

            List_Remove(&m_WorkersList, worker);
            HeapFree(GetProcessHeap(), HEAP_GENERATE_EXCEPTIONS, worker);
        }

        worker = worker_next;
    }

    //
    // build the command line for the User Worker Proxy Server Process
    //

    WCHAR EventName[96];

    WCHAR *cmdline = (WCHAR *)HeapAlloc(
                                GetProcessHeap(), 0, 768 * sizeof(WCHAR));
    if (! cmdline) {
        LeaveCriticalSection(&m_WorkersLock);
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    cmdline[0] = L'\"';
    status = SbieApi_GetHomePath(NULL, 0, &cmdline[1], 512);
    if (status != 0)
        ok = FALSE;
    else {

        WCHAR *cmdptr = cmdline + wcslen(cmdline);
        wcscpy(cmdptr, L"\\" SBIESVC_EXE L"\" ");
        cmdptr += wcslen(cmdptr);
        wsprintf(cmdptr, L"%s_UserProxy_%08X,%d",
            SANDBOXIE, session_id, GetCurrentProcessId());

        wcscpy(EventName, L"Global\\");
        wcscat(EventName, cmdptr);
    }

    //
    // use the users security token for the worker
    //

    if (ok) {
        //ok = OpenProcessToken(GetCurrentProcess(), TOKEN_RIGHTS, &hOldToken);
        ok = WTSQueryUserToken(session_id, &hOldToken);
        if (! ok)
            status = 0x72000000 | GetLastError();
    }

    if (ok) {
        ok = DuplicateTokenEx(
                hOldToken, TOKEN_RIGHTS, NULL, SecurityAnonymous,
                TokenPrimary, &hNewToken);
        if (! ok)
            status = 0x73000000 | GetLastError();
    }

    if (ok) {
        ok = CreateEnvironmentBlock(&env, hNewToken, FALSE);
        if (!ok) {
            status = 0x74000000 | GetLastError();
            ReportError2336(session_id, 0x74, status);
            env = NULL;
        }
    }

    //if (ok) {
    //    ok = SetTokenInformation(
    //            hNewToken, TokenSessionId, &session_id, sizeof(ULONG));
    //    if (! ok)
    //        status = 0x74000000 | GetLastError();
    //}

    //
    // create an event object for the new User Worker process
    // the user process needs to be able to set this event
    // so set the appropriate security descriptor
    //

    SECURITY_DESCRIPTOR sd;
    InitializeSecurityDescriptor(&sd, SECURITY_DESCRIPTOR_REVISION);
    SetSecurityDescriptorDacl(&sd, TRUE, NULL, FALSE);

    SECURITY_ATTRIBUTES sa = {0};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = FALSE;
    sa.lpSecurityDescriptor = &sd;

    HANDLE EventHandle = CreateEvent(&sa, TRUE, FALSE, EventName);
    if (EventHandle)
        ResetEvent(EventHandle);
    else {
        status = 0x75000000 | GetLastError();
        ok = FALSE;
    }

    //
    // create the new process
    //

    if (ok) {

        STARTUPINFO si;
        PROCESS_INFORMATION pi;

        memzero(&si, sizeof(STARTUPINFO));
        si.cb = sizeof(STARTUPINFO);
        si.dwFlags = STARTF_FORCEOFFFEEDBACK;
        si.lpDesktop = L"WinSta0\\Default";

        DWORD flags = ABOVE_NORMAL_PRIORITY_CLASS;
        if (env)
            flags |= CREATE_UNICODE_ENVIRONMENT;

        ok = CreateProcessAsUser(
            hNewToken, NULL, cmdline, NULL, NULL, FALSE,
            flags, env, NULL, &si, &pi);
        if (! ok)
            status = 0x76000000 | GetLastError();
        else {

            //
            // wait for the new process to signal the event
            //

            HANDLE WaitHandles[2];
            WaitHandles[0] = EventHandle;
            WaitHandles[1] = pi.hProcess;

            status = WaitForMultipleObjects(2, WaitHandles, FALSE, 15 * 1000);
            if (status != WAIT_OBJECT_0) {
                status = 0x77000000 | status;
                ok = FALSE;

            } else {

                //
                // create a new worker process element
                //

                worker = (USER_WORKER *)HeapAlloc(
                                        GetProcessHeap(), 0, sizeof(USER_WORKER));
                if (! worker) {

                    status = STATUS_INSUFFICIENT_RESOURCES;
                    ok = FALSE;

                } else {

                    worker->session_id = session_id;
                    worker->hProcess = pi.hProcess;

                    List_Insert_After(&m_WorkersList, NULL, worker);

                    status = 0;
                }
            }

            //
            // since the worker is running as user it can't open this service process, even for SYNCHRONIZE only
            // hence we duplicate the required token and use APC to pass it to our new worker.
            //

            HANDLE hThis;
            if(NT_SUCCESS(DuplicateHandle(NtCurrentProcess(), NtCurrentProcess(), pi.hProcess, &hThis, SYNCHRONIZE, FALSE, 0)))
                QueueUserAPC(UserServer__APC, pi.hThread, (ULONG_PTR)hThis);

            CloseHandle(pi.hThread);
            if (! ok)
                CloseHandle(pi.hProcess);
        }
    }

    if (EventHandle)
        CloseHandle(EventHandle);
    if (env)
        DestroyEnvironmentBlock(env);
    if (hNewToken)
        CloseHandle(hNewToken);
    if (hOldToken)
        CloseHandle(hOldToken);
    HeapFree(GetProcessHeap(), HEAP_GENERATE_EXCEPTIONS, cmdline);

    LeaveCriticalSection(&m_WorkersLock);

    return status;
}

static SBIE_POLICY_DECISION UserServer_ResolveDocumentPolicy(
    BOOLEAN caller_forced_by_children,
    BOOLEAN force_children_match,
    BOOLEAN breakout_has_target,
    int breakout_process_match_input,
    int breakout_folder_match_input,
    int breakout_document_match_input,
    int force_process_match_input,
    int force_folder_match_input,
    BOOLEAN force_has_priority,
    LONG force_priority,
    BOOLEAN breakout_has_priority,
    LONG breakout_priority)
{
    SBIE_RULE_MATCH_SET matches;
    SBIE_POLICY_INPUT in;

    memzero(&matches, sizeof(matches));
    memzero(&in, sizeof(in));

    // force_process_match_input: set by caller based on whether the effective
    // launch image matches any ForceProcess rule.
    // force_folder_match_input: set by caller using the effective launch image
    // scope so image-scoped rules are respected.
    matches.force_process_match = force_process_match_input;
    matches.force_folder_match = force_folder_match_input;
    matches.force_children_match = force_children_match ? 1 : 0;
    matches.breakout_process_match = breakout_process_match_input;
    matches.breakout_folder_match = breakout_folder_match_input;
    matches.breakout_document_match = breakout_document_match_input;
    matches.breakout_has_target = breakout_has_target ? 1 : 0;

    in.context_kind = SBIE_CTX_SANDBOXED_DOCUMENT_OPEN;
    in.caller_forced_by_children = caller_forced_by_children ? 1 : 0;
    in.source_equals_candidate_box = 1;

    // Legacy default for BreakoutDocument (1.17.x): document breakout wins when
    // matched unless the caller is already forced by ForceChildren. Handler-only
    // BreakoutProcess/BreakoutFolder follows process-start priority behavior.
    return SbiePolicy_ResolveWithPriorities(
        &in,
        &matches,
        caller_forced_by_children ? FALSE : (breakout_document_match_input ? TRUE : FALSE),
        force_has_priority ? 1 : 0,
        force_priority,
        breakout_has_priority ? 1 : 0,
        breakout_priority);
}


//---------------------------------------------------------------------------
// StartAsync
//---------------------------------------------------------------------------

struct SStartupParam
{
    ULONG session_id;
    HANDLE hEvent;
};

ULONG UserServer__StartupWorker(void* _Param)
{
    SStartupParam* pParam = (SStartupParam*)_Param;

    //
    // thart the proxy process
    //

    UserServer::GetInstance()->StartWorker(pParam->session_id);

    //
    // notify the requesting party that the server is now up and running
    //

    SetEvent(pParam->hEvent);

    HeapFree(GetProcessHeap(), HEAP_GENERATE_EXCEPTIONS, pParam);
    return 0;
}

ULONG UserServer::StartAsync(ULONG session_id, HANDLE hEvent)
{
    SStartupParam* pParam = (SStartupParam*)HeapAlloc(GetProcessHeap(), 0, sizeof(SStartupParam));
    pParam->session_id = session_id;
    pParam->hEvent = hEvent;

    HANDLE hThread = CreateThread(NULL, 0, UserServer__StartupWorker, (void *)pParam, 0, NULL);
    if (!hThread) {
        HeapFree(GetProcessHeap(), HEAP_GENERATE_EXCEPTIONS, pParam);
        return STATUS_UNSUCCESSFUL;
    }
    CloseHandle(hThread);
    return STATUS_SUCCESS;
}


//---------------------------------------------------------------------------
// ReportError2336
//---------------------------------------------------------------------------


void UserServer::ReportError2336(ULONG session_id, ULONG errlvl, ULONG status)
{
    SbieApi_LogEx(session_id, 2336, L"[%02X / %08X]", errlvl, status);
}


//---------------------------------------------------------------------------
//
// Worker Process
//
//---------------------------------------------------------------------------


typedef struct USER_JOB {

    LIST_ELEM list_elem;
    HANDLE handle;

} USER_JOB;


//---------------------------------------------------------------------------
// RunWorker
//---------------------------------------------------------------------------


void UserServer::RunWorker(const WCHAR *cmdline)
{
    //
    // select between a normal SbieSVC User Worker
    //

    UserServer *pThis = GetInstance();

    //
    // get process id for parent (which should be the main SbieSvc process)
    //

    NTSTATUS status;
    ULONG len;
    PROCESS_BASIC_INFORMATION info;

    status = NtQueryInformationProcess(
        NtCurrentProcess(), ProcessBasicInformation,
        &info, sizeof(PROCESS_BASIC_INFORMATION), &len);

    if (! NT_SUCCESS(status))
        return;

    pThis->m_ParentPid = (ULONG)info.InheritedFromUniqueProcessId;
    if (! pThis->m_ParentPid)
        return;

    //
    // create message queue and process incoming requests
    //

    if (! pThis->CreateQueueWorker(cmdline))
        return;

    //
    // exit when parent dies
    //

    while (UserServer__hParentProcess == NULL)
        SleepEx(10, TRUE); // be in a waitable state for he APC's

    //HANDLE hParentProcess =
    //                OpenProcess(SYNCHRONIZE, FALSE, pThis->m_ParentPid);
    //if (! hParentProcess)
    //    hParentProcess = NtCurrentProcess();
    status = WaitForSingleObject(UserServer__hParentProcess, INFINITE);
    if (status == WAIT_OBJECT_0)
        ExitProcess(0);
}


//---------------------------------------------------------------------------
// CreateQueueWorker
//---------------------------------------------------------------------------


bool UserServer::CreateQueueWorker(const WCHAR *cmdline)
{
    //
    // create a queue with the queue manager
    //

    WCHAR *ptr = (WCHAR*)wcsstr(cmdline, L"_UserProxy");
    if (! ptr)
        return false;
    ULONG len = (wcslen(ptr) + 1) * sizeof(WCHAR);
    m_QueueName = (WCHAR *)HeapAlloc(GetProcessHeap(), 0, len);
    memcpy(m_QueueName, ptr, len);
    *m_QueueName = L'*';
    _wcsupr(m_QueueName);

    m_SessionId = wcstol(m_QueueName + 11, &ptr, 16);
    if (*ptr != L',')
        return false;
    *ptr = L'\0';           // terminate queue name

    m_ParentPid = wcstol(ptr + 1, &ptr, 10);
    if (*ptr != L'\0')
        return false;

    ULONG status = SbieDll_QueueCreate(m_QueueName, &m_QueueEvent);
    if (status != 0)
        return false;

    //
    // signal the event object
    //

    WCHAR EventName[96];
    wcscpy(EventName, L"Global\\");
    wcscat(EventName, cmdline);
    HANDLE EventHandle = OpenEvent(EVENT_MODIFY_STATE, FALSE, EventName);
    if (EventHandle) {
        SetEvent(EventHandle);
        CloseHandle(EventHandle);
    }

    //
    // prepare the dispatch table for incoming requests
    //

    const ULONG m_WorkerFuncs_len =
                    sizeof(WorkerFunc) * (USER_MAX_REQUEST_CODE + 4);
    m_WorkerFuncs = (WorkerFunc *)
                    HeapAlloc(GetProcessHeap(), 0, m_WorkerFuncs_len);
    memzero(m_WorkerFuncs, m_WorkerFuncs_len);

    m_WorkerFuncs[USER_OPEN_FILE]          = &UserServer::OpenFile;
    m_WorkerFuncs[USER_SHELL_EXEC]         = &UserServer::OpenDocument;
    


    //
    // register a worker thread to process incoming queue requests
    //

    HANDLE WaitHandle;
    if (! RegisterWaitForSingleObject(&WaitHandle, m_QueueEvent,
                                      QueueCallbackWorker, (void *)this,
                                      INFINITE, WT_EXECUTEDEFAULT))
        return false;

    return true;
}


//---------------------------------------------------------------------------
// QueueCallbackWorker
//---------------------------------------------------------------------------


void UserServer::QueueCallbackWorker(void *arg, BOOLEAN timeout)
{
    UserServer *pThis = (UserServer *)arg;
    while (1) {
        bool check_for_more_requests = pThis->QueueCallbackWorker2();
        if (! check_for_more_requests)
            break;
    }
}


//---------------------------------------------------------------------------
// QueueCallbackWorker2
//---------------------------------------------------------------------------


bool UserServer::QueueCallbackWorker2(void)
{
    //
    // get next request
    //
    // note that STATUS_END_OF_FILE here indicates there are no more requests
    // in the queue at this time and we should go resume waiting on the event
    //

    WorkerArgs args;
    ULONG request_id;
    ULONG data_len;
    ULONG rpl_len;
    void *data_ptr;
    ULONG rpl_buf[MAX_RPL_BUF_SIZE / sizeof(ULONG)];

    ULONG status = SbieDll_QueueGetReq(m_QueueName, &args.pid, NULL,
                                       &request_id, &data_ptr, &data_len);
    if (status != 0) {
        if (status != STATUS_END_OF_FILE)
            ReportError2336(-1, 0x81, status);
        return false;
    }

    //
    // process request
    //

    status = STATUS_INVALID_SYSTEM_SERVICE;
    rpl_len = sizeof(ULONG);

    ULONG msgid = *(ULONG *)data_ptr;

    if (msgid < USER_MAX_REQUEST_CODE) {

        WorkerFunc WorkerFuncPtr = m_WorkerFuncs[msgid];
        if (WorkerFuncPtr) {

            bool issue_request = true;

            //
            // issue request
            //

            if (issue_request) {

                args.req_len = data_len;
                args.req_buf = data_ptr;
                args.rpl_len = rpl_len;
                args.rpl_buf = rpl_buf;

                status = (this->*WorkerFuncPtr)(&args);
                if (status == 0)
                    rpl_len = args.rpl_len;
            }
        }
    }

    //
    // send reply
    //
    // note that STATUS_END_OF_FILE here indicates the calling process is no
    // longer there, in which case we still return true to process any other
    // requests from other processes which may be in the queue
    //

    *rpl_buf = status;
    status = SbieDll_QueuePutRpl(
                            m_QueueName, request_id, rpl_buf, rpl_len);

    SbieDll_FreeMem(data_ptr);

    if (status != 0 && status != STATUS_END_OF_FILE) {
        ReportError2336(-1, 0x82, status);
        return false;
    }

    return true;
}


//---------------------------------------------------------------------------
// OpenFile
//---------------------------------------------------------------------------


//
// The rules are matched against the caller's string and the very same string
// is then handed to NtCreateFile, so anything that makes the two disagree is
// an escape (SVC-19).  Two mechanisms were confirmed and are closed here.
//
// (1) Alternate data streams.  The driver cuts everything from the first colon
//     in the last path component before evaluating the rules (drv/file.c), so
//     "...\vault.kdbx::$DATA" is matched as "...\vault.kdbx".  This proxy
//     matched the raw string, so a trailing stream name defeated any exact or
//     suffix anchored ClosedFilePath / ReadFilePath pattern.  Mirror the
//     driver and match the stripped name, while still opening the stream that
//     was actually asked for.
//
// (2) Reparse points.  NTFS resolves a junction during the create, so the file
//     that gets opened need not be the one the rules were evaluated on.  A
//     boxed process issuing the same create directly has the post-reparse name
//     re-evaluated by the driver, because the object manager restarts the
//     lookup through its parse procedure; this proxy did a single user mode
//     NtCreateFile with the unfiltered interactive token and never looked
//     again.  So re-evaluate the name the object manager actually resolved and
//     fail closed unless that one is permitted too.  Deliberately NOT
//     FILE_OPEN_REPARSE_POINT, which would change file semantics and break
//     paths that legitimately traverse a junction.
//

struct UserServer__FileRules {
#ifdef USE_MATCH_PATH_EX
    LIST *normal_list, *open_list, *closed_list, *write_list, *read_list;
    BOOLEAN use_rule_specificity;
#else
    LIST *open_list, *closed_list, *write_list;
#endif
};


static BOOLEAN UserServer__IsPathPermitted(
    const UserServer__FileRules *rules, WCHAR *path, BOOL write_access)
{
    //
    // strip the stream name for matching, exactly as the driver does
    //

    WCHAR *colon = NULL;
    WCHAR *sep = wcsrchr(path, L'\\');
    if (sep)
        colon = wcschr(sep, L':');
    if (colon)
        *colon = L'\0';

#ifdef USE_MATCH_PATH_EX
    ULONG mp_flags = SbieDll_MatchPathImpl(
        rules->use_rule_specificity, path, rules->normal_list,
        rules->open_list, rules->closed_list, rules->write_list,
        rules->read_list);
#else
    ULONG mp_flags = SbieDll_MatchPathImpl(
        path, rules->open_list, rules->closed_list, rules->write_list);
#endif

    if (colon)
        *colon = L':';

    if (write_access && (!PATH_IS_OPEN(mp_flags) || PATH_IS_READ(mp_flags)))
        return FALSE;
    if (PATH_IS_CLOSED(mp_flags) || PATH_IS_WRITE(mp_flags))
        return FALSE;
    return TRUE;
}


//
// the device component has to be complete:  a plain 22 character prefix test
// also accepts \Device\HarddiskVolumeShadowCopy1\..., which exposes a whole
// snapshot of the volume under a name that no ClosedFilePath written for the
// real volume can match.  an empty path component is likewise never legitimate
//

static BOOLEAN UserServer__IsDiskVolumePath(const WCHAR *path)
{
    if (_wcsnicmp(path, L"\\Device\\HarddiskVolume", 22) != 0)
        return FALSE;

    const WCHAR *p = path + 22;
    if (*p < L'0' || *p > L'9')
        return FALSE;
    while (*p >= L'0' && *p <= L'9')
        ++p;
    if (*p != L'\\')
        return FALSE;

    if (wcsstr(p, L"\\\\"))
        return FALSE;

    return TRUE;
}


ULONG UserServer::OpenFile(WorkerArgs *args)
{
    USER_OPEN_FILE_REQ *req = (USER_OPEN_FILE_REQ *)args->req_buf;
    USER_OPEN_FILE_RPL *rpl = (USER_OPEN_FILE_RPL *)args->rpl_buf;

    if (args->req_len < sizeof(USER_OPEN_FILE_REQ))
        return STATUS_INFO_LENGTH_MISMATCH;

    //
    // FileNameOffset, EaBufferOffset and EaLength are all caller supplied
    // and were used without validation:  the path pointer could be aimed
    // anywhere relative to the request, and the Ea buffer passed to
    // NtCreateFile below could be made to read past the end of it
    //

    if (req->FileNameOffset < sizeof(USER_OPEN_FILE_REQ)
            || (req->FileNameOffset & 1)
            || (ULONG64)req->FileNameOffset + sizeof(WCHAR) > args->req_len)
        return STATUS_INFO_LENGTH_MISMATCH;

    if (req->EaLength) {
        if (req->EaBufferOffset < sizeof(USER_OPEN_FILE_REQ)
                || (ULONG64)req->EaBufferOffset + (ULONG64)req->EaLength
                                                        > args->req_len)
            return STATUS_INFO_LENGTH_MISMATCH;
    }

    WCHAR* path_buff = (WCHAR*)(((UCHAR*)req) + req->FileNameOffset);

    //
    // there is no FileNameSize in this request, so the path has to be
    // terminated inside the message or every string operation below runs
    // off the end of it
    //

    ULONG path_max = (args->req_len - req->FileNameOffset) / sizeof(WCHAR);
    ULONG path_len = 0;
    while (path_len < path_max && path_buff[path_len])
        ++path_len;
    if (path_len >= path_max)
        return STATUS_INFO_LENGTH_MISMATCH;

    //
    // check if the caller belongs to our session
    //

    ULONG session_id;
    WCHAR boxname[BOXNAME_COUNT];
    if (!NT_SUCCESS(SbieApi_QueryProcess((HANDLE)(ULONG_PTR)args->pid, boxname, NULL, NULL, &session_id))
     || session_id != m_SessionId 
     || !SbieApi_QueryConfBool(boxname, L"EnableEFS", FALSE)) {

        return STATUS_ACCESS_DENIED;
    }

    __declspec(align(8)) SCertInfo CertInfo = { 0 };
    if (!NT_SUCCESS(SbieApi_QueryDrvInfo(-1, &CertInfo, sizeof(CertInfo))) || !(CertInfo.active && CertInfo.opt_enc)) {
        const WCHAR* strings[] = { boxname, L"EnableEFS", NULL };
        SbieApi_LogMsgExt(session_id, 6004, strings);
        return STATUS_ACCESS_DENIED;
    } 

    //
    // check if operation is permitted, it must be for a file on a disk
    // and the file access rules must allow for the access
    //

    if (! UserServer__IsDiskVolumePath(path_buff))
        return STATUS_ACCESS_DENIED;

    //
    // the very same string is matched against the box's file rules below
    // and then handed to NtCreateFile, so it has to be canonical:  a ".."
    // component lets the matcher see a permitted path while the object
    // manager resolves it somewhere else entirely.  this mirrors the ".."
    // rejection added to CheckBoxFilePath for ID-42
    //

    for (const WCHAR *p = path_buff; (p = wcsstr(p, L"..")) != NULL; p += 2) {

        BOOLEAN at_start = (p == path_buff) || (p[-1] == L'\\');
        BOOLEAN at_end   = (p[2] == L'\0')  || (p[2] == L'\\');

        if (at_start && at_end)
            return STATUS_ACCESS_DENIED;
    }


    BOOL write_access = FALSE;

#define FILE_DENIED_ACCESS ~(                                           \
    STANDARD_RIGHTS_READ | GENERIC_READ | SYNCHRONIZE | READ_CONTROL |  \
    FILE_READ_DATA | FILE_READ_EA | FILE_READ_ATTRIBUTES | FILE_EXECUTE)
            
    if (req->DesiredAccess & FILE_DENIED_ACCESS)
        write_access = TRUE;
            
    if (req->CreateDisposition != FILE_OPEN)
        write_access = TRUE;

    if (req->CreateOptions & FILE_DELETE_ON_CLOSE)
        write_access = TRUE;

#undef FILE_DENIED_ACCESS

    POOL *pool;
    UserServer__FileRules rules = { 0 };

    if (!NT_SUCCESS(GetProcessPathList('fo', args->pid, (void **)&pool, &rules.open_list))
     || !NT_SUCCESS(GetProcessPathList('fc', args->pid, (void **)&pool, &rules.closed_list))
     || !NT_SUCCESS(GetProcessPathList('fr', args->pid, (void **)&pool, &rules.write_list))
#ifdef USE_MATCH_PATH_EX
     || !NT_SUCCESS(GetProcessPathList('fn', args->pid, (void **)&pool, &rules.normal_list))
     || !NT_SUCCESS(GetProcessPathList('fw', args->pid, (void **)&pool, &rules.read_list))
#endif
        )  
        return STATUS_INTERNAL_ERROR;

#ifdef USE_MATCH_PATH_EX
    ULONG64 Dll_ProcessFlags = SbieApi_QueryProcessInfo((HANDLE)args->pid, 0);

    rules.use_rule_specificity =
        (Dll_ProcessFlags & SBIE_FLAG_RULE_SPECIFICITY) != 0;
    //BOOLEAN use_privacy_mode = (Dll_ProcessFlags & SBIE_FLAG_PRIVACY_MODE) != 0;
#endif

    //
    // the path lists stay alive past the open:  the resolved name has to be
    // checked against the same rules once the object manager has followed
    // whatever reparse points were on the way
    //

    if (! UserServer__IsPathPermitted(&rules, path_buff, write_access)) {
        Pool_Delete(pool);
        return STATUS_ACCESS_DENIED;
    }

    //
    // open the file on behalf of the caller
    //

    OBJECT_ATTRIBUTES objattrs;
    UNICODE_STRING objname;
    InitializeObjectAttributes(
        &objattrs, &objname, OBJ_CASE_INSENSITIVE, NULL, NULL);

    RtlInitUnicodeString(&objname, path_buff);

    LARGE_INTEGER AllocSize;
    AllocSize.QuadPart = req->AllocationSize;

    void* pEaBuff = NULL;
    if (req->EaBufferOffset != 0)
        pEaBuff = ((UCHAR*)req) + req->EaBufferOffset;

    HANDLE hFile;
    IO_STATUS_BLOCK IoStatusBlock;
    rpl->error = NtCreateFile(&hFile, req->DesiredAccess, &objattrs, &IoStatusBlock, AllocSize.QuadPart != 0 ? &AllocSize : NULL, 
        req->FileAttributes, req->ShareAccess, req->CreateDisposition, req->CreateOptions, pEaBuff, req->EaLength);
    rpl->Status = IoStatusBlock.Status;
    rpl->Information = IoStatusBlock.Information;

    if (NT_SUCCESS(rpl->error)) {

        //
        // re-evaluate the name that was actually resolved (see the reparse
        // note above).  anything we cannot read back, or that no longer sits
        // on a plain disk volume, or that the rules do not permit on its own,
        // fails closed
        //

        BOOLEAN resolved_ok = FALSE;

        const ULONG name_len =
            (ULONG)sizeof(OBJECT_NAME_INFORMATION) + 4096 * sizeof(WCHAR);
        OBJECT_NAME_INFORMATION *name_info = (OBJECT_NAME_INFORMATION *)
            HeapAlloc(GetProcessHeap(), 0, name_len);

        if (name_info) {

            ULONG ret_len = 0;
            if (NT_SUCCESS(NtQueryObject(hFile, ObjectNameInformation,
                                         name_info, name_len, &ret_len))
                    && name_info->Name.Buffer
                    && name_info->Name.Length
                    && (ULONG)sizeof(OBJECT_NAME_INFORMATION)
                            + name_info->Name.Length + sizeof(WCHAR)
                                                            <= name_len) {

                // the query returns a counted string; terminate it in the
                // slack we allocated so it can be matched as a C string
                WCHAR *resolved = name_info->Name.Buffer;
                resolved[name_info->Name.Length / sizeof(WCHAR)] = L'\0';

                resolved_ok = (_wcsicmp(resolved, path_buff) == 0)
                           || (UserServer__IsDiskVolumePath(resolved)
                               && UserServer__IsPathPermitted(
                                        &rules, resolved, write_access));
            }

            HeapFree(GetProcessHeap(), 0, name_info);
        }

        if (! resolved_ok) {

            //
            // denying the handle is not enough when the create already made
            // the file:  a redirected FILE_CREATE would otherwise leave a
            // zero byte file planted outside the box.
            //
            // hFile carries the caller's DesiredAccess, which normally has no
            // DELETE, so setting the disposition on it just fails - measured:
            // the planted file survived.  Re-open the *same file object* by
            // handle instead (RootDirectory = hFile with an empty name), which
            // asks for DELETE explicitly and, because no name is resolved a
            // second time, cannot be steered somewhere else in between - the
            // by-name re-open that would be the obvious alternative is exactly
            // the TOCTOU this handler is being hardened against.
            //
            // Still best effort: it needs DELETE on the object, which the
            // creating user normally has but is not guaranteed.
            //

            if (IoStatusBlock.Information == FILE_CREATED) {

                UNICODE_STRING empty;
                OBJECT_ATTRIBUTES delattrs;
                IO_STATUS_BLOCK iosb;
                HANDLE hDel = NULL;

                RtlInitUnicodeString(&empty, L"");
                InitializeObjectAttributes(&delattrs, &empty,
                                           OBJ_CASE_INSENSITIVE, hFile, NULL);

                if (NT_SUCCESS(NtOpenFile(&hDel, DELETE | SYNCHRONIZE,
                        &delattrs, &iosb,
                        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                        FILE_SYNCHRONOUS_IO_NONALERT))) {

                    FILE_DISPOSITION_INFORMATION disp;
                    disp.DeleteFileOnClose = TRUE;
                    NtSetInformationFile(hDel, &iosb, &disp, sizeof(disp),
                                         FileDispositionInformation);
                    NtClose(hDel);
                }
            }

            NtClose(hFile);
            Pool_Delete(pool);
            return STATUS_ACCESS_DENIED;
        }

        //
        // duplicate the handle into the calling process, and close our own
        //

        HANDLE hProcess = OpenProcess(PROCESS_DUP_HANDLE, FALSE, args->pid);
        if (hProcess) {
            DuplicateHandle(NtCurrentProcess(), hFile, hProcess, (HANDLE*)&rpl->FileHandle, req->DesiredAccess, FALSE, 0);
            CloseHandle(hProcess);
        }
        else
            rpl->error = STATUS_UNSUCCESSFUL;

        NtClose(hFile);
    }

    Pool_Delete(pool);

    args->rpl_len = sizeof(USER_OPEN_FILE_RPL);
    return STATUS_SUCCESS;
}


//---------------------------------------------------------------------------
// OpenFile
//---------------------------------------------------------------------------


ULONG UserServer::OpenDocument(WorkerArgs *args)
{
    USER_SHELL_EXEC_REQ *req = (USER_SHELL_EXEC_REQ *)args->req_buf;

    if (args->req_len < sizeof(ULONG) + sizeof(req->FileNameOffset)
        || req->FileNameOffset < sizeof(ULONG) + sizeof(req->FileNameOffset))
        return STATUS_INFO_LENGTH_MISMATCH;

    WCHAR* path_buff = UserServer_GetReqStringByOffset(req, args->req_len, req->FileNameOffset);
    WCHAR* createdImage = NULL;
    WCHAR* launchPath = NULL;
    const WCHAR* effectiveLaunchPath = NULL;
    if (!path_buff)
        return STATUS_INFO_LENGTH_MISMATCH;

    // The legacy request has an eight-byte header and places the filename at
    // offset eight. Do not use req_len to detect the optional fields because
    // it includes the variable-length filename payload.
    if (req->FileNameOffset >= sizeof(USER_SHELL_EXEC_REQ)) {
        if (req->ImageNameOffset != 0) {
            createdImage = UserServer_GetReqStringByOffset(req, args->req_len, req->ImageNameOffset);
            if (!createdImage)
                return STATUS_INFO_LENGTH_MISMATCH;
        }
        if (req->LaunchPathOffset != 0) {
            launchPath = UserServer_GetReqStringByOffset(req, args->req_len, req->LaunchPathOffset);
            if (!launchPath)
                return STATUS_INFO_LENGTH_MISMATCH;
        }
    }

    // Always send two ULONGs: rpl_buf[0] = status, rpl_buf[1] = fallback flags.
    args->rpl_len = 2 * sizeof(ULONG);
    ((ULONG*)args->rpl_buf)[1] = 0;

    //
    // check if the caller belongs to our session
    //

    ULONG session_id;
    WCHAR boxname[BOXNAME_COUNT];
    WCHAR image[96];
    WCHAR sid[96];
    if (!NT_SUCCESS(SbieApi_QueryProcess((HANDLE)(ULONG_PTR)args->pid, boxname, image, sid, &session_id))
     || session_id != m_SessionId) {

        return STATUS_ACCESS_DENIED;
    }

    ULONG64 caller_process_flags = SbieApi_QueryProcessInfo(
        (HANDLE)(ULONG_PTR)args->pid, 0);

    if (launchPath && *launchPath) {
        effectiveLaunchPath = UserServer_GetValidatedLaunchPath(
            launchPath,
            createdImage,
            (HANDLE)(ULONG_PTR)args->pid);
        if (!effectiveLaunchPath) {
            ((ULONG*)args->rpl_buf)[1] = USER_DOCUMENT_FALLBACK_TO_SOURCE |
                USER_DOCUMENT_FALLBACK_DENY_BREAKOUT;
            return STATUS_SUCCESS;
        }
    }

    //
    // check the BreakoutDocument list and execute if ok
    //

    if (!UserServer_AreBreakoutRulesEnabled(boxname)) {
        ((ULONG*)args->rpl_buf)[1] = USER_DOCUMENT_FALLBACK_TO_SOURCE;
        return STATUS_SUCCESS;
    }

    ULONG path_len = (ULONG)wcslen(path_buff);
    {
        const BOOLEAN explicit_image_launch = effectiveLaunchPath ? TRUE : FALSE;
        WCHAR handlerImage[96] = { 0 };
        WCHAR handlerPathBuf[MAX_PATH] = { 0 };
        const WCHAR* policyImage = image;
        const WCHAR* policyPath = NULL;

        if (explicit_image_launch) {
            const WCHAR* slash = wcsrchr(effectiveLaunchPath, L'\\');
            const WCHAR* otherSlash = wcsrchr(effectiveLaunchPath, L'/');
            if (otherSlash && (!slash || otherSlash > slash))
                slash = otherSlash;
            policyImage = (slash && slash[1]) ? slash + 1 : effectiveLaunchPath;
            policyPath = effectiveLaunchPath;
        }
        else if (UserServer_ResolveAssociatedHandler(
                     path_buff,
                     handlerImage,
                     (ULONG)_countof(handlerImage),
                     handlerPathBuf,
                     (ULONG)_countof(handlerPathBuf))) {
            policyImage = handlerImage;
            policyPath = handlerPathBuf;
        }

        LONG bd_priority = -1;
        LONG bf_priority = -1;
        LONG ff_priority = -1;
        LONG fp_priority = -1;
        LONG bp_priority = -1;
        BOOLEAN evaluation_failed = FALSE;
        BOOLEAN disabled_target = FALSE;
        const BOOLEAN bf_use_rule_extensions = UserServer_UseRuleExtensions(boxname, L"BreakoutFolder");
        BOOLEAN bf_host_path_known = FALSE;
        BOOLEAN bf_host_path_result = FALSE;
        USERSERVER_BREAKOUT_RULE_LIST_SCOPE breakout_rule_scope;
        if (breakout_rule_scope.pool) {
            breakout_rule_scope.breakout_document_cache_complete =
                SbieSvc_LoadRuntimeRulesetForSetting(
                    boxname,
                    L"BreakoutDocument",
                    UserServer_UseRuleExtensions(boxname, L"BreakoutDocument") ? 1 : 0,
                    UserServer_AdjustDocumentRule,
                    NULL,
                    &breakout_rule_scope.ruleset) ? TRUE : FALSE;
            breakout_rule_scope.breakout_folder_cache_complete =
                SbieSvc_LoadRuntimeRulesetForSetting(
                    boxname,
                    L"BreakoutFolder",
                    bf_use_rule_extensions ? 1 : 0,
                    UserServer_AdjustFolderRule,
                    NULL,
                    &breakout_rule_scope.ruleset) ? TRUE : FALSE;
        }

        WCHAR targetBox[BOXNAME_COUNT] = { 0 };
        BOOLEAN bd_match = FALSE;
        ULONG bd_level = (ULONG)-1;
        BOOLEAN has_target = FALSE;

        if (breakout_rule_scope.breakout_document_cache_complete) {
            UserServer_UpdateCachedBreakoutDocumentWinner(
                boxname,
                &breakout_rule_scope.ruleset,
                image,
                path_buff,
                path_len,
                &bd_match,
                &bd_priority,
                &bd_level,
                &has_target,
                targetBox,
                BOXNAME_COUNT,
                &evaluation_failed, &disabled_target);
        }
        else {
            UserServer_UpdateBreakoutDocumentWinner(
                boxname,
                image,
                path_buff,
                path_len,
                &bd_match,
                &bd_priority,
                &bd_level,
                &has_target,
                targetBox,
                BOXNAME_COUNT,
                &evaluation_failed, &disabled_target);
        }

        // Check the effective launch image as an additional document-rule scope.
        // For explicit launches the basename comes from the host-validated path;
        // the caller-supplied image field is only a consistency check.
        if (_wcsicmp(policyImage, image) != 0) {
            if (breakout_rule_scope.breakout_document_cache_complete) {
                UserServer_UpdateCachedBreakoutDocumentWinner(
                    boxname,
                    &breakout_rule_scope.ruleset,
                    policyImage,
                    path_buff,
                    path_len,
                    &bd_match,
                    &bd_priority,
                    &bd_level,
                    &has_target,
                    targetBox,
                    BOXNAME_COUNT,
                    &evaluation_failed, &disabled_target);
            }
            else {
                UserServer_UpdateBreakoutDocumentWinner(
                    boxname,
                    policyImage,
                    path_buff,
                    path_len,
                    &bd_match,
                    &bd_priority,
                    &bd_level,
                    &has_target,
                    targetBox,
                    BOXNAME_COUNT,
                    &evaluation_failed, &disabled_target);
            }
        }

        // ForceFolder: check if document's directory matches any ForceFolder rule.
        // Capture the match result for use as force_folder_match (scope-aware).
        const BOOLEAN force_rules_enabled = UserServer_AreForceRulesEnabled(boxname);
        BOOLEAN force_children_rules_loaded = FALSE;
        if (force_rules_enabled && breakout_rule_scope.pool) {
            force_children_rules_loaded = SbieSvc_LoadRuntimeRulesetForSetting(
                boxname,
                L"ForceChildren",
                UserServer_UseRuleExtensions(boxname, L"ForceChildren") ? 1 : 0,
                NULL,
                NULL,
                &breakout_rule_scope.ruleset) ? TRUE : FALSE;
        }
        if (force_rules_enabled && !force_children_rules_loaded)
            evaluation_failed = TRUE;
        BOOLEAN ff_match = FALSE;
        if (force_rules_enabled)
            ff_match = UserServer_GetForceFolderPriority(boxname, policyImage, path_buff, path_len, &ff_priority, &evaluation_failed);

        // ForceProcess/BreakoutProcess target the effective launch image.
        ULONG policyPathLen = (policyPath && policyPath[0]) ? (ULONG)wcslen(policyPath) : 0;
        BOOLEAN fp_match = FALSE;
        if (force_rules_enabled) {
            fp_match = UserServer_QueryImageRuleMatch(
                boxname,
                L"ForceProcess",
                policyImage,
                policyPath,
                policyPathLen,
                &fp_priority,
                NULL,
                0,
                &evaluation_failed, &disabled_target);
        }

        // BreakoutFolder checks the effective launch path (explicit image path or handler path).
        WCHAR bf_targetBox[BOXNAME_COUNT] = { 0 };
        BOOLEAN bf_match = FALSE;
        BOOLEAN bf_has_target = FALSE;
        if (policyPath && policyPath[0]) {
            const WCHAR* policySlash = wcsrchr(policyPath, L'\\');
            if (policySlash && policySlash > policyPath) {
                ULONG handlerDirLen = (ULONG)(policySlash - policyPath);
                if (breakout_rule_scope.breakout_folder_cache_complete) {
                    bf_match = UserServer_GetCachedBreakoutFolderResult(
                        boxname,
                        &breakout_rule_scope.ruleset,
                        policyImage,
                        policyPath,
                        handlerDirLen,
                        bf_use_rule_extensions,
                        (HANDLE)(ULONG_PTR)args->pid,
                        &bf_host_path_known,
                        &bf_host_path_result,
                        &bf_priority,
                        NULL,
                        &bf_has_target,
                        bf_targetBox,
                        BOXNAME_COUNT,
                        &evaluation_failed, &disabled_target);
                }
                else {
                    bf_match = UserServer_GetBreakoutFolderPriority(
                        boxname,
                        policyImage,
                        policyPath,
                        handlerDirLen,
                        bf_use_rule_extensions,
                        (HANDLE)(ULONG_PTR)args->pid,
                        &bf_host_path_known,
                        &bf_host_path_result,
                        &bf_priority,
                        &evaluation_failed, &disabled_target);
                    bf_has_target = UserServer_GetBreakoutFolderTarget(
                        boxname,
                        policyImage,
                        policyPath,
                        handlerDirLen,
                        bf_use_rule_extensions,
                        (HANDLE)(ULONG_PTR)args->pid,
                        &bf_host_path_known,
                        &bf_host_path_result,
                        bf_targetBox,
                        BOXNAME_COUNT,
                        &evaluation_failed, &disabled_target);
                }
            }
        }

        // BreakoutProcess: check if the effective launch image also matches a BreakoutProcess
        // rule. When BreakoutProcess has a lower priority number than BreakoutDocument,
        // BP wins the breakout-side contest and its TargetBox (if any) is used.
        WCHAR bp_targetBox[BOXNAME_COUNT] = { 0 };
        BOOLEAN bp_match = UserServer_QueryImageRuleMatch(
            boxname,
            L"BreakoutProcess",
            policyImage,
            policyPath,
            policyPathLen,
            &bp_priority,
            bp_targetBox,
            BOXNAME_COUNT,
            &evaluation_failed, &disabled_target);

        if (evaluation_failed || disabled_target) {
            // Neither incomplete policy nor a disabled target can authorize a host launch.
            ((ULONG*)args->rpl_buf)[1] = USER_DOCUMENT_FALLBACK_TO_SOURCE |
                USER_DOCUMENT_FALLBACK_DENY_BREAKOUT;
            if (disabled_target)
                ((ULONG*)args->rpl_buf)[1] |= USER_DOCUMENT_FALLBACK_DISABLED_TARGET;
            return STATUS_SUCCESS;
        }

        // First arbitrate within process-start breakout rules: BreakoutProcess vs BreakoutFolder.
        // Tie behavior follows process-start semantics: BreakoutProcess wins equal priority.
        BOOLEAN breakout_pf_match = FALSE;
        LONG breakout_pf_priority = -1;
        BOOLEAN breakout_pf_has_target = FALSE;
        WCHAR breakout_pf_targetBox[BOXNAME_COUNT] = { 0 };

        UserServer_SelectBreakoutProcessFolderWinner(
            bp_match,
            bp_priority,
            bp_targetBox,
            bf_match,
            bf_priority,
            bf_has_target,
            bf_targetBox,
            &breakout_pf_match,
            &breakout_pf_priority,
            &breakout_pf_has_target,
            breakout_pf_targetBox,
            BOXNAME_COUNT);

        if (!bd_match && !breakout_pf_match) {
            ((ULONG*)args->rpl_buf)[1] = USER_DOCUMENT_FALLBACK_TO_SOURCE;
            return STATUS_SUCCESS;
        }

        // Arbitrate within the breakout side: BreakoutDocument vs the winning
        // process-start breakout rule (BreakoutProcess or BreakoutFolder).
        // No explicit priority (= -1) loses to any explicit priority (>= 0).
        // On equal priority, BreakoutDocument wins. Both unset priorities are
        // treated as an equal-priority tie.
        BOOLEAN bd_wins = bd_match ? TRUE : FALSE;
        if (bd_match && breakout_pf_match)
            bd_wins = ProgramControl_IsPrimaryPreferredByPriority(bd_priority, breakout_pf_priority, 1) ? TRUE : FALSE;

        // The effective breakout priority for comparison against force rules.
        LONG breakout_winner_priority = bd_wins ? bd_priority : breakout_pf_priority;

        // Apply target from the breakout-side winner only.
        BOOLEAN has_target_effective = FALSE;
        if (bd_wins)
            has_target_effective = has_target ? TRUE : FALSE;
        else if (breakout_pf_has_target && breakout_pf_targetBox[0] != L'\0') {
            wcscpy_s(targetBox, BOXNAME_COUNT, breakout_pf_targetBox);
            has_target_effective = TRUE;
        }

        // Combined force priority: take the most specific (lowest number) among
        // matching ForceChildren, ForceFolder, and ForceProcess rules that carry
        // explicit Priority=N.
        LONG force_priority = -1;
        BOOLEAN force_has_priority = FALSE;
        BOOLEAN caller_forced_by_children = FALSE;
        BOOLEAN force_children_match = FALSE;
        BOOLEAN force_children_inspection_complete = FALSE;
        BOOLEAN force_children_has_priority = FALSE;
        LONG force_children_priority = -1;

        if (force_rules_enabled && force_children_rules_loaded) {
            force_children_match = UserServer_QueryForceChildrenLineage(
                boxname,
                args->pid,
                &breakout_rule_scope.ruleset,
                &force_children_inspection_complete,
                &force_children_has_priority,
                &force_children_priority,
                &evaluation_failed);
            if (force_children_match)
                caller_forced_by_children = TRUE;
        }
        if (evaluation_failed) {
            ((ULONG*)args->rpl_buf)[1] = USER_DOCUMENT_FALLBACK_TO_SOURCE |
                USER_DOCUMENT_FALLBACK_DENY_BREAKOUT;
            return STATUS_SUCCESS;
        }

        if (force_rules_enabled &&
            (caller_process_flags & SBIE_FLAG_FORCED_CHILD_PROCESS)) {
            caller_forced_by_children = TRUE;
            if (!force_children_inspection_complete || !force_children_match) {
                // Keep an authoritative inherited flag fail-closed if the
                // process lineage was incomplete or found no applicable rule.
                force_children_match = TRUE;
                force_children_has_priority = TRUE;
                force_children_priority = 0;
            }
        }

        if (ff_priority >= 0) {
            force_has_priority = TRUE;
            force_priority = ff_priority;
        }
        if (fp_priority >= 0) {
            if (!force_has_priority || fp_priority < force_priority) {
                force_has_priority = TRUE;
                force_priority = fp_priority;
            }
        }
        if (force_children_has_priority &&
            (!force_has_priority || force_children_priority < force_priority)) {
            force_has_priority = TRUE;
            force_priority = force_children_priority;
        }
        BOOLEAN breakout_has_priority = (breakout_winner_priority >= 0);

        // Default: breakout wins only when TargetBox is explicitly specified.
        // For BREAKOUT_UNBOXED (no TargetBox), ForceProcess/ForceFolder dominates
        // unless breakout has an explicit lower Priority=N to override it.
        // has_target_effective and breakout_winner_priority reflect the breakout-side
        // winner across BreakoutDocument, BreakoutProcess, and BreakoutFolder.
        SBIE_POLICY_DECISION decision = UserServer_ResolveDocumentPolicy(
            caller_forced_by_children,
            force_children_match,
            has_target_effective,
            bp_match ? 1 : 0,
            bf_match ? 1 : 0,
            bd_match ? 1 : 0,
            fp_match ? 1 : 0,        // force_process_match: handler image vs ForceProcess rules
            ff_match ? 1 : 0,        // force_folder_match: scope-aware result from GetForceFolderPriority
            force_has_priority,
            force_priority,
            breakout_has_priority,
            breakout_winner_priority);

        if (decision == SBIE_DECISION_FORCE_SAME_BOX ||
            decision == SBIE_DECISION_FORCE_OTHER_BOX ||
            decision == SBIE_DECISION_DENY_FALLBACK ||
            decision == SBIE_DECISION_NO_MATCH) {
            // Policy says keep document in source box; signal fallback without logging an error.
            ((ULONG*)args->rpl_buf)[1] = USER_DOCUMENT_FALLBACK_TO_SOURCE;
            return STATUS_SUCCESS;
        }

        // For box-only files (missing on host), breakout launch from the service
        // cannot resolve the document path. Fall back to source-box handling.
        if (UserServer_ShouldFallbackToSourceOnHostMissingPath(path_buff)) {
            ((ULONG*)args->rpl_buf)[1] = USER_DOCUMENT_FALLBACK_TO_SOURCE | USER_DOCUMENT_FALLBACK_DENY_BREAKOUT;
            return STATUS_SUCCESS;
        }

        // When BreakoutUseTargetDir is set, use the document's parent directory
        // as the working directory for the launched viewer, not the Launcher's home path.
        WCHAR doc_dir[MAX_PATH] = { 0 };
        if (SbieDll_GetSettingsForName_bool(boxname, image, L"BreakoutUseTargetDir", FALSE)) {
            const WCHAR* last_sep = wcsrchr(path_buff, L'\\');
            if (last_sep && last_sep > path_buff) {
                ULONG dir_len = (ULONG)(last_sep - path_buff + 1);
                if (dir_len < MAX_PATH) {
                    wmemcpy(doc_dir, path_buff, dir_len);
                    doc_dir[dir_len] = L'\0';
                }
            }
        }

        if (decision == SBIE_DECISION_BREAKOUT_TARGET_BOX) {

            if (_wcsicmp(targetBox, boxname) == 0) {
                // Keep same-box documents local without re-entering breakout routing.
                ((ULONG*)args->rpl_buf)[1] = USER_DOCUMENT_FALLBACK_TO_SOURCE | USER_DOCUMENT_FALLBACK_DENY_BREAKOUT;
                return STATUS_SUCCESS;
            }

            LONG target_enabled_status = SbieApi_Call(
                    API_IS_BOX_ENABLED, 3,
                    (ULONG_PTR)targetBox, (ULONG_PTR)sid, (ULONG_PTR)session_id);
            if (!NT_SUCCESS(target_enabled_status)) {
                // Target box not available; signal fallback without logging SBIE2203.
                ((ULONG*)args->rpl_buf)[1] = USER_DOCUMENT_FALLBACK_TO_SOURCE;
                return STATUS_SUCCESS;
            }

            ULONG launch_status = UserServer_OpenDocumentInTargetBox(
                targetBox,
                effectiveLaunchPath,
                path_buff,
                doc_dir[0] ? doc_dir : NULL);
            if (!NT_SUCCESS(launch_status) && UserServer_ShouldFallbackToSourceOnLaunchFailure(launch_status)) {
                ((ULONG*)args->rpl_buf)[1] = USER_DOCUMENT_FALLBACK_TO_SOURCE;
                return STATUS_SUCCESS;
            }
            return launch_status;
        }

        // BREAKOUT_UNBOXED: open the document with DFP set on this worker so
        // the document handler inherits DFP and is not re-forced by ForceProcess.
        ULONG launch_status = UserServer_OpenDocumentUnboxed(
            effectiveLaunchPath,
            path_buff,
            doc_dir[0] ? doc_dir : NULL);
        if (!NT_SUCCESS(launch_status) && UserServer_ShouldFallbackToSourceOnLaunchFailure(launch_status)) {
            ((ULONG*)args->rpl_buf)[1] = USER_DOCUMENT_FALLBACK_TO_SOURCE;
            return STATUS_SUCCESS;
        }
        return launch_status;
    }

    return STATUS_ACCESS_DENIED;
}


//---------------------------------------------------------------------------
// GetProcessPathList
//---------------------------------------------------------------------------


ULONG UserServer::GetProcessPathList(ULONG path_code,
    ULONG pid, void **out_pool, LIST **out_list)
{
    const HANDLE xpid = (HANDLE)(ULONG_PTR)pid;

    ULONG len;
    LONG status = SbieApi_QueryPathList(path_code, &len, NULL, xpid, TRUE);
    if (status != 0)
        return status;

    status = STATUS_INSUFFICIENT_RESOURCES;

    POOL *pool = Pool_Create();
    if (! pool)
        return status;

    WCHAR *path = (WCHAR *)Pool_Alloc(pool, len);
    LIST *list = (LIST *)Pool_Alloc(pool, sizeof(LIST));

    if (path && list)
        status = SbieApi_QueryPathList(path_code, NULL, path, xpid, TRUE);

    if (status != STATUS_SUCCESS) {
        Pool_Delete(pool);
        return status;
    }

    List_Init(list);
    while (*((ULONG*)path) != -1) {
        ULONG level = *((ULONG*)path);
        path += sizeof(ULONG)/sizeof(WCHAR);
        PATTERN *pattern = Pattern_Create(pool, path, TRUE, level);
        if (! pattern) {
            Pool_Delete(pool);
            return status;
        }
        List_Insert_After(list, NULL, pattern);
        path += wcslen(path) + 1;
    }

    *out_pool = pool;
    *out_list = list;

    return STATUS_SUCCESS;
}


//---------------------------------------------------------------------------
// CheckProcessPathList
//---------------------------------------------------------------------------


//bool UserServer::CheckProcessPathList(LIST *list, const WCHAR *string)
//{
//    BOOLEAN ret = FALSE;
//
//    ULONG length = wcslen(string);
//    ULONG path_len = (length + 1) * sizeof(WCHAR);
//    WCHAR* path_lwr = (WCHAR*)HeapAlloc(GetProcessHeap(), 0, path_len);
//    if (!path_lwr) {
//        SbieApi_Log(2305, NULL);
//        goto finish;
//    }
//    memcpy(path_lwr, string, path_len);
//    path_lwr[length] = L'\0';
//    _wcslwr(path_lwr);
//
//    PATTERN *pat = (PATTERN *)List_Head(list);
//    while (pat) {
//        if (Pattern_Match(pat, path_lwr, length)) {
//            ret = TRUE;
//            goto finish;
//        }
//        pat = (PATTERN *)List_Next(pat);
//    }
//
//finish:
//    HeapFree(GetProcessHeap(), HEAP_GENERATE_EXCEPTIONS, path_lwr);
//
//    return ret;
//}
