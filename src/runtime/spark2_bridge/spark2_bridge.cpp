// The Spark2 bridge: native functions the engine scripts expect (file lookup through the VFS, logging, the date) and the Lua source of the engine's globals
// that the port has to provide itself (print aliases, time, Timer_*, resource loading ...).  Registered once by LuaHost_Init.
// The Lua source is in assets/scripts/bridge (one file per topic), embedded at build time and run as one chunk (lua_scripts.h).

#include "spark2_bridge.h"
#include "lua_scripts.h"
#include <string>
#include "vfs.h"
#include "json_native.h"
#include "lua_include.h"
#include <iostream>
#include <fstream>
#include <chrono>
#include <ctime>
void LuaHost_TimedRegister(struct lua_State* L, const char* name, int (*fn)(struct lua_State*));
#undef lua_register
#define lua_register(L, n, f) LuaHost_TimedRegister(L, n, f)

static const char* extract_filepath(lua_State* L, int idx) {
    if (lua_istable(L, idx)) {
        lua_getfield(L, idx, "FilePath");
        if (lua_isstring(L, -1)) return lua_tostring(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, idx, "File");
        if (lua_isstring(L, -1)) return lua_tostring(L, -1);
        lua_pop(L, 1);
        lua_rawgeti(L, idx, 1);
        if (lua_isstring(L, -1)) return lua_tostring(L, -1);
        lua_pop(L, 1);
        return nullptr;
    }
    return lua_tostring(L, idx);
}

static int lua_VFS_Resolve(lua_State* L) {
    const char* p = extract_filepath(L, 1);
    if (!p) {
        lua_pushstring(L, "");
        return 1;
    }
    std::string out;
    if (VFS_Resolve(p, out)) {
        lua_pushstring(L, out.c_str());
    } else {
        lua_pushstring(L, p);
    }
    return 1;
}

static int lua_Host_ResolveIndexed(lua_State* L) {
    const char* p = lua_tostring(L, 1);
    std::string out;
    if (p && VFS_ResolveIndexed(p, out)) lua_pushstring(L, out.c_str());
    else lua_pushnil(L);
    return 1;
}

static int lua_Host_FindFile(lua_State* L) {
    const char* p = extract_filepath(L, 1);
    if (!p) {
        lua_pushnil(L);
        return 1;
    }
    std::string out;
    if (VFS_FindFile(p, out)) {
        lua_pushstring(L, out.c_str());
    } else {
        lua_pushnil(L);
    }
    return 1;
}

static int lua_Host_ListFiles(lua_State* L) {
    const char* dir = lua_tostring(L, 1);
    const char* ext = lua_tostring(L, 2);
    auto files = VFS_ListFiles(dir ? dir : "", ext ? ext : "");
    lua_createtable(L, (int)files.size(), 0);
    for (size_t i = 0; i < files.size(); ++i) {
        lua_pushstring(L, files[i].c_str());
        lua_rawseti(L, -2, (int)(i + 1));
    }
    return 1;
}

static int lua_Host_DirectoryExists(lua_State* L) {
    const char* p = extract_filepath(L, 1);
    if (!p) {
        lua_pushboolean(L, 0);
        return 1;
    }
    lua_pushboolean(L, VFS_DirectoryExists(p) ? 1 : 0);
    return 1;
}

static int lua_GetDate(lua_State* L) {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm_buf;
#ifdef _WIN32
    localtime_s(&tm_buf, &t);
#else
    localtime_r(&t, &tm_buf);
#endif
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;

    lua_newtable(L);
    lua_pushinteger(L, tm_buf.tm_year + 1900); lua_setfield(L, -2, "Year");
    lua_pushinteger(L, tm_buf.tm_mon + 1);     lua_setfield(L, -2, "Month");
    lua_pushinteger(L, tm_buf.tm_mday);        lua_setfield(L, -2, "Day");
    lua_pushinteger(L, tm_buf.tm_hour);        lua_setfield(L, -2, "Hour");
    lua_pushinteger(L, tm_buf.tm_min);         lua_setfield(L, -2, "Minute");
    lua_pushinteger(L, tm_buf.tm_sec);         lua_setfield(L, -2, "Second");
    lua_pushinteger(L, (lua_Integer)ms.count()); lua_setfield(L, -2, "Milliseconds");
    return 1;
}

