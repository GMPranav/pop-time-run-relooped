#pragma once
// What lua_host.cpp shares with the parts split off it (lua_host_*.cpp): the Lua state and a few counters, the timing of the tick's parts, and the natives
// that LuaHost_Init registers.  Not a public interface: the rest of the program uses lua_host.h.
#include "lua_include.h"
#include <chrono>


// What lua_host.cpp shares with the parts split off it (one object instead of a loose global for each).
struct LuaHostContext {
    lua_State* L = nullptr;
    int bytecode_fallbacks = 0;     // scripts whose decompiled source does not parse and run from bytecode
    bool log_anims = false;         // --log-anims
    // the timing of the parts of a tick (LuaHost_NativeTiming): milliseconds, summed over the frames since the profile started
    bool native_timing = false;
    double part_ms[8] = {};
    long part_frames = 0;
};
extern LuaHostContext g_lua;

struct PartTimer {
    int idx;
    std::chrono::steady_clock::time_point t0;
    explicit PartTimer(int i) : idx(i), t0(std::chrono::steady_clock::now()) {}
    ~PartTimer() { if (g_lua.native_timing) g_lua.part_ms[idx] += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); }
};

// natives (registered by LuaHost_Init)
int lua_Host_GetTouchEvents(lua_State* L);
int lua_Geom_Bounds(lua_State* L);
int lua_Geom_SetDynamic(lua_State* L);
int lua_Geom_BoxMesh(lua_State* L);
int lua_Geom_RayMesh(lua_State* L);
int lua_ClassSystem_indexFactory(lua_State* L);
int lua_ClassSystem_newindexFactory(lua_State* L);
int lua_CloneTable(lua_State* L);
int lua_MakeSafeIndex(lua_State* L);
int lua_Host_GetTextureSize(lua_State* L);
int lua_Host_HudExtra(lua_State* L);
int lua_Host_HudTouchPos(lua_State* L);
int lua_Host_HudTouchY(lua_State* L);
int lua_Host_OpenLauncher(lua_State* L);
int lua_Host_SetBlackCover(lua_State* L);
int lua_Host_SetEdgePinned(lua_State* L);
int lua_custom_dofile(lua_State* L);
int lua_custom_loadfile(lua_State* L);
int lua_print_to_cout(lua_State* L);

// the Lua that runs first in a new state (lua_host_loader.cpp)
extern const char* s_host_init_lua;
