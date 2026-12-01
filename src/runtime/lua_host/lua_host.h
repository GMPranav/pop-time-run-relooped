#pragma once
#include <string>

struct lua_State;

bool LuaHost_Init();
void LuaHost_Shutdown();
bool LuaHost_BootGame();
void LuaHost_SetLogAnims(bool v);     // developer aid (--log-anims): log every animation that plays, with its speed and length
void LuaHost_SetForceIntro(bool v);   // debug: first-run intro video even though the save says it was played
void LuaHost_Tick(float dt);

lua_State* LuaHost_GetState();
void LuaHost_ReportState();   // end of run snapshot for the log
bool LuaHost_PressRewind();    // the rewind button of the run's HUD, pressed from the keyboard or the pad (false: no run on screen)
bool LuaHost_InRun();         // a run is in progress (the Prince exists): what the pause key needs
bool LuaHost_IsCarpetRide();   // side-view carpet ride (GameWorld.CurrentLocation == "2D")
bool LuaHost_OnUprightListPage();   // a menu page with a list that moves up and down (the quest map, upgrades, achievements, settings)
bool LuaHost_HandleBackKey();
void LuaHost_AppInBackground(bool background);   // the app left / came back to the foreground: the game's own sleep / resume handlers (it pauses a run)
bool LuaHost_HandleGameAction(const char* action);   // "Up" (jump), "Down" (slide), "Left", "Right"; false if no run is active
