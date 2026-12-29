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
// EpMapperServer -- using PipeServer
//---------------------------------------------------------------------------

#include "stdafx.h"

#include "EpMapperServer.h"
#include "EpMapperWire.h"
#include "core/dll/sbiedll.h"
#include "common/defines.h"
#include "core/drv/api_defs.h"
#include <vector>
#include <string>
#include <memory>
#include <rpcdcep.h>
#include "common/str_util.h"

//---------------------------------------------------------------------------
// Constructor
//---------------------------------------------------------------------------


EpMapperServer::EpMapperServer(PipeServer *pipeServer)
{
    pipeServer->Register(MSGID_EPMAPPER, this, Handler);
}


//---------------------------------------------------------------------------
// Handler
//---------------------------------------------------------------------------


MSG_HEADER *EpMapperServer::Handler(void *_this, MSG_HEADER *msg)
{
    EpMapperServer *pThis = (EpMapperServer *)_this;

    if (msg->msgid == MSGID_EPMAPPER_GET_PORT_NAME)
        return pThis->EpmapperGetPortNameHandler(msg);
    if (msg->msgid == MSGID_EPMAPPER_RESOLVE_ON_DEMAND)
        return pThis->ResolveOnDemandHandler(msg);

    return NULL;
}


namespace
{
    // NDR transfer syntax identifier from MS-RPCE section 2.2.4.12.
    struct __declspec(uuid("8a885d04-1ceb-11c9-9fe8-08002b104860")) NdrTransferSyntaxUuid;
    const RPC_SYNTAX_IDENTIFIER NdrTransferSyntax = {
        __uuidof(NdrTransferSyntaxUuid), {2, 0}
    };

    const DWORD ResolveOnDemandTimeoutMs = 5000;
    const DWORD ResolveOnDemandCancelGraceMs = 500;
    const LONG MaxResolveOnDemandWorkers = 2;
    volatile LONG ActiveResolveOnDemandWorkers = 0;

    struct HostEndpointLookup
    {
        volatile LONG references;
        volatile LONG cancelled;
        volatile LONG inRpc;
        HANDLE callerToken;
        RPC_IF_ID interfaceId;
        NTSTATUS status;
        WCHAR port[DYNAMIC_PORT_NAME_CHARS];
    };

    void ReleaseHostEndpointLookup(HostEndpointLookup *lookup)
    {
        if (InterlockedDecrement(&lookup->references) == 0) {
            CloseHandle(lookup->callerToken);
            HeapFree(GetProcessHeap(), 0, lookup);
            InterlockedDecrement(&ActiveResolveOnDemandWorkers);
        }
    }

    // Match the driver's digit-only conversion in Pattern_wcstol.
    ULONG ReadHexLength(const WCHAR *&text)
    {
        ULONG length = 0;
        while (*text >= L'0' && *text <= L'9') {
            length = length * 10 + (*text - L'0');
            ++text;
        }
        return length;
    }

    bool ContainsHexWildcard(const WCHAR *name)
    {
        constexpr WCHAR prefix[] = L"__hex";
        constexpr ULONG maxDigits = 255;

        for (const WCHAR *token = wcsistr(name, prefix); token; token = wcsistr(token + 1, prefix)) {
            const WCHAR *suffix = token + (ARRAYSIZE(prefix) - 1);
            if (wcsncmp(suffix, L"__", 2) == 0)
                return true;

            const ULONG minimum = ReadHexLength(suffix);
            if (!minimum || minimum > maxDigits || !*suffix)
                continue;
            if (wcsncmp(suffix, L"__", 2) == 0)
                return true;

            // Pattern_Match3 skips one separator before the upper bound.
            ++suffix;
            const ULONG maximum = ReadHexLength(suffix);
            if (minimum <= maximum && maximum <= maxDigits && wcsncmp(suffix, L"__", 2) == 0)
                return true;
        }
        return false;
    }

