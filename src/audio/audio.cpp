// Audio: a mixer behind one SDL audio callback.  Sounds and music are decoded on a loading thread (OGG with stb_vorbis; MP3 with Windows Media
// Foundation on Windows, minimp3 elsewhere), played as voices (volume, pan, fades, looping) and offered to the Lua scripts as __Audio_* (play, stop, pause,
// fade, time, master volume, mute).  File names are looked up in an index of the game's sound folders.

#include "audio.h"
#include "log.h"
#include "lua_include.h"

#include <SDL.h>
#ifdef _WIN32
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#else
#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"
#include "minimp3_ex.h"
#endif

// third_party/stb/stb_vorbis.c is compiled as C (see CMakeLists.txt)
extern "C" int stb_vorbis_decode_memory(const unsigned char* mem, int len, int* channels, int* sample_rate, short** output);

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <vector>
void LuaHost_TimedRegister(struct lua_State* L, const char* name, int (*fn)(struct lua_State*));
#undef lua_register
#define lua_register(L, n, f) LuaHost_TimedRegister(L, n, f)

namespace fs = std::filesystem;

namespace {

constexpr int kDeviceRate = 44100;

struct Buffer {
    std::vector<int16_t> pcm;     // interleaved
    int channels = 2;
    int rate = kDeviceRate;
    int frames = 0;
    bool ready = false;
    bool failed = false;
};

struct Voice {
    int id = 0;
    std::shared_ptr<Buffer> buf;
    std::string name, channel;
    float volume = 1.0f, pitch = 1.0f, pan = 0.0f;
    float fade = 1.0f, fade_target = 1.0f, fade_rate = 0.0f;   // fade gain, units per second
    bool stop_at_fade_end = false;
    bool loop = false, paused = false, dead = false;
    double delay = 0.0;
    double pos = 0.0;             // source frames
};

SDL_mutex* s_mutex = nullptr;
SDL_AudioDeviceID s_dev = 0;
bool s_enabled = true, s_log = false, s_inited = false, s_shutdown = false;
float s_master = 1.0f;
bool s_muted = false;
float s_music_volume = 1.0f, s_sfx_volume = 1.0f;   // the launcher's music and effects sliders (config.ini)
// The volume of a voice's group: the scripts name the channel of a sound (Music, Ambience, WorldSFX, PrinceSFX ...); the music has its own slider, the effects share the other; the video's sound track follows the master volume only.
float channel_gain(const std::string& channel) {
    if (channel == "Music") return s_music_volume;
    if (channel == "video") return 1.0f;
    return s_sfx_volume;
}
double s_time = 0.0;
int s_next_id = 1;
int s_pending_loads = 0;
std::vector<Voice> s_voices;
std::map<std::string, std::string> s_index;                    // key -> file path
std::map<std::string, std::shared_ptr<Buffer>> s_cache;
std::map<std::string, bool> s_warned;
std::vector<float> s_scratch;

struct Lock {
    Lock() { SDL_LockMutex(s_mutex); }
    ~Lock() { SDL_UnlockMutex(s_mutex); }
};

std::string make_key(const std::string& name) {
    std::string n = name;
    size_t sl = n.find_last_of("/\\");
    if (sl != std::string::npos) n = n.substr(sl + 1);
    size_t dot = n.find_last_of('.');
    if (dot != std::string::npos) {
        std::string ext = n.substr(dot + 1);
        for (auto& c : ext) c = (char)tolower((unsigned char)c);
        if (ext == "ogg" || ext == "mp3" || ext == "wav" || ext == "caf") n = n.substr(0, dot);
    }
    for (auto& c : n) c = (char)tolower((unsigned char)c);
    return n;
}

void log_event(const char* what, const Voice& v) {
    if (!s_log) return;
    char line[512];
    snprintf(line, sizeof(line), "[AUDIO t=%.2f] %-5s #%d %s ch=%s vol=%.2f pitch=%.2f pan=%.2f loop=%d", s_time, what, v.id,
             v.name.c_str(), v.channel.empty() ? "-" : v.channel.c_str(), v.volume, v.pitch, v.pan, v.loop ? 1 : 0);
    std::cout << line << std::endl;   // std::cout so the run log file gets it
}

void build_index() {
    const char* prefixes[] = { "data/", "game/data/", "../game/data/", "" };
    for (const char* p : prefixes) {
        fs::path root = fs::path(std::string(p) + "extracted_PoPRunner/Media");
        std::error_code ec;
        if (!fs::exists(root, ec)) continue;
        for (auto it = fs::recursive_directory_iterator(root, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (ec) break;
            if (!it->is_regular_file()) continue;
            std::string ext = it->path().extension().string();
            for (auto& c : ext) c = (char)tolower((unsigned char)c);
            if (ext != ".ogg" && ext != ".mp3") continue;
            std::string ps = it->path().generic_string();
            if (ps.find("/AUDIO/") == std::string::npos) continue;
            std::string key = make_key(it->path().filename().string());
            if (!s_index.count(key)) s_index[key] = ps;
        }
        break;
    }
    if (Log_Verbose()) std::cout << "[AUDIO] indexed " << s_index.size() << " sound files" << std::endl;
}

// ---- decoding -------------------------------------------------------------------------------

bool decode_ogg(const std::string& path, Buffer& b) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::vector<unsigned char> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    int ch = 0, rate = 0;
    short* out = nullptr;
    int n = stb_vorbis_decode_memory(data.data(), (int)data.size(), &ch, &rate, &out);
    if (n <= 0 || !out) return false;
    b.pcm.assign(out, out + (size_t)n * ch);
    free(out);
    b.channels = ch; b.rate = rate; b.frames = n;
    return true;
}

#ifdef _WIN32
bool decode_mp3(const std::string& path, Buffer& b) {
    HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    MFStartup(MF_VERSION, MFSTARTUP_LITE);
    bool ok = false;
    IMFSourceReader* reader = nullptr;
    std::wstring wpath = fs::path(path).wstring();
    if (SUCCEEDED(MFCreateSourceReaderFromURL(wpath.c_str(), nullptr, &reader))) {
        IMFMediaType* t = nullptr;
        MFCreateMediaType(&t);
        t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        t->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
        t->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        t->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
        t->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, kDeviceRate);
        if (SUCCEEDED(reader->SetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, t))) {
            for (;;) {
                DWORD flags = 0;
                IMFSample* sample = nullptr;
                HRESULT hr = reader->ReadSample((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, nullptr, &flags, nullptr, &sample);
                if (FAILED(hr) || (flags & MF_SOURCE_READERF_ENDOFSTREAM) || (flags & MF_SOURCE_READERF_ERROR)) {
                    if (sample) sample->Release();
                    break;
                }
                if (!sample) continue;
                IMFMediaBuffer* mb = nullptr;
                if (SUCCEEDED(sample->ConvertToContiguousBuffer(&mb))) {
                    BYTE* d = nullptr; DWORD len = 0;
                    if (SUCCEEDED(mb->Lock(&d, nullptr, &len))) {
                        const int16_t* s = (const int16_t*)d;
                        b.pcm.insert(b.pcm.end(), s, s + len / 2);
                        mb->Unlock();
                    }
                    mb->Release();
                }
                sample->Release();
            }
            b.channels = 2; b.rate = kDeviceRate; b.frames = (int)(b.pcm.size() / 2);
            ok = b.frames > 0;
        }
        t->Release();
        reader->Release();
    }
    MFShutdown();
    if (SUCCEEDED(co)) CoUninitialize();
    return ok;
}
#else
bool decode_mp3(const std::string& path, Buffer& b) {
    mp3dec_t dec; mp3dec_file_info_t info;
    memset(&info, 0, sizeof(info));
    if (mp3dec_load(&dec, path.c_str(), &info, nullptr, nullptr) != 0 || !info.buffer || info.samples == 0) { free(info.buffer); return false; }
    b.pcm.assign(info.buffer, info.buffer + info.samples);
    b.channels = info.channels; b.rate = info.hz; b.frames = (int)(info.samples / (size_t)info.channels);
    free(info.buffer);
    return true;
}
#endif

