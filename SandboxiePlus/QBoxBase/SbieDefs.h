#pragma once

#define SANDBOXIE		L"Sandboxie"

#define REQUEST_LEN     4096
#define CONF_LINE_LEN   2000

#define SBIESVC_PORT	L"\\RPC Control\\SbieSvcPort"

//#define SANDBOXIE_INI   L"Sandboxie.ini"

#define SBIEDRV         L"SbieDrv"
#define SBIEDRV_SYS     L"SbieDrv.sys"

#define SBIESVC         L"SbieSvc"
#define SBIESVC_EXE     L"SbieSvc.exe"

#define SBIELDR_EXE     L"SbieLdr.exe"

#define SBIESTART_EXE   L"Start.exe"

#define SBIEMSG_DLL     L"SbieMsg.dll"

#define MAX_REQUEST_LENGTH      (2048 * 1024)

#ifndef _WIN32
//
// What the ini interface, the box names and the trace need from Sandboxie's
// headers (core/drv/api_flags.h, common/defines.h) and from ntstatus.h. On
// Windows those headers are included instead; the values have to be the same.
//

#define CONF_GET_PROPERTY		0x01000000L
#define CONF_JUST_EXPAND		0x80000000L
#define CONF_GET_NO_GLOBAL		0x40000000L
#define CONF_GET_NO_EXPAND		0x20000000L
#define CONF_GET_NO_TEMPLS		0x10000000L

// What kind of access a trace entry is about, from core/drv/api_defs.h.
#define MONITOR_SYSCALL					0x00000001
#define MONITOR_PIPE					0x00000002
#define MONITOR_IPC						0x00000003
#define MONITOR_WINCLASS				0x00000004
#define MONITOR_DRIVE					0x00000005
#define MONITOR_COMCLASS				0x00000006
#define MONITOR_RTCLASS					0x00000007
#define MONITOR_IGNORE					0x00000008
#define MONITOR_IMAGE					0x00000009
#define MONITOR_FILE					0x0000000A
#define MONITOR_KEY						0x0000000B
#define MONITOR_OTHER					0x0000000C
#define MONITOR_NETFW					0x0000000D
#define MONITOR_SCM						0x0000000E // Service Control Manager
#define MONITOR_APICALL					0x0000000F
#define MONITOR_RPC						0x00000010
#define MONITOR_DNS						0x00000011
#define MONITOR_HOOK					0x00000012
#define MONITOR_CLIPBOARD				0x00000013
#define MONITOR_DEBUG					0x00000014
#define MONITOR_TYPE_MASK				0x000000FF
#define MONITOR_RESERVED				0x0000FF00
#define MONITOR_OPEN					0x00010000
#define MONITOR_DENY					0x00020000 // CLOSED
#define MONITOR_DISPOSITION_MASK		0x000F0000
#define MONITOR_ALLOWED					0x00100000
#define MONITOR_DENIDED					0x00200000
#define MONITOR_SUCCESS					0x00400000
#define MONITOR_FAILURE					0x00800000
#define MONITOR_RESULT_MASK				0x00F00000
#define MONITOR_UNUSED					0x3F000000
#define MONITOR_TRACE					0x40000000
#define MONITOR_USER					0x80000000

#define BOXNAME_COUNT			(38 + 2)

// 32 bits wide, as on Windows: a long has 64 here, and a status kept in a
// qint32 would never compare equal to one of the codes below.
typedef int NTSTATUS;
#define STATUS_SUCCESS					((NTSTATUS)0x00000000L)
#define STATUS_PENDING					((NTSTATUS)0x00000103L)
#define STATUS_UNSUCCESSFUL				((NTSTATUS)0xC0000001L)
#define STATUS_NOT_IMPLEMENTED			((NTSTATUS)0xC0000002L)
#define STATUS_NOT_SUPPORTED				((NTSTATUS)0xC00000BBL)
#define STATUS_BUFFER_TOO_SMALL			((NTSTATUS)0xC0000023L)
#define STATUS_OBJECT_NAME_INVALID		((NTSTATUS)0xC0000033L)
#define STATUS_NAME_TOO_LONG			((NTSTATUS)0xC0000106L)
#define STATUS_RESOURCE_NAME_NOT_FOUND	((NTSTATUS)0xC000008BL)
#define STATUS_NO_MORE_ENTRIES			((NTSTATUS)0x8000001AL)
#define NT_SUCCESS(Status)				(((NTSTATUS)(Status)) >= 0)
#endif
