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

#include <windows.h>
#include <stdio.h>
#include "pe.h"

typedef struct {
    DWORD   CvSignature;    // 'SDSR'
    GUID    Signature;
    DWORD   Age;
    char    PdbFileName[1];
} CV_INFO_PDB70;

// Map an RVA to a raw file offset using the section table.
static DWORD RvaToOffset(const BYTE* base, size_t size, IMAGE_NT_HEADERS* nt, DWORD rva)
{
    IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        DWORD start = sec[i].VirtualAddress;
        DWORD end = start + sec[i].SizeOfRawData;
        if (rva >= start && rva < end) {
            DWORD off = sec[i].PointerToRawData + (rva - start);
            return off < size ? off : 0;
        }
    }
    return 0;
}

static std::string FormatId(const GUID& g, DWORD age)
{
    char buf[64];
    // 32-hex GUID, uppercase, no dashes; then Age in uppercase hex (no padding)
    sprintf_s(buf, sizeof(buf),
        "%08X%04X%04X%02X%02X%02X%02X%02X%02X%02X%02X%X",
        g.Data1, g.Data2, g.Data3,
        g.Data4[0], g.Data4[1], g.Data4[2], g.Data4[3],
        g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7], age);
    return std::string(buf);
}

PdbRef PeGetPdbRef(const std::vector<unsigned char>& pe)
{
    PdbRef ref;
    const BYTE* base = pe.data();
    size_t size = pe.size();
    if (size < sizeof(IMAGE_DOS_HEADER)) return ref;

    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return ref;
    if ((size_t)dos->e_lfanew + sizeof(IMAGE_NT_HEADERS) > size) return ref;

    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return ref;

    DWORD debugRva = 0, debugSize = 0;
    WORD magic = nt->OptionalHeader.Magic;
    if (magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        IMAGE_NT_HEADERS64* nt64 = (IMAGE_NT_HEADERS64*)nt;
        IMAGE_DATA_DIRECTORY d = nt64->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
        debugRva = d.VirtualAddress; debugSize = d.Size;
    }
    else if (magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC) {
        IMAGE_NT_HEADERS32* nt32 = (IMAGE_NT_HEADERS32*)nt;
        IMAGE_DATA_DIRECTORY d = nt32->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
        debugRva = d.VirtualAddress; debugSize = d.Size;
    }
    else return ref;

    if (!debugRva || !debugSize) return ref;

    DWORD debugOff = RvaToOffset(base, size, nt, debugRva);
    if (!debugOff) return ref;

    int count = debugSize / sizeof(IMAGE_DEBUG_DIRECTORY);
    IMAGE_DEBUG_DIRECTORY* dbg = (IMAGE_DEBUG_DIRECTORY*)(base + debugOff);
    for (int i = 0; i < count; i++) {
        if (dbg[i].Type != IMAGE_DEBUG_TYPE_CODEVIEW) continue;
        DWORD cvOff = dbg[i].PointerToRawData;   // file offset of CV blob
        if (!cvOff && dbg[i].AddressOfRawData)
            cvOff = RvaToOffset(base, size, nt, dbg[i].AddressOfRawData);
        if (!cvOff || cvOff + sizeof(CV_INFO_PDB70) > size) continue;

        CV_INFO_PDB70* cv = (CV_INFO_PDB70*)(base + cvOff);
        if (cv->CvSignature != 0x53445352 /*'RSDS'*/) continue;

        // PdbFileName is a null-terminated ansi string; take basename only
        const char* name = cv->PdbFileName;
        size_t maxlen = size - (cvOff + offsetof(CV_INFO_PDB70, PdbFileName));
        size_t n = 0;
        while (n < maxlen && name[n]) n++;
        std::string full(name, n);
        size_t slash = full.find_last_of("\\/");
        ref.pdbName = (slash == std::string::npos) ? full : full.substr(slash + 1);
        ref.id = FormatId(cv->Signature, cv->Age);
        ref.valid = !ref.pdbName.empty();
        return ref;
    }
    return ref;
}
