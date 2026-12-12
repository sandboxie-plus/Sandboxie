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
// DynData - incremental updater for the Sandboxie driver dynamic-offset table.
//
// It starts from dyndata_base.inc (a verbatim copy of the hand-maintained
// Dyndata_InitDefault body), samples real EPROCESS / TOKEN / ETHREAD / KTHREAD
// member offsets from Microsoft PDBs (builds enumerated via Winbindex, or via
// System Informer's kphdyn.xml for arm64 + interim builds; fetched from the
// symbol server, read with the DIA SDK), and writes dyndata_offsets.inc as
// a SURGICAL update of the base: only concrete ntoskrnl offset values that
// actually differ are rewritten.  Ranges, Clipboard_offset (win32k, not in
// public PDBs), ServiceTable_offset, and any -1/0 (dynamic/disabled) markers
// are left exactly as in the base, so `diff base generated` shows precisely
// which offsets changed and nothing else.
//
// Internal maintenance tool - run periodically, review the diff, commit.
//

#include <windows.h>
#include <stdio.h>
#include <string>
#include <vector>
#include <map>
#include <set>
#include "net.h"
#include "json.h"
#include "pe.h"
#include "pdb.h"

#define MACHINE_AMD64   0x8664
#define MACHINE_ARM64   0xAA64
#define NO_MAX          0xFFFFFFFFu

static const wchar_t* SYMSRV = L"https://msdl.microsoft.com/download/symbols";
static const wchar_t* WINBINDEX = L"https://winbindex.m417z.com/data/by_filename_compressed";
static const wchar_t* KPHDYN_URL = L"https://github.com/winsiderss/si-dyndata/releases/latest/download/kphdyn.xml";

// ---------------------------------------------------------------------------

struct Offsets {
    long imp = -1, rsc = -1, rs = -1, ug = -1, ugc = -1;
    long flags2 = -1, sig = -1, mitig = -1, trap = -1;
    bool ok = false;
};

struct ModVer { unsigned build = 0, rev = 0, timestamp = 0, virtualSize = 0; std::string version; };

// ---------------------------------------------------------------------------

static std::wstring Widen(const std::string& s)
{
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), NULL, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

static bool ParseVersion(const std::string& v, unsigned& build, unsigned& rev)
{
    unsigned a, b, c, d;
    if (sscanf_s(v.c_str(), "%u.%u.%u.%u", &a, &b, &c, &d) == 4) { build = c; rev = d; return true; }
    return false;
}

