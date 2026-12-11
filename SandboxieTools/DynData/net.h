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

#ifndef DYNDATA_NET_H
#define DYNDATA_NET_H

#include <string>
#include <vector>

// HTTPS GET into memory (follows redirects). Returns true on 2xx.
bool HttpGet(const std::wstring& url, std::vector<unsigned char>& out);

// HTTPS GET straight to a file (for large PDBs). Returns true on 2xx.
bool HttpGetToFile(const std::wstring& url, const std::wstring& path);

// gunzip a gzip (.gz) buffer using the bundled puff inflate.
bool GUnzip(const std::vector<unsigned char>& in, std::vector<unsigned char>& out);

#endif
