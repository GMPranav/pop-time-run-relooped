// Video (Windows only): Windows Media Foundation decodes the file, the picture goes to a GL texture and the sound to an SDL audio device.
// Offered to Lua as __Video_Open / Play / Pause / Stop / Update / State / Finished.

#include "video_player.h"
#include "lua_include.h"
#include <cstring>

#ifdef _WIN32
#include "log.h"
#include "lua_include.h"
#include "vfs.h"
#include "render/texture_manager.h"

#include <SDL.h>
#include <windows.h>
#include <GL/gl.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>

#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#ifndef GL_BGRA
#define GL_BGRA 0x80E1
#endif

namespace {

enum class State { Stopped, Playing, Paused };

struct Player {
    bool open = false;
    IMFSourceReader* reader = nullptr;
    int width = 0, height = 0;
    LONG stride = 0;                 // bytes per row, negative: bottom-up
    double duration = 0.0;
    double clock = 0.0;              // seconds of media time presented
    State state = State::Stopped;
    bool finished_pending = false;   // set when the end was reached, consumed by Video_Finished
    bool video_eof = false, audio_eof = false;
    bool have_audio = false;
    SDL_AudioDeviceID audio_dev = 0;
    uint64_t audio_bytes_queued = 0;
    int audio_rate = 44100, audio_channels = 2;
    // next decoded video frame waiting for its presentation time
    std::vector<uint8_t> pending;
    double pending_ts = 0.0;
    bool have_pending = false;
    GLuint tex = 0;
    std::vector<uint8_t> rgba;
};

Player g;
bool g_mf_started = false;

void release_reader() {
    if (g.reader) { g.reader->Release(); g.reader = nullptr; }
}

void close_player() {
    if (g.audio_dev) { SDL_CloseAudioDevice(g.audio_dev); g.audio_dev = 0; }
    release_reader();
    g.open = false;
    g.state = State::Stopped;
    g.have_pending = false;
    g.audio_bytes_queued = 0;
}

bool read_video_frame() {
    if (g.video_eof || !g.reader) return false;
    DWORD flags = 0;
    LONGLONG ts = 0;
    IMFSample* sample = nullptr;
    HRESULT hr = g.reader->ReadSample((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &flags, &ts, &sample);
    if (FAILED(hr) || (flags & MF_SOURCE_READERF_ENDOFSTREAM)) {
        g.video_eof = true;
        if (sample) sample->Release();
        return false;
    }
    if (!sample) return true;   // stream tick / gap: try again later
    IMFMediaBuffer* buf = nullptr;
    if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buf))) {
        BYTE* data = nullptr;
        DWORD maxlen = 0, curlen = 0;
        if (SUCCEEDED(buf->Lock(&data, &maxlen, &curlen))) {
            const size_t row = (size_t)g.width * 4;
            g.pending.resize(row * g.height);
            const LONG astride = g.stride < 0 ? -g.stride : g.stride;
            for (int y = 0; y < g.height; ++y) {
                // GL texture rows run bottom-up, MF RGB32 is bottom-up when the stride is negative
                const int src_row = g.stride < 0 ? (g.height - 1 - y) : y;
                const int dst_row = g.height - 1 - y;
                if ((size_t)(src_row + 1) * astride <= curlen) {
                    uint8_t* dst = &g.pending[(size_t)dst_row * row];
                    std::memcpy(dst, data + (size_t)src_row * astride, row);
                    // alpha of RGB32 frames is undefined (usually 0); the quad is alpha-blended
                    for (size_t x = 3; x < row; x += 4) dst[x] = 255;
                }
            }
            buf->Unlock();
            g.pending_ts = (double)ts / 1e7;
            g.have_pending = true;
        }
        buf->Release();
    }
    sample->Release();
    return true;
}