struct LoadJob { std::string key, path; std::shared_ptr<Buffer> buf; };

int load_thread(void* arg) {
    std::unique_ptr<LoadJob> job((LoadJob*)arg);
    std::string ext = fs::path(job->path).extension().string();
    for (auto& c : ext) c = (char)tolower((unsigned char)c);
    bool ok = ext == ".mp3" ? decode_mp3(job->path, *job->buf) : decode_ogg(job->path, *job->buf);
    Lock l;
    job->buf->failed = !ok;
    job->buf->ready = ok;
    if (!ok) std::cerr << "[AUDIO] failed to decode " << job->path << std::endl;
    s_pending_loads--;
    return 0;
}

std::shared_ptr<Buffer> get_buffer(const std::string& name) {
    std::string key = make_key(name);
    auto c = s_cache.find(key);
    if (c != s_cache.end()) return c->second;
    auto ix = s_index.find(key);
    if (ix == s_index.end()) {
        if (!s_warned[key]) {
            s_warned[key] = true;
            std::cerr << "[AUDIO] unresolved sound '" << name << "'" << std::endl;
        }
        return nullptr;
    }
    auto b = std::make_shared<Buffer>();
    s_cache[key] = b;
    s_pending_loads++;
    LoadJob* job = new LoadJob{ key, ix->second, b };
    SDL_Thread* th = SDL_CreateThread(load_thread, "audio-load", job);
    if (th) SDL_DetachThread(th);
    else { s_pending_loads--; delete job; b->failed = true; }
    return b;
}

