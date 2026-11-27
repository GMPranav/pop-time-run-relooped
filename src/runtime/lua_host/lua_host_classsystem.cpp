// Part of lua_host.cpp, split off it (shares what it needs through lua_host_internal.h).
// The class system's metamethods in native form: __index / __newindex factories (with the trivial getters recognised once), __MakeSafeIndex, __CloneTable.

#include "lua_host.h"
#include <cstring>
#include "particles.h"
#include "render/renderer/renderer.h"
#include "lua_host_internal.h"

// ---- Class system metamethods ------------------------------------------------------------------
// The Spark2 class system installs, per class with properties, an __index that looks the key up in
// the getter map (calling the getter with the object) or else in the class table, and a __newindex
// that calls the setter or rawsets.  The engine ships native versions (ClassSystem__indexFactory /
// ClassSystem__newindexFactory, used when both globals exist); without them every property access
// of every entity ran through Lua closures, which was the largest cost of a frame.
// The engine's own getters of Position, Orientation, Scale and Parent are three lines that return the stored field ("return o._Position"): reading them was
// 10% of the Lua time on the phone, one Lua call each.  They are recognised once per function (the file and the three line shape) and read straight from the object;
// a missing field still goes through the getter.
static bool is_trivial_getter(lua_State* L, int fidx, const char* key) {
    static std::unordered_map<const void*, int> cache;   // 1 trivial, 2 not
    const void* fp = lua_topointer(L, fidx);
    auto it = cache.find(fp);
    if (it != cache.end()) return it->second == 1;
    int verdict = 2;
    if (strcmp(key, "Position") == 0 || strcmp(key, "Orientation") == 0 || strcmp(key, "Scale") == 0 || strcmp(key, "Parent") == 0) {
        lua_pushvalue(L, fidx);
        lua_Debug ar;
        if (lua_getinfo(L, ">S", &ar) && ar.what && strcmp(ar.what, "Lua") == 0 && ar.lastlinedefined - ar.linedefined == 2) {
            const std::string src = ar.source ? ar.source : "";
            for (const char* f : { "PakPivot.lua", "PakTransform.lua", "PakEntity.lua" })
                if (src.size() >= strlen(f) && src.compare(src.size() - strlen(f), strlen(f), f) == 0) verdict = 1;
        }
    }
    cache[fp] = verdict;
    return verdict == 1;
}
static int cs_index(lua_State* L) {
    // upvalues: 1 = class table, 2 = getter map; arguments: object, key
    lua_pushvalue(L, 2);
    lua_rawget(L, lua_upvalueindex(2));
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, 2) == LUA_TSTRING && lua_istable(L, 1)) {
            const char* key = lua_tostring(L, 2);
            if (is_trivial_getter(L, -1, key)) {
                char priv[24];
                snprintf(priv, sizeof priv, "_%s", key);
                lua_pushstring(L, priv);
                lua_rawget(L, 1);
                if (!lua_isnil(L, -1)) return 1;
                lua_pop(L, 1);
            }
        }
        lua_pushvalue(L, 1);
        lua_call(L, 1, 1);
        return 1;
    }
    lua_pop(L, 1);
    lua_pushvalue(L, 2);
    lua_rawget(L, lua_upvalueindex(1));
    return 1;
}
static int cs_newindex(lua_State* L) {
    // upvalues: 1 = class table, 2 = setter map; arguments: object, key, value
    lua_pushvalue(L, 2);
    lua_rawget(L, lua_upvalueindex(2));
    if (!lua_isnil(L, -1)) {
        lua_pushvalue(L, 1);
        lua_pushvalue(L, 3);
        lua_call(L, 2, 0);
        return 0;
    }
    lua_pop(L, 1);
    lua_rawset(L, 1);   // stack: object, key, value
    return 0;
}
int lua_ClassSystem_indexFactory(lua_State* L) {
    lua_pushvalue(L, 1);
    lua_pushvalue(L, 2);
    lua_pushcclosure(L, cs_index, 2);
    return 1;
}
int lua_ClassSystem_newindexFactory(lua_State* L) {
    lua_pushvalue(L, 1);
    lua_pushvalue(L, 2);
    lua_pushcclosure(L, cs_newindex, 2);
    return 1;
}