void read_audio(double max_ahead_seconds) {
    if (!g.have_audio || g.audio_eof || !g.reader || !g.audio_dev) return;
    const double bytes_per_sec = (double)g.audio_rate * g.audio_channels * 2;
    int guard = 0;
    while (SDL_GetQueuedAudioSize(g.audio_dev) < (Uint32)(max_ahead_seconds * bytes_per_sec) && guard++ < 16) {
        DWORD flags = 0;
        IMFSample* sample = nullptr;
        HRESULT hr = g.reader->ReadSample((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, nullptr, &flags, nullptr, &sample);
        if (FAILED(hr) || (flags & MF_SOURCE_READERF_ENDOFSTREAM)) {
            g.audio_eof = true;
            if (sample) sample->Release();
            return;
        }
        if (!sample) continue;
        IMFMediaBuffer* buf = nullptr;
        if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buf))) {
            BYTE* data = nullptr;
            DWORD maxlen = 0, curlen = 0;
            if (SUCCEEDED(buf->Lock(&data, &maxlen, &curlen))) {
                SDL_QueueAudio(g.audio_dev, data, curlen);
                g.audio_bytes_queued += curlen;
                buf->Unlock();
            }
            buf->Release();
        }
        sample->Release();
    }
}

void upload_pending() {
    if (!g.have_pending) return;
    if (!g.tex) {
        glGenTextures(1, &g.tex);
        glBindTexture(GL_TEXTURE_2D, g.tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, g.width, g.height, 0, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
        TextureManager_Register("video_ext_tex", g.tex, g.width, g.height);
    }
    glBindTexture(GL_TEXTURE_2D, g.tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, g.width, g.height, GL_BGRA, GL_UNSIGNED_BYTE, g.pending.data());
    // alpha of RGB32 frames is undefined; force opaque in the shader path by using the colour only
    g.have_pending = false;
    static int n = 0;
    if (++n % 20 == 1) {
        unsigned long sum = 0; unsigned mx = 0;
        for (size_t i = 0; i < g.pending.size(); i += 4) { unsigned v = g.pending[i] + g.pending[i+1] + g.pending[i+2]; sum += v; if (v > mx) mx = v; }
        if (Log_Verbose()) std::cout << "[VIDEO] frame#" << n << " ts=" << g.pending_ts << " clock=" << g.clock << " mean=" << sum / (g.pending.size() / 4) << " max=" << mx << std::endl;
    }
}

// __Video_Open(fileName) -> duration (seconds) or nil
int l_Open(lua_State* L) {
    std::string name = luaL_checkstring(L, 1);
    close_player();
    std::string path;
    if (!VFS_FindFile(name, path) && !VFS_Resolve(name, path)) {
        std::cout << "[VIDEO] file not found: " << name << std::endl;
        lua_pushnil(L);
        return 1;
    }
    if (!g_mf_started) {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_FULL))) { lua_pushnil(L); return 1; }
        g_mf_started = true;
    }
    IMFAttributes* attrs = nullptr;
    MFCreateAttributes(&attrs, 1);
    if (attrs) attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
    std::wstring wpath(path.begin(), path.end());
    HRESULT hr = MFCreateSourceReaderFromURL(wpath.c_str(), attrs, &g.reader);
    if (attrs) attrs->Release();
    if (FAILED(hr) || !g.reader) {
        std::cout << "[VIDEO] cannot open " << path << " (hr=0x" << std::hex << hr << std::dec << ")" << std::endl;
        lua_pushnil(L);
        return 1;
    }
    // video as RGB32
    IMFMediaType* vt = nullptr;
    MFCreateMediaType(&vt);
    vt->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    vt->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
    hr = g.reader->SetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, vt);
    vt->Release();
    if (FAILED(hr)) { release_reader(); lua_pushnil(L); return 1; }
    IMFMediaType* cur = nullptr;
    if (SUCCEEDED(g.reader->GetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, &cur))) {
        UINT32 w = 0, h = 0;
        MFGetAttributeSize(cur, MF_MT_FRAME_SIZE, &w, &h);
        g.width = (int)w; g.height = (int)h;
        UINT32 st = 0;
        if (SUCCEEDED(cur->GetUINT32(MF_MT_DEFAULT_STRIDE, &st))) g.stride = (LONG)(INT32)st; else g.stride = (LONG)w * 4;
        cur->Release();
    }
    g.reader->SetStreamSelection((DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
    g.reader->SetStreamSelection((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);
    // audio as 16 bit PCM
    g.have_audio = false;
    IMFMediaType* at = nullptr;
    MFCreateMediaType(&at);
    at->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    at->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
    at->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    at->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
    at->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, 44100);
    if (SUCCEEDED(g.reader->SetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, at))) {
        g.reader->SetStreamSelection((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE);
        g.have_audio = true;
    }
    at->Release();
    if (g.have_audio) {
        if (!SDL_WasInit(SDL_INIT_AUDIO)) SDL_InitSubSystem(SDL_INIT_AUDIO);
        SDL_AudioSpec want, have;
        SDL_zero(want);
        want.freq = 44100; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 2048;
        g.audio_dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
        if (g.audio_dev) {
            g.audio_rate = have.freq; g.audio_channels = have.channels;
            SDL_PauseAudioDevice(g.audio_dev, 1);
        } else {
            g.have_audio = false;
            std::cout << "[VIDEO] no audio device: " << SDL_GetError() << std::endl;
        }
    }
    PROPVARIANT var;
    PropVariantInit(&var);
    g.duration = 0.0;
    if (SUCCEEDED(g.reader->GetPresentationAttribute((DWORD)MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &var)) && var.vt == VT_UI8)
        g.duration = (double)var.uhVal.QuadPart / 1e7;
    PropVariantClear(&var);
    g.open = true;
    g.clock = 0.0;
    g.video_eof = g.audio_eof = false;
    g.have_pending = false;
    g.finished_pending = false;
    g.state = State::Stopped;
    std::cout << "[VIDEO] opened " << path << " " << g.width << "x" << g.height << " " << g.duration << "s audio=" << g.have_audio << std::endl;
    lua_pushnumber(L, g.duration);
    return 1;
}

int l_Play(lua_State*) {
    if (!g.open) return 0;
    if (g.state != State::Playing) {
        g.state = State::Playing;
        if (g.audio_dev) SDL_PauseAudioDevice(g.audio_dev, 0);
    }
    return 0;
}

int l_Pause(lua_State*) {
    if (g.open && g.state == State::Playing) {
        g.state = State::Paused;
        if (g.audio_dev) SDL_PauseAudioDevice(g.audio_dev, 1);
    }
    return 0;
}

int l_Stop(lua_State*) {
    if (g.open) {
        g.state = State::Stopped;
        if (g.audio_dev) { SDL_PauseAudioDevice(g.audio_dev, 1); SDL_ClearQueuedAudio(g.audio_dev); }
    }
    return 0;
}

int l_Close(lua_State*) { close_player(); return 0; }

// __Video_Update(dt): decode what is due, upload the frame, detect the end
int l_Update(lua_State* L) {
    const double dt = luaL_optnumber(L, 1, 0.0);
    if (!g.open || g.state != State::Playing) return 0;
    if (g.have_audio && g.audio_dev) {
        read_audio(0.5);
        // audio clock: bytes handed to the device minus what is still queued
        const double bps = (double)g.audio_rate * g.audio_channels * 2;
        const double played = ((double)g.audio_bytes_queued - (double)SDL_GetQueuedAudioSize(g.audio_dev)) / bps;
        if (played > 0.0 && !(g.audio_eof && SDL_GetQueuedAudioSize(g.audio_dev) == 0)) g.clock = played; else g.clock += dt;
    } else {
        g.clock += dt;
    }
    // present every frame whose time has come (the newest one wins)
    int guard = 0;
    for (;;) {
        if (!g.have_pending && !g.video_eof) {
            if (!read_video_frame()) break;
            if (!g.have_pending) continue;
        }
        if (!g.have_pending) break;
        if (g.pending_ts <= g.clock) {
            upload_pending();
            if (++guard > 8) break;
            continue;
        }
        break;
    }
    const bool audio_done = !g.have_audio || (g.audio_eof && SDL_GetQueuedAudioSize(g.audio_dev) == 0);
    if (g.video_eof && !g.have_pending && audio_done) {
        g.state = State::Stopped;
        g.finished_pending = true;
        if (g.audio_dev) SDL_PauseAudioDevice(g.audio_dev, 1);
    } else if (g.duration > 0.0 && g.clock > g.duration + 1.0) {
        g.state = State::Stopped;
        g.finished_pending = true;
    }
    return 0;
}

int l_Time(lua_State* L) { lua_pushnumber(L, g.clock); return 1; }
int l_Duration(lua_State* L) { lua_pushnumber(L, g.duration); return 1; }
int l_State(lua_State* L) {
    lua_pushstring(L, g.state == State::Playing ? "StatePlaying" : g.state == State::Paused ? "StatePaused" : "StateStopped");
    return 1;
}
int l_Finished(lua_State* L) {
    const bool f = g.finished_pending;
    g.finished_pending = false;
    lua_pushboolean(L, f);
    return 1;
}

} // namespace