// ---- mixing ---------------------------------------------------------------------------------

inline float sample_at(const Buffer& b, int64_t frame, int ch) {
    if (frame < 0) frame = 0;
    if (frame >= b.frames) frame = b.frames - 1;
    int c = b.channels == 1 ? 0 : ch;
    return b.pcm[(size_t)frame * b.channels + c] * (1.0f / 32768.0f);
}

// caller holds s_mutex; acc is frames*2 floats
void mix_locked(float* acc, int frames) {
    std::fill(acc, acc + (size_t)frames * 2, 0.0f);
    const double dt = 1.0 / kDeviceRate;
    const float master = s_muted ? 0.0f : s_master;
    for (Voice& v : s_voices) {
        if (v.dead) continue;
        if (!v.buf || v.buf->failed) { v.dead = true; continue; }
        if (v.paused || !v.buf->ready) continue;
        const Buffer& b = *v.buf;
        const double step = (double)b.rate / kDeviceRate * v.pitch;
        const float group = channel_gain(v.channel);
        const float lp = std::min(1.0f, 1.0f - v.pan), rp = std::min(1.0f, 1.0f + v.pan);
        for (int i = 0; i < frames; i++) {
            if (v.delay > 0.0) { v.delay -= dt; continue; }
            if (v.fade != v.fade_target) {
                float d = v.fade_rate * (float)dt;
                if (std::fabs(v.fade_target - v.fade) <= std::fabs(d)) v.fade = v.fade_target;
                else v.fade += (v.fade_target > v.fade) ? std::fabs(d) : -std::fabs(d);
                if (v.fade == v.fade_target && v.stop_at_fade_end) { v.dead = true; break; }
            }
            int64_t i0 = (int64_t)v.pos;
            float fr = (float)(v.pos - (double)i0);
            int64_t i1 = i0 + 1;
            if (i1 >= b.frames) i1 = v.loop ? 0 : b.frames - 1;
            float g = v.volume * v.fade * master * group;
            float l = sample_at(b, i0, 0) * (1 - fr) + sample_at(b, i1, 0) * fr;
            float r = sample_at(b, i0, 1) * (1 - fr) + sample_at(b, i1, 1) * fr;
            acc[i * 2] += l * g * lp;
            acc[i * 2 + 1] += r * g * rp;
            v.pos += step;
            if (v.pos >= b.frames) {
                if (v.loop) v.pos = std::fmod(v.pos, (double)b.frames);
                else { v.dead = true; break; }
            }
        }
    }
    for (Voice& v : s_voices) {
        if (v.dead && v.buf && v.buf->ready && !v.stop_at_fade_end && !v.loop && s_log) log_event("end", v);
    }
    s_voices.erase(std::remove_if(s_voices.begin(), s_voices.end(), [](const Voice& v) { return v.dead; }), s_voices.end());
}

void SDLCALL audio_callback(void*, Uint8* stream, int len) {
    int frames = len / 4;
    static std::vector<float> acc;
    acc.resize((size_t)frames * 2);
    {
        Lock l;
        mix_locked(acc.data(), frames);
    }
    int16_t* out = (int16_t*)stream;
    for (int i = 0; i < frames * 2; i++) {
        float s = std::max(-1.0f, std::min(1.0f, acc[i]));
        out[i] = (int16_t)(s * 32767.0f);
    }
}

Voice* find_voice(int id) {
    for (Voice& v : s_voices) if (v.id == id && !v.dead) return &v;
    return nullptr;
}

// ---- Lua bindings ---------------------------------------------------------------------------

