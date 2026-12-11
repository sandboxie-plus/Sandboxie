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

#ifndef DYNDATA_JSON_H
#define DYNDATA_JSON_H

#include <string>
#include <vector>
#include <map>
#include <memory>

//
// Minimal JSON DOM, just enough to walk the Winbindex index.
//

struct JsonValue;
typedef std::shared_ptr<JsonValue> JsonPtr;

struct JsonValue {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    bool               b = false;
    double             num = 0;
    std::string        str;   // also holds the raw number text
    std::vector<JsonPtr> arr;
    std::map<std::string, JsonPtr> obj;

    bool isObject() const { return type == Object; }
    bool isString() const { return type == String; }
    bool isNumber() const { return type == Number; }

    // object member access; returns null-value ptr if missing
    JsonPtr get(const std::string& key) const {
        auto it = obj.find(key);
        return it == obj.end() ? nullptr : it->second;
    }
};

// Parse a UTF-8 JSON document.  Returns nullptr on error.
JsonPtr JsonParse(const char* data, size_t len);

#endif
