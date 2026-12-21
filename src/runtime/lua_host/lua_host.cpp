// The Lua host: creates the Lua state, registers every native function the scripts call (files, touch, geometry, collision, text, audio ...),
// loads the game's scripts from their bytecode, and runs the frame: LuaHost_Tick advances the game by one fixed step.  The Lua code of the host's own shims
// (the class system helpers, the engine services the original native code provided) is in assets/scripts (boot, bridge, math, physics, edge_anim, overrides)
// and in a few short strings of the files here.
//
// The file is split by topic; the parts are translation units of their own (they share what they need through lua_host_internal.h):
//   lua_host_natives.cpp      touch events, __Geom_Bounds / __Geom_SetDynamic
//   lua_host_collision.cpp    native collision against mesh triangles (__Geom_RayMesh, __Geom_BoxMesh)
//   lua_host_classsystem.cpp  the class system's metamethods in native form, __CloneTable
//   lua_host_hud_natives.cpp  the screen-fit natives (black cover, edge pinning, HUD extra height and touch positions)
//   lua_host_loader.cpp       script loading and the host's init Lua
//   lua_host_tick.cpp         LuaHost_TickBody: one tick of the game
// The boot script of LuaHost_BootGame is assets/scripts/boot (its files run as one chunk by LuaScripts_Do); so are the physics, the Edge animation and the class overrides (assets/scripts).

#include "lua_host.h"
#include <SDL.h>
#include "diagnostics.h"
#include "lua_scripts.h"
#include "lua_host_internal.h"
#include "spark2_bridge/spark2_bridge.h"
#include "spark2_math.h"
#include "csv_parser.h"
#include "freetype_stub.h"
#include "particles.h"
#include "skeletal.h"
#include "video_player.h"
#include "save_store.h"
#include "audio/audio.h"
#include "log.h"
#include "config.h"
#include "lua_sampler.h"
#include "render/texture_manager.h"
#include "render/renderer/renderer.h"
#include <iostream>

// Native functions registered from this file are timed while a profile runs (LuaHost_NativeTiming): the sampler charges the time of native code to whatever
// Lua function runs next, and this tells how much of a frame the natives (geometry, particles, animation, text meshes ...) really take.
namespace {
struct NativeEntry { lua_CFunction fn; const char* name; double ns; long calls; };
std::vector<std::unique_ptr<NativeEntry>> s_native_entries;   // (the Lua closures keep a pointer to their entry: freed after lua_close)
int native_dispatch(lua_State* L) {
    NativeEntry* e = (NativeEntry*)lua_touserdata(L, lua_upvalueindex(1));
    if (!g_lua.native_timing) return e->fn(L);
    const auto t0 = std::chrono::steady_clock::now();
    const int r = e->fn(L);
    e->ns += (double)std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count();
    ++e->calls;
    return r;
}
void TimedRegisterImpl(lua_State* L, const char* name, lua_CFunction fn) {
    s_native_entries.push_back(std::make_unique<NativeEntry>(NativeEntry{ fn, name, 0.0, 0 }));
    NativeEntry* e = s_native_entries.back().get();
    lua_pushlightuserdata(L, e);
    lua_pushcclosure(L, native_dispatch, 1);
    lua_setglobal(L, name);
}
const char* s_part_names[8] = { "audio+save+video", "edge-anim", "_OnUpdate", "physics", "before-render", "side-rows", "", "" };
}  // namespace
LuaHostContext g_lua;
void LuaHost_TimedRegister(lua_State* L, const char* name, lua_CFunction fn) { TimedRegisterImpl(L, name, fn); }
#undef lua_register
#define lua_register(L, n, f) LuaHost_TimedRegister(L, n, f)

void LuaHost_NativeTiming(bool on) {
    if (on) {
        for (auto& e : s_native_entries) { e->ns = 0; e->calls = 0; }
        for (double& d : g_lua.part_ms) d = 0;
        g_lua.part_frames = 0;
    }
    g_lua.native_timing = on;
}
void LuaHost_PrintNativeTiming(int top) {
    std::vector<NativeEntry*> v;
    for (auto& e : s_native_entries) v.push_back(e.get());
    std::sort(v.begin(), v.end(), [](const NativeEntry* a, const NativeEntry* b) { return a->ns > b->ns; });
    const double frames = g_lua.part_frames > 0 ? (double)g_lua.part_frames : 1.0;
    std::cout << "[NATIVE] per frame over " << g_lua.part_frames << " frames, ms:";
    for (int i = 0; i < 8; ++i) if (s_part_names[i][0]) std::cout << " " << s_part_names[i] << " " << g_lua.part_ms[i] / frames;
    std::cout << std::endl;
    for (int i = 0; i < top && i < (int)v.size(); ++i) {
        if (v[i]->calls == 0) break;
        std::cout << "[NATIVE] " << v[i]->name << " " << v[i]->ns / 1e6 / frames << " ms/frame, " << (double)v[i]->calls / frames << " calls/frame" << std::endl;
    }
}
namespace fs = std::filesystem;