int l_Play(lua_State* L) {
    const char* name = luaL_checkstring(L, 1);
    float vol = (float)luaL_optnumber(L, 2, 1.0);
    float pitch = (float)luaL_optnumber(L, 3, 1.0);
    bool loop = lua_toboolean(L, 4) != 0;
    float pan = (float)luaL_optnumber(L, 5, 0.0);
    float delay = (float)luaL_optnumber(L, 6, 0.0);
    const char* ch = luaL_optstring(L, 7, "");
    lua_pushinteger(L, Audio_Play(name, vol, pitch, loop, pan, delay, ch));
    return 1;
}
int l_Stop(lua_State* L) { Audio_Stop((int)luaL_checkinteger(L, 1), (float)luaL_optnumber(L, 2, 0.0)); return 0; }
int l_Pause(lua_State* L) { Audio_Pause((int)luaL_checkinteger(L, 1)); return 0; }
int l_Resume(lua_State* L) { Audio_Resume((int)luaL_checkinteger(L, 1)); return 0; }
int l_State(lua_State* L) {
    Lock l;
    Voice* v = find_voice((int)luaL_checkinteger(L, 1));
    lua_pushstring(L, !v ? "Stop" : (v->paused ? "Pause" : "Play"));
    return 1;
}
int l_SetParams(lua_State* L) {
    Lock l;
    Voice* v = find_voice((int)luaL_checkinteger(L, 1));
    if (v) {
        v->volume = (float)luaL_optnumber(L, 2, v->volume);
        v->pitch = std::max(0.05f, (float)luaL_optnumber(L, 3, v->pitch));
        v->pan = std::max(-1.0f, std::min(1.0f, (float)luaL_optnumber(L, 4, v->pan)));
        if (!lua_isnoneornil(L, 5)) v->loop = lua_toboolean(L, 5) != 0;
    }
    return 0;
}
int l_Fade(lua_State* L) {
    Lock l;
    Voice* v = find_voice((int)luaL_checkinteger(L, 1));
    if (v) {
        float target = (float)luaL_checknumber(L, 2), secs = (float)luaL_optnumber(L, 3, 0.0);
        v->fade_target = target;
        v->fade_rate = secs > 0.0f ? std::fabs(target - v->fade) / secs : 1e9f;
    }
    return 0;
}
int l_Duration(lua_State* L) {
    Lock l;
    Voice* v = find_voice((int)luaL_checkinteger(L, 1));
    lua_pushnumber(L, v && v->buf && v->buf->ready ? (double)v->buf->frames / v->buf->rate : 0.0);
    return 1;
}
int l_Time(lua_State* L) {
    Lock l;
    Voice* v = find_voice((int)luaL_checkinteger(L, 1));
    lua_pushnumber(L, v && v->buf && v->buf->ready ? v->pos / v->buf->rate : 0.0);
    return 1;
}
int l_SetTime(lua_State* L) {
    Lock l;
    Voice* v = find_voice((int)luaL_checkinteger(L, 1));
    if (v && v->buf && v->buf->ready) v->pos = std::max(0.0, std::min((double)v->buf->frames - 1, luaL_checknumber(L, 2) * v->buf->rate));
    return 0;
}
int l_SetMaster(lua_State* L) { Audio_SetMasterVolume((float)luaL_checknumber(L, 1)); return 0; }
int l_GetMaster(lua_State* L) { lua_pushnumber(L, s_master); return 1; }
int l_Mute(lua_State* L) { Audio_SetMuted(lua_toboolean(L, 1) != 0); return 0; }
int l_IsMuted(lua_State* L) { lua_pushboolean(L, s_muted); return 1; }

}  // namespace

void Audio_SetOptions(bool enabled, bool log_events) {
    s_enabled = enabled;
    s_log = log_events;
}

bool Audio_Init() {
    if (s_inited) return true;
    s_mutex = SDL_CreateMutex();
    build_index();
    s_inited = true;
    if (!s_enabled) {
        std::cout << "[AUDIO] disabled (--no-audio): virtual clock only" << std::endl;
        return true;
    }
    if (!SDL_WasInit(SDL_INIT_AUDIO) && SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) {
        std::cerr << "[AUDIO] SDL audio init failed: " << SDL_GetError() << std::endl;
        return true;
    }
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = kDeviceRate; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024;
    want.callback = audio_callback;
    s_dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (!s_dev) {
        std::cerr << "[AUDIO] no audio device (" << SDL_GetError() << "): virtual clock only" << std::endl;
        return true;
    }
    SDL_PauseAudioDevice(s_dev, 0);
    std::cout << "[AUDIO] device open " << have.freq << " Hz, " << (int)have.channels << " ch" << std::endl;
    return true;
}

void Audio_Shutdown() {
    if (!s_inited) return;
    if (s_dev) { SDL_CloseAudioDevice(s_dev); s_dev = 0; }
    // let in-flight decode threads finish before the globals go away
    bool drained = false;
    for (int i = 0; i < 200 && !drained; i++) {
        { Lock l; drained = s_pending_loads <= 0; }
        if (!drained) SDL_Delay(25);
    }
    {
        Lock l;
        s_voices.clear();
        s_cache.clear();
    }
    s_inited = false;
    // (a decode thread that is still running would use the mutex: it is only destroyed once none is left)
    if (drained && s_mutex) { SDL_DestroyMutex(s_mutex); s_mutex = nullptr; }
}

