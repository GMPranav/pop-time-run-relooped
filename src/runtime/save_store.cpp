// The save file: the scripts' save table is read from and written to a profile file through __Save_Read / __Save_Write.  A write goes to a temporary file
// first, then replaces the profile and keeps the last one as .bak; an unreadable profile is renamed to .corrupt instead of being overwritten.

#include "save_store.h"
#include "lua_include.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
void LuaHost_TimedRegister(struct lua_State* L, const char* name, int (*fn)(struct lua_State*));
#undef lua_register
#define lua_register(L, n, f) LuaHost_TimedRegister(L, n, f)

namespace fs = std::filesystem;

static std::string s_path = "saves/profile.lua";
static bool s_enabled = true;

void SaveStore_Configure(const char* path, bool enabled) {
    if (path && *path) s_path = path;
    s_enabled = enabled;
}

// __Save_Enabled() -> boolean
static int l_enabled(lua_State* L) {
    lua_pushboolean(L, s_enabled ? 1 : 0);
    return 1;
}

// __Save_Read() -> string | nil
static int l_read(lua_State* L) {
    if (!s_enabled) { lua_pushnil(L); return 1; }
    std::ifstream f(s_path, std::ios::binary);
    if (!f.is_open()) { lua_pushnil(L); return 1; }
    std::stringstream ss;
    ss << f.rdbuf();
    std::string data = ss.str();
    lua_pushlstring(L, data.data(), data.size());
    return 1;
}

// __Save_Write(text) -> boolean.  Writes to a temporary file first, then replaces the profile,
// keeping the previous profile as <name>.bak.
static int l_write(lua_State* L) {
    if (!s_enabled) { lua_pushboolean(L, 0); return 1; }
    size_t len = 0;
    const char* data = luaL_checklstring(L, 1, &len);
    std::error_code ec;
    fs::path target(s_path);
    if (target.has_parent_path()) fs::create_directories(target.parent_path(), ec);
    fs::path tmp = target;
    tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f.is_open()) { lua_pushboolean(L, 0); return 1; }
        f.write(data, (std::streamsize)len);
        f.flush();
        if (!f) { lua_pushboolean(L, 0); return 1; }
    }
    if (fs::exists(target, ec)) {
        fs::path bak = target;
        bak += ".bak";
        fs::copy_file(target, bak, fs::copy_options::overwrite_existing, ec);
    }
    fs::rename(tmp, target, ec);
    if (ec) {
        // rename over an existing file can fail on some setups: fall back to remove + rename
        fs::remove(target, ec);
        fs::rename(tmp, target, ec);
    }
    lua_pushboolean(L, ec ? 0 : 1);
    return 1;
}

// __Save_Quarantine(): renames an unreadable profile to <name>.corrupt so it is not overwritten.
static int l_quarantine(lua_State* L) {
    (void)L;
    if (!s_enabled) return 0;
    std::error_code ec;
    fs::path target(s_path);
    if (fs::exists(target, ec)) {
        fs::path bad = target;
        bad += ".corrupt";
        fs::rename(target, bad, ec);
        std::cerr << "[SAVE] Profile could not be read; moved to " << bad.string() << std::endl;
    }
    return 0;
}

void SaveStore_Register(lua_State* L) {
    lua_register(L, "__Save_Enabled", l_enabled);
    lua_register(L, "__Save_Read", l_read);
    lua_register(L, "__Save_Write", l_write);
    lua_register(L, "__Save_Quarantine", l_quarantine);
}

void SaveStore_Flush(lua_State* L) {
    if (!L || !s_enabled) return;
    lua_getglobal(L, "__Save_Flush");
    if (lua_isfunction(L, -1)) {
        if (lua_pcall(L, 0, 0, 0) != 0) {
            std::cerr << "[SAVE] flush error: " << lua_tostring(L, -1) << std::endl;
            lua_pop(L, 1);
        }
    } else {
        lua_pop(L, 1);
    }
}
