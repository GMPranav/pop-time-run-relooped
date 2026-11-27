#pragma once
// Video playback (Windows Media Foundation) behind the NativeVideoPlayer stub.
// Frames are decoded to a GL texture registered as "video_ext_tex"; audio goes through SDL.
struct lua_State;

void Video_Register(lua_State* L);
void Video_Shutdown();