void Audio_Update(float dt) {
    if (!s_inited) return;
    Lock l;
    s_time += dt;
    if (!s_dev) {
        // virtual clock: advance voices as if they were being played
        int frames = (int)(std::min(dt, 0.25f) * kDeviceRate);
        if (frames <= 0) return;
        s_scratch.resize((size_t)frames * 2);
        mix_locked(s_scratch.data(), frames);
    }
}

int Audio_Play(const std::string& name, float volume, float pitch, bool loop, float pan, float delay, const std::string& channel) {
    if (!s_inited || name.empty()) return 0;
    Lock l;
    auto buf = get_buffer(name);
    if (!buf) return 0;
    Voice v;
    v.id = s_next_id++;
    v.buf = buf;
    v.name = make_key(name);
    v.channel = channel;
    v.volume = volume; v.pitch = std::max(0.05f, pitch); v.pan = std::max(-1.0f, std::min(1.0f, pan));
    v.loop = loop; v.delay = delay;
    log_event("play", v);
    s_voices.push_back(std::move(v));
    return s_voices.back().id;
}

int Audio_PlayPCM(const short* pcm, int frames, int channels, int rate, float volume) {
    if (!s_inited || !pcm || frames <= 0 || channels < 1) return 0;
    auto buf = std::make_shared<Buffer>();
    buf->pcm.assign(pcm, pcm + (size_t)frames * channels);
    buf->channels = channels; buf->rate = rate; buf->frames = frames; buf->ready = true;
    Lock l;
    Voice v;
    v.id = s_next_id++;
    v.buf = buf;
    v.name = "video"; v.channel = "video";
    v.volume = volume;
    v.paused = true;
    s_voices.push_back(std::move(v));
    return s_voices.back().id;
}

double Audio_Position(int id) {
    if (!s_inited) return -1.0;
    Lock l;
    Voice* v = find_voice(id);
    return (v && v->buf && v->buf->rate > 0) ? v->pos / (double)v->buf->rate : -1.0;
}

void Audio_Stop(int id, float fade_seconds) {
    if (!s_inited) return;
    Lock l;
    Voice* v = find_voice(id);
    if (!v) return;
    log_event("stop", *v);
    if (fade_seconds > 0.0f) {
        v->fade_target = 0.0f;
        v->fade_rate = v->fade / fade_seconds;
        v->stop_at_fade_end = true;
    } else {
        v->dead = true;
        v->stop_at_fade_end = true;   // suppresses the "end" log line
    }
}

void Audio_Pause(int id) {
    if (!s_inited) return;
    Lock l;
    if (Voice* v = find_voice(id)) { if (!v->paused) log_event("pause", *v); v->paused = true; }
}

void Audio_Resume(int id) {
    if (!s_inited) return;
    Lock l;
    if (Voice* v = find_voice(id)) { if (v->paused) log_event("resume", *v); v->paused = false; }
}

bool Audio_IsActive(int id) {
    if (!s_inited) return false;
    Lock l;
    return find_voice(id) != nullptr;
}

void Audio_SetMasterVolume(float v) { s_master = std::max(0.0f, v); }
void Audio_SetMuted(bool m) { s_muted = m; }
// (under the mixer's lock: mix_locked reads them while it mixes)
void Audio_SetMusicVolume(float v) { Lock l; s_music_volume = std::min(1.0f, std::max(0.0f, v)); }
void Audio_SetSfxVolume(float v) { Lock l; s_sfx_volume = std::min(1.0f, std::max(0.0f, v)); }

void Audio_Register(lua_State* L) {
    lua_register(L, "__Audio_Play", l_Play);
    lua_register(L, "__Audio_Stop", l_Stop);
    lua_register(L, "__Audio_Pause", l_Pause);
    lua_register(L, "__Audio_Resume", l_Resume);
    lua_register(L, "__Audio_State", l_State);
    lua_register(L, "__Audio_SetParams", l_SetParams);
    lua_register(L, "__Audio_Fade", l_Fade);
    lua_register(L, "__Audio_Duration", l_Duration);
    lua_register(L, "__Audio_Time", l_Time);
    lua_register(L, "__Audio_SetTime", l_SetTime);
    lua_register(L, "__Audio_SetMaster", l_SetMaster);
    lua_register(L, "__Audio_GetMaster", l_GetMaster);
    lua_register(L, "__Audio_Mute", l_Mute);
    lua_register(L, "__Audio_IsMuted", l_IsMuted);
}
