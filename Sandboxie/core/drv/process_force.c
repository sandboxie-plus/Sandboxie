/*
 * Copyright 2004-2020 Sandboxie Holdings, LLC 
 * Copyright 2020 David Xanatos, xanasoft.com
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
// Process force checking
//---------------------------------------------------------------------------


#include "process.h"
#include "box.h"
#include "util.h"
#include "session.h"
#include "conf.h"
#include "file.h"
#include "token.h"
#include "common/pattern.h"
#include "common/my_version.h"
#define PROGRAM_CONTROL_RULE_NO_CRT
#define PROGRAM_CONTROL_RULE_NO_QUERY_HELPERS
#include "common/program_control_runtime.h"
#include "common/program_control_rule.h"
#undef PROGRAM_CONTROL_RULE_NO_CRT
#undef PROGRAM_CONTROL_RULE_NO_QUERY_HELPERS

static BOOLEAN Process_UseRuleExtensions(const WCHAR *boxname, const WCHAR *setting)
{
    if (!ProgramControl_IsRuleExtensionSetting(setting))
        return TRUE;

    return Conf_Get_Boolean(boxname, L"UseForceBreakoutRuleExtensions", 0, FALSE);
}

static BOOLEAN Process_AreBreakoutRulesEnabled(const WCHAR *boxname)
{
    return Conf_Get_Boolean(boxname, L"DisableBreakoutRules", 0, FALSE) ? FALSE : TRUE;
}


//---------------------------------------------------------------------------
// Structures and Types
//---------------------------------------------------------------------------


// Legacy Alert storage belongs to one evaluation, independently of runtime pools.
typedef struct _FORCE_ALERT_POOL {
    POOL *pool;
    BOOLEAN attempted;
} FORCE_ALERT_POOL;

typedef struct _FORCE_BOX {

    LIST_ELEM list_elem;
    BOX *box;
    POOL *RuntimePool;
    SBIE_RT_RULESET RuntimeRuleset;
    POOL *AlertRuntimePool;
    SBIE_RT_RULESET AlertRuntimeRuleset;
    LIST ForceFolder;
    LIST ForceProcess;
    LIST ForceChildren;
    LIST AlertFolder;
    LIST AlertProcess;
    LIST HostInjectProcess;
    LIST BreakoutFolder;
    LIST BreakoutProcess;
    LIST BreakoutDocument;
    BOOLEAN ForceRulesEnabled;
    BOOLEAN RuntimeEvaluationFailed;
    BOOLEAN ForceCandidateMatched;
    BOOLEAN ForceCandidateProcessed;
    BOOLEAN ForceCandidateHasPriority;
    BOOLEAN ForceCandidateFromChildren;
    LONG ForceCandidatePriority;
    ULONG ForceCandidateLegacyStage;
    ULONG ForceCandidateLegacySuborder;

} FORCE_BOX;

typedef struct _FORCE_ENTRY {

    LIST_ELEM list_elem;
    ULONG buf_len;
    ULONG len;
    WCHAR *buf;
    PATTERN *pat;
    BOOLEAN has_priority;
    LONG priority;
    BOOLEAN has_recursive;
    LONG recursive_min_depth;
    LONG recursive_depth;
    BOOLEAN recursive_anchor_from_last;
    BOOLEAN scope_inverted;
    WCHAR *scope;
    WCHAR target_box[BOXNAME_COUNT];

} FORCE_ENTRY;

#define MAX_FORCE_PROCESS_VALUE_LEN 1024

typedef struct _FORCE_PROCESS {

    LIST_ELEM list_elem;
    WCHAR value[MAX_FORCE_PROCESS_VALUE_LEN];
} FORCE_PROCESS;


typedef struct _FORCE_PROCESS_2 {

    HANDLE pid;
    BOOLEAN silent;

} FORCE_PROCESS_2;


typedef struct _FORCE_PROCESS_3 {

    HANDLE pid;
    WCHAR boxname[BOXNAME_COUNT];

} FORCE_PROCESS_3;

//---------------------------------------------------------------------------
// Functions
//---------------------------------------------------------------------------


PEPROCESS Process_OpenAndQuery(
    HANDLE ProcessId, UNICODE_STRING *SidString, ULONG *SessionId);

static NTSTATUS Process_TranslateDosToNt(
    const WCHAR *in_path, WCHAR **out_path, ULONG *out_len);

static void Process_GetCurDir(
    PEPROCESS ProcessObject, WCHAR **pCurDir, ULONG *pCurDirLen);

static void Process_GetDocArg(
    PEPROCESS ProcessObject, WCHAR **pDocArg, ULONG *pDocArgLen);

static BOOLEAN Process_IsDcomLaunchParent(HANDLE ParentId);

//static BOOLEAN Process_IsWindowsExplorerParent(HANDLE ParentId);

static BOOLEAN Process_IsImmersiveProcess(
    PEPROCESS ProcessObject, HANDLE ParentId, ULONG SessionId);

//static BOOLEAN Process_IsProcessParent(HANDLE ParentId, WCHAR* Name);

void Process_CreateForceData(
    LIST *boxes, const WCHAR *SidString, ULONG SessionId, FORCE_ALERT_POOL *alert_pool,
    const WCHAR *target_box_name);

void Process_DeleteForceData(LIST *boxes, FORCE_ALERT_POOL *alert_pool);

static BOX *Process_CheckBoxPath(LIST *boxes, const WCHAR *path);

static BOX *Process_CheckForceRules(
    LIST *boxes, BOX *boxedCurDir, const WCHAR *name, const WCHAR *path, const WCHAR *docPath,
    const WCHAR *curDir, const WCHAR *forceFolderDocPath,
    BOOLEAN alert, ULONG *IsAlert,
    const WCHAR *ParentName, const WCHAR *ParentPath,
    BOOLEAN *pForcedByChildren, HANDLE ProcessId);

static BOOLEAN Process_CheckForceProcessList(
    BOX *box, LIST* ForceProcess, const WCHAR* name, const WCHAR* path,
    BOOLEAN *outHasPriority, LONG *outPriority);

static BOOLEAN Process_CheckForceFolderList(
    BOX *box, LIST* ForceFolder, const WCHAR *scopeName, ULONG prefix_len, const WCHAR *path,
    BOOLEAN *outHasPriority, LONG *outPriority);

static BOOLEAN Process_IsSelfTargetedBreakoutMatch(
    FORCE_BOX *box, const WCHAR *processName, const WCHAR *folderScopeName, const WCHAR *path);

static int Process_RuntimeMatchImage(
    const WCHAR *pattern, const WCHAR *imageName, void *context);

static BOOLEAN Process_RuntimeCompileEntry(
    POOL *pool, SBIE_RT_RULESET *ruleset, const FORCE_ENTRY *entry, const WCHAR *setting);

static BOOLEAN Process_RuntimeCompileLists(
    POOL *pool, SBIE_RT_RULESET *ruleset,
    LIST **lists, const WCHAR **settings, ULONG list_count);

static BOOLEAN Process_RuntimeGetBreakoutMatches(
    FORCE_BOX *box, const WCHAR *processName, const WCHAR *folderScopeName, const WCHAR *path,
    SBIE_RT_MATCH *outProcessMatch, SBIE_RT_MATCH *outFolderMatch);

static BOOLEAN Process_RuntimeMatchForceProcess(
    FORCE_BOX *box, const WCHAR *processName, const WCHAR *path,
    BOOLEAN useChildrenList, BOOLEAN *outHasPriority, LONG *outPriority);

static BOOLEAN Process_RuntimeMatchForceFolder(
    FORCE_BOX *box, const WCHAR *scopeName, const WCHAR *path, ULONG prefix_len,
    BOOLEAN *outHasPriority, LONG *outPriority);

static BOOLEAN Process_RuntimeMatchAlertProcess(
    FORCE_BOX *box, const WCHAR *processName, const WCHAR *path);

static BOOLEAN Process_RuntimeMatchAlertFolder(
    FORCE_BOX *box, const WCHAR *scopeName, const WCHAR *path, ULONG prefix_len);

static FORCE_BOX* Process_FindForceBoxByName(
    LIST *boxes, const WCHAR *boxname);

static BOOLEAN Process_GetMatchedBreakoutTarget(
    FORCE_BOX *box, const WCHAR *processName, const WCHAR *folderScopeName, const WCHAR *path, WCHAR *outTarget, ULONG outTargetCch);

static WCHAR* Process_NormalizeBreakoutRulePath(
    BOX *box, const WCHAR *rule, const WCHAR *setting, ULONG *out_len, CONF_EXPAND_CACHE *cache);

static BOOLEAN Process_GetBreakoutDocumentPriority(
    FORCE_BOX *box, const WCHAR *scopeName, const WCHAR *docPath,
    BOOLEAN *outHasPriority, LONG *outPriority);

static BOOLEAN Process_GetBreakoutDocumentTarget(
    FORCE_BOX *box, const WCHAR *scopeName, const WCHAR *docPath,
    WCHAR *outTarget, ULONG outTargetCch,
    BOOLEAN *outHasTarget, BOOLEAN *outHasPriority, LONG *outPriority,
    ULONG *outLevel);

static void Process_GetBreakoutDocumentPriorityBest(
    FORCE_BOX *box,
    const WCHAR *primaryScopeName,
    const WCHAR *secondaryScopeName,
    const WCHAR *docPath,
    BOOLEAN *outMatched,
    BOOLEAN *outHasPriority,
    LONG *outPriority);

static BOOLEAN Process_GetBreakoutDocumentTargetBest(
    FORCE_BOX *box,
    const WCHAR *primaryScopeName,
    const WCHAR *secondaryScopeName,
    const WCHAR *docPath,
    WCHAR *outTarget,
    ULONG outTargetCch);

static BOOLEAN Process_IsPrioritizedBreakoutMatch(
    FORCE_BOX *box, const WCHAR *processName, const WCHAR *folderScopeName, const WCHAR *path);

static BOOLEAN Process_GetMatchedBreakoutPriority(
    FORCE_BOX *box, const WCHAR *processName, const WCHAR *folderScopeName, const WCHAR *path,
    BOOLEAN *outHasPriority, LONG *outPriority);

/*
 * These breakout helpers stay driver-local. They operate on BOX/LIST/FORCE_ENTRY
 * state in kernel memory and are reused by multiple force-capture entry points.
 * Keep only pure parsing and arbitration helpers in program_control_rule.h.
 */

static void Process_CheckAlertFolder(
	LIST *boxes, const WCHAR *path, ULONG *IsAlert);

static void Process_CheckAlertProcess(
    LIST *boxes, const WCHAR *name, const WCHAR *path, ULONG *IsAlert);

static BOX *Process_CheckHostInjectProcess(
    LIST *boxes, const WCHAR *name);

static BOOLEAN Process_CheckMoTW(const WCHAR *path);

static BOOLEAN Process_GetSettingsForImageName_Bool(
    BOX *box, const WCHAR *imageName, const WCHAR *setting, BOOLEAN defval);

//---------------------------------------------------------------------------
// Process_GetForcedStartBox
//---------------------------------------------------------------------------

