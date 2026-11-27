#pragma once
#include <cstddef>

struct lua_State;

void CSVParser_Register(lua_State* L);
int CSVParser_ParseFile(lua_State* L, const char* filepath, const char* sep, const char* endline, const char* quote);
int CSVParser_ParseString(lua_State* L, const char* content, size_t len, const char* sep, const char* endline, const char* quote);
