#pragma once
// The engine's own Lua scripts: assets/scripts/<module>/NN_name.lua.  They are compiled into the program (cmake/embed_lua_scripts.cmake turns
// them into lua_scripts_embedded.cpp), so a build needs no loose files; the files of a module are joined in file name order and run as ONE chunk,
// named "engine/<module>" (the parts share their local variables).  Modules: math, bridge, overrides, boot, physics, edge_anim.
//
// While developing: with the developer diagnostics on (src/diagnostics.h) and TIMERUN_SCRIPTS=<path of assets/scripts> in the environment, the files are
// read from that folder instead, so a script can be edited and the game restarted without a rebuild.  TIMERUN_DUMP_SCRIPTS=<folder> writes the text of
// every module as the program runs it.
#include <string>

struct lua_State;

struct LuaScriptPart { const char* file; const char* text; };
struct LuaScriptModule { const char* name; const LuaScriptPart* parts; int count; };
extern const LuaScriptModule g_lua_script_modules[];   // (generated)
extern const int g_lua_script_module_count;

// The text of a module: its files in order.
std::string LuaScripts_Joined(const char* module);
// Loads the module as the chunk "engine/<module>" and runs it.  Like luaL_dostring: 0 on success, otherwise the error message is on the stack.
int LuaScripts_Do(lua_State* L, const char* module);
// A log line with a position of an engine script ("engine/overrides:1234: ...") gets the file and line it is in appended: " [overrides/04_unlock_skins.lua:57]".
std::string LuaScripts_Locate(const std::string& line);
// Makes the log file apply LuaScripts_Locate to every line (called once when the Lua state is created).
void LuaScripts_InstallLogMapper();