_FX BOX *Process_GetForcedStartBox(
    HANDLE ProcessId, HANDLE ParentId, const WCHAR *ImagePath, BOOLEAN* pHostInject, const WCHAR *pSidString, BOOLEAN *pForcedByChildren)
{
    NTSTATUS status;
    ULONG SessionId;
    UNICODE_STRING SidString;
    WCHAR *ImagePath2 = L"";
    ULONG ImagePath2_len;
    const WCHAR *ImageName = L"";

    PEPROCESS ProcessObject;
    WCHAR *CurDir, *DocArg;
    ULONG CurDir_len, DocArg_len;
    LIST boxes;
    FORCE_ALERT_POOL alert_pool;
    BOX *box;
    ULONG alert;
    BOOLEAN check_force;
    BOOLEAN is_start_exe;
    BOOLEAN image_sbie;
    BOOLEAN force_alert;
    BOOLEAN dfp_already_added;
    BOOLEAN same_image_name;

	void* nbuf = NULL;
	ULONG nlen = 0;
	WCHAR* ParentName = NULL;
    WCHAR* ParentPath = NULL;

    check_force = TRUE;
    if (pForcedByChildren)
        *pForcedByChildren = FALSE;

    //
    // get process object to access SID string, session ID and PEB data
    //
    // note that a child of DcomLaunch may use the LocalSystem SID at this
    // point (particularly on XP/2003), but we still want to force such a
    // process into the sandbox, so we use Process_IsDcomLaunchParent
    //

    ProcessObject = Process_OpenAndQuery(ProcessId, &SidString, &SessionId);

    if (! pSidString)
        pSidString = SidString.Buffer;

    if (! ProcessObject)
        return NULL;

    if ((! Conf_Get_Boolean(NULL, L"AllowForceSystem", 0, FALSE)) &&
            (_wcsicmp(pSidString, Driver_S_1_5_18) == 0 || //	System
             _wcsicmp(pSidString, Driver_S_1_5_19) == 0 || //	Local Service
             _wcsicmp(pSidString, Driver_S_1_5_20) == 0)   //	Network Service
                && (! Process_IsDcomLaunchParent(ParentId)) ){

        check_force = FALSE;
    } 
    
    //
    // get adjusted image path and image name
    //

    status = Process_TranslateDosToNt(
                                ImagePath, &ImagePath2, &ImagePath2_len);

    if (NT_SUCCESS(status)) {

        ImageName = wcsrchr(ImagePath2, L'\\');
        if (ImageName && ImageName[1])
            ++ImageName;
        else
            status = STATUS_OBJECT_PATH_SYNTAX_BAD;     // random
    }

    if (! NT_SUCCESS(status)) {

        RtlFreeUnicodeString(&SidString);
        ObDereferenceObject(ProcessObject);
        return NULL;
    }

    //
    // initialize ParentName but only if the parent is not a system process
    // 

    if (!MyIsProcessRunningAsSystemAccount(ParentId)) {

        Process_GetProcessName(
            Driver_Pool, (ULONG_PTR)ParentId, &nbuf, &nlen, &ParentName);
        if (nbuf)
            ParentPath = ((UNICODE_STRING *)nbuf)->Buffer;
    }

    //
    // initialize some more state before checking process
    //

    dfp_already_added = FALSE;
    same_image_name = FALSE;

    Process_GetCurDir(ProcessObject, &CurDir, &CurDir_len);

    Process_GetDocArg(ProcessObject, &DocArg, &DocArg_len);

    dfp_already_added = Process_DfpCheck(ProcessId, &same_image_name);
    if (dfp_already_added)
        force_alert = TRUE;
    else
        force_alert = Session_IsForceDisabled(SessionId);

    box = NULL;
    alert = 0;

    Process_CreateForceData(&boxes, pSidString, SessionId, &alert_pool, NULL);

    //
    // check if process can be forced
    //

    if (check_force) {

        box = Process_CheckBoxPath(&boxes, ImagePath2);

        //
        // when the process is start.exe we ignore the CurDir and DocArg
        //

        Process_IsSbieImage(ImagePath, &image_sbie, &is_start_exe);

        if ((! box) && CurDir && !is_start_exe) {
            box = Process_CheckBoxPath(&boxes, CurDir);
            if (box && Process_UseRuleExtensions(box->name, L"BreakoutProcess")) {
                // Only boxed-CurDir candidates need this additional arbitration.
                box = Process_CheckForceRules(
                    &boxes, box, ImageName, ImagePath2, DocArg,
                    NULL, NULL, FALSE, &alert,
                    ParentName, ParentPath, pForcedByChildren, ProcessId);
            }
        }

        if ((! box) && DocArg && !is_start_exe && Conf_Get_Boolean(NULL, L"ForceBoxDocs", 0, FALSE))
            box = Process_CheckBoxPath(&boxes, DocArg);

        if (!box) {

            box = Process_CheckForceRules(
                &boxes,
                NULL,
                ImageName,
                ImagePath2,
                DocArg,
                is_start_exe ? NULL : CurDir,
                is_start_exe ? NULL : DocArg,
                force_alert,
                &alert,
                ParentName,
                ParentPath,
                pForcedByChildren,
                ProcessId);

            if (box && box != (BOX *)-1 && (! Conf_Get_Boolean(NULL, L"AllowForceImmersive", 0, FALSE)) &&
                        Process_IsImmersiveProcess(
                                        ProcessObject, ParentId, SessionId)) {
                box = NULL;
                alert = 1;
                same_image_name = TRUE;
            }

            if ((alert == 1) && (! dfp_already_added))
                Process_DfpInsert(PROCESS_TERMINATED, ProcessId);
        }

        //
        // Check if the parent process has its children forced to be sandboxes
        // exempt sandboxie components from this as start.exe can be used to 
        // open selected processes in other boxes or set Dfp when desired.
        // 
        // we also must exempt conhost.exe for console applications
        //

        if (!box && !image_sbie && _wcsicmp(ImageName, L"conhost.exe") != 0) {

            WCHAR boxname[BOXNAME_COUNT];

            if (Process_FcpCheck(ParentId, boxname)) {

                ULONG boxname_len = (wcslen(boxname) + 1) * sizeof(WCHAR);
                for (FORCE_BOX* cur_box = List_Head(&boxes); cur_box; cur_box = List_Next(cur_box)) {
                    if (cur_box->ForceRulesEnabled &&
                        cur_box->box->name_len == boxname_len
                        && _wcsicmp(cur_box->box->name, boxname) == 0) {
                        box = cur_box->box;
                        if (pForcedByChildren)
                            *pForcedByChildren = TRUE;
                        break;
                    }
                }
            }
        }

		if (alert != 1)
			force_alert = FALSE;

		if ((! box) && (alert != 1))
            Process_CheckAlertFolder(&boxes, ImagePath2, &alert);

		//
		// for alerting we only care about the process path not about the working dir or command line
		//

        if ((! box) && (alert != 1))
            Process_CheckAlertProcess(&boxes, ImageName, ImagePath2, &alert);
    

        //
        // check mark of the web (MoTW)
        //

        if (! box && (alert != 1)) {

            if (Conf_Get_Boolean(NULL, L"ForceMarkOfTheWeb", 0, FALSE)) {

                //
                // Check the program and check the passed document (except for start.exe)
                //

                if (Process_CheckMoTW(ImagePath2) || (!(is_start_exe || _wcsicmp(ImageName, L"sandman.exe") == 0) && DocArg && Process_CheckMoTW(DocArg))) {

                    Conf_AdjustUseCount(TRUE);
                    __try {
                        const WCHAR* MoTW_Box = Conf_Get(NULL, L"MarkOfTheWebBox", 0);
                        if (!MoTW_Box || !*MoTW_Box)
                            MoTW_Box = L"DefaultBox";

                        box = (BOX*)-1; // when box not found cancel process

                        ULONG MoTW_Box_len = (wcslen(MoTW_Box) + 1) * sizeof(WCHAR);
                        FORCE_BOX* fbox = List_Head(&boxes);
                        while (fbox) {
                            if (fbox->ForceRulesEnabled &&
                                MoTW_Box_len == fbox->box->name_len &&
                                _wcsicmp(MoTW_Box, fbox->box->name) == 0) {
                                box = fbox->box;
                                break;
                            }
                            fbox = List_Next(fbox);
                        }
                    } __finally {
                        Conf_AdjustUseCount(FALSE);
                    }
                }
            }
        }

    }

    //
    // check if process should be injected
    //

    if ((! box) && (alert != 1) && pHostInject != NULL) {
        
        box = Process_CheckHostInjectProcess(&boxes, ImageName);

        if (box)
            *pHostInject = TRUE;
    }

    //
    // complete evaluation
    //

    if (box && box != (BOX *)-1) {

        box = Box_Clone(Driver_Pool, box);
        if (!box)
            box = (BOX *)-1;
    }

    if ((alert == 1) && (! same_image_name)) {

		if ((force_alert == 0) && Conf_Get_Boolean(NULL, L"StartRunAlertDenied", 0, FALSE))
		{
			if(Conf_Get_Boolean(NULL, L"AlertStartRunAccessDenied", 0, TRUE))
				Log_Msg_Process(MSG_1308, ImageName, NULL, SessionId, ProcessId);

			box = (BOX *)-1;
		}
		else if ((force_alert == 0) || ((force_alert == 1) && Conf_Get_Boolean(NULL, L"NotifyForceProcessDisabled", 0, FALSE)))
		{
			Log_Msg_Process(MSG_1301, ImageName, NULL, SessionId, ProcessId);
		}
    }

    if (box && box != (BOX *)-1 && Conf_Get_Boolean(NULL, L"NotifyForceProcessEnabled", 0, FALSE))
    {
        Log_Msg_Process(MSG_1321, ImageName, box->name, SessionId, ProcessId);
    }

    //
    // finish
    //

    Process_DeleteForceData(&boxes, &alert_pool);

    if (nbuf)
		Mem_Free(nbuf, nlen);

    if (DocArg)
        Mem_Free(DocArg, DocArg_len);

    if (CurDir)
        Mem_Free(CurDir, CurDir_len);

    Mem_Free(ImagePath2, ImagePath2_len);

    RtlFreeUnicodeString(&SidString);
    ObDereferenceObject(ProcessObject);

    return box;
}


//---------------------------------------------------------------------------
// Process_OpenAndQuery
//---------------------------------------------------------------------------


_FX PEPROCESS Process_OpenAndQuery(
    HANDLE ProcessId, UNICODE_STRING *SidString, ULONG *SessionId)
{
    PEPROCESS ProcessObject;
    PACCESS_TOKEN TokenObject;

    NTSTATUS status = PsLookupProcessByProcessId(ProcessId, &ProcessObject);
    if (! NT_SUCCESS(status)) {

        ProcessObject = NULL;
        *SessionId = -1;

    } else {

        *SessionId = PsGetProcessSessionId(ProcessObject);

        if (SidString) {

            TokenObject = PsReferencePrimaryToken(ProcessObject);
            status = Token_QuerySidString(TokenObject, SidString);
            PsDereferencePrimaryToken(TokenObject);

            if (! NT_SUCCESS(status)) {

                ObDereferenceObject(ProcessObject);
                ProcessObject = NULL;
            }
        }
    }

    return ProcessObject;
}


//---------------------------------------------------------------------------
// Process_TranslateDosToNt
//---------------------------------------------------------------------------


_FX NTSTATUS Process_TranslateDosToNt(
    const WCHAR *in_path, WCHAR **out_path, ULONG *out_len)
{
    NTSTATUS status = File_TranslateDosToNt(
                            in_path, Driver_Pool, out_path, out_len);

    if (! NT_SUCCESS(status)) {

        WCHAR *buf;
        ULONG buf_len;

        if (status != STATUS_OBJECT_PATH_SYNTAX_BAD)
            return status;

        buf_len = (wcslen(in_path) + 1) * sizeof(WCHAR);
        buf = Mem_Alloc(Driver_Pool, buf_len);
        if (! buf)
            return STATUS_INSUFFICIENT_RESOURCES;
        memcpy(buf, in_path, buf_len);

        *out_path = buf;
        *out_len = buf_len;
    }

    return STATUS_SUCCESS;
}


//---------------------------------------------------------------------------
// Process_GetStringFromPeb
//---------------------------------------------------------------------------


_FX void Process_GetStringFromPeb(
    PEPROCESS ProcessObject, ULONG StringOffset, ULONG StringMaxLenInChars,
    WCHAR **OutBuffer, ULONG *OutLength)
{
    ULONG_PTR Peb;
    ULONG_PTR RtlUserProcessParms;
    UNICODE_STRING *uni;
    WCHAR *LocalBuffer, *Buffer;
    ULONG LocalBufferLength, Length, MaximumLength;
    KAPC_STATE ApcState;

    *OutBuffer = NULL;
    *OutLength = 0;

    Peb = PsGetProcessPeb(ProcessObject);
    if (! Peb)
        return;

    LocalBufferLength = (StringMaxLenInChars + 16) * sizeof(WCHAR);
    LocalBuffer = Mem_Alloc(Driver_Pool, LocalBufferLength);
    if (! LocalBuffer)
        return;

    KeStackAttachProcess(ProcessObject, &ApcState);

    __try {

        //
        // make sure PEB block is accessible
        //

        const ULONG UserProcessParms_offset =
#ifdef _WIN64
                                                0x20;   // 64-bit
#else
                                                0x10;   // 32-bit
#endif

        ProbeForRead((void *)Peb, 0x20, sizeof(ULONG_PTR));
        RtlUserProcessParms = *(ULONG_PTR *)(Peb + UserProcessParms_offset);
        ProbeForRead((void *)RtlUserProcessParms, 0x50, sizeof(ULONG_PTR));

        //
        // make sure the requested string is accessible
        //

        uni = (UNICODE_STRING *)(RtlUserProcessParms + StringOffset);
        ProbeForRead(uni, sizeof(UNICODE_STRING), sizeof(ULONG));

        Length = uni->Length / sizeof(WCHAR);
        MaximumLength = uni->MaximumLength / sizeof(WCHAR);
        Buffer = uni->Buffer;

        if (Length && MaximumLength && Buffer &&
                Length <= StringMaxLenInChars && Length <= MaximumLength) {

            if ((ULONG_PTR)Buffer < (ULONG_PTR)RtlUserProcessParms) {
                Buffer = (WCHAR *)
                    ((ULONG_PTR)RtlUserProcessParms + (ULONG_PTR)Buffer);
            }

            ProbeForRead(Buffer, Length * sizeof(WCHAR), sizeof(WCHAR));

            //
            // success
            //

            wmemcpy(LocalBuffer, Buffer, Length);
            LocalBuffer[Length] = L'\0';

            *OutBuffer = LocalBuffer;
            *OutLength = LocalBufferLength;
            LocalBuffer = NULL;
        }

    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }

    KeUnstackDetachProcess(&ApcState);

    //
    // free when not used
    //

    if (LocalBuffer)
        Mem_Free(LocalBuffer, LocalBufferLength);
}


//---------------------------------------------------------------------------
// Process_GetCurDir
//---------------------------------------------------------------------------


_FX void Process_GetCurDir(
    PEPROCESS ProcessObject, WCHAR **pCurDir, ULONG *pCurDirLen)
{
    WCHAR *Buffer;
    ULONG Length;

    const ULONG CurDir_offset =
#ifdef _WIN64
                                0x38;   // 64-bit
#else
                                0x24;   // 32-bit
#endif

    *pCurDir = NULL;
    *pCurDirLen = 0;

    Process_GetStringFromPeb(
                ProcessObject, CurDir_offset, 600, &Buffer, &Length);
    if (Buffer && Length) {

        //
        // buffer was allocated with some extra space
        //

        NTSTATUS status;
        WCHAR *ptr = Buffer + wcslen(Buffer);
        while (ptr > Buffer && ptr[-1] == L'\\')
            --ptr;
        if (ptr > Buffer) {

            ptr[0] = L'\\';
            ptr[1] = L'x';
            ptr[2] = L'\0';

            //
            // get canonical path
            //

            status = Process_TranslateDosToNt(
                                            Buffer, pCurDir, pCurDirLen);
            if (! NT_SUCCESS(status)) {

                *pCurDir = NULL;
                *pCurDirLen = 0;
            }
        }

        Mem_Free(Buffer, Length);
    }
}


//---------------------------------------------------------------------------
// Process_GetDocArg
//---------------------------------------------------------------------------


_FX void Process_GetDocArg(
    PEPROCESS ProcessObject, WCHAR **pDocArg, ULONG *pDocArgLen)
{
    WCHAR *Buffer;
    ULONG Length;

    const ULONG CmdLin_offset =
#ifdef _WIN64
                                0x70;   // 64-bit
#else
                                0x40;   // 32-bit
#endif

    *pDocArg = NULL;
    *pDocArgLen = 0;

    Process_GetStringFromPeb(
                ProcessObject, CmdLin_offset, 600, &Buffer, &Length);
    if (Buffer && Length) {

        //
        // eat first command line argument, the image name
        //

        ULONG len = wcslen(Buffer);
        WCHAR *ptr = Buffer;

        // DbgPrint("Process_GetDocArg - Full CmdLine: [%S]\n", Buffer);

        while (len && *ptr == L' ') {
            --len;
            ++ptr;
        }

        if (len) {

            if (*ptr == L'\"') {

                --len;
                ++ptr;
                while (len && *ptr != L'\"') {
                    --len;
                    ++ptr;
                }
                if (len) {
                    --len;
                    ++ptr;
                }

            } else {

                while (len && *ptr != L' ') {
                    --len;
                    ++ptr;
                }
            }
        }

        //
        // eat optional arguments
        //

        while (len) {

            while (len && *ptr == L' ') {
                --len;
                ++ptr;
            }

            if (*ptr != L'-' && *ptr != L'/')
                break;

            while (len && *ptr != L' ') {
                --len;
                ++ptr;
            }
        }

        //
        // eat second command line argument, the document path
        //

        if (len) {

            WCHAR *doc;
            WCHAR *doc_end;
            WCHAR saved_end = 0;

            while (len && *ptr == L' ') {
                --len;
                ++ptr;
            }

            if (len && *ptr == L'"') {
                --len;
                ++ptr;

                doc = ptr;
                doc_end = ptr;
                while (len && *doc_end != L'"') {
                    --len;
                    ++doc_end;
                }
            } else {
                doc = ptr;
                doc_end = ptr;
                while (len && *doc_end != L' ' && *doc_end != L'\t') {
                    --len;
                    ++doc_end;
                }
            }

            saved_end = *doc_end;
            *doc_end = L'\0';

            // Strip trailing separators from the extracted token only.
            while (*doc) {
                SIZE_T doc_len = wcslen(doc);
                if (!doc_len)
                    break;
                if (doc[doc_len - 1] != L'\\' && doc[doc_len - 1] != L' ' && doc[doc_len - 1] != L'"')
                    break;
                doc[doc_len - 1] = L'\0';
            }

            if (*doc) {

                NTSTATUS status = Process_TranslateDosToNt(doc, pDocArg, pDocArgLen);
                if (! NT_SUCCESS(status)) {

                    *pDocArg = NULL;
                    *pDocArgLen = 0;
                }
            }

            *doc_end = saved_end;
        }

        Mem_Free(Buffer, Length);
    }
}


//---------------------------------------------------------------------------
// Process_GetCommandLine
//---------------------------------------------------------------------------


_FX void Process_GetCommandLine(
    HANDLE ProcessId,
    WCHAR** OutBuffer, ULONG* OutLength)
{
    const ULONG CmdLin_offset =
#ifdef _WIN64
                                0x70;   // 64-bit
#else
                                0x40;   // 32-bit
#endif

    PEPROCESS ProcessObject;
    NTSTATUS status =
        PsLookupProcessByProcessId(ProcessId, &ProcessObject);
    if (NT_SUCCESS(status)) {

        Process_GetStringFromPeb(
                ProcessObject, CmdLin_offset, 600, OutBuffer, OutLength);

        ObDereferenceObject(ProcessObject);
    }
}


