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

#ifndef DYNDATA_PDB_H
#define DYNDATA_PDB_H

#include <string>
#include <vector>
#include <utility>

struct IDiaDataSource;
struct IDiaSession;
struct IDiaSymbol;

class DiaPdb {
public:
    DiaPdb() {}
    ~DiaPdb();

    bool Open(const std::wstring& pdbPath);   // loadDataFromPdb + openSession
    void Close();

    // Byte offset of structName.memberName (bitfields report their storage
    // unit's byte offset).  memberName may be a '|'-separated list of
    // alternatives; the first that resolves wins.  Returns -1 if none found.
    long MemberOffset(const wchar_t* structName, const wchar_t* memberNames);

    // All direct data members of structName as {byteOffset, name}, sorted by
    // offset.  Empty if the UDT is not found.
    std::vector<std::pair<long, std::wstring>> Members(const wchar_t* structName);

private:
    IDiaDataSource* m_source = nullptr;
    IDiaSession*    m_session = nullptr;
    IDiaSymbol*     m_global = nullptr;
    bool            m_comInit = false;

    IDiaSymbol* FindUdt(const wchar_t* name);
    long FindMember(IDiaSymbol* udt, const wchar_t* member); // -1 if missing
};

#endif