    constexpr WCHAR RpcControlPrefix[] = L"\\RPC Control\\";

    bool BuildRpcPortPath(const WCHAR *name, WCHAR *port)
    {
        constexpr size_t prefixLength = ARRAYSIZE(RpcControlPrefix) - 1;
        const size_t nameLength = wcslen(name);
        if (!nameLength || nameLength >= DYNAMIC_PORT_NAME_CHARS - prefixLength)
            return false;

        // The client supplies this name through the narrow RPC_PROTSEQ_ENDPOINT.
        for (const WCHAR *p = name; *p; ++p)
            if (*p > 0x7f)
                return false;

        // Process_AddPath parses image qualifiers, expands variables and compiles patterns.
        if (wcspbrk(name, L"\\/:,%*?") || ContainsHexWildcard(name))
            return false;

        wmemcpy(port, RpcControlPrefix, prefixLength);
        wmemcpy(port + prefixLength, name, nameLength + 1);
        return true;
    }

    bool ParseLocalRpcBinding(RPC_WSTR binding, WCHAR *port)
    {
        RPC_WSTR endpoint = NULL;
        RPC_WSTR protocol = NULL;
        const RPC_STATUS status = RpcStringBindingParseW(binding, NULL, &protocol, NULL, &endpoint, NULL);
        const bool resolved = status == RPC_S_OK && protocol && endpoint &&
            wcscmp((const WCHAR *)protocol, L"ncalrpc") == 0 &&
            BuildRpcPortPath((const WCHAR *)endpoint, port);

        if (endpoint)
            RpcStringFreeW(&endpoint);
        if (protocol)
            RpcStringFreeW(&protocol);
        return resolved;
    }

    NTSTATUS ResolveHostEndpoint(HostEndpointLookup *lookup, WCHAR *port)
    {
        RPC_CLIENT_INTERFACE spec = {};
        spec.Length = sizeof(spec);
        spec.InterfaceId.SyntaxGUID = lookup->interfaceId.Uuid;
        spec.InterfaceId.SyntaxVersion.MajorVersion = lookup->interfaceId.VersMajor;
        spec.InterfaceId.SyntaxVersion.MinorVersion = lookup->interfaceId.VersMinor;
        spec.TransferSyntax = NdrTransferSyntax;

        RPC_BINDING_HANDLE binding = NULL;
        RPC_STATUS status = RpcBindingFromStringBindingW((RPC_WSTR)L"ncalrpc:", &binding);
        if (status != RPC_S_OK)
            return STATUS_UNSUCCESSFUL;

        // Ordered with ResolveOnDemandHandler: either we see cancelled before
        // entering the call, or the handler sees inRpc and cancels this thread.
        InterlockedExchange(&lookup->inRpc, 1);
        if (InterlockedCompareExchange(&lookup->cancelled, 0, 0)) {
            InterlockedExchange(&lookup->inRpc, 0);
            RpcBindingFree(&binding);
            return STATUS_IO_TIMEOUT;
        }
        status = RpcEpResolveBinding(binding, &spec);
        InterlockedExchange(&lookup->inRpc, 0);
        RPC_WSTR stringBinding = NULL;
        if (status == RPC_S_OK)
            status = RpcBindingToStringBindingW(binding, &stringBinding);
        RpcBindingFree(&binding);

        if (status == RPC_S_CALL_CANCELLED)
            return STATUS_IO_TIMEOUT;
        if (status == EPT_S_NOT_REGISTERED)
            return STATUS_NOT_FOUND;
        if (status == ERROR_ACCESS_DENIED)
            return STATUS_ACCESS_DENIED;
        if (status != RPC_S_OK)
            return STATUS_UNSUCCESSFUL;

        const bool resolved = ParseLocalRpcBinding(stringBinding, port);
        RpcStringFreeW(&stringBinding);
        return resolved ? STATUS_SUCCESS : STATUS_NOT_FOUND;
    }

