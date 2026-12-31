/*
 * Copyright 2004-2020 Sandboxie Holdings, LLC 
 * Copyright 2020-2021 David Xanatos, xanasoft.com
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
// Process
//---------------------------------------------------------------------------

#include "dll.h"

#include <windows.h>
#include <stdio.h>
#include "dll.h"
#include "common/win32_ntddk.h"
#include "advapi.h"
#include "core/svc/ServiceWire.h"
#include "core/svc/UserWire.h"
#include "core/drv/api_defs.h"
#include "msgs/msgs.h"
#include "common/my_version.h"
#include "common/str_util.h"
#include "common/program_control_rule.h"
#include "common/program_control_runtime.h"

//---------------------------------------------------------------------------
// Functions
//---------------------------------------------------------------------------

static BOOL Proc_CreateProcessInternalW(
    HANDLE hToken,
    const WCHAR *lpApplicationName,
    WCHAR *lpCommandLine,
    LPSECURITY_ATTRIBUTES lpProcessAttributes,
    LPSECURITY_ATTRIBUTES lpThreadAttributes,
    BOOL bInheritHandles,
    ULONG dwCreationFlags,
    void *lpEnvironment,
    void *lpCurrentDirectory,
    LPSTARTUPINFOW lpStartupInfo,
    LPPROCESS_INFORMATION lpProcessInformation,
    HANDLE *hNewToken);

static BOOL Proc_UpdateProcThreadAttribute(
	_Inout_ LPPROC_THREAD_ATTRIBUTE_LIST lpAttributeList,
	_In_ DWORD dwFlags,
	_In_ DWORD_PTR Attribute,
	_In_reads_bytes_opt_(cbSize) PVOID lpValue,
	_In_ SIZE_T cbSize,
	_Out_writes_bytes_opt_(cbSize) PVOID lpPreviousValue,
	_In_opt_ PSIZE_T lpReturnSize);

static BOOL Proc_SetProcessMitigationPolicy(
    _In_ PROCESS_MITIGATION_POLICY MitigationPolicy,
    _In_reads_bytes_(dwLength) PVOID lpBuffer,
    _In_ SIZE_T dwLength);

static BOOL WINAPI Proc_GetProcessMitigationPolicy(
    _In_ HANDLE hProcess,
    _In_ PROCESS_MITIGATION_POLICY MitigationPolicy,
    _Out_writes_bytes_(dwLength) PVOID lpBuffer,
    _In_ SIZE_T dwLength);

static BOOL Proc_CreateAppContainerToken(
    HANDLE TokenHandle,
    PSECURITY_CAPABILITIES SecurityCapabilities,
    PHANDLE OutToken);

static BOOLEAN Proc_IsBroadGroupSid(void *Sid);

static NTSTATUS Proc_NtCreateLowBoxToken(
    PHANDLE TokenHandle,
    HANDLE ExistingTokenHandle,
    ACCESS_MASK DesiredAccess,
    POBJECT_ATTRIBUTES ObjectAttributes,
    PSID PackageSid,
    ULONG CapabilityCount,
    PSID_AND_ATTRIBUTES Capabilities,
    ULONG HandleCount,
    HANDLE *Handles);

static BOOL Proc_AlternateCreateProcess(
    const WCHAR *lpApplicationName, WCHAR *lpCommandLine,
    void *lpCurrentDirectory, LPPROCESS_INFORMATION lpProcessInformation,
    BOOL *ReturnValue);

static BOOL Proc_CreateProcessInternalW_Impersonate(HANDLE TokenHandle);

/*static BOOL Proc_CreateProcessInternalW_3(
    HANDLE TokenHandle, WCHAR *cmd, WCHAR *dir, ULONG creation_flags,
    LPSTARTUPINFOW StartupInfo, LPPROCESS_INFORMATION ProcessInformation);*/

static WCHAR *Proc_SelectCurrentDirectory(const WCHAR *lpCurrentDirectory);

static void Proc_QuoteCommandLine_XP(
    THREAD_DATA *TlsData, const WCHAR *CommandLine, const WCHAR *ImagePath);

static _FX void Proc_FixBatchCommandLine(
    THREAD_DATA *TlsData, const WCHAR *CommandLine, const WCHAR *ImagePath);

static void Proc_StoreImagePath(THREAD_DATA *TlsData, HANDLE FileHandle);

static NTSTATUS Proc_LdrQueryImageFileExecutionOptionsEx(
    PUNICODE_STRING SubKey,
    PCWSTR ValueName,
    ULONG Type,
    PVOID Buffer,
    ULONG BufferSize,
    PULONG ReturnedLength,
    BOOLEAN Wow64);

static NTSTATUS Proc_RtlCreateProcessParametersEx(
    void *ProcessParameters,
    UNICODE_STRING *ImagePathName,
    UNICODE_STRING *DllPath,
    UNICODE_STRING *CurrentDirectory,
    UNICODE_STRING *CommandLine,
    void *Environment,
    UNICODE_STRING *WindowTitle,
    UNICODE_STRING *DesktopInfo,
    UNICODE_STRING *ShellInfo,
    UNICODE_STRING *RuntimeData,
    void *UnknownParameter11);

static NTSTATUS Proc_NtCreateUserProcess(
    _Out_ PHANDLE ProcessHandle,
    _Out_ PHANDLE ThreadHandle,
    _In_ ACCESS_MASK ProcessDesiredAccess,
    _In_ ACCESS_MASK ThreadDesiredAccess,
    _In_opt_ POBJECT_ATTRIBUTES ProcessObjectAttributes,
    _In_opt_ POBJECT_ATTRIBUTES ThreadObjectAttributes,
    _In_ ULONG ProcessFlags, // PROCESS_CREATE_FLAGS_*
    _In_ ULONG ThreadFlags, // THREAD_CREATE_FLAGS_*
    _In_opt_ PVOID ProcessParameters, // PRTL_USER_PROCESS_PARAMETERS
    _Inout_ PPS_CREATE_INFO CreateInfo,
    _In_opt_ PPS_ATTRIBUTE_LIST AttributeList);

static BOOL Proc_CreateProcessWithTokenW(
    HANDLE hToken,
    ULONG dwLogonFlags,
    void *lpApplicationName,
    void *lpCommandLine,
    ULONG dwCreationFlags,
    void *lpEnvironment,
    void *lpCurrentDirectory,
    LPSTARTUPINFOW lpStartupInfo,
    LPPROCESS_INFORMATION lpProcessInformation);

static UINT Proc_WinExec(LPCSTR lpCmdLine, UINT uCmdShow);

static void Proc_ExitProcess(UINT ExitCode);

static BOOLEAN Proc_CheckMailer(const WCHAR *ImagePath, BOOLEAN IsBoxedPath);

static BOOLEAN Proc_IsSoftwareUpdateW(const WCHAR *path);

static BOOLEAN Proc_CheckBreakoutProcessInList(
    const WCHAR *imageName, const WCHAR *appPath, const WCHAR *boxname, BOOLEAN allowTargeted);

static BOOLEAN Proc_CheckBreakoutFolderInList(
    const WCHAR *appPath, const WCHAR *boxname, BOOLEAN allowTargeted);

static BOOLEAN Proc_CheckBreakoutDocumentInList(
    const WCHAR *docPath, ULONG docPathLen, const WCHAR *imageName, const WCHAR *boxname,
    BOOLEAN *evaluationFailed);

static BOOLEAN Proc_CheckBreakoutDocumentArg(
    const WCHAR *docPath,
    ULONG docPathLen,
    const WCHAR *createdImage,
    const WCHAR *boxname,
    const WCHAR *currentDirectory,
    BOOLEAN *denyBreakout);

static BOOLEAN Proc_IsBreakoutCandidate(
    const WCHAR *appPath, const WCHAR *boxname, BOOLEAN allowTargeted);

static BOOLEAN Proc_ShouldIgnoreBreakout(void);

static void Proc_SetLaunchContextFromPath(
    const WCHAR *exePath,
    WCHAR *launchPathBuf,
    ULONG launchPathBufCch,
    WCHAR *createdImageBuf,
    ULONG createdImageBufCch,
    const WCHAR **outLaunchPath,
    const WCHAR **outCreatedImage);

static BOOLEAN Proc_TryBreakoutDocumentCandidate(
    const WCHAR *arg,
    ULONG arg_len,
    const WCHAR *caller_dir,
    const WCHAR *created_image,
    const WCHAR *launch_path);

static int Proc_BreakoutMatchImage(const WCHAR *pattern, const WCHAR *imageName, void *context);

static void Proc_AdjustBreakoutProcessRule(WCHAR *value, void *context);

static void Proc_AdjustBreakoutFolderRule(WCHAR *value, void *context);

static void Proc_AdjustBreakoutDocumentRule(WCHAR *value, void *context);

static BOOLEAN Proc_RuntimeCompileSettingAdjusted(
    SBIE_RT_RULESET *ruleset,
    const WCHAR *setting,
    const WCHAR *value,
    int useRuleExtensions,
    BreakoutAdjustRuleFn adjustRule,
    void *adjustContext);

static BOOLEAN Proc_LoadRuntimeRulesetForSetting(
    const WCHAR *boxname,
    const WCHAR *setting,
    int useRuleExtensions,
    BreakoutAdjustRuleFn adjustRule,
    void *adjustContext,
    SBIE_RT_RULESET *ruleset);

static BOOLEAN Proc_RuntimeMatchAllowedTarget(const SBIE_RT_MATCH *match, BOOLEAN allowTargeted);

//static BOOLEAN Proc_IsProcessRunning(const WCHAR *ImageToFind);

#ifndef _WIN64
static BOOLEAN Proc_IsSplWow64(
    const WCHAR *lpApplicationName, const WCHAR *lpCommandLine,
    LPPROCESS_INFORMATION lpProcessInformation);
#endif

static HRESULT Proc_RunSetupCommandW(
    HWND hWnd,
    const WCHAR *szCmdName,
    const WCHAR *szInfSection,
    const WCHAR *szDir,
    const WCHAR *szTitle,
    HANDLE *phEXE,
    ULONG dwFlags,
    void *pvReserved);

static BOOLEAN Proc_IsForcedElevation(
    const WCHAR *lpCommandLine,
    const WCHAR *lpCurrentDirectory,
    LPPROCESS_INFORMATION lpProcessInformation);

static NTSTATUS Proc_NtSetInformationProcess(
    HANDLE ProcessHandle, ULONG InfoClass, void *Info, ULONG InfoLength);

static NTSTATUS Proc_NtQueryInformationProcess(
    HANDLE ProcessHandle, PROCESSINFOCLASS ProcessInformationClass, PVOID ProcessInformation, ULONG ProcessInformationLength, PULONG ReturnLength);

static NTSTATUS Proc_NtCreateProcessEx(
    HANDLE *ProcessHandle, ACCESS_MASK DesiredAccess,
    OBJECT_ATTRIBUTES *ObjectAttributes, HANDLE *ParentProcessHandle,
    BOOLEAN InheritHandles, HANDLE SectionHandle, HANDLE DebugPort,
    HANDLE ExceptionPort, ULONG  UnknownExtraParameter);

extern NTSTATUS File_GetName(
    HANDLE RootDirectory, UNICODE_STRING *ObjectName,
    WCHAR **OutTruePath, WCHAR **OutCopyPath, ULONG *OutFlags);

//---------------------------------------------------------------------------


typedef BOOL (*P_CreateProcessInternal)(
    HANDLE hToken,
    const void *lpApplicationName,
    void *lpCommandLine,
    LPSECURITY_ATTRIBUTES lpProcessAttributes,
    LPSECURITY_ATTRIBUTES lpThreadAttributes,
    BOOL bInheritHandles,
    ULONG dwCreationFlags,
    void *lpEnvironment,
    void *lpCurrentDirectory,
    void *lpStartupInfo,
    LPPROCESS_INFORMATION lpProcessInformation,
    HANDLE *hNewToken);

typedef BOOL (*P_CreateProcessWithTokenW)(
    HANDLE hToken,
    ULONG dwLogonFlags,
    const void *lpApplicationName,
    void *lpCommandLine,
    ULONG dwCreationFlags,
    void *lpEnvironment,
    void *lpCurrentDirectory,
    void *lpStartupInfo,
    LPPROCESS_INFORMATION lpProcessInformation);

typedef NTSTATUS (*P_LdrQueryImageFileExecutionOptionsEx)(
    PUNICODE_STRING SubKey,
    PCWSTR ValueName,
    ULONG Type,
    PVOID Buffer,
    ULONG BufferSize,
    PULONG ReturnedLength,
    BOOLEAN Wow64);

typedef NTSTATUS (*P_RtlCreateProcessParametersEx)(
    void *ProcessParameters,
    UNICODE_STRING *ImagePathName,
    UNICODE_STRING *DllPath,
    UNICODE_STRING *CurrentDirectory,
    UNICODE_STRING *CommandLine,
    void *Environment,
    UNICODE_STRING *WindowTitle,
    UNICODE_STRING *DesktopInfo,
    UNICODE_STRING *ShellInfo,
    UNICODE_STRING *RuntimeData,
    void *UnknownParameter11);

typedef NTSTATUS (*P_NtCreateUserProcess)(
    _Out_ PHANDLE ProcessHandle,
    _Out_ PHANDLE ThreadHandle,
    _In_ ACCESS_MASK ProcessDesiredAccess,
    _In_ ACCESS_MASK ThreadDesiredAccess,
    _In_opt_ POBJECT_ATTRIBUTES ProcessObjectAttributes,
    _In_opt_ POBJECT_ATTRIBUTES ThreadObjectAttributes,
    _In_ ULONG ProcessFlags, // PROCESS_CREATE_FLAGS_*
    _In_ ULONG ThreadFlags, // THREAD_CREATE_FLAGS_*
    _In_opt_ PVOID ProcessParameters, // PRTL_USER_PROCESS_PARAMETERS
    _Inout_ PPS_CREATE_INFO CreateInfo,
    _In_opt_ PPS_ATTRIBUTE_LIST AttributeList);

typedef void (*P_ExitProcess)(UINT ExitCode);

typedef UINT (*P_WinExec)(LPCSTR lpCmdLine, UINT uCmdShow);

typedef HRESULT (*P_RunSetupCommandW)(
    HWND hWnd,
    const WCHAR *szCmdName,
    const WCHAR *szInfSection,
    const WCHAR *szDir,
    const WCHAR *szTitle,
    HANDLE *phEXE,
    ULONG dwFlags,
    void *pvReserved);

typedef BOOL(*P_GetTokenInformation)(
    _In_ HANDLE TokenHandle,
    _In_ TOKEN_INFORMATION_CLASS TokenInformationClass,
    _Out_writes_bytes_to_opt_(TokenInformationLength, *ReturnLength) LPVOID TokenInformation,
    _In_ DWORD TokenInformationLength,
    _Out_ PDWORD ReturnLength);

typedef BOOL(*P_SetTokenInformation)(
	_In_ HANDLE TokenHandle,
	_In_ TOKEN_INFORMATION_CLASS TokenInformationClass,
	_In_reads_bytes_(TokenInformationLength) LPVOID TokenInformation,
	_In_ DWORD TokenInformationLength);

typedef BOOL(*P_AddAccessAllowedAceEx)(
	_Inout_ PACL pAcl,
	_In_ DWORD dwAceRevision,
	_In_ DWORD AccessMask,
	_In_ PSID pSid);

typedef BOOL(*P_GetLengthSid)(
	_In_ _Post_readable_byte_size_(return) PSID pSid);

typedef BOOL(*P_UpdateProcThreadAttribute)(
	_Inout_ LPPROC_THREAD_ATTRIBUTE_LIST lpAttributeList,
	_In_ DWORD dwFlags,
	_In_ DWORD_PTR Attribute,
	_In_reads_bytes_opt_(cbSize) PVOID lpValue,
	_In_ SIZE_T cbSize,
	_Out_writes_bytes_opt_(cbSize) PVOID lpPreviousValue,
	_In_opt_ PSIZE_T lpReturnSize);

typedef BOOL (*P_SetProcessMitigationPolicy)(
    _In_ PROCESS_MITIGATION_POLICY MitigationPolicy,
    _In_reads_bytes_(dwLength) PVOID lpBuffer,
    _In_ SIZE_T dwLength);

typedef BOOL (WINAPI *P_GetProcessMitigationPolicy)(
    _In_ HANDLE hProcess,
    _In_ PROCESS_MITIGATION_POLICY MitigationPolicy,
    _Out_writes_bytes_(dwLength) PVOID lpBuffer,
    _In_ SIZE_T dwLength);

typedef BOOL(*P_CreateAppContainerToken)(
    HANDLE TokenHandle,
    PSECURITY_CAPABILITIES SecurityCapabilities,
    PHANDLE OutToken);


//---------------------------------------------------------------------------


static P_CreateProcessInternal      __sys_CreateProcessInternalW    = NULL;

static P_CreateProcessWithTokenW    __sys_CreateProcessWithTokenW   = NULL;

static P_LdrQueryImageFileExecutionOptionsEx
                                    __sys_LdrQueryImageFileExecutionOptionsEx = NULL;

static P_RtlCreateProcessParametersEx
                                    __sys_RtlCreateProcessParametersEx = NULL;

static P_NtCreateUserProcess        __sys_NtCreateUserProcess       = NULL;

static P_ExitProcess                __sys_ExitProcess               = NULL;

static P_WinExec                    __sys_WinExec                   = NULL;

static P_RunSetupCommandW           __sys_RunSetupCommandW          = NULL;

static P_NtSetInformationProcess    __sys_NtSetInformationProcess   = NULL;
       P_NtQueryInformationProcess  __sys_NtQueryInformationProcess = NULL;

static P_NtCreateProcessEx          __sys_NtCreateProcessEx         = NULL;

static P_GetTokenInformation        __sys_GetTokenInformation       = NULL;
/*static P_SetTokenInformation        __sys_SetTokenInformation		= NULL;

static P_AddAccessAllowedAceEx      __sys_AddAccessAllowedAceEx		= NULL;

static P_GetLengthSid				__sys_GetLengthSid				= NULL;*/

static P_UpdateProcThreadAttribute	__sys_UpdateProcThreadAttribute = NULL;

static P_SetProcessMitigationPolicy	__sys_SetProcessMitigationPolicy = NULL;

static P_GetProcessMitigationPolicy  __sys_GetProcessMitigationPolicy = NULL;

static P_CreateAppContainerToken    __sys_CreateAppContainerToken   = NULL;

static P_NtCreateLowBoxToken        __sys_NtCreateLowBoxToken       = NULL;

//---------------------------------------------------------------------------
// Variables
//---------------------------------------------------------------------------


static HANDLE Proc_LastCreatedProcessHandle = NULL;

static BOOL     g_boolWasWerFaultLastProcess = FALSE;

//BOOL            Dll_ElectronWorkaround = FALSE;


//---------------------------------------------------------------------------
// Proc_Init
//---------------------------------------------------------------------------


