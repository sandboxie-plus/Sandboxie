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

#ifndef DYNDATA_PE_H
#define DYNDATA_PE_H

#include <string>
#include <vector>

struct PdbRef {
    std::string pdbName;    // e.g. "ntkrnlmp.pdb"
    std::string id;         // 32-hex GUID + hex Age, e.g. "ABCD...EF1"
    bool valid = false;
};

// Extract the CodeView (RSDS / PDB70) reference from a PE image in memory.
PdbRef PeGetPdbRef(const std::vector<unsigned char>& pe);

#endif