//---------------------------------------------------------------------------
// Process_IsDcomLaunchParent
//---------------------------------------------------------------------------


_FX BOOLEAN Process_IsDcomLaunchParent(HANDLE ParentId)
{
    static HANDLE DcomLaunchPid = NULL;

    const ULONG CmdLin_offset =
#ifdef _WIN64
                                0x70;   // 64-bit
#else
                                0x40;   // 32-bit
#endif

    if (! DcomLaunchPid) {

        WCHAR *Buffer;
        ULONG Length;
        Process_GetCommandLine(ParentId, &Buffer, &Length);
        if (Buffer && Length) {

            ULONG len = wcslen(Buffer);
            if (len > 10 &&
                    _wcsicmp(Buffer + len - 10, L"DcomLaunch") == 0) {

                DcomLaunchPid = ParentId;
            }

            Mem_Free(Buffer, Length);
        }
    }

    return (BOOLEAN)(ParentId == DcomLaunchPid);
}


//---------------------------------------------------------------------------
// Process_IsProcessParent
//---------------------------------------------------------------------------


//_FX BOOLEAN Process_IsProcessParent(HANDLE ParentId, WCHAR* Name)
//{
//	BOOLEAN retval = FALSE;
//
//	void* nbuf;
//	ULONG nlen;
//	WCHAR* nptr;
//
//	Process_GetProcessName(
//		Driver_Pool, (ULONG_PTR)ParentId, &nbuf, &nlen, &nptr);
//	if (nbuf) {
//
//		if (_wcsicmp(nptr, Name) == 0) {
//
//			retval = TRUE;
//		}
//
//		Mem_Free(nbuf, nlen);
//	}
//
//	return retval;
//}


//---------------------------------------------------------------------------
// Process_IsWindowsExplorerParent
//---------------------------------------------------------------------------


//_FX BOOLEAN Process_IsWindowsExplorerParent(HANDLE ParentId)
//{
//    return Process_IsProcessParent(ParentId,L"explorer.exe");
//}


//---------------------------------------------------------------------------
// Process_IsImmersiveProcess
//---------------------------------------------------------------------------


_FX BOOLEAN Process_IsImmersiveProcess(
    PEPROCESS ProcessObject, HANDLE ParentId, ULONG SessionId)
{
    ULONG TokenIsAppContainerValue;
    ULONG Length;
    WCHAR *Buffer;
    BOOLEAN immersive;

    const ULONG CmdLin_offset =
#ifdef _WIN64       // 64-bit
            0x70;
#else               // 32-bit
            0x40;
#endif

    if (Driver_OsVersion < DRIVER_WINDOWS_8)
        return FALSE;

    //
    // immersive processes generally have the TokenIsAppContainer
    // information set to 1 in the token.  this is true for child
    // iexplore.exe process for an immersive parent
    //

    TokenIsAppContainerValue =
        (ULONG)(ULONG_PTR)Token_QueryPrimary(TokenIsAppContainer, SessionId);

    if (TokenIsAppContainerValue)
        return TRUE;

    //
    // immersive iexplore.exe (possibly other processes as well?)
    // don't have the TokenIsAppContainer detail, but are started
    // by DcomLaunch (a LocalSystem process) and have a command line
    // that includes the parameter ServerName
    //

    if (! MyIsProcessRunningAsSystemAccount(ParentId))
        return FALSE;

    immersive = FALSE;

    Process_GetStringFromPeb(
                ProcessObject, CmdLin_offset, 600, &Buffer, &Length);
    if (Buffer && Length) {

        //
        // scan buffer for immersive server parameter
        //

        WCHAR *ptr = Buffer;
        ULONG len = wcslen(ptr);

        while ((ptr < Buffer + len) && *ptr) {

            if (*ptr == L'-' && (ptr + 12) < (Buffer + len)) {

                if (memcmp(ptr + 1, L"ServerName:", 11) == 0) {

                    immersive = TRUE;
                    break;
                }
            }

            ++ptr;
        }

        Mem_Free(Buffer, Length);
    }

    return immersive;
}


//---------------------------------------------------------------------------
// Process_AddForceFolders
//---------------------------------------------------------------------------


static void Process_AddForceFoldersEx(
    LIST* Folders, const WCHAR* Setting, BOX *box, const WCHAR *section,
    FORCE_ALERT_POOL *alert_pool, CONF_EXPAND_CACHE *cache)
{
    ULONG index2;
    const WCHAR *value;
    FORCE_ENTRY *folder;
    POOL *allocation_pool = Driver_Pool;
    CONF_EXPAND_ARGS local_expand_args;
    CONF_EXPAND_ARGS *expand_args = box->expand_args;
    const BOOLEAN breakout_setting = (_wcsicmp(Setting, L"BreakoutFolder") == 0 || _wcsicmp(Setting, L"BreakoutProcess") == 0);
    const BOOLEAN alert_setting = (_wcsicmp(Setting, L"AlertFolder") == 0 || _wcsicmp(Setting, L"AlertProcess") == 0);
    const BOOLEAN folder_scope_setting =
        (_wcsicmp(Setting, L"ForceFolder") == 0 || _wcsicmp(Setting, L"BreakoutFolder") == 0);
    const BOOLEAN image_wildcard_setting =
        (_wcsicmp(Setting, L"ForceProcess") == 0 ||
         _wcsicmp(Setting, L"ForceChildren") == 0 ||
         _wcsicmp(Setting, L"AlertProcess") == 0);
    const BOOLEAN use_rule_extensions = Process_UseRuleExtensions(section, Setting);

    index2 = 0;

    while (1) {

        WCHAR *expnd, *buf;
        ULONG buf_len;
        WCHAR *value_copy;
        ULONG value_copy_len;
        WCHAR *value_part;
        WCHAR *scope = NULL;
        WCHAR *value_norm;
        ULONG value_norm_len;
        int has_scope = 0;
        int scope_inverted = 0;
        SBIE_NORMALIZED_RULE normalized;

        value = Conf_Get(section, Setting, index2);
        if (! value)
            break;
        ++index2;

        // Select storage before the first rule allocation; do not mix owners.
        if (alert_setting && alert_pool && allocation_pool == Driver_Pool) {
            if (!alert_pool->attempted) {
                alert_pool->attempted = TRUE;
                alert_pool->pool = Pool_Create();
            }
            if (alert_pool->pool) {
                allocation_pool = alert_pool->pool;
                local_expand_args = *box->expand_args;
                local_expand_args.pool = allocation_pool;
                expand_args = &local_expand_args;
            }
        }

        value_copy_len = (ULONG)((wcslen(value) + 1) * sizeof(WCHAR));
        value_copy = Mem_AllocString(allocation_pool, value);
        if (!value_copy)
            continue;

        value_part = value_copy;
        if (folder_scope_setting) {
            value_part = ProgramControl_ParseImageScopeInPlace(
                value_copy,
                &scope,
                &has_scope,
                &scope_inverted,
                NULL);
        }

        if (!value_part ||
            (!alert_setting && !ProgramControl_ParseRuleExtensionsInPlace(value_part, &normalized, use_rule_extensions))) {
            Mem_Free(value_copy, value_copy_len);
            continue;
        }

        if (alert_setting)
            ProgramControl_InitNormalizedRule(value_part, &normalized);


        value = normalized.base_rule;

        if (_wcsicmp(Setting, L"BreakoutProcess") == 0 &&
            (wcschr(value, L'*') || wcschr(value, L'?')) &&
            !ProgramControl_RuleLooksLikePath(value) &&
            ProgramControl_IsBroadWildcardImageRule(value)) {
            Mem_Free(value_copy, value_copy_len);
            continue;
        }

        if (breakout_setting) {

            // Accept drive-relative wildcard forms like "C:*\firefox.exe"
            // by normalizing to rooted DOS form "C:\*\firefox.exe".
            value_norm = NULL;
            value_norm_len = 0;
            if (value[0] && value[1] == L':' && value[2] && value[2] != L'\\' && value[2] != L'/') {
                ULONG value_len = (ULONG)wcslen(value);
                value_norm_len = (value_len + 2) * sizeof(WCHAR);
                value_norm = Mem_Alloc(allocation_pool, value_norm_len);
                if (value_norm) {
                    value_norm[0] = value[0];
                    value_norm[1] = L':';
                    value_norm[2] = L'\\';
                    wcscpy(value_norm + 3, value + 2);
                    value = value_norm;
                }
            }
        } else {
            value_norm = NULL;
            value_norm_len = 0;
        }

        if (wcschr(value, L'\\') != NULL) { // folder, full_path or path_pattern

            expnd = Conf_ExpandWithCache(expand_args, value, Setting, cache);

            buf = NULL;

            if (expnd) {

                //
                // remove duplicate backslashes and translate reparse points
                //

                WCHAR* tmp1, * tmp2;
                buf_len = (wcslen(expnd) + 1) * sizeof(WCHAR);
                tmp1 = Mem_Alloc(allocation_pool, buf_len);

                if (tmp1) {

                    WCHAR* src_ptr = expnd;
                    WCHAR* dst_ptr = tmp1;
                    while (*src_ptr) {
                        if (src_ptr[0] == L'\\' && src_ptr[1] == L'\\') {
                            ++src_ptr;
                            continue;
                        }
                        *dst_ptr = *src_ptr;
                        ++src_ptr;
                        ++dst_ptr;
                    }
                    *dst_ptr = L'\0';

                    tmp2 = File_TranslateReparsePoints(tmp1, allocation_pool);
                    if (tmp2) {

                        Mem_Free(tmp1, buf_len);
                        buf = tmp2;
                        buf_len = (wcslen(buf) + 1) * sizeof(WCHAR);

                    }
                    else
                        buf = tmp1;
                }

                Mem_FreeString(expnd);
            }
        }
        else { // image name

            buf_len = (wcslen(value) + 1) * sizeof(WCHAR);
            buf = Mem_Alloc(allocation_pool, buf_len);
            if (buf)
                wcscpy(buf, value);
        }

        if (value_norm)
            Mem_Free(value_norm, value_norm_len);

        if (! buf) {
            Mem_Free(value_copy, value_copy_len);
            continue;
        }

        folder = Mem_Alloc(allocation_pool, sizeof(FORCE_ENTRY));
        if (! folder) {
            Mem_Free(buf, buf_len);
            Mem_Free(value_copy, value_copy_len);
            break;
        }

        folder->has_priority = normalized.has_priority ? TRUE : FALSE;
        folder->priority = normalized.has_priority ? normalized.priority : -1;
        folder->has_recursive = normalized.has_recursive ? TRUE : FALSE;
        folder->recursive_min_depth = normalized.has_recursive ? normalized.recursive_min_depth : 0;
        folder->recursive_depth = normalized.has_recursive ? normalized.recursive_depth : -1;
        folder->recursive_anchor_from_last = normalized.has_recursive ? (normalized.recursive_anchor_from_last ? TRUE : FALSE) : TRUE;
        folder->scope_inverted = scope_inverted ? TRUE : FALSE;
        folder->scope = NULL;
        folder->target_box[0] = L'\0';

        if (has_scope && scope && *scope) {
            folder->scope = Mem_AllocString(allocation_pool, scope);
            if (!folder->scope) {
                Mem_Free(buf, buf_len);
                Mem_Free(folder, sizeof(FORCE_ENTRY));
                Mem_Free(value_copy, value_copy_len);
                break;
            }
        }

        if (wcschr(buf, L'*') || wcschr(buf, L'?')) {

            folder->pat =
                Pattern_Create(expand_args->pool, buf, TRUE, 0);

            if (! folder->pat) {
                if (folder->scope)
                    Mem_FreeString(folder->scope);
                Mem_Free(buf, buf_len);
                Mem_Free(folder, sizeof(FORCE_ENTRY));
                Mem_Free(value_copy, value_copy_len);
                break;
            }

            // Keep wildcard rule text so shared folder/process match helpers can
            // apply recursive and path-shape semantics consistently.
            folder->buf_len = buf_len;
            folder->len = wcslen(buf);
            folder->buf = buf;

        } else {

            ULONG len = wcslen(buf);
            while (len && buf[len - 1] == L'\\')
                --len;

            folder->buf_len = buf_len;
            folder->len = len;
            folder->buf = buf;

            folder->pat = NULL;
        }

        List_Insert_After(Folders, NULL, folder);
        Mem_Free(value_copy, value_copy_len);
    }
}

_FX void Process_AddForceFolders(
    LIST* Folders, const WCHAR* Setting, BOX *box, const WCHAR *section)
{
    Process_AddForceFoldersEx(Folders, Setting, box, section, NULL, NULL);
}


//---------------------------------------------------------------------------
// Process_AddForceProcesses
//---------------------------------------------------------------------------


_FX void Process_AddForceProcesses(
    LIST* Processes, const WCHAR* Setting, const WCHAR *section)
{
    ULONG index2;
    const WCHAR *value;
    FORCE_PROCESS *process;

    index2 = 0;

    while (1) {

        value = Conf_Get(section, Setting, index2);
        if (! value)
            break;
        ++index2;

        process = Mem_Alloc(Driver_Pool, sizeof(FORCE_PROCESS));
        if (! process)
            break;

        // Ideally, RtlStringCchCopy() would be used here - Build issues
        RtlZeroMemory(process->value, sizeof(process->value));
        if (wcslen(value) < MAX_FORCE_PROCESS_VALUE_LEN)
        {
            wcscpy(process->value, value);
        }

        List_Insert_After(Processes, NULL, process);
    }
}

static BOOLEAN Process_BreakoutScopeMatches(
    BOX *box, const FORCE_ENTRY *entry, const WCHAR *imageName)
{
    BOOLEAN match;

    if (!entry->scope)
        return TRUE;

    if (!imageName || !*imageName)
        return FALSE;

    match = Process_MatchImage(box, entry->scope, 0, imageName, 1) ? TRUE : FALSE;
    if (entry->scope_inverted)
        match = match ? FALSE : TRUE;

    return match;
}

static int Process_RuntimeMatchImage(
    const WCHAR *pattern, const WCHAR *imageName, void *context)
{
    BOX *box = (BOX *)context;
    if (!box || !pattern || !imageName)
        return 0;

    return Process_MatchImage(box, pattern, 0, imageName, 1) ? 1 : 0;
}

