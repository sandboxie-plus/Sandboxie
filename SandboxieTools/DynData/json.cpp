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

#include "json.h"
#include <stdlib.h>

namespace {

struct Parser {
    const char* p;
    const char* end;
    bool failed = false;

    void skipws() {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r'))
            ++p;
    }

    bool eof() { return p >= end; }

    void fail() { failed = true; }

    void encodeUtf8(unsigned cp, std::string& out) {
        if (cp <= 0x7f) out.push_back((char)cp);
        else if (cp <= 0x7ff) {
            out.push_back((char)(0xc0 | (cp >> 6)));
            out.push_back((char)(0x80 | (cp & 0x3f)));
        }
        else {
            out.push_back((char)(0xe0 | (cp >> 12)));
            out.push_back((char)(0x80 | ((cp >> 6) & 0x3f)));
            out.push_back((char)(0x80 | (cp & 0x3f)));
        }
    }

    unsigned hex4() {
        unsigned v = 0;
        for (int i = 0; i < 4 && p < end; i++) {
            char c = *p++;
            v <<= 4;
            if (c >= '0' && c <= '9') v |= (c - '0');
            else if (c >= 'a' && c <= 'f') v |= (c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= (c - 'A' + 10);
            else { fail(); return 0; }
        }
        return v;
    }

    std::string parseString() {
        std::string out;
        if (eof() || *p != '"') { fail(); return out; }
        ++p;
        while (p < end) {
            char c = *p++;
            if (c == '"') return out;
            if (c == '\\') {
                if (eof()) { fail(); return out; }
                char e = *p++;
                switch (e) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    unsigned cp = hex4();
                    if (cp >= 0xd800 && cp <= 0xdbff && p + 2 <= end &&
                        p[0] == '\\' && p[1] == 'u') {
                        p += 2;
                        unsigned lo = hex4();
                        cp = 0x10000 + ((cp - 0xd800) << 10) + (lo - 0xdc00);
                        // encode as 4-byte UTF-8
                        out.push_back((char)(0xf0 | (cp >> 18)));
                        out.push_back((char)(0x80 | ((cp >> 12) & 0x3f)));
                        out.push_back((char)(0x80 | ((cp >> 6) & 0x3f)));
                        out.push_back((char)(0x80 | (cp & 0x3f)));
                    }
                    else {
                        encodeUtf8(cp, out);
                    }
                    break;
                }
                default: fail(); return out;
                }
            }
            else {
                out.push_back(c);
            }
        }
        fail();
        return out;
    }

    JsonPtr parseValue() {
        skipws();
        if (eof()) { fail(); return nullptr; }
        char c = *p;
        if (c == '{') return parseObject();
        if (c == '[') return parseArray();
        if (c == '"') {
            auto v = std::make_shared<JsonValue>();
            v->type = JsonValue::String;
            v->str = parseString();
            return v;
        }
        if (c == 't' || c == 'f') {
            auto v = std::make_shared<JsonValue>();
            v->type = JsonValue::Bool;
            if (end - p >= 4 && strncmp(p, "true", 4) == 0) { v->b = true; p += 4; }
            else if (end - p >= 5 && strncmp(p, "false", 5) == 0) { v->b = false; p += 5; }
            else fail();
            return v;
        }
        if (c == 'n') {
            auto v = std::make_shared<JsonValue>();
            v->type = JsonValue::Null;
            if (end - p >= 4 && strncmp(p, "null", 4) == 0) p += 4; else fail();
            return v;
        }
        // number
        const char* s = p;
        if (c == '-') ++p;
        while (p < end && ((*p >= '0' && *p <= '9') || *p == '+' || *p == '-' ||
               *p == '.' || *p == 'e' || *p == 'E')) ++p;
        if (p == s) { fail(); return nullptr; }
        auto v = std::make_shared<JsonValue>();
        v->type = JsonValue::Number;
        v->str.assign(s, p - s);
        v->num = strtod(v->str.c_str(), nullptr);
        return v;
    }

    JsonPtr parseObject() {
        auto v = std::make_shared<JsonValue>();
        v->type = JsonValue::Object;
        ++p; // {
        skipws();
        if (!eof() && *p == '}') { ++p; return v; }
        for (;;) {
            skipws();
            std::string key = parseString();
            if (failed) return nullptr;
            skipws();
            if (eof() || *p != ':') { fail(); return nullptr; }
            ++p;
            JsonPtr val = parseValue();
            if (failed) return nullptr;
            v->obj[key] = val;
            skipws();
            if (eof()) { fail(); return nullptr; }
            if (*p == ',') { ++p; continue; }
            if (*p == '}') { ++p; return v; }
            fail(); return nullptr;
        }
    }

    JsonPtr parseArray() {
        auto v = std::make_shared<JsonValue>();
        v->type = JsonValue::Array;
        ++p; // [
        skipws();
        if (!eof() && *p == ']') { ++p; return v; }
        for (;;) {
            JsonPtr val = parseValue();
            if (failed) return nullptr;
            v->arr.push_back(val);
            skipws();
            if (eof()) { fail(); return nullptr; }
            if (*p == ',') { ++p; continue; }
            if (*p == ']') { ++p; return v; }
            fail(); return nullptr;
        }
    }
};

} // namespace

JsonPtr JsonParse(const char* data, size_t len)
{
    Parser ps;
    ps.p = data;
    ps.end = data + len;
    ps.skipws();
    JsonPtr root = ps.parseValue();
    if (ps.failed) return nullptr;
    return root;
}