void Video_Register(lua_State* L) {
    lua_register(L, "__Video_Open", l_Open);
    lua_register(L, "__Video_Play", l_Play);
    lua_register(L, "__Video_Pause", l_Pause);
    lua_register(L, "__Video_Stop", l_Stop);
    lua_register(L, "__Video_Close", l_Close);
    lua_register(L, "__Video_Update", l_Update);
    lua_register(L, "__Video_Time", l_Time);
    lua_register(L, "__Video_Duration", l_Duration);
    lua_register(L, "__Video_State", l_State);
    lua_register(L, "__Video_Finished", l_Finished);
}

void Video_Shutdown() {
    close_player();
    if (g.tex) { glDeleteTextures(1, &g.tex); g.tex = 0; }
    if (g_mf_started) { MFShutdown(); g_mf_started = false; }
}

#else  // Android: the NDK's media codecs (AMediaExtractor / AMediaCodec); the picture is converted to RGBA on the CPU, the sound goes through SDL

#include "log.h"
#include "vfs.h"
#include "render/texture_manager.h"
#include "audio/audio.h"

#include <SDL.h>
#include <GL/gl.h>
#include <fcntl.h>
#include <unistd.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <media/NdkMediaFormat.h>

#include <iostream>
#include <string>
#include <vector>
void LuaHost_TimedRegister(struct lua_State* L, const char* name, int (*fn)(struct lua_State*));
#undef lua_register
#define lua_register(L, n, f) LuaHost_TimedRegister(L, n, f)