_FX BOOLEAN Proc_Init(void)
{
    HMODULE module = Dll_Ntdll;

    P_CreateProcessInternal CreateProcessInternalW;
    ANSI_STRING ansi;
    NTSTATUS status;

    //Dll_ElectronWorkaround = Config_GetSettingsForImageName_bool(L"UseElectronWorkaround", FALSE);

    //
    // if launched by Start.exe as a boxed service, capture and clear the
    // service-name environment variable so child processes cannot inherit it
    //

    if ((Dll_ProcessFlags & (SBIE_FLAG_PARENT_WAS_START_EXE |
                             SBIE_FLAG_PROCESS_IS_START_EXE |
                             SBIE_FLAG_IMAGE_FROM_SBIE_DIR)) == SBIE_FLAG_PARENT_WAS_START_EXE) {

        static const WCHAR *ServiceName_EnvVar = ENV_VAR_PFX L"SERVICE_NAME";
        ULONG name_len = GetEnvironmentVariableW(ServiceName_EnvVar, NULL, 0);
        if (name_len) {
            if (name_len > 1) {
                WCHAR *svc_name = Dll_Alloc(name_len * sizeof(WCHAR));
                if (GetEnvironmentVariableW(ServiceName_EnvVar, svc_name, name_len))
                    Dll_BoxedServiceName = svc_name;
                else
                    Dll_Free(svc_name);
            }
            SetEnvironmentVariableW(ServiceName_EnvVar, NULL);

            if (Dll_BoxedServiceName &&
                Config_GetSettingsForImageName_bool(L"FakeServiceParent", TRUE)) {

                Dll_ServicesProcessId = SysInfo_GetServicesProcessId();
            }
        }
    }

    //
    // abort if we should not hook any process creation functions
    //

    if (Dll_SkipHook(L"createproc"))
        return TRUE;

    //
    // processes that call CreateProcessAsUser will fail if we don't
    // intercept and fake success for NtSetInformationProcess
    //

    SBIEDLL_HOOK(Proc_,NtSetInformationProcess);

    SBIEDLL_HOOK(Proc_,NtQueryInformationProcess);

    if (Dll_OsBuild >= 14942) // Windows 10
        SbieDll_DisableCHPE();

    //
    // RtlCreateProcessParameters
    //

    if (Dll_OsBuild >= 6000) {

        P_RtlCreateProcessParametersEx RtlCreateProcessParametersEx =
            (P_RtlCreateProcessParametersEx) GetProcAddress(
                Dll_Ntdll, "RtlCreateProcessParametersEx");
        SBIEDLL_HOOK(Proc_,RtlCreateProcessParametersEx);

        P_NtCreateUserProcess NtCreateUserProcess =
            (P_NtCreateUserProcess) GetProcAddress(
                Dll_Ntdll, "NtCreateUserProcess");
        SBIEDLL_HOOK(Proc_,NtCreateUserProcess);
    }

    //
    // Kernel32 stuff
    //

    module = Dll_KernelBase;

    //
    // UpdateProcThreadAttribute
    //

	// fix for chrome 86+
	if (Dll_OsBuild >= 7600) {
		void* UpdateProcThreadAttribute = NULL;
		RtlInitString(&ansi, "UpdateProcThreadAttribute");
		status = LdrGetProcedureAddress(
			Dll_KernelBase, &ansi, 0, (void **)&UpdateProcThreadAttribute);
		if (NT_SUCCESS(status))
			SBIEDLL_HOOK(Proc_, UpdateProcThreadAttribute);
	}

    //
    // SetProcessMitigationPolicy
    //

    // fix for SBIE2303 Could not hook ... (33, 1655) due to mitigation policies
    if (Dll_OsBuild >= 8400)    // win8
    {
        void* SetProcessMitigationPolicy = NULL;
        RtlInitString(&ansi, "SetProcessMitigationPolicy");
        status = LdrGetProcedureAddress(
            Dll_KernelBase, &ansi, 0, (void**)&SetProcessMitigationPolicy);
        if (NT_SUCCESS(status))
            SBIEDLL_HOOK(Proc_, SetProcessMitigationPolicy);

        if (Config_GetSettingsForImageName_bool(L"FakeProcessMitigations", FALSE)) {
            void* GetProcessMitigationPolicy = NULL;
            RtlInitString(&ansi, "GetProcessMitigationPolicy");
            status = LdrGetProcedureAddress(
                Dll_KernelBase, &ansi, 0, (void**)&GetProcessMitigationPolicy);
            if (NT_SUCCESS(status)) {
                SBIEDLL_HOOK(Proc_, GetProcessMitigationPolicy);
            }
        }
    }

    //
    // When not in Compartment mode, Windows AppContainer isolation is not supported
    // hook the CreateAppContainerToken and return a regular token
    // we hook CreateAppContainerToken rather than NtCreateLowBoxToken
    // as we don't want CreateAppContainerToken to fail when
    // \Sessions\*\AppContainerNamedObjects\* is not open
    //

    if (!Dll_CompartmentMode)
    if (Dll_OsBuild >= 9600) // Windows 8.1 and later
    {
        void* CreateAppContainerToken = NULL;
        RtlInitString(&ansi, "CreateAppContainerToken");
        status = LdrGetProcedureAddress(
            Dll_KernelBase, &ansi, 0, (void**)&CreateAppContainerToken);
        if (NT_SUCCESS(status))
            SBIEDLL_HOOK(Proc_, CreateAppContainerToken);

        //
        // hooking CreateAppContainerToken alone leaves a gap: sandbox
        // libraries like the ones in Firefox and Chromium call
        // NtCreateLowBoxToken directly and never go through it, so
        // neutralize that entry point as well
        //

        void* NtCreateLowBoxToken = NULL;
        RtlInitString(&ansi, "NtCreateLowBoxToken");
        status = LdrGetProcedureAddress(
            Dll_Ntdll, &ansi, 0, (void**)&NtCreateLowBoxToken);
        if (NT_SUCCESS(status))
            SBIEDLL_HOOK(Proc_, NtCreateLowBoxToken);
    }

    //
    // CreateProcessInternal
    //

    RtlInitString(&ansi, "CreateProcessInternalW");

    if (Dll_OsBuild >= 7600) {
        status = LdrGetProcedureAddress(
            Dll_KernelBase, &ansi, 0, (void **)&CreateProcessInternalW);
    } else
        status = STATUS_UNSUCCESSFUL;

    if (! NT_SUCCESS(status)) {
        status = LdrGetProcedureAddress(
            Dll_Kernel32, &ansi, 0, (void **)&CreateProcessInternalW);
    }

    SBIEDLL_HOOK(Proc_,CreateProcessInternalW);

    //
    // ExitProcess
    //

    if (Dll_ImageType == DLL_IMAGE_SERVICE_MODEL_REG) {

        SBIEDLL_HOOK(Proc_,ExitProcess);
    }

    //
    // WinExec
    //

    SBIEDLL_HOOK(Proc_,WinExec);

    //
    // NtCreateProcessEx
    //

    //if (Dll_OsBuild >= 9600) {

    //    P_NtCreateProcessEx NtCreateProcessEx =
    //        (P_NtCreateProcessEx) GetProcAddress(
    //            Dll_Ntdll, "NtCreateProcessEx");

    //    SBIEDLL_HOOK(Proc_,NtCreateProcessEx);
    //}

    return TRUE;
}


//---------------------------------------------------------------------------
// SbieDll_DisableCHPE
//---------------------------------------------------------------------------


_FX BOOLEAN SbieDll_DisableCHPE(void)
{
    HMODULE module = Dll_Ntdll;

    P_LdrQueryImageFileExecutionOptionsEx LdrQueryImageFileExecutionOptionsEx =
        (P_LdrQueryImageFileExecutionOptionsEx) GetProcAddress(
            Dll_Ntdll, "LdrQueryImageFileExecutionOptionsEx");
    SBIEDLL_HOOK(Proc_, LdrQueryImageFileExecutionOptionsEx);

    return TRUE;
}


//---------------------------------------------------------------------------
// Proc_Init_AdvApi
//---------------------------------------------------------------------------


_FX BOOLEAN Proc_Init_AdvApi(HMODULE module)
{
    if (Dll_OsBuild < 17677 && Dll_OsBuild >= 6000) { // before RS5

        P_CreateProcessWithTokenW CreateProcessWithTokenW =
            (P_CreateProcessWithTokenW) GetProcAddress(
                module, "CreateProcessWithTokenW");

        SBIEDLL_HOOK(Proc_,CreateProcessWithTokenW);
    }

    __sys_GetTokenInformation = (P_GetTokenInformation) GetProcAddress(module, "GetTokenInformation");
	/*__sys_SetTokenInformation = (P_SetTokenInformation) GetProcAddress(module, "SetTokenInformation");

	__sys_AddAccessAllowedAceEx = (P_AddAccessAllowedAceEx) GetProcAddress(module, "AddAccessAllowedAceEx");

	__sys_GetLengthSid = (P_GetLengthSid) GetProcAddress(module, "GetLengthSid");*/

    return TRUE;
}

_FX void SetTokenDefaultDaclToProcess(HANDLE hToken, HANDLE hProcess)
{
    DWORD dwTokenInfoLen = 0;
    DWORD dwTokenInfoLenReturn = 0;
    PTOKEN_DEFAULT_DACL pTokenInfo = NULL;

    // Use hToken's default DACL on the process's security descriptor
    if (__sys_GetTokenInformation && hToken && hProcess) {

        __sys_GetTokenInformation(hToken, TokenDefaultDacl, NULL, 0, &dwTokenInfoLen);

        if (dwTokenInfoLen) {

            pTokenInfo = Dll_Alloc(dwTokenInfoLen);

            if (pTokenInfo) {

                if (__sys_GetTokenInformation(hToken, TokenDefaultDacl, pTokenInfo, dwTokenInfoLen, &dwTokenInfoLenReturn)) {

                    if (pTokenInfo && pTokenInfo->DefaultDacl) {

                        if (__sys_SetSecurityInfo) {

                            if (ERROR_SUCCESS != __sys_SetSecurityInfo(hProcess, SE_KERNEL_OBJECT, DACL_SECURITY_INFORMATION,
                                NULL, NULL, pTokenInfo->DefaultDacl, NULL)) {

                                // OutputDebugStringW(L"__sys_SetSecurityInfo failed\n");
                            }
                        }
                    }
                }
                else {

                    //OutputDebugStringW(L"__sys_GetTokenInformation failed\n");
                }

                Dll_Free(pTokenInfo);
            }
        }
        else {
            // OutputDebugStringW(L"Invalid parameter\n");
        }
    }
}


//---------------------------------------------------------------------------
// Proc_UpdateProcThreadAttribute
//---------------------------------------------------------------------------


_FX BOOL Proc_UpdateProcThreadAttribute(
	_Inout_ LPPROC_THREAD_ATTRIBUTE_LIST lpAttributeList,
	_In_ DWORD dwFlags,
	_In_ DWORD_PTR Attribute,
	_In_reads_bytes_opt_(cbSize) PVOID lpValue,
	_In_ SIZE_T cbSize,
	_Out_writes_bytes_opt_(cbSize) PVOID lpPreviousValue,
	_In_opt_ PSIZE_T lpReturnSize)
{
	// fix for Chrome 86+
	// when the PROC_THREAD_ATTRIBUTE_JOB_LIST is set, the call CreateProcessAsUserW -> CreateProcessInternalW -> NtCreateProcess 
	// fails with an access denied error, so we need to block this attribute from being set
	// if(Dll_ImageType == DLL_IMAGE_GOOGLE_CHROME)
    if (Attribute == 0x0002000d) //PROC_THREAD_ATTRIBUTE_JOB_LIST
    {
        extern BOOLEAN SysInfo_CanUseJobs;
        extern BOOLEAN SysInfo_UseSbieJob;
        if (!SysInfo_CanUseJobs && SysInfo_UseSbieJob)
            return TRUE;
    }

	// some mitigation flags break SbieDll.dll Injection, so we disable them
	if (Attribute == 0x00020007) //PROC_THREAD_ATTRIBUTE_MITIGATION_POLICY
	{
		DWORD64* policy_value_1 = cbSize >= sizeof(DWORD64) ? lpValue : NULL;
		//DWORD64* policy_value_2 = cbSize >= sizeof(DWORD64) * 2 ? &((DWORD64*)lpValue)[1] : NULL;

		if (policy_value_1 != NULL)
		{
			*policy_value_1 &= ~(0x00000001ui64 << 44); // PROCESS_CREATION_MITIGATION_POLICY_BLOCK_NON_MICROSOFT_BINARIES_ALWAYS_ON;
			//*policy_value_1 |= (0x00000002ui64 << 44); // PROCESS_CREATION_MITIGATION_POLICY_BLOCK_NON_MICROSOFT_BINARIES_ALWAYS_OFF
		}
	}

    //
    // Swallowing this attribute is how AppContainer isolation used to be
    // suppressed outside compartment mode.  It was never free: a caller that
    // asks for an AppContainer child usually also builds that child's token
    // with every group marked deny-only, because the package sid is what
    // grants such a token access.  Take the AppContainer away and the token
    // cannot match a single ACE - it fails to open even \KnownDlls.
    //
    // The box now carries AppContainer ACEs (Driver_InitPublicSecurity and
    // Secure_InitSecurityDescriptors), so FakeAppContainerToken=n can pass the
    // attribute through and let the child be a real AppContainer in the box.
    // That is measurably worse though, so it stays off by default: the hang is
    // fixed either way, but with a real AppContainer Firefox leaves its codec
    // table reporting HEVC as playable where the host says it is not, and
    // AppContainer isolation is no longer suppressed.  Chrome and MSEdge never
    // set this attribute inside a box at all, so the setting only affects
    // Firefox.
    //
    // In compartment mode the setting is deliberately not consulted at all:
    // that is the one mode where real AppContainer isolation is supported, so
    // the attribute must always pass through.  It could not be honoured there
    // anyway - the CreateAppContainerToken and NtCreateLowBoxToken hooks are
    // not installed in compartment mode (see Proc_Init), so swallowing the
    // attribute would leave the child holding a real LowBox token without the
    // matching process attribute.
    //

    if (!Dll_CompartmentMode)
    if (Config_GetSettingsForImageName_bool(L"FakeAppContainerToken", TRUE)) // see UserEnv_CreateAppContainerProfile
    if (Attribute == 0x00020009 //PROC_THREAD_ATTRIBUTE_SECURITY_CAPABILITIES
     || Attribute == 0x0002000f)    //PROC_THREAD_ATTRIBUTE_ALL_APPLICATION_PACKAGES_POLICY
    {
        //SECURITY_CAPABILITIES* sc = lpValue;
        return TRUE;
    }

	return __sys_UpdateProcThreadAttribute(lpAttributeList, dwFlags, Attribute, lpValue, cbSize, lpPreviousValue, lpReturnSize);
}


//---------------------------------------------------------------------------
// Proc_SetProcessMitigationPolicy
//---------------------------------------------------------------------------


_FX BOOL Proc_SetProcessMitigationPolicy(
    _In_ PROCESS_MITIGATION_POLICY MitigationPolicy,
    _In_reads_bytes_(dwLength) PVOID lpBuffer,
    _In_ SIZE_T dwLength)
{
    // fix for SBIE2303 Could not hook ... (33, 1655)
    // This Mitigation Policy breaks our ability to hook functions once its enabled,
    // As we need to be able to hook them we prevent the activation of this policy.
    if (MitigationPolicy == ProcessDynamicCodePolicy)
        return TRUE;

    return __sys_SetProcessMitigationPolicy(MitigationPolicy, lpBuffer, dwLength);
}


//---------------------------------------------------------------------------
// Proc_GetProcessMitigationPolicy
//---------------------------------------------------------------------------


_FX BOOL WINAPI Proc_GetProcessMitigationPolicy(
    _In_ HANDLE hProcess,
    _In_ PROCESS_MITIGATION_POLICY MitigationPolicy,
    _Out_writes_bytes_(dwLength) PVOID lpBuffer,
    _In_ SIZE_T dwLength)
{
    BOOL result = __sys_GetProcessMitigationPolicy(
        hProcess, MitigationPolicy, lpBuffer, dwLength);

    if (result && hProcess == NtCurrentProcess()
            && lpBuffer && dwLength >= sizeof(ULONG)) {
        ULONG *flags = (ULONG *)lpBuffer;

        // Only the reported flags change; Windows mitigation enforcement is unchanged.
        if (MitigationPolicy == ProcessDynamicCodePolicy)
            *flags = (*flags & ~7u) | 1u;
        else if (MitigationPolicy == ProcessExtensionPointDisablePolicy)
            *flags |= 1u;
    }

    return result;
}


//---------------------------------------------------------------------------
// Proc_IsBroadGroupSid
//---------------------------------------------------------------------------


//
// The groups that make an ordinary token able to reach ordinary objects:
// Everyone, Users, Authenticated Users and INTERACTIVE.  These are the same
// ones the Chromium sandbox keeps enabled for its own USER_LIMITED level.
//

_FX BOOLEAN Proc_IsBroadGroupSid(void *Sid)
{
    static UCHAR WorldSid[12] = {
        1, 1, 0,0,0,0,0,1,                  // S-1-1-
        SECURITY_WORLD_RID, 0, 0, 0 };      //      0
    static UCHAR InteractiveSid[12] = {
        1, 1, 0,0,0,0,0,5,                  // S-1-5-
        SECURITY_INTERACTIVE_RID, 0, 0, 0 };//      4
    static UCHAR AuthUsersSid[12] = {
        1, 1, 0,0,0,0,0,5,                  // S-1-5-
        SECURITY_AUTHENTICATED_USER_RID, 0, 0, 0 };  // 11
    static UCHAR UsersSid[16] = {
        1, 2, 0,0,0,0,0,5,                  // S-1-5-
        0x20, 0, 0, 0,                      //      32-
        0x21, 2, 0, 0 };                    //         545

    if (! Sid)
        return FALSE;

    return RtlEqualSid(Sid, WorldSid)
        || RtlEqualSid(Sid, InteractiveSid)
        || RtlEqualSid(Sid, AuthUsersSid)
        || RtlEqualSid(Sid, UsersSid);
}


//---------------------------------------------------------------------------
// Proc_CreateAppContainerToken
//---------------------------------------------------------------------------


_FX BOOL Proc_CreateAppContainerToken(
    HANDLE TokenHandle,
    PSECURITY_CAPABILITIES SecurityCapabilities,
    PHANDLE OutToken)
{
    BOOL ret = FALSE;

    //
    // Starting with MSEdge 112.x the use of a restricted token as a stand in for a appcontainer token 
    // does no longer work, hence when we detect MSEdge we used a copy of our regular token instead.
    //
    // That was this bug: the stand-in disabled *every* group, which left a
    // token nothing but its own user SID speaks for - see below.  Now that it
    // keeps the broad groups enabled the stand-in works for MSEdge as well
    // (measured), so prefer the more restricted token for everything and
    // default this off.
    //
    // Set UnRestrictAppContainerToken=y to hand out a plain duplicate of the
    // regular token instead.
    //

    if (Config_GetSettingsForImageName_bool(L"UnRestrictAppContainerToken", FALSE)) {

        OBJECT_ATTRIBUTES objattrs;
        SECURITY_QUALITY_OF_SERVICE QoS;

        InitializeObjectAttributes(&objattrs, NULL, 0, NULL, NULL);
        QoS.Length = sizeof(SECURITY_QUALITY_OF_SERVICE);
        QoS.ImpersonationLevel = SecurityIdentification;
        QoS.ContextTrackingMode = SECURITY_STATIC_TRACKING;
        QoS.EffectiveOnly = FALSE;
        objattrs.SecurityQualityOfService = &QoS;

        NTSTATUS status = NtDuplicateToken(TokenHandle, MAXIMUM_ALLOWED, &objattrs, FALSE, TokenPrimary, OutToken);
        ret = NT_SUCCESS(status);
    }
    else {

        //SID_IDENTIFIER_AUTHORITY NtAuthority = {SECURITY_NT_AUTHORITY};
        //SID_AND_ATTRIBUTES Sids[3];
        //typedef BOOL (WINAPI *P_AllocateAndInitializeSid)(_In_ PSID_IDENTIFIER_AUTHORITY pIdentifierAuthority,
        //    _In_ BYTE nSubAuthorityCount, _In_ DWORD nSubAuthority0, _In_ DWORD nSubAuthority1, _In_ DWORD nSubAuthority2, _In_ DWORD nSubAuthority3, 
        //    _In_ DWORD nSubAuthority4, _In_ DWORD nSubAuthority5, _In_ DWORD nSubAuthority6, _In_ DWORD nSubAuthority7, _Outptr_ PSID* pSid );
        //
        //HMODULE advapi_dll = LoadLibrary(L"advapi32.dll");
        //P_AllocateAndInitializeSid __sys_AllocateAndInitializeSid = (P_AllocateAndInitializeSid)GetProcAddress(advapi_dll, "AllocateAndInitializeSid");
        //__sys_AllocateAndInitializeSid(&NtAuthority, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &dropSids[0].Sid)

        HANDLE hTokenReal;
        if (NT_SUCCESS(NtOpenProcessToken(NtCurrentProcess(), MAXIMUM_ALLOWED, &hTokenReal))) {

            if (!__sys_CreateRestrictedToken) {
                *OutToken = hTokenReal;
                return TRUE;
            }

            ULONG returnLength = 0;
            BYTE Buffer[0x400]; // we need less than 0x200 in pracis
            if (NT_SUCCESS(NtQueryInformationToken(hTokenReal, TokenGroups, Buffer, sizeof(Buffer), &returnLength))) {
                PTOKEN_GROUPS Groups = (PTOKEN_GROUPS)Buffer;
                ULONG GroupCount = Groups->GroupCount;

                //
                // Disabling *every* group leaves a token that nothing but its
                // own user SID speaks for, and next to nothing is ACL'd to a
                // bare user SID - such a token cannot open even \KnownDlls, so
                // a child launched with it dies with STATUS_ACCESS_DENIED
                // before SbieDll is injected, and the parent waits forever for
                // a worker that never answers.  The real AppContainer token we
                // are standing in for would have been served by its package
                // SID; we have none, so keep the broad groups enabled instead.
                // This is what broke Firefox's media CDM process, and very
                // likely what MSEdge 112+ ran into as well.
                //
                // Set KeepBroadGroupsInAppContainerToken=n for the old
                // behaviour of disabling every group.
                //

                if (Config_GetSettingsForImageName_bool(
                            L"KeepBroadGroupsInAppContainerToken", TRUE)) {

                    ULONG i, n;
                    for (i = 0, n = 0; i < GroupCount; ++i) {
                        if (Proc_IsBroadGroupSid(Groups->Groups[i].Sid))
                            continue;
                        Groups->Groups[n++] = Groups->Groups[i];
                    }
                    GroupCount = n;
                }

                ret = __sys_CreateRestrictedToken(hTokenReal, DISABLE_MAX_PRIVILEGE, GroupCount, Groups->Groups, 0, NULL, 0, NULL, OutToken);
            }
            NtClose(hTokenReal);
        }
    }

    return ret;
}