static std::wstring SymUrl(const wchar_t* module, unsigned ts, unsigned vs)
{
    wchar_t buf[512]; swprintf_s(buf, L"%s/%s/%08X%X/%s", SYMSRV, module, ts, vs, module); return buf;
}
static std::wstring PdbUrl(const PdbRef& ref)
{
    return std::wstring(SYMSRV) + L"/" + Widen(ref.pdbName) + L"/" + Widen(ref.id) + L"/" + Widen(ref.pdbName);
}
static bool FileExists(const std::wstring& p)
{
    DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static std::wstring FetchPdb(const std::wstring& cache, const wchar_t* module, unsigned ts, unsigned vs)
{
    std::vector<unsigned char> pe;
    if (!HttpGet(SymUrl(module, ts, vs), pe)) { fprintf(stderr, "  [fetch] PE failed %ls %08X%X\n", module, ts, vs); return L""; }
    PdbRef ref = PeGetPdbRef(pe);
    if (!ref.valid) { fprintf(stderr, "  [fetch] no CodeView in %ls\n", module); return L""; }
    std::wstring dir = cache + L"\\pdb"; CreateDirectoryW(dir.c_str(), NULL);
    std::wstring path = dir + L"\\" + Widen(ref.id) + L"_" + Widen(ref.pdbName);
    if (FileExists(path)) return path;
    if (!HttpGetToFile(PdbUrl(ref), path)) { fprintf(stderr, "  [fetch] PDB failed %ls\n", PdbUrl(ref).c_str()); return L""; }
    return path;
}

static bool LoadIndex(const wchar_t* module, unsigned machine, std::map<unsigned, ModVer>& out)
{
    std::wstring url = std::wstring(WINBINDEX) + L"/" + module + L".json.gz";
    std::vector<unsigned char> gz, js;
    printf("  downloading index %ls ...\n", module);
    if (!HttpGet(url, gz)) return false;
    if (!GUnzip(gz, js)) return false;
    JsonPtr root = JsonParse((const char*)js.data(), js.size());
    if (!root || !root->isObject()) { fprintf(stderr, "  [idx] parse failed\n"); return false; }
    for (auto& kv : root->obj) {
        JsonPtr e = kv.second; if (!e || !e->isObject()) continue;
        JsonPtr fi = e->get("fileInfo"); if (!fi || !fi->isObject()) continue;
        JsonPtr mt = fi->get("machineType"), tsv = fi->get("timestamp"), vsv = fi->get("virtualSize"), ver = fi->get("version");
        if (!mt || !tsv || !vsv || !ver || !ver->isString()) continue;
        if ((unsigned)mt->num != machine) continue;
        ModVer mv;
        if (!ParseVersion(ver->str, mv.build, mv.rev)) continue;
        mv.timestamp = (unsigned)tsv->num; mv.virtualSize = (unsigned)vsv->num; mv.version = ver->str;
        auto it = out.find(mv.build);
        if (it == out.end() || mv.rev > it->second.rev) out[mv.build] = mv;
    }
    printf("  index %ls: %u builds (machine %04X)\n", module, (unsigned)out.size(), machine);
    return true;
}

// Identity source alternative to Winbindex: System Informer's kphdyn.xml
// (repo winsiderss/si-dyndata, MIT).  Each <data> row carries the exact PE
// identity (timestamp+size, the symbol-server key) for BOTH amd64 and arm64
// and for interim builds Winbindex lacks (e.g. 20348, 26040).  We borrow only
// build identities here; the offset values are still read from the PDBs by our
// own DIA pass (ExtractNtos), never from kphdyn's SI-specific <fields>.
static bool GetAttr(const std::string& tag, const char* name, std::string& val)
{
    std::string key = std::string(name) + "=\"";
    size_t k = tag.find(key); if (k == std::string::npos) return false;
    size_t s = k + key.size(); size_t e = tag.find('"', s); if (e == std::string::npos) return false;
    val = tag.substr(s, e - s); return true;
}

static bool LoadIdentitiesXml(const std::wstring& xmlPath, const char* kphArch, std::map<unsigned, ModVer>& out)
{
    FILE* f = _wfopen(xmlPath.c_str(), L"rb");
    if (!f) { fprintf(stderr, "  [idx] cannot open %ls\n", xmlPath.c_str()); return false; }
    std::string s; char b[8192]; size_t n;
    while ((n = fread(b, 1, sizeof(b), f)) > 0) s.append(b, n);
    fclose(f);

    size_t p = 0, rows = 0;
    while ((p = s.find("<data", p)) != std::string::npos) {
        size_t e = s.find('>', p); if (e == std::string::npos) break;
        std::string tag = s.substr(p, e - p); p = e + 1;
        std::string a, file, ver, ts, vs;
        if (!GetAttr(tag, "arch", a) || a != kphArch) continue;
        if (!GetAttr(tag, "file", file) || file != "ntoskrnl.exe") continue;
        if (!GetAttr(tag, "version", ver) || !GetAttr(tag, "timestamp", ts) || !GetAttr(tag, "size", vs)) continue;
        ModVer mv;
        if (!ParseVersion(ver, mv.build, mv.rev)) continue;
        mv.timestamp = (unsigned)strtoul(ts.c_str(), NULL, 16);
        mv.virtualSize = (unsigned)strtoul(vs.c_str(), NULL, 16);
        mv.version = ver;
        rows++;
        auto it = out.find(mv.build);
        if (it == out.end() || mv.rev > it->second.rev) out[mv.build] = mv;
    }
    printf("  identities %s: %u builds (from %u matching rows)\n", kphArch, (unsigned)out.size(), (unsigned)rows);
    return !out.empty();
}

static Offsets ExtractNtos(const std::wstring& pdb, bool amd64)
{
    Offsets o; DiaPdb d;
    if (!d.Open(pdb)) return o;
    o.imp = d.MemberOffset(L"_ETHREAD", L"ClientSecurity");
    o.rsc = d.MemberOffset(L"_TOKEN", L"RestrictedSidCount");
    o.rs = d.MemberOffset(L"_TOKEN", L"RestrictedSids");
    o.ug = d.MemberOffset(L"_TOKEN", L"UserAndGroups");
    o.ugc = d.MemberOffset(L"_TOKEN", L"UserAndGroupCount");
    o.flags2 = d.MemberOffset(L"_EPROCESS", L"Flags2|PrimaryTokenFrozen");
    o.sig = d.MemberOffset(L"_EPROCESS", L"SignatureLevel");
    o.mitig = d.MemberOffset(L"_EPROCESS", L"MitigationFlags|MitigationFlagsValues");
    o.trap = amd64 ? d.MemberOffset(L"_KTHREAD", L"TrapFrame") : -1;
    o.ok = (o.imp >= 0 && o.rsc >= 0 && o.rs >= 0 && o.ug >= 0 && o.sig >= 0 && o.mitig >= 0);
    return o;
}

// -------- incremental manifest (build identity -> offsets) -----------------

static std::wstring ManifestPath(const std::wstring& cache, const char* arch) { return cache + L"\\manifest_" + Widen(arch) + L".tsv"; }

#define MANIFEST_MAGIC "#dyndata-manifest 2"

static void LoadManifest(const std::wstring& path, std::map<unsigned, std::pair<ModVer, Offsets>>& m)
{
    FILE* f = _wfopen(path.c_str(), L"r"); if (!f) return;
    char line[512];
    if (!fgets(line, sizeof(line), f) || strncmp(line, MANIFEST_MAGIC, strlen(MANIFEST_MAGIC)) != 0) {
        fclose(f); return;   // missing/old format -> ignore, re-sample
    }
    while (fgets(line, sizeof(line), f)) {
        ModVer v; Offsets o; unsigned build;
        if (sscanf_s(line, "%u %u %u %ld %ld %ld %ld %ld %ld %ld %ld %ld",
            &build, &v.timestamp, &v.virtualSize,
            &o.imp, &o.rsc, &o.rs, &o.ug, &o.ugc, &o.flags2, &o.sig, &o.mitig, &o.trap) == 12) {
            v.build = build; o.ok = true; m[build] = { v, o };
        }
    }
    fclose(f);
}
static void SaveManifest(const std::wstring& path, const std::map<unsigned, std::pair<ModVer, Offsets>>& m)
{
    FILE* f = _wfopen(path.c_str(), L"w"); if (!f) return;
    fputs(MANIFEST_MAGIC "\n", f);
    for (auto& kv : m) {
        const ModVer& v = kv.second.first; const Offsets& o = kv.second.second;
        fprintf(f, "%u %u %u %ld %ld %ld %ld %ld %ld %ld %ld %ld\n",
            kv.first, v.timestamp, v.virtualSize,
            o.imp, o.rsc, o.rs, o.ug, o.ugc, o.flags2, o.sig, o.mitig, o.trap);
    }
    fclose(f);
}

// Build a build->Offsets map for one architecture (cached incrementally).
// Identity source is kphdyn.xml when identitiesXml is set, else Winbindex.
// `ranges` are the base entries' [min,max] for this arch: we fetch only one
// representative (lowest build in each range) so even a 1000+ entry identity
// list costs just a handful of downloads - the patcher only uses the lowest
// sampled build per entry anyway.
static void SampleArch(const std::wstring& cache, const char* archName, unsigned machine,
                       bool amd64, unsigned minBuild, unsigned onlyBuild,
                       const std::wstring& identitiesXml, const char* kphArch,
                       const std::vector<std::pair<unsigned, unsigned>>& ranges,
                       std::map<unsigned, Offsets>& out)
{
    std::map<unsigned, ModVer> idx;
    bool loaded = identitiesXml.empty()
        ? LoadIndex(L"ntoskrnl.exe", machine, idx)
        : LoadIdentitiesXml(identitiesXml, kphArch, idx);
    if (!loaded) return;

    std::set<unsigned> needed;
    if (onlyBuild) { if (idx.count(onlyBuild)) needed.insert(onlyBuild); }
    else if (!ranges.empty()) {
        for (auto& r : ranges)
            for (auto& kv : idx)               // ascending: first hit is the lowest in range
                if (kv.first >= minBuild && kv.first >= r.first && kv.first <= r.second) { needed.insert(kv.first); break; }
    }
    else for (auto& kv : idx) if (kv.first >= minBuild) needed.insert(kv.first);

    std::wstring manPath = ManifestPath(cache, archName);
    std::map<unsigned, std::pair<ModVer, Offsets>> manifest;
    LoadManifest(manPath, manifest);

    unsigned fetched = 0, reused = 0;
    for (unsigned build : needed) {
        ModVer& nv = idx[build];
        auto mit = manifest.find(build);
        if (mit != manifest.end() && mit->second.first.timestamp == nv.timestamp &&
            mit->second.first.virtualSize == nv.virtualSize) {
            out[build] = mit->second.second; reused++; continue;
        }
        printf("[%s] sampling build %u (%s)\n", archName, build, nv.version.c_str());
        std::wstring pdb = FetchPdb(cache, L"ntoskrnl.exe", nv.timestamp, nv.virtualSize);
        if (pdb.empty()) continue;
        Offsets o = ExtractNtos(pdb, amd64);
        if (!o.ok) { fprintf(stderr, "  [warn] core offsets missing for build %u\n", build); continue; }
        out[build] = o; manifest[build] = { nv, o }; fetched++;
        if ((fetched % 10) == 0) SaveManifest(manPath, manifest);
    }
    SaveManifest(manPath, manifest);
    printf("[%s] sampled %u builds (%u fetched, %u reused)\n", archName, (unsigned)out.size(), fetched, reused);
}

// ---------------------------------------------------------------------------
// base.inc parsing + surgical patching
// ---------------------------------------------------------------------------

enum Arch { A_NONE, A_ARM64, A_AMD64, A_I386 };

static unsigned ResolveBuild(std::string t)
{
    // trim
    size_t a = t.find_first_not_of(" \t"); size_t b = t.find_last_not_of(" \t;");
    if (a == std::string::npos) return 0;
    t = t.substr(a, b - a + 1);
    if (t == "-1") return NO_MAX;
    if (!t.empty() && (isdigit((unsigned char)t[0]))) return (unsigned)strtoul(t.c_str(), NULL, 0);
    static const std::map<std::string, unsigned> sym = {
        {"WIN11_LATEST",29704},{"SVR2025",26040},{"WIN11_FIRST",22000},{"SVR2022",20348},
        {"WIN10_LATEST",19045},{"WIN10_FIRST",10240},{"WIN8_1",9600},{"WIN8",9200},
        {"WIN7SP1",7601},{"WIN7",7600},{"WINVISTA",6002},{"WINXP",2600} };
    auto it = sym.find(t); return it == sym.end() ? 0 : it->second;
}

// field token (e.g. "SignatureLevel_offset") -> extracted value, or -2 if the
// field must never be auto-updated (Clipboard/ServiceTable/unknown).
static long FieldValue(const std::string& field, const Offsets& o)
{
    if (field == "ImpersonationData_offset") return o.imp;
    if (field == "RestrictedSidCount_offset") return o.rsc;
    if (field == "RestrictedSids_offset") return o.rs;
    if (field == "UserAndGroups_offset") return o.ug;
    if (field == "UserAndGroupCount_offset") return o.ugc;
    if (field == "Flags2_offset") return o.flags2;
    if (field == "SignatureLevel_offset") return o.sig;
    if (field == "MitigationFlags_offset") return o.mitig;
    if (field == "TrapFrame_offset") return o.trap;
    return -2;
}

struct Field { size_t line; std::string name; long baseVal; };
struct Entry { Arch arch; unsigned minB = 0, maxB = 0; std::vector<Field> fields; };

static bool GetAssign(const std::string& s, const char* key, std::string& val)
{
    size_t k = s.find(key); if (k == std::string::npos) return false;
    size_t eq = s.find('=', k); if (eq == std::string::npos) return false;
    size_t sc = s.find(';', eq); if (sc == std::string::npos) return false;
    val = s.substr(eq + 1, sc - eq - 1);
    return true;
}

// parse "Data-><name>_offset = <val>;" -> name incl "_offset", numeric val (-1 ok)
static bool ParseOffsetLine(const std::string& s, std::string& name, long& val)
{
    size_t d = s.find("Data->"); if (d == std::string::npos) return false;
    size_t off = s.find("_offset", d); if (off == std::string::npos) return false;
    size_t eq = s.find('=', off); if (eq == std::string::npos) return false;
    size_t sc = s.find(';', eq); if (sc == std::string::npos) return false;
    name = s.substr(d + 6, (off + 7) - (d + 6));   // "Xxx_offset"
    std::string v = s.substr(eq + 1, sc - eq - 1);
    size_t a = v.find_first_not_of(" \t");
    if (a == std::string::npos) return false;
    v = v.substr(a);
    if (v.rfind("0x", 0) == 0 || v.rfind("0X", 0) == 0) val = (long)strtol(v.c_str(), NULL, 16);
    else val = (long)strtol(v.c_str(), NULL, 10);
    return true;
}

static void Usage()
{
    printf(
      "DynData - incrementally update the Sandboxie dynamic-offset table from PDBs\n\n"
      "  DynData.exe [options]\n"
      "    --base <file>     baseline table (default dyndata_base.inc)\n"
      "    --out <file>      updated table (default dyndata_offsets.inc)\n"
      "    --cache <dir>     PDB/manifest cache (default .\\dyndata_cache)\n"
      "    --arch <a>        x64 | arm64 | all (default all)\n"
      "    --min-build <n>   lowest OS build to sample (default 10240)\n"
      "    --only-build <n>  sample a single build (smoke test)\n"
      "    --identities <f>  use a kphdyn.xml identity list instead of Winbindex\n"
      "                      (covers arm64 and interim builds Winbindex lacks)\n"
      "    --identities-latest   download kphdyn.xml from si-dyndata first\n");
}

int wmain(int argc, wchar_t** argv)
{
    std::wstring base = L"dyndata_base.inc", out = L"dyndata_offsets.inc", cache = L".\\dyndata_cache", arch = L"all";
    std::wstring identities, probe, dumpStruct; bool idLatest = false;
    unsigned minBuild = 10240, onlyBuild = 0;
    for (int i = 1; i < argc; i++) {
        std::wstring a = argv[i];
        auto next = [&](const wchar_t* d)->std::wstring { return (i + 1 < argc) ? argv[++i] : d; };
        if (a == L"--base") base = next(base.c_str());
        else if (a == L"--out") out = next(out.c_str());
        else if (a == L"--cache") cache = next(cache.c_str());
        else if (a == L"--arch") arch = next(L"all");
        else if (a == L"--min-build") minBuild = _wtoi(next(L"10240").c_str());
        else if (a == L"--only-build") onlyBuild = _wtoi(next(L"0").c_str());
        else if (a == L"--identities") identities = next(L"");
        else if (a == L"--identities-latest") idLatest = true;
        else if (a == L"--probe") probe = next(L"");
        else if (a == L"--dump") dumpStruct = next(L"");
        else { Usage(); return (a == L"--help" || a == L"-h") ? 0 : 1; }
    }

    // --probe <b1,b2,...>: dump raw offsets for specific builds (no base/patch),
    // to check whether a build range is homogeneous or needs a new boundary.
    if (!probe.empty()) {
        std::vector<unsigned> builds;
        for (size_t s = 0, e; s < probe.size(); s = e + 1) {
            e = probe.find(L',', s); if (e == std::wstring::npos) e = probe.size();
            unsigned b = _wtoi(probe.substr(s, e - s).c_str()); if (b) builds.push_back(b);
        }
        CreateDirectoryW(cache.c_str(), NULL);
        if (idLatest) { std::wstring d = cache + L"\\kphdyn.xml";
            printf("downloading kphdyn.xml (si-dyndata, MIT) ...\n");
            if (HttpGetToFile(KPHDYN_URL, d)) identities = d; }
        struct AInfo { const wchar_t* sel; const char* name; unsigned machine; bool amd64; const char* kph; };
        AInfo arches[2] = { { L"x64", "x64", MACHINE_AMD64, true, "amd64" },
                            { L"arm64", "arm64", MACHINE_ARM64, false, "arm64" } };
        auto hx = [](long v) { char b[16]; if (v < 0) return std::string("-1"); sprintf_s(b, "0x%lX", (unsigned long)v); return std::string(b); };
        for (auto& ai : arches) {
            if (arch != L"all" && arch != ai.sel) continue;
            std::map<unsigned, ModVer> idx;
            bool ok = identities.empty() ? LoadIndex(L"ntoskrnl.exe", ai.machine, idx)
                                         : LoadIdentitiesXml(identities, ai.kph, idx);
            if (!ok) continue;
            printf("=== %s probe ===\n", ai.name);
            for (unsigned b : builds) {
                auto it = idx.find(b);
                if (it == idx.end()) { printf("  %-8u (not in identity list)\n", b); continue; }
                std::wstring pdb = FetchPdb(cache, L"ntoskrnl.exe", it->second.timestamp, it->second.virtualSize);
                if (pdb.empty()) { printf("  %-8u (fetch failed)\n", b); continue; }
                if (!dumpStruct.empty()) {
                    DiaPdb d;
                    if (!d.Open(pdb)) { printf("  %-8u (pdb open failed)\n", b); continue; }
                    auto mem = d.Members(dumpStruct.c_str());
                    printf("  --- %s build %u : %ls (%u members) ---\n", ai.name, b, dumpStruct.c_str(), (unsigned)mem.size());
                    for (auto& m : mem) printf("    0x%04lX  %ls\n", (unsigned long)m.first, m.second.c_str());
                    continue;
                }
                Offsets o = ExtractNtos(pdb, ai.amd64);
                printf("  %-8u imp=%-6s sig=%-6s mitig=%-6s flags2=%-6s rsc=%-5s rs=%-6s ug=%-6s ugc=%-5s trap=%-6s%s\n",
                    b, hx(o.imp).c_str(), hx(o.sig).c_str(), hx(o.mitig).c_str(), hx(o.flags2).c_str(),
                    hx(o.rsc).c_str(), hx(o.rs).c_str(), hx(o.ug).c_str(), hx(o.ugc).c_str(), hx(o.trap).c_str(),
                    o.ok ? "" : "  (incomplete)");
            }
        }
        return 0;
    }

    // read base.inc into lines (preserve exactly)
    FILE* bf = _wfopen(base.c_str(), L"rb");
    if (!bf) { fprintf(stderr, "cannot open base %ls\n", base.c_str()); return 1; }
    std::string all; char buf[8192]; size_t n;
    while ((n = fread(buf, 1, sizeof(buf), bf)) > 0) all.append(buf, n);
    fclose(bf);
    bool crlf = all.find("\r\n") != std::string::npos;
    std::vector<std::string> lines; { size_t p = 0; while (p <= all.size()) {
        size_t e = all.find('\n', p);
        if (e == std::string::npos) { lines.push_back(all.substr(p)); break; }
        std::string ln = all.substr(p, e - p);
        if (!ln.empty() && ln.back() == '\r') ln.pop_back();
        lines.push_back(ln); p = e + 1;
    } }

    // parse entries
    std::vector<Entry> entries; Arch cur = A_NONE; Entry* ent = nullptr;
    for (size_t i = 0; i < lines.size(); i++) {
        const std::string& s = lines[i];
        if (s.find("IMAGE_FILE_MACHINE_ARM64") != std::string::npos) cur = A_ARM64;
        else if (s.find("IMAGE_FILE_MACHINE_AMD64") != std::string::npos) cur = A_AMD64;
        else if (s.find("IMAGE_FILE_MACHINE_I386") != std::string::npos) cur = A_I386;
        std::string v;
        if (GetAssign(s, "OsBuild_max", v)) { entries.push_back(Entry{ cur }); ent = &entries.back(); ent->maxB = ResolveBuild(v); continue; }
        if (!ent) continue;
        if (GetAssign(s, "OsBuild_min", v)) { ent->minB = ResolveBuild(v); continue; }
        std::string name; long bv;
        if (ParseOffsetLine(s, name, bv)) ent->fields.push_back(Field{ i, name, bv });
    }

    // base entry [min,max] ranges per arch (drive the needed-builds filter)
    std::vector<std::pair<unsigned, unsigned>> amdRanges, armRanges;
    for (auto& e : entries) {
        if (e.arch == A_AMD64) amdRanges.push_back({ e.minB, e.maxB });
        else if (e.arch == A_ARM64) armRanges.push_back({ e.minB, e.maxB });
    }

    CreateDirectoryW(cache.c_str(), NULL);

    // optional: pull the latest kphdyn.xml identity list (si-dyndata, MIT)
    if (idLatest) {
        std::wstring dst = cache + L"\\kphdyn.xml";
        printf("downloading kphdyn.xml (winsiderss/si-dyndata, MIT) ...\n");
        if (HttpGetToFile(KPHDYN_URL, dst)) identities = dst;
        else fprintf(stderr, "  [idx] kphdyn.xml download failed; falling back to Winbindex\n");
    }
    if (!identities.empty()) printf("identity source: %ls\n", identities.c_str());

    // sample offsets per arch
    std::map<unsigned, Offsets> amd, arm;
    bool doX64 = (arch == L"all" || arch == L"x64"), doArm = (arch == L"all" || arch == L"arm64");
    if (doX64) { printf("=== x64 (AMD64) ===\n"); SampleArch(cache, "x64", MACHINE_AMD64, true, minBuild, onlyBuild, identities, "amd64", amdRanges, amd); }
    if (doArm) {
        printf("=== arm64 ===\n"); SampleArch(cache, "arm64", MACHINE_ARM64, false, minBuild, onlyBuild, identities, "arm64", armRanges, arm);
        if (arm.empty() && identities.empty())
            printf("[arm64] note: Winbindex indexes no arm64 ntoskrnl.exe (its index is x64-only).\n"
                   "        Pass --identities-latest (si-dyndata kphdyn.xml) to sample arm64\n"
                   "        and the interim builds Winbindex also lacks.\n");
    }

    // patch: for each entry pick the lowest sampled build within [min,max]
    unsigned changed = 0, entriesTouched = 0;
    for (Entry& e : entries) {
        std::map<unsigned, Offsets>* m = (e.arch == A_AMD64) ? &amd : (e.arch == A_ARM64) ? &arm : nullptr;
        if (!m || m->empty()) continue;
        const Offsets* rep = nullptr; unsigned repBuild = 0;
        for (auto& kv : *m) {
            if (kv.first >= e.minB && kv.first <= e.maxB) { rep = &kv.second; repBuild = kv.first; break; }
        }
        if (!rep) continue;
        bool touched = false;
        for (Field& f : e.fields) {
            if (f.baseVal < 0 || f.baseVal == 0) continue;           // keep -1 (dynamic) / 0 (disabled)
            long nv = FieldValue(f.name, *rep);
            if (nv == -2 || nv < 0) continue;                        // never auto-update (clipboard/servicetable) or unresolved
            if (nv == f.baseVal) continue;                           // unchanged
            std::string& ln = lines[f.line];
            size_t eq = ln.find('='), sc = ln.find(';', eq);
            char nvs[24]; sprintf_s(nvs, "0x%X", (unsigned)nv);
            printf("  [%s %u..%u b%u] %s: 0x%lX -> %s\n",
                e.arch == A_AMD64 ? "x64" : "arm64", e.minB, e.maxB, repBuild,
                f.name.c_str(), (unsigned long)f.baseVal, nvs);
            ln = ln.substr(0, eq + 1) + " " + nvs + ln.substr(sc);
            changed++; touched = true;
        }
        if (touched) entriesTouched++;
    }

    // write out, preserving original EOL style
    FILE* of = _wfopen(out.c_str(), L"wb");
    if (!of) { fprintf(stderr, "cannot write %ls\n", out.c_str()); return 1; }
    for (size_t i = 0; i < lines.size(); i++) {
        fwrite(lines[i].data(), 1, lines[i].size(), of);
        if (i + 1 < lines.size()) fputs(crlf ? "\r\n" : "\n", of);
    }
    fclose(of);

    printf("\nwrote %ls : %u offset value(s) changed across %u entr%s\n",
        out.c_str(), changed, entriesTouched, entriesTouched == 1 ? "y" : "ies");
    if (!changed) printf("(base already matches sampled PDBs - diff is empty)\n");
    return 0;
}
