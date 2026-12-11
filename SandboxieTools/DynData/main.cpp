/*
 * Copyright 2026 David Xanatos, xanasoft.com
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

//
// DynData - offline generator for the Sandboxie driver's dynamic-offset table.
//
// It enumerates every ntoskrnl.exe / win32kbase.sys build from the Winbindex
// index, downloads each matching PDB from the Microsoft symbol server, reads
// the EPROCESS / TOKEN / ETHREAD / KTHREAD / tagWINDOWSTATION member offsets
// with the DIA SDK, coalesces consecutive builds that share a layout into
// [min,max] ranges, and writes an .inc that is the body of
// Dyndata_InitDefault (see Sandboxie/core/drv/dyn_data.c).
//
// Internal maintenance tool - run periodically, commit the generated .inc.
//

#include <windows.h>
#include <stdio.h>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include "net.h"
#include "json.h"
#include "pe.h"
#include "pdb.h"

#define MACHINE_AMD64   0x8664
#define MACHINE_ARM64   0xAA64

static const wchar_t* SYMSRV = L"https://msdl.microsoft.com/download/symbols";
static const wchar_t* WINBINDEX = L"https://winbindex.m417z.com/data/by_filename_compressed";

// ---------------------------------------------------------------------------

struct Offsets {
    long clip = -1, imp = -1, rsc = -1, rs = -1, ug = -1, ugc = -1;
    long flags2 = -1, sig = -1, mitig = -1, trap = -1;
    bool ok = false;

    // fields that define a distinct layout (exclude 'ok')
    bool operator==(const Offsets& o) const {
        return clip == o.clip && imp == o.imp && rsc == o.rsc && rs == o.rs &&
               ug == o.ug && ugc == o.ugc && flags2 == o.flags2 &&
               sig == o.sig && mitig == o.mitig && trap == o.trap;
    }
    bool operator!=(const Offsets& o) const { return !(*this == o); }
};

struct ModVer {
    unsigned build = 0, rev = 0;
    unsigned timestamp = 0, virtualSize = 0;
    std::string version;
};

struct BuildInfo {
    ModVer ntos;        // ntoskrnl.exe
    ModVer win32;       // win32kbase.sys (build 0 if unknown)
    Offsets off;
};

// ---------------------------------------------------------------------------

static std::wstring Widen(const std::string& s)
{
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), NULL, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

// parse "10.0.26100.1234 (branch...)" -> build=26100 rev=1234
static bool ParseVersion(const std::string& v, unsigned& build, unsigned& rev)
{
    unsigned a, b, c, d;
    if (sscanf_s(v.c_str(), "%u.%u.%u.%u", &a, &b, &c, &d) == 4) {
        build = c; rev = d; return true;
    }
    return false;
}

static std::wstring SymUrl(const wchar_t* module, unsigned ts, unsigned vs)
{
    wchar_t buf[512];
    swprintf_s(buf, L"%s/%s/%08X%X/%s", SYMSRV, module, ts, vs, module);
    return buf;
}

static std::wstring PdbUrl(const PdbRef& ref)
{
    return std::wstring(SYMSRV) + L"/" + Widen(ref.pdbName) + L"/" +
           Widen(ref.id) + L"/" + Widen(ref.pdbName);
}

static bool FileExists(const std::wstring& p)
{
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

// Download a module's PE from the symbol server and fetch its matching PDB
// into the cache; returns the local PDB path (empty on failure).
static std::wstring FetchPdb(const std::wstring& cache, const wchar_t* module,
                             unsigned ts, unsigned vs)
{
    std::vector<unsigned char> pe;
    if (!HttpGet(SymUrl(module, ts, vs), pe)) {
        fprintf(stderr, "  [fetch] PE download failed for %ls %08X%X\n", module, ts, vs);
        return L"";
    }
    PdbRef ref = PeGetPdbRef(pe);
    if (!ref.valid) { fprintf(stderr, "  [fetch] no CodeView in %ls\n", module); return L""; }

    std::wstring dir = cache + L"\\pdb";
    CreateDirectoryW(dir.c_str(), NULL);
    std::wstring path = dir + L"\\" + Widen(ref.id) + L"_" + Widen(ref.pdbName);
    if (FileExists(path)) return path;

    if (!HttpGetToFile(PdbUrl(ref), path)) {
        fprintf(stderr, "  [fetch] PDB download failed: %ls\n", PdbUrl(ref).c_str());
        return L"";
    }
    return path;
}

// ---------------------------------------------------------------------------
// Winbindex enumeration
// ---------------------------------------------------------------------------

// Download+parse an index, returning per-build the newest-revision ModVer for
// the requested machine type.
static bool LoadIndex(const wchar_t* module, unsigned machine,
                      std::map<unsigned, ModVer>& out)
{
    std::wstring url = std::wstring(WINBINDEX) + L"/" + module + L".json.gz";
    std::vector<unsigned char> gz, js;
    printf("  downloading index %ls ...\n", module);
    if (!HttpGet(url, gz)) return false;
    if (!GUnzip(gz, js)) return false;
    JsonPtr root = JsonParse((const char*)js.data(), js.size());
    if (!root || !root->isObject()) { fprintf(stderr, "  [idx] parse failed\n"); return false; }

    for (auto& kv : root->obj) {
        JsonPtr e = kv.second;
        if (!e || !e->isObject()) continue;
        JsonPtr fi = e->get("fileInfo");
        if (!fi || !fi->isObject()) continue;
        JsonPtr mt = fi->get("machineType");
        JsonPtr tsv = fi->get("timestamp");
        JsonPtr vsv = fi->get("virtualSize");
        JsonPtr ver = fi->get("version");
        if (!mt || !tsv || !vsv || !ver || !ver->isString()) continue;
        if ((unsigned)mt->num != machine) continue;

        ModVer mv;
        if (!ParseVersion(ver->str, mv.build, mv.rev)) continue;
        mv.timestamp = (unsigned)tsv->num;
        mv.virtualSize = (unsigned)vsv->num;
        mv.version = ver->str;

        auto it = out.find(mv.build);
        if (it == out.end() || mv.rev > it->second.rev)
            out[mv.build] = mv;   // keep newest revision per build
    }
    printf("  index %ls: %u builds (machine %04X)\n", module, (unsigned)out.size(), machine);
    return true;
}

// ---------------------------------------------------------------------------
// DIA extraction
// ---------------------------------------------------------------------------

static Offsets ExtractNtos(const std::wstring& pdb, bool amd64)
{
    Offsets o;
    DiaPdb d;
    if (!d.Open(pdb)) return o;
    o.imp   = d.MemberOffset(L"_ETHREAD", L"ClientSecurity");
    o.rsc   = d.MemberOffset(L"_TOKEN", L"RestrictedSidCount");
    o.rs    = d.MemberOffset(L"_TOKEN", L"RestrictedSids");
    o.ug    = d.MemberOffset(L"_TOKEN", L"UserAndGroups");
    o.ugc   = d.MemberOffset(L"_TOKEN", L"UserAndGroupCount");
    o.flags2= d.MemberOffset(L"_EPROCESS", L"Flags2|PrimaryTokenFrozen");
    o.sig   = d.MemberOffset(L"_EPROCESS", L"SignatureLevel");
    o.mitig = d.MemberOffset(L"_EPROCESS", L"MitigationFlags|MitigationFlagsValues");
    o.trap  = amd64 ? d.MemberOffset(L"_KTHREAD", L"TrapFrame") : -1;
    // core fields required; Flags2 may legitimately be dynamic on old builds
    o.ok = (o.imp >= 0 && o.rsc >= 0 && o.rs >= 0 && o.ug >= 0 &&
            o.sig >= 0 && o.mitig >= 0);
    return o;
}

static long ExtractClip(const std::wstring& pdb)
{
    DiaPdb d;
    if (!d.Open(pdb)) return -1;
    return d.MemberOffset(L"tagWINDOWSTATION", L"pClipBase");
}

// ---------------------------------------------------------------------------
// manifest (incremental cache)
// ---------------------------------------------------------------------------

static std::wstring ManifestPath(const std::wstring& cache, const char* arch)
{
    return cache + L"\\manifest_" + Widen(arch) + L".tsv";
}

static void LoadManifest(const std::wstring& path, std::map<unsigned, BuildInfo>& m)
{
    FILE* f = _wfopen(path.c_str(), L"r");
    if (!f) return;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        BuildInfo bi; unsigned build;
        if (sscanf_s(line, "%u %u %u %u %u %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld",
            &build, &bi.ntos.timestamp, &bi.ntos.virtualSize,
            &bi.win32.timestamp, &bi.win32.virtualSize,
            &bi.off.clip, &bi.off.imp, &bi.off.rsc, &bi.off.rs, &bi.off.ug,
            &bi.off.ugc, &bi.off.flags2, &bi.off.sig, &bi.off.mitig, &bi.off.trap) == 15) {
            bi.ntos.build = build; bi.off.ok = true;
            m[build] = bi;
        }
    }
    fclose(f);
}

static void SaveManifest(const std::wstring& path, const std::map<unsigned, BuildInfo>& m)
{
    FILE* f = _wfopen(path.c_str(), L"w");
    if (!f) return;
    for (auto& kv : m) {
        const BuildInfo& bi = kv.second;
        fprintf(f, "%u %u %u %u %u %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld\n",
            kv.first, bi.ntos.timestamp, bi.ntos.virtualSize,
            bi.win32.timestamp, bi.win32.virtualSize,
            bi.off.clip, bi.off.imp, bi.off.rsc, bi.off.rs, bi.off.ug,
            bi.off.ugc, bi.off.flags2, bi.off.sig, bi.off.mitig, bi.off.trap);
    }
    fclose(f);
}

// ---------------------------------------------------------------------------
// code generation
// ---------------------------------------------------------------------------

static std::string Hx(long v)
{
    char b[32];
    if (v < 0) return "-1";
    sprintf_s(b, "0x%X", (unsigned)v);
    return b;
}

// Emit one arch block (newest build first). 'builds' ascending by build number.
static void EmitArch(FILE* f, const char* ifdef, const char* machineMacro,
                     bool amd64, const std::vector<BuildInfo>& builds)
{
    // coalesce ascending runs of identical layout
    struct Run { unsigned minBuild, maxBuild; Offsets off; std::string ver; };
    std::vector<Run> runs;
    for (const auto& b : builds) {
        if (!runs.empty() && runs.back().off == b.off)
            runs.back().maxBuild = b.ntos.build;
        else
            runs.push_back({ b.ntos.build, b.ntos.build, b.off, b.ntos.version });
    }

    fprintf(f, "%s\n\n", ifdef);
    fprintf(f, "#define DATA_COUNT %u\n\n", (unsigned)runs.size());
    fprintf(f, "    INIT_DATA(%s, DATA_COUNT)\n\n", machineMacro);
    fprintf(f, "    BEGIN_DATA\n\n");

    // newest first
    for (int i = (int)runs.size() - 1; i >= 0; i--) {
        const Run& r = runs[i];
        // contiguous ranges: max = (next newer run's min) - 1, top = WIN11_LATEST
        std::string maxStr;
        if (i == (int)runs.size() - 1) maxStr = "WIN11_LATEST";
        else { char b[16]; sprintf_s(b, "%u", runs[i + 1].minBuild - 1); maxStr = b; }

        fprintf(f, "    // %u+  (%s)\n", r.minBuild, r.ver.c_str());
        fprintf(f, "    Data->OsBuild_max = %s;\n", maxStr.c_str());
        fprintf(f, "    Data->OsBuild_min = %u;\n\n", r.minBuild);
        fprintf(f, "    Data->Clipboard_offset = %s;\n\n", Hx(r.off.clip).c_str());
        fprintf(f, "    Data->ImpersonationData_offset = %s;\n\n", Hx(r.off.imp).c_str());
        fprintf(f, "    Data->RestrictedSidCount_offset = %s;\n", Hx(r.off.rsc).c_str());
        fprintf(f, "    Data->RestrictedSids_offset = %s;\n", Hx(r.off.rs).c_str());
        fprintf(f, "    Data->UserAndGroups_offset = %s;\n", Hx(r.off.ug).c_str());
        fprintf(f, "    Data->UserAndGroupCount_offset = %s;\n\n", Hx(r.off.ugc).c_str());
        fprintf(f, "    Data->Flags2_offset = %s;\n", Hx(r.off.flags2).c_str());
        fprintf(f, "    Data->SignatureLevel_offset = %s;\n", Hx(r.off.sig).c_str());
        fprintf(f, "    Data->MitigationFlags_offset = %s;\n\n", Hx(r.off.mitig).c_str());
        if (amd64)
            fprintf(f, "    Data->TrapFrame_offset = %s;\n\n", Hx(r.off.trap).c_str());
        fprintf(f, "    Data->ServiceTable_offset = -1;\n");
        fprintf(f, "    //\n\n");
        if (i > 0) fprintf(f, "    NEXT_DATA\n\n");
    }
    fprintf(f, "    END_DATA\n\n");
}

// ---------------------------------------------------------------------------

static int ProcessArch(const std::wstring& cache, const char* archName,
                       unsigned machine, bool amd64, unsigned minBuild,
                       unsigned onlyBuild, std::vector<BuildInfo>& result)
{
    std::map<unsigned, ModVer> ntosIdx, win32Idx;
    if (!LoadIndex(L"ntoskrnl.exe", machine, ntosIdx)) return 1;
    LoadIndex(L"win32kbase.sys", machine, win32Idx);   // optional

    std::wstring manPath = ManifestPath(cache, archName);
    std::map<unsigned, BuildInfo> manifest;
    LoadManifest(manPath, manifest);

    long carryClip = -1;
    unsigned done = 0, fetched = 0, reused = 0;
    for (auto& kv : ntosIdx) {           // ascending
        unsigned build = kv.first;
        if (build < minBuild) continue;
        if (onlyBuild && build != onlyBuild) continue;
        ModVer& nv = kv.second;
        ModVer wv; auto wit = win32Idx.find(build);
        if (wit != win32Idx.end()) wv = wit->second;

        // incremental: same binary identity as recorded -> reuse
        auto mit = manifest.find(build);
        if (mit != manifest.end() &&
            mit->second.ntos.timestamp == nv.timestamp &&
            mit->second.ntos.virtualSize == nv.virtualSize &&
            mit->second.win32.timestamp == wv.timestamp &&
            mit->second.win32.virtualSize == wv.virtualSize) {
            BuildInfo bi = mit->second;
            bi.ntos.build = build; bi.ntos.version = nv.version;
            result.push_back(bi);
            if (bi.off.clip >= 0) carryClip = bi.off.clip;
            reused++; continue;
        }

        printf("[%s] build %u (%s)\n", archName, build, nv.version.c_str());
        std::wstring ntosPdb = FetchPdb(cache, L"ntoskrnl.exe", nv.timestamp, nv.virtualSize);
        if (ntosPdb.empty()) continue;

        BuildInfo bi;
        bi.ntos = nv; bi.win32 = wv;
        bi.off = ExtractNtos(ntosPdb, amd64);
        if (!bi.off.ok) {
            fprintf(stderr, "  [warn] core offsets missing for build %u; skipping\n", build);
            continue;
        }
        // clipboard from win32kbase, else carry forward
        if (wv.timestamp) {
            std::wstring wpdb = FetchPdb(cache, L"win32kbase.sys", wv.timestamp, wv.virtualSize);
            if (!wpdb.empty()) {
                long c = ExtractClip(wpdb);
                if (c >= 0) { bi.off.clip = c; carryClip = c; }
            }
        }
        if (bi.off.clip < 0) bi.off.clip = carryClip;   // carry forward

        result.push_back(bi);
        manifest[build] = bi;
        fetched++;
        if ((fetched % 10) == 0) SaveManifest(manPath, manifest);
    }
    SaveManifest(manPath, manifest);
    printf("[%s] %u builds (%u fetched, %u reused)\n", archName,
        (unsigned)result.size(), fetched, reused);
    return result.empty() ? 1 : 0;
}

// ---------------------------------------------------------------------------

// Extract the i386 branch (between "#else ! _WIN64" and "#endif _WIN64",
// exclusive) from an existing dyn_data.c so the generated .inc is drop-in.
static std::string ReadI386Block(const std::wstring& path)
{
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return "";
    std::string all; char buf[4096]; size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) all.append(buf, n);
    fclose(f);
    size_t a = all.find("#else ! _WIN64");
    if (a == std::string::npos) return "";
    a = all.find('\n', a);
    if (a == std::string::npos) return "";
    size_t b = all.find("#endif _WIN64", a);
    if (b == std::string::npos) return "";
    // back up to the start of the #endif line
    size_t ls = all.rfind('\n', b);
    return all.substr(a + 1, (ls == std::string::npos ? b : ls) - (a + 1));
}

static void Usage()
{
    printf(
      "DynData - generate the Sandboxie driver dynamic-offset table from PDBs\n\n"
      "  DynData.exe [options]\n"
      "    --cache <dir>     PDB/manifest cache (default .\\dyndata_cache)\n"
      "    --out <file>      output .inc (default dyndata_offsets.inc)\n"
      "    --arch <a>        x64 | arm64 | all (default all)\n"
      "    --min-build <n>   lowest OS build to include (default 10240)\n"
      "    --only-build <n>  process a single build (smoke test)\n"
      "    --i386-from <f>   embed the i386 branch verbatim from this dyn_data.c\n");
}

int wmain(int argc, wchar_t** argv)
{
    std::wstring cache = L".\\dyndata_cache";
    std::wstring out = L"dyndata_offsets.inc";
    std::wstring arch = L"all";
    std::wstring i386From;
    unsigned minBuild = 10240;
    unsigned onlyBuild = 0;

    for (int i = 1; i < argc; i++) {
        std::wstring a = argv[i];
        auto next = [&](const wchar_t* def)->std::wstring { return (i + 1 < argc) ? argv[++i] : def; };
        if (a == L"--cache") cache = next(cache.c_str());
        else if (a == L"--out") out = next(out.c_str());
        else if (a == L"--arch") arch = next(L"all");
        else if (a == L"--min-build") minBuild = _wtoi(next(L"10240").c_str());
        else if (a == L"--only-build") onlyBuild = _wtoi(next(L"0").c_str());
        else if (a == L"--i386-from") i386From = next(L"");
        else { Usage(); return (a == L"--help" || a == L"-h") ? 0 : 1; }
    }

    CreateDirectoryW(cache.c_str(), NULL);

    std::vector<BuildInfo> amd, arm;
    bool doX64 = (arch == L"all" || arch == L"x64");
    bool doArm = (arch == L"all" || arch == L"arm64");

    if (doX64) {
        printf("=== x64 (AMD64) ===\n");
        if (ProcessArch(cache, "x64", MACHINE_AMD64, true, minBuild, onlyBuild, amd) && !onlyBuild)
            fprintf(stderr, "x64 produced no data\n");
    }
    if (doArm) {
        printf("=== arm64 ===\n");
        if (ProcessArch(cache, "arm64", MACHINE_ARM64, false, minBuild, onlyBuild, arm) && !onlyBuild)
            fprintf(stderr, "arm64 produced no data\n");
    }

    // sort ascending by build for emitter
    auto byBuild = [](const BuildInfo& a, const BuildInfo& b) { return a.ntos.build < b.ntos.build; };
    std::sort(amd.begin(), amd.end(), byBuild);
    std::sort(arm.begin(), arm.end(), byBuild);

    FILE* f = _wfopen(out.c_str(), L"w");
    if (!f) { fprintf(stderr, "cannot write %ls\n", out.c_str()); return 1; }

    fprintf(f, "//\n// Generated by SandboxieTools\\DynData - do not edit by hand.\n");
    fprintf(f, "// Body of Dyndata_InitDefault (see dyn_data.c).  The i386 block\n");
    fprintf(f, "// below is preserved verbatim from the hand-maintained table.\n//\n\n");

    if (!arm.empty()) EmitArch(f, "#ifdef _M_ARM64", "IMAGE_FILE_MACHINE_ARM64", false, arm);
    else fprintf(f, "#ifdef _M_ARM64\n#error \"regenerate: no ARM64 data\"\n");

    if (!amd.empty()) { fprintf(f, "#elif _WIN64\n\n"); EmitArch(f, "", "IMAGE_FILE_MACHINE_AMD64", true, amd); }
    else fprintf(f, "#elif _WIN64\n#error \"regenerate: no AMD64 data\"\n");

    std::string i386;
    if (!i386From.empty()) i386 = ReadI386Block(i386From);
    fprintf(f, "#else // i386 - preserved from the hand-maintained table\n\n");
    if (!i386.empty())
        fwrite(i386.data(), 1, i386.size(), f);
    else
        fprintf(f, "#error \"pass --i386-from <dyn_data.c> to embed the i386 block\"\n\n");
    fprintf(f, "#endif _WIN64\n");
    fclose(f);

    printf("\nwrote %ls (x64=%u arm64=%u builds)\n", out.c_str(),
        (unsigned)amd.size(), (unsigned)arm.size());
    return 0;
}