// __index installed over every entity class (the safe-index wrapper of CreateInstance): the previous __index
// (function or table) first; a nil / boolean result then goes through the dummy-UI keys and the per-class fallback
// cache, and only a cache miss reaches the Lua fallback chain.  Kept native so a property or method lookup costs one
// C call instead of extra Lua closures.
static int cs_safe_index(lua_State* L) {
    // upvalues: 1 = previous __index (function / table / nil), 2 = fallback function(o, k, v),
    //           3 = per-class fallback cache (key -> function, or false for "no fallback"),
    //           4 = dummy UI keys set, 5 = dummy UI element; arguments: object, key
    const int pt = lua_type(L, lua_upvalueindex(1));
    if (pt == LUA_TFUNCTION) {
        lua_pushvalue(L, lua_upvalueindex(1));
        lua_pushvalue(L, 1);
        lua_pushvalue(L, 2);
        lua_call(L, 2, 1);
    } else if (pt == LUA_TTABLE || pt == LUA_TUSERDATA) {
        lua_pushvalue(L, 2);
        lua_gettable(L, lua_upvalueindex(1));
    } else {
        lua_pushnil(L);
    }
    const int vt = lua_type(L, -1);
    if (vt != LUA_TNIL && vt != LUA_TBOOLEAN) return 1;          // stack: o, k, v
    lua_pushvalue(L, 2);
    lua_rawget(L, lua_upvalueindex(4));
    const bool dummy = !lua_isnil(L, -1);
    lua_pop(L, 1);
    if (dummy) { lua_pushvalue(L, lua_upvalueindex(5)); return 1; }
    if (vt == LUA_TBOOLEAN) return 1;                             // an explicit true / false is the value
    lua_pushvalue(L, 2);
    lua_rawget(L, lua_upvalueindex(3));                           // cached fallback result
    if (!lua_isnil(L, -1)) {
        lua_getglobal(L, "__NoFbCache");
        const bool no_cache = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);
        if (!no_cache) {
            if (lua_isboolean(L, -1)) { lua_pushnil(L); return 1; }   // cached "no fallback"
            return 1;                                                  // cached function
        }
    }
    lua_pop(L, 1);
    lua_pushvalue(L, lua_upvalueindex(2));
    lua_pushvalue(L, 1);
    lua_pushvalue(L, 2);
    lua_pushvalue(L, 3);
    lua_call(L, 3, 1);
    return 1;
}
int lua_MakeSafeIndex(lua_State* L) {
    lua_settop(L, 5);
    lua_pushcclosure(L, cs_safe_index, 5);
    return 1;
}

// CloneTable(t, refTable): the class system's deep copy (every table reachable as a value is copied once, shared
// and cyclic references are kept through refTable), plus each copy gets the metatable of its source (the host used to
// wrap the script version for that).  Page building clones thousands of animation / class default tables; native it is
// several times faster.
static void clone_table_rec(lua_State* L, int t, int ref) {
    // pushes the copy of the table at index t
    lua_pushvalue(L, t);
    lua_rawget(L, ref);
    if (!lua_isnil(L, -1)) return;
    lua_pop(L, 1);
    luaL_checkstack(L, 8, "CloneTable");
    lua_newtable(L);
    const int res = lua_gettop(L);
    lua_pushvalue(L, t);
    lua_pushvalue(L, res);
    lua_rawset(L, ref);
    lua_pushnil(L);
    while (lua_next(L, t) != 0) {
        // stack: ..., res, key, value
        if (lua_type(L, -1) == LUA_TTABLE) {
            const int v = lua_gettop(L);
            clone_table_rec(L, v, ref);          // pushes the copy
            lua_remove(L, v);                    // drop the source value, leaving key, copy
        }
        lua_pushvalue(L, -2);
        lua_insert(L, -2);
        lua_rawset(L, res);                       // res[key] = value (key stays below for lua_next)
    }
    if (lua_getmetatable(L, t)) lua_setmetatable(L, res);
}
int lua_CloneTable(lua_State* L) {
    if (lua_type(L, 1) != LUA_TTABLE) {
        return luaL_error(L, "[CloneTable] Bad type (expecting table, got %s).", luaL_typename(L, 1));
    }
    if (lua_type(L, 2) != LUA_TTABLE) {
        lua_settop(L, 1);
        lua_newtable(L);
    } else {
        lua_settop(L, 2);
    }
    clone_table_rec(L, 1, 2);
    return 1;
}
