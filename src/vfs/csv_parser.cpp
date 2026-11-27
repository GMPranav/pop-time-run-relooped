// CSV parsing for the scripts (CSVParser_ParseToLuaTable and the string variant): a file or a string becomes a Lua table of rows.

#include "csv_parser.h"
#include "vfs.h"
#include "lua_include.h"
#include <string>
#include <vector>
#include <sstream>
#include <iostream>

int CSVParser_ParseString(lua_State* L, const char* content, size_t len, const char* sep, const char* endline, const char* quote) {
    std::string s_sep = (sep && *sep) ? sep : ",;\t";
    char q_char = (quote && *quote) ? *quote : 0;

    lua_newtable(L); // Outer result table: res
    int row_idx = 1;

    std::string data(content, len);
    std::istringstream stream(data);
    std::string line;
    bool is_first_row = true;

    while (std::getline(stream, line)) {
        // Strip trailing \r
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) continue;

        // Strip UTF-8 BOM if present on first line
        if (is_first_row && line.size() >= 3) {
            if ((unsigned char)line[0] == 0xEF && (unsigned char)line[1] == 0xBB && (unsigned char)line[2] == 0xBF) {
                line.erase(0, 3);
            }
        }
        is_first_row = false;

        lua_newtable(L); // Inner row table
        int col_idx = 1;

        std::string cur;
        bool in_quote = false;

        for (size_t i = 0; i < line.size(); ++i) {
            char c = line[i];
            if (q_char && c == q_char) {
                in_quote = !in_quote;
            } else if (!in_quote && s_sep.find(c) != std::string::npos) {
                lua_pushlstring(L, cur.data(), cur.size());
                lua_rawseti(L, -2, col_idx++);
                cur.clear();
            } else {
                cur.push_back(c);
            }
        }
        lua_pushlstring(L, cur.data(), cur.size());
        lua_rawseti(L, -2, col_idx++);

        lua_rawseti(L, -2, row_idx++);
    }

    return 1;
}

int CSVParser_ParseFile(lua_State* L, const char* filepath, const char* sep, const char* endline, const char* quote) {
    std::string str;
    if (!VFS_ReadString(filepath, str)) {
        // Try with .csv appended
        std::string with_ext = std::string(filepath) + ".csv";
        if (!VFS_ReadString(with_ext, str)) {
            std::cerr << "[CSV] File not found: " << filepath << std::endl;
            lua_newtable(L);
            return 1;
        }
    }
    return CSVParser_ParseString(L, str.data(), str.size(), sep, endline, quote);
}

static int lua_CSVParser_ParseToLuaTable(lua_State* L) {
    const char* filename = nullptr;
    if (lua_istable(L, 1)) {
        lua_getfield(L, 1, "FilePath");
        if (lua_isstring(L, -1)) {
            filename = lua_tostring(L, -1);
        } else {
            lua_pop(L, 1);
            lua_getfield(L, 1, "File");
            if (lua_isstring(L, -1)) {
                filename = lua_tostring(L, -1);
            } else {
                lua_pop(L, 1);
                lua_rawgeti(L, 1, 1);
                if (lua_isstring(L, -1)) filename = lua_tostring(L, -1);
            }
        }
    } else if (lua_isstring(L, 1)) {
        filename = lua_tostring(L, 1);
    }

    if (!filename || !*filename) {
        lua_newtable(L);
        return 1;
    }

    const char* sep = lua_tostring(L, 2);
    const char* endline = lua_tostring(L, 3);
    const char* quote = lua_tostring(L, 4);

    return CSVParser_ParseFile(L, filename, sep, endline, quote);
}

static int lua_CSVParser_ParseStringToLuaTable(lua_State* L) {
    size_t len = 0;
    const char* str = lua_tolstring(L, 1, &len);
    if (!str) {
        lua_newtable(L);
        return 1;
    }
    const char* sep = lua_tostring(L, 2);
    const char* endline = lua_tostring(L, 3);
    const char* quote = lua_tostring(L, 4);

    return CSVParser_ParseString(L, str, len, sep, endline, quote);
}

void CSVParser_Register(lua_State* L) {
    lua_register(L, "CSVParser_ParseToLuaTable", lua_CSVParser_ParseToLuaTable);
    lua_register(L, "CSVParser_ParseStringToLuaTable", lua_CSVParser_ParseStringToLuaTable);
}