//---------------------------------------------------------------------------
// Proc_NtCreateLowBoxToken
//---------------------------------------------------------------------------


_FX NTSTATUS Proc_NtCreateLowBoxToken(
    PHANDLE TokenHandle,
    HANDLE ExistingTokenHandle,
    ACCESS_MASK DesiredAccess,
    POBJECT_ATTRIBUTES ObjectAttributes,
    PSID PackageSid,
    ULONG CapabilityCount,
    PSID_AND_ATTRIBUTES Capabilities,
    ULONG HandleCount,
    HANDLE *Handles)
{
    //
    // Outside of compartment mode Windows AppContainer isolation is not
    // supported, see the CreateAppContainerToken hook in Proc_Init.  That hook
    // alone leaves a gap: sandbox libraries such as the ones in Firefox and
    // Chromium call NtCreateLowBoxToken directly and never go through it.
    // Hand out a duplicate of the token the caller passed in, which is the
    // same end result the CreateAppContainerToken hook produces.
    //
    // Set NeutralizeLowBoxToken=n to let the original call through.
    //

    if (Config_GetSettingsForImageName_bool(L"NeutralizeLowBoxToken", TRUE)) {

        OBJECT_ATTRIBUTES objattrs;
        SECURITY_QUALITY_OF_SERVICE QoS;

        InitializeObjectAttributes(&objattrs, NULL, 0, NULL, NULL);
        QoS.Length = sizeof(SECURITY_QUALITY_OF_SERVICE);
        QoS.ImpersonationLevel = SecurityIdentification;
        QoS.ContextTrackingMode = SECURITY_STATIC_TRACKING;
        QoS.EffectiveOnly = FALSE;
        objattrs.SecurityQualityOfService = &QoS;

        return NtDuplicateToken(
            ExistingTokenHandle, DesiredAccess ? DesiredAccess : MAXIMUM_ALLOWED,
            &objattrs, FALSE, TokenPrimary, TokenHandle);
    }

    return __sys_NtCreateLowBoxToken(
        TokenHandle, ExistingTokenHandle, DesiredAccess, ObjectAttributes,
        PackageSid, CapabilityCount, Capabilities, HandleCount, Handles);
}


//---------------------------------------------------------------------------
// SbieDll_FindArgumentEnd
//---------------------------------------------------------------------------


_FX const WCHAR* SbieDll_FindArgumentEnd(const WCHAR* arguments)
{
    //
    // when supplying: "aaaa \"bb cc\"ddd\"e\\"f\" gg hh \\"ii \"jjjj kkkk"
    // to an application for (int i = 0; i < argc; i++) printf("%s\n", argv[i]); gives:
    // "aaaa", "bb ccddde\"f", "gg", "hh", "\"ii", "jjjj kkkk"
    // here we exactly replicate this parsing scheme
    //

    const WCHAR* ptr = arguments;
    BOOLEAN inq = FALSE;
    BOOLEAN esc = FALSE;
    for (; *ptr != L'\0'; ptr++) {
        if (esc) 
            esc = FALSE;
        else {
            if (*ptr == L'\\') {
                esc = TRUE;
                continue;
            }
            if (*ptr == L'\"') {
                inq = !inq;
                continue;
            }
        }
        if (!inq && (*ptr == L' ' || *ptr == L'\t'))
            break;
    }
    return ptr;
}

static BOOLEAN Proc_CheckBreakoutProcessInList(
    const WCHAR *imageName, const WCHAR *appPath, const WCHAR *boxname, BOOLEAN allowTargeted)
{
    BOOLEAN use_rule_extensions;
    POOL *pool;
    SBIE_RT_RULESET ruleset;
    SBIE_RT_MATCH process_match;
    SBIE_RT_MATCH children_match;
    SBIE_RT_MATCH breakout_match;
    BOOLEAN result = FALSE;

    if (!imageName || !*imageName || !appPath || !*appPath)
        return FALSE;

    use_rule_extensions = SbieApi_QueryConfBool(boxname, L"UseForceBreakoutRuleExtensions", FALSE) ? TRUE : FALSE;

    pool = Pool_Create();
    if (!pool)
        return FALSE;

    ProgramControl_RuntimeInitRuleset(&ruleset, pool);
    if (Proc_LoadRuntimeRulesetForSetting(
            boxname,
            L"BreakoutProcess",
            use_rule_extensions ? 1 : 0,
            Proc_AdjustBreakoutProcessRule,
            NULL,
            &ruleset)) {
        ProgramControl_RuntimeInitMatch(&process_match);
        ProgramControl_RuntimeInitMatch(&children_match);
        ProgramControl_RuntimeInitMatch(&breakout_match);

        if (ProgramControl_RuntimeMatchProcess(
                &ruleset,
                imageName,
                appPath,
                Proc_BreakoutMatchImage,
                NULL,
                &process_match,
                &children_match,
                &breakout_match)) {
            result = Proc_RuntimeMatchAllowedTarget(&breakout_match, allowTargeted);
        }
    }

    ProgramControl_RuntimeFreeRuleset(&ruleset);
    Pool_Delete(pool);
    return result;
}

static BOOLEAN Proc_CheckBreakoutFolderInList(
    const WCHAR *appPath, const WCHAR *boxname, BOOLEAN allowTargeted)
{
    const WCHAR *lpProgram;
    ULONG appDirLen;
    BOOLEAN use_rule_extensions;
    POOL *pool;
    SBIE_RT_RULESET ruleset;
    SBIE_RT_MATCH force_match;
    SBIE_RT_MATCH breakout_match;
    BOOLEAN result = FALSE;

    if (!appPath || !*appPath)
        return FALSE;

    lpProgram = wcsrchr(appPath, L'\\');
    if (!lpProgram || lpProgram <= appPath)
        return FALSE;

    appDirLen = (ULONG)(lpProgram - appPath);
    use_rule_extensions = SbieApi_QueryConfBool(boxname, L"UseForceBreakoutRuleExtensions", FALSE) ? TRUE : FALSE;

    pool = Pool_Create();
    if (!pool)
        return FALSE;

    ProgramControl_RuntimeInitRuleset(&ruleset, pool);
    if (Proc_LoadRuntimeRulesetForSetting(
            boxname,
            L"BreakoutFolder",
            use_rule_extensions ? 1 : 0,
            Proc_AdjustBreakoutFolderRule,
            NULL,
            &ruleset)) {
        ProgramControl_RuntimeInitMatch(&force_match);
        ProgramControl_RuntimeInitMatch(&breakout_match);

        // Use the calling process image (Dll_ImageName) for image-scope matching.
        // The caller is the parent launching the target, so folder scope must
        // reflect who is launching, not what is being launched.
        if (ProgramControl_RuntimeMatchFolder(
                &ruleset,
                Dll_ImageName,
                Proc_BreakoutMatchImage,
                NULL,
                appPath,
                appDirLen,
                &force_match,
                &breakout_match)) {
            result = Proc_RuntimeMatchAllowedTarget(&breakout_match, allowTargeted);
        }
    }

    ProgramControl_RuntimeFreeRuleset(&ruleset);
    Pool_Delete(pool);
    return result;
}

static int Proc_BreakoutMatchImage(const WCHAR *pattern, const WCHAR *imageName, void *context)
{
    return SbieDll_MatchImage(pattern, imageName, NULL) ? 1 : 0;
}

static void Proc_AdjustBreakoutProcessRule(WCHAR *value, void *context)
{
    if (value && *value != L'*' && ProgramControl_RuleLooksLikePath(value))
        SbieDll_TranslateNtToDosPath(value);
}

static void Proc_AdjustBreakoutFolderRule(WCHAR *value, void *context)
{
    ProgramControl_TrimTrailingBackslashes(value);
    if (*value != L'*')
        SbieDll_TranslateNtToDosPath(value);
}

static void Proc_AdjustBreakoutDocumentRule(WCHAR *value, void *context)
{
    (void)context;
    if (value && *value != L'*')
        SbieDll_TranslateNtToDosPath(value);
}

static BOOLEAN Proc_IsBreakoutCandidate(
    const WCHAR *appPath, const WCHAR *boxname, BOOLEAN allowTargeted)
{
    const WCHAR *lpProgram;

    if (!appPath || !*appPath)
        return FALSE;

    lpProgram = wcsrchr(appPath, L'\\');
    if (!lpProgram || ProgramControl_IsPathInHome(appPath))
        return FALSE;

    return (Proc_CheckBreakoutProcessInList(lpProgram + 1, appPath, boxname, allowTargeted)
        || Proc_CheckBreakoutFolderInList(appPath, boxname, allowTargeted));
}

static BOOLEAN Proc_CheckBreakoutDocumentInList(
    const WCHAR *docPath, ULONG docPathLen, const WCHAR *imageName, const WCHAR *boxname,
    BOOLEAN *evaluationFailed)
{
    BOOLEAN use_rule_extensions;
    POOL *pool;
    SBIE_RT_RULESET ruleset;
    SBIE_RT_MATCH match;
    BOOLEAN result = FALSE;

    if (evaluationFailed)
        *evaluationFailed = FALSE;

    if (!docPath || !*docPath || !imageName || !*imageName)
        return FALSE;

    use_rule_extensions = SbieApi_QueryConfBool(boxname, L"UseForceBreakoutRuleExtensions", FALSE) ? TRUE : FALSE;

    pool = Pool_Create();
    if (!pool) {
        if (evaluationFailed)
            *evaluationFailed = TRUE;
        return FALSE;
    }

    ProgramControl_RuntimeInitRuleset(&ruleset, pool);
    if (Proc_LoadRuntimeRulesetForSetting(
            boxname,
            L"BreakoutDocument",
            use_rule_extensions ? 1 : 0,
            Proc_AdjustBreakoutDocumentRule,
            NULL,
            &ruleset)) {
        ProgramControl_RuntimeInitMatch(&match);
        result = ProgramControl_RuntimeMatchDocument(
            &ruleset,
            imageName,
            Proc_BreakoutMatchImage,
            NULL,
            docPath,
            docPathLen,
            &match) ? TRUE : FALSE;
        if (evaluationFailed && match.evaluation_failed)
            *evaluationFailed = TRUE;
    }
    else if (evaluationFailed)
        *evaluationFailed = TRUE;

    ProgramControl_RuntimeFreeRuleset(&ruleset);
    Pool_Delete(pool);
    return result;
}

static WCHAR *Proc_ResolveDocumentPath(const WCHAR *path, const WCHAR *currentDirectory)
{
    WCHAR *input = NULL;
    WCHAR *directory = NULL;
    WCHAR *trueDirectory = NULL;
    WCHAR *ntDirectory = NULL;
    WCHAR *combined = NULL;
    WCHAR *resolved = NULL;
    const WCHAR *base;
    const WCHAR *suffix;
    const WCHAR *drive;
    const SIZE_T maxChars = (ULONG)-1 / sizeof(WCHAR);
    SIZE_T prefixLen;
    SIZE_T suffixLen;
    SIZE_T directoryLen;
    SIZE_T pathLen = wcslen(path);
    DWORD size;
    DWORD length;
    BOOLEAN hasDrive;

    if (pathLen >= maxChars)
        goto finish;
    input = Dll_Alloc((ULONG)((pathLen + 1) * sizeof(WCHAR)));
    if (!input)
        goto finish;
    wcscpy(input, path);
    for (SIZE_T i = 0; i < pathLen; ++i) {
        if (input[i] == L'/')
            input[i] = L'\\';
    }

    hasDrive = pathLen >= 2 && input[1] == L':' &&
        ((input[0] >= L'A' && input[0] <= L'Z') || (input[0] >= L'a' && input[0] <= L'z'));
    if ((hasDrive && input[2] == L'\\') || (input[0] == L'\\' && input[1] == L'\\'))
        goto resolve;

    if (currentDirectory && *currentDirectory) {
        directoryLen = wcslen(currentDirectory);
        if (directoryLen >= maxChars)
            goto finish;
        size = (DWORD)(directoryLen + 1);
    }
    else
        size = GetCurrentDirectoryW(0, NULL);
    if (!size || size > maxChars)
        goto finish;
    directory = Dll_Alloc((ULONG)(size * sizeof(WCHAR)));
    if (!directory)
        goto finish;
    if (currentDirectory && *currentDirectory)
        wcscpy(directory, currentDirectory);
    else {
        length = GetCurrentDirectoryW(size, directory);
        if (!length || length >= size)
            goto finish;
    }
    for (WCHAR *p = directory; *p; ++p) {
        if (*p == L'/')
            *p = L'\\';
    }

    // Use the logical launch drive, not the drive storing its sandbox copy.
    ntDirectory = File_TranslateDosToNtPath(directory);
    if (!ntDirectory)
        goto finish;
    base = directory;
    if (_wcsnicmp(ntDirectory, Dll_BoxFilePath, Dll_BoxFilePathLen) == 0 ||
        (Dll_BoxFileRawPath && _wcsnicmp(ntDirectory, Dll_BoxFileRawPath, Dll_BoxFileRawPathLen) == 0)) {
        trueDirectory = File_GetTruePathForBoxedPath(directory, TRUE);
        if (!trueDirectory)
            goto finish;
        base = trueDirectory;
    }

    prefixLen = wcslen(base);
    suffix = input;
    drive = base;
    if (prefixLen >= 6 && _wcsnicmp(base, L"\\\\?\\", 4) == 0 && base[5] == L':')
        drive = base + 4;
    if (input[0] == L'\\') {
        suffix = input + 1;
        if (drive[0] && drive[1] == L':')
            prefixLen = (drive - base) + 2;
        else if (base[0] == L'\\' && base[1] == L'\\') {
            const WCHAR *server = base + 2;
            const WCHAR *share;
            const WCHAR *end;
            if (_wcsnicmp(base, L"\\\\?\\UNC\\", 8) == 0)
                server = base + 8;
            share = wcschr(server, L'\\');
            if (!share || !share[1])
                goto finish;
            end = wcschr(share + 1, L'\\');
            prefixLen = end ? (SIZE_T)(end - base) : wcslen(base);
        }
        else
            goto finish;
    }
    else if (hasDrive) {
        if (!drive[0] || drive[1] != L':' || _wcsnicmp(drive, input, 1) != 0)
            goto resolve; // Let Windows resolve the inherited per-drive current directory.
        suffix = input + 2;
    }

    suffixLen = wcslen(suffix);
    if (prefixLen > maxChars - 2 || suffixLen > maxChars - prefixLen - 2)
        goto finish;
    combined = Dll_Alloc((ULONG)((prefixLen + suffixLen + 2) * sizeof(WCHAR)));
    if (!combined)
        goto finish;
    wmemcpy(combined, base, prefixLen);
    combined[prefixLen] = L'\\';
    wcscpy(combined + prefixLen + 1, suffix);

resolve:
    size = GetFullPathNameW(combined ? combined : input, 0, NULL, NULL);
    if (!size || size > maxChars)
        goto finish;
    resolved = Dll_Alloc((ULONG)(size * sizeof(WCHAR)));
    if (!resolved)
        goto finish;
    length = GetFullPathNameW(combined ? combined : input, size, resolved, NULL);
    if (!length || length >= size) {
        Dll_Free(resolved);
        resolved = NULL;
    }

finish:
    if (combined)
        Dll_Free(combined);
    if (ntDirectory)
        Dll_Free(ntDirectory);
    if (trueDirectory)
        Dll_Free(trueDirectory);
    if (directory)
        Dll_Free(directory);
    if (input)
        Dll_Free(input);
    return resolved;
}


static BOOLEAN Proc_CheckBreakoutDocumentArg(
    const WCHAR *docPath,
    ULONG docPathLen,
    const WCHAR *createdImage,
    const WCHAR *boxname,
    const WCHAR *currentDirectory,
    BOOLEAN *denyBreakout)
{
    const WCHAR *matchImage;
    const WCHAR *protocolColon;
    const WCHAR *pathSeparator;
    WCHAR *docMatchPath;
    WCHAR *ntDocPath = NULL;
    WCHAR *readPath = NULL;
    BOOLEAN result = FALSE;
    BOOLEAN documentMatched;
    BOOLEAN fileSystemPath = FALSE;
    BOOLEAN evaluationFailed = FALSE;

    if (denyBreakout)
        *denyBreakout = FALSE;

    if (!docPath || !*docPath || !docPathLen || !boxname)
        return FALSE;

    matchImage = (createdImage && *createdImage) ? createdImage : Dll_ImageName;
    if (!matchImage || !*matchImage)
        return FALSE;

    docMatchPath = Dll_Alloc((docPathLen + 1) * sizeof(WCHAR));
    if (!docMatchPath) {
        if (denyBreakout)
            *denyBreakout = TRUE;
        return FALSE;
    }

    wmemcpy(docMatchPath, docPath, docPathLen);
    docMatchPath[docPathLen] = L'\0';

    // Keep protocol arguments out of filesystem resolution.
    protocolColon = wcschr(docMatchPath, L':');
    pathSeparator = wcspbrk(docMatchPath, L"\\/");
    fileSystemPath = !protocolColon || (pathSeparator && pathSeparator < protocolColon) ||
        (docPathLen >= 2 && docMatchPath[1] == L':' &&
         ((docMatchPath[0] >= L'A' && docMatchPath[0] <= L'Z') ||
          (docMatchPath[0] >= L'a' && docMatchPath[0] <= L'z'))) ||
        docMatchPath[0] == L'\\';

    if (denyBreakout &&
        ((docPathLen >= 3 &&
          ((docMatchPath[0] >= L'A' && docMatchPath[0] <= L'Z') ||
           (docMatchPath[0] >= L'a' && docMatchPath[0] <= L'z')) &&
          docMatchPath[1] == L':' && (docMatchPath[2] == L'\\' || docMatchPath[2] == L'/')) ||
         (docPathLen >= 2 &&
          ((docMatchPath[0] == L'\\' && docMatchPath[1] == L'\\') ||
           (docMatchPath[0] == L'/' && docMatchPath[1] == L'/'))))) {
        fileSystemPath = TRUE;
        for (ULONG i = 0; i < docPathLen; ++i) {
            if (docMatchPath[i] == L'/')
                docMatchPath[i] = L'\\';
        }
        ntDocPath = File_TranslateDosToNtPath(docMatchPath);

        if (ntDocPath &&
            (_wcsnicmp(ntDocPath, Dll_BoxFilePath, Dll_BoxFilePathLen) == 0 ||
             (Dll_BoxFileRawPath && _wcsnicmp(ntDocPath, Dll_BoxFileRawPath, Dll_BoxFileRawPathLen) == 0))) {
            WCHAR *trueDocPath = File_GetTruePathForBoxedPath(docMatchPath, TRUE);
            if (!trueDocPath) {
                *denyBreakout = TRUE;
                goto finish;
            }
            Dll_Free(docMatchPath);
            docMatchPath = trueDocPath;
            docPathLen = (ULONG)wcslen(docMatchPath);
            Dll_Free(ntDocPath);
            ntDocPath = File_TranslateDosToNtPath(docMatchPath);
        }
        else {
            // Preserve the existing document match text for non-copy arguments.
            wmemcpy(docMatchPath, docPath, docPathLen);
        }
    }

    result = Proc_CheckBreakoutDocumentInList(docMatchPath, docPathLen, matchImage, boxname,
        denyBreakout ? &evaluationFailed : NULL);
    documentMatched = result;
    if (denyBreakout && !documentMatched && !evaluationFailed && Dll_ImageName &&
        _wcsicmp(matchImage, Dll_ImageName) != 0) {
        documentMatched = Proc_CheckBreakoutDocumentInList(docMatchPath, docPathLen, Dll_ImageName, boxname,
            &evaluationFailed);
    }

    if (denyBreakout) {
        if (evaluationFailed)
            *denyBreakout = TRUE;
        else if (documentMatched && fileSystemPath) {
            readPath = Proc_ResolveDocumentPath(docMatchPath, currentDirectory);
            if (!readPath) {
                *denyBreakout = TRUE;
                goto finish;
            }
            if (ntDocPath)
                Dll_Free(ntDocPath);
            ntDocPath = File_TranslateDosToNtPath(readPath);
            // Follow the caller's normal read routing: a selected copy stays local.
            // OpenFilePath and similar rules may select the host file instead.
            HANDLE hDoc = CreateFileW(readPath, GENERIC_READ,
                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
            if (hDoc != INVALID_HANDLE_VALUE) {
                BOOLEAN isBoxedPath = FALSE;
                NTSTATUS status = SbieDll_GetHandlePath(hDoc, NULL, &isBoxedPath);
                CloseHandle(hDoc);
                if (!NT_SUCCESS(status) || isBoxedPath)
                    *denyBreakout = TRUE;
            }
            else if (!ntDocPath)
                *denyBreakout = TRUE;
            else {
                ULONG error = RtlNtStatusToDosError(File_QueryFileAttributes(ntDocPath, NULL, NULL, NULL));
                if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND || error == ERROR_INVALID_DRIVE)
                    *denyBreakout = TRUE;
            }
        }
    }

finish:
    if (readPath)
        Dll_Free(readPath);
    if (ntDocPath)
        Dll_Free(ntDocPath);
    Dll_Free(docMatchPath);
    return result;
}

