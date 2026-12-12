# DynData — dynamic-offset table updater

Internal maintenance tool. It keeps the Sandboxie driver's dynamic-offset table
(`Sandboxie/core/drv/dyn_data.c`, the body of `Dyndata_InitDefault`) honest by
checking the per-build `EPROCESS` / `TOKEN` / `ETHREAD` / `KTHREAD` member
offsets against real Microsoft symbols.

It is **not** shipped and is **not** part of a normal build — run it on a dev
machine, review the diff, commit.

## How it works

1. **Baseline.** `dyndata_base.inc` is a verbatim copy of the hand-maintained
   `Dyndata_InitDefault` body (all arch tables: ARM64, AMD64, i386). It is the
   known-good, human-verified starting point and the thing you diff against.
2. **Sample.** For the chosen arches, it enumerates builds from an *identity
   source* (default [Winbindex](https://winbindex.m417z.com) `ntoskrnl.exe`;
   or, with `--identities`, System Informer's `kphdyn.xml` — see below),
   downloads each needed PE from the Microsoft symbol server, reads its CodeView
   record, downloads the matching PDB (cached; reruns fetch only new builds),
   and reads the member offsets with the **DIA SDK**. It only fetches one
   representative build (the lowest in range) per base entry, so a 1000+ entry
   identity list still costs just a handful of downloads:

   | Field | Symbol (ntoskrnl) |
   |-------|-------------------|
   | `ImpersonationData_offset` | `_ETHREAD.ClientSecurity` |
   | `RestrictedSidCount_offset` | `_TOKEN.RestrictedSidCount` |
   | `RestrictedSids_offset` | `_TOKEN.RestrictedSids` |
   | `UserAndGroups_offset` | `_TOKEN.UserAndGroups` |
   | `UserAndGroupCount_offset` | `_TOKEN.UserAndGroupCount` |
   | `Flags2_offset` | `_EPROCESS.Flags2` (else `PrimaryTokenFrozen` bitfield) |
   | `SignatureLevel_offset` | `_EPROCESS.SignatureLevel` |
   | `MitigationFlags_offset` | `_EPROCESS.MitigationFlags` |
   | `TrapFrame_offset` | `_KTHREAD.TrapFrame` (x64 only) |

3. **Patch.** It writes `dyndata_offsets.inc` as a **surgical update** of the
   base: for each table entry it finds the lowest sampled build inside the
   entry's `[min,max]` range and, for the fields above, rewrites the value only
   when it is a concrete offset that actually differs. Everything else is left
   byte-for-byte:
   - `Clipboard_offset` — win32k, not in public PDBs (see below) — never touched.
   - `ServiceTable_offset` — never touched.
   - any `-1` (dynamic) or `0` (disabled) base value — never touched.
   - build ranges, order, comments, formatting — untouched.

   So `diff dyndata_base.inc dyndata_offsets.inc` shows exactly which offsets
   changed and nothing else.

### Validated

- Winbindex x64: reproduces the whole table with a **2-line diff** — it
  independently derives the 24H2 fix (via sibling build 26100 it corrects the
  `26040+` entry `MitigationFlags 0x9d0 -> 0x750`, `SignatureLevel 0x878 ->
  0x5F8`, i.e. PR #5781) and changes nothing else.
- `--identities` (kphdyn.xml), x64 + arm64: samples **26040 directly** (exact
  boundary, not a sibling) for the same x64 fix, **and** corrects the arm64
  `26040+` entry `MitigationFlags 0xA90 -> 0x810`, `SignatureLevel 0x938 ->
  0x6B8` — which Winbindex can't reach at all. It also surfaces smaller
  review-worthy deltas where a coarse insider-era base range spans two layouts
  (e.g. `18290..18309` `ImpersonationData 0x668 -> 0x670` at build 18305).

## What it does NOT do

- **`Clipboard_offset`** is a win32k `tagWINDOWSTATION.pClipBase` offset. Public
  `win32kbase`/`win32kfull` PDBs ship no struct type info (the value has always
  been found by disassembling `win32kfull!FindClipFormat`), so the tool leaves
  the base value in place. Maintain it by hand when it moves.
- **Pre-`SignatureLevel` builds** (roughly `<= 15063`): those `_EPROCESS` fields
  did not exist yet, so extraction reports "core offsets missing" and the tool
  skips the build, keeping the base entry (which uses the right older handling).
- It does not add or re-range entries. If a brand-new build introduces a new
  layout, add a base entry for it by hand; the tool then fills/verifies it.
- The default Winbindex `ntoskrnl.exe` index is **x64-only** and lists only the
  major RTM builds — no `20348`/`26040`/insider/ARM64 builds. Use `--identities`
  for those (next section). Without it, `--arch arm64` is a no-op and the ARM64
  base table is left untouched.

## Identity source: Winbindex vs. kphdyn.xml

The *identity source* supplies the list of builds and each build's exact PE
identity (`timestamp`+`size`, the symbol-server key); everything after that is
arch-agnostic. Two sources:

- **Winbindex** (default): quick, but x64-only and RTM-only.
- **`--identities <kphdyn.xml>`**: System Informer's dynamic-data index from
  [`winsiderss/si-dyndata`](https://github.com/winsiderss/si-dyndata)
  (**MIT**). It lists thousands of builds — **amd64 *and* arm64**, every
  revision incl. the interim builds Winbindex lacks (20348, 26040, …) — each
  with its `timestamp`+`size`. `--identities-latest` downloads the current
  `kphdyn.xml` from that repo's latest release first.

  We borrow **only build identities** from `kphdyn.xml`; the offset *values* are
  always re-read from the PDBs by our own DIA pass. kphdyn's own `<fields>` are
  System Informer-specific and are never consumed. The file is a dev-time input
  (kept in the ignored cache dir), not shipped in Sandboxie.

  Attribution: `kphdyn.xml` © Winsider Seminars & Solutions, Inc., MIT License.

## Build

Open `SandboxieTools.sln` (VS 2022, v143), build **DynData** for **x64** (the
build is arch-agnostic — it reads PDBs of any target). The VS DIA SDK is wired
in automatically and `msdia140.dll` is copied next to the exe post-build.

## Usage

```
DynData.exe --base dyndata_base.inc --out dyndata_offsets.inc
    --base <file>     baseline table (default dyndata_base.inc)
    --out <file>      updated table (default dyndata_offsets.inc)
    --cache <dir>     PDB/manifest cache (default .\dyndata_cache)
    --arch <a>        x64 | arm64 | all (default all)
    --min-build <n>   lowest OS build to sample (default 10240)
    --only-build <n>  sample a single build (smoke test)
    --identities <f>  use a kphdyn.xml identity list instead of Winbindex
                      (covers arm64 and the interim builds Winbindex lacks)
    --identities-latest   download kphdyn.xml from si-dyndata first
```

Review and commit: `diff dyndata_base.inc dyndata_offsets.inc`, then publish
`dyndata_offsets.inc` to `Sandboxie/core/drv/` and include it from
`dyn_data.c`:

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

When the generated table is accepted, update `dyndata_base.inc` to match so the
next run diffs against the new baseline.