static bool s_force_intro = false;
void LuaHost_SetForceIntro(bool v) { s_force_intro = v; }
void LuaHost_SetLogAnims(bool v) { g_lua.log_anims = v; }




// os.getenv for the scripts: the developer switches (TIMERUN_*, DBG_*) are read through Diag_Getenv, so they only work with the developer
// diagnostics on (src/diagnostics.h); any other variable is passed through.
static int lua_os_getenv(lua_State* L) {
    const char* name = luaL_checkstring(L, 1);
    const bool dev_switch = strncmp(name, "TIMERUN_", 8) == 0 || strncmp(name, "DBG_", 4) == 0;
    const char* value = dev_switch ? Diag_Getenv(name) : getenv(name);
    if (value) lua_pushstring(L, value); else lua_pushnil(L);
    return 1;
}

bool LuaHost_Init() {
    if (g_lua.L) return true;

    g_lua.L = luaL_newstate();
    if (!g_lua.L) {
        std::cerr << "[LUA] Failed to create Lua state." << std::endl;
        return false;
    }

    luaL_openlibs(g_lua.L);
    LuaScripts_InstallLogMapper();
    lua_getglobal(g_lua.L, "os");
    lua_pushcfunction(g_lua.L, lua_os_getenv);
    lua_setfield(g_lua.L, -2, "getenv");
    lua_pop(g_lua.L, 1);
    // (debug aid: TIMERUN_GC_PAUSE sets the collector's pause in percent; trying 300 and 500 on the PC made no difference to the Lua tick, so it stays at the default)
    if (const char* gp = Diag_Getenv("TIMERUN_GC_PAUSE")) lua_gc(g_lua.L, LUA_GCSETPAUSE, std::atoi(gp));

    // Register our C/C++ modules
    Spark2Math_Register(g_lua.L);
    CSVParser_Register(g_lua.L);
    Spark2Bridge_Register(g_lua.L);
    FreetypeStub_Register(g_lua.L);
    Particles_Register(g_lua.L);
    Skeletal_Register(g_lua.L);
    Video_Register(g_lua.L);
    Audio_Register(g_lua.L);
    SaveStore_Register(g_lua.L);

    // Override loadfile and dofile with VFS-aware loaders
    lua_register(g_lua.L, "print", lua_print_to_cout);
    lua_register(g_lua.L, "loadfile", lua_custom_loadfile);
    lua_register(g_lua.L, "dofile", lua_custom_dofile);
    lua_register(g_lua.L, "Host_GetTouchEvents", lua_Host_GetTouchEvents);
    lua_register(g_lua.L, "Host_GetTextureSize", lua_Host_GetTextureSize);
    lua_register(g_lua.L, "__Host_HudTouchY", lua_Host_HudTouchY);
    lua_register(g_lua.L, "__Host_HudTouchPos", lua_Host_HudTouchPos);
    lua_register(g_lua.L, "__Host_HudExtra", lua_Host_HudExtra);
    lua_register(g_lua.L, "__Host_SetEdgePinned", lua_Host_SetEdgePinned);
    lua_register(g_lua.L, "__Host_SetBlackCover", lua_Host_SetBlackCover);
    lua_register(g_lua.L, "__Host_OpenLauncher", lua_Host_OpenLauncher);
    lua_register(g_lua.L, "__Geom_Bounds", lua_Geom_Bounds);
    lua_register(g_lua.L, "__Now", [](lua_State* L) -> int {   // (milliseconds on the steady clock: os.clock counts whole milliseconds on Windows)
        lua_pushnumber(L, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count());
        return 1;
    });
    lua_register(g_lua.L, "__Geom_SetDynamic", lua_Geom_SetDynamic);
    lua_register(g_lua.L, "ClassSystem__indexFactory", lua_ClassSystem_indexFactory);
    lua_register(g_lua.L, "__MakeSafeIndex", lua_MakeSafeIndex);
    lua_register(g_lua.L, "__CloneTable", lua_CloneTable);
    LuaSampler_Register(g_lua.L);
    lua_register(g_lua.L, "__NowMs", [](lua_State* L) -> int {   // high resolution clock for profiling scripts (tools/debug)
        lua_pushnumber(L, (double)SDL_GetPerformanceCounter() * 1000.0 / (double)SDL_GetPerformanceFrequency());
        return 1;
    });
    lua_register(g_lua.L, "ClassSystem__newindexFactory", lua_ClassSystem_newindexFactory);
    lua_register(g_lua.L, "__Geom_RayMesh", lua_Geom_RayMesh);
    lua_register(g_lua.L, "__Geom_BoxMesh", lua_Geom_BoxMesh);

    if (LuaScripts_Do(g_lua.L, "edge_anim") != 0) {
        std::cerr << "[LUA] Error loading Edge animation runtime: " << lua_tostring(g_lua.L, -1) << std::endl;
        lua_pop(g_lua.L, 1);
        return false;
    }

    if (LuaScripts_Do(g_lua.L, "physics") != 0) {
        std::cerr << "[LUA] Error loading physics runtime: " << lua_tostring(g_lua.L, -1) << std::endl;
        lua_pop(g_lua.L, 1);
        return false;
    }

    // Run host initialization script
    if (luaL_dostring(g_lua.L, s_host_init_lua) != 0) {
        std::cerr << "[LUA] Error running host_init script: " << lua_tostring(g_lua.L, -1) << std::endl;
        lua_pop(g_lua.L, 1);
        return false;
    }

    std::cout << "[LUA] LuaHost initialized successfully." << std::endl;
    return true;
}