    DWORD WINAPI ResolveHostEndpointWorker(void *parameter)
    {
        HostEndpointLookup *lookup = (HostEndpointLookup *)parameter;
        lookup->status = STATUS_ACCESS_DENIED;
        RpcMgmtSetCancelTimeout(0);
        if (SetThreadToken(NULL, lookup->callerToken)) {
            lookup->status = ResolveHostEndpoint(lookup, lookup->port);
            RevertToSelf();
        }
        ReleaseHostEndpointLookup(lookup);
        return 0;
    }
}


//---------------------------------------------------------------------------
// ResolveOnDemandHandler
//---------------------------------------------------------------------------


MSG_HEADER *EpMapperServer::ResolveOnDemandHandler(MSG_HEADER *msg)
{
    const EPMAPPER_RESOLVE_ON_DEMAND_REQ *req = (const EPMAPPER_RESOLVE_ON_DEMAND_REQ *)msg;
    if (msg->length != sizeof(*req) || !req->wszPortId[0] ||
        !wmemchr(req->wszPortId, L'\0', DYNAMIC_PORT_ID_CHARS))
        return SHORT_REPLY(STATUS_INVALID_PARAMETER);

    const ULONG processId = PipeServer::GetCallerProcessId();
    // Pin the caller process object before querying its box and image.
    std::unique_ptr<void, decltype(&CloseHandle)> process(
        OpenProcess(SYNCHRONIZE, FALSE, processId), CloseHandle);
    if (!process || WaitForSingleObject(process.get(), 0) != WAIT_TIMEOUT)
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    WCHAR box[BOXNAME_COUNT];
    WCHAR image[256];
    if (!NT_SUCCESS(SbieApi_QueryProcessEx((HANDLE)(ULONG_PTR)processId, ARRAYSIZE(image), box, image, NULL, NULL)))
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    WCHAR rule[CONF_LINE_LEN];
    if (!SbieDll_GetStringForStringList(req->wszPortId, box, L"RpcPortBindingOnDemand", rule, sizeof(rule)))
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    WCHAR *uuid = wcschr(rule, L',');
    if (!uuid)
        return SHORT_REPLY(STATUS_INVALID_PARAMETER);
    *uuid++ = L'\0';
    if (!*rule || _wcsicmp(rule, image) != 0)
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    WCHAR *version = wcschr(uuid, L',');
    if (!version)
        return SHORT_REPLY(STATUS_INVALID_PARAMETER);
    *version++ = L'\0';
    if (wcslen(uuid) != 38 || uuid[0] != L'{' || uuid[37] != L'}')
        return SHORT_REPLY(STATUS_INVALID_PARAMETER);
    uuid[37] = L'\0';

    RPC_IF_ID interfaceId = {};
    if (UuidFromStringW((RPC_WSTR)(uuid + 1), &interfaceId.Uuid) != RPC_S_OK)
        return SHORT_REPLY(STATUS_INVALID_PARAMETER);

    WCHAR *end = NULL;
    const ULONG major = wcstoul(version, &end, 10);
    if (end == version || *end != L'.' || major > USHRT_MAX)
        return SHORT_REPLY(STATUS_INVALID_PARAMETER);
    version = end + 1;
    const ULONG minor = wcstoul(version, &end, 10);
    if (end == version || *end || minor > USHRT_MAX)
        return SHORT_REPLY(STATUS_INVALID_PARAMETER);
    interfaceId.VersMajor = (USHORT)major;
    interfaceId.VersMinor = (USHORT)minor;

    if (interfaceId.Uuid != req->interfaceId.Uuid ||
        interfaceId.VersMajor != req->interfaceId.VersMajor ||
        interfaceId.VersMinor != req->interfaceId.VersMinor)
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    // The driver's per-process port permission does not attach RPC message filters.
    if (SbieDll_GetStringForStringList(req->wszPortId, box, L"RpcPortFilter", rule, sizeof(rule)))
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    MSG_HEADER *reply = NULL;
    if (PipeServer::ImpersonateCaller(&reply) != 0)
        return reply;
    HANDLE token = NULL;
    OpenThreadToken(GetCurrentThread(), TOKEN_QUERY | TOKEN_IMPERSONATE, TRUE, &token);
    RevertToSelf();
    if (!token)
        return SHORT_REPLY(STATUS_ACCESS_DENIED);

    // Local endpoint resolution can remain pending in the RPC runtime.
    // Limit both the wait on the pipe server and the number of outstanding RPCs.
    if (InterlockedIncrement(&ActiveResolveOnDemandWorkers) > MaxResolveOnDemandWorkers) {
        InterlockedDecrement(&ActiveResolveOnDemandWorkers);
        CloseHandle(token);
        return SHORT_REPLY(STATUS_DEVICE_BUSY);
    }

    std::unique_ptr<HostEndpointLookup, decltype(&ReleaseHostEndpointLookup)> lookup(
        (HostEndpointLookup *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(HostEndpointLookup)),
        ReleaseHostEndpointLookup);
    if (!lookup) {
        InterlockedDecrement(&ActiveResolveOnDemandWorkers);
        CloseHandle(token);
        return SHORT_REPLY(STATUS_INSUFFICIENT_RESOURCES);
    }

    // The handler and worker each own one reference. The worker may outlive the wait.
    lookup->references = 2;
    lookup->callerToken = token;
    lookup->interfaceId = interfaceId;

    HANDLE worker = CreateThread(NULL, 0, ResolveHostEndpointWorker, lookup.get(), 0, NULL);
    if (!worker) {
        ReleaseHostEndpointLookup(lookup.get()); // No worker to release its reference.
        return SHORT_REPLY(STATUS_INSUFFICIENT_RESOURCES);
    }

    const DWORD wait = WaitForSingleObject(worker, ResolveOnDemandTimeoutMs);
    if (wait == WAIT_TIMEOUT) {
        InterlockedExchange(&lookup->cancelled, 1);
        if (InterlockedCompareExchange(&lookup->inRpc, 0, 0)) {
            RpcCancelThreadEx(worker, 0);
            WaitForSingleObject(worker, ResolveOnDemandCancelGraceMs);
        }
        CloseHandle(worker);
        return SHORT_REPLY(STATUS_IO_TIMEOUT);
    }
    CloseHandle(worker);
    if (wait != WAIT_OBJECT_0)
        return SHORT_REPLY(STATUS_UNSUCCESSFUL);
    if (lookup->status != STATUS_SUCCESS)
        return SHORT_REPLY(lookup->status);
    if (WaitForSingleObject(process.get(), 0) != WAIT_TIMEOUT)
        return SHORT_REPLY(STATUS_NOT_FOUND);

    EPMAPPER_GET_PORT_NAME_RPL *result =
        (EPMAPPER_GET_PORT_NAME_RPL *)LONG_REPLY(sizeof(EPMAPPER_GET_PORT_NAME_RPL));
    if (!result)
        return SHORT_REPLY(STATUS_INSUFFICIENT_RESOURCES);

    // A null port ID limits the grant to this PID and skips the driver's global port list.
    result->h.status = SbieApi_Call(API_OPEN_DYNAMIC_PORT, 5,
        (ULONG_PTR)lookup->port, (ULONG_PTR)processId,
        (ULONG_PTR)0, (ULONG_PTR)0, (ULONG_PTR)0);
    if (result->h.status == STATUS_SUCCESS)
        wmemcpy(result->wszPortName, lookup->port, DYNAMIC_PORT_NAME_CHARS);
    else
        ZeroMemory(result->wszPortName, sizeof(result->wszPortName));
    return &result->h;
}