static BOOLEAN Proc_RuntimeMatchAllowedTarget(const SBIE_RT_MATCH *match, BOOLEAN allowTargeted)
{
    if (!match || !match->matched)
        return FALSE;

    if (!allowTargeted &&
        ProgramControl_RuntimeGetApplicableTargetBox(match, NULL))
        return FALSE;

    return TRUE;
}

static BOOLEAN Proc_RuntimeCompileSettingAdjusted(
    SBIE_RT_RULESET *ruleset,
    const WCHAR *setting,
    const WCHAR *value,
    int useRuleExtensions,
    BreakoutAdjustRuleFn adjustRule,
    void *adjustContext)
{
    WCHAR parseBuf[CONF_LINE_LEN];
    WCHAR compileBuf[CONF_LINE_LEN];
    SBIE_PROGRAM_RULE_KIND ruleKind = SBIE_RULE_KIND_NONE;
    SBIE_NORMALIZED_RULE rule;
    WCHAR *parseValue = parseBuf;
    size_t baseOffset;
    size_t suffixOffset;
    WCHAR *compileBase;
    WCHAR *compileSep;

    if (!ruleset || !setting || !value || !*value)
        return FALSE;

    wcscpy_s(parseBuf, ARRAYSIZE(parseBuf), value);
    wcscpy_s(compileBuf, ARRAYSIZE(compileBuf), value);

    if (!ProgramControl_GetRuleKindForSetting(setting, &ruleKind))
        return FALSE;

    if (ruleKind != SBIE_RULE_KIND_PROCESS || _wcsicmp(setting, L"BreakoutProcess") == 0) {
        parseValue = ProgramControl_ParseImageScopeInPlace(parseBuf, NULL, NULL, NULL, NULL);
        if (!parseValue)
            return FALSE;
    }

    if (!ProgramControl_ParseRuleExtensionsInPlace(parseValue, &rule, useRuleExtensions))
        return FALSE;

    if (adjustRule) {
        baseOffset = (size_t)(rule.base_rule - parseBuf);
        compileBase = compileBuf + baseOffset;
        compileSep = wcschr(compileBase, L'|');
        if (compileSep) {
            if (wcscpy_s(parseBuf, ARRAYSIZE(parseBuf), compileSep) != 0)
                return FALSE;
            *compileSep = L'\0';
        }

        adjustRule(compileBase, adjustContext);

        if (compileSep) {
            compileSep = compileBase + wcslen(compileBase);
            suffixOffset = (size_t)(compileSep - compileBuf);
            if (suffixOffset >= ARRAYSIZE(compileBuf) ||
                wcscpy_s(compileSep, ARRAYSIZE(compileBuf) - suffixOffset, parseBuf) != 0)
                return FALSE;
        }
    }

    return ProgramControl_RuntimeCompileSetting(
        ruleset, setting, compileBuf, useRuleExtensions) ? TRUE : FALSE;
}

static BOOLEAN Proc_LoadRuntimeRulesetForSetting(
    const WCHAR *boxname,
    const WCHAR *setting,
    int useRuleExtensions,
    BreakoutAdjustRuleFn adjustRule,
    void *adjustContext,
    SBIE_RT_RULESET *ruleset)
{
    WCHAR buf[CONF_LINE_LEN];
    ULONG index = 0;

    if (!setting || !*setting || !ruleset)
        return FALSE;

    while (1) {
        NTSTATUS status;

        if (_wcsicmp(setting, L"BreakoutFolder") == 0 ||
            _wcsicmp(setting, L"BreakoutDocument") == 0)
            status = SbieApi_QueryConf(boxname, setting, index, buf, sizeof(buf) - 16 * sizeof(WCHAR));
        else
            status = SbieApi_QueryConfAsIs(boxname, setting, index, buf, sizeof(buf) - sizeof(WCHAR));

        ++index;
        if (!NT_SUCCESS(status)) {
            if (status == STATUS_BUFFER_TOO_SMALL)
                continue;
            break;
        }

        if (!Proc_RuntimeCompileSettingAdjusted(
                ruleset,
                setting,
                buf,
                useRuleExtensions,
                adjustRule,
                adjustContext)) {
            return FALSE;
        }
    }

    return TRUE;
}

static BOOLEAN Proc_ShouldIgnoreBreakout(void)
{
    WCHAR value[16];
    DWORD len = GetEnvironmentVariable(L"SBIE_RUN_SANDBOXED_IGNORE_BREAKOUT", value, ARRAYSIZE(value));

    if (len == 0 || len >= ARRAYSIZE(value))
        return FALSE;

    if (value[0] == L'1')
        return TRUE;
    if (_wcsicmp(value, L"y") == 0 ||
        _wcsicmp(value, L"yes") == 0 ||
        _wcsicmp(value, L"true") == 0)
        return TRUE;

    return FALSE;
}

static void Proc_SetLaunchContextFromPath(
    const WCHAR *exePath,
    WCHAR *launchPathBuf,
    ULONG launchPathBufCch,
    WCHAR *createdImageBuf,
    ULONG createdImageBufCch,
    const WCHAR **outLaunchPath,
    const WCHAR **outCreatedImage)
{
    const WCHAR *slash;
    size_t len;

    if (!outLaunchPath || !outCreatedImage || !launchPathBuf || !createdImageBuf ||
            launchPathBufCch == 0 || createdImageBufCch == 0)
        return;

    *outLaunchPath = NULL;
    *outCreatedImage = NULL;

    launchPathBuf[0] = L'\0';
    createdImageBuf[0] = L'\0';

    if (!exePath || !*exePath)
        return;

    len = wcslen(exePath);
    if (len >= launchPathBufCch)
        len = launchPathBufCch - 1;
    if (!len)
        return;

    wmemcpy(launchPathBuf, exePath, len);
    launchPathBuf[len] = L'\0';
    *outLaunchPath = launchPathBuf;

    slash = wcsrchr(launchPathBuf, L'\\');
    if (!slash)
        slash = wcsrchr(launchPathBuf, L'/');
    if (slash && slash[1])
        ++slash;
    else
        slash = launchPathBuf;

    len = wcslen(slash);
    if (len >= createdImageBufCch)
        len = createdImageBufCch - 1;
    if (!len)
        return;

    wmemcpy(createdImageBuf, slash, len);
    createdImageBuf[len] = L'\0';
    *outCreatedImage = createdImageBuf;
}

static BOOLEAN Proc_TryBreakoutDocumentCandidate(
    const WCHAR *arg,
    ULONG arg_len,
    const WCHAR *caller_dir,
    const WCHAR *created_image,
    const WCHAR *launch_path)
{
    BOOLEAN is_abs;
    const WCHAR *doc_path;
    ULONG doc_len;
    WCHAR arg_buf[MAX_PATH];
    WCHAR doc_path_buf[MAX_PATH];

    if (!arg || !arg_len)
        return FALSE;

    if (arg[0] == L'-' || arg[0] == L'/')
        return FALSE;

    is_abs = FALSE;
    if (arg_len >= 2 &&
            ((arg[0] >= L'A' && arg[0] <= L'Z') || (arg[0] >= L'a' && arg[0] <= L'z')) &&
            arg[1] == L':') {
        is_abs = TRUE;
    }
    if (arg[0] == L'\\' || arg[0] == L'/')
        is_abs = TRUE;

    if (is_abs)
        return SH32_BreakoutDocument(arg, arg_len, created_image, launch_path);

    if (arg_len >= ARRAYSIZE(arg_buf))
        arg_len = ARRAYSIZE(arg_buf) - 1;
    if (!arg_len)
        return FALSE;

    wmemcpy(arg_buf, arg, arg_len);
    arg_buf[arg_len] = L'\0';

    doc_path = arg_buf;
    if (caller_dir && *caller_dir) {
        const WCHAR* sep = L"";
        ULONG dir_len = (ULONG)wcslen(caller_dir);
        if (dir_len > 0 && caller_dir[dir_len - 1] != L'\\' && caller_dir[dir_len - 1] != L'/')
            sep = L"\\";

        Sbie_snwprintf(doc_path_buf, ARRAYSIZE(doc_path_buf), L"%s%s%s", caller_dir, sep, arg_buf);
        doc_path = doc_path_buf;
    }
    else {
        DWORD full_len = GetFullPathName(arg_buf, ARRAYSIZE(doc_path_buf), doc_path_buf, NULL);
        if (full_len > 0 && full_len < ARRAYSIZE(doc_path_buf))
            doc_path = doc_path_buf;
    }

    doc_len = (ULONG)wcslen(doc_path);
    if (!doc_len)
        return FALSE;

    return SH32_BreakoutDocument(doc_path, doc_len, created_image, launch_path);
}


//---------------------------------------------------------------------------
// Proc_IsLikelyElectronProcess
//---------------------------------------------------------------------------


BOOLEAN Proc_IsLikelyElectronProcess(const WCHAR *cmd)
{
    int score = 0;

    if (wcsstr(cmd, L"--type=") != NULL) score++;
    if (wcsstr(cmd, L"--user-data-dir=") != NULL) score++;
    if (wcsstr(cmd, L"--mojo-platform-channel-handle=") != NULL) score++;
    if (wcsstr(cmd, L"--field-trial-handle=") != NULL) score++;
    if (wcsstr(cmd, L"--utility-sub-type=") != NULL) score++;
    if (wcsstr(cmd, L"--gpu-preferences=") != NULL) score++;
    if (wcsstr(cmd, L"--enable-features=") != NULL) score++;
    if (wcsstr(cmd, L"--disable-features=") != NULL) score++;
    if (wcsstr(cmd, L"--app-user-model-id=") != NULL) score++;

    /* require multiple Chromium/Electron indicators */
    return score >= 2;
}

//---------------------------------------------------------------------------
// Proc_CreateProcessInternalW
//---------------------------------------------------------------------------


//void *Proc_GetImageFullPath(const WCHAR *lpApplicationName, const WCHAR *lpCommandLine)
//{
//    if ((lpApplicationName == NULL) && (lpCommandLine == NULL))
//        return NULL;
//
//    const WCHAR *start = NULL;
//    int len = 0;
//
//    if (lpApplicationName) {
//        start = lpApplicationName;
//        len = wcslen(start) + 1;    // add 1 for NULL
//    }
//    else {
//        start = lpCommandLine;
//        const WCHAR *end;
//
//        // if command line is not quoted, look for 1st space
//        if (*start != L'\"') {
//            end = start;
//            while (*end != 0 && *end != L' ')
//                end++;
//        }
//        // else, look for end quote
//        else {
//            start++;
//            end = start;
//            while (*end != 0 && *end != L'\"')
//                end++;
//        }
//        len = (int)(end - start) + 1;
//    }
//
//    //
//    // add + 4 space to be able to append a ".exe" in case its missing
//    //
//
//    WCHAR *mybuf = Dll_Alloc((len + 4) * sizeof(WCHAR));
//    if (!mybuf) {
//        return NULL;
//    }
//
//    memset(mybuf, 0xcd, (len + 4) * sizeof(WCHAR));
//    wcsncpy(mybuf, start, len - 1);
//    mybuf[len - 1] = L'\0';
//
//    return mybuf;
//}


//
// Starting with build 5.49.9 Proc_CreateProcessInternalW_RS5 and
// Proc_CreateProcessInternalW have been unified in order to avoid duplicate code
//