void LuaHost_Shutdown() {
    LuaSampler_Shutdown();   // (a profile a slow window started may still be running: its thread must not outlive the state)
    SaveStore_Flush(g_lua.L);
    Particles_Shutdown(g_lua.L);
    Skeletal_Shutdown();
    Video_Shutdown();
    Audio_Shutdown();
    if (g_lua.L) {
        lua_close(g_lua.L);
        g_lua.L = nullptr;
    }
    s_native_entries.clear();
}

// End of run snapshot: what the game was doing, what is alive, and which messages were hidden as repeats.
void LuaHost_ReportState() {
    if (!g_lua.L) return;
    std::cout << "[SUMMARY] scripts run from bytecode fallback: " << g_lua.bytecode_fallbacks << std::endl;
    const char* report = R"LUA(
        local function safe(f) local ok, v = pcall(f) if ok then return v end return "error" end
        local function count(name) local t = rawget(_G, name) return type(t) == "table" and #t or 0 end
        print(string.format("[SUMMARY] lua_mem=%.1f MB meshes=%d cameras=%d overlays=%d colliders=%d",
            collectgarbage("count") / 1024, count("__ActiveMeshes"), count("__ActiveCameras"),
            count("__ActiveOverlays"), count("__Colliders")))
        print("[SUMMARY] location=" .. tostring(safe(function() return GameWorld and GameWorld.CurrentLocation end))
            .. " preset=" .. tostring(safe(function() return Game and Game.ActiveGamePreset end)))
        local applied = rawget(_G, "__ClassOverridesApplied")
        if applied then
            local names = {}
            for k, n in pairs(applied) do names[#names + 1] = k .. (n > 1 and ("x" .. n) or "") end
            table.sort(names)
            print("[SUMMARY] class overrides applied: " .. table.concat(names, ", "))
        end
        local calls = rawget(_G, "__StubCalls")
        if calls then
            local list = {}
            for k, n in pairs(calls) do list[#list + 1] = { k, n } end
            table.sort(list, function(a, b) return a[1] < b[1] end)
            for _, e in ipairs(list) do print("[STUBCALLS] " .. e[1] .. " " .. e[2]) end
        end
        local hidden = rawget(_G, "__LogHidden")
        if hidden then
            local list = {}
            for k, n in pairs(hidden) do list[#list + 1] = { k, n } end
            table.sort(list, function(a, b) return a[2] > b[2] end)
            for i = 1, math.min(#list, 15) do
                print("[SUMMARY] " .. list[i][2] .. "x hidden: " .. list[i][1])
            end
        end
    )LUA";
    if (luaL_dostring(g_lua.L, report) != 0) {
        std::cerr << "[LUA] state report failed: " << lua_tostring(g_lua.L, -1) << std::endl;
        lua_pop(g_lua.L, 1);
    }
}

lua_State* LuaHost_GetState() {
    return g_lua.L;
}

bool LuaHost_BootGame() {
    if (!g_lua.L) return false;
    if (s_force_intro) { lua_pushboolean(g_lua.L, 1); lua_setglobal(g_lua.L, "__ForceIntro"); }
    lua_pushboolean(g_lua.L, Log_Verbose() ? 1 : 0);
    lua_setglobal(g_lua.L, "__Verbose");
    lua_pushboolean(g_lua.L, g_lua.log_anims ? 1 : 0);
    lua_setglobal(g_lua.L, "__LogAnims");
    // Soft mods (docs/MODS.md): the Lua overrides look these globals up.
    lua_pushboolean(g_lua.L, g_config.mod_unlock_all_skins ? 1 : 0);
    lua_setglobal(g_lua.L, "__ModUnlockAllSkins");
    lua_pushboolean(g_lua.L, g_config.mod_remove_social ? 1 : 0);
    lua_setglobal(g_lua.L, "__ModRemoveFacebook");
    lua_pushboolean(g_lua.L, g_config.mod_quest_rings ? 1 : 0);
    lua_setglobal(g_lua.L, "__ModQuestSweetSpotRings");
    lua_pushboolean(g_lua.L, g_config.mod_carpet_feet ? 1 : 0);
    lua_setglobal(g_lua.L, "__ModCarpetFollowsFeet");
    const std::string overrides_source = LuaScripts_Joined("overrides");
    lua_pushlstring(g_lua.L, overrides_source.data(), overrides_source.size());
    lua_setglobal(g_lua.L, "__ClassOverridesSource");


    if (LuaScripts_Do(g_lua.L, "boot") != 0) {
        std::cerr << "[LUA] Boot Error: " << lua_tostring(g_lua.L, -1) << std::endl;
        lua_pop(g_lua.L, 1);
        return false;
    }

    std::cout << "[LUA] Game booted successfully into initial process hierarchy!" << std::endl;
    return true;
}


// Native keyboard control of the Prince.  The game reads its controls from the Prince's
// ControllerListener (StackedInput), which touch swipes feed through OnSwipeUp/Down/Left/Right.
// Keys call the very same handlers directly: no synthetic touch, no latency.  Returns false when
// no run is in progress (menus keep the touch path).
bool LuaHost_HandleGameAction(const char* action) {
    if (!g_lua.L || !action) return false;
    lua_getglobal(g_lua.L, "__HandleGameAction");
    if (!lua_isfunction(g_lua.L, -1)) {
        lua_pop(g_lua.L, 1);
        const char* def = R"LUA(
            function __HandleGameAction(action)
                local mm = rawget(_G, "MainMenuProcess")
                local game = mm and mm.Game
                local prince = game and game.Avatar
                if not prince or prince.IsDestroyed then return false end
                -- not while a menu page / popup is in front of the run (the page of a run is GamePage; the weekly hunt has FortuneHuntHUDPage, and the
                -- credits, which are a run too, CreditPage)
                local menu = MainProcess and MainProcess:GetEntity("TagMenuManager")
                local page = menu and menu.CurrentPage
                local name = page and page.PageName
                if name and name ~= "GamePage" and name ~= "FortuneHuntHUDPage" and name ~= "CreditPage" and name ~= "HUDCommon" and name ~= "" then return false end
                -- Normally the Prince listens for the swipes; in the sequences that take over the run (the alt
                -- dimension's straight-down fall, the vertical and jetpack sequences) the sequence does.
                local target = prince
                local gw = game.GameWorld
                local sm = gw and gw.SequenceManager
                local seq = sm and sm.CurrentSequence
                if seq and not seq.IsDestroyed and seq._ControllerListenerActive then
                    local name = sm.CurrentSequenceName
                    if name == "StraightDownSequence" or name == "VerticalSequence" or name == "JetpackSequence" then
                        target = seq
                    end
                end
                if target == prince and not prince._ControllerListenerActive then return false end
                local handler = target["OnSwipe" .. action]
                if type(handler) ~= "function" then return false end
                rawset(_G, "__last_input", { os.clock(), action })
                handler(target, nil)
                return true
            end
        )LUA";
        if (luaL_dostring(g_lua.L, def) != 0) { lua_pop(g_lua.L, 1); return false; }
        lua_getglobal(g_lua.L, "__HandleGameAction");
    }
    lua_pushstring(g_lua.L, action);
    bool handled = false;
    if (lua_pcall(g_lua.L, 1, 1, 0) == 0) handled = lua_toboolean(g_lua.L, -1) != 0;
    lua_pop(g_lua.L, 1);
    return handled;
}

// The rewind button of the HUD (UI_Hud_RewindButton): its release handler does the work (is the rewind available, is it cooling down, then the
// messages that start it, or the revive page when it is cooling down), so a key calls that same handler.
bool LuaHost_PressRewind() {
    if (!g_lua.L) return false;
    const int top = lua_gettop(g_lua.L);
    const char* chunk = R"LUA(
        local mm = rawget(_G, "MainMenuProcess")
        local game = mm and mm.Game
        if not game or not game.Avatar or game.Avatar.IsDestroyed then return false end
        local menu = MainProcess and MainProcess:GetEntity("TagMenuManager")
        local page = menu and menu.CurrentPage
        if not page or page.PageName ~= "GamePage" then return false end
        local button = page.Hud and page.Hud.RewindBtn
        local instance = button and button.InstanceButton
        if not instance or type(instance.OnButtonReleased) ~= "function" then return false end
        instance:OnButtonReleased()
        return true
    )LUA";
    bool pressed = false;
    if (luaL_dostring(g_lua.L, chunk) == 0) pressed = lua_toboolean(g_lua.L, -1) != 0;
    else std::cerr << "[INPUT] rewind key: " << lua_tostring(g_lua.L, -1) << std::endl;
    lua_settop(g_lua.L, top);
    return pressed;
}

bool LuaHost_InRun() {
    if (!g_lua.L) return false;
    const int top = lua_gettop(g_lua.L);
    const bool ok = luaL_dostring(g_lua.L, "local mm = rawget(_G, \"MainMenuProcess\"); local av = mm and mm.Game and mm.Game.Avatar; return (av and not av.IsDestroyed) and true or false") == 0;
    const bool in_run = ok && lua_toboolean(g_lua.L, -1) != 0;
    lua_settop(g_lua.L, top);
    return in_run;
}

bool LuaHost_OnUprightListPage() {
    if (!g_lua.L) return false;
    const int top = lua_gettop(g_lua.L);
    const char* script = R"LUA(
        local menu = MainProcess and MainProcess:GetEntity("TagMenuManager")
        local name = menu and menu.CurrentPage and menu.CurrentPage.PageName
        -- the quest map, upgrades, achievements
        return name == "SpiralMissionPage" or name == "ShopPage" or name == "MenuAchievementPage"
    )LUA";
    const bool upright = luaL_dostring(g_lua.L, script) == 0 && lua_toboolean(g_lua.L, -1) != 0;
    lua_settop(g_lua.L, top);
    return upright;
}

bool LuaHost_IsCarpetRide() {
    if (!g_lua.L) return false;
    const char* script = R"LUA(
        local mm = rawget(_G, "MainMenuProcess")
        local gw = mm and mm.Game and mm.Game.GameWorld
        return gw ~= nil and not gw.IsDestroyed and gw.CurrentLocation == "2D"
    )LUA";
    bool carpet = false;
    if (luaL_loadstring(g_lua.L, script) == 0 && lua_pcall(g_lua.L, 0, 1, 0) == 0) carpet = lua_toboolean(g_lua.L, -1) != 0;
    lua_pop(g_lua.L, 1);
    return carpet;
}

