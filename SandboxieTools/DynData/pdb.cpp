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
#include <algorithm>
#include <dia2.h>
#include "pdb.h"

#pragma comment(lib, "diaguids.lib")

typedef HRESULT(WINAPI* DllGetClassObjectFn)(REFCLSID, REFIID, void**);

// Create an IDiaDataSource: try the registered COM server first, then load
// msdia140.dll directly and activate it without registration.
static IDiaDataSource* CreateDiaSource()
{
    IDiaDataSource* src = nullptr;
    HRESULT hr = CoCreateInstance(__uuidof(DiaSource), NULL, CLSCTX_INPROC_SERVER,
        __uuidof(IDiaDataSource), (void**)&src);
    if (SUCCEEDED(hr) && src) return src;

    HMODULE h = LoadLibraryW(L"msdia140.dll");
    if (!h) return nullptr;
    DllGetClassObjectFn getObj = (DllGetClassObjectFn)GetProcAddress(h, "DllGetClassObject");
    if (!getObj) return nullptr;
    IClassFactory* cf = nullptr;
    hr = getObj(__uuidof(DiaSource), IID_IClassFactory, (void**)&cf);
    if (FAILED(hr) || !cf) return nullptr;
    hr = cf->CreateInstance(NULL, __uuidof(IDiaDataSource), (void**)&src);
    cf->Release();
    return SUCCEEDED(hr) ? src : nullptr;
}

static std::vector<std::wstring> Split(const wchar_t* s, wchar_t sep)
{
    std::vector<std::wstring> out;
    std::wstring cur;
    for (const wchar_t* p = s; ; ++p) {
        if (*p == sep || *p == 0) { if (!cur.empty()) out.push_back(cur); cur.clear(); if (!*p) break; }
        else cur.push_back(*p);
    }
    return out;
}

DiaPdb::~DiaPdb() { Close(); }

void DiaPdb::Close()
{
    if (m_global) { m_global->Release(); m_global = nullptr; }
    if (m_session) { m_session->Release(); m_session = nullptr; }
    if (m_source) { m_source->Release(); m_source = nullptr; }
    if (m_comInit) { CoUninitialize(); m_comInit = false; }
}

bool DiaPdb::Open(const std::wstring& pdbPath)
{
    Close();

    HRESULT hr = CoInitialize(NULL);
    m_comInit = SUCCEEDED(hr);

    m_source = CreateDiaSource();
    if (!m_source) {
        fprintf(stderr, "  [dia] cannot create DIA source - is msdia140.dll available?\n");
        return false;
    }

    hr = m_source->loadDataFromPdb(pdbPath.c_str());
    if (FAILED(hr)) { fprintf(stderr, "  [dia] loadDataFromPdb failed 0x%08lX\n", hr); return false; }

    hr = m_source->openSession(&m_session);
    if (FAILED(hr) || !m_session) { fprintf(stderr, "  [dia] openSession failed\n"); return false; }

    hr = m_session->get_globalScope(&m_global);
    if (FAILED(hr) || !m_global) { fprintf(stderr, "  [dia] get_globalScope failed\n"); return false; }

    return true;
}

IDiaSymbol* DiaPdb::FindUdt(const wchar_t* name)
{
    if (!m_global) return nullptr;
    IDiaEnumSymbols* en = nullptr;
    if (FAILED(m_global->findChildren(SymTagUDT, name, nsfCaseSensitive, &en)) || !en)
        return nullptr;
    IDiaSymbol* sym = nullptr;
    ULONG got = 0;
    // prefer a UDT that actually has members (skip forward decls)
    while (SUCCEEDED(en->Next(1, &sym, &got)) && got == 1) {
        IDiaEnumSymbols* kids = nullptr;
        LONG count = 0;
        if (SUCCEEDED(sym->findChildren(SymTagData, NULL, nsNone, &kids)) && kids) {
            kids->get_Count(&count);
            kids->Release();
        }
        if (count > 0) { en->Release(); return sym; }
        sym->Release(); sym = nullptr;
    }
    en->Release();
    return nullptr;
}

long DiaPdb::FindMember(IDiaSymbol* udt, const wchar_t* member)
{
    IDiaEnumSymbols* en = nullptr;
    if (FAILED(udt->findChildren(SymTagData, member, nsfCaseSensitive, &en)) || !en)
        return -1;
    IDiaSymbol* sym = nullptr;
    ULONG got = 0;
    long result = -1;
    if (SUCCEEDED(en->Next(1, &sym, &got)) && got == 1) {
        LONG off = 0;
        if (SUCCEEDED(sym->get_offset(&off)))
            result = (long)off;
        sym->Release();
    }
    en->Release();
    return result;
}

std::vector<std::pair<long, std::wstring>> DiaPdb::Members(const wchar_t* structName)
{
    std::vector<std::pair<long, std::wstring>> out;
    IDiaSymbol* udt = FindUdt(structName);
    if (!udt) return out;
    IDiaEnumSymbols* en = nullptr;
    if (SUCCEEDED(udt->findChildren(SymTagData, NULL, nsNone, &en)) && en) {
        IDiaSymbol* sym = nullptr; ULONG got = 0;
        while (SUCCEEDED(en->Next(1, &sym, &got)) && got == 1) {
            LONG off = 0; BSTR name = nullptr;
            if (SUCCEEDED(sym->get_offset(&off)) && SUCCEEDED(sym->get_name(&name)) && name) {
                out.push_back({ (long)off, std::wstring(name) });
                SysFreeString(name);
            }
            sym->Release(); sym = nullptr;
        }
        en->Release();
    }
    udt->Release();
    std::stable_sort(out.begin(), out.end(), [](const std::pair<long, std::wstring>& a, const std::pair<long, std::wstring>& b) { return a.first < b.first; });
    return out;
}

long DiaPdb::MemberOffset(const wchar_t* structName, const wchar_t* memberNames)
{
    IDiaSymbol* udt = FindUdt(structName);
    if (!udt) return -1;
    long result = -1;
    for (const auto& m : Split(memberNames, L'|')) {
        result = FindMember(udt, m.c_str());
        if (result >= 0) break;
    }
    udt->Release();
    return result;
}
