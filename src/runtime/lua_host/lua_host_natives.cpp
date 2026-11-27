// Part of lua_host.cpp, split off it (shares what it needs through lua_host_internal.h).
// Natives for touch events and for geometry: the touch event list (__Host_GetTouchEvents), __Geom_Bounds and __Geom_SetDynamic.

#include "lua_host.h"
#include "geometry_manager.h"
#include "input_manager.h"
#include "lua_host_internal.h"

static void push_v2(lua_State* L, float x, float y) {
    lua_getglobal(L, "Vector2");
    if (lua_isfunction(L, -1)) {
        lua_pushnumber(L, x);
        lua_pushnumber(L, y);
        if (lua_pcall(L, 2, 1, 0) == 0) {
            return;
        }
        lua_pop(L, 1);
    } else {
        lua_pop(L, 1);
    }
    lua_newtable(L);
    lua_pushnumber(L, x); lua_setfield(L, -2, "x");
    lua_pushnumber(L, y); lua_setfield(L, -2, "y");
}

int lua_Host_GetTouchEvents(lua_State* L) {
    const auto& events = Input_GetTouchEvents();
    lua_newtable(L);
    int idx = 1;
    for (const auto& ev : events) {
        lua_newtable(L);
        lua_pushinteger(L, ev.id);
        lua_setfield(L, -2, "TouchId");
        lua_pushstring(L, ev.state.c_str());
        lua_setfield(L, -2, "State");
        lua_pushnumber(L, ev.timestamp);
        lua_setfield(L, -2, "TimeStamp");

        // Position as Vector2
        float sx = ev.x * 2.0f - 1.0f;
        float sy = 1.0f - 2.0f * ev.y;

        // Position normalized (0 to 1)
        push_v2(L, ev.x, ev.y);
        lua_pushvalue(L, -1); lua_setfield(L, -3, "Position");
        lua_pushvalue(L, -1); lua_setfield(L, -3, "PressedPosition");
        lua_setfield(L, -2, "LastPosition");

        // Screen/World Space (-1 to 1)
        push_v2(L, sx, sy);
        lua_pushvalue(L, -1); lua_setfield(L, -3, "Position2D");
        lua_pushvalue(L, -1); lua_setfield(L, -3, "PositionScreenSpace");
        lua_pushvalue(L, -1); lua_setfield(L, -3, "PressedPosition2D");
        lua_pushvalue(L, -1); lua_setfield(L, -3, "PressedPositionScreenSpace");
        lua_pushvalue(L, -1); lua_setfield(L, -3, "LastPosition2D");
        lua_setfield(L, -2, "LastPositionScreenSpace");

        // Delta (0, 0)
        push_v2(L, 0.0f, 0.0f);
        lua_pushvalue(L, -1); lua_setfield(L, -3, "DeltaPosition");
        lua_pushvalue(L, -1); lua_setfield(L, -3, "DeltaPosition2D");
        lua_setfield(L, -2, "DeltaPositionScreenSpace");

        lua_pushnumber(L, 1.0); lua_setfield(L, -2, "Pressure");
        lua_pushnumber(L, 0.0); lua_setfield(L, -2, "Elevation");
        lua_pushnumber(L, 0.0); lua_setfield(L, -2, "Angle");

        lua_rawseti(L, -2, idx++);
    }
    return 1;
}

// __Geom_Bounds(meshName) -> minx,miny,minz,maxx,maxy,maxz (nil when the mesh is unknown)
// __Geom_SetDynamic(name, xyz, uv, indices): flat number arrays (3 / 2 per vertex, 0-based indices); see GeometryResources_SetGeometry
int lua_Geom_SetDynamic(lua_State* L) {
    const char* name = luaL_checkstring(L, 1);
    std::vector<float> xyz, uv;
    std::vector<uint32_t> idx;
    auto read = [&](int arg, auto& out) {
        const int n = (int)lua_objlen(L, arg);
        out.reserve((size_t)n);
        for (int i = 1; i <= n; ++i) {
            lua_rawgeti(L, arg, i);
            out.push_back((typename std::remove_reference<decltype(out)>::type::value_type)lua_tonumber(L, -1));
            lua_pop(L, 1);
        }
    };
    if (lua_istable(L, 2)) read(2, xyz);
    if (lua_istable(L, 3)) read(3, uv);
    if (lua_istable(L, 4)) read(4, idx);
    GeometryManager_SetDynamic(name, xyz, uv, idx);
    return 0;
}

int lua_Geom_Bounds(lua_State* L) {
    const char* name = luaL_checkstring(L, 1);
    const GeometryData* g = GeometryManager_Get(name);
    if (!g) { lua_pushnil(L); return 1; }
    float mn[3] = { 1e30f, 1e30f, 1e30f }, mx[3] = { -1e30f, -1e30f, -1e30f };
    bool any = false;
    for (const auto& sub : g->submeshes) {
        for (const auto& v : sub.vertices) {
            const float p[3] = { v.x, v.y, v.z };
            for (int i = 0; i < 3; ++i) { mn[i] = std::min(mn[i], p[i]); mx[i] = std::max(mx[i], p[i]); }
            any = true;
        }
    }
    if (!any) { lua_pushnil(L); return 1; }
    for (int i = 0; i < 3; ++i) lua_pushnumber(L, mn[i]);
    for (int i = 0; i < 3; ++i) lua_pushnumber(L, mx[i]);
    return 6;
}