//---------------------------------------------------------------------------
// EpmapperGetPortNameHandler
//---------------------------------------------------------------------------


MSG_HEADER *EpMapperServer::EpmapperGetPortNameHandler(MSG_HEADER *msg)
{
    EPMAPPER_GET_PORT_NAME_REQ *req = (EPMAPPER_GET_PORT_NAME_REQ *)msg;
    if (req->h.length < sizeof(EPMAPPER_GET_PORT_NAME_REQ))
        return SHORT_REPLY(E_INVALIDARG);

    HANDLE idProcess = (HANDLE)(ULONG_PTR)PipeServer::GetCallerProcessId();
    WCHAR boxname[BOXNAME_COUNT];
    if (!NT_SUCCESS(SbieApi_QueryProcess(idProcess, boxname, NULL, NULL, NULL)))
        return SHORT_REPLY(E_FAIL);

    const WCHAR* wstrSpooler = L"Spooler";
    /*const WCHAR* wstrWPAD = L"WinHttpAutoProxySvc";
    //const WCHAR* wstrBT = L"bthserv";
    //const WCHAR* wstrSSDP = L"ssdpsrv";
    RPC_IF_ID ifidGCS       = { {0x88abcbc3, 0x34EA, 0x76AE, { 0x82, 0x15, 0x76, 0x75, 0x20, 0x65, 0x5A, 0x23 }}, 0, 0 };   // {88ABCBC3-34EA-76AE-8215-767520655A23}
    RPC_IF_ID ifidSmartCard = { {0xC6B5235A, 0xE413, 0x481D, { 0x9A, 0xC8, 0x31, 0x68, 0x1B, 0x1F, 0xAA, 0xF5 }}, 1, 1 };   // {C6B5235A-E413-481D-9AC8-31681B1FAAF5}
    RPC_IF_ID ifidBluetooth = { {0x2ACB9D68, 0xB434, 0x4B3E, { 0xB9, 0x66, 0xE0, 0x6B, 0x4B, 0x3A, 0x84, 0xCB }}, 1, 0 };   // {2ACB9D68-B434-4B3E-B966-E06B4B3A84CB}
    RPC_IF_ID ifidSSDP      = { {0x4B112204, 0x0E19, 0x11D3, { 0xB4, 0x2B, 0x00, 0x00, 0xF8, 0x1F, 0xEB, 0x9F }}, 1, 0 };   // {4B112204-0E19-11D3-B42B-0000F81FEB9F}*/

    RPC_IF_ID ifidRequest;
    WCHAR pwszServiceName [81];
    *pwszServiceName = 0;

    WCHAR buf[MAX_PATH];

    if (_wcsicmp(req->wszPortId, SPOOLER_PORT_ID) == 0) {
        if (SbieApi_QueryConfBool(boxname, L"ClosePrintSpooler", FALSE)) 
            return SHORT_REPLY(E_ACCESSDENIED);
        wcscpy_s(pwszServiceName, 81, wstrSpooler);
    }
    /*else if (_wcsicmp(req->wszPortId, WPAD_PORT_ID) == 0) {
        wcscpy_s(pwszServiceName, 81, wstrWPAD);
    }
    else if (_wcsicmp(req->wszPortId, BT_PORT_ID) == 0) {
        if (!SbieApi_QueryConfBool(boxname, L"OpenBluetooth", FALSE)) 
            return SHORT_REPLY(E_ACCESSDENIED);
        //wcscpy_s(pwszServiceName, 81, wstrBT);
        memcpy(&ifidRequest, &ifidBluetooth, sizeof(RPC_IF_ID)); 
    }
    else if (_wcsicmp(req->wszPortId, SSDP_PORT_ID) == 0) {
        if (!SbieApi_QueryConfBool(boxname, L"OpenUPnP", FALSE)) 
            return SHORT_REPLY(E_ACCESSDENIED);
        //wcscpy_s(pwszServiceName, 81, wstrSSDP);
        memcpy(&ifidRequest, &ifidSSDP, sizeof(RPC_IF_ID));
    }
    else if (_wcsicmp(req->wszPortId, GAME_CONFIG_STORE_PORT_ID) == 0) {
        memcpy(&ifidRequest, &ifidGCS, sizeof(RPC_IF_ID));
    }
    else if (_wcsicmp(req->wszPortId, SMART_CARD_PORT_ID) == 0) {
        if (!SbieApi_QueryConfBool(boxname, L"OpenSmartCard", TRUE)) 
            return SHORT_REPLY(E_ACCESSDENIED);
        memcpy(&ifidRequest, &ifidSmartCard, sizeof(RPC_IF_ID));
    }
    else 
        return SHORT_REPLY(E_INVALIDARG);*/
    else
    {
        if (SbieDll_GetStringForStringList(req->wszPortId, boxname, L"RpcPortBindingIfId", buf, sizeof(buf)))
        {
            unsigned short uuid[37];
            wmemcpy((WCHAR*)uuid, buf + 1, 36); uuid[36] = 0;

            ifidRequest.VersMajor = 0;
            ifidRequest.VersMinor = 0;
            if(UuidFromString(uuid, &ifidRequest.Uuid) != RPC_S_OK)
                return SHORT_REPLY(E_INVALIDARG);
        }
        else if (SbieDll_GetStringForStringList(req->wszPortId, boxname, L"RpcPortBindingSvc", buf, sizeof(buf)))
        {
            wcscpy_s(pwszServiceName, 81, buf);
        }
        else
            return SHORT_REPLY(E_INVALIDARG);
    }

    EPMAPPER_GET_PORT_NAME_RPL *rpl = (EPMAPPER_GET_PORT_NAME_RPL *)LONG_REPLY(sizeof(EPMAPPER_GET_PORT_NAME_RPL));
    if (rpl == NULL)
        return SHORT_REPLY(E_OUTOFMEMORY);

    rpl->h.status = STATUS_NOT_FOUND;
    rpl->wszPortName[0] = L'\0';

    if (*pwszServiceName) {

        HANDLE hPid = NULL;

        // find the service process
        //ULONG error = 0;
        SC_HANDLE sc_handle = OpenSCManager(NULL, NULL, GENERIC_READ);
        if (sc_handle)
        {
            SC_HANDLE svc_handle = OpenService(sc_handle, pwszServiceName, SERVICE_QUERY_STATUS | SERVICE_QUERY_CONFIG);
            if (svc_handle) 
            {
                SERVICE_STATUS_PROCESS service_status;
                ULONG len = sizeof(service_status);
                if (QueryServiceStatusEx(svc_handle, SC_STATUS_PROCESS_INFO, (BYTE*)&service_status, len, &len))
                    hPid = (HANDLE)service_status.dwProcessId;
                //else
                //    error = GetLastError();
                CloseServiceHandle(svc_handle);
            }
            //else
            //    error = GetLastError();
            CloseServiceHandle(sc_handle);
        }
        //else
        //    error = GetLastError();

        if (hPid)
        {
            // Param 1 is the service PID
            // Param 2 will return the port name with "\RPC Control\" prepended
            rpl->h.status = SbieApi_Call(
                API_GET_DYNAMIC_PORT_FROM_PID, 2,
                (ULONG_PTR)hPid,
                (ULONG_PTR)rpl->wszPortName);
        }
    }
    else {

        RPC_EP_INQ_HANDLE hContext = 0;

        // ask EpMapper for dynamic endpoint names for the desired RPC_IF_ID
        RPC_STATUS status = RpcMgmtEpEltInqBegin(NULL, RPC_C_EP_MATCH_BY_IF, &ifidRequest, RPC_C_VERS_ALL, NULL, &hContext);
        if (status == RPC_S_OK)
        {
            RPC_BINDING_HANDLE hBinding = 0;
            RPC_IF_ID ifidEndpoint;

            // return the 1st match that contains "LRPC-"
            while ((status = RpcMgmtEpEltInqNextW(hContext, &ifidEndpoint, &hBinding, NULL, NULL)) == RPC_S_OK)
            {
                WCHAR wstrPortName[DYNAMIC_PORT_NAME_CHARS];

                RPC_WSTR pwszPortName = NULL;
                RpcBindingToStringBindingW(hBinding, &pwszPortName);   // Get string port name. Format is "ncalrpc:[LRPC-f760d5b40689a98168]"
                RpcBindingFree(&hBinding);                             // each binding returned by RpcMgmtEpEltInqNextW must be freed by the caller
                if (pwszPortName == NULL)
                    continue;
                wcsncpy(wstrPortName, (wchar_t*)pwszPortName + 9, DYNAMIC_PORT_NAME_CHARS); // format is "ncalrpc:[LRPC-f760d5b40689a98168]" We only want actual port name
                wstrPortName[23] = 0;                                                       // Take off the ']'
                RpcStringFreeW(&pwszPortName);

                if (wcsncmp(wstrPortName, L"LRPC-", 5) == 0 /*|| wcsncmp(wstrPortName, L"OLE", 3) == 0*/)
                {
                    _snwprintf(rpl->wszPortName, DYNAMIC_PORT_NAME_CHARS, L"\\RPC Control\\%s", wstrPortName);
                    rpl->h.status = STATUS_SUCCESS;
                    break;
                }
            }
            RpcMgmtEpEltInqDone(&hContext);
        }

        //rpl->hr = status;
    }

    if (rpl->h.status == STATUS_SUCCESS)
    {
        //
        // Note: it seems that chrome.exe resolves GAME_CONFIG_STORE_PORT in one process and accesses from another.
        // So, since here we only open non critical ports, we will use PID 0 to open them globally
        // instead of only for the one process. Todo: make it per sandbox instead
        //
        // Note: Filter is only support for globally open ports, i.e. when process_id == 0
        // Todo: Add per process ALPC message filter
        //

        std::vector<UCHAR> FilterIDs;

        //
        // Note: Open[Name]Endpoint Settings allow to disable the message id filter for any given endpoint,
        // available options: OpenWPADEndpoint, OpenLsaEndpoint*, OpenSamEndpoint*
        //  * implemented in driver
        //

        if(!SbieApi_QueryConfBool(boxname, (std::wstring(L"Open") + req->wszPortId + L"Endpoint").c_str(), FALSE)) 
        {
            //
            // For security reasons the setting RpcPortFilter=[Name],[message_id],[function_name] 
            // allows to filter individual message_id's by the driver,
            // function_name is only provided for reference and not currently used.
            //

            for (int i = 0; SbieDll_GetStringsForStringList(req->wszPortId, boxname, L"RpcPortFilter", i, buf, sizeof(buf)); i++)
            {
                WCHAR* test_value = NULL;
                ULONG test_len = 0;
                if (SbieDll_GetTagValue(buf, NULL, (const WCHAR**)&test_value, &test_len, L',')) {
                    test_value[test_len] = L'\0';
                    FilterIDs.push_back((UCHAR)_wtoi(test_value));
                }
            }
        }

        // Param 1 is dynamic port name (e.g. "LRPC-f760d5b40689a98168"), WCHAR[DYNAMIC_PORT_NAME_CHARS]
        // Param 2 is the process PID for which to open the port, can be 0 when port is special
        // Param 3 is the port type/identifier
        // Param 4 Filter ID count, array count
        // Param 5 Filter ID buffer, UCHAR Array
        rpl->h.status = SbieApi_Call(API_OPEN_DYNAMIC_PORT, 5,
            (ULONG_PTR)rpl->wszPortName,
            (ULONG_PTR)0, 
            (ULONG_PTR)req->wszPortId,
            (ULONG_PTR)FilterIDs.size(), // count
            (ULONG_PTR)FilterIDs.data());
    }

    return (MSG_HEADER *)rpl;
}


