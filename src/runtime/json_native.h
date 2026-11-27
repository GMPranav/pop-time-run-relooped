#pragma once
struct lua_State;

// Lua-visible as __JSON_Decode (registered by Spark2Bridge_Register); see json_native.cpp.
int JsonNative_Decode(lua_State* L);
