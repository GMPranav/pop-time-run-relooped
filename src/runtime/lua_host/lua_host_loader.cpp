// Part of lua_host.cpp, split off it (shares what it needs through lua_host_internal.h).
// Script loading: lua_custom_loadfile / lua_custom_dofile (the game's scripts from the VFS, source or bytecode) and s_host_init_lua, the Lua that
// runs first in a new state.

#include "lua_host.h"
#include "preprocessor.h"
#include "log.h"
#include "vfs.h"
#include <iostream>
#include "lua_host_internal.h"

int lua_custom_loadfile(lua_State* L) {
    const char* filename = luaL_checkstring(L, 1);
    std::string resolved;
    if (!VFS_Resolve(filename, resolved)) {
        lua_pushnil(L);
        lua_pushfstring(L, "VFS cannot find file: %s", filename);
        return 2;
    }

    // Read source text and run preprocessor
    std::string content;
    if (!VFS_ReadString(resolved, content)) {
        lua_pushnil(L);
        lua_pushfstring(L, "Cannot read file: %s", resolved.c_str());
        return 2;
    }

    std::string preprocessed = Preprocessor_Process(content);
    std::string chunkname = "@" + resolved;
    if (luaL_loadbuffer(L, preprocessed.c_str(), preprocessed.size(), chunkname.c_str()) != 0) {
        const std::string source_error = lua_tostring(L, -1);
        lua_pop(L, 1); // pop error string

        // Fallback to .luac64 bytecode if available
        if (resolved.size() >= 4 && resolved.substr(resolved.size() - 4) == ".lua") {
            std::string luac_path = resolved.substr(0, resolved.size() - 4) + ".luac64";
            std::vector<uint8_t> bc;
            if (VFS_ReadFile(luac_path, bc) && bc.size() >= 4 && bc[0] == 0x1B && bc[1] == 'L' && bc[2] == 'u' && bc[3] == 'a') {
                // Decompiled sources that do not parse (goto labels) are expected; the bytecode is the real code.
                if (Log_Verbose()) std::cout << "[LOADFILE] " << resolved << " did not parse (" << source_error << "); using " << luac_path << std::endl;
                if (luaL_loadbuffer(L, (const char*)bc.data(), bc.size(), chunkname.c_str()) == 0) {
                    ++g_lua.bytecode_fallbacks;
                    return 1;
                }
                std::cerr << "[LUA BYTECODE ERROR] " << luac_path << ": " << lua_tostring(L, -1) << std::endl;
                lua_pop(L, 1);
            }
        }

        std::cerr << "[LUA SYNTAX/LOAD ERROR] " << resolved << ": " << source_error << std::endl;
        lua_pushnil(L);
        lua_pushfstring(L, "Syntax error in: %s", resolved.c_str());
        return 2;
    }

    return 1;
}

// Lua's print goes through C stdio; route it through std::cout so it reaches the run log file too.
int lua_print_to_cout(lua_State* L) {
    int n = lua_gettop(L);
    lua_getglobal(L, "tostring");
    for (int i = 1; i <= n; ++i) {
        lua_pushvalue(L, -1);
        lua_pushvalue(L, i);
        lua_call(L, 1, 1);
        const char* str = lua_tostring(L, -1);
        if (i > 1) std::cout << '	';
        std::cout << (str ? str : "?");
        lua_pop(L, 1);
    }
    std::cout << std::endl;
    return 0;
}

int lua_custom_dofile(lua_State* L) {
    int res = lua_custom_loadfile(L);
    if (res != 1 || lua_isnil(L, -1)) {
        return lua_error(L);
    }
    lua_call(L, 0, LUA_MULTRET);
    return lua_gettop(L);
}

const char* s_host_init_lua = R"LUA(
-- Hook package.loaders[2] to resolve through VFS
local orig_loader2 = package.loaders[2]
package.loaders[2] = function(name)
    local test_name = name:gsub("%.", "/")
    local resolved = VFS_Resolve(test_name)
    if not resolved:match("%.lua$") and not resolved:match("%.luac64$") then
        local r_lua = VFS_Resolve(test_name .. ".lua")
        if r_lua and r_lua ~= "" and r_lua ~= (test_name .. ".lua") then
            resolved = r_lua
        end
    end
    local fn, err = loadfile(resolved)
    if fn then return fn end
    return "\n\t[VFS] no file '" .. tostring(resolved) .. "': " .. tostring(err)
end

-- Per-frame video update (see video_player.cpp / NativeVideoPlayer stub)
function __VideoTick(dt)
    local o = rawget(_G, "__VideoActive")
    if not o then return end
    __Video_Update(dt)
    if __Video_Finished() then
        if o.VideoLoop then
            __Video_Open(rawget(o, "_VideoName")); __Video_Play()
        else
            rawset(_G, "__VideoActive", nil)
            if o.OnVideoFinish then o:OnVideoFinish() end
        end
    end
end

-- Hook loadstring to give descriptive chunk names
local orig_loadstring = loadstring
loadstring = function(str, name)
    if not name and type(str) == "string" then
        local first_line = str:match("([^\r\n]+)") or ""
        first_line = first_line:sub(1, 60):gsub("[\"\\]", "")
        name = "str:" .. first_line
    end
    return orig_loadstring(str, name)
end
)LUA";