void LuaHost_AppInBackground(bool background) {
    if (!g_lua.L) return;
    // A run that is in progress is paused the way the pause button does it (the pause menu, with its countdown on resume): leaving the app
    // in the middle of a run used to bring the player back to a run that had gone on without them.
    if (background) {
        const char* pause = "local mm = MainMenuProcess; local menu = MainProcess and MainProcess:GetEntity('TagMenuManager'); local page = menu and menu.CurrentPage; "
                            "if mm and mm.Game and page and page.PageName == 'GamePage' and not mm.Game._Pause then "
                            "local ok, err = pcall(function() page.Hud.Pause:OnButtonReleased() end); print('[HOST] run paused for the background: ' .. tostring(ok) .. ' ' .. tostring(err)) end";
        if (luaL_dostring(g_lua.L, pause) != 0) { std::cerr << "[HOST] " << lua_tostring(g_lua.L, -1) << std::endl; lua_pop(g_lua.L, 1); }
    }
    const char* script = background
        ? "local mm = MainMenuProcess; if mm and mm.OnHandlerSleepEvent then local ok, err = pcall(function() mm:OnHandlerSleepEvent() end); print('[HOST] app in the background: ' .. tostring(ok) .. ' ' .. tostring(err)) end"
        : "local mm = MainMenuProcess; if mm and mm.OnHandlerResumeEvent then local ok, err = pcall(function() mm:OnHandlerResumeEvent() end); print('[HOST] app back in the foreground: ' .. tostring(ok) .. ' ' .. tostring(err)) end";
    if (luaL_dostring(g_lua.L, script) != 0) { std::cerr << "[HOST] " << lua_tostring(g_lua.L, -1) << std::endl; lua_pop(g_lua.L, 1); }
}

