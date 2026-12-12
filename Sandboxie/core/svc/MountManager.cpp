/*
 * Copyright 2023 David Xanatos, xanasoft.com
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
// Mount Manager
//---------------------------------------------------------------------------

#include "stdafx.h"

#include "MountManager.h"
#include "ProcessServer.h"
#include "core/drv/api_defs.h"
#include "MountManagerWire.h"
#include "common/win32_ntddk.h"
#include <winioctl.h>
#include <psapi.h>
#include <wtsapi32.h>
#include "common/my_version.h"
#include <algorithm>
#include "../../../SandboxieTools/ImBox/ImBox.h"
#include "../dll/sbiedll.h"
#include "core/drv/verify.h"


//---------------------------------------------------------------------------
// Defines
//---------------------------------------------------------------------------


#define REPARSE_MOUNTPOINT_HEADER_SIZE 8

#define IMDISK_DEVICE_LEN 14
#define IMDISK_DEVICE L"\\Device\\ImDisk"
#define SBIEDISK_LABEL L"Sandbox"
#define RAMDISK_IMAGE L"RamDisk"

#define IMBOX_PROXY L"ImBox_Proxy"
#define IMBOX_EVENT L"ImBox_Event"
#define IMBOX_SECTION L"ImBox_Section"


//---------------------------------------------------------------------------
// Structures and Types
//---------------------------------------------------------------------------


typedef int (*P_SHCreateDirectoryExW)(HWND hwnd, LPCWSTR pszPath, const SECURITY_ATTRIBUTES* psa);

// from winfile
typedef BOOLEAN(*FMIFS_CALLBACK)(ULONG PacketType, ULONG PacketLength, PVOID PacketData);
typedef void (WINAPI* PFORMAT) (PWSTR DriveName, ULONG MediaType, PWSTR FileSystemName, PWSTR Label, BOOLEAN Quick, FMIFS_CALLBACK Callback);

struct BOX_MOUNT
{
    std::wstring NtPath;
    std::wstring ImageFile;
    bool Protected = false;
    bool Unmounting = false;
    //int RefCount = 0;
    HANDLE ProcessHandle = NULL;
};

struct BOX_ROOT
{
    std::shared_ptr<BOX_MOUNT> Mount;
    ULONG session_id;
    bool InUse = false;
    bool AutoUnmount = false;
    std::wstring Path;
};


//---------------------------------------------------------------------------
// Functions
//---------------------------------------------------------------------------


extern "C" {

    HANDLE WINAPI ImDiskOpenDeviceByMountPoint(LPCWSTR MountPoint, DWORD AccessMode);
    BOOL WINAPI IsImDiskDriverReady();
    BOOL WINAPI ImDiskGetDeviceListEx(IN ULONG ListLength, OUT ULONG* DeviceList);
    WCHAR WINAPI ImDiskFindFreeDriveLetter();
}

std::wstring GetVolumeLabel(const std::wstring& NtPath);
std::wstring ImDiskQueryDeviceProxy(const std::wstring& FileName);
ULONGLONG ImDiskQueryDeviceSize(const std::wstring& FileName);


//---------------------------------------------------------------------------
// Variables
//---------------------------------------------------------------------------


P_SHCreateDirectoryExW __sys_SHCreateDirectoryExW = NULL;

MountManager* MountManager::m_instance = NULL;


//---------------------------------------------------------------------------
// Constructor
//---------------------------------------------------------------------------


MountManager::MountManager(PipeServer *pipeServer)
{
    InitializeCriticalSection(&m_CritSec);

    HMODULE shell32 = LoadLibrary(L"shell32.dll");
    __sys_SHCreateDirectoryExW = (P_SHCreateDirectoryExW)GetProcAddress(shell32, "SHCreateDirectoryExW");

    //m_hCleanUpThread = INVALID_HANDLE_VALUE;

    pipeServer->Register(MSGID_IMBOX, this, Handler);

    // todo: find mounted disks

    m_instance = this;
}


//---------------------------------------------------------------------------
// MountManager
//---------------------------------------------------------------------------


MountManager *MountManager::GetInstance()
{
    return m_instance;
}


//---------------------------------------------------------------------------
// Shutdown
//---------------------------------------------------------------------------


void MountManager::Shutdown()
{
    if (m_instance) {

        m_instance->UnmountAll();

        //for (int i = 0; i < 10 * 10 && m_instance->m_hCleanUpThread != INVALID_HANDLE_VALUE; i++)
        //    Sleep(100);

        delete m_instance;
        m_instance = NULL;
    }
}


//---------------------------------------------------------------------------
// ImBox_IsFieldTerminated
//---------------------------------------------------------------------------


// Returns true if the fixed size character field pField[count] contains a
// terminating NUL.  A field that does not must be rejected before it is
// used: every string operation applied to it would run on into the fields
// that follow, and the driver copies reg_root into a fixed size buffer of
// its own, where an over long name overflows kernel memory.

static bool ImBox_IsFieldTerminated(const WCHAR *pField, size_t count)
{
    for (size_t i = 0; i < count; i++) {
        if (pField[i] == L'\0')
            return true;
    }

    return false;
}


//---------------------------------------------------------------------------
// ImBox_IsTailTerminated
//---------------------------------------------------------------------------


// Returns true if the variable length string that starts at pTail is NUL
// terminated before the end of the request message.  The length check each
// handler performs only guarantees the first character of such a field.

static bool ImBox_IsTailTerminated(const MSG_HEADER *msg, const WCHAR *pTail)
{
    const UCHAR *end = (const UCHAR *)msg + msg->length;
    const UCHAR *ptr = (const UCHAR *)pTail;

    if (ptr < (const UCHAR *)msg || ptr + sizeof(WCHAR) > end)
        return false;

    return ImBox_IsFieldTerminated(pTail, (end - ptr) / sizeof(WCHAR));
}


//---------------------------------------------------------------------------
// Handler
//---------------------------------------------------------------------------


MSG_HEADER *MountManager::Handler(void *_this, MSG_HEADER *msg)
{
    MountManager *pThis = (MountManager *)_this;

    HANDLE idProcess = (HANDLE)(ULONG_PTR)PipeServer::GetCallerProcessId();

    if (0 == SbieApi_QueryProcess(idProcess, NULL, NULL, NULL, NULL))
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    if (msg->msgid == MSGID_IMBOX_CREATE) {
        return pThis->CreateHandler(msg);
    }

    if (msg->msgid == MSGID_IMBOX_MOUNT) {
        return pThis->MountHandler(msg);
    }

    if (msg->msgid == MSGID_IMBOX_UNMOUNT) {
        return pThis->UnmountHandler(msg);
    }

    if (msg->msgid == MSGID_IMBOX_ENUM) {
        return pThis->EnumHandler(msg);
    }

    if (msg->msgid == MSGID_IMBOX_QUERY) {
        return pThis->QueryHandler(msg);
    }

    if (msg->msgid == MSGID_IMBOX_UPDATE) {
        return pThis->UpdateHandler(msg);
    }

    return NULL;
}


//---------------------------------------------------------------------------
// CreateHandler
//---------------------------------------------------------------------------


MSG_HEADER *MountManager::CreateHandler(MSG_HEADER *msg)
{
    //
    // parse request packet
    //

    IMBOX_CREATE_REQ *req = (IMBOX_CREATE_REQ *)msg;
    if (req->h.length < sizeof(IMBOX_CREATE_REQ))
        return SHORT_REPLY(ERROR_INVALID_PARAMETER);

    //
    // validate the caller supplied strings before any string use
    //

    if (! ImBox_IsFieldTerminated(req->password, ARRAYSIZE(req->password)))
        return SHORT_REPLY(ERROR_INVALID_PARAMETER);

    if (! ImBox_IsTailTerminated(msg, req->file_root))
        return SHORT_REPLY(ERROR_INVALID_PARAMETER);

    WCHAR *file_root_sep = wcsrchr(req->file_root, L'\\');
    if (! file_root_sep)
        return SHORT_REPLY(ERROR_INVALID_PARAMETER);

    ULONG session_id = PipeServer::GetCallerSessionId();

    std::wstring ImageFile = GetImageFileName(req->file_root);

    std::wstring RootPath(req->file_root, file_root_sep);
    HANDLE handle = OpenOrCreateNtFolder(RootPath.c_str(), eImpPipeCaller); // caller-supplied host path
    if (!handle)
        return SHORT_REPLY(ERROR_PATH_NOT_FOUND);
    CloseHandle(handle);

    //
    // create the image as the caller and hand ImBox only the handle, so it
    // can only land where the caller could create it, see OpenImageFile
    //

    bool bCreated = false;
    HANDLE hImage = OpenImageFile(ImageFile, GENERIC_READ | GENERIC_WRITE, true, eImpPipeCaller, session_id, &bCreated);
    if (!hImage)
        return SHORT_REPLY(ERROR_ACCESS_DENIED);

    std::shared_ptr<BOX_MOUNT> pMount = MountImDisk(ImageFile, req->password, req->image_size, session_id, NULL, 0, hImage);

    if (!pMount && bCreated) {

        //
        // remove the empty file we created for it, by path and so as the
        // caller, never as SYSTEM;  close our handle first, it does not
        // share delete
        //

        LARGE_INTEGER Size = { 0 };
        bool bEmpty = GetFileSizeEx(hImage, &Size) && Size.QuadPart == 0;
        CloseHandle(hImage);
        hImage = NULL;

        HANDLE hToken = NULL;
        bool impersonating = false;
        if (bEmpty && BeginImpersonation(eImpPipeCaller, session_id, &hToken, &impersonating)) {
            DeleteFileW(ImageFile.c_str());
            EndImpersonation(hToken, impersonating);
        }
    }

    if (hImage)
        CloseHandle(hImage); // ImBox has its own duplicate

    if(!pMount)
        return SHORT_REPLY(ERROR_FUNCTION_FAILED);

    UnmountImDisk(pMount->NtPath, pMount->ProcessHandle);
    return SHORT_REPLY(ERROR_SUCCESS);
}


//---------------------------------------------------------------------------
// MountHandler
//---------------------------------------------------------------------------


MSG_HEADER *MountManager::MountHandler(MSG_HEADER *msg)
{
    //
    // parse request packet
    //

    IMBOX_MOUNT_REQ *req = (IMBOX_MOUNT_REQ *)msg;
    if (req->h.length < sizeof(IMBOX_MOUNT_REQ))
        return SHORT_REPLY(ERROR_INVALID_PARAMETER);

    //
    // validate the caller supplied strings before any string use, including
    // the root lookup;  reg_root is also handed to the driver below
    //

    if (! ImBox_IsFieldTerminated(req->password, ARRAYSIZE(req->password)))
        return SHORT_REPLY(ERROR_INVALID_PARAMETER);

    if (! ImBox_IsFieldTerminated(req->reg_root, ARRAYSIZE(req->reg_root)))
        return SHORT_REPLY(ERROR_INVALID_PARAMETER);

    if (! ImBox_IsTailTerminated(msg, req->file_root))
        return SHORT_REPLY(ERROR_INVALID_PARAMETER);

    ULONG session_id = PipeServer::GetCallerSessionId();

    std::wstring ImageFile = GetImageFileName(req->file_root);

    //
    // open the image as the caller and hand ImBox only the handle, see
    // OpenImageFile;  an image that is already mounted is reused only
    // when the caller can read it
    //

    std::shared_ptr<BOX_MOUNT> pMount = FindImDisk(ImageFile, session_id);
    if (pMount) {
        if (!CheckImageAccess(ImageFile, eImpPipeCaller, session_id))
            return SHORT_REPLY(ERROR_ACCESS_DENIED);
    }
    else {
        HANDLE hImage = OpenImageFile(ImageFile, GENERIC_READ | GENERIC_WRITE, false, eImpPipeCaller, session_id);
        if (!hImage)
            return SHORT_REPLY(ERROR_ACCESS_DENIED);
        pMount = MountImDisk(ImageFile, req->password, 0, session_id, NULL, 0, hImage);
        CloseHandle(hImage); // ImBox has its own duplicate
        if (!pMount)
            return SHORT_REPLY(ERROR_FUNCTION_FAILED);
    }

    ULONG errlvl = 0;
    std::wstring TargetNtPath = pMount->NtPath;

    if (req->protect_root) {

        ULONG admin_only = req->admin_only ? 1 : 0;

        if (NT_SUCCESS(SbieApi_Call(API_PROTECT_ROOT, 3, req->reg_root, TargetNtPath.c_str(), admin_only)))
            pMount->Protected = true;
    }


    std::shared_ptr<BOX_ROOT> pRoot = GetBoxRootLocked(req->reg_root, true, session_id);

    pRoot->AutoUnmount = req->auto_unmount;
    pRoot->Mount = pMount;
    //pRoot->Mount->RefCount++;
    pRoot->Path = req->file_root;

    LeaveCriticalSection(&m_CritSec);


    if (TargetNtPath.back() != L'\\') TargetNtPath.push_back(L'\\');
    TargetNtPath += SBIEDISK_LABEL;
    HANDLE handle = OpenOrCreateNtFolder(TargetNtPath.c_str());
    if (!handle)
        errlvl = 0x12;
    else 
    {
        CloseHandle(handle);

        errlvl = CreateJunction(TargetNtPath, req->file_root, session_id, eImpPipeCaller); // caller-supplied host path
    }

    if (errlvl != 0) {

        //ULONG err = GetLastError();
        
        ReleaseBoxRoot(req->reg_root, true, session_id);

        return SHORT_REPLY(ERROR_FUNCTION_FAILED);
    }
    return SHORT_REPLY(ERROR_SUCCESS);
}


//---------------------------------------------------------------------------
// UnmountHandler
//---------------------------------------------------------------------------


MSG_HEADER *MountManager::UnmountHandler(MSG_HEADER *msg)
{
    //
    // parse request packet
    //

    IMBOX_UNMOUNT_REQ *req = (IMBOX_UNMOUNT_REQ *)msg;
    if (req->h.length < sizeof(IMBOX_UNMOUNT_REQ))
        return SHORT_REPLY(ERROR_INVALID_PARAMETER);

    if (! ImBox_IsFieldTerminated(req->reg_root, ARRAYSIZE(req->reg_root)))
        return SHORT_REPLY(ERROR_INVALID_PARAMETER);

    ULONG session_id = PipeServer::GetCallerSessionId();

    std::shared_ptr<BOX_ROOT> pRoot = GetBoxRootLocked(req->reg_root, false, session_id);
    if(!pRoot)
        return SHORT_REPLY(ERROR_SUCCESS);

    bool ok = false;

    if (!pRoot->InUse) {

        RemoveJunction(pRoot->Path, session_id);

        if (pRoot->Mount->Protected)
            SbieApi_Call(API_UNPROTECT_ROOT, 1, req->reg_root);

        ok = UnmountImDiskLocked(pRoot->Mount, session_id);
    }

    LeaveCriticalSection(&m_CritSec);

    if(!ok)
        return SHORT_REPLY(ERROR_FUNCTION_FAILED);
    return SHORT_REPLY(ERROR_SUCCESS);
}


//---------------------------------------------------------------------------
// EnumHandler
//---------------------------------------------------------------------------


MSG_HEADER *MountManager::EnumHandler(MSG_HEADER *msg)
{
    //
    // parse request packet
    //

    IMBOX_ENUM_REQ *req = (IMBOX_ENUM_REQ *)msg;
    if (req->h.length < sizeof(IMBOX_ENUM_REQ))
        return SHORT_REPLY(ERROR_INVALID_PARAMETER);

    if(!IsImDiskDriverReady())
        return SHORT_REPLY(ERROR_DEVICE_NOT_AVAILABLE);

    EnterCriticalSection(&m_CritSec);

    //
    // size the reply from the stored names rather than assuming each one
    // fits MAX_REG_ROOT_LEN characters
    //

    ULONG rpl_len = sizeof(IMBOX_ENUM_RPL) + sizeof(WCHAR);

    for (auto I = m_RootMap.begin(); I != m_RootMap.end(); I++)
        rpl_len += (ULONG)((I->first.size() + 1) * sizeof(WCHAR));

    IMBOX_ENUM_RPL *rpl = (IMBOX_ENUM_RPL *)LONG_REPLY(rpl_len);
    if (rpl) {

        rpl->h.status = ERROR_SUCCESS;

        //
        // AllocMsg does not zero the reply body, and the sizing above
        // reserves a few bytes more than the names occupy;  clear the
        // whole name area so the unused tail cannot leak uninitialized
        // service pool memory to the caller (CWE-908)
        //

        memset(rpl->reg_roots, 0,
               rpl_len - FIELD_OFFSET(IMBOX_ENUM_RPL, reg_roots));

        WCHAR *reg_roots = rpl->reg_roots;
        for (auto I = m_RootMap.begin(); I != m_RootMap.end(); I++) {
            wcscpy(reg_roots, I->first.c_str());
            reg_roots += wcslen(reg_roots) + 1;
        }
        *reg_roots = L'\0';
    }

    LeaveCriticalSection(&m_CritSec);
    
    if (! rpl)
        return SHORT_REPLY(ERROR_NOT_ENOUGH_MEMORY);

    return (MSG_HEADER *)rpl;
}


//---------------------------------------------------------------------------
// QueryHandler
//---------------------------------------------------------------------------


MSG_HEADER *MountManager::QueryHandler(MSG_HEADER *msg)
{
    //
    // parse request packet
    //

    IMBOX_QUERY_REQ *req = (IMBOX_QUERY_REQ *)msg;
    if (req->h.length < sizeof(IMBOX_QUERY_REQ))
        return SHORT_REPLY(ERROR_INVALID_PARAMETER);

    if (! ImBox_IsFieldTerminated(req->reg_root, ARRAYSIZE(req->reg_root)))
        return SHORT_REPLY(ERROR_INVALID_PARAMETER);

    if(!IsImDiskDriverReady())
        return SHORT_REPLY(ERROR_DEVICE_NOT_AVAILABLE);

    // m_CritSec is held from here whenever 'locked' is true, so every exit
    // below releases it exactly once.  the old code left it held when pMount
    // came back NULL (a found root with no Mount, or m_RamDisk racing to NULL
    // between a lockless check and the lock), permanently deadlocking the
    // whole mount subsystem
    std::shared_ptr<BOX_MOUNT> pMount;
    bool locked = false;
    if (*req->reg_root) {
        std::shared_ptr<BOX_ROOT> pRoot = GetBoxRootLocked(req->reg_root, false);
        if (pRoot) {
            locked = true; // GetBoxRootLocked returns holding m_CritSec
            pMount = pRoot->Mount;
        }
    }
    else { // empty root to query ramdisk - re-read it under the lock
        EnterCriticalSection(&m_CritSec);
        locked = true;
        pMount = m_RamDisk;
    }

    IMBOX_QUERY_RPL* rpl = NULL;
    if (pMount) {

        ULONG rpl_len = sizeof(IMBOX_QUERY_RPL);
        rpl_len += pMount->NtPath.size() * sizeof(WCHAR);

        rpl = (IMBOX_QUERY_RPL*)LONG_REPLY(rpl_len);
        if (rpl) {

            rpl->h.status = ERROR_SUCCESS;

            //
            // AllocMsg does not zero the reply body;  clear everything
            // after the header so neither the padding after disk_root nor
            // a used_size left unset on a GetProcessMemoryInfo failure can
            // leak uninitialized service pool memory to the caller (CWE-908)
            //

            memset((UCHAR *)rpl + sizeof(MSG_HEADER), 0,
                   rpl_len - sizeof(MSG_HEADER));

            //scscpy(rpl->boxname, pRoot

            rpl->disk_size = ImDiskQueryDeviceSize(pMount->NtPath);
            if (pMount->ImageFile.empty()) { // ram disk - memory used by ImBox process
                PROCESS_MEMORY_COUNTERS_EX pmc;
                if (GetProcessMemoryInfo(pMount->ProcessHandle, (PROCESS_MEMORY_COUNTERS*)&pmc, sizeof(pmc)))
                    rpl->used_size = pmc.PrivateUsage;
            }
            else { // sparse image file size

                //
                // the image path came from a caller; query it as that caller,
                // never as SYSTEM, so a UNC path cannot make the service
                // authenticate to a remote server with the machine account
                //

                HANDLE hToken = NULL;
                bool impersonating = false;
                if (BeginImpersonation(eImpPipeCaller, -1, &hToken, &impersonating)) {
                    LARGE_INTEGER liSparseFileCompressedSize;
                    liSparseFileCompressedSize.LowPart = GetCompressedFileSize(pMount->ImageFile.c_str(), (LPDWORD)&liSparseFileCompressedSize.HighPart);
                    if (liSparseFileCompressedSize.LowPart != INVALID_FILE_SIZE || GetLastError() == NO_ERROR)
                        rpl->used_size = liSparseFileCompressedSize.QuadPart;
                    EndImpersonation(hToken, impersonating);
                }
            }
            wcscpy(rpl->disk_root, pMount->NtPath.c_str());
        }
    }

    if (locked)
        LeaveCriticalSection(&m_CritSec);

    if (! pMount)
        return SHORT_REPLY(ERROR_NOT_FOUND);
    if (! rpl)
        return SHORT_REPLY(ERROR_NOT_ENOUGH_MEMORY);
    return (MSG_HEADER *)rpl;
}


//---------------------------------------------------------------------------
// UpdateHandler
//---------------------------------------------------------------------------


MSG_HEADER *MountManager::UpdateHandler(MSG_HEADER *msg)
{
    //
    // parse request packet
    //

    IMBOX_UPDATE_REQ *req = (IMBOX_UPDATE_REQ *)msg;
    if (req->h.length < sizeof(IMBOX_UPDATE_REQ))
        return SHORT_REPLY(ERROR_INVALID_PARAMETER);

    // imdisk -e -s 1g -u 1

    return SHORT_REPLY(ERROR_CALL_NOT_IMPLEMENTED); // todo
}


//---------------------------------------------------------------------------
// OpenOrCreateNtFolder
//---------------------------------------------------------------------------


HANDLE MountManager::OpenOrCreateNtFolder(const WCHAR* NtPath, EFolderImp Imp, ULONG session_id)
{
    UNICODE_STRING objname;
    RtlInitUnicodeString(&objname, NtPath);

    OBJECT_ATTRIBUTES objattrs;
    InitializeObjectAttributes(&objattrs, &objname, OBJ_CASE_INSENSITIVE, NULL, SbieDll_GetPublicSD());

    HANDLE handle = NULL;
    IO_STATUS_BLOCK IoStatusBlock;
    NTSTATUS status;

    //
    // Confused-deputy guard.  This creates a folder from a caller-supplied path
    // on SbieSvc's own SYSTEM token, with an Everyone:GENERIC_ALL (inheritable)
    // security descriptor (SbieDll_GetPublicSD).  The path is attacker
    // controlled - it is either an ImBox pipe field (MSGID_IMBOX_CREATE /
    // _MOUNT) or a box's FileRootPath from the (non-admin-writable) ini - so
    // without a check a standard user could have SYSTEM create a world-writable
    // directory anywhere (e.g. under %SystemRoot%\System32) and plant a phantom
    // DLL.  Impersonate the requesting principal around the create so it can
    // only land where that principal could create it themselves, and fail
    // closed if impersonation was requested but could not be established:
    //
    //   eImpPipeCaller   - the ImBox pipe client (runs on a PipeServer thread)
    //   eImpSessionUser  - the session's interactive user, used on the
    //                      DriverAssist inject path which has no pipe client
    //   eImpNone         - keep SYSTEM (path is service-chosen, e.g. a folder
    //                      inside the freshly mounted ImDisk volume)
    //
    HANDLE hSessionToken = NULL;
    bool impersonating = false;

    if (! BeginImpersonation(Imp, session_id, &hSessionToken, &impersonating))
        return NULL;

    status = NtCreateFile(&handle, GENERIC_READ | GENERIC_WRITE, &objattrs, &IoStatusBlock, NULL, 0, FILE_SHARE_VALID_FLAGS, FILE_OPEN_IF, FILE_DIRECTORY_FILE | FILE_OPEN_REPARSE_POINT, NULL, 0);
    if (status == STATUS_OBJECT_PATH_NOT_FOUND) {

        std::wstring DosPath = NtPath;
        if (!SbieDll_TranslateNtToDosPath((WCHAR*)DosPath.c_str())) {
            status = STATUS_OBJECT_PATH_NOT_FOUND;
        }
        else {
            WCHAR* dosPath = (WCHAR*)DosPath.c_str();
            *wcsrchr(dosPath, L'\\') = L'\0'; // truncate path as we want the last folder to be created with SbieDll_GetPublicSD
            if (__sys_SHCreateDirectoryExW(NULL, dosPath, NULL) != ERROR_SUCCESS)
                status = STATUS_OBJECT_PATH_NOT_FOUND;
            else
                status = NtCreateFile(&handle, GENERIC_READ | GENERIC_WRITE, &objattrs, &IoStatusBlock, NULL, 0, FILE_SHARE_VALID_FLAGS, FILE_OPEN_IF, FILE_DIRECTORY_FILE | FILE_OPEN_REPARSE_POINT, NULL, 0);
        }
    }

    // revert before returning so the SYSTEM thread is not left impersonating
    EndImpersonation(hSessionToken, impersonating);

    if (!NT_SUCCESS(status))
        return NULL;

    return handle;
}


//---------------------------------------------------------------------------
// BeginImpersonation
//---------------------------------------------------------------------------


bool MountManager::BeginImpersonation(EFolderImp Imp, ULONG session_id, HANDLE* phToken, bool* pImpersonating)
{
    //
    // Impersonate the principal on whose behalf a caller-supplied path is
    // used, see EFolderImp.  Returns false when impersonation was requested
    // but could not be established:  the caller must then fail closed rather
    // than use the path as SYSTEM.  On success EndImpersonation must follow.
    //

    *phToken = NULL;
    *pImpersonating = false;

    if (Imp == eImpPipeCaller) {
        if (PipeServer::ImpersonateCaller(NULL) != 0)
            return false;
        *pImpersonating = true;
    }
    else if (Imp == eImpSessionUser) {
        if (WTSQueryUserToken(session_id, phToken)) {
            if (! ImpersonateLoggedOnUser(*phToken)) {
                CloseHandle(*phToken);
                *phToken = NULL;
                return false;
            }
            *pImpersonating = true;
        }
        else if (session_id != 0) {
            //
            // an interactive session (id >= 1) with no obtainable user token:
            // fail closed rather than fall back to SYSTEM
            //
            return false;
        }
        //
        // else: session 0 has no interactive user to impersonate.  A box in
        // session 0 is started by a service/SYSTEM, not by a standard user
        // (a non-admin cannot launch a process into session 0), so this is not
        // the ini-driven elevation vector - that always runs in the attacker's
        // own interactive session.  Using the path as SYSTEM here is
        // therefore safe and keeps session-0 boxes working.
        //
    }

    return true;
}


//---------------------------------------------------------------------------
// EndImpersonation
//---------------------------------------------------------------------------


void MountManager::EndImpersonation(HANDLE hToken, bool impersonating)
{
    if (impersonating)
        RevertToSelf();
    if (hToken)
        CloseHandle(hToken);
}


//---------------------------------------------------------------------------
// OpenImageFile
//---------------------------------------------------------------------------


HANDLE MountManager::OpenImageFile(const std::wstring& ImageFile, ACCESS_MASK DesiredAccess, bool bCreate, EFolderImp Imp, ULONG session_id, bool* pbCreated)
{
    //
    // Open (or create) a box image on behalf of the requesting principal.
    //
    // The image path is caller controlled: an ImBox pipe field or a box's
    // FileRootPath from the user-editable ini.  ImBox runs as SYSTEM, so if
    // it opened the path itself a standard user could make SYSTEM touch any
    // location:  a UNC path makes the machine account authenticate to an
    // attacker's server (NTLM capture/relay), and a create could place an
    // image in a folder the user can not write to.  So the image is opened
    // here as the caller and only the handle is handed to ImBox (see
    // MountImDisk), the path is never opened as SYSTEM.
    //

    if (pbCreated)
        *pbCreated = false;
    if (ImageFile.empty())
        return NULL;

    HANDLE hToken = NULL;
    bool impersonating = false;
    if (! BeginImpersonation(Imp, session_id, &hToken, &impersonating)) {
        SetLastError(ERROR_ACCESS_DENIED);
        return NULL;
    }

    //
    // same share mode ImBox used when it opened the image itself
    //

    DWORD ShareMode = FILE_SHARE_READ;
    if (!(DesiredAccess & GENERIC_WRITE))
        ShareMode |= FILE_SHARE_WRITE; // access probe of an image ImBox already holds open

    HANDLE hFile = CreateFileW(ImageFile.c_str(), DesiredAccess, ShareMode, NULL,
        bCreate ? OPEN_ALWAYS : OPEN_EXISTING, FILE_FLAG_NO_BUFFERING | FILE_FLAG_WRITE_THROUGH, NULL);
    DWORD dwErr = GetLastError();

    EndImpersonation(hToken, impersonating);

    if (hFile == INVALID_HANDLE_VALUE) {
        SetLastError(dwErr);
        return NULL;
    }

    //
    // disk files only, not pipes or character devices
    //

    if (GetFileType(hFile) != FILE_TYPE_DISK) {
        CloseHandle(hFile);
        SetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }

    if (pbCreated)
        *pbCreated = bCreate && dwErr != ERROR_ALREADY_EXISTS;
    return hFile;
}


//---------------------------------------------------------------------------
// CheckImageAccess
//---------------------------------------------------------------------------


bool MountManager::CheckImageAccess(const std::wstring& ImageFile, EFolderImp Imp, ULONG session_id)
{
    //
    // An image that is already mounted is reused by path.  Require that the
    // requesting principal can read the image, so knowing the path of
    // somebody else's mounted image is not enough to attach to it.
    //

    HANDLE hFile = OpenImageFile(ImageFile, GENERIC_READ, false, Imp, session_id);
    if (! hFile)
        return false;
    CloseHandle(hFile);
    return true;
}


//---------------------------------------------------------------------------
// CreateJunction
//---------------------------------------------------------------------------


int MountManager::CreateJunction(const std::wstring& TargetNtPath, const std::wstring& FileRootPath, ULONG session_id, EFolderImp Imp)
{
    ULONG errlvl = 0;
    HANDLE handle;

    //
    // open root folder, if not exist, create it
    //
    // FileRootPath is the caller-supplied host path that becomes the box-root
    // junction; impersonate the requesting principal (the pipe caller, or the
    // session user on the DriverAssist path) when creating it (see
    // OpenOrCreateNtFolder) so SYSTEM cannot be steered to create it in a
    // location that principal could not write to.
    //

    handle = OpenOrCreateNtFolder(FileRootPath.c_str(), Imp, session_id);
    if(!handle)
        errlvl = 0x33;

    //
    // get the junction target
    //

    BYTE buf[MAXIMUM_REPARSE_DATA_BUFFER_SIZE];  // We need a large buffer
    REPARSE_DATA_BUFFER& ReparseBuffer = (REPARSE_DATA_BUFFER&)buf;
    DWORD dwRet;

    std::wstring JunctionTarget;
    if (errlvl == 0) {
        if (::DeviceIoControl(handle, FSCTL_GET_REPARSE_POINT, NULL, 0, &ReparseBuffer, MAXIMUM_REPARSE_DATA_BUFFER_SIZE, &dwRet, NULL)) {
            JunctionTarget = ReparseBuffer.MountPointReparseBuffer.PathBuffer;
        }
        // else not a junction
    }

    //
    // check if the junction target is right, if not remove it
    //

    if (errlvl == 0 && !JunctionTarget.empty()) {
        if (_wcsicmp(JunctionTarget.c_str(), TargetNtPath.c_str()) != 0) {
            SbieApi_LogEx(session_id, 2231, L"%S != %S", JunctionTarget.c_str(), TargetNtPath.c_str());

            memset(buf, 0, REPARSE_MOUNTPOINT_HEADER_SIZE);
	        ReparseBuffer.ReparseTag = IO_REPARSE_TAG_MOUNT_POINT;
            if (!::DeviceIoControl(handle, FSCTL_DELETE_REPARSE_POINT, &ReparseBuffer, REPARSE_MOUNTPOINT_HEADER_SIZE, NULL, 0, &dwRet, NULL))
                errlvl = 0x55; // failed to remove invalid junction target

            JunctionTarget.clear();
        }
    }

    //
    // set junction target, if needed
    //

    if (errlvl == 0 && JunctionTarget.empty()) {
                
        memset(&ReparseBuffer, 0, sizeof(buf));
        ReparseBuffer.ReparseTag = IO_REPARSE_TAG_MOUNT_POINT;
        ReparseBuffer.ReparseDataLength = 4 * sizeof(USHORT);

        ReparseBuffer.MountPointReparseBuffer.SubstituteNameOffset = 0;
        ReparseBuffer.MountPointReparseBuffer.SubstituteNameLength = TargetNtPath.length() * sizeof(WCHAR);
        USHORT SubstituteNameSize = ReparseBuffer.MountPointReparseBuffer.SubstituteNameLength + sizeof(WCHAR);
        memcpy(ReparseBuffer.MountPointReparseBuffer.PathBuffer, TargetNtPath.c_str(), SubstituteNameSize);
        ReparseBuffer.ReparseDataLength += SubstituteNameSize;

        ReparseBuffer.MountPointReparseBuffer.PrintNameOffset = SubstituteNameSize;
	    ReparseBuffer.MountPointReparseBuffer.PrintNameLength = TargetNtPath.length() * sizeof(WCHAR);
	    USHORT PrintNameSize = ReparseBuffer.MountPointReparseBuffer.PrintNameLength + sizeof(WCHAR);
        memcpy(ReparseBuffer.MountPointReparseBuffer.PathBuffer + SubstituteNameSize/sizeof(WCHAR), TargetNtPath.c_str(), PrintNameSize);
        ReparseBuffer.ReparseDataLength += PrintNameSize;

        if (!::DeviceIoControl(handle, FSCTL_SET_REPARSE_POINT, &ReparseBuffer, ReparseBuffer.ReparseDataLength + REPARSE_MOUNTPOINT_HEADER_SIZE, NULL, 0, &dwRet, NULL))
            errlvl = 0x44;
    }

    if (handle)
        CloseHandle(handle);

    return errlvl;
}


//---------------------------------------------------------------------------
// RemoveJunction
//---------------------------------------------------------------------------


bool MountManager::RemoveJunction(const std::wstring& FileRootPath, ULONG session_id)
{
    bool ok = false;

    UNICODE_STRING objname;
    RtlInitUnicodeString(&objname, FileRootPath.c_str());

    OBJECT_ATTRIBUTES objattrs;
    InitializeObjectAttributes(&objattrs, &objname, OBJ_CASE_INSENSITIVE, NULL, NULL);

    HANDLE handle = NULL;
    IO_STATUS_BLOCK IoStatusBlock;
    NTSTATUS status;

    // DELETE is needed so the directory can be removed through this very
    // handle below instead of a fresh by-name open
    status = NtCreateFile(&handle, GENERIC_READ | GENERIC_WRITE | DELETE, &objattrs, &IoStatusBlock, NULL, 0, FILE_SHARE_VALID_FLAGS, FILE_OPEN, FILE_DIRECTORY_FILE | FILE_OPEN_REPARSE_POINT, NULL, 0);
    if (NT_SUCCESS(status)) {

        BYTE buf[REPARSE_MOUNTPOINT_HEADER_SIZE];
        REPARSE_DATA_BUFFER& ReparseBuffer = (REPARSE_DATA_BUFFER&)buf;
        DWORD dwRet;

        //
        // remove junction
        //

        memset(&ReparseBuffer, 0, REPARSE_MOUNTPOINT_HEADER_SIZE);
        ReparseBuffer.ReparseTag = IO_REPARSE_TAG_MOUNT_POINT;
        ok = !!::DeviceIoControl(handle, FSCTL_DELETE_REPARSE_POINT, &ReparseBuffer, REPARSE_MOUNTPOINT_HEADER_SIZE, NULL, 0, &dwRet, NULL);

        //
        // SVC-48: the old code closed the handle and then called
        // NtDeleteFile(&objattrs), a by-name re-open that (a) runs as SYSTEM,
        // (b) follows reparse points, and (c) opens a TOCTOU window in which a
        // caller who controls FileRootPath could re-point it at a victim and
        // have SYSTEM delete that instead.  Delete through the handle we
        // already hold instead - no second open, so no reparse-follow and no
        // race.  And only when the FSCTL actually removed OUR mount-point tag:
        // if an intermediate junction redirected this open to some other
        // object, that object is not our mount point, the FSCTL fails, and we
        // leave it alone rather than deleting a caller-chosen target.
        //

        if (ok) {
            FILE_DISPOSITION_INFORMATION disp;
            disp.DeleteFileOnClose = TRUE;
            NtSetInformationFile(handle, &IoStatusBlock, &disp, sizeof(disp),
                                 FileDispositionInformation);
        }

        CloseHandle(handle);
    }

    return ok;
}


//---------------------------------------------------------------------------
// GetProxyName
//---------------------------------------------------------------------------


std::wstring MountManager::GetProxyName(const std::wstring& ImageFile)
{
    std::wstring ProxyName;
    if (ImageFile.empty())
        ProxyName = RAMDISK_IMAGE;
    else {
        ProxyName = ImageFile;
        std::replace(ProxyName.begin(), ProxyName.end(), L'\\', L'/');
    }
    return ProxyName;
}


//---------------------------------------------------------------------------
// FindImDisk
//---------------------------------------------------------------------------


std::shared_ptr<BOX_MOUNT> MountManager::FindImDisk(const std::wstring& ImageFile, ULONG session_id)
{
    std::wstring TargetNtPath;

    std::wstring ProxyName = GetProxyName(ImageFile);

    //
    // Find an already mounted RamDisk,
    // we inspect the volume label to determine if its ours
    // 

    std::vector<ULONG> DeviceList;
    DeviceList.resize(3);

retry:
    if (!ImDiskGetDeviceListEx(DeviceList.size(), &DeviceList.front())) {
        switch (GetLastError())
        {
        case ERROR_FILE_NOT_FOUND:
            SbieApi_LogEx(session_id, 2232, L"");
            return NULL;

        case ERROR_MORE_DATA:
            DeviceList.resize(DeviceList[0] + 1);
            goto retry;

        default:
            SbieApi_LogEx(session_id, 2233, L"%d", GetLastError());
            return NULL;
        }
    }

    for (ULONG counter = 1; counter <= DeviceList[0]; counter++) {

        std::wstring proxy = ImDiskQueryDeviceProxy(IMDISK_DEVICE + std::to_wstring(DeviceList[counter]));
        if (_wcsnicmp(proxy.c_str(), L"\\BaseNamedObjects\\Global\\" IMBOX_PROXY, 25 + 11) != 0)
            continue;
        std::size_t pos = proxy.find_first_of(L'!');
        if (pos == std::wstring::npos || _wcsicmp(proxy.c_str() + (pos + 1), ProxyName.c_str()) != 0)
            continue;

        //if (GetVolumeLabel(IMDISK_DEVICE + std::to_wstring(DeviceList[counter]) + L"\\") != SBIEDISK_LABEL) 
        //  continue;

        TargetNtPath = IMDISK_DEVICE + std::to_wstring(DeviceList[counter]);
        break;
    }

    std::shared_ptr<BOX_MOUNT> pMount;
    if (!TargetNtPath.empty()) {
        pMount = std::make_shared<BOX_MOUNT>();
        pMount->NtPath = TargetNtPath;
        pMount->ImageFile = ImageFile;
        //pMount->Protected = todo: query driver
    }
    return pMount;
}


//---------------------------------------------------------------------------
// MountImDisk
//---------------------------------------------------------------------------

extern "C" NTSYSCALLAPI NTSTATUS NTAPI NtLockVirtualMemory(_In_ HANDLE ProcessHandle, _Inout_ PVOID *BaseAddress, _Inout_ PSIZE_T RegionSize, _In_ ULONG MapType );

template <typename T, typename S>
void toHexadecimal(T val, S *buf)
{
    int i;
    for (i = 0; i < sizeof(T) * 2; ++i) 
    {
        buf[i] = (val >> (4 * (sizeof(T) * 2 - 1 - i))) & 0xf;
        if (buf[i] < 10)
            buf[i] += '0';
        else
            buf[i] += 'A' - 10;
    }
    buf[i] = 0;
}

PVOID AllocPasswordMemory(HANDLE hProcess, const wchar_t* pPassword)
{
    NTSTATUS status;

    PVOID pMem = NULL;
    SIZE_T uSize = 0x1000;

    if(!NT_SUCCESS(status = NtAllocateVirtualMemory(hProcess, &pMem, 0, &uSize, MEM_COMMIT, PAGE_READWRITE)))
        return NULL;

#define VM_LOCK_1                0x0001   // This is used, when calling KERNEL32.DLL VirtualLock routine
#define VM_LOCK_2                0x0002   // This require SE_LOCK_MEMORY_NAME privilege
    if(!NT_SUCCESS(status = NtLockVirtualMemory(hProcess, &pMem, &uSize, VM_LOCK_1)))
        return NULL;

    if (pPassword && *pPassword)
    {
        if(!NT_SUCCESS(status = NtWriteVirtualMemory(hProcess, pMem, (PVOID)pPassword, (wcslen(pPassword) + 1) * 2, NULL)))
            return NULL;
    }

    return pMem;
}

NTSTATUS UpdateCommandLine(HANDLE hProcess, NTSTATUS(*Update)(std::wstring& s, PVOID p), PVOID param)
{
    NTSTATUS status;

    ULONG processParametersOffset = 0x20;
    ULONG appCommandLineOffset = 0x70;

    PROCESS_BASIC_INFORMATION pbi;
    if (!NT_SUCCESS(status = NtQueryInformationProcess(hProcess, ProcessBasicInformation, &pbi, sizeof(PROCESS_BASIC_INFORMATION), NULL)))
        return status;

    ULONG_PTR procParams;
    if (!NT_SUCCESS(status = NtReadVirtualMemory(hProcess, (PVOID)((ULONG64)pbi.PebBaseAddress + processParametersOffset), &procParams, sizeof(ULONG_PTR), NULL)))
        return status;

    UNICODE_STRING us;
    if (!NT_SUCCESS(status = NtReadVirtualMemory(hProcess, (PVOID)(procParams + appCommandLineOffset), &us, sizeof(UNICODE_STRING), NULL)))
        return status;

    if ((us.Buffer == 0) || (us.Length == 0))
        return STATUS_UNSUCCESSFUL;

    std::wstring s;
    s.resize(us.Length / 2);
    if (!NT_SUCCESS(status = NtReadVirtualMemory(hProcess, (PVOID)us.Buffer, (PVOID)s.c_str(), s.length() * 2, NULL)))
        return status;

    if (!NT_SUCCESS(status = Update(s, param)))
        return status;

    if (!NT_SUCCESS(status = NtWriteVirtualMemory(hProcess, (PVOID)us.Buffer, (PVOID)s.c_str(), s.length() * 2, NULL)))
        return status;

    return STATUS_SUCCESS;
}

std::shared_ptr<BOX_MOUNT> MountManager::MountImDisk(const std::wstring& ImageFile, const wchar_t* pPassword, ULONG64 sizeKb, ULONG session_id, const wchar_t* drvLetter, ULONG DeviceNumber, HANDLE hImage)
{
    bool ok = false;

    //
    // an image is only ever handed over already opened for the caller,
    // see OpenImageFile;  never let ImBox (SYSTEM) open the path itself
    //

    if (!ImageFile.empty() && !hImage)
        return NULL;

    std::shared_ptr<BOX_MOUNT> pMount = std::make_shared<BOX_MOUNT>();

    std::wstring ProxyName = GetProxyName(ImageFile);

    //
    // mount a new disk
    // we need to use a temporary drive letter in order to format the volume using the fmifs.dll API
    //

    // todo allow mounting without mount

    WCHAR Drive[4] = L"\0:";
    if (drvLetter) {
        WCHAR letter = towupper(drvLetter[0]);
        if (letter >= L'A' && letter <= L'Z' && drvLetter[1] == L':') {
            DWORD logical_drives = GetLogicalDrives();
            if((logical_drives & (1 << (letter - L'A'))) == 0)
                Drive[0] = letter;
        }
    }
    else
        Drive[0] = ImDiskFindFreeDriveLetter();
    if (Drive[0] == 0) {
        SbieApi_LogEx(session_id, 2234, L"");
        return NULL;
    }

    std::wstring cmd;
    if (ImageFile.empty()) cmd = L"ImBox type=ram";
    else cmd = L"ImBox type=img image=\"" + ImageFile + L"\"";
    if (pPassword && *pPassword) cmd += L" cipher=AES";
    //cmd += L" size=" + std::to_wstring(sizeKb * 1024ull) + L" mount=" + std::wstring(Drive) + L" format=ntfs:" SBIEDISK_LABEL;
    cmd += L" size=" + std::to_wstring(sizeKb * 1024ull) + L" mount=" + std::wstring(Drive) + L" format=ntfs";
    if(DeviceNumber) cmd += L" number=" + std::to_wstring(DeviceNumber);

#ifdef _M_ARM64
	ULONG64 ctr = _ReadStatusReg(ARM64_CNTVCT);
#else
	ULONG64 ctr = __rdtsc();
#endif

    WCHAR sName[32];
    wsprintf(sName, L"_%08X_%08X%08X", GetCurrentProcessId(), (ULONG)(ctr >> 32), (ULONG)ctr);

    cmd += L" proxy=" IMBOX_PROXY + std::wstring(sName) + L"!" + ProxyName;

    HANDLE hEvent = CreateEvent(NULL, TRUE, FALSE, (IMBOX_EVENT + std::wstring(sName)).c_str());
    cmd += L" event=" IMBOX_EVENT + std::wstring(sName);

    //SSection* pSection = NULL;
    //HANDLE hMapping = CreateFileMapping(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, 0x1000, (IMBOX_SECTION + std::wstring(sName)).c_str());
    //if (hMapping) {
    //    pSection = (SSection*)MapViewOfFile(hMapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, 0x1000);
    //    memset(pSection, 0, 0x1000);
    //}
    //cmd += L" section=" IMBOX_SECTION + std::wstring(sName);
    //
    //if (pPassword && *pPassword)
    //    wmemcpy(pSection->in.pass, pPassword, wcslen(pPassword) + 1);

    cmd += L" mem=0x0000000000000000";

    //
    // the image as opened for the caller (see OpenImageFile);  ImBox runs as
    // SYSTEM and must not open the caller supplied path itself
    //

    if (hImage) cmd += L" handle=0x0000000000000000";

    VOID* pMem = NULL;

    WCHAR app[768];
    if (!NT_SUCCESS(SbieApi_GetHomePath(NULL, 0, app, 768)))
        return NULL;
    wcscat(app, L"\\ImBox.exe");

    STARTUPINFO si = { sizeof(STARTUPINFO) };
    PROCESS_INFORMATION pi = { 0 };
    if (CreateProcess(app, (WCHAR*)cmd.c_str(), NULL, NULL, FALSE, CREATE_SUSPENDED, NULL, NULL, &si, &pi))
    {
        NTSTATUS status = STATUS_SUCCESS;

        pMem = AllocPasswordMemory(pi.hProcess, pPassword);
        if (!pMem) 
            status = STATUS_MEMORY_NOT_ALLOCATED;
        else
        {
            status = UpdateCommandLine(pi.hProcess, [](std::wstring& s, PVOID p) {
                // Note: Do not change the string length, that would require a different update mechanism.
                size_t pos = s.find(L"mem=0x0000000000000000");
                if (pos != std::wstring::npos) {
                    wchar_t Addr[17];
                    toHexadecimal((ULONG64)p, Addr);
                    s.replace(pos + 6, 16, Addr);
                    return STATUS_SUCCESS;
                }
                return STATUS_UNSUCCESSFUL;
                }, pMem);
        }

        if (NT_SUCCESS(status) && hImage)
        {
            HANDLE hRemote = NULL;
            if (!DuplicateHandle(GetCurrentProcess(), hImage, pi.hProcess, &hRemote, 0, FALSE, DUPLICATE_SAME_ACCESS))
                status = STATUS_UNSUCCESSFUL;
            else
            {
                status = UpdateCommandLine(pi.hProcess, [](std::wstring& s, PVOID p) {
                    // Note: Do not change the string length, that would require a different update mechanism.
                    size_t pos = s.find(L"handle=0x0000000000000000");
                    if (pos != std::wstring::npos) {
                        wchar_t Value[17];
                        toHexadecimal((ULONG64)p, Value);
                        s.replace(pos + 9, 16, Value);
                        return STATUS_SUCCESS;
                    }
                    return STATUS_UNSUCCESSFUL;
                    }, hRemote);
            }
        }

        if (!NT_SUCCESS(status)) {
            TerminateProcess(pi.hProcess, -1);
            pMem = NULL;
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
    }

    if (pMem)
    {
        ResumeThread(pi.hThread);

        //
        // Wait for ImDisk to be mounted
        //

        HANDLE hEvents[] = { hEvent, pi.hProcess };
        DWORD dwEvent = WaitForMultipleObjects(ARRAYSIZE(hEvents), hEvents, FALSE, 40 * 1000);
        if (dwEvent != WAIT_OBJECT_0) {
            DWORD ret;
            GetExitCodeProcess(pi.hProcess, &ret);
            if (ret == STILL_ACTIVE) {
                SbieApi_LogEx(session_id, 2240, L"%S", Drive);
                //TerminateProcess(pi.hProcess, -1);
            }
            else {
                switch (ret) {
                case ERR_FILE_NOT_OPENED:   SbieApi_LogEx(session_id, 2241, L"%S", ImageFile.c_str()); break;
                case ERR_UNKNOWN_CIPHER:    SbieApi_LogEx(session_id, 2242, L""); break;
                case ERR_WRONG_PASSWORD:    SbieApi_LogEx(session_id, 2243, L""); break;
                case ERR_KEY_REQUIRED:      SbieApi_LogEx(session_id, 2244, L""); break;
                case ERR_IMDISK_FAILED:     SbieApi_LogEx(session_id, 2236, L"ImDisk"); break;
                case ERR_IMDISK_TIMEOUT:    SbieApi_LogEx(session_id, 2240, L"%S", Drive); break;
                default:                    SbieApi_LogEx(session_id, 2246, L"%d", ret); break;
                }
            }
        }
        else {

            //if(_wcsnicmp(pSection, IMDISK_DEVICE, IMDISK_DEVICE_LEN) == 0)
            //    pMount->NtPath = std::wstring(pSection);
            union {
                SSection pSection[1];
                BYTE pSpace[0x1000];
            };
            if (NT_SUCCESS(NtReadVirtualMemory(pi.hProcess, (PVOID)pMem, pSection, 0x1000, NULL)))
            {
                if (_wcsnicmp(pSection->out.mount, IMDISK_DEVICE, IMDISK_DEVICE_LEN) == 0)
                    pMount->NtPath = std::wstring(pSection->out.mount);
            }
            
            //if(_wcsnicmp(pSection, IMDISK_DEVICE, IMDISK_DEVICE_LEN) == 0)
            //    pMount->NtPath = std::wstring(pSection);
            //else { // fallback
            //    HANDLE handle = ImDiskOpenDeviceByMountPoint(Drive, 0);
            //    if (handle != INVALID_HANDLE_VALUE) {
            //        BYTE buffer[MAX_PATH];
            //        DWORD length = sizeof(buffer);
            //        if (NT_SUCCESS(NtQueryObject(handle, ObjectNameInformation, buffer, length, &length))) {
            //            UNICODE_STRING* uni = &((OBJECT_NAME_INFORMATION*)buffer)->Name;
            //            length = uni->Length / sizeof(WCHAR);
            //            if (uni->Buffer) {
            //                uni->Buffer[length] = 0;
            //                pMount->NtPath = uni->Buffer;
            //            }
            //        }
            //        CloseHandle(handle);
            //    }
            //}

            if (!pMount->NtPath.empty()) {
                    
                ok = true;

                if (!drvLetter) {
                    if (!DefineDosDevice(DDD_REMOVE_DEFINITION | DDD_EXACT_MATCH_ON_REMOVE | DDD_RAW_TARGET_PATH, Drive, pMount->NtPath.c_str())) {
                        SbieApi_LogEx(session_id, 2235, L"%S", Drive);
                    }
                }
            }
        }

        if(ok)
            pMount->ProcessHandle = pi.hProcess;
        else
            CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
    else
        SbieApi_LogEx(session_id, 2236, L"ImBox");

    //if (pSection) {
    //    memzero(pSection, 0x1000);
    //    UnmapViewOfFile(pSection);
    //}
    //if(hMapping) 
    //    CloseHandle(hMapping);

    if(hEvent) 
        CloseHandle(hEvent);

    if (!ok)
        return NULL;
    pMount->ImageFile = ImageFile;
    return pMount;
}


//---------------------------------------------------------------------------
// GetBoxRootLocked
//---------------------------------------------------------------------------


std::shared_ptr<BOX_ROOT> MountManager::GetBoxRootLocked(const WCHAR* reg_root, bool bCanAdd, ULONG session_id)
{
    std::shared_ptr<BOX_ROOT> pRoot;

    int mayRetry = 20 * 10;
retry:
    EnterCriticalSection(&m_CritSec);

    auto I = m_RootMap.find(reg_root);

    if (I != m_RootMap.end())
        pRoot = I->second;
    else if (!bCanAdd) {
        LeaveCriticalSection(&m_CritSec);
        return NULL;
    }
    else {
        pRoot = std::make_shared<BOX_ROOT>();
        pRoot->session_id = session_id;
        m_RootMap.insert(std::make_pair(reg_root, pRoot));
    }
   
    // is im process of being unmounted, wait to finish
//    if (pRoot->Mount && pRoot->Mount->RefCount == -1) {
    if (pRoot->Mount && pRoot->Mount->Unmounting) {
        LeaveCriticalSection(&m_CritSec);
        Sleep(100);
        if(--mayRetry > 0)
            goto retry;
    }

    return pRoot;
}


//---------------------------------------------------------------------------
// GetImageFileName
//---------------------------------------------------------------------------


std::wstring MountManager::GetImageFileName(const WCHAR* file_root)
{
    std::wstring ImageFile = file_root;
    SbieDll_TranslateNtToDosPath((WCHAR*)ImageFile.c_str());
    ImageFile.resize(wcslen(ImageFile.c_str()));
    ImageFile += L".box";
    return ImageFile;
}


//---------------------------------------------------------------------------
// AcquireBoxRoot
//---------------------------------------------------------------------------


bool MountManager::AcquireBoxRoot(const WCHAR* boxname, const WCHAR* reg_root, const WCHAR* file_root, ULONG session_id)
{
    BOOLEAN UseRamDisk = SbieApi_QueryConfBool(boxname, L"UseRamDisk", FALSE);
    BOOLEAN UseFileImage = SbieApi_QueryConfBool(boxname, L"UseFileImage", FALSE);

    //
    // We use the [KeyRootPath] to uniquely identify a sandbox, the driver requires
    // both [KeyRootPath] as well as the hive file location [FileRootPath]\RegHive to match,
    // hence either is a good unique identifier, in case of a conflict the second sandbox start attempt fails.
    // As SbieApi_GetUnmountHive provides only [KeyRootPath] and no file path it is expedient to use it.
    //

    ULONG errlvl = 0;

    std::shared_ptr<BOX_ROOT> pRoot = GetBoxRootLocked(reg_root, UseRamDisk || UseFileImage, session_id);
    if (!pRoot) // when NULL is returned m_CritSec is not locked
        return true; 
    if (!UseRamDisk && !UseFileImage) { // when a box root was found but is not needed, release it
        LeaveCriticalSection(&m_CritSec);
        ReleaseBoxRoot(reg_root, true, session_id);
        return true;
    }

    //
    // Check if the mount is still up an if the ImDisk device is the right one
    // 
    // WARNING: when we enter here and an image is already mounted, file_root
    //              will point to the ImDisk device and not the real path
    //

    if (!pRoot->InUse) {
        std::shared_ptr<BOX_MOUNT>& pMount = UseRamDisk ? m_RamDisk : pRoot->Mount;
        if (pMount && !pMount->NtPath.empty()) {
            std::wstring proxy = ImDiskQueryDeviceProxy(pMount->NtPath);
            if (_wcsnicmp(proxy.c_str(), L"\\BaseNamedObjects\\Global\\" IMBOX_PROXY, 25 + 11) != 0)
                pMount->NtPath.clear();
        }
    }

    //
    // Find or create a new mount when needed
    //

    std::wstring TargetNtPath;

    __declspec(align(8)) SCertInfo CertInfo = { 0 };
    if ((UseFileImage || UseRamDisk) && (!NT_SUCCESS(SbieApi_QueryDrvInfo(-1, &CertInfo, sizeof(CertInfo))) || !(CertInfo.active && (UseFileImage ? CertInfo.opt_enc : CertInfo.opt_sec)))) {
        const WCHAR* strings[] = { boxname, UseFileImage ? L"UseFileImage" : L"UseRamDisk" , NULL };
        SbieApi_LogMsgExt(session_id, UseFileImage ? 6009 : 6008, strings);
        errlvl = 0x66;
    } else

    if(!pRoot->Mount || pRoot->Mount->NtPath.empty()) {
//        SbieApi_LogEx(session_id, 2201, L"AcquireBoxRoot %S", boxname);
        
        if (UseRamDisk) {

            if(!m_RamDisk || m_RamDisk->NtPath.empty())
                m_RamDisk = FindImDisk(L"", session_id);
            if (!m_RamDisk) {
                ULONG sizeKb = SbieApi_QueryConfNumber(NULL, L"RamDiskSizeKb", 0);
				if (sizeKb < 100*1024) // we want at lesat 100MB
					SbieApi_LogEx(session_id, 2238, L"");
                else {
                    WCHAR drvLetter[32] = { 0 };
                    SbieApi_QueryConf(NULL, L"RamDiskLetter", 0, drvLetter, sizeof(drvLetter));
                    m_RamDisk = MountImDisk(L"", NULL, sizeKb, session_id, *drvLetter ? drvLetter : NULL);
                }
            }
            pRoot->Mount = m_RamDisk;
        }
        else if (UseFileImage) {

            std::wstring ImageFile = GetImageFileName(file_root);

            //WCHAR Password[128 + 1];
            //SbieApi_QueryConfAsIs(boxname, L"BoxPassword", 0, Password, sizeof(Password)); // todo
            //
            // file_root is the box's FileRootPath from the user-editable ini,
            // so open the image as the session user and hand ImBox only the
            // handle, see OpenImageFile;  an image that is already mounted
            // is reused only when that user can read it
            //

            pRoot->Mount = FindImDisk(ImageFile, session_id);
            if (pRoot->Mount) {
                if (!CheckImageAccess(ImageFile, eImpSessionUser, session_id))
                    pRoot->Mount = NULL;
            }
            else {
                //ULONG sizeKb = SbieApi_QueryConfNumber(NULL, L"BoxImageSizeKb", 4194304);
                HANDLE hImage = OpenImageFile(ImageFile, GENERIC_READ | GENERIC_WRITE, false, eImpSessionUser, session_id);
                if (hImage) {
                    pRoot->Mount = MountImDisk(ImageFile, NULL, 0, session_id, NULL, 0, hImage);
                    CloseHandle(hImage); // ImBox has its own duplicate
                }
            }

            //pRoot->AutoUnmount = SbieApi_QueryConfBool(boxname, L"AutoUnmount", FALSE);
        }
            
        if (!pRoot->Mount || pRoot->Mount->NtPath.empty())
            errlvl = 0x11;
        else
            pRoot->Path = file_root;
        //    pRoot->Mount->RefCount++;
    }

    if (errlvl == 0 && !pRoot->InUse) {

        //
        // Append box name and try to create
        //

        TargetNtPath = pRoot->Mount->NtPath + L"\\";
        if (UseRamDisk) // ram disk is shared so individualize the folder names
            TargetNtPath += boxname;
        else
            TargetNtPath += SBIEDISK_LABEL;

        HANDLE handle = OpenOrCreateNtFolder(TargetNtPath.c_str());
        if (!handle)
            errlvl = 0x12;
        else
        {
            CloseHandle(handle);

            //
            // Setup box root folder junction
            //
            // This runs on the DriverAssist inject thread (no pipe client), so
            // impersonate the session's interactive user around the host-path
            // create: file_root comes from the box's FileRootPath in the
            // non-admin-writable ini, and must not let a standard user steer
            // SYSTEM into creating a world-writable directory outside their reach.
            //

            errlvl = CreateJunction(TargetNtPath, file_root, session_id, eImpSessionUser);
        }
    }

    LeaveCriticalSection(&m_CritSec);

    if (errlvl) {

        ULONG err = GetLastError();
        if (err == ERROR_DIR_NOT_EMPTY)
            SbieApi_LogEx(session_id, 2239, L"%S", boxname);
        else
            SbieApi_LogEx(session_id, 2230, L"%S [%02X / %d]", boxname, errlvl, err);

        //
        // Clean up on error
        //

        ReleaseBoxRoot(reg_root, true, session_id);

        return false;
    }
    return true;
}


//---------------------------------------------------------------------------
// LockBoxRoot
//---------------------------------------------------------------------------


void MountManager::LockBoxRoot(const WCHAR* reg_root, ULONG session_id)
{
    EnterCriticalSection(&m_CritSec);

    auto I = m_RootMap.find(reg_root);
    if (I != m_RootMap.end()) {
//        SbieApi_LogEx(session_id, 2201, L"LockBoxRoot %S", reg_root);
        I->second->InUse = true;
    }
    
    LeaveCriticalSection(&m_CritSec);
}


//---------------------------------------------------------------------------
// ReleaseBoxRoot
//---------------------------------------------------------------------------


void MountManager::ReleaseBoxRoot(const WCHAR* reg_root, bool force, ULONG session_id)
{
    EnterCriticalSection(&m_CritSec);

    auto I = m_RootMap.find(reg_root);
    if (I != m_RootMap.end()) {
//        SbieApi_LogEx(session_id, 2201, L"ReleaseBoxRoot %S", reg_root);
        I->second->InUse = false;
		if (!I->second->Mount)
			m_RootMap.erase(I);
		else if (force || I->second->AutoUnmount) {
			RemoveJunction(I->second->Path.c_str(), session_id);
            if (I->second->Mount == m_RamDisk) {
				//I->second->Mount->RefCount--;
				m_RootMap.erase(I);
			}
			//else if (m_hCleanUpThread == INVALID_HANDLE_VALUE)
			//	m_hCleanUpThread = CreateThread(NULL, 0, CleanUp, this, 0, NULL);
            else {

                if (I->second->Mount->Protected)
                    SbieApi_Call(API_UNPROTECT_ROOT, 1, I->first.c_str());

                UnmountImDiskLocked(I->second->Mount, session_id);
            }
		}
    }
    
    LeaveCriticalSection(&m_CritSec);
}


//---------------------------------------------------------------------------
// CleanUp
//---------------------------------------------------------------------------


//DWORD WINAPI MountManager::CleanUp(LPVOID lpThreadParameter)
//{
//    MountManager* This = (MountManager*)lpThreadParameter;
//
//    EnterCriticalSection(&This->m_CritSec);
//    for (;;) {
//        
//        ULONG session_id = 0;
//        std::shared_ptr<BOX_MOUNT> pToUnMount;
//
//        for (auto I = This->m_RootMap.begin(); I != This->m_RootMap.end(); ) {
//            if (!I->second->InUse && I->second->AutoUnmount) {
//                if (I->second->Mount->RefCount > 1) {
//                    I->second->Mount->RefCount--;
//                    I = This->m_RootMap.erase(I);
//                    continue;
//                }
//                else if (I->second->Mount->RefCount == 1) { // || I->second->Mount->RefCount == -1
//                    pToUnMount = I->second->Mount;
//                    session_id = I->second->session_id;
//                    break;
//                }
//            }
//            ++I;
//        }
//
//        if (!pToUnMount)
//            break; // nothing to do
//
//        std::wstring Device = pToUnMount->NtPath;
//        HANDLE hProcess = pToUnMount->ProcessHandle;
//        pToUnMount->RefCount = -1; // 1 -> -1
//
//        LeaveCriticalSection(&This->m_CritSec);
//    
//        bool ok = UnMountImDisk(Device, hProcess);
//
//        if(!ok)
//            SbieApi_LogEx(session_id, 2237, L"%S", Device.c_str());
//
//        EnterCriticalSection(&This->m_CritSec);
//
//        if (ok) {
//            for (auto I = This->m_RootMap.begin(); I != This->m_RootMap.end(); ++I) {
//                if (I->second->Mount == pToUnMount) {
//                    if(I->second->Mount->Protected)
//                        SbieApi_Call(API_UNPROTECT_ROOT, 1, I->first.c_str());
//                    This->m_RootMap.erase(I);
//                    break;
//                }
//            }
//        }
//    }
//
//    CloseHandle(This->m_hCleanUpThread);
//    This->m_hCleanUpThread = INVALID_HANDLE_VALUE;
//    LeaveCriticalSection(&This->m_CritSec);
//
//    return 0;
//}


//---------------------------------------------------------------------------
// TryUnMountImDisk
//---------------------------------------------------------------------------


bool MountManager::TryUnmountImDisk(const std::wstring& Device, HANDLE hProcess, int iMode)
{
    bool ok = false;

    if (Device.size() <= IMDISK_DEVICE_LEN)
        return false; // not an imdisk path
    std::wstring cmd;
    switch (iMode)
    {
    case 0: cmd = L"imdisk -d -u "; break;  // graceful
    case 1: cmd = L"imdisk -D -u "; break;  // forced
    case 2: cmd = L"imdisk -R -u "; break;  // emergency
    }
    cmd += Device.substr(IMDISK_DEVICE_LEN);

    STARTUPINFO si = { sizeof(STARTUPINFO) };
    PROCESS_INFORMATION pi = { 0 };
    if (CreateProcess(NULL, (WCHAR*)cmd.c_str(), NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        if (WaitForSingleObject(pi.hProcess, 10 * 1000) == WAIT_OBJECT_0) {
            DWORD ret = 0;
            GetExitCodeProcess(pi.hProcess, &ret);
            ok = (ret == 0 || ret == 1); // 0 - ok // 1 - device not found (already unmounted?)
        }
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);

        if (ok && hProcess) {
            WaitForSingleObject(hProcess, 10 * 1000);
            CloseHandle(hProcess);
        }
    }

    return ok;
}


//---------------------------------------------------------------------------
// UnMountImDisk
//---------------------------------------------------------------------------


bool MountManager::UnmountImDisk(const std::wstring& Device, HANDLE hProcess) 
{
    for (int i = 0; i < 7; i++) { // 5 attempt normal and 2 forced
        if (TryUnmountImDisk(Device, hProcess, i > 4 ? 1 : 0))
            return true;
        Sleep(1000);
    }
    // last emergency attempt
    TryUnmountImDisk(Device, hProcess, 2);
    return false; // report an error when emergency unmoutn was needed
}


//---------------------------------------------------------------------------
// UnmountImDiskLocked
//---------------------------------------------------------------------------


bool MountManager::UnmountImDiskLocked(const std::shared_ptr<BOX_MOUNT>& pToUnMount, ULONG session_id)
{
    std::wstring Device = pToUnMount->NtPath;
    HANDLE hProcess = pToUnMount->ProcessHandle;
    pToUnMount->Unmounting = true;
    //pToUnMount->RefCount = -1; // 1 -> -1

    LeaveCriticalSection(&m_CritSec);
    
    bool ok = UnmountImDisk(Device, hProcess);

    if(!ok)
        SbieApi_LogEx(session_id, 2237, L"%S", Device.c_str());

    EnterCriticalSection(&m_CritSec);

    for (auto I = m_RootMap.begin(); I != m_RootMap.end(); ++I) {
        if (I->second->Mount == pToUnMount) {
            if (ok)
                m_RootMap.erase(I);
            else
                pToUnMount->Unmounting = false;
            break;
        }
    }

    return ok;
}


//---------------------------------------------------------------------------
// UnmountAll
//---------------------------------------------------------------------------


void MountManager::UnmountAll()
{
    EnterCriticalSection(&m_CritSec);

    for (auto I = m_RootMap.begin(); I != m_RootMap.end(); I++) {
        RemoveJunction(I->second->Path.c_str(), -1);
        if (I->second->Mount && I->second->Mount != m_RamDisk)
            UnmountImDisk(I->second->Mount->NtPath, I->second->Mount->ProcessHandle);
    }
    if(m_RamDisk)
        UnmountImDisk(m_RamDisk->NtPath, m_RamDisk->ProcessHandle);

    LeaveCriticalSection(&m_CritSec);
}