static BOOLEAN Process_RuntimeCompileEntry(
    POOL *pool, SBIE_RT_RULESET *ruleset, const FORCE_ENTRY *entry, const WCHAR *setting)
{
    WCHAR value_buf[CONF_LINE_LEN];
    ULONG pos = 0;
    size_t len;

    if (!pool || !ruleset || !entry || !entry->buf || !*entry->buf || !setting || !*setting)
        return FALSE;

    value_buf[0] = L'\0';

    if (_wcsicmp(setting, L"BreakoutProcess") == 0 &&
        entry->pat &&
        !ProgramControl_RuleLooksLikePath(entry->buf) &&
        ProgramControl_IsBroadWildcardImageRule(entry->buf)) {
        return TRUE;
    }

    if (entry->scope && *entry->scope) {
        if (entry->scope_inverted) {
            if (pos + 1 >= ARRAYSIZE(value_buf))
                return FALSE;
            value_buf[pos++] = L'!';
            value_buf[pos] = L'\0';
        }

        len = wcslen(entry->scope);
        if (pos + len + 1 >= ARRAYSIZE(value_buf))
            return FALSE;
        wmemcpy(value_buf + pos, entry->scope, len);
        pos += (ULONG)len;
        value_buf[pos++] = L',';
        value_buf[pos] = L'\0';
    }

    len = wcslen(entry->buf);
    if (pos + len >= ARRAYSIZE(value_buf))
        return FALSE;
    wmemcpy(value_buf + pos, entry->buf, len);
    pos += (ULONG)len;
    value_buf[pos] = L'\0';

    if (entry->target_box[0]) {
        NTSTATUS status = RtlStringCchPrintfW(
            value_buf + pos,
            ARRAYSIZE(value_buf) - pos,
            L"|TargetBox=%s",
            entry->target_box);
        if (!NT_SUCCESS(status))
            return FALSE;
        pos = (ULONG)wcslen(value_buf);
    }

    if (entry->has_priority) {
        NTSTATUS status = RtlStringCchPrintfW(
            value_buf + pos,
            ARRAYSIZE(value_buf) - pos,
            L"|Priority=%ld",
            entry->priority);
        if (!NT_SUCCESS(status))
            return FALSE;
        pos = (ULONG)wcslen(value_buf);
    }

    if (entry->has_recursive) {
        if (entry->recursive_depth >= 0) {
            NTSTATUS status = RtlStringCchPrintfW(
                value_buf + pos,
                ARRAYSIZE(value_buf) - pos,
                L"|Recursive=%ld-%ld%s",
                entry->recursive_min_depth,
                entry->recursive_depth,
                entry->recursive_anchor_from_last ? L";last" : L";first");
            if (!NT_SUCCESS(status))
                return FALSE;
        }
        else {
            NTSTATUS status = RtlStringCchPrintfW(
                value_buf + pos,
                ARRAYSIZE(value_buf) - pos,
                L"|Recursive=%ld-*%s",
                entry->recursive_min_depth,
                entry->recursive_anchor_from_last ? L";last" : L";first");
            if (!NT_SUCCESS(status))
                return FALSE;
        }
    }

    return ProgramControl_RuntimeCompileSetting(
        ruleset,
        setting,
        value_buf,
        TRUE) ? TRUE : FALSE;
}

static BOOLEAN Process_RuntimeCompileLists(
    POOL *pool, SBIE_RT_RULESET *ruleset,
    LIST **lists, const WCHAR **settings, ULONG list_count)
{
    ULONG list_index;

    for (list_index = 0; list_index < list_count; ++list_index) {
        FORCE_ENTRY *entry;

        entry = List_Head(lists[list_index]);
        while (entry) {
            if (!Process_RuntimeCompileEntry(
                    pool, ruleset, entry, settings[list_index]))
                return FALSE;
            entry = List_Next(entry);
        }
    }

    return TRUE;
}

static BOOLEAN Process_RuntimeGetBreakoutMatches(
    FORCE_BOX *box, const WCHAR *processName, const WCHAR *folderScopeName, const WCHAR *path,
    SBIE_RT_MATCH *outProcessMatch, SBIE_RT_MATCH *outFolderMatch)
{
    const WCHAR *scopeName;
    const WCHAR *ptr;
    ULONG prefix_len;
    SBIE_RT_MATCH unused_force_process;
    SBIE_RT_MATCH unused_force_children;
    SBIE_RT_MATCH unused_force_folder;

    if (outProcessMatch)
        ProgramControl_RuntimeInitMatch(outProcessMatch);
    if (outFolderMatch)
        ProgramControl_RuntimeInitMatch(outFolderMatch);

    if (!box || !box->box || !box->RuntimePool || !processName || !*processName || !path || !*path)
        return FALSE;

    scopeName = (folderScopeName && *folderScopeName) ? folderScopeName : processName;
    ptr = wcsrchr(path, L'\\');
    if (ptr && ptr[1])
        prefix_len = (ULONG)(ptr - path);
    else
        prefix_len = 0;

    ProgramControl_RuntimeInitMatch(&unused_force_process);
    ProgramControl_RuntimeInitMatch(&unused_force_children);
    ProgramControl_RuntimeInitMatch(&unused_force_folder);

    ProgramControl_RuntimeMatchProcess(
        &box->RuntimeRuleset,
        processName,
        path,
        Process_RuntimeMatchImage,
        box->box,
        &unused_force_process,
        &unused_force_children,
        outProcessMatch);

    if (prefix_len) {
        ProgramControl_RuntimeMatchFolder(
            &box->RuntimeRuleset,
            scopeName,
            Process_RuntimeMatchImage,
            box->box,
            path,
            prefix_len,
            &unused_force_folder,
            outFolderMatch);
    }

    if ((outProcessMatch && outProcessMatch->evaluation_failed) ||
        (outFolderMatch && outFolderMatch->evaluation_failed)) {
        box->RuntimeEvaluationFailed = TRUE;
        if (outProcessMatch)
            ProgramControl_RuntimeInitMatch(outProcessMatch);
        if (outFolderMatch)
            ProgramControl_RuntimeInitMatch(outFolderMatch);
        return FALSE;
    }

    return ((outProcessMatch && outProcessMatch->matched) ||
            (outFolderMatch && outFolderMatch->matched)) ? TRUE : FALSE;
}

static BOOLEAN Process_RuntimeMatchForceProcess(
    FORCE_BOX *box, const WCHAR *processName, const WCHAR *path,
    BOOLEAN useChildrenList, BOOLEAN *outHasPriority, LONG *outPriority)
{
    SBIE_RT_MATCH match;

    if (outHasPriority)
        *outHasPriority = FALSE;
    if (outPriority)
        *outPriority = -1;

    if (!box || !processName || !*processName || !path || !*path)
        return FALSE;

    if (!box->RuntimePool) {
        return Process_CheckForceProcessList(
            box->box,
            useChildrenList ? &box->ForceChildren : &box->ForceProcess,
            processName,
            path,
            outHasPriority,
            outPriority);
    }

    ProgramControl_RuntimeInitMatch(&match);

    ProgramControl_RuntimeMatchProcessList(
        &box->RuntimeRuleset,
        useChildrenList ? &box->RuntimeRuleset.force_children : &box->RuntimeRuleset.force_process,
        processName,
        path,
        Process_RuntimeMatchImage,
        box->box,
        0,
        &match);

    if (match.evaluation_failed) {
        box->RuntimeEvaluationFailed = TRUE;
        return FALSE;
    }
    if (!match.matched)
        return FALSE;

    if (match.has_priority) {
        if (outHasPriority)
            *outHasPriority = TRUE;
        if (outPriority)
            *outPriority = (LONG)match.priority;
    }

    return TRUE;
}

static BOOLEAN Process_RuntimeMatchForceFolder(
    FORCE_BOX *box, const WCHAR *scopeName, const WCHAR *path, ULONG prefix_len,
    BOOLEAN *outHasPriority, LONG *outPriority)
{
    SBIE_RT_MATCH force_folder_match;

    if (outHasPriority)
        *outHasPriority = FALSE;
    if (outPriority)
        *outPriority = -1;

    if (!box || !box->box || !scopeName || !*scopeName || !path || !*path || !prefix_len)
        return FALSE;

    if (!box->RuntimePool) {
        return Process_CheckForceFolderList(
            box->box,
            &box->ForceFolder,
            scopeName,
            prefix_len,
            path,
            outHasPriority,
            outPriority);
    }

    ProgramControl_RuntimeInitMatch(&force_folder_match);

    ProgramControl_RuntimeMatchFolderList(
        &box->RuntimeRuleset,
        &box->RuntimeRuleset.force_folder,
        scopeName,
        Process_RuntimeMatchImage,
        box->box,
        path,
        prefix_len,
        0,
        0,
        &force_folder_match);

    if (force_folder_match.evaluation_failed) {
        box->RuntimeEvaluationFailed = TRUE;
        return FALSE;
    }
    if (!force_folder_match.matched)
        return FALSE;

    if (force_folder_match.has_priority) {
        if (outHasPriority)
            *outHasPriority = TRUE;
        if (outPriority)
            *outPriority = (LONG)force_folder_match.priority;
    }

    return TRUE;
}

static BOOLEAN Process_RuntimeMatchAlertProcess(
    FORCE_BOX *box, const WCHAR *processName, const WCHAR *path)
{
    if (!box || !processName || !*processName || !path || !*path)
        return FALSE;

    if (!box->AlertRuntimePool) {
        return Process_CheckForceProcessList(
            box->box,
            &box->AlertProcess,
            processName,
            path,
            NULL,
            NULL);
    }

    return ProgramControl_RuntimeMatchProcessList(
        &box->AlertRuntimeRuleset,
        &box->AlertRuntimeRuleset.force_process,
        processName,
        path,
        Process_RuntimeMatchImage,
        box->box,
        1,
        NULL) ? TRUE : FALSE;
}

static BOOLEAN Process_RuntimeMatchAlertFolder(
    FORCE_BOX *box, const WCHAR *scopeName, const WCHAR *path, ULONG prefix_len)
{
    if (!box || !box->box || !scopeName || !*scopeName || !path || !*path || !prefix_len)
        return FALSE;

    if (!box->AlertRuntimePool) {
        return Process_CheckForceFolderList(
            box->box,
            &box->AlertFolder,
            scopeName,
            prefix_len,
            path,
            NULL,
            NULL);
    }

    return ProgramControl_RuntimeMatchFolderList(
        &box->AlertRuntimeRuleset,
        &box->AlertRuntimeRuleset.force_folder,
        scopeName,
        Process_RuntimeMatchImage,
        box->box,
        path,
        prefix_len,
        0,
        1,
        NULL) ? TRUE : FALSE;
}

static BOOLEAN Process_AddBreakoutEntries(
    LIST *entries, const WCHAR *setting, BOX *box, const WCHAR *section, CONF_EXPAND_CACHE *cache)
{
    ULONG index;
    const WCHAR *value;
    const BOOLEAN use_rule_extensions = Process_UseRuleExtensions(section, setting);

    index = 0;

    while (1) {
        WCHAR *value_copy;
        ULONG value_copy_len;
        WCHAR *rule;
        WCHAR *scope = NULL;
        WCHAR *value_norm = NULL;
        WCHAR *buf = NULL;
        ULONG buf_len = 0;
        ULONG scope_len = 0;
        ULONG value_norm_len = 0;
        SBIE_NORMALIZED_RULE normalized;
        FORCE_ENTRY *entry;

        value = Conf_Get(section, setting, index);
        if (!value)
            break;
        ++index;

        value_copy_len = (ULONG)((wcslen(value) + 1) * sizeof(WCHAR));
        value_copy = Mem_AllocString(Driver_Pool, value);
        if (!value_copy)
            return FALSE;

        rule = value_copy;

        {
            WCHAR *comma = wcschr(value_copy, L',');
            if (comma) {
                *comma = L'\0';
                scope = value_copy;
                rule = comma + 1;

                if (*scope == L'!') {
                    ++scope;
                    scope_len = (ULONG)wcslen(scope);
                } else {
                    scope_len = (ULONG)wcslen(scope);
                }
            }
        }

        if (!*rule || !ProgramControl_ParseRuleExtensionsInPlace(rule, &normalized, use_rule_extensions)) {
            Mem_Free(value_copy, value_copy_len);
            continue;
        }

        value = normalized.base_rule;

        if (value[0] && value[1] == L':' && value[2] && value[2] != L'\\' && value[2] != L'/') {
            ULONG value_len = (ULONG)wcslen(value);
            value_norm_len = (value_len + 2) * sizeof(WCHAR);

            value_norm = Mem_Alloc(Driver_Pool, value_norm_len);
            if (!value_norm) {
                Mem_Free(value_copy, value_copy_len);
                return FALSE;
            }
            value_norm[0] = value[0];
            value_norm[1] = L':';
            value_norm[2] = L'\\';
            wcscpy(value_norm + 3, value + 2);
            value = value_norm;
            buf_len = value_norm_len;
        }

        if (wcschr(value, L'\\') != NULL) {
            buf = Process_NormalizeBreakoutRulePath(box, value, setting, &buf_len, cache);
        } else {
            buf_len = (ULONG)((wcslen(value) + 1) * sizeof(WCHAR));
            buf = Mem_Alloc(Driver_Pool, buf_len);
            if (buf)
                wcscpy(buf, value);
        }

        if (value_norm)
            Mem_Free(value_norm, value_norm_len);

        if (!buf) {
            Mem_Free(value_copy, value_copy_len);
            return FALSE;
        }

        entry = Mem_Alloc(Driver_Pool, sizeof(FORCE_ENTRY));
        if (!entry) {
            Mem_Free(buf, buf_len);
            Mem_Free(value_copy, value_copy_len);
            return FALSE;
        }

        memzero(entry, sizeof(FORCE_ENTRY));

        entry->has_priority = normalized.has_priority ? TRUE : FALSE;
        entry->priority = normalized.has_priority ? normalized.priority : -1;
        entry->has_recursive = normalized.has_recursive ? TRUE : FALSE;
        entry->recursive_min_depth = normalized.has_recursive ? normalized.recursive_min_depth : 0;
        entry->recursive_depth = normalized.has_recursive ? normalized.recursive_depth : -1;
        entry->recursive_anchor_from_last = normalized.has_recursive ? (normalized.recursive_anchor_from_last ? TRUE : FALSE) : TRUE;
        entry->scope_inverted = (scope && value_copy[0] == L'!') ? TRUE : FALSE;

        if (scope && scope_len) {
            ULONG alloc_len = (scope_len + 1) * sizeof(WCHAR);
            entry->scope = Mem_Alloc(Driver_Pool, alloc_len);
            if (!entry->scope) {
                Mem_Free(buf, buf_len);
                Mem_Free(entry, sizeof(FORCE_ENTRY));
                Mem_Free(value_copy, value_copy_len);
                return FALSE;
            }

            wcscpy(entry->scope, scope);
        }

        if (normalized.has_target_box && normalized.target_box && *normalized.target_box) {
            wcsncpy(entry->target_box, normalized.target_box, BOXNAME_COUNT - 1);
            entry->target_box[BOXNAME_COUNT - 1] = L'\0';
        }

        if (wcschr(buf, L'*') || wcschr(buf, L'?')) {
            entry->pat = Pattern_Create(box->expand_args->pool, buf, TRUE, 0);
            if (!entry->pat) {
                if (entry->scope)
                    Mem_Free(entry->scope, (scope_len + 1) * sizeof(WCHAR));
                Mem_Free(buf, buf_len);
                Mem_Free(entry, sizeof(FORCE_ENTRY));
                Mem_Free(value_copy, value_copy_len);
                return FALSE;
            }
        } else {
            entry->pat = NULL;
        }

        entry->buf_len = buf_len;
        entry->len = (ULONG)wcslen(buf);
        while (!entry->pat && entry->len && buf[entry->len - 1] == L'\\')
            --entry->len;
        entry->buf = buf;

        List_Insert_After(entries, NULL, entry);
        Mem_Free(value_copy, value_copy_len);
    }

    return TRUE;
}


//---------------------------------------------------------------------------
// Process_CreateForceData
//---------------------------------------------------------------------------