_FX BOOL Proc_CreateProcessInternalW(
    HANDLE hToken,
    const WCHAR *lpApplicationName,
    WCHAR *lpCommandLine,
    LPSECURITY_ATTRIBUTES lpProcessAttributes,
    LPSECURITY_ATTRIBUTES lpThreadAttributes,
    BOOL bInheritHandles,
    ULONG dwCreationFlags,
    void *lpEnvironment,
    void *lpCurrentDirectory,
    LPSTARTUPINFOW lpStartupInfo,
    LPPROCESS_INFORMATION lpProcessInformation,
    HANDLE *hNewToken)
{
    THREAD_DATA *TlsData = Dll_GetTlsData(NULL);

    void *SaveOwnerProcess;
    void *SaveOwnerThread;
    HANDLE FileHandle = INVALID_HANDLE_VALUE;
    void *SaveCurrentDirectory;
    ULONG err;
    BOOL ok;
    BOOL resume_thread = FALSE;
    WCHAR* lpAlteredCommandLine = NULL;

    Proc_LastCreatedProcessHandle = NULL;

    //
    // check if we block the process or launch it some other way
    //

    if (Proc_AlternateCreateProcess(
        lpApplicationName, lpCommandLine, lpCurrentDirectory,
        lpProcessInformation, &ok)) {

        return ok;
    }

    // OriginalToken BEGIN
    if (!Dll_CompartmentMode && !SbieApi_QueryConfBool(NULL, L"OriginalToken", FALSE))
    // OriginalToken END
    {
        // $Workaround$ - 3rd party fix
        
        if (Dll_ImageType == DLL_IMAGE_UNSPECIFIED/* || Dll_ImageType == DLL_IMAGE_ELECTRON*/)
        {
            if (lpApplicationName && lpCommandLine)
            {
                WCHAR* name = wcsrchr(lpApplicationName, L'\\');

                if (Proc_IsLikelyElectronProcess(lpCommandLine))
                {
                    const WCHAR* strings[] = { (name && *name) ? name + 1 : L"unnamed", lpApplicationName, NULL };
                    SbieApi_LogMsgExt(-1, 2189, strings);
                }


                //
                // Electron based applications which work like Chrome seem to fail with HW acceleration, even when 
                // they get the same treatment as Chrome and Chromium derivatives.
                // Hack: by adding a parameter to the gpu renderer process, we can fix the issue.
                //

                // $Workaround$ - 3rd party fix
                //if (Dll_ElectronWorkaround)
                //{
                //    if ((name && _wcsicmp(name + 1, Dll_ImageName) == 0)
                //        && wcsistr(lpCommandLine, L" --type=gpu-process")
                //        && !wcsistr(lpCommandLine, L" --use-gl=swiftshader-webgl")) {

                //        lpAlteredCommandLine = Dll_Alloc((wcslen(lpCommandLine) + 32 + 1) * sizeof(WCHAR));

                //        wcscpy(lpAlteredCommandLine, lpCommandLine);
                //        wcscat(lpAlteredCommandLine, L" --use-gl=swiftshader-webgl");

                //        lpCommandLine = lpAlteredCommandLine;
                //    }
                //}
            }
        }

        if (Config_GetSettingsForImageName_bool(L"DeprecatedTokenHacks", FALSE)) // with drop container token, etc this should be obsolete
        {
            //
            // MSEdge Compatibility hack
            // workers of type cdm can't open SbieSvc's ALPC port
            //

            if (Dll_ImageType == DLL_IMAGE_GOOGLE_CHROME && lpCommandLine
                && wcsistr(lpCommandLine, L"--service-sandbox-type"))
                hToken = NULL;
        }

        //
        // Compatibility hack for Firefox 106.x, processes with the "-sandboxingKind" flag
        // fail to load DLLs and their token has the users group disabled
        //

        if (Dll_ImageType == DLL_IMAGE_MOZILLA_FIREFOX && lpCommandLine
            // && wcsistr(lpCommandLine, L"-contentproc")
            && wcsistr(lpCommandLine, L"-sandboxingKind"))
            hToken = NULL;
    }

    //
    // hack:  recent versions of Flash Player use the Chrome sandbox
    // architecture which conflicts with our restricted process model
    //

    if (Config_GetSettingsForImageName_bool(L"DropChildProcessToken", FALSE) ||
        //Dll_ImageType == DLL_IMAGE_FLASH_PLAYER_SANDBOX ||
        Dll_ImageType == DLL_IMAGE_ACROBAT_READER ||
        Dll_ImageType == DLL_IMAGE_PLUGIN_CONTAINER)
        hToken = NULL;

    //
    // use a copy path for the current directory
    // if there is a copy directory in the sandbox
    //

    SaveCurrentDirectory = lpCurrentDirectory;

    BOOLEAN ignore_breakout = TlsData->sh32_deny_breakout || Proc_ShouldIgnoreBreakout();

    lpCurrentDirectory = Proc_SelectCurrentDirectory(lpCurrentDirectory);

    if (!lpCurrentDirectory)
        lpCurrentDirectory = SaveCurrentDirectory;

    //
    // alter environment to pass some strings to the child process
    //

    lpEnvironment = File_AllocAndInitEnvironment(
        lpEnvironment,
        (dwCreationFlags & CREATE_UNICODE_ENVIRONMENT ? TRUE : FALSE),
        FALSE, NULL);

    dwCreationFlags |= CREATE_UNICODE_ENVIRONMENT;

    ++TlsData->proc_create_process;


    // Processes in Windows 10 RS5 will start with the Sandboxie restricted token.  
    // Thus the expected failure of the original call to CreateProcessInternalW doesn't 
    // happen.  Proc_CreateProcessInternalW_RS5 handles this case.  The main difference
    // added to RS5 is the first call to CreateProcessInteralW need to be suspended so
    // the special call to the sbieDrv to change the restricted primary token to the original
    // token can happen properly.

    // see also Thread_SetInformationProcess_PrimaryToken
    // in core/drv/thread_token.c

    if (Dll_OsBuild >= 17677) { // 10 RS5 and later

        /*
        //Logic for windows 10 RS5
        WCHAR* mybuf = Proc_GetImageFullPath(lpApplicationName, lpCommandLine);
        if (mybuf == NULL)
            return FALSE;

        FileHandle = CreateFileW(mybuf, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
        if (FileHandle == INVALID_HANDLE_VALUE) {
            LONG len = wcslen(mybuf);
            if (len < 4 || _wcsicmp(mybuf - 4, L".exe") != 0) {
                wcscat(mybuf, L".exe");
                FileHandle = CreateFileW(mybuf, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
            }
        }

        Dll_Free(mybuf);

        if (FileHandle != INVALID_HANDLE_VALUE) {
            Proc_StoreImagePath(TlsData, FileHandle);
            NtClose(FileHandle);
        }*/

        //
        // invoke the real CreateProcessInternal so it can record accurate
        //

        TlsData->proc_create_process_capture_image = TRUE;

        ok = __sys_CreateProcessInternalW(
            NULL, lpApplicationName, lpCommandLine,
            NULL, NULL, FALSE, dwCreationFlags,
            lpEnvironment, lpCurrentDirectory,
            lpStartupInfo, lpProcessInformation, hNewToken);

        //err = GetLastError(); // == ERROR_BAD_EXE_FORMAT

        TlsData->proc_create_process_capture_image = FALSE;

        if (TlsData->proc_command_line)
            lpCommandLine = TlsData->proc_command_line;

        //
        // the system may have quoted the first part of the command line,
        // store this final command line
        //
        //
        //if (TlsData->proc_command_line)
        //    Dll_Free(TlsData->proc_command_line);
        //
        //ULONG len = 0;
        //WCHAR* buf = NULL;
        //
        //if (lpApplicationName) {
        //    len = wcslen(lpApplicationName) + 2;        // +1 for space, +1 for NULL
        //}
        //
        //if (lpCommandLine) {
        //    len += wcslen(lpCommandLine) + 1;           // +1 for NULL
        //}
        //
        //buf = Dll_Alloc(len * sizeof(WCHAR));
        //memset(buf, 0, len * sizeof(WCHAR));
        //
        //if (lpApplicationName) {
        //    wcscpy(buf, lpApplicationName);
        //    wcscat(buf, L" ");
        //}
        //
        //if (lpCommandLine) {
        //    wcscat(buf, lpCommandLine);
        //}
        //
        //TlsData->proc_command_line = buf;

    }
    else { // xp, 7, 8 and 10 before RS5

        //
        // invoke the real CreateProcessInternal so it can record accurate
        // paths in NtCreateSection/Proc_SectionCallback, and then fail.
        //

        TlsData->proc_create_process_capture_image = TRUE;

        ok = __sys_CreateProcessInternalW(
            NULL, lpApplicationName, lpCommandLine,
            NULL, NULL, FALSE, dwCreationFlags,
            lpEnvironment, lpCurrentDirectory,
            lpStartupInfo, lpProcessInformation, hNewToken);

        err = GetLastError();

        TlsData->proc_create_process_capture_image = FALSE;

        //
        // note that if NtCreateSection is not hooked (OpenIpcPath=*)
        // then the call to CreateProcessInternal does not go through
        // Proc_SectionCallback and we have nothing else to do here
        //

        if (ok || (err != ERROR_BAD_EXE_FORMAT))
            goto finish;

        if (!TlsData->proc_image_path) {

            ok = FALSE;
            err = ERROR_BAD_EXE_FORMAT;
            goto finish;
        }

        //
        // abort if trying to run the email program before properly configured
        //

        if (!Proc_CheckMailer(
            TlsData->proc_image_path, TlsData->proc_image_is_copy)) {

            ok = FALSE;
            err = ERROR_ACCESS_DENIED;
            goto finish;
        }

        //
        // on Vista, skip process creation if elevation is required
        // and go directly to UAC through SH32_DoRunAs
        //

        if (TlsData->proc_create_process == 1) {

            err = Sxs_CheckManifestForCreateProcess(TlsData->proc_image_path);
            if (err == ERROR_ELEVATION_REQUIRED)
                goto finish;
        }

        //
        // on XP, we need to make sure we have the right image name
        //

        Proc_QuoteCommandLine_XP(
            TlsData, lpCommandLine, TlsData->proc_image_path);

        if (TlsData->proc_command_line)
            lpCommandLine = TlsData->proc_command_line;

        //
        // if this is one of our service process (e.g. SandboxieDcomLaunch)
        // which is running without system privileges and does not have the
        // SeAssignPrimaryTokenPrivilege, the CreateProcessAsUser call will
        // fail to replace the process token later when it calls
        // NtSetInformationProcess.  to work around this, we use SbieSvc
        // to start the new process
        //

        /*if (hToken && (! Dll_IsSystemSid)
                   && (Dll_ProcessFlags & SBIE_FLAG_IMAGE_FROM_SBIE_DIR)) {

            ok = Proc_CreateProcessInternalW_3(
                    hToken, lpCommandLine, lpCurrentDirectory, dwCreationFlags,
                    lpStartupInfo, lpProcessInformation);
            err = GetLastError();
            goto finish;
        }*/

    }


    //
    // if caller did not specify lpApplicationName, and the image path
    // specifies a .bat or .cmd file, then we should not pass the
    // lpApplicationName parameter, because doing so would inhibit
    // correct quoting of the command line
    //

    if ((!lpApplicationName) && TlsData->proc_image_path) {
        if (TlsData->proc_image_path) {
            lpApplicationName = TlsData->proc_image_path;
            WCHAR *dot = wcsrchr(TlsData->proc_image_path, L'.');
            if (dot) {
                ++dot;
                if (_wcsicmp(dot, L"bat") == 0 || _wcsicmp(dot, L"cmd") == 0 || _wcsicmp(dot,L"tmp") == 0) {

                    if (TlsData->proc_image_is_copy) {

                        Proc_FixBatchCommandLine(
                            TlsData, lpCommandLine, TlsData->proc_image_path);

                        if (TlsData->proc_command_line)
                            lpCommandLine = TlsData->proc_command_line;
                    }
                    Dll_Free(TlsData->proc_image_path);
                    TlsData->proc_image_path = NULL;
                    lpApplicationName = NULL;
                }
            }
        }
    }

    if (TlsData->proc_image_path) {
#ifndef  _WIN64
        VOID File_Wow64FixProcImage(WCHAR* proc_image_path);
        File_Wow64FixProcImage(TlsData->proc_image_path);
#endif ! _WIN64

        lpApplicationName = TlsData->proc_image_path;
    }

    // const wchar_t* imageName = L"DcomLaunch.exe";
    // if ((lpApplicationName && wcsstr(lpApplicationName,imageName) != NULL) || (lpCommandLine && wcsstr(lpCommandLine,imageName) != NULL)) {
    //if(wcsstr(lpCommandLine, L"renderer")) {
    //    while (!IsDebuggerPresent())
    //        Sleep(500);
    //    __debugbreak();
    //}

    //
    // create the new process
    //

#ifndef DRV_BREAKOUT

    //
    // check if this is a break out candidate
    // BreakoutProcess and BreakoutFolder entries may include optional "|TargetBox=BoxName" extensions.
    //

    const WCHAR* lpArguments = NULL;
    BOOLEAN bd_fallback = FALSE;
    BOOLEAN use_rule_extensions = SbieApi_QueryConfBool(NULL, L"UseForceBreakoutRuleExtensions", FALSE) ? TRUE : FALSE;
    BOOLEAN breakout_rules_enabled = SbieApi_QueryConfBool(NULL, L"DisableBreakoutRules", FALSE) ? FALSE : TRUE;
    BOOLEAN allow_document_breakout = use_rule_extensions ||
        (!TlsData->sh32_shell_execute && Config_GetSettingsForImageName_bool(L"BreakoutDocumentProcess", FALSE));
    BOOLEAN has_explicit_executable = (lpApplicationName && *lpApplicationName) ? TRUE : FALSE;
    BOOLEAN has_breakout_document_arg = FALSE;
    const WCHAR *doc_start = NULL;
    ULONG doc_len = 0;
    const WCHAR *created_image = NULL;
    WCHAR created_image_buf[96] = { 0 };
    if (lpCommandLine)
        lpArguments = SbieDll_FindArgumentEnd(lpCommandLine);

    if (lpArguments) {
        const WCHAR *doc = lpArguments;
        const WCHAR *doc_end;
        while (*doc == L' ') ++doc;
        if (*doc == L'"') {
            doc_start = doc + 1;
            doc_end = wcschr(doc_start, L'"');
            if (!doc_end)
                doc_end = doc_start + wcslen(doc_start);
        } else {
            doc_start = doc;
            doc_end = doc_start;
            while (*doc_end && *doc_end != L' ')
                ++doc_end;
        }

        doc_len = (ULONG)(doc_end - doc_start);

        if (lpApplicationName) {
            const WCHAR *slash = wcsrchr(lpApplicationName, L'\\');
            created_image = (slash && slash[1]) ? (slash + 1) : lpApplicationName;
        }
        else if (lpCommandLine && *lpCommandLine) {
            const WCHAR *exe = lpCommandLine;
            const WCHAR *exe_end = NULL;
            const WCHAR *exe_base;
            size_t exe_base_len;

            while (*exe == L' ' || *exe == L'\t')
                ++exe;

            if (*exe == L'\"') {
                ++exe;
                exe_end = wcschr(exe, L'\"');
                if (!exe_end)
                    exe_end = wcschr(exe, L'\0');
            }
            else {
                exe_end = exe;
                while (*exe_end && *exe_end != L' ' && *exe_end != L'\t')
                    ++exe_end;
            }

            exe_base = exe_end;
            while (exe_base > exe && exe_base[-1] != L'\\' && exe_base[-1] != L'/')
                --exe_base;

            exe_base_len = (size_t)(exe_end - exe_base);
            if (exe_base_len >= ARRAYSIZE(created_image_buf))
                exe_base_len = ARRAYSIZE(created_image_buf) - 1;

            if (exe_base_len > 0) {
                wmemcpy(created_image_buf, exe_base, exe_base_len);
                created_image_buf[exe_base_len] = L'\0';
                created_image = created_image_buf;
            }
        }

        if (allow_document_breakout && breakout_rules_enabled && doc_len > 0 &&
            doc_start[0] != L'-' && doc_start[0] != L'/') {
            if (Dll_BoxName &&
                Proc_CheckBreakoutDocumentArg(doc_start, doc_len, created_image, Dll_BoxName,
                    (const WCHAR*)lpCurrentDirectory,
                    use_rule_extensions && !ignore_breakout ? &bd_fallback : NULL)) {
                has_breakout_document_arg = TRUE;
            }
        }

    }

    // Keep final fallback local; UserServer redispatch would lose
    // ordinary CreateProcess arguments and result handles.
    if (bd_fallback)
        ignore_breakout = TRUE;

    // Evaluate BreakoutDocument through UserServer only for shell-like callers
    // that do not request process information. Ordinary CreateProcess calls
    // continue through ProcessServer so their full command line and process
    // result contract are preserved.
    if (use_rule_extensions && !ignore_breakout && breakout_rules_enabled && doc_start && doc_len > 0 &&
            !has_explicit_executable && !lpProcessInformation) {
        ULONG fallback_flags = 0;
        if (SH32_BreakoutDocumentEx(doc_start, doc_len, created_image, lpApplicationName, &fallback_flags)) {
            ok = TRUE;
            err = 0;
            goto finish;
        }
        if (fallback_flags & USER_DOCUMENT_FALLBACK_DENY_BREAKOUT)
            bd_fallback = TRUE;
        // UserServer no-match/fallback uses the normal source-box document path.
        bd_fallback = TRUE;
    }

    if (!ignore_breakout && breakout_rules_enabled && lpApplicationName) {
        const WCHAR* lpProgram = wcsrchr(lpApplicationName, L'\\');

        // The service (ProcessServer.cpp) enforces ForceChildren-forced caller policy
        // based on Priority= extensions; no early gate needed here.
        if (Proc_IsBreakoutCandidate(lpApplicationName, NULL, TRUE)
            || (Dll_BoxName && Proc_IsBreakoutCandidate(lpApplicationName, Dll_BoxName, TRUE))
            || (allow_document_breakout && has_explicit_executable && has_breakout_document_arg)) {

                WCHAR *mybuf = Dll_Alloc((wcslen(lpApplicationName) + 2 + (lpArguments ? wcslen(lpArguments) + 8192 : 0) + 1) * sizeof(WCHAR));
                if (mybuf) {

                    //
                    // The breakout request is validated by the service, hence we need a clean and complete 
                    // application path and not a just a command line where the binary may be missing the .exe
                    // and or be only relative to the working directory, or worse the path variable.
                    //

                    wcscpy(mybuf, L"\"");
                    wcscat(mybuf, lpApplicationName);
                    wcscat(mybuf, L"\"");
                    if (lpArguments) { // must always start with a space
                        //wcscat(mybuf, lpArguments);
                        
                        WCHAR* mybuff2 = mybuf + wcslen(mybuf);

                        // 
                        // add arguments one by one and if needed adapt them
                        //

                        WCHAR* temp = Dll_Alloc(sizeof(WCHAR) * 8192);

                        for (const WCHAR* ptr = lpArguments; *ptr != L'\0';) {
                            WCHAR* end = (WCHAR*)SbieDll_FindArgumentEnd(ptr);
                            ULONG len = (ULONG)(end - ptr);
                            if (len > 0) {
                                BOOLEAN quote_translated_arg = FALSE;
                                BOOLEAN arg_was_quoted = (ptr[0] == L'\"');
                                WCHAR savechar = *end;
                                *end = L'\0';

                                const WCHAR* tmp = ptr;
                                if (ptr[0] == L'\"') tmp++;
                                if (((tmp[0] >= L'A' && tmp[0] <= L'Z') || (tmp[0] >= L'a' && tmp[0] <= L'z')) && tmp[1] == L':') {

                                    wcscpy(temp, tmp);
                                    if (ptr[0] == L'\"') temp[len - 2] = L'\0';
          
                                    HANDLE hFile = CreateFileW(temp, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);

                                    if (hFile != INVALID_HANDLE_VALUE) {

                                        BOOLEAN is_copy;
                                        LONG status = SbieDll_GetHandlePath(hFile, temp, &is_copy);
                                        if (status == 0 && is_copy) {

                                            SbieDll_TranslateNtToDosPath(temp);
                                            ptr = temp;
                                            len = wcslen(ptr);
                                            quote_translated_arg = arg_was_quoted;
                                        } 

                                        CloseHandle(hFile);
                                    }

                                }

                                if (quote_translated_arg) {
                                    *mybuff2++ = L'\"';
                                    wmemcpy(mybuff2, ptr, len);
                                    mybuff2 += len;
                                    *mybuff2++ = L'\"';
                                }
                                else {
                                    wmemcpy(mybuff2, ptr, len);
                                    mybuff2 += len;
                                }

                                *end = savechar;
                            }
                            *mybuff2++ = *end;
                            if (*end != L'\0') end++;
                            ptr = end;
                        }

                        Dll_Free(temp);

                        *mybuff2 = L'\0';
                    }

                    const WCHAR* breakout_current_directory = lpCurrentDirectory;
                    WCHAR* breakout_dir = NULL;

                    // Preserve the selected CWD unless the target-directory override is enabled.
                    BOOLEAN use_target_dir = SbieDll_GetSettingsForName_bool(NULL, lpProgram + 1, L"BreakoutUseTargetDir", FALSE);

                    if (use_target_dir || !lpCurrentDirectory || ((const WCHAR*)lpCurrentDirectory)[0] == L'\0') {
                        // lpCurrentDirectory must not be NULL
                        breakout_dir = Dll_Alloc(sizeof(WCHAR) * 8192);
                        if (breakout_dir) {
                            breakout_dir[0] = L'\0';

                            if (use_target_dir) {
                                const WCHAR* last_sep = wcsrchr(lpApplicationName, L'\\');
                                if (last_sep && last_sep > lpApplicationName) {
                                    ULONG dir_len = (ULONG)(last_sep - lpApplicationName + 1);
                                    if (dir_len < 8191) {
                                        wmemcpy(breakout_dir, lpApplicationName, dir_len);
                                        breakout_dir[dir_len] = L'\0';
                                    }
                                }
                            }

                            // Keep legacy fallback when target-dir extraction fails.
                            if (breakout_dir[0] == L'\0')
                                RtlGetCurrentDirectory_U(sizeof(WCHAR) * 8190, breakout_dir);

                            breakout_current_directory = breakout_dir;
                        }
                    }

                    ULONG crflags2 = dwCreationFlags & (CREATE_NO_WINDOW //| CREATE_SUSPENDED 
                        |   HIGH_PRIORITY_CLASS | ABOVE_NORMAL_PRIORITY_CLASS
                        |   BELOW_NORMAL_PRIORITY_CLASS | IDLE_PRIORITY_CLASS
                        |   CREATE_UNICODE_ENVIRONMENT);

                    if (!bd_fallback) {
                        ok = SbieDll_RunSandboxed(L"*UNBOXED*", mybuf, breakout_current_directory, crflags2, lpStartupInfo, lpProcessInformation);
                        err = GetLastError();
                    }

                    if (breakout_dir)
                        Dll_Free(breakout_dir);
                    Dll_Free(mybuf);

                    //
                    // when the service returns ERROR_NOT_SUPPORTED this means we should take the normal process creation route
                    //

                    if (!bd_fallback && err != ERROR_NOT_SUPPORTED)
                        goto finish;
                }
            }
    }

    //
    // Explorer does not use ShellExecuteExW, so for explorer we set BreakoutDocumentProcess=explorer.exe,y 
    // in the Templates.ini and check whenever explorer wants to start a process
    //

    // Keep this legacy Explorer compatibility path limited to shell-like
    // callers. Ordinary CreateProcess calls continue through ProcessServer.
    if (use_rule_extensions && !ignore_breakout && breakout_rules_enabled && lpCommandLine &&
            !has_explicit_executable && !lpProcessInformation &&
            !TlsData->sh32_shell_execute &&
            Config_GetSettingsForImageName_bool(L"BreakoutDocumentProcess", FALSE)) {

        typedef LPWSTR* (WINAPI *P_CommandLineToArgvW)(LPCWSTR, int*);
        P_CommandLineToArgvW pCommandLineToArgvW = NULL;
        HMODULE hShell32 = GetModuleHandle(DllName_shell32);
        LPWSTR* argv = NULL;
        int argc = 0;
        const WCHAR* caller_dir = (const WCHAR*)lpCurrentDirectory;
        const WCHAR* launch_path = NULL;
        WCHAR launch_path_buf[MAX_PATH] = { 0 };
        const WCHAR* created_image = NULL;
        WCHAR created_image_buf[96] = { 0 };

        {
            const WCHAR* exe = lpCommandLine;
            const WCHAR* exe_end = NULL;
            ULONG exe_len = 0;

            while (*exe == L' ' || *exe == L'\t')
                ++exe;

            if (*exe == L'"') {
                ++exe;
                exe_end = wcschr(exe, L'"');
                if (!exe_end)
                    exe_end = wcschr(exe, L'\0');
            }
            else {
                exe_end = exe;
                while (*exe_end && *exe_end != L' ' && *exe_end != L'\t')
                    ++exe_end;
            }

            exe_len = (ULONG)(exe_end - exe);
            if (exe_len > 0) {
                WCHAR exe_buf[MAX_PATH] = { 0 };
                if (exe_len >= ARRAYSIZE(exe_buf))
                    exe_len = ARRAYSIZE(exe_buf) - 1;
                wmemcpy(exe_buf, exe, exe_len);
                exe_buf[exe_len] = L'\0';
                Proc_SetLaunchContextFromPath(
                    exe_buf,
                    launch_path_buf,
                    ARRAYSIZE(launch_path_buf),
                    created_image_buf,
                    ARRAYSIZE(created_image_buf),
                    &launch_path,
                    &created_image);
            }
        }

        if (hShell32)
            pCommandLineToArgvW = (P_CommandLineToArgvW)GetProcAddress(hShell32, "CommandLineToArgvW");

        if (pCommandLineToArgvW)
            argv = pCommandLineToArgvW(lpCommandLine, &argc);

        if (argv && argc > 0) {
            const WCHAR *exe_path = argv[0];
            Proc_SetLaunchContextFromPath(
                exe_path,
                launch_path_buf,
                ARRAYSIZE(launch_path_buf),
                created_image_buf,
                ARRAYSIZE(created_image_buf),
                &launch_path,
                &created_image);

            for (int i = 1; i < argc; ++i) {
                const WCHAR* arg = argv[i];
                ULONG arg_len;

                if (!arg || !*arg)
                    continue;

                arg_len = (ULONG)wcslen(arg);
                if (!arg_len)
                    continue;

                if (Proc_TryBreakoutDocumentCandidate(arg, arg_len, caller_dir, created_image, launch_path)) {
                    LocalFree(argv);
                    return TRUE;
                }
            }

            LocalFree(argv);
        }
        else {
            // Fallback to lightweight parsing when shell32 parser is unavailable.
            const WCHAR* temp = lpCommandLine;
            if (*temp == L'"') temp = wcschr(temp + 1, L'"');
            else temp = wcschr(temp, L' ');
            if (temp)
            {
                while (*++temp == L' ');

                {
                    const WCHAR* scan = temp;

                    while (*scan) {
                        const WCHAR* arg = NULL;
                        const WCHAR* arg_end = NULL;
                        ULONG arg_len;

                        while (*scan == L' ' || *scan == L'\t')
                            ++scan;
                        if (!*scan)
                            break;

                        arg = scan;
                        if (*arg == L'"') {
                            ++arg;
                            arg_end = wcschr(arg, L'"');
                            if (!arg_end)
                                arg_end = wcschr(arg, L'\0');
                            scan = (*arg_end == L'"') ? (arg_end + 1) : arg_end;
                        }
                        else {
                            arg_end = arg;
                            while (*arg_end && *arg_end != L' ' && *arg_end != L'\t')
                                ++arg_end;
                            scan = arg_end;
                        }

                        arg_len = (ULONG)(arg_end - arg);
                        if (!arg_len)
                            continue;

                        if (Proc_TryBreakoutDocumentCandidate(arg, arg_len, caller_dir, created_image, launch_path))
                            return TRUE;
                    }
                }
            }
        }
    }

#endif

    //
    // don't let the caller specify a app container token
    //

    if (Config_GetSettingsForImageName_bool(L"DropAppContainerToken", Dll_CompartmentMode ? FALSE : TRUE)) {
        if (Secure_IsAppContainerToken(hToken)) {
            hToken = NULL;
            SbieApi_MonitorPutMsg(MONITOR_OTHER | MONITOR_TRACE, L"Dropped AppContainer Token");
        }
    }

    //
    // in compartment mode we don't mess around just create the process
    //

    // OriginalToken BEGIN
    if (Dll_CompartmentMode || SbieApi_QueryConfBool(NULL, L"OriginalToken", FALSE))
    {
        extern BOOLEAN Scm_MsiServer_Systemless;
        if (Dll_ImageType == DLL_IMAGE_MSI_INSTALLER && Scm_MsiServer_Systemless 
            && !SbieApi_QueryConfBool(NULL, L"RunServicesAsSystem", FALSE) && !SbieApi_QueryConfBool(NULL, L"MsiInstallerExemptions", FALSE)) {
            // this is a simple workaround for the MSI installer to work properly
            hToken = NULL;
		    lpProcessAttributes = NULL;
        }

        TlsData->proc_create_process_fake_admin = (Secure_FakeAdmin == FALSE && SbieApi_QueryConfBool(NULL, L"FakeAdminRights", (Dll_ProcessFlags & SBIE_FLAG_FAKE_ADMIN) != 0));
        //TlsData->proc_create_process_fake_admin = (Dll_ProcessFlags & SBIE_FLAG_FAKE_ADMIN) != 0;

        ok = __sys_CreateProcessInternalW(
            hToken, lpApplicationName, lpCommandLine,
            lpProcessAttributes, lpThreadAttributes, bInheritHandles,
            dwCreationFlags, lpEnvironment, lpCurrentDirectory,
            lpStartupInfo, lpProcessInformation, hNewToken);

        TlsData->proc_create_process_fake_admin = FALSE;

        err = GetLastError();

        goto finish;
    }
    // OriginalToken END


    if (!(dwCreationFlags & CREATE_SUSPENDED))
        resume_thread = TRUE;
    dwCreationFlags |= CREATE_SUSPENDED;

    // no longer required see comment in GuiServer::GetJobObjectForAssign
    //extern BOOLEAN SysInfo_UseSbieJob;
    //if (SysInfo_UseSbieJob) {
    //    dwCreationFlags &= ~CREATE_BREAKAWAY_FROM_JOB;
    //}


    //
    // don't let the caller specify an owner in the security descriptor
    // for the new process or thread objects, because the CreateProcess
    // call would fail with STATUS_INVALID_OWNER
    //

    SaveOwnerProcess = NULL;
    SaveOwnerThread = NULL;

    if (lpProcessAttributes) {
        SECURITY_DESCRIPTOR *sd = (SECURITY_DESCRIPTOR *)
                            lpProcessAttributes->lpSecurityDescriptor;
        if (sd) {

            if (sd->Control & SE_SELF_RELATIVE) {

                SaveOwnerProcess = (void *)(ULONG_PTR)
                    ((SECURITY_DESCRIPTOR_RELATIVE *)sd)->Owner;
                if (SaveOwnerProcess)
                    ((SECURITY_DESCRIPTOR_RELATIVE *)sd)->Owner = 0;

            } else {

                SaveOwnerProcess = sd->Owner;
                if (SaveOwnerProcess)
                    sd->Owner = NULL;
            }
        }
    }

    if (lpThreadAttributes) {
        SECURITY_DESCRIPTOR *sd = (SECURITY_DESCRIPTOR *)
                            lpThreadAttributes->lpSecurityDescriptor;
        if (sd) {

            if (sd->Control & SE_SELF_RELATIVE) {

                SaveOwnerThread = (void *)(ULONG_PTR)
                    ((SECURITY_DESCRIPTOR_RELATIVE *)sd)->Owner;
                if (SaveOwnerThread)
                    ((SECURITY_DESCRIPTOR_RELATIVE *)sd)->Owner = 0;

            } else {

                SaveOwnerThread = sd->Owner;
                if (SaveOwnerThread)
                    sd->Owner = NULL;
            }
        }
    }

    TlsData->proc_create_process_fake_admin = (Secure_FakeAdmin == FALSE && SbieApi_QueryConfBool(NULL, L"FakeAdminRights", (Dll_ProcessFlags & SBIE_FLAG_FAKE_ADMIN) != 0));
    //TlsData->proc_create_process_fake_admin = (Dll_ProcessFlags & SBIE_FLAG_FAKE_ADMIN) != 0;

    ok = __sys_CreateProcessInternalW(
        NULL, lpApplicationName, lpCommandLine,
        lpProcessAttributes, lpThreadAttributes, bInheritHandles,
        dwCreationFlags, lpEnvironment, lpCurrentDirectory,
        lpStartupInfo, lpProcessInformation, hNewToken);

    err = GetLastError();

    TlsData->proc_create_process_fake_admin = FALSE;

    //
    // restore the original owner pointers in the security descriptors
    //

    if (SaveOwnerProcess) {
        SECURITY_DESCRIPTOR *sd = (SECURITY_DESCRIPTOR *)
                            lpProcessAttributes->lpSecurityDescriptor;
        if (sd->Control & SE_SELF_RELATIVE) {
            ((SECURITY_DESCRIPTOR_RELATIVE *)sd)->Owner =
                                    (ULONG)(ULONG_PTR)SaveOwnerProcess;
        } else
            sd->Owner = SaveOwnerProcess;
    }
    if (SaveOwnerThread) {
        SECURITY_DESCRIPTOR *sd = (SECURITY_DESCRIPTOR *)
                            lpThreadAttributes->lpSecurityDescriptor;
        if (sd->Control & SE_SELF_RELATIVE) {
            ((SECURITY_DESCRIPTOR_RELATIVE *)sd)->Owner =
                                    (ULONG)(ULONG_PTR)SaveOwnerThread;
        } else
            sd->Owner = SaveOwnerThread;
    }


    // For all versions of windows before Windows 10 RS5
    // since we are running with a highly restricted primary token,
    // Windows will not let us start the new process with any other token,
    // because it consults the primary process token, and that token is
    // too restricted to permit use of any other token.
    //
    // to work around this, we started the process with the suspended flag,
    // and we now ask our driver to pass a token to the new process.  this
    // will be the token parameter, if it was specified, otherwise it will
    // be our original unrestricted primary token
    //
    // see also Thread_SetInformationProcess_PrimaryToken
    // in core/drv/thread_token.c
    //
    // For windows 10 RS5 see Proc_CreateProcessInternalW_RS5  

    if (ok) {

        if (hToken) {

            //
            // if a token was specified, we need to impersonate it for
            // the special NtSetInformationProcess call
            //

            ok = Proc_CreateProcessInternalW_Impersonate(hToken);
            err = GetLastError();
        }

        if (ok) {

            //
            // invoke the special NtSetInformationProcess call to copy either
            // the impersonation or the primary token into the new process
            //

            HANDLE NullToken[2] = { NULL, NULL };   // PROCESS_ACCESS_TOKEN
            NTSTATUS status = NtSetInformationProcess(
                lpProcessInformation->hProcess, ProcessAccessToken,
                NullToken, sizeof(NullToken));

            if (NT_SUCCESS(status)) {

                // Firefox audio issue -- 
                // We may enable below code for different processes if we see the similar issue
                // in different processes. Try our best to set the proper security descriptor.
                // Ignore the error for now. Firefox is still working fine without audio.
                //if (Dll_ImageType == DLL_IMAGE_MOZILLA_FIREFOX) {

                SetTokenDefaultDaclToProcess(hToken, lpProcessInformation->hProcess);
                //}

            }
            else {
                ok = FALSE;
                err = RtlNtStatusToDosError(status);
            }
        }

        if (hToken) {

            //
            // cancel active impersonation if we activated it
            //

            Proc_CreateProcessInternalW_Impersonate(NULL);
        }

        if (ok) {

            //
            // record the last created process handle so we can skip any
            // call to NtSetInformationProcess with this handle, and
            // then resume the thread now that the token is properly set
            //

            Proc_LastCreatedProcessHandle = lpProcessInformation->hProcess;

            if (resume_thread)
            {
                // WerFault has some design flaws.  If we want crash DMPs we have to make adjustments
                if (lpApplicationName && (wcsistr(lpApplicationName, L"WerFault.exe")))
                {
                    // Windows will start WerFault 3 times.  So to prevent duplicate DMPs, filter them out here.
                    if (g_boolWasWerFaultLastProcess == TRUE)
                    {
                        TerminateProcess(lpProcessInformation->hProcess, 1);
                        WaitForSingleObject(lpProcessInformation->hProcess, 30000);
                        CloseHandle(lpProcessInformation->hProcess);
                        CloseHandle(lpProcessInformation->hThread);
                    }
                    else
                    {
                        ResumeThread(lpProcessInformation->hThread);
                        SbieApi_Log(2224, L"%S [%S]", Dll_ImageName, Dll_BoxName);
                        g_boolWasWerFaultLastProcess = TRUE;
                        // let WerFault run for a while to create its DMP before we let the crashing process exit.
                        WaitForSingleObject(lpProcessInformation->hProcess, 30000);
                    }
                }
                else
                    ResumeThread(lpProcessInformation->hThread);
            }

        }
        else {

            //
            // if the proper token cannot be set, terminate the new process
            //
            TerminateProcess(lpProcessInformation->hProcess, 1);
            CloseHandle(lpProcessInformation->hProcess);
            CloseHandle(lpProcessInformation->hThread);
        }
    }

    //
    // handle CreateProcessInternal returning ERROR_ELEVATION_REQUIRED
    //

finish:

    --TlsData->proc_create_process;

    if ((!ok) && (err == ERROR_ELEVATION_REQUIRED)) {

        //
        // check if the ElevateCreateProcess fix / shim should be used
        // http://technet.microsoft.com/en-us/library/cc722422%28WS.10%29.aspx
        //

        if (Config_GetSettingsForImageName_bool(L"ApplyElevateCreateProcessFix", FALSE))
        {
            if (Dll_OsBuild >= 17677) { // 10 RS5 and later

                if (TlsData->proc_image_is_copy && TlsData->proc_command_line)
                    lpCommandLine = TlsData->proc_command_line;
            }

            BOOL cancelled = FALSE;
            if (SH32_DoRunAs(lpCommandLine ? lpCommandLine : lpApplicationName, lpCurrentDirectory,
                lpProcessInformation, &cancelled)) {
                err = 0;
                ok = TRUE;
            }
            if (cancelled)
                err = ERROR_CANCELLED;
        }
        //else
        //    SbieApi_Log(2226, L"%S [%S]", Dll_ImageName, Dll_BoxName);
    }

    /*if ((! ok) && (err == ERROR_ELEVATION_REQUIRED)) {

        insert env var SBIE_OVERRIDE_PARENT_PID
        run through SbieSvc
        hook NtQueryInformationProcess if env var SBIE_OVERRIDE_PARENT_PID exists
    }*/

    {
        WCHAR msg[1024];
        Sbie_snwprintf(msg, 1024, L"CreateProcess: %s (%s); err=%d", lpApplicationName ? lpApplicationName : L"[noName]", lpCommandLine ? lpCommandLine : L"[noCmd]", ok ? 0 : err);
        SbieApi_MonitorPutMsg(MONITOR_OTHER | MONITOR_TRACE, msg);
    }

    //
    // free work areas and return
    //

    Dll_Free(lpEnvironment);

    if (lpCurrentDirectory && lpCurrentDirectory != SaveCurrentDirectory)
        Dll_Free(lpCurrentDirectory);

    if(lpAlteredCommandLine)
        Dll_Free(lpAlteredCommandLine);

    if (TlsData->proc_image_path) {
        Dll_Free(TlsData->proc_image_path);
        TlsData->proc_image_path = NULL;
    }
    TlsData->proc_image_is_copy = FALSE;

    if (TlsData->proc_command_line) {
        Dll_Free(TlsData->proc_command_line);
        TlsData->proc_command_line = NULL;
    }

    SetLastError(err);
    return ok;
}


