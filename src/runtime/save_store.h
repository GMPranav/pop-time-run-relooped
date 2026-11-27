#pragma once

struct lua_State;

// Persistent storage behind the Spark2 LuaSave_* API (see spark2_bridge.cpp).
//
// The Lua side keeps the whole save database as one table and serialises it to a single Lua
// source file; this module only provides the file access (atomic write, corrupt-file
// quarantine).  With saving disabled (--no-save) the database lives in memory only and the
// bridge falls back to development defaults.
void SaveStore_Configure(const char* path, bool enabled);
void SaveStore_Register(lua_State* L);
// Writes any pending changes immediately (call before shutdown).
void SaveStore_Flush(lua_State* L);
