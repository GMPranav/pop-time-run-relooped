// Part of lua_host.cpp, split off it (shares what it needs through lua_host_internal.h).
// Natives that set the renderer's screen-fit state for the scripts: black cover, edge pinning, the HUD's extra height and the HUD touch positions.

#include "lua_host.h"
#include "render/texture_manager.h"
#include "render/renderer/renderer.h"
#include "lua_host_internal.h"

int lua_Host_SetBlackCover(lua_State* L) {
    Renderer_SetBlackCover(lua_toboolean(L, 1) != 0);
    return 0;
}

int lua_Host_SetEdgePinned(lua_State* L) {
    Renderer_SetEdgePinned(lua_toboolean(L, 1) != 0);
    Renderer_SetSkyClear(lua_toboolean(L, 2) != 0);
    Renderer_SetBottomSides(lua_isstring(L, 3) ? lua_tostring(L, 3) : nullptr);
    return 0;
}

bool Game_OpenLauncher();   // main.cpp
int lua_Host_OpenLauncher(lua_State* L) {
    lua_pushboolean(L, Game_OpenLauncher() ? 1 : 0);
    return 1;
}

int lua_Host_HudExtra(lua_State* L) {
    lua_pushnumber(L, Renderer_HudExtra());
    return 1;
}

// __Host_HudTouchY(layerFlag, y): the normalized height of a touch -> the height of the widget under it in that GUI layer
int lua_Host_HudTouchY(lua_State* L) {
    const char* flag = lua_isstring(L, 1) ? lua_tostring(L, 1) : nullptr;
    lua_pushnumber(L, Renderer_HudTouchY(flag, (float)luaL_checknumber(L, 2)));
    return 1;
}

// __Host_HudTouchPos(layerFlag, x, y): the same for both axes (returns x, y of the widget under the touch)
int lua_Host_HudTouchPos(lua_State* L) {
    const char* flag = lua_isstring(L, 1) ? lua_tostring(L, 1) : nullptr;
    float ox = 0.0f, oy = 0.0f;
    Renderer_HudTouchPos(flag, (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3), ox, oy);
    lua_pushnumber(L, ox);
    lua_pushnumber(L, oy);
    return 2;
}

int lua_Host_GetTextureSize(lua_State* L) {
    const char* name = lua_tostring(L, 1);
    int w = 640, h = 1136;
    if (name) {
        TextureManager_GetTextureSize(name, w, h);
    }
    lua_getglobal(L, "Vector2");
    if (lua_isfunction(L, -1)) {
        lua_pushnumber(L, (lua_Number)w);
        lua_pushnumber(L, (lua_Number)h);
        if (lua_pcall(L, 2, 1, 0) == 0) {
            return 1;
        }
        lua_pop(L, 1);
    } else {
        lua_pop(L, 1);
    }
    lua_newtable(L);
    lua_pushnumber(L, w); lua_setfield(L, -2, "x");
    lua_pushnumber(L, h); lua_setfield(L, -2, "y");
    return 1;
}