_FX void Process_CreateForceData(
    LIST *boxes, const WCHAR *SidString, ULONG SessionId, FORCE_ALERT_POOL *alert_pool,
    const WCHAR *target_box_name)
{
    ULONG index1;
    const WCHAR *section;
    FORCE_BOX *box;
    CONF_EXPAND_CACHE cache = { 0 };
    ULONG cache_index;
    
    //
    // scan list of boxes and create FORCE_BOX elements
    //

    List_Init(boxes);
    alert_pool->pool = NULL;
    alert_pool->attempted = FALSE;

    Conf_AdjustUseCount(TRUE);

    index1 = 0;

    while (1) {
        BOOLEAN breakout_rules_complete = TRUE;

        section = Conf_Get(NULL, NULL, index1 | CONF_GET_NO_TEMPLS);
        if (! section)
            break;
        ++index1;

        // The parent probe matches one box; cross-box arbitration passes NULL.
        // Keep full selected-box construction because failures compiling other rule
        // families can select the legacy ForceChildren matcher.
        // Skipping unrelated boxes intentionally prevents their allocation failures
        // from suppressing this check, and changes allocation order and pressure.
        if (target_box_name && _wcsicmp(section, target_box_name) != 0)
            continue;

        if (! Conf_IsBoxEnabled(section, SidString, SessionId))
            continue;

        //
        // create FORCE_BOX
        //

        box = Mem_Alloc(Driver_Pool, sizeof(FORCE_BOX));
        if (! box) {
            break;
        }

        box->box = Box_CreateExWithCache(
                        Driver_Pool, section, SidString, SessionId, TRUE, &cache);
        if (! box->box) {
            Mem_Free(box, sizeof(FORCE_BOX));
            continue;
        }

        box->RuntimePool = NULL;
        box->RuntimeEvaluationFailed = FALSE;
        memzero(&box->RuntimeRuleset, sizeof(box->RuntimeRuleset));
        box->AlertRuntimePool = NULL;
        memzero(&box->AlertRuntimeRuleset, sizeof(box->AlertRuntimeRuleset));
        List_Init(&box->ForceFolder);
        List_Init(&box->ForceProcess);
        List_Init(&box->ForceChildren);
        List_Init(&box->AlertFolder);
        List_Init(&box->AlertProcess);
        List_Init(&box->HostInjectProcess);
        List_Init(&box->BreakoutFolder);
        List_Init(&box->BreakoutProcess);
        List_Init(&box->BreakoutDocument);
        box->ForceRulesEnabled =
            Conf_Get_Boolean(section, L"DisableForceRules", 0, FALSE) ? FALSE : TRUE;
        box->ForceCandidateMatched = FALSE;
        box->ForceCandidateProcessed = FALSE;
        box->ForceCandidateHasPriority = FALSE;
        box->ForceCandidateFromChildren = FALSE;
        box->ForceCandidatePriority = -1;
        box->ForceCandidateLegacyStage = (ULONG)-1;
        box->ForceCandidateLegacySuborder = (ULONG)-1;

        List_Insert_After(boxes, NULL, box);

        //
        // scan list of ForceFolder settings for the box
        //

        if (box->ForceRulesEnabled)
            Process_AddForceFoldersEx(&box->ForceFolder, L"ForceFolder", box->box, section, NULL, &cache);

        //
        // scan list of ForceProcess settings for the box
        //

        if (box->ForceRulesEnabled)
            Process_AddForceFoldersEx(&box->ForceProcess, L"ForceProcess", box->box, section, NULL, &cache);

        //
        // scan list of ForceChildren settings for the box
        //

        if (box->ForceRulesEnabled)
            Process_AddForceFoldersEx(&box->ForceChildren, L"ForceChildren", box->box, section, NULL, &cache);

		//
        // scan list of AlertFolder settings for the box
        //

        if (box->ForceRulesEnabled)
            Process_AddForceFoldersEx(&box->AlertFolder, L"AlertFolder", box->box, section, alert_pool, &cache);

        //
        // scan list of AlertProcess settings for the box
        //

        if (box->ForceRulesEnabled)
            Process_AddForceFoldersEx(&box->AlertProcess, L"AlertProcess", box->box, section, alert_pool, &cache);

        //
        // scan list of HostInjectProcess settings for the box
        //

        if (box->ForceRulesEnabled)
            Process_AddForceProcesses(&box->HostInjectProcess, L"HostInjectProcess", section);

        //
        // scan list of BreakoutFolder / BreakoutProcess settings for the box
        // into precompiled driver-local match lists
        //

        if (!Process_AddBreakoutEntries(&box->BreakoutFolder, L"BreakoutFolder", box->box, section, &cache))
            breakout_rules_complete = FALSE;
        if (!Process_AddBreakoutEntries(&box->BreakoutProcess, L"BreakoutProcess", box->box, section, &cache))
            breakout_rules_complete = FALSE;
        if (!Process_AddBreakoutEntries(&box->BreakoutDocument, L"BreakoutDocument", box->box, section, &cache))
            breakout_rules_complete = FALSE;

        {
            LIST *runtime_lists[6] = {
                &box->ForceProcess,
                &box->ForceFolder,
                &box->ForceChildren,
                &box->BreakoutProcess,
                &box->BreakoutFolder,
                &box->BreakoutDocument
            };
            const WCHAR *runtime_settings[6] = {
                L"ForceProcess",
                L"ForceFolder",
                L"ForceChildren",
                L"BreakoutProcess",
                L"BreakoutFolder",
                L"BreakoutDocument"
            };

            box->RuntimePool = breakout_rules_complete ? Pool_Create() : NULL;
            if (box->RuntimePool) {
                ProgramControl_RuntimeInitRuleset(&box->RuntimeRuleset, box->RuntimePool);
                if (!Process_RuntimeCompileLists(
                        box->RuntimePool,
                        &box->RuntimeRuleset,
                        runtime_lists,
                        runtime_settings,
                        ARRAYSIZE(runtime_lists))) {
                    ProgramControl_RuntimeFreeRuleset(&box->RuntimeRuleset);
                    Pool_Delete(box->RuntimePool);
                    box->RuntimePool = NULL;
                    memzero(&box->RuntimeRuleset, sizeof(box->RuntimeRuleset));
                }
            }
        }


        {
            LIST *alert_lists[2] = {
                &box->AlertProcess,
                &box->AlertFolder
            };
            const WCHAR *alert_settings[2] = {
                L"AlertProcess",
                L"AlertFolder"
            };

            box->AlertRuntimePool = Pool_Create();
            if (box->AlertRuntimePool) {
                ProgramControl_RuntimeInitRuleset(&box->AlertRuntimeRuleset, box->AlertRuntimePool);
                if (!Process_RuntimeCompileLists(
                        box->AlertRuntimePool,
                        &box->AlertRuntimeRuleset,
                        alert_lists,
                        alert_settings,
                        ARRAYSIZE(alert_lists))) {
                    ProgramControl_RuntimeFreeRuleset(&box->AlertRuntimeRuleset);
                    Pool_Delete(box->AlertRuntimePool);
                    box->AlertRuntimePool = NULL;
                    memzero(&box->AlertRuntimeRuleset, sizeof(box->AlertRuntimeRuleset));
                }
            }
        }
    }

    Conf_AdjustUseCount(FALSE);

    // Expanded results own their storage; the raw snapshot never leaves this build.
    for (cache_index = 0; cache_index < ConfCacheSourceCount; ++cache_index) {
        if (cache.entries[cache_index].value)
            Mem_Free(cache.entries[cache_index].value, cache.entries[cache_index].value_bytes);
    }
}


//---------------------------------------------------------------------------
// Process_DeleteForceDataFolders
//---------------------------------------------------------------------------


_FX void Process_DeleteForceDataFolders(LIST* Folders)
{
    FORCE_ENTRY *folder;
	while (1) {

		folder = List_Head(Folders);
		if (!folder)
			break;

		List_Remove(Folders, folder);

        if (folder->pat) {
            Pattern_Free(folder->pat);
            if (folder->buf)
                Mem_Free(folder->buf, folder->buf_len);
        } else
            Mem_Free(folder->buf, folder->buf_len);

        if (folder->scope)
            Mem_Free(folder->scope, ((ULONG)wcslen(folder->scope) + 1) * sizeof(WCHAR));

        Mem_Free(folder, sizeof(FORCE_ENTRY));
    }
}


//---------------------------------------------------------------------------
// Process_DeleteForceDataProcesses
//---------------------------------------------------------------------------


_FX void Process_DeleteForceDataProcesses(LIST* Folders)
{
    FORCE_PROCESS *process;

    while (1) {

        process = List_Head(Folders);
        if (! process)
            break;

        List_Remove(Folders, process);

        Mem_Free(process, sizeof(FORCE_PROCESS));
    }
}


//---------------------------------------------------------------------------
// Process_DeleteForceData
//---------------------------------------------------------------------------


_FX void Process_DeleteForceData(LIST *boxes, FORCE_ALERT_POOL *alert_pool)
{
    FORCE_BOX *box;

    while (1) {

        box = List_Head(boxes);
        if (! box)
            break;

        List_Remove(boxes, box);

        Process_DeleteForceDataFolders(&box->ForceFolder);
        Process_DeleteForceDataFolders(&box->ForceProcess);
        Process_DeleteForceDataFolders(&box->ForceChildren);
        if (!alert_pool->pool) {
            Process_DeleteForceDataFolders(&box->AlertFolder);
            Process_DeleteForceDataFolders(&box->AlertProcess);
        }
        Process_DeleteForceDataProcesses(&box->HostInjectProcess);
        Process_DeleteForceDataFolders(&box->BreakoutFolder);
        Process_DeleteForceDataFolders(&box->BreakoutProcess);
        Process_DeleteForceDataFolders(&box->BreakoutDocument);
        if (box->RuntimePool) {
            ProgramControl_RuntimeFreeRuleset(&box->RuntimeRuleset);
            Pool_Delete(box->RuntimePool);
        }
        if (box->AlertRuntimePool) {
            ProgramControl_RuntimeFreeRuleset(&box->AlertRuntimeRuleset);
            Pool_Delete(box->AlertRuntimePool);
        }

        Box_Free(box->box);

        Mem_Free(box, sizeof(FORCE_BOX));
    }
    // All legacy consumers, runtime rulesets and BOX objects are finished.
    if (alert_pool->pool) {
        Pool_Delete(alert_pool->pool);
        alert_pool->pool = NULL;
    }
}


//---------------------------------------------------------------------------
// Process_CheckBoxPath
//---------------------------------------------------------------------------


_FX BOX *Process_CheckBoxPath(LIST *boxes, const WCHAR *path)
{
    UNICODE_STRING uni;
    FORCE_BOX *box;

    RtlInitUnicodeString(&uni, path);

    box = List_Head(boxes);
    while (box) {

        if (box->ForceRulesEnabled && Box_IsBoxedPath(box->box, file, &uni))
            return box->box;

        box = List_Next(box);
    }

    return NULL;
}


//---------------------------------------------------------------------------
// Process_CheckForceFolder
//---------------------------------------------------------------------------


_FX BOOLEAN Process_CheckForceFolderList(
    BOX *box, LIST* ForceFolder, const WCHAR *scopeName, ULONG prefix_len, const WCHAR *path,
    BOOLEAN *outHasPriority, LONG *outPriority)
{
    ULONG path_lwr_len = 0;
    WCHAR *path_lwr = NULL;
    BOOLEAN matched = FALSE;
    BOOLEAN hasPriority = FALSE;
    LONG bestPriority = -1;

    if (outHasPriority)
        *outHasPriority = FALSE;
    if (outPriority)
        *outPriority = -1;

    FORCE_ENTRY *folder = List_Head(ForceFolder);
    while (folder) {

        BOOLEAN match = FALSE;

        if (!Process_BreakoutScopeMatches(box, folder, scopeName)) {
            folder = List_Next(folder);
            continue;
        }

        if (folder->pat) {

            //
            // wildcards in ForceFolder:  match using pattern
            //

            if (! path_lwr) {
                path_lwr = Mem_AllocString(Driver_Pool, path);
                if (path_lwr) {
                    path_lwr[prefix_len] = L'\0';
                    _wcslwr(path_lwr);
                    path_lwr_len = wcslen(path_lwr);
                }
            }

            if (path_lwr) {
                match = Pattern_Match(folder->pat, path_lwr, path_lwr_len);

                if (match && folder->has_recursive && folder->buf) {
                    size_t base_len = 0;
                    if (ProgramControl_FindWildcardAnchorBaseLen(
                            folder->buf,
                            folder->recursive_anchor_from_last ? 1 : 0,
                            path_lwr,
                            path_lwr_len,
                            &base_len)) {
                        if (base_len < path_lwr_len) {
                            const WCHAR *dir_begin = path_lwr + base_len;
                            const WCHAR *dir_end = path_lwr + path_lwr_len;
                            LONG depth = 0;

                            if (*dir_begin == L'\\')
                                ++dir_begin;

                            if (dir_begin < dir_end) {
                                const WCHAR *p = dir_begin;
                                depth = 1;
                                while (p < dir_end) {
                                    if (*p == L'\\')
                                        ++depth;
                                    ++p;
                                }
                            }

                            if (depth < folder->recursive_min_depth ||
                                    (folder->recursive_depth >= 0 && depth > folder->recursive_depth))
                                match = FALSE;
                        }
                    }
                }
            }

        } else {

            //
            // no wildcards:  match using nls-aware string comparison
            //

            ULONG folder_len = folder->len;
            if (folder_len && prefix_len >= folder_len &&
                    path[folder_len] == L'\\' &&
                    Box_NlsStrCmp(path, folder->buf, folder_len) == 0) {
                if (folder->has_recursive) {
                    const WCHAR *dir_begin = path + folder_len;
                    const WCHAR *dir_end = path + prefix_len;
                    LONG depth = 0;

                    if (*dir_begin == L'\\')
                        ++dir_begin;

                    if (dir_begin < dir_end) {
                        const WCHAR *p = dir_begin;
                        depth = 1;
                        while (p < dir_end) {
                            if (*p == L'\\')
                                ++depth;
                            ++p;
                        }
                    }

                    if (depth >= folder->recursive_min_depth && (folder->recursive_depth < 0 || depth <= folder->recursive_depth))
                        match = TRUE;
                }
                else {
                    match = TRUE;
                }
            }
        }

        if (match) {
            matched = TRUE;

            if (folder->has_priority && (!hasPriority || folder->priority < bestPriority)) {
                hasPriority = TRUE;
                bestPriority = folder->priority;
            }

            if (!outHasPriority && !outPriority)
                break;
        }

        folder = List_Next(folder);
    }

    if (path_lwr)
        Mem_FreeString(path_lwr);

    if (hasPriority) {
        if (outHasPriority)
            *outHasPriority = TRUE;
        if (outPriority)
            *outPriority = bestPriority;
    }

    return matched;
}


//---------------------------------------------------------------------------
// Process_IsPrioritizedBreakoutMatch
//---------------------------------------------------------------------------


_FX BOOLEAN Process_IsPrioritizedBreakoutMatch(
    FORCE_BOX *box, const WCHAR *processName, const WCHAR *folderScopeName, const WCHAR *path)
{
    SBIE_RT_MATCH process_match;
    SBIE_RT_MATCH folder_match;
    BOOLEAN breakout_match;

    if (!box || !box->box || !Process_AreBreakoutRulesEnabled(box->box->name))
        return FALSE;

    ProgramControl_RuntimeInitMatch(&process_match);
    ProgramControl_RuntimeInitMatch(&folder_match);
    breakout_match = Process_RuntimeGetBreakoutMatches(
        box,
        processName,
        folderScopeName,
        path,
        &process_match,
        &folder_match);

    // If the matching breakout rule explicitly targets this same box
    // (rule|ThisBox), do not suppress this box's force capture.
    if (breakout_match && Process_IsSelfTargetedBreakoutMatch(box, processName, folderScopeName, path))
        breakout_match = FALSE;

    return breakout_match;
}