namespace {

enum class State { Stopped, Playing, Paused };

struct Stream {
    AMediaExtractor* ex = nullptr;
    AMediaCodec* codec = nullptr;
    int track = -1;
    bool input_eos = false;
};

struct Player {
    bool open = false;
    int fd = -1, fd_audio = -1;
    Stream video, audio;
    int width = 0, height = 0, stride = 0, slice = 0, color = 21;
    int crop_l = 0, crop_t = 0;
    double duration = 0.0, clock = 0.0;
    State state = State::Stopped;
    bool finished_pending = false, video_eof = false;
    int audio_voice = 0;                     // the sound track plays as a voice of the game's mixer (SDL has one audio device on Android)
    std::vector<int16_t> audio_pcm;
    int audio_rate = 44100, audio_channels = 2;
    std::vector<uint8_t> pending;   // RGBA, GL row order (bottom row first)
    double pending_ts = 0.0;
    bool have_pending = false;
    GLuint tex = 0;
};

Player g;

void close_stream(Stream& s) {
    if (s.codec) { AMediaCodec_stop(s.codec); AMediaCodec_delete(s.codec); }
    if (s.ex) AMediaExtractor_delete(s.ex);
    s = Stream();
}

void close_player() {
    if (g.audio_voice) { Audio_Stop(g.audio_voice); g.audio_voice = 0; }
    g.audio_pcm.clear();
    close_stream(g.video);
    close_stream(g.audio);
    if (g.fd >= 0) close(g.fd);
    if (g.fd_audio >= 0) close(g.fd_audio);
    g.fd = g.fd_audio = -1;
    g.open = false;
    g.state = State::Stopped;
    g.have_pending = false;
}

// the extractor of one file descriptor with the first track of a kind selected, and the decoder for it
bool open_stream(Stream& s, int fd, off_t size, const char* kind, AMediaFormat** format_out) {
    s.ex = AMediaExtractor_new();
    if (AMediaExtractor_setDataSourceFd(s.ex, fd, 0, size) != AMEDIA_OK) return false;
    const size_t n = AMediaExtractor_getTrackCount(s.ex);
    for (size_t i = 0; i < n; ++i) {
        AMediaFormat* f = AMediaExtractor_getTrackFormat(s.ex, i);
        const char* mime = nullptr;
        if (AMediaFormat_getString(f, AMEDIAFORMAT_KEY_MIME, &mime) && mime && std::strncmp(mime, kind, std::strlen(kind)) == 0) {
            s.track = (int)i;
            AMediaExtractor_selectTrack(s.ex, i);
            s.codec = AMediaCodec_createDecoderByType(mime);
            if (!s.codec || AMediaCodec_configure(s.codec, f, nullptr, nullptr, 0) != AMEDIA_OK || AMediaCodec_start(s.codec) != AMEDIA_OK) {
                AMediaFormat_delete(f);
                return false;
            }
            *format_out = f;
            return true;
        }
        AMediaFormat_delete(f);
    }
    return false;
}

// feeds the decoder of `s` with what its extractor has (up to a few buffers per call)
void feed(Stream& s) {
    for (int guard = 0; guard < 16 && !s.input_eos; ++guard) {
        const ssize_t idx = AMediaCodec_dequeueInputBuffer(s.codec, 0);
        if (idx < 0) return;
        if (AMediaExtractor_getSampleTrackIndex(s.ex) < 0) {
            AMediaCodec_queueInputBuffer(s.codec, (size_t)idx, 0, 0, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
            s.input_eos = true;
            return;
        }
        size_t cap = 0;
        uint8_t* buf = AMediaCodec_getInputBuffer(s.codec, (size_t)idx, &cap);
        const ssize_t sz = buf ? AMediaExtractor_readSampleData(s.ex, buf, cap) : -1;
        const int64_t t = AMediaExtractor_getSampleTime(s.ex);
        AMediaCodec_queueInputBuffer(s.codec, (size_t)idx, 0, sz > 0 ? (size_t)sz : 0, t < 0 ? 0 : (uint64_t)t, sz > 0 ? 0 : AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
        if (sz <= 0) s.input_eos = true;
        AMediaExtractor_advance(s.ex);
    }
}

void read_video_format(AMediaFormat* f) {
    int32_t v = 0;
    if (AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_WIDTH, &v)) g.width = v;
    if (AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_HEIGHT, &v)) g.height = v;
    g.stride = AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_STRIDE, &v) ? v : g.width;
    g.slice = AMediaFormat_getInt32(f, "slice-height", &v) && v >= g.height ? v : g.height;
    if (AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_COLOR_FORMAT, &v)) g.color = v;
    int32_t l = 0, t = 0, r = 0, bt = 0;
    if (AMediaFormat_getInt32(f, "crop-left", &l) && AMediaFormat_getInt32(f, "crop-top", &t) && AMediaFormat_getInt32(f, "crop-right", &r) && AMediaFormat_getInt32(f, "crop-bottom", &bt)) {
        g.crop_l = l; g.crop_t = t;
        g.width = r - l + 1; g.height = bt - t + 1;
    }
}

