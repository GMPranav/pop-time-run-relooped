// Part of lua_host.cpp, split off it (shares what it needs through lua_host_internal.h).
// LuaHost_TickBody: one tick of the game (audio, the animation runtime, the physics, the scripts' update, the render manager's callbacks).

#include "lua_host.h"
#include "audio/audio.h"
#include "input_manager.h"
#include <iostream>
#include "lua_host_internal.h"

static void LuaHost_TickBody(float dt) {
    if (!g_lua.L) return;
    if (g_lua.native_timing) ++g_lua.part_frames;

    {
    PartTimer part_audio(0);
    Audio_Update(dt);

    // Persist pending save-game changes (throttled on the Lua side).
    lua_getglobal(g_lua.L, "__Save_Tick");
    if (lua_isfunction(g_lua.L, -1)) {
        lua_pushnumber(g_lua.L, dt);
        if (lua_pcall(g_lua.L, 1, 0, 0) != 0) lua_pop(g_lua.L, 1);
    } else {
        lua_pop(g_lua.L, 1);
    }

    // Video playback: decode / present frames and deliver the end-of-video callback.
    lua_getglobal(g_lua.L, "__VideoTick");
    if (lua_isfunction(g_lua.L, -1)) {
        lua_pushnumber(g_lua.L, dt);
        if (lua_pcall(g_lua.L, 1, 0, 0) != 0) {
            std::cerr << "[LUA] __VideoTick Error: " << lua_tostring(g_lua.L, -1) << std::endl;
            lua_pop(g_lua.L, 1);
        }
    } else {
        lua_pop(g_lua.L, 1);
    }

    }
    // Native systems that belong to the game simulation (skeletal animation, physics) advance by
    // the game's own time step -- the engine's global Dt, a fixed step scaled by the time
    // multiplier -- and not by the wall clock.  A long frame (loading hitch) must not make the
    // cinematic timeline run ahead of the scripts that start it, and slow motion must slow the
    // animations down as well.
    float sim_dt = dt;
    lua_getglobal(g_lua.L, "Dt");
    if (lua_isnumber(g_lua.L, -1)) sim_dt = (float)lua_tonumber(g_lua.L, -1);
    lua_pop(g_lua.L, 1);
    // Slow motion: the TimeManager publishes its global time multiplier (00_index.lua, TimeManager).
    lua_getglobal(g_lua.L, "__SimTimeScale");
    if (lua_isnumber(g_lua.L, -1)) sim_dt *= (float)lua_tonumber(g_lua.L, -1);
    lua_pop(g_lua.L, 1);

    // Advance the Edge animation trees before the game scripts read bone transforms.
    {
    PartTimer part_edge(1);
    lua_getglobal(g_lua.L, "__EdgeAnimUpdate");
    if (lua_isfunction(g_lua.L, -1)) {
        lua_pushnumber(g_lua.L, sim_dt);
        if (lua_pcall(g_lua.L, 1, 0, 0) != 0) {
            std::cerr << "[LUA] __EdgeAnimUpdate Error: " << lua_tostring(g_lua.L, -1) << std::endl;
            lua_pop(g_lua.L, 1);
        }
    } else {
        lua_pop(g_lua.L, 1);
    }
    }

    // Call _OnUpdate via xpcall
    lua_getglobal(g_lua.L, "_OnUpdate");
    if (lua_isfunction(g_lua.L, -1)) {
        lua_getglobal(g_lua.L, "debug");
        lua_getfield(g_lua.L, -1, "traceback");
        lua_remove(g_lua.L, -2);
        lua_insert(g_lua.L, -2);

        {
        PartTimer part_update(2);
        if (lua_pcall(g_lua.L, 0, 0, -2) != 0) {
            std::cerr << "[LUA] _OnUpdate Error: " << lua_tostring(g_lua.L, -1) << std::endl;
            lua_pop(g_lua.L, 1);
        }
        lua_pop(g_lua.L, 1);
        }

        {
        PartTimer part_physics(3);
        lua_getglobal(g_lua.L, "__PhysicsUpdate");
        if (lua_isfunction(g_lua.L, -1)) {
            lua_pushnumber(g_lua.L, sim_dt);
            if (lua_pcall(g_lua.L, 1, 0, 0) != 0) {
                std::cerr << "[LUA] __PhysicsUpdate Error: " << lua_tostring(g_lua.L, -1) << std::endl;
                lua_pop(g_lua.L, 1);
            }
        } else {
            lua_pop(g_lua.L, 1);
        }
        }

        // Trigger BeforeRender callbacks for registered entities (e.g. TouchInputManagerProxy, PakGUILayer)
        const char* call_before_render = R"LUA(
            local rm = MainProcess and MainProcess.GetEntity and MainProcess:GetEntity("TagRenderManager")
            if rm and rm._RegisteredBeforeRenderList then
                local compact = rawget(_G, "__CompactBeforeRender")
                if compact then compact(rm) end
                local prewarm = rawget(_G, "__IdlePrewarm")
                if prewarm then prewarm() end
                local marker = rawget(_G, "__QuestMarkerSync")
                if marker then marker() end
                for i = #rm._RegisteredBeforeRenderList, 1, -1 do
                    local elem = rm._RegisteredBeforeRenderList[i]
                    if elem and elem.BeforeRender then
                        elem:BeforeRender()
                    end
                end
            end
            -- The quest map's own skybox takes the lighting manager's sky parameters once, when it is created;
            -- after a run the preset change (sky colour / strength) arrives a little later, which left it
            -- with the level's white tint.  Re-apply them whenever they change.
            local mm = rawget(_G, "MainMenuProcess")
            local map = mm and rawget(mm, "SpiralScrollList")
            local sb = map and not map.IsDestroyed and rawget(map, "Skybox")
            local lm = mm and mm.LightingManager
            if sb and lm and not sb.IsDestroyed and lm.SetSkyboxParameters then
                local c = lm.SkyColor
                local tex, str = lm.SkyTexture, lm.SkyStrength
                if c and (rawget(sb, "_lmTex") ~= tex or rawget(sb, "_lmStr") ~= str or rawget(sb, "_lmR") ~= c.r
                          or rawget(sb, "_lmG") ~= c.g or rawget(sb, "_lmB") ~= c.b) then
                    rawset(sb, "_lmTex", tex); rawset(sb, "_lmStr", str)
                    rawset(sb, "_lmR", c.r); rawset(sb, "_lmG", c.g); rawset(sb, "_lmB", c.b)
                    lm:SetSkyboxParameters(sb)
                end
            end
            local carpet_feet = rawget(_G, "__CarpetFollowFeet")
            if carpet_feet then carpet_feet() end
        )LUA";
        {
        PartTimer part_before(4);
        // (the chunk is compiled once: parsing about forty lines of text every frame was a cost of its own)
        static int s_before_render_ref = 0;
        if (s_before_render_ref == 0) {
            if (luaL_loadstring(g_lua.L, call_before_render) == 0) s_before_render_ref = luaL_ref(g_lua.L, LUA_REGISTRYINDEX);
            else { std::cerr << "[LUA] BeforeRender compile error: " << lua_tostring(g_lua.L, -1) << std::endl; lua_pop(g_lua.L, 1); s_before_render_ref = -1; }
        }
        if (s_before_render_ref > 0) {
            lua_rawgeti(g_lua.L, LUA_REGISTRYINDEX, s_before_render_ref);
            if (lua_pcall(g_lua.L, 0, 0, 0) != 0) {
                std::cerr << "[LUA] BeforeRender Error: " << lua_tostring(g_lua.L, -1) << std::endl;
                lua_pop(g_lua.L, 1);
            }
        }
        }

#if TIMERUN_DEBUG
        static int s_tick_count = 0;
        if (++s_tick_count % 30 == 0) {
            lua_getglobal(g_lua.L, "__ActiveMeshes");
            int num_meshes = lua_istable(g_lua.L, -1) ? (int)lua_objlen(g_lua.L, -1) : 0;
            lua_pop(g_lua.L, 1);

            lua_getglobal(g_lua.L, "__ActiveCameras");
            int num_cams = lua_istable(g_lua.L, -1) ? (int)lua_objlen(g_lua.L, -1) : 0;
            lua_pop(g_lua.L, 1);

            lua_getglobal(g_lua.L, "__ActiveOverlays");
            int num_overlays = lua_istable(g_lua.L, -1) ? (int)lua_objlen(g_lua.L, -1) : 0;
            lua_pop(g_lua.L, 1);

            std::cout << "[RENDER DIAG] Frame " << s_tick_count << " | Meshes: " << num_meshes
                      << " | Cameras: " << num_cams << " | Overlays: " << num_overlays << std::endl;

            if (s_tick_count == 30) {
                lua_getglobal(g_lua.L, "__ActiveCameras");
                if (lua_istable(g_lua.L, -1)) {
                    int n = (int)lua_objlen(g_lua.L, -1);
                    for (int i = 1; i <= n; ++i) {
                        lua_rawgeti(g_lua.L, -1, i);
                        lua_getfield(g_lua.L, -1, "_VisibilityFlag");
                        const char* vflag = lua_tostring(g_lua.L, -1);
                        lua_pop(g_lua.L, 1);

                        lua_getfield(g_lua.L, -1, "_CameraProjectionType");
                        const char* proj = lua_tostring(g_lua.L, -1);
                        lua_pop(g_lua.L, 1);

                        lua_getfield(g_lua.L, -1, "ClassName");
                        const char* cname = lua_tostring(g_lua.L, -1);
                        lua_pop(g_lua.L, 1);

                        std::cout << "  Camera[" << i << "]: class=" << (cname ? cname : "?")
                                  << " proj=" << (proj ? proj : "?")
                                  << " flag=" << (vflag ? vflag : "?") << std::endl;
                        lua_pop(g_lua.L, 1);
                    }
                }
                lua_pop(g_lua.L, 1);

                lua_getglobal(g_lua.L, "__ActiveMeshes");
                if (lua_istable(g_lua.L, -1)) {
                    int n = (int)lua_objlen(g_lua.L, -1);
                    int textured_count = 0;
                    for (int i = 1; i <= n; ++i) {
                        lua_rawgeti(g_lua.L, -1, i);
                        std::string tname = "";
                        lua_getfield(g_lua.L, -1, "Texture");
                        if (lua_isstring(g_lua.L, -1)) tname = lua_tostring(g_lua.L, -1);
                        lua_pop(g_lua.L, 1);
                        if (tname.empty()) {
                            lua_getfield(g_lua.L, -1, "TextureResource");
                            if (lua_isstring(g_lua.L, -1)) tname = lua_tostring(g_lua.L, -1);
                            lua_pop(g_lua.L, 1);
                        }
                        if (tname.empty()) {
                            lua_getfield(g_lua.L, -1, "_subMeshTextures");
                            if (lua_istable(g_lua.L, -1)) {
                                lua_rawgeti(g_lua.L, -1, 1);
                                if (lua_isstring(g_lua.L, -1)) tname = lua_tostring(g_lua.L, -1);
                                lua_pop(g_lua.L, 1);
                            }
                            lua_pop(g_lua.L, 1);
                        }
                        if (!tname.empty()) {
                            textured_count++;
                        }
                        lua_pop(g_lua.L, 1);
                    }
                    std::cout << "  Textured meshes: " << textured_count << " / " << n << std::endl;
                }
                lua_pop(g_lua.L, 1);
            }
        }
#endif

        Input_EndFrame();
        return;
    }
    lua_pop(g_lua.L, 1);

    // Fallback to MainProcess:Update(dt)
    lua_getglobal(g_lua.L, "MainProcess");
    if (lua_istable(g_lua.L, -1)) {
        lua_getfield(g_lua.L, -1, "Update");
        if (lua_isfunction(g_lua.L, -1)) {
            lua_pushvalue(g_lua.L, -2);
            lua_pushnumber(g_lua.L, dt);
            if (lua_pcall(g_lua.L, 2, 0, 0) != 0) {
                std::cerr << "[LUA] Update Error: " << lua_tostring(g_lua.L, -1) << std::endl;
                lua_pop(g_lua.L, 1);
            }
        } else {
            lua_pop(g_lua.L, 1);
        }
    }
    lua_pop(g_lua.L, 1);
    Input_EndFrame();
}

// One frame.  The side menu rows of the mod run after the game's update: its animations set the positions again every frame.
void LuaHost_Tick(float dt) {
    LuaHost_TickBody(dt);
    if (!g_lua.L) return;
    PartTimer part_rows(5);
    lua_getglobal(g_lua.L, "__SideRowsTick");
    if (lua_isfunction(g_lua.L, -1)) {
        if (lua_pcall(g_lua.L, 0, 0, 0) != 0) {
            std::cerr << "[LUA] __SideRowsTick Error: " << lua_tostring(g_lua.L, -1) << std::endl;
            lua_pop(g_lua.L, 1);
        }
    } else {
        lua_pop(g_lua.L, 1);
    }
}