static int lua_LogMessage(lua_State* L) {
    const char* msg = lua_tostring(L, 1);
    const char* cat = lua_tostring(L, 2);
    std::cout << "[LOG][" << (cat ? cat : "") << "] " << (msg ? msg : "") << std::endl;
    return 0;
}

static int lua_LogWarning(lua_State* L) {
    const char* msg = lua_tostring(L, 1);
    const char* cat = lua_tostring(L, 2);
    std::cout << "[WARN][" << (cat ? cat : "") << "] " << (msg ? msg : "") << std::endl;
    return 0;
}

static int lua_LogError(lua_State* L) {
    const char* msg = lua_tostring(L, 1);
    const char* cat = lua_tostring(L, 2);
    std::cerr << "[ERROR][" << (cat ? cat : "") << "] " << (msg ? msg : "") << std::endl;
    return 0;
}

static int lua_LogAssert(lua_State* L) {
    int cond = lua_toboolean(L, 1);
    if (!cond) {
        const char* msg = lua_tostring(L, 2);
        const char* cat = lua_tostring(L, 3);
        std::cerr << "[ASSERT FAILED][" << (cat ? cat : "") << "] " << (msg ? msg : "") << std::endl;
        luaL_error(L, "Assertion failed: %s", msg ? msg : "");
    }
    return 0;
}

static int lua_ResourcesLoading_SetFileContent(lua_State* L) {
    const char* p = extract_filepath(L, 1);
    size_t len = 0;
    const char* content = luaL_optlstring(L, 2, "", &len);
    if (p) {
        std::string content_str(content, len);
        VFS_SetMemoryFile(p, content_str);
    }
    return 0;
}

static int lua_ResourcesLoading_GetFileContent(lua_State* L) {
    const char* p = extract_filepath(L, 1);
    if (!p) {
        lua_pushstring(L, "");
        return 1;
    }
    std::vector<uint8_t> bytes;
    if (VFS_ReadFile(p, bytes)) {
        lua_pushlstring(L, reinterpret_cast<const char*>(bytes.data()), bytes.size());
        return 1;
    }
    std::string real_path;
    if (VFS_Resolve(p, real_path)) {
        std::ifstream file(real_path, std::ios::binary | std::ios::ate);
        if (file.is_open()) {
            std::streamsize size = file.tellg();
            file.seekg(0, std::ios::beg);
            bytes.resize(static_cast<size_t>(size));
            if (file.read(reinterpret_cast<char*>(bytes.data()), size)) {
                lua_pushlstring(L, reinterpret_cast<const char*>(bytes.data()), bytes.size());
                return 1;
            }
        }
    }
    std::cerr << "[VFS] ResourcesLoading_GetFileContent failed for: " << p << std::endl;
    lua_pushstring(L, "");
    return 1;
}

void Spark2Bridge_Register(lua_State* L) {
    lua_register(L, "VFS_Resolve", lua_VFS_Resolve);
    lua_register(L, "__JSON_Decode", JsonNative_Decode);
    lua_register(L, "Host_FindFile", lua_Host_FindFile);
    lua_register(L, "Host_ListFiles", lua_Host_ListFiles);
    lua_register(L, "Host_ResolveIndexed", lua_Host_ResolveIndexed);
    lua_register(L, "Host_DirectoryExists", lua_Host_DirectoryExists);
    lua_register(L, "ResourcesFileAccess_DirectoryExists", lua_Host_DirectoryExists);
    lua_register(L, "Resource_DirectoryExists", lua_Host_DirectoryExists);
    lua_register(L, "ResourcesFileAccess_GetFileAbsolutePathFromName", lua_VFS_Resolve);
    lua_register(L, "GetDate", lua_GetDate);
    lua_register(L, "LogMessage", lua_LogMessage);
    lua_register(L, "LogLoading", lua_LogMessage);
    lua_register(L, "LogFormat", lua_LogMessage);
    lua_register(L, "LogWarning", lua_LogWarning);
    lua_register(L, "LogError", lua_LogError);
    lua_register(L, "LogAssert", lua_LogAssert);
    lua_register(L, "ResourcesLoading_SetFileContent", lua_ResourcesLoading_SetFileContent);
    lua_register(L, "ResourcesLoading_GetFileContent", lua_ResourcesLoading_GetFileContent);

    if (LuaScripts_Do(L, "bridge") != 0) {
        std::cerr << "[BRIDGE] Error loading bridge script: " << lua_tostring(L, -1) << std::endl;
        lua_pop(L, 1);
    }
}
