# DynData — dynamic-offset table generator

Internal maintenance tool. It regenerates the Sandboxie driver's dynamic-offset
table (`Sandboxie/core/drv/dyn_data.c`, the body of `Dyndata_InitDefault`) from
real Microsoft symbols, so the per-build `EPROCESS` / `TOKEN` / `ETHREAD` /
`KTHREAD` / `tagWINDOWSTATION` offsets are correct instead of hand-copied.

It is **not** shipped and is **not** part of a normal build — run it on a dev
machine, review the output, and commit the generated `.inc`.

## What it does

1. Downloads the [Winbindex](https://winbindex.m417z.com) index for
   `ntoskrnl.exe` and `win32kbase.sys` (gzip, decompressed in-process) and lists
   every x64 and ARM64 build, keeping the newest revision per build.
2. For each build, downloads the matching PE from the Microsoft symbol server
   (`msdl.microsoft.com`), reads its CodeView record, and downloads the matching
   PDB. PEs/PDBs are cached; reruns fetch only new builds (tracked by a manifest
   keyed on the binaries' timestamp+size, so unchanged builds cost no network).
3. Reads the member offsets with the **DIA SDK** (`msdia140.dll`):

   | Field | Module | Symbol |
   |-------|--------|--------|
   | `ImpersonationData_offset` | ntoskrnl | `_ETHREAD.ClientSecurity` |
   | `RestrictedSidCount_offset` | ntoskrnl | `_TOKEN.RestrictedSidCount` |
   | `RestrictedSids_offset` | ntoskrnl | `_TOKEN.RestrictedSids` |
   | `UserAndGroups_offset` | ntoskrnl | `_TOKEN.UserAndGroups` |
   | `UserAndGroupCount_offset` | ntoskrnl | `_TOKEN.UserAndGroupCount` |
   | `Flags2_offset` | ntoskrnl | `_EPROCESS.Flags2` (else `PrimaryTokenFrozen` bitfield) |
   | `SignatureLevel_offset` | ntoskrnl | `_EPROCESS.SignatureLevel` |
   | `MitigationFlags_offset` | ntoskrnl | `_EPROCESS.MitigationFlags` |
   | `TrapFrame_offset` | ntoskrnl | `_KTHREAD.TrapFrame` (x64 only) |
   | `Clipboard_offset` | win32kbase | `tagWINDOWSTATION.pClipBase` (carried forward if unresolved) |

   `ServiceTable_offset` is emitted as `-1` (dynamic), matching the current table.
4. Coalesces consecutive builds that share a layout into `[min,max]` ranges and
   writes an `.inc` that is a drop-in body for `Dyndata_InitDefault`.

## Build

Open `SandboxieTools.sln` in Visual Studio (2022, v143) and build **DynData**
for **x64** (a single x64 build reads both x64 and ARM64 PDBs). The project adds
the VS DIA SDK (`$(VSInstallDir)DIA SDK`) include/lib automatically.

If `msdia140.dll` is not COM-registered on the machine, copy it next to the exe
(it is under `<VSInstallDir>\DIA SDK\bin\amd64\`); the tool also activates it
directly from the DLL without registration.

## Usage

```
DynData.exe --out dyndata_offsets.inc --i386-from ..\..\Sandboxie\core\drv\dyn_data.c
    --cache <dir>     PDB/manifest cache (default .\dyndata_cache)
    --out <file>      output .inc (default dyndata_offsets.inc)
    --arch <a>        x64 | arm64 | all (default all)
    --min-build <n>   lowest OS build to include (default 10240)
    --only-build <n>  process a single build (smoke test / verification)
    --i386-from <f>   embed the legacy i386 branch verbatim from this dyn_data.c
```

Smoke-test one build and eyeball it against the current table:

```
DynData.exe --arch x64 --only-build 19041
```

## Wiring the generated table into the driver

The output is published to `Sandboxie/core/drv/dyndata_offsets.inc` and included
by `dyn_data.c`:

```c
_FX NTSTATUS Dyndata_InitDefault(PSBIE_DYNDATA* pDefault, ULONG* pDefaultSize)
{
    PSBIE_DYNDATA Default = NULL;
    ULONG DefaultSize = 0;
#include "dyndata_offsets.inc"
    *pDefault = Default;
    *pDefaultSize = DefaultSize;
    return STATUS_SUCCESS;
}
```

The `WIN11_LATEST` / `SVR2025` / … build `#define`s stay in `dyn_data.c` above
the include; the newest generated entry uses `OsBuild_max = WIN11_LATEST` so it
keeps matching newer revisions until the table is regenerated.

## Notes / limits

- `Clipboard_offset` comes from win32kbase and is the most fragile; the tool
  carries the previous build's value forward when a PDB can't resolve it. Spot
  check it after a regen.
- The tool samples every build Winbindex knows, so coalesced ranges are made
  contiguous (an entry's max is the next entry's min − 1); a build that truly
  does not exist leaves no gap to worry about.
- First full run downloads a lot of PDBs (hundreds of MB+). Keep the cache.
