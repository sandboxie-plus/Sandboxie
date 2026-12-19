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
#include <winhttp.h>
#include <stdio.h>
#include "net.h"
#include "puff.h"

#pragma comment(lib, "winhttp.lib")

//
// Minimal WinHTTP GET with redirect following.  sink() is called for each
// received chunk; it either appends to a vector or writes to a file.
//

typedef bool (*SinkFn)(void* ctx, const unsigned char* data, DWORD len);

static bool HttpGetSink(const std::wstring& url, SinkFn sink, void* ctx)
{
    URL_COMPONENTS uc;
    wchar_t host[256] = { 0 };
    wchar_t path[2048] = { 0 };
    memset(&uc, 0, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    uc.lpszHostName = host; uc.dwHostNameLength = _countof(host);
    uc.lpszUrlPath = path; uc.dwUrlPathLength = _countof(path);

    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) {
        fprintf(stderr, "  [net] bad url\n");
        return false;
    }

    bool ok = false;
    HINTERNET hSession = WinHttpOpen(L"SbieDynData/1.0",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET hConnect = NULL, hRequest = NULL;
    if (!hSession) goto done;

    {
        DWORD secs = 60000;
        WinHttpSetTimeouts(hSession, secs, secs, secs, secs);
    }

    hConnect = WinHttpConnect(hSession, host, uc.nPort, 0);
    if (!hConnect) goto done;

    hRequest = WinHttpOpenRequest(hConnect, L"GET", path, NULL,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
        (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0);
    if (!hRequest) goto done;

    if (!WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
        WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) goto done;
    if (!WinHttpReceiveResponse(hRequest, NULL)) goto done;

    {
        DWORD status = 0, slen = sizeof(status);
        WinHttpQueryHeaders(hRequest,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &status, &slen, WINHTTP_NO_HEADER_INDEX);
        if (status < 200 || status >= 300) {
            fprintf(stderr, "  [net] HTTP %lu\n", status);
            goto done;
        }
    }

    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(hRequest, &avail)) goto done;
        if (avail == 0) break;
        std::vector<unsigned char> buf(avail);
        DWORD read = 0;
        if (!WinHttpReadData(hRequest, buf.data(), avail, &read)) goto done;
        if (read == 0) break;
        if (!sink(ctx, buf.data(), read)) goto done;
    }
    ok = true;

done:
    if (hRequest) WinHttpCloseHandle(hRequest);
    if (hConnect) WinHttpCloseHandle(hConnect);
    if (hSession) WinHttpCloseHandle(hSession);
    return ok;
}

static bool SinkVector(void* ctx, const unsigned char* data, DWORD len)
{
    std::vector<unsigned char>* v = (std::vector<unsigned char>*)ctx;
    v->insert(v->end(), data, data + len);
    return true;
}

static bool SinkFile(void* ctx, const unsigned char* data, DWORD len)
{
    HANDLE h = (HANDLE)ctx;
    DWORD wrote = 0;
    return WriteFile(h, data, len, &wrote, NULL) && wrote == len;
}

bool HttpGet(const std::wstring& url, std::vector<unsigned char>& out)
{
    out.clear();
    return HttpGetSink(url, SinkVector, &out);
}

bool HttpGetToFile(const std::wstring& url, const std::wstring& path)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool ok = HttpGetSink(url, SinkFile, h);
    CloseHandle(h);
    if (!ok) DeleteFileW(path.c_str());
    return ok;
}

//
// gzip (RFC 1952) wrapper: skip the gzip header + optional extra fields, then
// raw-inflate the DEFLATE payload with puff().  Output size is unknown up
// front, so grow and retry.
//

bool GUnzip(const std::vector<unsigned char>& in, std::vector<unsigned char>& out)
{
    out.clear();
    if (in.size() < 18) return false;
    if (in[0] != 0x1f || in[1] != 0x8b || in[2] != 8) return false; // magic + deflate
    unsigned char flg = in[3];
    size_t pos = 10;
    if (flg & 0x04) { // FEXTRA
        if (pos + 2 > in.size()) return false;
        unsigned xlen = in[pos] | (in[pos + 1] << 8);
        pos += 2 + xlen;
    }
    if (flg & 0x08) { while (pos < in.size() && in[pos++]); } // FNAME
    if (flg & 0x10) { while (pos < in.size() && in[pos++]); } // FCOMMENT
    if (flg & 0x02) pos += 2;                                 // FHCRC
    if (pos >= in.size()) return false;

    // ISIZE (uncompressed size mod 2^32) is the last 4 bytes; use as a hint.
    unsigned long isize = in[in.size() - 4] | (in[in.size() - 3] << 8) |
        (in[in.size() - 2] << 16) | ((unsigned long)in[in.size() - 1] << 24);

    const unsigned char* src = in.data() + pos;
    unsigned long srcbudget = (unsigned long)(in.size() - pos);

    unsigned long cap = isize ? isize : (unsigned long)((in.size() - pos) * 6 + 4096);
    for (int tries = 0; tries < 8; tries++) {
        out.resize(cap);
        unsigned long destlen = cap;
        unsigned long srclen = srcbudget;
        int r = puff(out.data(), &destlen, src, &srclen);
        if (r == 0) { out.resize(destlen); return true; }
        if (r == 1) { cap = cap * 2 + 4096; continue; } // not enough output
        fprintf(stderr, "  [gzip] puff error %d\n", r);
        return false;
    }
    return false;
}