//---------------------------------------------------------------------------
// Proc_AlternateCreateProcess
//---------------------------------------------------------------------------


_FX BOOL Proc_AlternateCreateProcess(
    const WCHAR *lpApplicationName, WCHAR *lpCommandLine,
    void *lpCurrentDirectory, LPPROCESS_INFORMATION lpProcessInformation,
    BOOL *ReturnValue)
{
    if (SbieApi_QueryConfBool(NULL, L"BlockSoftwareUpdaters", TRUE)) {
        if (Proc_IsSoftwareUpdateW(lpApplicationName ? lpApplicationName : lpCommandLine)) {

            SetLastError(ERROR_ACCESS_DENIED);
            *ReturnValue = FALSE;

            SbieApi_MonitorPutMsg(MONITOR_OTHER, L"Blocked start of an updater");
            return TRUE;        // exit CreateProcessInternal
        }
    }

#ifndef _WIN64
    if (Proc_IsSplWow64(lpApplicationName, lpCommandLine,
                        lpProcessInformation)) {

        return FALSE;       // continue with CreateProcessInternal
    }
#endif

    if (Proc_IsForcedElevation(lpCommandLine,
                               lpCurrentDirectory,
                               lpProcessInformation)) {

        *ReturnValue = ((GetLastError() == ERROR_CANCELLED) ? FALSE : TRUE);
        return TRUE;        // exit CreateProcessInternal
    }

    if (Dll_ImageType == DLL_IMAGE_SANDBOXIE_DCOMLAUNCH && lpApplicationName
            && wcsistr(lpApplicationName, L"klwtblfs.exe")) {
        // don't start Kaspersky Anti Virus klwtblfs.exe component
        // because Kaspersky protects the process and we can't put
        // it into a job or inject SbieLow and so on
        SbieApi_MonitorPutMsg(MONITOR_OTHER, L"Blocked start of klwtblfs.exe");
        return TRUE;        // exit CreateProcessInternal
    }
    if (Dll_ImageType == DLL_IMAGE_SANDBOXIE_DCOMLAUNCH && lpCommandLine
        && wcsistr(lpCommandLine, L"smartscreen.exe")) {

        SbieApi_MonitorPutMsg(MONITOR_OTHER, L"Blocked start of smartscreen.exe");
        return TRUE;        // exit CreateProcessInternal
    }
    return FALSE;           // continue with CreateProcessInternal
}


//---------------------------------------------------------------------------
// Proc_CreateProcessInternalW_Impersonate
//---------------------------------------------------------------------------


_FX BOOL Proc_CreateProcessInternalW_Impersonate(HANDLE TokenHandle)
{
    HANDLE NewTokenHandle;
    NTSTATUS status;

    if (TokenHandle) {

        OBJECT_ATTRIBUTES objattrs;
        SECURITY_QUALITY_OF_SERVICE QoS;

        InitializeObjectAttributes(&objattrs, NULL, 0, NULL, NULL);
        QoS.Length = sizeof(SECURITY_QUALITY_OF_SERVICE);
        QoS.ImpersonationLevel = SecurityImpersonation;
        QoS.ContextTrackingMode = SECURITY_STATIC_TRACKING;
        QoS.EffectiveOnly = FALSE;
        objattrs.SecurityQualityOfService = &QoS;

        status = NtDuplicateToken(
                    TokenHandle, TOKEN_IMPERSONATE | TOKEN_QUERY, &objattrs,
                    FALSE, TokenImpersonation, &NewTokenHandle);

    } else {

        NewTokenHandle = NULL;
        status = STATUS_SUCCESS;
    }

    if (NT_SUCCESS(status)) {

        status = NtSetInformationThread(
                    NtCurrentThread(), ThreadImpersonationToken,
                    &NewTokenHandle, sizeof(HANDLE));

        if (NewTokenHandle)
            NtClose(NewTokenHandle);
    }

    if (! NT_SUCCESS(status)) {
        SetLastError(ERROR_ACCESS_DENIED);
        return FALSE;
    }

    return TRUE;
}


//---------------------------------------------------------------------------
// Proc_ImpersonateSelf
//---------------------------------------------------------------------------


_FX BOOL Proc_ImpersonateSelf(BOOLEAN Enable)
{
    HANDLE ProcessToken;
    NTSTATUS status;
    BOOL ok = FALSE;

    if (Enable) {

        status = NtOpenProcessToken(
                    NtCurrentProcess(), TOKEN_ALL_ACCESS, &ProcessToken);
        if (NT_SUCCESS(status)) {

            ok = Proc_CreateProcessInternalW_Impersonate(ProcessToken);

            CloseHandle(ProcessToken);
        }

    } else {

        ok = Proc_CreateProcessInternalW_Impersonate(NULL);
    }

    return ok;
}


//---------------------------------------------------------------------------
// Proc_CreateProcessInternalW_3
//---------------------------------------------------------------------------


/*_FX BOOL Proc_CreateProcessInternalW_3(
    HANDLE TokenHandle, WCHAR *cmd, WCHAR *dir, ULONG creation_flags,
    LPSTARTUPINFOW StartupInfo, LPPROCESS_INFORMATION ProcessInformation)
{
    ULONG err;
    BOOL ok;
    BOOLEAN free_dir;

    if (! Proc_CreateProcessInternalW_Impersonate(TokenHandle))
        return FALSE;

    if (dir)
        free_dir = FALSE;
    else {
        dir = Dll_AllocTemp(sizeof(WCHAR) * 8192);
        dir[0] = L'\0';
        RtlGetCurrentDirectory_U(sizeof(WCHAR) * 8190, dir);
        dir[8190] = L'\0';
        free_dir = TRUE;
    }

    creation_flags &= ~CREATE_NEW_CONSOLE;

    ok = SbieDll_RunSandboxed(L"", cmd, dir, creation_flags,
                              StartupInfo, ProcessInformation);

    err = GetLastError();

    if (free_dir)
        Dll_Free(dir);

    Proc_CreateProcessInternalW_Impersonate(NULL);

    SetLastError(err);
    return ok;
}*/


//---------------------------------------------------------------------------
// Proc_SelectCurrentDirectory
//---------------------------------------------------------------------------


_FX WCHAR *Proc_SelectCurrentDirectory(const WCHAR *lpCurrentDirectory)
{
    HANDLE FileHandle;

    WCHAR *path = Dll_Alloc(sizeof(WCHAR) * 8192);

    if (! lpCurrentDirectory) {

        path[0] = L'\0';
        RtlGetCurrentDirectory_U(sizeof(WCHAR) * 8190, path);
        path[8190] = L'\0';

        lpCurrentDirectory = path;
    }

    FileHandle = CreateFileW(
                    lpCurrentDirectory, GENERIC_READ, FILE_SHARE_READ, NULL,
                    OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);

    if (FileHandle != INVALID_HANDLE_VALUE) {

        BOOLEAN IsBoxedPath;
        NTSTATUS status =
                    SbieDll_GetHandlePath(FileHandle, path, &IsBoxedPath);

        NtClose(FileHandle);

        if (NT_SUCCESS(status) || status == STATUS_BAD_INITIAL_PC) {
            if (IsBoxedPath && SbieDll_TranslateNtToDosPath(path)) {

                return path;
            }
        }
    }

    Dll_Free(path);
    return NULL;
}


//---------------------------------------------------------------------------
// Proc_QuoteCommandLine_XP
//---------------------------------------------------------------------------