static BOOLEAN Process_GetMatchedBreakoutPriority(
    FORCE_BOX *box, const WCHAR *processName, const WCHAR *folderScopeName, const WCHAR *path,
    BOOLEAN *outHasPriority, LONG *outPriority)
{
    SBIE_RT_MATCH process_match;
    SBIE_RT_MATCH folder_match;
    BOOLEAN matched = FALSE;
    BOOLEAN hasPriority = FALSE;
    LONG bestPriority = -1;

    if (outHasPriority)
        *outHasPriority = FALSE;
    if (outPriority)
        *outPriority = -1;

    if (!box || !box->box || !processName || !*processName || !path || !*path)
        return FALSE;

    if (!Process_AreBreakoutRulesEnabled(box->box->name))
        return FALSE;

    ProgramControl_RuntimeInitMatch(&process_match);
    ProgramControl_RuntimeInitMatch(&folder_match);
    matched = Process_RuntimeGetBreakoutMatches(
        box,
        processName,
        folderScopeName,
        path,
        &process_match,
        &folder_match);

    if (process_match.matched && process_match.has_priority) {
        hasPriority = TRUE;
        bestPriority = (LONG)process_match.priority;
    }

    if (folder_match.matched && folder_match.has_priority &&
        (!hasPriority || folder_match.priority < bestPriority)) {
        hasPriority = TRUE;
        bestPriority = (LONG)folder_match.priority;
    }

    if (hasPriority) {
        if (outHasPriority)
            *outHasPriority = TRUE;
        if (outPriority)
            *outPriority = bestPriority;
    }

    return matched;
}


//---------------------------------------------------------------------------
// Process_GetSettingsForImageName_Bool
//---------------------------------------------------------------------------


_FX BOOLEAN Process_GetSettingsForImageName_Bool(
    BOX *box, const WCHAR *imageName, const WCHAR *setting, BOOLEAN defval)
{
    ULONG index = 0;
    ULONG found_level = (ULONG)-1;
    BOOLEAN result = defval;

    while (TRUE) {

        const WCHAR *entry = Conf_Get(box->name, setting, index);
        if (!entry)
            break;

        ++index;

        const WCHAR *value = entry;
        ULONG level = 2;
        const WCHAR *comma = wcschr(value, L',');
        if (comma) {

            BOOLEAN inv = FALSE;
            BOOLEAN match;
            ULONG len;

            if (!imageName)
                continue;

            if (*value == L'!') {
                inv = TRUE;
                ++value;
            }

            len = (ULONG)(comma - value);
            if (len) {
                match = Process_MatchImage(box, value, len, imageName, 1);
                if (inv)
                    match = !match;
                if (!match)
                    continue;

                if (len == 1 && *value == L'*')
                    level = 2;
                else
                    level = inv ? 1 : 0;
            }

            value = comma + 1;
        }

        if (!*value)
            continue;

        if (level > found_level)
            continue;

        if (*value == L'y' || *value == L'Y')
            result = TRUE;
        else if (*value == L'n' || *value == L'N')
            result = FALSE;
        else
            result = defval;

        found_level = level;
    }

    return result;
}


//---------------------------------------------------------------------------
// Process_CheckForceRules
//---------------------------------------------------------------------------


enum {
    FORCE_LEGACY_STAGE_IMAGE_FOLDER = 0,
    FORCE_LEGACY_STAGE_PROCESS = 1,
    FORCE_LEGACY_STAGE_CURRENT_FOLDER = 2,
    FORCE_LEGACY_STAGE_DOCUMENT_FOLDER = 3
};

static BOOLEAN Process_IsForceHomePath(const WCHAR *path)
{
    return (path && wcslen(path) > Driver_HomePathNt_Len + 1
        && _wcsnicmp(path, Driver_HomePathNt, Driver_HomePathNt_Len) == 0
        && path[Driver_HomePathNt_Len] == L'\\') ? TRUE : FALSE;
}

static BOOLEAN Process_MatchForceFolderPath(
    FORCE_BOX *box, const WCHAR *scopeName, const WCHAR *path,
    BOOLEAN *outHasPriority, LONG *outPriority)
{
    const WCHAR *ptr;
    ULONG prefix_len;

    if (!path || !*path)
        return FALSE;

    ptr = wcsrchr(path, L'\\');
    if (!ptr || !ptr[1])
        return FALSE;

    prefix_len = (ULONG)(ptr - path);
    if (!prefix_len)
        return FALSE;

    return Process_RuntimeMatchForceFolder(
        box, scopeName, path, prefix_len, outHasPriority, outPriority);
}

static BOOLEAN Process_ForcePriorityEqual(
    BOOLEAN firstHasPriority, LONG firstPriority,
    BOOLEAN secondHasPriority, LONG secondPriority)
{
    if (firstHasPriority != secondHasPriority)
        return FALSE;

    return (!firstHasPriority || firstPriority == secondPriority) ? TRUE : FALSE;
}

static void Process_UpdateForceCandidate(
    FORCE_BOX *box,
    BOOLEAN matched,
    BOOLEAN hasPriority,
    LONG priority,
    BOOLEAN fromChildren,
    ULONG legacyStage,
    ULONG legacySuborder)
{
    BOOLEAN replace;

    if (!box || !matched)
        return;

    replace = ProgramControl_ShouldReplacePriorityWinner(
        box->ForceCandidateMatched ? 1 : 0,
        box->ForceCandidateHasPriority ? 1 : 0,
        box->ForceCandidatePriority,
        hasPriority ? 1 : 0,
        priority) ? TRUE : FALSE;

    if (!replace && box->ForceCandidateMatched &&
        Process_ForcePriorityEqual(
            box->ForceCandidateHasPriority,
            box->ForceCandidatePriority,
            hasPriority,
            priority)) {
        replace = (legacyStage < box->ForceCandidateLegacyStage ||
            (legacyStage == box->ForceCandidateLegacyStage &&
             legacySuborder < box->ForceCandidateLegacySuborder)) ? TRUE : FALSE;
    }

    if (!replace)
        return;

    box->ForceCandidateMatched = TRUE;
    box->ForceCandidateHasPriority = hasPriority;
    box->ForceCandidatePriority = hasPriority ? priority : -1;
    box->ForceCandidateFromChildren = fromChildren;
    box->ForceCandidateLegacyStage = legacyStage;
    box->ForceCandidateLegacySuborder = legacySuborder;
}

static BOOLEAN Process_ShouldReplaceForceCandidateBox(
    const FORCE_BOX *current,
    const FORCE_BOX *candidate)
{
    if (!candidate || !candidate->ForceCandidateMatched)
        return FALSE;
    if (!current)
        return TRUE;

    if (ProgramControl_ShouldReplacePriorityWinner(
            current->ForceCandidateMatched ? 1 : 0,
            current->ForceCandidateHasPriority ? 1 : 0,
            current->ForceCandidatePriority,
            candidate->ForceCandidateHasPriority ? 1 : 0,
            candidate->ForceCandidatePriority)) {
        return TRUE;
    }

    if (Process_ForcePriorityEqual(
            current->ForceCandidateHasPriority,
            current->ForceCandidatePriority,
            candidate->ForceCandidateHasPriority,
            candidate->ForceCandidatePriority) &&
        candidate->ForceCandidateLegacyStage < current->ForceCandidateLegacyStage) {
        return TRUE;
    }

    return FALSE;
}

_FX BOX *Process_CheckForceRules(
    LIST *boxes, BOX *boxedCurDir, const WCHAR *name, const WCHAR *path, const WCHAR *docPath,
    const WCHAR *curDir, const WCHAR *forceFolderDocPath,
    BOOLEAN alert, ULONG *IsAlert,
    const WCHAR *ParentName, const WCHAR *ParentPath,
    BOOLEAN *pForcedByChildren, HANDLE ProcessId)
{
    const WCHAR *folder_scope_name;
    BOOLEAN current_dir_home;
    BOOLEAN document_path_home;
    FORCE_BOX *box;

    if (pForcedByChildren)
        *pForcedByChildren = FALSE;

    if (!boxes || !name || !*name || !path || !*path)
        return NULL;

    folder_scope_name = (ParentName && *ParentName) ? ParentName : name;
    current_dir_home = FALSE;
    document_path_home = FALSE;

    if (boxedCurDir) {
        // The implicit CurDir force has no explicit priority.
        box = List_Head(boxes);
        while (box) {
            if (box->box == boxedCurDir) {
                Process_UpdateForceCandidate(
                    box, TRUE, FALSE, -1, FALSE,
                    FORCE_LEGACY_STAGE_CURRENT_FOLDER, 0);
                break;
            }
            box = List_Next(box);
        }
    } else {
        if (Process_IsForceHomePath(path)) {
            *IsAlert = 2;
            return NULL;
        }

        current_dir_home = Process_IsForceHomePath(curDir);
        document_path_home = (!current_dir_home && Process_IsForceHomePath(forceFolderDocPath));

        box = List_Head(boxes);
        while (box) {
            BOOLEAN has_priority = FALSE;
            LONG priority = -1;
            BOOLEAN matched;

            if (!box->ForceRulesEnabled) {
                box = List_Next(box);
                continue;
            }

            matched = Process_MatchForceFolderPath(
                box, folder_scope_name, path, &has_priority, &priority);
            Process_UpdateForceCandidate(
                box, matched, has_priority, priority, FALSE,
                FORCE_LEGACY_STAGE_IMAGE_FOLDER, 0);

            has_priority = FALSE;
            priority = -1;
            matched = Process_RuntimeMatchForceProcess(
                box, name, path, FALSE, &has_priority, &priority);
            Process_UpdateForceCandidate(
                box, matched, has_priority, priority, FALSE,
                FORCE_LEGACY_STAGE_PROCESS, 0);

            if (ParentName && *ParentName && ParentPath && *ParentPath &&
                _wcsicmp(name, L"SandMan.exe") != 0) {
                has_priority = FALSE;
                priority = -1;
                matched = Process_RuntimeMatchForceProcess(
                    box, ParentName, ParentPath, TRUE, &has_priority, &priority);
                Process_UpdateForceCandidate(
                    box, matched, has_priority, priority, TRUE,
                    FORCE_LEGACY_STAGE_PROCESS, 1);
            }

            if (curDir && *curDir && !current_dir_home) {
                has_priority = FALSE;
                priority = -1;
                matched = Process_MatchForceFolderPath(
                    box, folder_scope_name, curDir, &has_priority, &priority);
                Process_UpdateForceCandidate(
                    box, matched, has_priority, priority, FALSE,
                    FORCE_LEGACY_STAGE_CURRENT_FOLDER, 0);
            }

            if (forceFolderDocPath && *forceFolderDocPath &&
                !current_dir_home && !document_path_home) {
                has_priority = FALSE;
                priority = -1;
                matched = Process_MatchForceFolderPath(
                    box, folder_scope_name, forceFolderDocPath, &has_priority, &priority);
                Process_UpdateForceCandidate(
                    box, matched, has_priority, priority, FALSE,
                    FORCE_LEGACY_STAGE_DOCUMENT_FOLDER, 0);
            }

            if (box->RuntimeEvaluationFailed)
                return (BOX *)-1;

            box = List_Next(box);
        }
    }

    while (1) {
        FORCE_BOX *candidate = NULL;
        BOOLEAN breakout_has_priority = FALSE;
        LONG breakout_priority = -1;
        BOOLEAN bd_contributed_priority = FALSE;
        BOOLEAN effective_prioritize_breakout;
        BOOLEAN has_target_override = FALSE;
        WCHAR target_box[BOXNAME_COUNT] = { 0 };

        box = List_Head(boxes);
        while (box) {
            if (box->ForceCandidateMatched && !box->ForceCandidateProcessed &&
                Process_ShouldReplaceForceCandidateBox(candidate, box)) {
                candidate = box;
            }
            box = List_Next(box);
        }

        if (!candidate)
            break;

        candidate->ForceCandidateProcessed = TRUE;
        Process_GetMatchedBreakoutPriority(
            candidate,
            name,
            folder_scope_name,
            path,
            &breakout_has_priority,
            &breakout_priority);

        if (candidate->RuntimeEvaluationFailed)
            return (BOX *)-1;

        if (docPath && *docPath) {
            BOOLEAN bd_matched = FALSE;
            BOOLEAN bd_has_priority = FALSE;
            LONG bd_priority = -1;

            Process_GetBreakoutDocumentPriorityBest(
                candidate,
                folder_scope_name,
                name,
                docPath,
                &bd_matched,
                &bd_has_priority,
                &bd_priority);

            if (candidate->RuntimeEvaluationFailed)
                return (BOX *)-1;

            if (bd_matched) {
                if (bd_has_priority) {
                    if (!breakout_has_priority || bd_priority < breakout_priority) {
                        breakout_has_priority = TRUE;
                        breakout_priority = bd_priority;
                        bd_contributed_priority = TRUE;
                    }
                    else if (bd_priority == breakout_priority) {
                        bd_contributed_priority = TRUE;
                    }
                }
                else if (!breakout_has_priority) {
                    bd_contributed_priority = TRUE;
                }
            }
        }

        effective_prioritize_breakout = SbiePolicy_ShouldPrioritizeBreakout(
            FALSE,
            candidate->ForceCandidateHasPriority ? 1 : 0,
            candidate->ForceCandidatePriority,
            breakout_has_priority ? 1 : 0,
            breakout_priority) ? TRUE : FALSE;

        if (effective_prioritize_breakout) {
            if (bd_contributed_priority && docPath && *docPath) {
                has_target_override = Process_GetBreakoutDocumentTargetBest(
                    candidate,
                    folder_scope_name,
                    name,
                    docPath,
                    target_box,
                    BOXNAME_COUNT);
            }
            else {
                has_target_override = Process_GetMatchedBreakoutTarget(
                    candidate,
                    name,
                    folder_scope_name,
                    path,
                    target_box,
                    BOXNAME_COUNT);
            }

            if (candidate->RuntimeEvaluationFailed)
                return (BOX *)-1;
        }

        if (has_target_override) {
            FORCE_BOX *target = Process_FindForceBoxByName(boxes, target_box);
            if (target) {
                if (pForcedByChildren)
                    *pForcedByChildren = candidate->ForceCandidateFromChildren;
                if (alert) {
                    *IsAlert = 1;
                    return NULL;
                }
                return target->box;
            }
        }

        if (effective_prioritize_breakout && !has_target_override) {
            BOOLEAN breakout_match = bd_contributed_priority || Process_IsPrioritizedBreakoutMatch(
                candidate, name, folder_scope_name, path);
            if (candidate->RuntimeEvaluationFailed)
                return (BOX *)-1;
            if (breakout_match) {
                if (bd_contributed_priority)
                    Process_DfpInsert(PROCESS_TERMINATED, ProcessId);
                continue;
            }
        }

        if (pForcedByChildren)
            *pForcedByChildren = candidate->ForceCandidateFromChildren;
        if (alert) {
            *IsAlert = 1;
            return NULL;
        }
        return candidate->box;
    }

    if (boxedCurDir) {
        // A later ordinary force-rule pass must not reuse the provisional candidate.
        box = List_Head(boxes);
        while (box) {
            if (box->box == boxedCurDir) {
                box->ForceCandidateMatched = FALSE;
                box->ForceCandidateProcessed = FALSE;
                break;
            }
            box = List_Next(box);
        }
    }

    if (current_dir_home || document_path_home)
        *IsAlert = 2;

    return NULL;
}


//---------------------------------------------------------------------------
// Process_CheckForceProcessList
//---------------------------------------------------------------------------


