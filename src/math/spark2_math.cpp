// The engine's math types as Lua source (Vector2/3/4, Quaternion, Matrix, Color, Rect, the curves ...) with their metatables, registered as globals by
// Spark2Math_Register.  Quaternion(w, x, y, z) is w first.
// The Lua source is in assets/scripts/math (one file per type), embedded at build time (lua_scripts.h).

#include "spark2_math.h"
#include "lua_include.h"
#include "lua_scripts.h"

void Spark2Math_Register(lua_State* L) {
    if (LuaScripts_Do(L, "math") != 0) {
        // Handle error if any
    }
}