bool LuaHost_HandleBackKey() {
    if (!g_lua.L) return false;
    const char* script = R"LUA(
        print("[HOST] === BackKey Invoked ===")
        local mm = MainMenuProcess
        print("[HOST] MainMenuProcess exists: " .. tostring(mm ~= nil))
        if mm then
            local popups = mm.PopUpsHandler
            print("[HOST] PopUpsHandler exists: " .. tostring(popups ~= nil))
            if popups then
                local popDisp = popups.GetPopupDisplayed and popups:GetPopupDisplayed()
                print("[HOST] GetPopupDisplayed: " .. tostring(popDisp))
            end
        end
        local menuMgr = MainProcess and MainProcess.GetEntity and MainProcess:GetEntity("TagMenuManager")
        print("[HOST] MenuManager exists: " .. tostring(menuMgr ~= nil))
        if menuMgr then
            local curPage = menuMgr.CurrentPage
            print("[HOST] CurrentPage: " .. tostring(curPage and (curPage.ClassName or curPage.PageName)))
            if curPage then
                print("[HOST] CurrentPage.OnHandleBackKey exists: " .. tostring(curPage.OnHandleBackKey ~= nil))
                if curPage.OnHandleBackKey then
                    print("[HOST] Invoking curPage:OnHandleBackKey()...")
                    local ok, err = pcall(function() curPage:OnHandleBackKey() end)
                    print("[HOST] curPage:OnHandleBackKey result: ok=" .. tostring(ok) .. ", err=" .. tostring(err))
                    if ok then return true end
                end
                if curPage.PlayPanelDownAnimation then
                    print("[HOST] Invoking curPage:PlayPanelDownAnimation()...")
                    local ok, err = pcall(function() curPage:PlayPanelDownAnimation() end)
                    if ok then return true end
                end
                if curPage.DailyBonusMenu then
                    print("[HOST] DailyBonusMenu exists!")
                    local content = curPage.DailyBonusMenu.Content
                    print("[HOST] Content exists: " .. tostring(content ~= nil))
                    if content then
                        local btn = content.GetEntity and content:GetEntity("BlueButtonSmall")
                        print("[HOST] BlueButtonSmall: " .. tostring(btn and (btn.ClassName or btn.Name)))
                        if btn and btn.OnButtonReleased then
                            btn:OnButtonReleased()
                            return true
                        end
                    end
                end
            end
        end
        if mm and mm.GetPageByName then
            local shopPage = mm:GetPageByName("CharactersShopUpPage")
            if shopPage and shopPage.IsShown then
                print("[HOST] Closing CharactersShopUpPage...")
                if shopPage.PlayPanelDownAnimation then
                    shopPage:PlayPanelDownAnimation()
                    return true
                elseif mm.SwitchPage then
                    mm:SwitchPage({ PageName = "MainPage" })
                    return true
                end
            end
        end
        if mm and mm.OnHandleBackKey then
            print("[HOST] Calling MainMenuProcess:OnHandleBackKey()...")
            local ok, err = pcall(function() mm:OnHandleBackKey() end)
            print("[HOST] OnHandleBackKey result: ok=" .. tostring(ok) .. ", err=" .. tostring(err))
            return true
        end
        return false
    )LUA";
    if (luaL_dostring(g_lua.L, script) != 0) {
        std::cerr << "[LUA] OnHandleBackKey Error: " << lua_tostring(g_lua.L, -1) << std::endl;
        lua_pop(g_lua.L, 1);
        return false;
    }
    bool handled = lua_toboolean(g_lua.L, -1) != 0;
    lua_pop(g_lua.L, 1);
    return handled;
}