_FX BOOLEAN Process_CheckForceProcessList(
	BOX* box, LIST* ForceProcess, const WCHAR* name, const WCHAR* path,
	BOOLEAN* outHasPriority, LONG* outPriority)
{
	ULONG path_lwr_len = 0;
	WCHAR* path_lwr = NULL;
	BOOLEAN matched = FALSE;
	BOOLEAN hasPriority = FALSE;
	LONG bestPriority = -1;

	if (outHasPriority)
		*outHasPriority = FALSE;
	if (outPriority)
		*outPriority = -1;

	FORCE_ENTRY* folder = List_Head(ForceProcess);
	while (folder) {

		BOOLEAN match = FALSE;

		if (folder->pat) {

            if (folder->buf && !ProgramControl_RuleLooksLikePath(folder->buf)) {

				// Non-path wildcard ForceProcess rules are image-name patterns.
				if (Process_MatchImage(box, folder->buf, 0, name, 1)) {

					match = TRUE;
				}
			}
			else {

				//
				// wildcards in ForceProcess:  match using pattern
				//

				if (!path_lwr) {
					path_lwr = Mem_AllocString(Driver_Pool, path);
					if (path_lwr) {
						_wcslwr(path_lwr);
						path_lwr_len = wcslen(path_lwr);
					}
				}

				if (path_lwr) {
					match = Pattern_Match(
						folder->pat, path_lwr, path_lwr_len);
				}
			}

		}
		else {

			if (Process_MatchImage(box, folder->buf, 0, name, 1)) {

				match = TRUE;
			}
		}

		if (match) {
			matched = TRUE;

			if (folder->has_priority && (!hasPriority || folder->priority < bestPriority)) {
				hasPriority = TRUE;
				bestPriority = folder->priority;
			}

			if (!outHasPriority && !outPriority)
				break;
		}

		folder = List_Next(folder);
	}

	if (path_lwr)
		Mem_FreeString(path_lwr);

	if (hasPriority) {
		if (outHasPriority)
			*outHasPriority = TRUE;
		if (outPriority)
			*outPriority = bestPriority;
	}

	return matched;
}

static WCHAR* Process_NormalizeBreakoutRulePath(
    BOX *box, const WCHAR *rule, const WCHAR *setting, ULONG *out_len, CONF_EXPAND_CACHE *cache)
{
    WCHAR *expnd;
    WCHAR *tmp1;
    WCHAR *tmp2;
    WCHAR *buf;
    ULONG buf_len;

    if (!rule || !*rule || !wcschr(rule, L'\\')) {
        buf = Mem_AllocString(Driver_Pool, rule ? rule : L"");
        if (buf && out_len)
            *out_len = (ULONG)((wcslen(buf) + 1) * sizeof(WCHAR));
        return buf;
    }

    expnd = Conf_ExpandWithCache(box->expand_args, rule, setting, cache);
    if (!expnd)
        return NULL;

    buf_len = (ULONG)((wcslen(expnd) + 1) * sizeof(WCHAR));
    tmp1 = Mem_Alloc(Driver_Pool, buf_len);
    if (!tmp1) {
        Mem_FreeString(expnd);
        return NULL;
    }

    {
        const WCHAR *src_ptr = expnd;
        WCHAR *dst_ptr = tmp1;
        while (*src_ptr) {
            if (src_ptr[0] == L'\\' && src_ptr[1] == L'\\') {
                ++src_ptr;
                continue;
            }
            *dst_ptr = *src_ptr;
            ++src_ptr;
            ++dst_ptr;
        }
        *dst_ptr = L'\0';
    }

    //
    // If the path is in DOS format (e.g. "E:\Files\*.txt"), translate it
    // to NT device format (e.g. "\Device\HarddiskVolume2\Files\*.txt")
    // before calling File_TranslateReparsePoints, which only accepts paths
    // starting with "\Device\".  File_TranslateDosToNt translates only the
    // drive letter portion, so wildcard suffixes are preserved correctly.
    //

    if (tmp1[0] && tmp1[1] == L':') {
        WCHAR *nt_path = NULL;
        ULONG nt_path_len = 0;
        NTSTATUS status = File_TranslateDosToNt(tmp1, Driver_Pool, &nt_path, &nt_path_len);
        if (NT_SUCCESS(status) && nt_path) {
            Mem_Free(tmp1, buf_len);
            tmp1 = nt_path;
            buf_len = nt_path_len;
        } else if (status == STATUS_INSUFFICIENT_RESOURCES) {
            Mem_Free(tmp1, buf_len);
            Mem_FreeString(expnd);
            return NULL;
        }
    }

    tmp2 = File_TranslateReparsePoints(tmp1, Driver_Pool);
    if (tmp2) {
        Mem_Free(tmp1, buf_len);
        buf = tmp2;
        buf_len = (ULONG)((wcslen(buf) + 1) * sizeof(WCHAR));
    }
    else {
        buf = tmp1;
    }

    Mem_FreeString(expnd);

    if (out_len)
        *out_len = buf_len;

    return buf;
}

static FORCE_BOX* Process_FindForceBoxByName(
    LIST *boxes, const WCHAR *boxname)
{
    FORCE_BOX *box = List_Head(boxes);
    ULONG boxname_len;

    if (!boxname || !*boxname)
        return NULL;

    boxname_len = (ULONG)((wcslen(boxname) + 1) * sizeof(WCHAR));

    while (box) {
        if (box->box->name_len == boxname_len && _wcsicmp(box->box->name, boxname) == 0)
            return box;

        box = List_Next(box);
    }

    return NULL;
}

static BOOLEAN Process_GetMatchedBreakoutTarget(
    FORCE_BOX *box, const WCHAR *processName, const WCHAR *folderScopeName, const WCHAR *path, WCHAR *outTarget, ULONG outTargetCch)
{
    SBIE_RT_MATCH process_match;
    SBIE_RT_MATCH folder_match;
    BOOLEAN use_process_target = FALSE;

    if (!outTarget || outTargetCch == 0)
        return FALSE;

    if (!box || !box->box || !processName || !*processName || !path || !*path)
        return FALSE;

    if (!Process_AreBreakoutRulesEnabled(box->box->name))
        return FALSE;

    outTarget[0] = L'\0';
    ProgramControl_RuntimeInitMatch(&process_match);
    ProgramControl_RuntimeInitMatch(&folder_match);

    if (!Process_RuntimeGetBreakoutMatches(
            box,
            processName,
            folderScopeName,
            path,
            &process_match,
            &folder_match))
        return FALSE;

    // Pick winning breakout side first, then allow only that side's target.
    use_process_target = process_match.matched ? TRUE : FALSE;
    if (process_match.matched && folder_match.matched) {
        if (process_match.has_priority != folder_match.has_priority)
            use_process_target = process_match.has_priority ? TRUE : FALSE;
        else if (process_match.has_priority && folder_match.has_priority) {
            if (process_match.priority < folder_match.priority)
                use_process_target = TRUE;
            else if (process_match.priority > folder_match.priority)
                use_process_target = FALSE;
            else
                use_process_target = TRUE;
        }
        else {
            // No explicit priority on either side -> BreakoutProcess wins tie.
            use_process_target = TRUE;
        }
    }

    {
        const SBIE_RT_MATCH *selected_match = use_process_target ? &process_match : &folder_match;
        const WCHAR *target_box = NULL;
        if (!ProgramControl_RuntimeGetApplicableTargetBox(selected_match, &target_box))
            return FALSE;

        wcsncpy(outTarget, target_box, outTargetCch - 1);
        outTarget[outTargetCch - 1] = L'\0';
        return TRUE;
    }
}

static BOOLEAN Process_IsSelfTargetedBreakoutMatch(
    FORCE_BOX *box, const WCHAR *processName, const WCHAR *folderScopeName, const WCHAR *path)
{
    WCHAR target_box[BOXNAME_COUNT] = { 0 };

    if (!Process_GetMatchedBreakoutTarget(box, processName, folderScopeName, path, target_box, BOXNAME_COUNT))
        return FALSE;

    return (_wcsicmp(target_box, box->box->name) == 0) ? TRUE : FALSE;
}

//---------------------------------------------------------------------------
// Process_MatchBreakoutDocumentRule
//---------------------------------------------------------------------------

//---------------------------------------------------------------------------
// Process_GetBreakoutDocumentPriority
//---------------------------------------------------------------------------

static BOOLEAN Process_GetBreakoutDocumentPriority(
    FORCE_BOX *box, const WCHAR *scopeName, const WCHAR *docPath,
    BOOLEAN *outHasPriority, LONG *outPriority)
{
    SBIE_RT_MATCH breakout_document_match;

    if (outHasPriority)
        *outHasPriority = FALSE;
    if (outPriority)
        *outPriority = -1;

    if (!box || !box->box || !docPath || !*docPath)
        return FALSE;

    if (!Process_AreBreakoutRulesEnabled(box->box->name))
        return FALSE;

    if (!box->RuntimePool)
        return FALSE;

    ProgramControl_RuntimeInitMatch(&breakout_document_match);
    ProgramControl_RuntimeMatchDocument(
            &box->RuntimeRuleset,
            scopeName,
            Process_RuntimeMatchImage,
            box->box,
            docPath,
            (ULONG)wcslen(docPath),
            &breakout_document_match);
    if (breakout_document_match.evaluation_failed) {
        box->RuntimeEvaluationFailed = TRUE;
        return FALSE;
    }
    if (!breakout_document_match.matched)
        return FALSE;

    if (breakout_document_match.has_priority) {
        if (outHasPriority)
            *outHasPriority = TRUE;
        if (outPriority)
            *outPriority = (LONG)breakout_document_match.priority;
    }

    return TRUE;
}


//---------------------------------------------------------------------------
// Process_GetBreakoutDocumentTarget
//---------------------------------------------------------------------------

static BOOLEAN Process_GetBreakoutDocumentTarget(
    FORCE_BOX *box, const WCHAR *scopeName, const WCHAR *docPath,
    WCHAR *outTarget, ULONG outTargetCch,
    BOOLEAN *outHasTarget, BOOLEAN *outHasPriority, LONG *outPriority,
    ULONG *outLevel)
{
    SBIE_RT_MATCH breakout_document_match;

    if (!outTarget || outTargetCch == 0)
        return FALSE;

    if (!box || !box->box || !docPath || !*docPath)
        return FALSE;

    if (!Process_AreBreakoutRulesEnabled(box->box->name))
        return FALSE;

    if (!box->RuntimePool)
        return FALSE;

    outTarget[0] = L'\0';
    if (outHasTarget)
        *outHasTarget = FALSE;
    if (outHasPriority)
        *outHasPriority = FALSE;
    if (outPriority)
        *outPriority = -1;
    if (outLevel)
        *outLevel = (ULONG)-1;

    ProgramControl_RuntimeInitMatch(&breakout_document_match);
    ProgramControl_RuntimeMatchDocument(
            &box->RuntimeRuleset,
            scopeName,
            Process_RuntimeMatchImage,
            box->box,
            docPath,
            (ULONG)wcslen(docPath),
            &breakout_document_match);
    if (breakout_document_match.evaluation_failed) {
        box->RuntimeEvaluationFailed = TRUE;
        return FALSE;
    }
    if (!breakout_document_match.matched)
        return FALSE;

    {
    const WCHAR *target_box = NULL;
    if (ProgramControl_RuntimeGetApplicableTargetBox(&breakout_document_match, &target_box)) {
        wcsncpy(outTarget, target_box, outTargetCch - 1);
        outTarget[outTargetCch - 1] = L'\0';
        if (outHasTarget)
            *outHasTarget = TRUE;
    }
    }
    if (outHasPriority)
        *outHasPriority = breakout_document_match.has_priority ? TRUE : FALSE;
    if (outPriority)
        *outPriority = breakout_document_match.has_priority ? (LONG)breakout_document_match.priority : -1;
    if (outLevel)
        *outLevel = (ULONG)breakout_document_match.level;

    return TRUE;
}

static void Process_GetBreakoutDocumentPriorityBest(
    FORCE_BOX *box,
    const WCHAR *primaryScopeName,
    const WCHAR *secondaryScopeName,
    const WCHAR *docPath,
    BOOLEAN *outMatched,
    BOOLEAN *outHasPriority,
    LONG *outPriority)
{
    BOOLEAN matched = FALSE;
    BOOLEAN hasPriority = FALSE;
    LONG priority = -1;

    if (outMatched)
        *outMatched = FALSE;
    if (outHasPriority)
        *outHasPriority = FALSE;
    if (outPriority)
        *outPriority = -1;

    if (!box || !docPath || !*docPath)
        return;

    if (primaryScopeName && *primaryScopeName) {
        matched = Process_GetBreakoutDocumentPriority(box, primaryScopeName, docPath, &hasPriority, &priority);
    }

    if (secondaryScopeName && *secondaryScopeName &&
        (!primaryScopeName || _wcsicmp(primaryScopeName, secondaryScopeName) != 0)) {
        BOOLEAN matched2 = FALSE;
        BOOLEAN hasPriority2 = FALSE;
        LONG priority2 = -1;

        matched2 = Process_GetBreakoutDocumentPriority(box, secondaryScopeName, docPath, &hasPriority2, &priority2);
        if (matched2) {
                if (!matched || ProgramControl_ShouldReplacePriorityWinner(
                    matched ? 1 : 0,
                    hasPriority ? 1 : 0,
                    priority,
                    hasPriority2 ? 1 : 0,
                    priority2)) {
                matched = TRUE;
                hasPriority = hasPriority2;
                priority = priority2;
            }
        }
    }

    if (outMatched)
        *outMatched = matched;
    if (outHasPriority)
        *outHasPriority = hasPriority;
    if (outPriority)
        *outPriority = hasPriority ? priority : -1;
}

static BOOLEAN Process_GetBreakoutDocumentTargetBest(
    FORCE_BOX *box,
    const WCHAR *primaryScopeName,
    const WCHAR *secondaryScopeName,
    const WCHAR *docPath,
    WCHAR *outTarget,
    ULONG outTargetCch)
{
    WCHAR bestTarget[BOXNAME_COUNT] = { 0 };
    BOOLEAN hasBest = FALSE;
    BOOLEAN bestHasTarget = FALSE;
    BOOLEAN bestHasPriority = FALSE;
    LONG bestPriority = -1;
    ULONG bestLevel = (ULONG)-1;

    if (!outTarget || outTargetCch == 0)
        return FALSE;

    outTarget[0] = L'\0';

    if (!box || !docPath || !*docPath)
        return FALSE;

    if (primaryScopeName && *primaryScopeName) {
        BOOLEAN hasTarget1 = FALSE;
        BOOLEAN hasPriority1 = FALSE;
        LONG priority1 = -1;
        ULONG level1 = (ULONG)-1;
        hasBest = Process_GetBreakoutDocumentTarget(
            box,
            primaryScopeName,
            docPath,
            bestTarget,
            BOXNAME_COUNT,
            &hasTarget1,
            &hasPriority1,
            &priority1,
            &level1);
        bestHasTarget = hasTarget1;
        bestHasPriority = hasPriority1;
        bestPriority = priority1;
        bestLevel = level1;
    }

    if (secondaryScopeName && *secondaryScopeName &&
        (!primaryScopeName || _wcsicmp(primaryScopeName, secondaryScopeName) != 0)) {
        WCHAR target2[BOXNAME_COUNT] = { 0 };
        BOOLEAN hasTarget2 = FALSE;
        BOOLEAN hasPriority2 = FALSE;
        LONG priority2 = -1;
        ULONG level2 = (ULONG)-1;
        BOOLEAN has2 = Process_GetBreakoutDocumentTarget(
            box,
            secondaryScopeName,
            docPath,
            target2,
            BOXNAME_COUNT,
            &hasTarget2,
            &hasPriority2,
            &priority2,
            &level2);

        if (has2 && ProgramControl_ShouldReplaceTargetMatch(
            hasBest ? 1 : 0,
            bestHasPriority ? 1 : 0,
            bestPriority,
            bestLevel,
            hasPriority2 ? 1 : 0,
            priority2,
            level2)) {
            hasBest = TRUE;
            bestHasTarget = hasTarget2;
            bestHasPriority = hasPriority2;
            bestPriority = priority2;
            bestLevel = level2;
            if (hasTarget2) {
                wcsncpy(bestTarget, target2, BOXNAME_COUNT - 1);
                bestTarget[BOXNAME_COUNT - 1] = L'\0';
            }
            else {
                bestTarget[0] = L'\0';
            }
        }
    }

    if (hasBest && bestHasTarget) {
        wcsncpy(outTarget, bestTarget, outTargetCch - 1);
        outTarget[outTargetCch - 1] = L'\0';
        return TRUE;
    }

    return FALSE;
}