inline uint8_t clamp8(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

// BT.709, limited range; semi-planar (NV12, the usual hardware layout; "flexible" is that too in practice) or planar (I420)
void convert_frame(const uint8_t* data, size_t size) {
    const int w = g.width, h = g.height, st = g.stride, sl = g.slice;
    const bool planar = (g.color == 19);
    const uint8_t* yp = data;
    const uint8_t* up = data + (size_t)st * sl;
    const uint8_t* vp = planar ? up + (size_t)(st / 2) * (sl / 2) : up + 1;
    if ((size_t)st * sl * 3 / 2 > size) return;
    g.pending.resize((size_t)w * h * 4);
    for (int y = 0; y < h; ++y) {
        uint8_t* dst = &g.pending[(size_t)(h - 1 - y) * w * 4];   // GL texture rows run bottom-up
        const uint8_t* yr = yp + (size_t)(y + g.crop_t) * st + g.crop_l;
        const int cy = (y + g.crop_t) / 2, cx0 = g.crop_l / 2;
        for (int x = 0; x < w; ++x) {
            const int cx = cx0 + x / 2;
            int U, V;
            if (planar) { U = up[(size_t)cy * (st / 2) + cx]; V = vp[(size_t)cy * (st / 2) + cx]; }
            else { U = up[(size_t)cy * st + cx * 2]; V = vp[(size_t)cy * st + cx * 2]; }
            const int Y = (yr[x] - 16) * 298;
            const int d = U - 128, e = V - 128;
            dst[x * 4 + 0] = clamp8((Y + 459 * e + 128) >> 8);
            dst[x * 4 + 1] = clamp8((Y - 55 * d - 136 * e + 128) >> 8);
            dst[x * 4 + 2] = clamp8((Y + 541 * d + 128) >> 8);
            dst[x * 4 + 3] = 255;
        }
    }
}

// decodes the next video frame into `pending` when there is none yet
void read_video_frame() {
    if (g.video_eof || g.have_pending || !g.video.codec) return;
    feed(g.video);
    for (int guard = 0; guard < 8; ++guard) {
        AMediaCodecBufferInfo info;
        const ssize_t o = AMediaCodec_dequeueOutputBuffer(g.video.codec, &info, 0);
        if (o == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
            AMediaFormat* f = AMediaCodec_getOutputFormat(g.video.codec);
            read_video_format(f);
            AMediaFormat_delete(f);
            continue;
        }
        if (o < 0) return;   // nothing ready yet (or the buffers changed): next call
        if (info.size > 0) {
            size_t cap = 0;
            const uint8_t* data = AMediaCodec_getOutputBuffer(g.video.codec, (size_t)o, &cap);
            if (data) {
                convert_frame(data + info.offset, (size_t)info.size);
                g.pending_ts = (double)info.presentationTimeUs / 1e6;
                g.have_pending = true;
            }
        }
        if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) g.video_eof = true;
        AMediaCodec_releaseOutputBuffer(g.video.codec, (size_t)o, false);
        if (g.have_pending) return;
    }
}

