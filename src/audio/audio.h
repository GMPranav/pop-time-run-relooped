#pragma once
// Audio engine: SDL2 output device + software mixer.
//  * one-shot / looping voices, decoded from Ogg Vorbis (stb_vorbis) or MP3 (Media Foundation)
//  * per-voice volume / pitch / pan, fades, pause, stop; master volume and mute
//  * behind the Native sound stubs in lua_host.cpp through the __Audio_* Lua functions
// Without a device (--no-audio or device failure) voices still run on a virtual clock, so the
// game scripts that poll emitter State see sounds finish normally.
#include <string>

struct lua_State;

void Audio_SetOptions(bool enabled, bool log_events);   // call before Audio_Init
bool Audio_Init();
void Audio_Shutdown();
void Audio_Update(float dt);                 // once per frame
void Audio_Register(lua_State* L);

// A voice from PCM samples that are already decoded (the video's sound track).  It starts paused: Audio_Resume plays it.
int  Audio_PlayPCM(const short* pcm, int frames, int channels, int rate, float volume);
double Audio_Position(int id);               // seconds played of a voice (-1 when it is not active)
int  Audio_Play(const std::string& name, float volume, float pitch, bool loop, float pan, float delay, const std::string& channel);
void Audio_Stop(int id, float fade_seconds = 0.0f);
void Audio_Pause(int id);
void Audio_Resume(int id);
bool Audio_IsActive(int id);
void Audio_SetMasterVolume(float v);
void Audio_SetMuted(bool m);
void Audio_SetMusicVolume(float v);          // 0..1: the voices of the channel "Music" (config.ini MusicVolume)
void Audio_SetSfxVolume(float v);            // 0..1: every other channel except the video's sound track (config.ini SFXVolume)