//---------------------------------------------------------------------------
// Process_CheckAlertFolder
//---------------------------------------------------------------------------


_FX void Process_CheckAlertFolder(
    LIST *boxes, const WCHAR *path, ULONG *IsAlert)
{
    const WCHAR *ptr;
    const WCHAR *name;
    ULONG prefix_len;
    FORCE_BOX *box;

    //
    // make sure we have a proper path
    //

    ptr = wcsrchr(path, L'\\');
    if (ptr && ptr[1])
        prefix_len = (ULONG)(ptr - path);
    else
        prefix_len = 0;
    name = (ptr && ptr[1]) ? ptr + 1 : path;
    //
    // check if the folder is alerted to any box
    //

    box = List_Head(boxes);
    while (box) {

        if (Process_RuntimeMatchAlertFolder(box, name, path, prefix_len)) {
            *IsAlert = 1;
			return;
        }

        box = List_Next(box);
    }
}


//---------------------------------------------------------------------------
// Process_CheckAlertProcess
//---------------------------------------------------------------------------


static _FX void Process_CheckAlertProcess(
    LIST *boxes, const WCHAR *name, const WCHAR* path, ULONG *IsAlert)
{
    FORCE_BOX *box;

    //
    // check if the process name has an alert in any box
    //

    box = List_Head(boxes);
    while (box) {

        if (Process_RuntimeMatchAlertProcess(box, name, path)) {
            *IsAlert = 1;
            return;
        }

        box = List_Next(box);
    }
}

_FX BOX *Process_CheckHostInjectProcess(
    LIST *boxes, const WCHAR *name)
{
    FORCE_BOX *box;

    //
    // check if the process name has an alert in any box
    //

    box = List_Head(boxes);
    while (box) {

        FORCE_PROCESS *process = List_Head(&box->HostInjectProcess);
        while (process) {

            const WCHAR *value = process->value;
            // format: HostInjectProcess=<pgm name>|<service name>
            const WCHAR *image_end = wcschr(value, '|');
            ULONG nImageLen = 0;
            if (image_end)
                nImageLen = (ULONG)(image_end - value);
            if (Process_MatchImage(box->box, value, nImageLen, name, 1)) {

                return box->box;
            }

            process = List_Next(process);
        }

        box = List_Next(box);
    }

    return NULL;
}


//---------------------------------------------------------------------------
// Process_IsBreakoutProcess
//---------------------------------------------------------------------------

#ifdef DRV_BREAKOUT
_FX BOOLEAN Process_IsBreakoutProcess(
    BOX *box, const WCHAR *ImagePath)
{
    NTSTATUS status;
    LIST BreakoutFolder;
    LIST BreakoutProcess;
    WCHAR *ImagePath2 = L"";
    ULONG ImagePath2_len;
    const WCHAR *ImageName = L"";
    BOOLEAN IsBreakout = FALSE;

    //
    // get adjusted image path and image name
    //

    status = Process_TranslateDosToNt(
                                ImagePath, &ImagePath2, &ImagePath2_len);

    if (NT_SUCCESS(status)) {

        ImageName = wcsrchr(ImagePath2, L'\\');
        if (ImageName && ImageName[1])
            ++ImageName;
        else
            status = STATUS_OBJECT_PATH_SYNTAX_BAD;     // random
    }

    if (!NT_SUCCESS(status)) {
        return FALSE;
    }

    //
    // never break out a program from the Sandboxie home directory
    //

    if (wcslen(ImagePath2) > Driver_HomePathNt_Len + 1
        && _wcsnicmp(ImagePath2, Driver_HomePathNt, Driver_HomePathNt_Len) == 0
        && ImagePath2[Driver_HomePathNt_Len] == L'\\') {

        goto finish;
    }

    //
    // init breakout presets
    //

    List_Init(&BreakoutFolder);
    List_Init(&BreakoutProcess);

    Conf_AdjustUseCount(TRUE);

    Process_AddForceFolders(&BreakoutFolder, L"BreakoutFolder", box, box->name);

    Process_AddForceProcesses(&BreakoutProcess, L"BreakoutProcess", box->name);
        
    Conf_AdjustUseCount(FALSE);

    IsBreakout = Process_CheckForceProcessList(box, &BreakoutProcess, ImageName);
    if (!IsBreakout) {
        const WCHAR *ptr;
        ULONG prefix_len;

        ptr = wcsrchr(ImagePath2, L'\\');
        if (ptr && ptr[1])
            prefix_len = (ULONG)(ptr - ImagePath2);
        else
            prefix_len = 0;

        if (prefix_len > 0)
            IsBreakout = Process_CheckForceFolderList(box, &BreakoutFolder, prefix_len, ImagePath2);
    }

    Process_DeleteForceDataFolders(&BreakoutFolder);
    Process_DeleteForceDataProcesses(&BreakoutProcess);

finish:
    Mem_Free(ImagePath2, ImagePath2_len);

    return IsBreakout;
}
#endif

//---------------------------------------------------------------------------
// Process_DfpDelete_Locked
//---------------------------------------------------------------------------


// Caller must hold Process_DfpFcpLock exclusive.
static void Process_DfpDelete_Locked(HANDLE ProcessId)
{
    FORCE_PROCESS_2 *proc;

    if(map_take(&Process_MapDfp, ProcessId, &proc, 0))
        Mem_Free(proc, sizeof(FORCE_PROCESS_2));
}


//---------------------------------------------------------------------------
// Process_DfpInsert
//---------------------------------------------------------------------------


_FX BOOLEAN Process_DfpInsert(HANDLE ParentId, HANDLE ProcessId)
{
    FORCE_PROCESS_2 *proc;
    KIRQL irql;
    BOOLEAN added;

    KeRaiseIrql(APC_LEVEL, &irql);
    ExAcquireResourceExclusiveLite(Process_DfpFcpLock, TRUE);

    Process_DfpDelete_Locked(ProcessId);

    if (ParentId == PROCESS_TERMINATED) {

        proc = Mem_Alloc(Driver_Pool, sizeof(FORCE_PROCESS_2));
        proc->pid = ProcessId;
        proc->silent = FALSE;

        map_insert(&Process_MapDfp, ProcessId, proc, 0);

        added = TRUE;

    } else {

        added = FALSE;

        proc = map_get(&Process_MapDfp, ParentId);
        if (proc) {

            proc = Mem_Alloc(Driver_Pool, sizeof(FORCE_PROCESS_2));
            proc->pid = ProcessId;
            proc->silent = FALSE;

            map_insert(&Process_MapDfp, ProcessId, proc, 0);

            added = TRUE;
        }
    }

    ExReleaseResourceLite(Process_DfpFcpLock);
    KeLowerIrql(irql);

    return added;
}


//---------------------------------------------------------------------------
// Process_DfpDelete
//---------------------------------------------------------------------------


_FX void Process_DfpDelete(HANDLE ProcessId)
{
    KIRQL irql;

    KeRaiseIrql(APC_LEVEL, &irql);
    ExAcquireResourceExclusiveLite(Process_DfpFcpLock, TRUE);

    Process_DfpDelete_Locked(ProcessId);

    ExReleaseResourceLite(Process_DfpFcpLock);
    KeLowerIrql(irql);
}


//---------------------------------------------------------------------------
// Process_DfpCheck
//---------------------------------------------------------------------------


_FX BOOLEAN Process_DfpCheck(HANDLE ProcessId, BOOLEAN *silent)
{
    FORCE_PROCESS_2 *proc;
    KIRQL irql;
    BOOLEAN found = FALSE;

    KeRaiseIrql(APC_LEVEL, &irql);
    ExAcquireResourceExclusiveLite(Process_DfpFcpLock, TRUE);

    proc = map_get(&Process_MapDfp, ProcessId);
    if (proc) {

        if (*silent)
            proc->silent = TRUE;
        else
            *silent = proc->silent;

        found = TRUE;
    }

    ExReleaseResourceLite(Process_DfpFcpLock);
    KeLowerIrql(irql);

    return found;
}


//---------------------------------------------------------------------------
// Process_FcpDelete_Locked
//---------------------------------------------------------------------------


// Caller must hold Process_DfpFcpLock exclusive.
static void Process_FcpDelete_Locked(HANDLE ProcessId)
{
    FORCE_PROCESS_3 *proc;

    if(map_take(&Process_MapFcp, ProcessId, &proc, 0))
        Mem_Free(proc, sizeof(FORCE_PROCESS_3));
}


//---------------------------------------------------------------------------
// Process_FcpInsert
//---------------------------------------------------------------------------


_FX VOID Process_FcpInsert(HANDLE ProcessId, const WCHAR* boxname)
{
    FORCE_PROCESS_3 *proc;
    KIRQL irql;

    //
    // called by Session_Api_ForceChildren.  Serialized by Process_DfpFcpLock
    // (see Process_DfpInsert).
    //

    KeRaiseIrql(APC_LEVEL, &irql);
    ExAcquireResourceExclusiveLite(Process_DfpFcpLock, TRUE);

    Process_FcpDelete_Locked(ProcessId);

    proc = Mem_Alloc(Driver_Pool, sizeof(FORCE_PROCESS_3));
    proc->pid = ProcessId;
    wmemcpy(proc->boxname, boxname, BOXNAME_COUNT);

    map_insert(&Process_MapFcp, ProcessId, proc, 0);

    ExReleaseResourceLite(Process_DfpFcpLock);
    KeLowerIrql(irql);
}


//---------------------------------------------------------------------------
// Process_FcpDelete
//---------------------------------------------------------------------------


_FX void Process_FcpDelete(HANDLE ProcessId)
{
    KIRQL irql;

    KeRaiseIrql(APC_LEVEL, &irql);
    ExAcquireResourceExclusiveLite(Process_DfpFcpLock, TRUE);

    Process_FcpDelete_Locked(ProcessId);

    ExReleaseResourceLite(Process_DfpFcpLock);
    KeLowerIrql(irql);
}


//---------------------------------------------------------------------------
// Process_FcpCheck
//---------------------------------------------------------------------------


_FX BOOLEAN Process_FcpCheck(HANDLE ProcessId, WCHAR* boxname)
{
    FORCE_PROCESS_3 *proc;
    KIRQL irql;
    BOOLEAN found = FALSE;

    KeRaiseIrql(APC_LEVEL, &irql);
    ExAcquireResourceExclusiveLite(Process_DfpFcpLock, TRUE);

    proc = map_get(&Process_MapFcp, ProcessId);
    if (proc) {

        if(boxname)
            wmemcpy(boxname, proc->boxname, BOXNAME_COUNT);

        found = TRUE;
    }

    ExReleaseResourceLite(Process_DfpFcpLock);
    KeLowerIrql(irql);

    return found;
}


//---------------------------------------------------------------------------
// Process_MatchForceChildrenRule
//---------------------------------------------------------------------------


_FX BOOLEAN Process_MatchForceChildrenRule(
    BOX *box, const WCHAR *parent_name, const WCHAR *parent_path,
    BOOLEAN *outHasPriority, LONG *outPriority, BOOLEAN *evaluationFailed)
{
    LIST boxes;
    FORCE_ALERT_POOL alert_pool;
    FORCE_BOX *force_box;
    BOOLEAN matched = FALSE;

    *evaluationFailed = FALSE;
    if (outHasPriority)
        *outHasPriority = FALSE;
    if (outPriority)
        *outPriority = -1;

    if (!box || !box->sid || !parent_name || !*parent_name || !parent_path || !*parent_path)
        return FALSE;

    Process_CreateForceData(&boxes, box->sid, box->session_id, &alert_pool, box->name);

    force_box = List_Head(&boxes);
    while (force_box) {
        if (force_box->box->name_len == box->name_len
                && _wcsicmp(force_box->box->name, box->name) == 0) {
            matched = Process_RuntimeMatchForceProcess(
                force_box,
                parent_name,
                parent_path,
                TRUE,
                outHasPriority,
                outPriority);
            *evaluationFailed = force_box->RuntimeEvaluationFailed;
            break;
        }

        force_box = List_Next(force_box);
    }

    Process_DeleteForceData(&boxes, &alert_pool);
    return matched;
}


//---------------------------------------------------------------------------
// Process_FcpCheck
//---------------------------------------------------------------------------


_FX BOOLEAN Process_CheckMoTW(const WCHAR *path)
{
    NTSTATUS status;
    UNICODE_STRING uni;
    OBJECT_ATTRIBUTES objattrs;
    IO_STATUS_BLOCK MyIoStatusBlock;
    WCHAR* adsPath = NULL;
    ULONG adsPath_len = 0;
    const WCHAR ads_suffix[] = L":Zone.Identifier";
    HANDLE handle = NULL;
    //CHAR buffer[512] = {0};
    
    if (!path)
        return FALSE;

    adsPath_len = (wcslen(path) + 1) * sizeof(WCHAR) + sizeof(ads_suffix);
    adsPath = Mem_Alloc(Driver_Pool, adsPath_len);
    if (!adsPath)
        return FALSE;
    wcscpy(adsPath, path);
    wcscat(adsPath, ads_suffix);
    
    RtlInitUnicodeString(&uni, adsPath);
    InitializeObjectAttributes(&objattrs,
        &uni, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);

    status = ZwCreateFile(
        &handle,
        FILE_GENERIC_READ,      // DesiredAccess
        &objattrs,
        &MyIoStatusBlock,
        NULL,                   // AllocationSize
        0,                      // FileAttributes
        FILE_SHARE_READ,        // ShareAccess
        FILE_OPEN,              // CreateDisposition
        FILE_NON_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT,
        NULL, 0);               // EaBuffer, EaLength
    if (!NT_SUCCESS(status))
        goto finish;

    /*status = ZwReadFile(
        handle,
        NULL, NULL, NULL,
        &MyIoStatusBlock,
        buffer,
        sizeof(buffer) - 1,
        NULL,
        NULL);

    if (!NT_SUCCESS(status))
        goto finish;

    buffer[MyIoStatusBlock.Information] = '\0'; // null-terminate
    DbgPrint("ADS content: %s\n", buffer);

    status = STATUS_NOT_FOUND;*/
    
finish:
    if (handle)
        ZwClose(handle);

    if (adsPath)
        Mem_Free(adsPath, adsPath_len);

    return NT_SUCCESS(status);
}