_FX void Proc_QuoteCommandLine_XP(
    THREAD_DATA *TlsData, const WCHAR *CommandLine, const WCHAR *ImagePath)
{
#ifndef _WIN64

    ULONG  ImageNameLen;
    WCHAR *ImageName;
    WCHAR *CommandPtr, *CommandStart;

    //
    // the system CreateProcessInternal may quote the first argument on
    // the command line.  on Vista and later, we get the quoted string
    // through Proc_RtlCreateProcessParametersEx, but on Windows XP we
    // abort CreateProcessInternal during NtCreateSection, before it can
    // show us the quoted command line, so add the quotes here
    //

    if (Dll_OsBuild >= 6000)
        return;

    if (! CommandLine)
        return;

    if (*CommandLine == L'\"')
        return;

    ImageName = wcsrchr(ImagePath, L'\\');
    if (! ImageName)
        return;
    ++ImageName;
    ImageNameLen = wcslen(ImageName);
    if (! ImageNameLen)
        return;

    //
    // scan the command line for a match on just the image name
    //

    CommandPtr = (WCHAR *)CommandLine;
    while (*CommandPtr && iswspace(*CommandPtr))
        ++CommandPtr;
    CommandStart = CommandPtr;

    while (*CommandPtr) {

        if (_wcsnicmp(CommandPtr, ImageName, ImageNameLen) == 0 &&
                (   iswspace(CommandPtr[ImageNameLen])
                 || CommandPtr[ImageNameLen] == L'\0')) {

            ULONG len = wcslen(CommandStart) + 8;
            WCHAR *buf = Dll_Alloc(len * sizeof(WCHAR));
            *buf = L'\"';
            CommandPtr += ImageNameLen;
            len = CommandPtr - CommandStart;
            wmemcpy(buf + 1, CommandStart, len);
            buf[1 + len] = L'\"';
            buf[1 + len + 1] = L'\0';

            if (wcschr(buf, L' '))
                wcscpy(buf + 1 + len + 1, CommandPtr);
            else {
                // if the part we quoted doesn't contain any spaces
                // then don't use a modified command line
                Dll_Free(buf);
                buf = NULL;
            }

            if (TlsData->proc_command_line)
                Dll_Free(TlsData->proc_command_line);
            TlsData->proc_command_line = buf;
        }

        CommandPtr = wcschr(CommandPtr, L'\\');
        if (! CommandPtr)
            break;
        ++CommandPtr;
    }

#endif ! _WIN64
}


//---------------------------------------------------------------------------
// Proc_FixBatchCommandLine
//---------------------------------------------------------------------------


_FX void Proc_FixBatchCommandLine(
    THREAD_DATA *TlsData, const WCHAR *CommandLine, const WCHAR *ImagePath)
{
    WCHAR *ptr;
    WCHAR *cmd;
    ULONG len;

    //
    // when passing an lpCommandLine for a batch file, and not specifying
    // lpApplication, the system CreateProcessInternalW will try to create
    // a process using the batch file path, and will fail with "not found"
    // instead of "not exe file" if the batch file exists only in the
    // sandbox.  to prepare for this case, we adjust the command line if
    // the batch file is inside the sandbox.
    // see Proc_CreateProcessInternalW above.
    //

    if (! CommandLine)
        return;

    while (*CommandLine == L' ')
        ++CommandLine;

    if (*CommandLine == L'\"') {

        //
        // quoted:  "c:\dir\batch.bat" arguments
        //

        ptr = wcschr(CommandLine + 1, L'"');
        if (ptr) {

            len = wcslen(ImagePath) + wcslen(ptr) + 8;
            cmd = Dll_Alloc(len * sizeof(WCHAR));
            *cmd = L'\"';
            wcscpy(cmd + 1, ImagePath);
            wcscat(cmd, ptr);

            if (TlsData->proc_command_line)
                Dll_Free(TlsData->proc_command_line);
            TlsData->proc_command_line = cmd;

            return;
        }

    } else if (*CommandLine) {

        //
        // unquoted:  dir\batch.bat arguments
        //

        ptr = wcschr(CommandLine, L' ');
        if (! ptr)
            ptr = (WCHAR *)(CommandLine + wcslen(CommandLine));
        if (ptr && ptr > CommandLine) {

            len = wcslen(ImagePath) + wcslen(ptr) + 8;
            cmd = Dll_Alloc(len * sizeof(WCHAR));
            *cmd = L'\"';
            wcscpy(cmd + 1, ImagePath);
            wcscat(cmd, L"\"");
            wcscat(cmd, ptr);

            if (TlsData->proc_command_line)
                Dll_Free(TlsData->proc_command_line);
            TlsData->proc_command_line = cmd;

            return;
        }
    }

    SbieApi_Log(2205, L"Batch Command Line");
}


//---------------------------------------------------------------------------
// Proc_StoreImagePath
//---------------------------------------------------------------------------


_FX void Proc_StoreImagePath(THREAD_DATA *TlsData, HANDLE FileHandle)
{
    WCHAR *path = Dll_Alloc(sizeof(WCHAR) * 8192);

    NTSTATUS status = SbieDll_GetHandlePath(
                        FileHandle, path, &TlsData->proc_image_is_copy);

    if (NT_SUCCESS(status)) {
        if (! SbieDll_TranslateNtToDosPath(path))
            status = STATUS_UNSUCCESSFUL;
    }

    if (TlsData->proc_image_path)
        Dll_Free(TlsData->proc_image_path);

    if (NT_SUCCESS(status))
        TlsData->proc_image_path = path;
    else {
        TlsData->proc_image_path = NULL;
        TlsData->proc_image_is_copy = FALSE;
        Dll_Free(path);
    }
}


//---------------------------------------------------------------------------
// Proc_SectionCallback
//---------------------------------------------------------------------------


_FX NTSTATUS Proc_SectionCallback(HANDLE FileHandle)
{
    //
    // on Windows XP and earlier:  we determine the image path that
    // CreateProcessInternal uses its use of NtCreateSection, which
    // invokes this function (in Ipc_NtCreateSection)
    //
    // earlier versions used RtlCreateProcessParameters however that
    // function is invoked only after a new process object was created
    //

    if (Dll_OsBuild < 6000) {

        ULONG LastError;
        THREAD_DATA *TlsData = Dll_GetTlsData(&LastError);

        if (TlsData->proc_create_process_capture_image) {

            TlsData->proc_create_process_capture_image = FALSE;

            Proc_StoreImagePath(TlsData, FileHandle);

            SetLastError(LastError);
            return STATUS_BAD_INITIAL_PC;
        }
    }

    return STATUS_SUCCESS;
}


//---------------------------------------------------------------------------
// Proc_LdrQueryImageFileExecutionOptionsEx
//---------------------------------------------------------------------------


_FX NTSTATUS Proc_LdrQueryImageFileExecutionOptionsEx(
    PUNICODE_STRING SubKey,
    PCWSTR ValueName,
    ULONG Type,
    PVOID Buffer,
    ULONG BufferSize,
    PULONG ReturnedLength,
    BOOLEAN Wow64)
{
    //
    // Sandboxie on ARM64 requires x86 applications NOT to use the CHPE binaries.
    //
    // This hook causes CreateProcessInternalW to set PsAttributeChpe = 0 which
    // makes the kernel load the regular non hybrid version of ntdll into the new process.
    //
    // See comment in HookImageOptionsEx core/low/init.c for more details.
    //

	if (_wcsicmp(ValueName, L"LoadCHPEBinaries") == 0) {
		*(ULONG*)Buffer = 0;
		return STATUS_SUCCESS;
	}

	return __sys_LdrQueryImageFileExecutionOptionsEx(SubKey, ValueName, Type, Buffer, BufferSize, ReturnedLength, Wow64);
}


//---------------------------------------------------------------------------
// Proc_RtlCreateProcessParametersEx
//---------------------------------------------------------------------------


_FX NTSTATUS Proc_RtlCreateProcessParametersEx(
    void *ProcessParameters,
    UNICODE_STRING *ImagePathName,
    UNICODE_STRING *DllPath,
    UNICODE_STRING *CurrentDirectory,
    UNICODE_STRING *CommandLine,
    void *Environment,
    UNICODE_STRING *WindowTitle,
    UNICODE_STRING *DesktopInfo,
    UNICODE_STRING *ShellInfo,
    UNICODE_STRING *RuntimeData,
    void *UnknownParameter11)
{
    //
    // on Windows Vista and later we can extract the image path from
    // the invocation of RtlCreateProcessParametersEx.  it is invoked
    // before a new process object is created
    //

    NTSTATUS status;
    ULONG LastError;
    THREAD_DATA *TlsData = Dll_GetTlsData(&LastError);

    if (TlsData->proc_create_process_capture_image) {

        HANDLE FileHandle = CreateFileW(
            ImagePathName->Buffer, GENERIC_READ, FILE_SHARE_READ, NULL,
            OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);

        if (FileHandle != INVALID_HANDLE_VALUE) {

            Proc_StoreImagePath(TlsData, FileHandle);

            NtClose(FileHandle);
        }

        //
        // the system may have quoted the first part of the command line,
        // store this final command line
        //

        if (TlsData->proc_command_line)
            Dll_Free(TlsData->proc_command_line);

        if (CommandLine && CommandLine->Length) {
            ULONG len = CommandLine->Length / sizeof(WCHAR);
            WCHAR *buf = Dll_Alloc((len + 1) * sizeof(WCHAR));
            wmemcpy(buf, CommandLine->Buffer, len);
            buf[len] = L'\0';
            TlsData->proc_command_line = buf;

        } else
            TlsData->proc_command_line = NULL;

        //
        // abort CreateProcessInternalW
        //

        status = STATUS_BAD_INITIAL_PC;

    } else {

        //
        // the first invocation for each CreateProcessInternalW is used to
        // identify the image path, for other invocations we call the system
        //

        status = __sys_RtlCreateProcessParametersEx(
            ProcessParameters, ImagePathName, DllPath, CurrentDirectory,
            CommandLine, Environment, WindowTitle, DesktopInfo, ShellInfo,
            RuntimeData, UnknownParameter11);
    }

    SetLastError(LastError);
    return status;
}


//---------------------------------------------------------------------------
// Proc_NtCreateUserProcess
//---------------------------------------------------------------------------


_FX NTSTATUS Proc_NtCreateUserProcess(
    _Out_ PHANDLE ProcessHandle,
    _Out_ PHANDLE ThreadHandle,
    _In_ ACCESS_MASK ProcessDesiredAccess,
    _In_ ACCESS_MASK ThreadDesiredAccess,
    _In_opt_ POBJECT_ATTRIBUTES ProcessObjectAttributes,
    _In_opt_ POBJECT_ATTRIBUTES ThreadObjectAttributes,
    _In_ ULONG ProcessFlags, // PROCESS_CREATE_FLAGS_*
    _In_ ULONG ThreadFlags, // THREAD_CREATE_FLAGS_*
    _In_opt_ PRTL_USER_PROCESS_PARAMETERS ProcessParameters,
    _Inout_ PPS_CREATE_INFO CreateInfo,
    _In_ PPS_ATTRIBUTE_LIST AttributeList)
{
    NTSTATUS status;
    UNICODE_STRING objname;

    SIZE_T ImageNameIndex = -1;
     
    SIZE_T count = (AttributeList->TotalLength - sizeof(SIZE_T)) / sizeof(PS_ATTRIBUTE);
    for (SIZE_T i = 0; i < count; i++) {
        if (AttributeList->Attributes[i].Attribute == 0x00020005) { // PsAttributeValue(PsAttributeImageName, FALSE, TRUE, FALSE);
            ImageNameIndex = i;
            break;
        }
    }
       
    ULONG LastError;
    THREAD_DATA *TlsData = Dll_GetTlsData(&LastError);

    if (TlsData->proc_create_process_capture_image) {

        TlsData->proc_create_process_capture_image = FALSE;

        if (ImageNameIndex != -1) {

            objname.Buffer = (WCHAR*)AttributeList->Attributes[ImageNameIndex].Value;
            objname.Length = (USHORT)AttributeList->Attributes[ImageNameIndex].Size;
            objname.MaximumLength = objname.Length + sizeof(wchar_t);

            HANDLE FileHandle;
            OBJECT_ATTRIBUTES objattrs;
            IO_STATUS_BLOCK IoStatusBlock;

            InitializeObjectAttributes(
                &objattrs, &objname, OBJ_CASE_INSENSITIVE, NULL, NULL);

            status = NtCreateFile(
                &FileHandle, FILE_GENERIC_READ, &objattrs,
                &IoStatusBlock, NULL, 0, FILE_SHARE_READ,
                FILE_OPEN, FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);

            if (NT_SUCCESS(status)) {

                Proc_StoreImagePath(TlsData, FileHandle);

                if (TlsData->proc_image_path && ProcessParameters && ProcessParameters->CommandLine.Buffer) {

                    //Proc_FixBatchCommandLine(TlsData, ProcessParameters->CommandLine.Buffer, TlsData->proc_image_path);

                    WCHAR *cmd = Dll_Alloc(ProcessParameters->CommandLine.Length + sizeof(WCHAR));
                    wcscpy(cmd, ProcessParameters->CommandLine.Buffer);

                    if (TlsData->proc_command_line)
                        Dll_Free(TlsData->proc_command_line);
                    TlsData->proc_command_line = cmd;
                }

                NtClose(FileHandle);
            }
        }

        SetLastError(LastError);
        return STATUS_BAD_INITIAL_PC;
    }

    status = __sys_NtCreateUserProcess(ProcessHandle,
        ThreadHandle,
        ProcessDesiredAccess,
        ThreadDesiredAccess,
        ProcessObjectAttributes,
        ThreadObjectAttributes,
        ProcessFlags,
        ThreadFlags,
        ProcessParameters,
        CreateInfo,
        AttributeList);

    return status;
}

//---------------------------------------------------------------------------
// Proc_CreateProcessWithTokenW
//---------------------------------------------------------------------------


_FX BOOL Proc_CreateProcessWithTokenW(
    HANDLE hToken,
    DWORD dwLogonFlags,
    LPVOID lpApplicationName,
    LPVOID lpCommandLine,
    DWORD dwCreationFlags,
    LPVOID lpEnvironment,
    LPVOID lpCurrentDirectory,
    LPSTARTUPINFOW lpStartupInfo,
    LPPROCESS_INFORMATION lpProcessInformation)
{
    STARTUPINFOW si;
    if (! lpStartupInfo) {
        memzero(&si, sizeof(STARTUPINFO));
        si.cb = sizeof(STARTUPINFO);
        lpStartupInfo = &si;
    }

    return Proc_CreateProcessInternalW(
        hToken, lpApplicationName, lpCommandLine, NULL, NULL, FALSE,
        dwCreationFlags, lpEnvironment, lpCurrentDirectory,
        lpStartupInfo, lpProcessInformation, NULL);
}


//---------------------------------------------------------------------------
// WinExec
//---------------------------------------------------------------------------


_FX UINT Proc_WinExec(LPCSTR lpCmdLine, UINT uCmdShow)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    BOOL ok;

    memzero(&si, sizeof(STARTUPINFO));
    si.cb = sizeof(STARTUPINFO);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = (WORD)uCmdShow;

    memzero(&pi, sizeof(PROCESS_INFORMATION));

   ok = CreateProcessA(
        NULL, (char *)lpCmdLine, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);

    if (ok) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return (UINT)(ULONG_PTR)pi.hProcess;
    } else
        return ERROR_FILE_NOT_FOUND;
}


//---------------------------------------------------------------------------
// Proc_ExitProcess
//---------------------------------------------------------------------------


_FX void Proc_ExitProcess(UINT ExitCode)
{
    if (ExitCode != 0)
        SbieApi_Log(2108, Dll_ImageName);
    __sys_ExitProcess(0);
}


//---------------------------------------------------------------------------
// SbieDll_RunFromHome
//---------------------------------------------------------------------------


_FX BOOLEAN SbieDll_RunFromHome(
    const WCHAR *pgmName, const WCHAR *pgmArgs,
    STARTUPINFOW *si, PROCESS_INFORMATION *pi)
{
    ULONG len, i, err;
    WCHAR *path, *ptr;
    BOOL ok, inherit;
    ULONG creation_flags;

    //
    // get the full path to 'pgm' in the Sandboxie directory:
    // ""\path\to\pgmName" pgmArgs"
    //

    len = MAX_PATH * 2 + wcslen(pgmName);
    if (pgmArgs)
        len += 1 + wcslen(pgmArgs);
    path = Dll_AllocTemp(len * sizeof(WCHAR));

    ptr = wcsrchr(pgmName, L'.');
    if (ptr && _wcsicmp(ptr, L".exe") == 0) {
        path[0] = L'\"';
        i = 1;
    } else
        i = 0;

    if (Dll_HomeDosPath) {
        wcscpy(&path[i], Dll_HomeDosPath);
        wcscat(path, L"\\");
    } else {
        GetModuleFileName(NULL, &path[i], MAX_PATH);
        ptr = wcsrchr(path, L'\\');
        if (ptr)
            ptr[1] = L'\0';
    }

    wcscat(path, pgmName);
    if (i) {
        if (pgmArgs) {
            wcscat(path, L"\" ");
            wcscat(path, pgmArgs);
        } else
            wcscat(path, L"\"");
    }

    //
    // if PROCESS_INFORMATION *pi was not specified, then just return
    // the command line to the caller
    //

    if (! pi) {

        len = (wcslen(path) + 1) * sizeof(WCHAR);
        si->lpReserved = HeapAlloc(GetProcessHeap(), 0, len);
        if (si->lpReserved) {
            memcpy(si->lpReserved, path, len);
            Dll_Free(path);
            return TRUE;
        } else {
            Dll_Free(path);
            return FALSE;
        }
    }

    //
    // run the command
    //

    if (si->lpReserved) {
        inherit = TRUE;
        si->lpReserved = NULL;
    } else
        inherit = FALSE;

    if (si->dwXCountChars == tzuk && si->dwYCountChars == tzuk) {
        creation_flags = ABOVE_NORMAL_PRIORITY_CLASS;
        si->dwXCountChars = si->dwYCountChars = 0;
    } else
        creation_flags = 0;

    memzero(pi, sizeof(PROCESS_INFORMATION));
    ok = CreateProcess(NULL, path, NULL, NULL, inherit, creation_flags,
                       NULL, NULL, si, pi);
    err = GetLastError();

    if ((! ok) && (err == ERROR_ACCESS_DISABLED_BY_POLICY) && Dll_BoxName) {

        //
        // disable SRP/AppLocker for the duration of this CreateProcess
        //

        AdvApi_EnableDisableSRP(FALSE);
        ok = CreateProcess(NULL, path, NULL, NULL, inherit, creation_flags,
                           NULL, NULL, si, pi);
        err = GetLastError();
        AdvApi_EnableDisableSRP(TRUE);
    }

    Dll_Free(path);

    if (! ok) {
        SbieApi_Log(2313, L"%S (%d)", pgmName, err);
        SetLastError(err);
        return FALSE;
    }

    return TRUE;
}


//---------------------------------------------------------------------------
// Proc_CheckMailer
//---------------------------------------------------------------------------


_FX BOOLEAN Proc_CheckMailer(const WCHAR *ImagePath, BOOLEAN IsBoxedPath)
{
    BOOLEAN ok;
    WCHAR *tmp;
    const WCHAR *imgName;
    ULONG imgType;

    BOOLEAN should_check_openfilepath = FALSE;

    if (IsBoxedPath)
        return TRUE;

    imgName = wcsrchr(ImagePath, L'\\');
    if (imgName)
        ++imgName;
    else
        imgName = ImagePath;

    imgType = Dll_GetImageType(imgName);

    //
    // check if image name matches a well-known email program
    //

    if (imgType == DLL_IMAGE_OFFICE_OUTLOOK      ||
        imgType == DLL_IMAGE_WINDOWS_LIVE_MAIL   ||
        imgType == DLL_IMAGE_OTHER_MAIL_CLIENT   ||
        imgType == DLL_IMAGE_MOZILLA_THUNDERBIRD ||
        0)
    {
        should_check_openfilepath = TRUE;
    }

    //
    // compare image name to default mail program
    //

    if (! should_check_openfilepath) {

        WCHAR *mail_pgm = SbieDll_AssocQueryProgram(L"mailto");

        if (mail_pgm) {

            WCHAR *pgmName;
            pgmName = wcsrchr(mail_pgm, L'\\');
            if (pgmName)
                ++pgmName;
            else
                pgmName = mail_pgm;

            if (_wcsicmp(imgName, pgmName) == 0) {

                should_check_openfilepath = TRUE;
            }

            Dll_Free(mail_pgm);
        }
    }

    //
    // ignore rundll32.exe, because Windows Live Mail sets
    // it as the default mail program.
    //
    // ignore opera.exe, because Opera may only be used for
    // browsing and not email
    //
    // ignore other common browsers
    //

    if (_wcsicmp(imgName, L"rundll32.exe") == 0  ||
        imgType == DLL_IMAGE_INTERNET_EXPLORER   ||
        imgType == DLL_IMAGE_MOZILLA_FIREFOX     ||
        imgType == DLL_IMAGE_GOOGLE_CHROME       ||
        imgType == DLL_IMAGE_OTHER_WEB_BROWSER   ||
        0) {

        should_check_openfilepath = FALSE;
    }

    //
    // image name seems to belong to some mail program.  check if
    // the image name is referenced by any OpenFilePath settings
    //

    if (! should_check_openfilepath) {

        ok = TRUE;

    } else {

        WCHAR value[504];
        int idx = 0;
        ok = FALSE;

        memzero(value, sizeof(value));

        while (! ok) {
            LONG rc = SbieApi_QueryConfAsIs(
                NULL, L"OpenFilePath", idx, value, 500 * sizeof(WCHAR));
            ++idx;
            if (rc == 0) {
                tmp = wcschr(value, L',');
                if (tmp) {
                    *tmp = L'\0';
                    if (_wcsicmp(imgName, value) == 0)
                        ok = TRUE;
                }
            } else if (rc != STATUS_BUFFER_TOO_SMALL)
                break;
        }

        while (! ok) {
            LONG rc = SbieApi_QueryConfAsIs(
                NULL, L"OpenPipePath", idx, value, 500 * sizeof(WCHAR));
            ++idx;
            if (rc == 0) {
                tmp = wcschr(value, L',');
                if (tmp) {
                    *tmp = L'\0';
                    if (_wcsicmp(imgName, value) == 0)
                        ok = TRUE;
                }
            } else if (rc != STATUS_BUFFER_TOO_SMALL)
                break;
        }
    }

    if (! ok)
        SbieApi_Log(2212, imgName);

    return ok;
}