// decodes the whole sound track (16 bit PCM) into memory; it plays through the game's mixer
void decode_all_audio() {
    bool done = false;
    for (int iterations = 0; !done && iterations < 20000; ++iterations) {
        feed(g.audio);
        AMediaCodecBufferInfo info;
        const ssize_t o = AMediaCodec_dequeueOutputBuffer(g.audio.codec, &info, 2000);
        if (o == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
            AMediaFormat* f = AMediaCodec_getOutputFormat(g.audio.codec);
            int32_t v = 0;
            if (AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_SAMPLE_RATE, &v)) g.audio_rate = v;
            if (AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_CHANNEL_COUNT, &v)) g.audio_channels = v;
            AMediaFormat_delete(f);
            continue;
        }
        if (o < 0) continue;
        if (info.size > 0) {
            size_t cap = 0;
            const uint8_t* data = AMediaCodec_getOutputBuffer(g.audio.codec, (size_t)o, &cap);
            if (data) {
                const int16_t* s = (const int16_t*)(data + info.offset);
                g.audio_pcm.insert(g.audio_pcm.end(), s, s + info.size / 2);
            }
        }
        if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) done = true;
        AMediaCodec_releaseOutputBuffer(g.audio.codec, (size_t)o, false);
    }
}

void upload_pending() {
    if (!g.have_pending) return;
    if (!g.tex) {
        glGenTextures(1, &g.tex);
        glBindTexture(GL_TEXTURE_2D, g.tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, g.width, g.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        TextureManager_Register("video_ext_tex", g.tex, g.width, g.height);
    }
    glBindTexture(GL_TEXTURE_2D, g.tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, g.width, g.height, GL_RGBA, GL_UNSIGNED_BYTE, g.pending.data());
    g.have_pending = false;
}

// __Video_Open(fileName) -> duration (seconds) or nil
int l_Open(lua_State* L) {
    const std::string name = luaL_checkstring(L, 1);
    close_player();
    std::string path;
    if (!VFS_FindFile(name, path) && !VFS_Resolve(name, path)) {
        std::cout << "[VIDEO] file not found: " << name << std::endl;
        lua_pushnil(L);
        return 1;
    }
    g.fd = ::open(path.c_str(), O_RDONLY);
    g.fd_audio = ::open(path.c_str(), O_RDONLY);
    if (g.fd < 0 || g.fd_audio < 0) { close_player(); lua_pushnil(L); return 1; }
    const off_t size = lseek(g.fd, 0, SEEK_END);
    lseek(g.fd, 0, SEEK_SET);
    AMediaFormat* vf = nullptr;
    AMediaFormat* af = nullptr;
    if (!open_stream(g.video, g.fd, size, "video/", &vf)) { close_player(); lua_pushnil(L); return 1; }
    read_video_format(vf);
    int64_t us = 0;
    g.duration = AMediaFormat_getInt64(vf, AMEDIAFORMAT_KEY_DURATION, &us) ? (double)us / 1e6 : 0.0;
    AMediaFormat_delete(vf);
    if (open_stream(g.audio, g.fd_audio, size, "audio/", &af)) {
        AMediaFormat_delete(af);
        decode_all_audio();
        std::cout << "[VIDEO] sound track decoded: " << g.audio_pcm.size() * 2 << " bytes, " << g.audio_rate << " Hz, " << g.audio_channels << " ch" << std::endl;
    } else {
        std::cout << "[VIDEO] no sound track decoder" << std::endl;
    }
    g.open = true;
    g.clock = 0.0;
    g.video_eof = false;
    g.have_pending = false;
    g.finished_pending = false;
    g.state = State::Stopped;
    std::cout << "[VIDEO] opened " << path << " " << g.width << "x" << g.height << " " << g.duration << "s audio=" << (!g.audio_pcm.empty()) << std::endl;
    lua_pushnumber(L, g.duration);
    return 1;
}

int l_Play(lua_State*) {
    if (g.open && g.state != State::Playing) {
        g.state = State::Playing;
        if (!g.audio_voice && !g.audio_pcm.empty())
            g.audio_voice = Audio_PlayPCM(g.audio_pcm.data(), (int)(g.audio_pcm.size() / (size_t)g.audio_channels), g.audio_channels, g.audio_rate, 1.0f);
        if (g.audio_voice) Audio_Resume(g.audio_voice);
    }
    return 0;
}
int l_Pause(lua_State*) {
    if (g.open && g.state == State::Playing) {
        g.state = State::Paused;
        if (g.audio_voice) Audio_Pause(g.audio_voice);
    }
    return 0;
}
int l_Stop(lua_State*) {
    if (g.open) {
        g.state = State::Stopped;
        if (g.audio_voice) { Audio_Stop(g.audio_voice); g.audio_voice = 0; }
    }
    return 0;
}
int l_Close(lua_State*) { close_player(); return 0; }

int l_Update(lua_State* L) {
    const double dt = luaL_optnumber(L, 1, 0.0);
    if (!g.open || g.state != State::Playing) return 0;
    const double voice_pos = g.audio_voice ? Audio_Position(g.audio_voice) : -1.0;
    if (voice_pos >= 0.0) g.clock = voice_pos;   // audio clock
    else g.clock += dt;
    for (int guard = 0; guard < 8; ++guard) {
        if (!g.have_pending) read_video_frame();
        if (!g.have_pending || g.pending_ts > g.clock) break;
        upload_pending();
    }
    const bool audio_done = !g.audio_voice || voice_pos < 0.0;
    if (g.video_eof && !g.have_pending && audio_done) {
        g.state = State::Stopped;
        g.finished_pending = true;
        g.audio_voice = 0;
    } else if (g.duration > 0.0 && g.clock > g.duration + 1.0) {
        g.state = State::Stopped;
        g.finished_pending = true;
    }
    return 0;
}

int l_Time(lua_State* L) { lua_pushnumber(L, g.clock); return 1; }
int l_Duration(lua_State* L) { lua_pushnumber(L, g.duration); return 1; }
int l_State(lua_State* L) {
    lua_pushstring(L, g.state == State::Playing ? "StatePlaying" : g.state == State::Paused ? "StatePaused" : "StateStopped");
    return 1;
}
int l_Finished(lua_State* L) {
    const bool f = g.finished_pending;
    g.finished_pending = false;
    lua_pushboolean(L, f);
    return 1;
}

}  // namespace

void Video_Register(lua_State* L) {
    lua_register(L, "__Video_Open", l_Open);
    lua_register(L, "__Video_Play", l_Play);
    lua_register(L, "__Video_Pause", l_Pause);
    lua_register(L, "__Video_Stop", l_Stop);
    lua_register(L, "__Video_Close", l_Close);
    lua_register(L, "__Video_Update", l_Update);
    lua_register(L, "__Video_Time", l_Time);
    lua_register(L, "__Video_Duration", l_Duration);
    lua_register(L, "__Video_State", l_State);
    lua_register(L, "__Video_Finished", l_Finished);
}

void Video_Shutdown() {
    close_player();
    if (g.tex) { glDeleteTextures(1, &g.tex); g.tex = 0; }
}

#endif
