#pragma once
// Wall-clock sampling profiler for the Lua side (debug aid, no cost while stopped).
// A timer thread asks the VM for a stack sample about every 0.5 ms through a one-shot count hook; the hook records
// the Lua call stack.  Time spent inside native functions is charged to the Lua function that called them.
//   __LuaProfStart()  /  __LuaProfStop()   from a script (--exec-file), the report goes to the run log.
struct lua_State;
void LuaSampler_Register(lua_State* L);
void LuaSampler_Shutdown();   // stops the timer thread of a profile that is still running; call before lua_close (the thread uses the state)