//---------------------------------------------------------------------------
// Proc_IsSoftwareUpdateW
//---------------------------------------------------------------------------


_FX BOOLEAN Proc_IsSoftwareUpdateW(const WCHAR *path)
{
    //WCHAR *MatchExe, **MatchDirs, *SoftName;
    //WCHAR *backslash;
    ULONG mp_flags;
    BOOLEAN IsUpdate;

    //
    // don't interfere with browser update sequence if the EXE is inside
    // the sandbox, or if the EXE matches an open path
    //

    if (! path)
        return FALSE;

    if (Ldr_BoxedImage)
        return FALSE;

    mp_flags = SbieDll_MatchPath(L'f', Ldr_ImageTruePath);
    if (PATH_IS_OPEN(mp_flags))
        return FALSE;

    //
    // check if this is a web browser process
    // which was not installed into the sandbox
    //

    //if (Dll_ImageType == DLL_IMAGE_MOZILLA_FIREFOX) {
    //
    //    MatchExe = L"updater.exe";
    //    static WCHAR* Dirs[] = { L"\\mozilla firefox\\updates\\" , L"\\mozilla\\updates\\", L"\\mozilla firefox\\", L""};
    //    MatchDirs = Dirs;
    //    SoftName = L"Mozilla Firefox";
    //
    //} else if (Dll_ImageType == DLL_IMAGE_GOOGLE_UPDATE) {
    //
    //    if (! Proc_IsProcessRunning(L"chrome.exe"))
    //        return FALSE;
    //
    //    MatchExe = L"chrome_installer.exe";
    //    static WCHAR* Dirs[] = { L"\\google\\update\\", L""};
    //    MatchDirs = Dirs;
    //    SoftName = L"Google Chrome";
    //
    //} else if (Dll_ImageType == DLL_IMAGE_SANDBOXIE_DCOMLAUNCH) {
    //
    //    if (! Proc_IsProcessRunning(L"msedge.exe"))
    //        return FALSE;
    //
    //    MatchExe = L"microsoftedgeupdatebroker.exe";
    //    static WCHAR* Dirs[] = { L"\\microsoft\\edgeupdate", L""};
    //    MatchDirs = Dirs;
    //    SoftName = L"Microsoft Edge";
    //
    //} else
    //    return FALSE;

    //
    // check if launching an update process
    //

    //IsUpdate = FALSE;
    //
    //backslash = wcsrchr(path, L'\\');
    //if (backslash && _wcsnicmp(backslash + 1, MatchExe, wcslen(MatchExe)) == 0) {
    //
    //    ULONG len = wcslen(path) + 1;
    //    WCHAR *path2 = Dll_AllocTemp(len * sizeof(WCHAR));
    //    wmemcpy(path2, path, len);
    //    _wcslwr(path2);
    //
    //    for (WCHAR** MatchDir = MatchDirs; (*MatchDir)[0] != L'\0'; MatchDir++) {
    //
    //        if (wcsistr(path2, *MatchDir)) {
    //
    //            IsUpdate = TRUE;
    //            break;
    //        }
    //    }
    //
    //    Dll_Free(path2);
    //}

    IsUpdate = SbieDll_CheckPatternInList(path, wcslen(path), NULL, L"SoftwareUpdater");

    //
    // issue message and return
    //

    if (IsUpdate) {

        //SbieApi_Log(2191, SoftName);
        SbieApi_Log(2191, Dll_ImageName);
        SbieApi_Log(2192, NULL);
        //SbieApi_Log(2193, NULL);
    }

    return IsUpdate;
}


//---------------------------------------------------------------------------
// Proc_IsProcessRunning
//---------------------------------------------------------------------------


//_FX BOOLEAN Proc_IsProcessRunning(const WCHAR *ImageToFind)
//{
//    ULONG *pids, i;
//    BOOLEAN found = FALSE;
//
//    ULONG pid_count = 0;
//    SbieApi_EnumProcessEx(NULL, FALSE, -1, NULL, &pid_count); // query count
//    pid_count += 128;
//
//    pids = Dll_AllocTemp(sizeof(ULONG) * pid_count);
//    SbieApi_EnumProcessEx(NULL, FALSE, -1, pids, &pid_count); // query pids
//
//    for (i = 0; i < pid_count; ++i) {
//
//        WCHAR image[128];
//        HANDLE pids_i = (HANDLE) (ULONG_PTR) pids[i];
//        SbieApi_QueryProcess(pids_i, NULL, image, NULL, NULL);
//        if (_wcsicmp(image, ImageToFind) == 0) {
//
//            found = TRUE;
//            break;
//        }
//    }
//
//    Dll_Free(pids);
//    return found;
//}


//---------------------------------------------------------------------------
// Proc_IsSplWow64
//---------------------------------------------------------------------------

#ifndef _WIN64
_FX BOOLEAN Proc_IsSplWow64(
    const WCHAR *lpApplicationName, const WCHAR *lpCommandLine,
    LPPROCESS_INFORMATION lpProcessInformation)
{
    //
    // if this is WINSPOOL.DLL trying to launch splwow64.exe, then
    // we need to adjust the integrity level parameter on the command line

    WCHAR *ptr;
    if (! Dll_IsWow64)
        return FALSE;
    if (! lpApplicationName)
        return FALSE;
    ptr = wcsrchr(lpApplicationName, L'\\');
    if (! ptr)
        return FALSE;
    if (_wcsnicmp(ptr, L"\\splwow64.exe", 13) != 0)
        return FALSE;

    ptr = wcsrchr(lpCommandLine, L' ');
    if (! ptr)
        return FALSE;
    ptr[1] = L'0';
    ptr[2] = L'\0';

    return TRUE;
}
#endif

//---------------------------------------------------------------------------
// Proc_Init_AdvPack
//---------------------------------------------------------------------------


_FX BOOLEAN Proc_Init_AdvPack(HMODULE module)
{
    //
    // in Secure_Init, we are faking administrator status
    // for Internet Explorer tab process to prevent use of
    // the Protected Mode ActiveX Installation Broker
    // but this means that an ActiveX installation which involves running
    // an EXE file may not elevate correctly.
    // so we hook RunSetupCommand to force elevation.
    //

    extern BOOLEAN Secure_IsInternetExplorerTabProcess;

    if (module && Dll_OsBuild >= 6000
               && Secure_IsInternetExplorerTabProcess) {

        P_RunSetupCommandW RunSetupCommandW = (P_RunSetupCommandW)
            GetProcAddress(module, "RunSetupCommandW");
        if (RunSetupCommandW) {
            SBIEDLL_HOOK(Proc_,RunSetupCommandW);
        }
    }

    return TRUE;
}


//---------------------------------------------------------------------------
// Proc_RunSetupCommandW
//---------------------------------------------------------------------------


_FX HRESULT Proc_RunSetupCommandW(
    HWND hWnd,
    const WCHAR *szCmdName,
    const WCHAR *szInfSection,
    const WCHAR *szDir,
    const WCHAR *szTitle,
    HANDLE *phEXE,
    ULONG dwFlags,
    void *pvReserved)
{
    THREAD_DATA *TlsData = Dll_GetTlsData(NULL);
    HRESULT hr;
    TlsData->proc_create_process_force_elevate = TRUE;
    hr = __sys_RunSetupCommandW(
        hWnd, szCmdName, szInfSection, szDir, szTitle, phEXE, dwFlags,
        pvReserved);
    TlsData->proc_create_process_force_elevate = FALSE;
    return hr;
}


//---------------------------------------------------------------------------
// Proc_IsForcedElevation
//---------------------------------------------------------------------------


_FX BOOLEAN Proc_IsForcedElevation(
    const WCHAR *lpCommandLine,
    const WCHAR *lpCurrentDirectory,
    LPPROCESS_INFORMATION lpProcessInformation)
{
    THREAD_DATA *TlsData = Dll_GetTlsData(NULL);
    WCHAR *cmd, *dir;
    ULONG len;
    BOOL ok, cancelled;

    //
    // force elevation.  note that even when Drop Rights is in effect,
    // we still want to elevate in order to display a message about
    // this operation, and then return FALSE to start a normal process
    //

    if (! TlsData->proc_create_process_force_elevate)
        return FALSE;
    TlsData->proc_create_process_force_elevate = FALSE;

    len = (wcslen(lpCommandLine) + 1) * sizeof(WCHAR);
    cmd = Dll_AllocTemp(len);
    memcpy(cmd, lpCommandLine, len);
    len = (wcslen(lpCurrentDirectory) + 1) * sizeof(WCHAR);
    dir = Dll_AllocTemp(len);
    memcpy(dir, lpCurrentDirectory, len);

    cancelled = FALSE;
    ok = SH32_DoRunAs(cmd, dir, lpProcessInformation, &cancelled);

    Dll_Free(dir);
    Dll_Free(cmd);

    if (ok) {
        SetLastError(ERROR_SUCCESS);
        return TRUE;
    }

    if (cancelled && (Dll_ProcessFlags & SBIE_FLAG_DROP_RIGHTS))
        cancelled = FALSE;

    if (cancelled) {
        SetLastError(ERROR_CANCELLED);
        return TRUE;
    }

    return FALSE;
}


//---------------------------------------------------------------------------
// Proc_WaitForParentExit
//---------------------------------------------------------------------------


_FX ULONG Proc_WaitForParentExit(void *DoExitProcess)
{
    NTSTATUS status;
    ULONG len;
    PROCESS_BASIC_INFORMATION info;
    HANDLE hParentProcess;
    P_NtQueryInformationProcess pNtQueryInformationProcess =
        __sys_NtQueryInformationProcess ? __sys_NtQueryInformationProcess : NtQueryInformationProcess;

    status = pNtQueryInformationProcess(
        NtCurrentProcess(), ProcessBasicInformation,
        &info, sizeof(PROCESS_BASIC_INFORMATION), &len);

    if (! NT_SUCCESS(status))
        hParentProcess = NULL;
    else {
        hParentProcess = OpenProcess(
            SYNCHRONIZE, FALSE, (ULONG)info.InheritedFromUniqueProcessId);
    }
    if (! hParentProcess)
        hParentProcess = NtCurrentProcess();

    WaitForSingleObject(hParentProcess, INFINITE);

    if (DoExitProcess)
        ExitProcess(0);
    return 0;
}


//---------------------------------------------------------------------------
// Proc_GetRtlUserProcessParameters
//---------------------------------------------------------------------------


_FX RTL_USER_PROCESS_PARAMETERS *Proc_GetRtlUserProcessParameters(void)
{
    RTL_USER_PROCESS_PARAMETERS *ProcessParms =
        (RTL_USER_PROCESS_PARAMETERS *)
#ifdef _WIN64
            (*(ULONG_PTR *)(NtCurrentPeb() + 0x20));
#else
            (*(ULONG_PTR *)(NtCurrentPeb() + 0x10));
#endif _WIN64
    return ProcessParms;
}


//---------------------------------------------------------------------------
// Proc_NtSetInformationProcess
//---------------------------------------------------------------------------


_FX NTSTATUS Proc_NtSetInformationProcess(
    HANDLE ProcessHandle, ULONG InfoClass, void *Info, ULONG InfoLength)
{
    NTSTATUS status;

    //
    // CreateProcessAsUser involves a call to NtSetInformationProcess after
    // the new process was created, but we want to disregard such a call
    // because we already set the proper token in CreateProcessInternalW.
    //

    if (InfoClass == ProcessAccessToken
            && ProcessHandle == Proc_LastCreatedProcessHandle) {

        status = STATUS_SUCCESS;

    } else {

        status = __sys_NtSetInformationProcess(
                                ProcessHandle, InfoClass, Info, InfoLength);

        if ((InfoClass == ProcessAccessToken) && (! NT_SUCCESS(status))) {

            //SbieApi_Log(2205, L"SetInformationProcess");
        }
    }

    return status;
}

//---------------------------------------------------------------------------
// Proc_NtQueryInformationProcess
//---------------------------------------------------------------------------

_FX NTSTATUS Proc_NtQueryInformationProcess(
    HANDLE ProcessHandle, PROCESSINFOCLASS ProcessInformationClass, PVOID ProcessInformation, ULONG ProcessInformationLength, PULONG ReturnLength)
{
    NTSTATUS status;

    status = __sys_NtQueryInformationProcess(
        ProcessHandle, ProcessInformationClass, ProcessInformation, ProcessInformationLength, ReturnLength);

    if (Dll_ServicesProcessId && (ProcessInformationClass == ProcessBasicInformation) &&
        NT_SUCCESS(status) && ProcessInformation &&
        ProcessInformationLength >= sizeof(PROCESS_BASIC_INFORMATION)) {

        PROCESS_BASIC_INFORMATION *pbi = (PROCESS_BASIC_INFORMATION *)ProcessInformation;
        if (pbi->UniqueProcessId == (ULONG_PTR)Dll_ProcessId)
            pbi->InheritedFromUniqueProcessId = Dll_ServicesProcessId;
    }
    else if ((ProcessInformationClass == ProcessImageFileName) && (NT_SUCCESS(status))) {    // caller requesting image file name?
        if (NT_SUCCESS(SbieApi_QueryProcess(ProcessHandle, NULL, NULL, NULL, NULL)))    // is process sandboxed?
        {
            WCHAR *TruePath, *CopyPath;
            if (NT_SUCCESS(File_GetName(NULL, (UNICODE_STRING*)ProcessInformation, &TruePath, &CopyPath, NULL)))
                RtlInitUnicodeString((UNICODE_STRING*)ProcessInformation, TruePath);    // return non-sandboxed path so caller can't tell he's sandboxed.
        }
    }
    else if ((ProcessInformationClass == ProcessImageFileNameWin32) && (NT_SUCCESS(status))) {
        if (ProcessInformation) {
            UNICODE_STRING *ImageName = (UNICODE_STRING*)ProcessInformation;
            ULONG nameLen = ImageName->Length / sizeof(WCHAR);

            if (Dll_BoxFileDosPath && Dll_BoxFileDosPathLen
                && ImageName->Buffer
                && nameLen >= Dll_BoxFileDosPathLen
                && _wcsnicmp(ImageName->Buffer, Dll_BoxFileDosPath, Dll_BoxFileDosPathLen) == 0)
            {
                WCHAR *BoxedPath = Dll_AllocTemp((nameLen + 1) * sizeof(WCHAR));
                if (BoxedPath) {
                    WCHAR *TruePath;

                    wmemcpy(BoxedPath, ImageName->Buffer, nameLen);
                    BoxedPath[nameLen] = L'\0';

                    TruePath = File_GetTruePathForBoxedPath(BoxedPath, TRUE);
                    if (TruePath) {
                        ULONG trueLen = wcslen(TruePath);
                        THREAD_DATA *TlsData = Dll_GetTlsData(NULL);
                        WCHAR *ImagePath = Dll_GetTlsNameBuffer(
                            TlsData, TRUE_NAME_BUFFER, (trueLen + 1) * sizeof(WCHAR));
                        wmemcpy(ImagePath, TruePath, trueLen + 1);
                        RtlInitUnicodeString(ImageName, ImagePath);
                        Dll_Free(TruePath);
                    }

                    Dll_Free(BoxedPath);
                }
            }
        }
    }

	/*if (ProcessInformationClass == ProcessImageFileName && ProcessInformation != NULL) {

		ULONG tmplen;
		PUNICODE_STRING fileName = (PUNICODE_STRING)ProcessInformation;

		tmplen = File_NtQueryObjectName(fileName, fileName->MaximumLength);

		if (tmplen)
			outlen = sizeof(UNICODE_STRING) + tmplen;
	}*/

    return status;
}


//---------------------------------------------------------------------------
// Proc_NtCreateProcessEx
//---------------------------------------------------------------------------


_FX NTSTATUS Proc_NtCreateProcessEx(
    HANDLE *ProcessHandle, ACCESS_MASK DesiredAccess,
    OBJECT_ATTRIBUTES *ObjectAttributes, HANDLE *ParentProcessHandle,
    BOOLEAN InheritHandles, HANDLE SectionHandle, HANDLE DebugPort,
    HANDLE ExceptionPort, ULONG  UnknownExtraParameter)
{
    //
    // Ntdll!PssNtCaptureSnapshot uses NtCreateProcessEx directly,
    // but we only support process creation through CreateProcessInternal
    //
    SbieApi_Log(2205, L"NtCreateProcessEx (%d)", Dll_ProcessId);
    return STATUS_ACCESS_DENIED;
}


//---------------------------------------------------------------------------
// Proc_RestartProcessOutOfPcaJob
//---------------------------------------------------------------------------


_FX void Proc_RestartProcessOutOfPcaJob(void)
{
    WCHAR *CommandLine;
    WCHAR *Directory;
    HANDLE FileHandle;
    STARTUPINFO StartupInfo;
    PROCESS_INFORMATION ProcessInformation;
    BOOL ok;

    //
    // if this is a forced process that was started by a parent process
    // which is inside a Program Compatibility Assistant (PCA) job, then
    // this current process is also in the same PCA job, and can't be
    // placed in the sandbox job by GuiServer::InitProcess in SbieSvc.
    //
    // this scenario is detected by Process_NotifyProcess_Create
    // in core/drv/process.c and the SBIE_FLAG_PROCESS_IN_PCA_JOB is set
    // which causes Dll_Ordinal1 to call us.
    //
    // we work around the PCA job problem by getting SbieSvc to start
    // a new instance of the current process, which would be outside
    // the PCA job, and therefore can be put into the sandbox job.
    //

    if (! Proc_ImpersonateSelf(TRUE))
        return;

    CommandLine = Dll_AllocTemp(sizeof(WCHAR) * 8192);
    wcscpy(CommandLine, GetCommandLine());

    Directory = Dll_AllocTemp(sizeof(WCHAR) * 8192);
    Directory[0] = L'\0';
    RtlGetCurrentDirectory_U(sizeof(WCHAR) * 8190, Directory);
    Directory[8190] = L'\0';

    FileHandle = CreateFile(
                    Directory, FILE_GENERIC_READ, FILE_SHARE_VALID_FLAGS,
                    NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);

    if (FileHandle != INVALID_HANDLE_VALUE) {

        //
        // if the directory exists in the sandbox, we want to specify
        // the path inside the sandbox, in case there is no corresponding
        // directory outside the sandbox
        //

        BOOLEAN is_copy;
        WCHAR *BoxedDirectory = Dll_AllocTemp(sizeof(WCHAR) * 8192);
        NTSTATUS status =
            SbieDll_GetHandlePath(FileHandle, BoxedDirectory, &is_copy);

        if (NT_SUCCESS(status) &&
                        SbieDll_TranslateNtToDosPath(BoxedDirectory)) {

            wcscpy(Directory, BoxedDirectory);
        }

        CloseHandle(FileHandle);
    }

    memzero(&StartupInfo, sizeof(STARTUPINFO));
    StartupInfo.cb = sizeof(STARTUPINFO);
    StartupInfo.dwFlags = STARTF_FORCEOFFFEEDBACK;
    memzero(&ProcessInformation, sizeof(PROCESS_INFORMATION));

    ok = SbieDll_RunSandboxedEx(L"", CommandLine, Directory, 0,
                                &StartupInfo, &ProcessInformation, TRUE);

    if (ok) {
        if(Dll_OsBuild < 15025) {
            WaitForSingleObject(ProcessInformation.hProcess, INFINITE);
        }
        else {
            WaitForSingleObject(ProcessInformation.hProcess, 250);
        }
    }

    ExitProcess(0);
}
