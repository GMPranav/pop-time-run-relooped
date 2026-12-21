// The game's entry point (main, WinMain on Windows): command line, start-up, the main loop, shutdown.
// Start-up order: command line (many --options are test and debug aids: --boot-game-at, --open-shop-at, --exec-file, --keys, --shots, --record ...),
// config, log, virtual file system, window and OpenGL, audio, then the Lua host with the game's scripts.
// Main loop, once per frame: input events -> Lua tick(s) in fixed 1/60 s steps -> render -> screenshots / video recording -> frame timing and the [PERF] log.

#include "config.h"
#include "diagnostics.h"
#include "platform_compat.h"
#include "log.h"
#include "vfs.h"
#include "lua_include.h"
#include "lua_host/lua_host.h"
#include "render/renderer/renderer.h"
#include "particles.h"
#include "postfx.h"
#include "gl_shaders.h"
#include "save_store.h"
#include "input_manager.h"
#include "pad_cursor.h"
#include "audio/audio.h"
#include "geometry_manager.h"
#include "skeletal.h"
#include <map>
#include <cmath>
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <vector>
#include <cstdio>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <chrono>
#ifdef __ANDROID__
#include <jni.h>
#endif
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

static bool s_app_in_background = false;   // Android: between the app leaving the screen and coming back

// The "Relooped Config" button of the side menu: opens the launcher (its settings) and ends the game, which the launcher starts again (PC: TimeRun_Launcher.exe
// next to the game; Android: the app is started again on its launcher settings screen).  Returns false when there is no launcher to open.
bool Game_OpenLauncher() {
#ifdef _WIN32
    char self[MAX_PATH];
    if (GetModuleFileNameA(NULL, self, MAX_PATH) == 0) return false;
    const std::filesystem::path launcher = std::filesystem::path(self).parent_path() / "TimeRun_Launcher.exe";
    std::error_code ec;
    if (!std::filesystem::exists(launcher, ec)) return false;
    HINSTANCE r = ShellExecuteA(NULL, "open", launcher.string().c_str(), NULL, launcher.parent_path().string().c_str(), SW_SHOWNORMAL);
    if ((INT_PTR)r <= 32) return false;
#elif defined(__ANDROID__)
    JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
    if (!env || !activity) return false;
    jclass cls = env->GetObjectClass(activity);
    jmethodID mid = env->GetMethodID(cls, "openLauncherSettings", "()V");
    if (!mid) return false;
    env->CallVoidMethod(activity, mid);
    return true;
#else
    return false;
#endif
    SDL_Event quit;
    SDL_zero(quit);
    quit.type = SDL_QUIT;
    SDL_PushEvent(&quit);
    return true;
}

static int s_slow_prof_stop = 0, s_slow_prof_last = -100000;   // (the Lua profile that a slow [PERF] window starts: until which frame it runs, when the last one ended)
int main(int argc, char* argv[]) {
#ifdef __ANDROID__
    // The game files, the config and the saves live in the app's folder on the shared storage (reachable with adb / a file manager)
    if (const char* ext = SDL_AndroidGetExternalStoragePath()) std::filesystem::current_path(ext);
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "Portrait");
    // no command line on Android: the options (--verbose, --frames, ...) are read from args.txt in that folder, when there is one
    std::vector<std::string> android_args{ argv[0] };
    std::vector<char*> android_argv;
    {
        std::ifstream f("args.txt");
        std::string a;
        while (f >> a) {
            if (a.rfind("TIMERUN_", 0) == 0 && a.find('=') != std::string::npos) setenv(a.substr(0, a.find('=')).c_str(), a.substr(a.find('=') + 1).c_str(), 1);   // diagnostic switches
            else android_args.push_back(a);
        }
        for (auto& s : android_args) android_argv.push_back(s.data());
        android_argv.push_back(nullptr);
        argc = (int)android_args.size();
        argv = android_argv.data();
    }
    {
        // First run: the game data is extracted from the user's IPA by the first-run screen, then the app restarts
        extern int AndroidLauncher_Run(bool settings);   // src/launcher/android_launcher.cpp
        extern int AndroidLauncher_Request();
        std::error_code ec;
        if (!std::filesystem::exists("data/extracted_PoPRunner", ec) || !std::filesystem::exists("data/extracted_Spark2Engine", ec)) return AndroidLauncher_Run(false);
        // The launcher / settings screen: from the "Settings" shortcut of the app icon, or at every start when the settings ask for it
        // (not when the app has just been restarted by that screen)
        const int request = AndroidLauncher_Request();
        g_config.load("config.ini");
        if (request == 1 || (request == 0 && g_config.show_launcher)) return AndroidLauncher_Run(true);
    }
#endif
#ifdef _WIN32
    // If launched from outside game/ folder (or double-clicked), locate game/ asset root
    char exe_path[MAX_PATH];
    if (GetModuleFileNameA(NULL, exe_path, MAX_PATH) > 0) {
        std::filesystem::path p(exe_path);
        std::filesystem::path parent1 = p.parent_path();
        std::filesystem::path parent2 = parent1.parent_path();
        if (std::filesystem::exists(parent1 / "data" / "extracted_Spark2Engine")) {
            std::filesystem::current_path(parent1);
        } else if (std::filesystem::exists(parent2 / "game" / "data" / "extracted_Spark2Engine")) {
            std::filesystem::current_path(parent2 / "game");
        } else if (std::filesystem::exists("game/data/extracted_Spark2Engine")) {
            std::filesystem::current_path("game");
        }
    }
    {
        // The game data is extracted from the user's IPA by the launcher: without it there is nothing to run
        std::error_code ec;
        if (!std::filesystem::exists("data/extracted_Spark2Engine", ec) || !std::filesystem::exists("data/extracted_PoPRunner", ec)) {
            // open the launcher (next to this exe) so the data can be extracted; an error if it is not there either
            char self[MAX_PATH];
            if (GetModuleFileNameA(NULL, self, MAX_PATH) > 0) {
                const std::filesystem::path launcher = std::filesystem::path(self).parent_path() / "TimeRun_Launcher.exe";
                if (std::filesystem::exists(launcher, ec)) {
                    std::cerr << "[INFO] game data not extracted: opening the launcher" << std::endl;
                    HINSTANCE r = ShellExecuteA(NULL, "open", launcher.string().c_str(), NULL, launcher.parent_path().string().c_str(), SW_SHOWNORMAL);
                    if ((INT_PTR)r > 32) return 0;
                }
            }
            const char* msg = "The game data has not been extracted yet, and TimeRun_Launcher.exe was not found next to the game.\n\nPut TimeRun_Launcher.exe in the same folder, choose \"Extract Game Assets\" and select your Prince of Persia: Time Run IPA.";
            std::cerr << "[FATAL] " << msg << std::endl;
            MessageBoxA(NULL, msg, "Prince of Persia: Time Run Relooped", MB_OK | MB_ICONERROR);
            return 1;
        }
    }
#endif

    int max_frames = 0;
    int tap_frame = 0;
    struct ScriptedTap { int frame; float x; float y; };
    std::vector<ScriptedTap> scripted_taps;   // --taps frame:x:y,frame:x:y,...
    int back_frame = 0;
    float tap_x = 0.5f;
    float tap_y = 0.5f;
    int boot_game_frame = 0;
    int open_shop_frame = 0;
    bool save_enabled = true;
    std::string save_path;
    int exec_frame = 0;
    int exec_count = 1;
    std::string exec_file;
    int shot_frame = 0;
    bool force_intro = false;
    bool audio_enabled = true, audio_log = false;
    bool dev_keys = false;   // --dev-keys: Enter / F5 force-start the run (skips cinematics); off by default
    bool verbose_log = false;   // --verbose: per-asset logging (textures, meshes, fonts, ...)
    bool perf_mode = false;   // --perf: fixed 1/30 s steps, no frame cap / vsync, timing summary at exit (a developer diagnostic: decided after the config is read)
    bool perf_flag = false, log_anims_flag = false, diagnostics_flag = false;   // --perf, --log-anims, --diagnostics as typed; the first two only count when the developer diagnostics are on
    std::vector<int> shot_list;   // --shots a,b,c -> shot_<frame>.bmp
    std::vector<std::pair<int, int>> scripted_keys;   // (frame, SDL keycode) from --keys
    std::string shot_name = "screenshot_test.bmp";
    // --record out.mp4: render the menu scene wide (no GUI) at a fixed 60 steps/s and pipe it to ffmpeg
    bool no_enhancements = false;
    bool scan_anims = false;      // --scan-anims: decode every animation on its skeleton and report the ones that fail
    bool scan_geometry = false;   // --scan-geometry: report meshes with UVs that wrapped (developer aid)
    std::string record_path, ffmpeg_path = "ffmpeg";
    int rec_w = 1920, rec_h = 1080, rec_from = 400;
    int fit_override = -1, window_override_w = 0, window_override_h = 0;
    double rec_seconds = 30.0;
    float rec_zoom = 1.0f, rec_cx = 0.0f, rec_cy = 0.0f;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            max_frames = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--tap-at") == 0 && i + 1 < argc) {
            tap_frame = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--back-at") == 0 && i + 1 < argc) {
            back_frame = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--boot-game-at") == 0 && i + 1 < argc) {
            boot_game_frame = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--open-shop-at") == 0 && i + 1 < argc) {
            open_shop_frame = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--exec-at") == 0 && i + 1 < argc) {
            exec_frame = atoi(argv[++i]);   // run a Lua file inside the game state at this frame (debug aid)
        } else if (strcmp(argv[i], "--dev-keys") == 0) {
            dev_keys = true;
        } else if (strcmp(argv[i], "--verbose") == 0) {
            verbose_log = true;
        } else if (strcmp(argv[i], "--no-audio") == 0) {
            audio_enabled = false;   // no output device; sounds still run on a virtual clock
        } else if (strcmp(argv[i], "--audio-log") == 0) {
            audio_log = true;        // print every sound event (play/stop/end) to stdout
        } else if (strcmp(argv[i], "--no-shaders") == 0) {
            GLShaders_SetEnabled(false);            // debug aid: fixed-function fallback for 3D meshes
        } else if (strcmp(argv[i], "--fit") == 0) {
            fit_override = 1;                                   // the 3D scene fills the window (see Renderer_SetScreenFit)
        } else if (strcmp(argv[i], "--no-fit") == 0) {
            fit_override = 0;
        } else if (strcmp(argv[i], "--window") == 0 && i + 1 < argc) {
            sscanf(argv[++i], "%dx%d", &window_override_w, &window_override_h);   // test aid: a window of this size (any aspect)
        } else if (strcmp(argv[i], "--no-postfx") == 0) {
            PostFX_SetEnabled(false);               // debug aid: skip colour grading / bloom
        } else if (strcmp(argv[i], "--no-particles") == 0) {
            Particles_SetEnabled(false);            // debug aid
        } else if (strcmp(argv[i], "--hide-mesh") == 0 && i + 1 < argc) {
            Renderer_SetDebugHideList(argv[++i]);   // debug aid, see renderer.h
        } else if (strcmp(argv[i], "--exec-count") == 0 && i + 1 < argc) {
            exec_count = atoi(argv[++i]);   // run the exec file on this many consecutive frames
        } else if (strcmp(argv[i], "--exec-file") == 0 && i + 1 < argc) {
            exec_file = argv[++i];
        } else if (strcmp(argv[i], "--shots") == 0 && i + 1 < argc) {
            std::string spec = argv[++i];
            size_t pos = 0;
            while (pos < spec.size()) {
                size_t comma = spec.find(',', pos);
                if (comma == std::string::npos) comma = spec.size();
                shot_list.push_back(atoi(spec.substr(pos, comma - pos).c_str()));
                pos = comma + 1;
            }
        } else if (strcmp(argv[i], "--perf") == 0) {
            perf_flag = true;
        } else if (strcmp(argv[i], "--taps") == 0 && i + 1 < argc) {
            // Debug aid: several simulated taps, "frame:x:y" separated by commas (x, y in 0..1).
            std::string list = argv[++i];
            size_t pos = 0;
            while (pos < list.size()) {
                size_t end = list.find(',', pos);
                if (end == std::string::npos) end = list.size();
                int f = 0; float x = 0.5f, y = 0.5f;
                if (sscanf(list.substr(pos, end - pos).c_str(), "%d:%f:%f", &f, &x, &y) == 3) scripted_taps.push_back({ f, x, y });
                pos = end + 1;
            }
        } else if (strcmp(argv[i], "--log-anims") == 0) {
            log_anims_flag = true;       // developer aid: log every animation played (name, length, speed, steps)
        } else if (strcmp(argv[i], "--no-save") == 0) {
            save_enabled = false;                   // development: in-memory save, no intro/tutorial
        } else if (strcmp(argv[i], "--save-file") == 0 && i + 1 < argc) {
            save_path = argv[++i];
        } else if (strcmp(argv[i], "--force-intro") == 0) {
            LuaHost_SetForceIntro(true);   // play the first-run intro video
            force_intro = true;
        } else if (strcmp(argv[i], "--keys") == 0 && i + 1 < argc) {
            // "frame:key,frame:key" with key in a (left) d (right) w (jump) s (slide): scripted input for tests
            std::string spec = argv[++i];
            size_t pos = 0;
            while (pos < spec.size()) {
                size_t comma = spec.find(',', pos);
                if (comma == std::string::npos) comma = spec.size();
                std::string item = spec.substr(pos, comma - pos);
                size_t colon = item.find(':');
                if (colon != std::string::npos && colon + 1 < item.size()) {
                    scripted_keys.push_back({ atoi(item.substr(0, colon).c_str()), (int)item[colon + 1] });
                }
                pos = comma + 1;
            }
        } else if (strcmp(argv[i], "--no-enhancements") == 0) {
            no_enhancements = true;              // switch the Dahaka lightning mod off for this run (docs/MODS.md)
        } else if (strcmp(argv[i], "--diagnostics") == 0) {
            diagnostics_flag = true;             // developer diagnostics in a release build (src/diagnostics.h)
        } else if (strcmp(argv[i], "--scan-anims") == 0) {
            scan_anims = true;
        } else if (strcmp(argv[i], "--scan-geometry") == 0) {
            scan_geometry = true;
        } else if (strcmp(argv[i], "--record") == 0 && i + 1 < argc) {
            record_path = argv[++i];
        } else if (strcmp(argv[i], "--record-size") == 0 && i + 1 < argc) {
            sscanf(argv[++i], "%dx%d", &rec_w, &rec_h);
        } else if (strcmp(argv[i], "--record-from") == 0 && i + 1 < argc) {
            rec_from = atoi(argv[++i]);          // first frame written (the scene needs a moment to settle)
        } else if (strcmp(argv[i], "--record-seconds") == 0 && i + 1 < argc) {
            rec_seconds = atof(argv[++i]);
        } else if (strcmp(argv[i], "--record-zoom") == 0 && i + 1 < argc) {
            rec_zoom = (float)atof(argv[++i]);   // > 1: narrower field of view (closer on the subject)
        } else if (strcmp(argv[i], "--record-center") == 0 && i + 1 < argc) {
            sscanf(argv[++i], "%f,%f", &rec_cx, &rec_cy);   // subject position in the unzoomed view, -1..1 (y up)
        } else if (strcmp(argv[i], "--ffmpeg") == 0 && i + 1 < argc) {
            ffmpeg_path = argv[++i];
        } else if (strcmp(argv[i], "--shot-at") == 0 && i + 1 < argc) {
            shot_frame = atoi(argv[++i]);   // save an additional screenshot at this frame
        } else if (strcmp(argv[i], "--shot-name") == 0 && i + 1 < argc) {
            shot_name = argv[++i];
        } else if (strcmp(argv[i], "--tap-x") == 0 && i + 1 < argc) {
            tap_x = (float)atof(argv[++i]);
        } else if (strcmp(argv[i], "--tap-y") == 0 && i + 1 < argc) {
            tap_y = (float)atof(argv[++i]);
        }
    }

    Log_Init(argc, argv, false);
    std::cout << "=====================================================" << std::endl;
    std::cout << "   Prince of Persia: Time Run Relooped              " << std::endl;
    std::cout << "=====================================================" << std::endl;
    if (max_frames > 0) {
        std::cout << "[CONFIG] Target frame count: " << max_frames << std::endl;
    }
    if (tap_frame > 0) {
        std::cout << "[CONFIG] Scheduled test tap at frame: " << tap_frame << std::endl;
    }
    if (back_frame > 0) {
        std::cout << "[CONFIG] Scheduled test Back Key at frame: " << back_frame << std::endl;
    }
    if (boot_game_frame > 0) {
        std::cout << "[CONFIG] Scheduled boot GameProcess at frame: " << boot_game_frame << std::endl;
    }

    SaveStore_Configure(save_path.c_str(), save_enabled);
    Config_Init();
    // Developer diagnostics (src/diagnostics.h): always on in a debug build; in a release build only when the launcher setting, --diagnostics or
    // TIMERUN_DIAGNOSTICS asks for them.  Without them the developer flags and TIMERUN_* switches are ignored and the log has only the essentials.
    Diag_Set(diagnostics_flag || g_config.diagnostics);
    if (Diag_Enabled()) {
        std::cout << "[DIAG] developer diagnostics are on ("
#if TIMERUN_DEBUG
                  << "debug build"
#else
                  << (diagnostics_flag ? "--diagnostics" : g_config.diagnostics ? "launcher / config.ini setting" : "TIMERUN_DIAGNOSTICS")
#endif
                  << ")" << std::endl;
    } else {
        verbose_log = audio_log = log_anims_flag = perf_flag = scan_anims = scan_geometry = false;
    }
    Log_SetVerbose(verbose_log || Diag_Getenv("TIMERUN_VERBOSE") != nullptr);
    LuaHost_SetLogAnims(log_anims_flag);
    Audio_SetOptions(audio_enabled, audio_log);
    perf_mode = perf_flag;
    if (perf_mode) Renderer_SetProfile(true);
    if (fit_override >= 0) g_config.screen_fit = (fit_override != 0);
    if (window_override_w > 0 && window_override_h > 0) { g_config.window_width = window_override_w; g_config.window_height = window_override_h; }
    if (no_enhancements) g_config.mod_dahaka_lightning = false;   // (the flag predates the mod: original behaviour for the one fix that was an "enhancement")
    if (g_config.mod_dahaka_lightning) {
        std::cout << "[MOD] DahakaLightningDepth: Dahaka's right hand is drawn in front of the home screen lightning (docs/MODS.md)" << std::endl;
    }
    if (g_config.mod_unlock_all_skins) {
        std::cout << "[MOD] UnlockAllSkins: every character skin and weapon is available in the shop (docs/MODS.md)" << std::endl;
    }
    if (g_config.mod_custom_skins) {
        std::cout << "[MOD] CustomSkins: the files in game/data/mods/custom_skins replace the game's own (docs/MODS.md)" << std::endl;
    }
    if (g_config.mod_quest_rings) {
        std::cout << "[MOD] QuestSweetSpotRings: a quest run shows the ring of the parkour spots of the vortex barriers, as the endless run does (docs/MODS.md)" << std::endl;
    }
    if (g_config.mod_carpet_feet) {
        std::cout << "[MOD] CarpetFollowsFeet: on the cave carpet ride the carpet is raised or lowered to meet the rider's feet (docs/MODS.md)" << std::endl;
    }
    std::cout << "[MOD] RemoveMicrotransactions (always on): the social features and the buy buttons (+) are taken out of the menus (docs/MODS.md)" << std::endl;
    const bool recording = !record_path.empty();
    if (recording) {
        g_config.window_width = rec_w;
        g_config.window_height = rec_h;
        g_config.fullscreen = false;
    }

#ifdef _WIN32
    {
        // Windows may park a process on the efficiency cores of a hybrid CPU / throttle it ("EcoQoS") when it thinks it is
        // background work (for instance when it was started from a background app): the single game thread then runs
        // twice as slowly.  The game is the foreground work, so opt out of power throttling.
        struct ProcessPowerThrottling { ULONG Version; ULONG ControlMask; ULONG StateMask; } throttling = { 1, 0x1, 0 };
        typedef BOOL (WINAPI *SetProcessInformationFn)(HANDLE, int, LPVOID, DWORD);
        if (HMODULE k32 = GetModuleHandleA("kernel32.dll")) {
            if (auto fn = (SetProcessInformationFn)GetProcAddress(k32, "SetProcessInformation"))
                fn(GetCurrentProcess(), 4 /* ProcessPowerThrottling */, &throttling, sizeof(throttling));
        }
    }
#endif

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_EVENTS) < 0) {
        std::cerr << "[FATAL] SDL_Init failed: " << SDL_GetError() << std::endl;
        return 1;
    }
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) < 0) std::cerr << "[INPUT] no game controller support: " << SDL_GetError() << std::endl;   // (not fatal: the keyboard and the touch screen still work)

    // Fit the window into the usable desktop area (screen minus taskbar and window frame).  A window
    // taller than that is resized by Windows while it opens, which looked like the window changing
    // size several times during start-up.  The aspect ratio of the configured size is kept.
    if (!g_config.fullscreen && !recording) {
        SDL_Rect usable;
        if (SDL_GetDisplayUsableBounds(0, &usable) == 0 && usable.w > 0 && usable.h > 0) {
            const int frame_h = 48;   // title bar + borders
            const int frame_w = 16;
            float sx = (float)(usable.w - frame_w) / (float)g_config.window_width;
            float sy = (float)(usable.h - frame_h) / (float)g_config.window_height;
            float scale = std::min(1.0f, std::min(sx, sy));
            if (scale < 1.0f) {
                g_config.window_width = std::max(320, (int)(g_config.window_width * scale));
                g_config.window_height = std::max(568, (int)(g_config.window_height * scale));
                std::cout << "[DISPLAY] Window fitted to usable area: " << g_config.window_width << "x" << g_config.window_height << std::endl;
            }
        }
    }

    Uint32 window_flags = SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_OPENGL;
    if (g_config.fullscreen) {
        window_flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }
    if (recording) {
        window_flags = SDL_WINDOW_HIDDEN | SDL_WINDOW_OPENGL;   // off screen: the size is the video's, not the desktop's
    }

    // Pixel format attributes must be requested before the window is created.  The original
    // shaders composite with the destination alpha (front-to-back transmittance), so the
    // default framebuffer needs an alpha channel.
    TR_SetGLVersionAttributes();
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);   // the Prince's shadow volumes
    if (g_config.antialiasing > 1) {
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, g_config.antialiasing);
    }
    PostFX_SetSamples(g_config.antialiasing);
    PostFX_SetRenderScale(g_config.render_scale);

    SDL_Window* window = SDL_CreateWindow(
        g_config.window_title.c_str(),
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        g_config.window_width,
        g_config.window_height,
        window_flags
    );

    if (!window) {
        std::cerr << "[FATAL] SDL_CreateWindow failed: " << SDL_GetError() << std::endl;
        SDL_Quit();
        return 1;
    }

    if (!Renderer_Init(window, g_config.vsync && !perf_mode && !recording)) {
        std::cerr << "[FATAL] Renderer_Init failed." << std::endl;
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    Renderer_SetWideCapture(recording, rec_zoom, rec_cx, rec_cy);
    Renderer_SetScreenFit(g_config.screen_fit && !recording);
#ifdef __ANDROID__
    SDL_GL_GetDrawableSize(window, &g_config.window_width, &g_config.window_height);   // the screen decides, not the config
#endif
    Renderer_SetViewport(g_config.window_width, g_config.window_height);

    auto t_start = std::chrono::high_resolution_clock::now();

    std::cout << "[INIT] Initializing VFS..." << std::endl;
    auto t0 = std::chrono::high_resolution_clock::now();
    VFS_EnableCustomSkins(g_config.mod_custom_skins);
    VFS_Init();
    if (scan_anims) {
        Skeletal_ScanAll("data");
        return 0;
    }
    if (scan_geometry) {
        // Every mesh in data/: triangles whose UVs span more than half the 16-bit range (a vertex wrapped at 16) and are
        // small in 3D (a legitimately tiled big quad is large) are the ones that smear the texture.
        struct Row { int tris = 0, wide = 0, small_wide = 0; };
        std::map<std::string, Row> rows;
        std::error_code ec;
        for (auto& e : std::filesystem::recursive_directory_iterator("data", ec)) {
            if (!e.is_regular_file() || e.path().extension() != ".geom_littleendian") continue;
            const std::string name = e.path().stem().string();
            if (rows.count(name)) continue;
            const GeometryData* g = GeometryManager_Get(name);
            Row& r = rows[name];
            if (!g) continue;
            for (const auto& sub : g->submeshes) {
                for (size_t t = 0; t + 2 < sub.indices.size(); t += 3) {
                    const auto& a = sub.vertices[sub.indices[t]]; const auto& b = sub.vertices[sub.indices[t + 1]]; const auto& c = sub.vertices[sub.indices[t + 2]];
                    ++r.tris;
                    const float su = std::max({ a.u, b.u, c.u }) - std::min({ a.u, b.u, c.u });
                    const float sv = std::max({ a.v, b.v, c.v }) - std::min({ a.v, b.v, c.v });
                    if (su <= 8.0f && sv <= 8.0f) continue;
                    ++r.wide;
                    auto d = [](const GeometryVertex& p, const GeometryVertex& q) { return std::sqrt((p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y) + (p.z - q.z) * (p.z - q.z)); };
                    if (std::max({ d(a, b), d(b, c), d(a, c) }) < 4.0f) ++r.small_wide;
                }
            }
        }
        int affected = 0, total = 0;
        for (const auto& kv : rows) {
            ++total;
            if (kv.second.wide == 0) continue;
            ++affected;
            std::cout << "[SCAN] " << kv.first << " tris=" << kv.second.tris << " wide=" << kv.second.wide << " wide_and_small=" << kv.second.small_wide << std::endl;
        }
        std::cout << "[SCAN] meshes=" << total << " with wide-UV triangles=" << affected << std::endl;
        return 0;
    }
    auto t1 = std::chrono::high_resolution_clock::now();
    std::cout << "[PERF] VFS_Init took: " 
              << std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count() << " ms" << std::endl;

    Audio_Init();
    Audio_SetMusicVolume(g_config.music_volume / 100.0f);   // the launcher's sliders
    Audio_SetSfxVolume(g_config.sfx_volume / 100.0f);
    std::cout << "[INIT] Initializing Lua Host & Spark2 Runtime..." << std::endl;
    if (!LuaHost_Init()) {
        std::cerr << "[FATAL] LuaHost_Init failed." << std::endl;
        Renderer_Shutdown();
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    auto t2 = std::chrono::high_resolution_clock::now();
    std::cout << "[PERF] LuaHost_Init took: " 
              << std::chrono::duration_cast<std::chrono::milliseconds>(t2 - t1).count() << " ms" << std::endl;

    std::cout << "[INIT] Booting game lifecycle..." << std::endl;
    if (!LuaHost_BootGame()) {
        std::cerr << "[WARN] Boot lifecycle finished or encountered non-fatal early return." << std::endl;
    }
    auto t3 = std::chrono::high_resolution_clock::now();
    std::cout << "[PERF] LuaHost_BootGame took: " 
              << std::chrono::duration_cast<std::chrono::milliseconds>(t3 - t2).count() << " ms" << std::endl;
    std::cout << "[PERF] Total Startup Time: " 
              << std::chrono::duration_cast<std::chrono::milliseconds>(t3 - t_start).count() << " ms" << std::endl;

    Input_Init();
    std::cout << "[LOOP] Entering main game loop..." << std::endl;

    Uint64 perf_freq = SDL_GetPerformanceFrequency();
    Uint64 prev_counter = SDL_GetPerformanceCounter();
    const double target_frame_time = 1.0 / (double)g_config.target_fps;
    const double sim_step = 1.0 / 60.0;
    const int max_ticks_per_frame = 3;
    double sim_accumulator = 1.0 / 60.0;

    bool running = true;
    int current_frame = 0;
    FILE* rec_pipe = nullptr;
    std::vector<unsigned char> rec_pixels;
    const int rec_frames = (int)(rec_seconds * 60.0 + 0.5);
    int rec_written = 0;
        // Keys drive the Prince natively while a run is in progress; otherwise they become touch swipes
    // so that menus (shop carousel, ...) respond.
    int space_release_frame = 0;
    bool space_tap_down = false;   // space held as a screen tap during the carpet ride
    // A direction the run did not take, as a swipe.  On the quest map and the upright lists Up / Down scroll the way they point (a drag the other way);
    // elsewhere the swipe keeps the key's direction (the tutorial reads it as a jump or a slide).
    auto push_swipe = [](InputAction a) {
        if ((a == InputAction::Up || a == InputAction::Down) && LuaHost_OnUprightListPage()) Input_PushListScroll(a);
        else Input_PushActionGesture(a);
    };
    auto handle_key = [&space_tap_down, &push_swipe](int key) {
        // Carpet ride: the whole screen is the "fly" button; the jump key (space), held, taps the middle of it.
        if (Input_IsFlyKey(key) && LuaHost_IsCarpetRide()) {
            if (!space_tap_down) { space_tap_down = true; Input_PushTouch(0, "Pressed", 0.5f, 0.5f); }
            return;
        }
        if (Input_IsKey(key, g_config.key_rewind)) { LuaHost_PressRewind(); return; }   // the rewind button of the HUD
        const char* action = Input_ActionName(Input_ActionForKey(key));   // (the bindings of config.ini)
        if (action && LuaHost_HandleGameAction(action)) return;
        push_swipe(Input_ActionForKey(key));
    };

    // Game controller: the same actions from the buttons of config.ini (the first controller found is used; plugging one in later works too).
    SDL_GameController* pad = nullptr;
    auto open_first_pad = [&pad]() {
        if (pad) return;
        for (int i = 0; i < SDL_NumJoysticks(); ++i) {
            if (!SDL_IsGameController(i)) {   // (said in the log: for a report of a controller that does nothing)
                const char* name = SDL_JoystickNameForIndex(i);
                std::cout << "[INPUT] not used, no game controller mapping for: " << (name ? name : "?") << std::endl;
                continue;
            }
            pad = SDL_GameControllerOpen(i);
            if (pad) { std::cout << "[INPUT] game controller: " << SDL_GameControllerName(pad) << std::endl; break; }
        }
    };
    auto handle_pad_button = [&](int button, bool down) -> bool {   // false: the game should close (back on the first screen, like Esc)
        if (button == g_config.pad_jump && LuaHost_IsCarpetRide()) {   // the carpet ride: held, the jump button is the fly button
            if (down && !space_tap_down) { space_tap_down = true; Input_PushTouch(0, "Pressed", 0.5f, 0.5f); }
            else if (!down && space_tap_down) { space_tap_down = false; Input_PushTouch(0, "Released", 0.5f, 0.5f); }
            return true;
        }
        if (!down) {
            if (button == g_config.pad_jump && space_tap_down) { space_tap_down = false; Input_PushTouch(0, "Released", 0.5f, 0.5f); }
            return true;
        }
        if (button == g_config.pad_back) return LuaHost_HandleBackKey();
        if (button == g_config.pad_pause) { if (LuaHost_InRun()) LuaHost_HandleBackKey(); return true; }
        if (button == g_config.pad_rewind) { LuaHost_PressRewind(); return true; }
        const InputAction a = Input_ActionForPadButton(button);
        if (a == InputAction::None) return true;
        if (!LuaHost_HandleGameAction(Input_ActionName(a))) push_swipe(a);
        return true;
    };
    open_first_pad();
    std::cout << "[INPUT] right stick moves the mouse cursor: " << (g_config.pad_mouse ? "on" : "off (launcher, Controls tab)") << std::endl;

    while (running) {

        current_frame++;
        Log_SetFrame(current_frame);


        if (open_shop_frame > 0 && current_frame == open_shop_frame) {
            std::cout << "[TEST] Simulating Open Shop at frame " << current_frame << "..." << std::endl;
            lua_State* L = LuaHost_GetState();
            if (L) {
                luaL_dostring(L, "if MainMenuProcess and MainMenuProcess.SwitchPage then print('[HOST] Opening CharactersShopUpPage...'); MainMenuProcess:SwitchPage({ PageName = 'CharactersShopUpPage' }) end");
            }
        }
        if (exec_frame > 0 && current_frame >= exec_frame && current_frame < exec_frame + exec_count && !exec_file.empty()) {
            lua_State* L = LuaHost_GetState();
            if (L && luaL_dofile(L, exec_file.c_str()) != 0) {
                std::cerr << "[EXEC ERROR] " << lua_tostring(L, -1) << std::endl;
                lua_pop(L, 1);
            }
        }
        if (back_frame > 0 && current_frame == back_frame) {
            std::cout << "[TEST] Simulating Back Key at frame " << current_frame << "..." << std::endl;
            LuaHost_HandleBackKey();
        }
        for (const auto& st : scripted_taps) {
            static const int hold = Diag_Getenv("TIMERUN_TAP_HOLD") ? atoi(Diag_Getenv("TIMERUN_TAP_HOLD")) : 2;   // (debug aid: frames the tap is held; a held tap also sends a "Moved" at its position, like a real mouse)
            if (current_frame == st.frame) Input_PushTouch(0, "Pressed", st.x, st.y);
            if (hold > 3 && current_frame == st.frame + 3) Input_PushTouch(0, "Moved", st.x, st.y);
            if (current_frame == st.frame + hold) Input_PushTouch(0, "Released", st.x, st.y);
        }
        if (tap_frame > 0 && current_frame == tap_frame) {
            std::cout << "[TEST] Simulating screen tap PRESS at frame " << current_frame << " at (" << tap_x << ", " << tap_y << ")..." << std::endl;
            Input_PushTouch(0, "Pressed", tap_x, tap_y);
        }
        if (tap_frame > 0 && current_frame == tap_frame + 2) {
            std::cout << "[TEST] Simulating screen tap RELEASE at frame " << current_frame << " at (" << tap_x << ", " << tap_y << ")..." << std::endl;
            Input_PushTouch(0, "Released", tap_x, tap_y);
        }
        if (boot_game_frame > 0 && current_frame == boot_game_frame) {
            std::cout << "[TEST] Simulating level boot (AskResetGame = true) at frame " << current_frame << "..." << std::endl;
            lua_State* L = LuaHost_GetState();
            if (L) {
                const char* inspect = R"LUA(
                    print("[INSPECT] MainProcess:", tostring(MainProcess))
                    if MainProcess and rawget(MainProcess, "_SubProcessList") then
                        for k, v in ipairs(MainProcess._SubProcessList) do
                            print("  SubProcess:", tostring(k), tostring(v), v.ClassName or "")
                        end
                    end
                    print("[INSPECT] MainMenuProcess global:", tostring(MainMenuProcess))
                    local fm = MainProcess and MainProcess.GetEntity and MainProcess:GetEntity("TagFlowManager")
                    if fm then
                        print("[INSPECT] FlowManager:", tostring(fm), "CurrentFlow:", tostring(fm.CurrentFlow))
                        if fm.MainStep then
                            print("  MainStep:", tostring(fm.MainStep), fm.MainStep.ClassName or "")
                        end
                    end
                    if MainMenuProcess then
                        print("[HOST] MainMenuProcess.EnableUpdate:", tostring(MainMenuProcess.EnableUpdate))
                        print("[HOST] MainMenuProcess._UpdateEnable:", tostring(MainMenuProcess._UpdateEnable))
                        print("[HOST] MainMenuProcess._Pause:", tostring(MainMenuProcess._Pause))
                        print("[HOST] MainMenuProcess.ResetGame func:", tostring(MainMenuProcess.ResetGame))
                        print("[HOST] MainMenuProcess.OnUpdate func:", tostring(MainMenuProcess.OnUpdate))
                        print("[HOST] Directly invoking MainMenuProcess:ResetGame()...")
                        local ok, err = pcall(function() MainMenuProcess:ResetGame() end)
                        print("[HOST] ResetGame result:", tostring(ok), tostring(err))
                        print("[HOST] MainMenuProcess.Game:", tostring(MainMenuProcess.Game))
                        if MainMenuProcess.Game then
                            print("[HOST] Game.ClassName:", tostring(MainMenuProcess.Game.ClassName))
                            print("[HOST] Game.GameWorld:", tostring(MainMenuProcess.Game.GameWorld))
                            print("[HOST] Game.Avatar:", tostring(MainMenuProcess.Game.Avatar))
                            print("[HOST] Game._Pause:", tostring(MainMenuProcess.Game._Pause))
                        end
                    end
                )LUA";
                if (luaL_dostring(L, inspect) != 0) {
                    std::cerr << "[TEST ERROR] " << lua_tostring(L, -1) << std::endl;
                    lua_pop(L, 1);
                }
            }
        }
        if (boot_game_frame > 0 && current_frame == boot_game_frame + 20 && !force_intro) {
            std::cout << "[TEST] Simulating OnCinematicEnd at frame " << current_frame << "..." << std::endl;
            lua_State* L = LuaHost_GetState();
            if (L) {
                const char* start_run = R"LUA(
                    if MainMenuProcess and MainMenuProcess.Game and MainMenuProcess.Game.GameWorld then
                        local gw = MainMenuProcess.Game.GameWorld
                        print("[HOST] Invoking GameWorld:OnCinematicEnd(true)...")
                        local ok, err = pcall(function()
                            if gw.OnCinematicEnd then
                                gw:OnCinematicEnd(true)
                                -- what PoPCinematicLoader:OnCinematicEnd does for the Prince
                                local av = MainMenuProcess.Game.Avatar
                                if av and av.Avatar then av.Avatar:SetVisibility(true); av._ControllerListenerActive = true end
                            elseif gw.OnRunStart then
                                gw:OnRunStart()
                            end
                        end)
                        print("[HOST] OnCinematicEnd result:", tostring(ok), tostring(err))
                        print("[HOST] Game.Camera.CameraEnabled:", tostring(MainMenuProcess.Game.Camera and MainMenuProcess.Game.Camera.CameraEnabled))
                    end
                )LUA";
                if (luaL_dostring(L, start_run) != 0) {
                    std::cerr << "[TEST ERROR] " << lua_tostring(L, -1) << std::endl;
                    lua_pop(L, 1);
                }
            }
        }
        for (const auto& sk : scripted_keys) {
            if (sk.first == current_frame) {
                handle_key(sk.second);
                if (Input_IsFlyKey(sk.second) && space_tap_down) space_release_frame = current_frame + 6;   // scripted taps are short
            }
        }
        if (space_release_frame > 0 && current_frame >= space_release_frame) {
            space_release_frame = 0;
            if (space_tap_down) { space_tap_down = false; Input_PushTouch(0, "Released", 0.5f, 0.5f); }
        }
        // Android: while the app is in the background nothing is drawn (the surface is gone) and the game does not run on
        while (s_app_in_background && running) {
            SDL_Event e;
            if (SDL_WaitEventTimeout(&e, 200)) {
                if (e.type == SDL_QUIT) running = false;
                else if (e.type == SDL_APP_DIDENTERFOREGROUND) { s_app_in_background = false; LuaHost_AppInBackground(false); }
            }
        }
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                running = false;
            } else if (event.type == SDL_APP_WILLENTERBACKGROUND) {
                s_app_in_background = true;
                LuaHost_AppInBackground(true);
            } else if (event.type == SDL_APP_DIDENTERFOREGROUND) {
                if (s_app_in_background) { s_app_in_background = false; LuaHost_AppInBackground(false); }
            } else if (event.type == SDL_WINDOWEVENT) {
                if (Diag_Getenv("TIMERUN_LOG_WINDOW")) std::cout << "[WINDOW] event " << (int)event.window.event << " " << event.window.data1 << "x" << event.window.data2 << " frame " << current_frame << std::endl;
                if (event.window.event == SDL_WINDOWEVENT_RESIZED || event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                    Renderer_SetViewport(event.window.data1, event.window.data2);
                }
            } else if (event.type == SDL_MOUSEBUTTONDOWN && event.button.which != SDL_TOUCH_MOUSEID) {   // (the mouse events SDL makes of touches are skipped: the finger events below are used)
                if (event.button.button == SDL_BUTTON_LEFT) {
                    float nx = 0.5f, ny = 0.5f;
                    Renderer_WindowToViewport(event.button.x, event.button.y, nx, ny);
                    Input_PushTouch(0, "Pressed", nx, ny);
                }
            } else if (event.type == SDL_MOUSEMOTION && event.motion.which != SDL_TOUCH_MOUSEID) {
                if (event.motion.state & SDL_BUTTON_LMASK) {
                    float nx = 0.5f, ny = 0.5f;
                    Renderer_WindowToViewport(event.motion.x, event.motion.y, nx, ny);
                    Input_PushTouch(0, "Moved", nx, ny);
                }
            } else if (event.type == SDL_MOUSEBUTTONUP && event.button.which != SDL_TOUCH_MOUSEID) {
                if (event.button.button == SDL_BUTTON_LEFT) {
                    float nx = 0.5f, ny = 0.5f;
                    Renderer_WindowToViewport(event.button.x, event.button.y, nx, ny);
                    Input_PushTouch(0, "Released", nx, ny);
                }
            } else if (event.type == SDL_FINGERDOWN) {
                float nx = 0.5f, ny = 0.5f;   // like the mouse: through the game's box (the window is what the finger position is relative to)
                Renderer_FingerToViewport(event.tfinger.x, event.tfinger.y, nx, ny);
                Input_PushTouch((int)event.tfinger.fingerId, "Pressed", nx, ny);
            } else if (event.type == SDL_FINGERMOTION) {
                float nx = 0.5f, ny = 0.5f;   // like the mouse: through the game's box (the window is what the finger position is relative to)
                Renderer_FingerToViewport(event.tfinger.x, event.tfinger.y, nx, ny);
                Input_PushTouch((int)event.tfinger.fingerId, "Moved", nx, ny);
            } else if (event.type == SDL_FINGERUP) {
                float nx = 0.5f, ny = 0.5f;   // like the mouse: through the game's box (the window is what the finger position is relative to)
                Renderer_FingerToViewport(event.tfinger.x, event.tfinger.y, nx, ny);
                Input_PushTouch((int)event.tfinger.fingerId, "Released", nx, ny);
            } else if (event.type == SDL_KEYUP) {
                if (Input_IsFlyKey(event.key.keysym.sym) && space_tap_down) {
                    space_tap_down = false;
                    Input_PushTouch(0, "Released", 0.5f, 0.5f);
                }
            } else if (event.type == SDL_CONTROLLERDEVICEADDED) {
                open_first_pad();
            } else if (event.type == SDL_CONTROLLERDEVICEREMOVED) {
                if (pad && event.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))) { SDL_GameControllerClose(pad); pad = nullptr; open_first_pad(); }
            } else if (event.type == SDL_CONTROLLERBUTTONDOWN || event.type == SDL_CONTROLLERBUTTONUP) {
                if (!handle_pad_button(event.cbutton.button, event.type == SDL_CONTROLLERBUTTONDOWN)) running = false;
            } else if (event.type == SDL_KEYDOWN) {
                if (event.key.keysym.scancode == g_config.key_back) {
                    if (event.key.keysym.mod & KMOD_SHIFT) {
                        running = false;
                    } else if (!LuaHost_HandleBackKey()) {
                        running = false;
                    }
                } else if (event.key.keysym.scancode == g_config.key_pause && LuaHost_InRun()) {
                    LuaHost_HandleBackKey();   // the pause key: what back does during a run (the pause popup)
                } else if (event.key.keysym.sym == SDLK_F5 || event.key.keysym.sym == SDLK_RETURN) {
                    if (!dev_keys) continue;
                    std::cout << "[HOST] Enter / F5 pressed: Triggering level launch..." << std::endl;
                    lua_State* L = LuaHost_GetState();
                    if (L) {
                        const char* launch_cmd = R"LUA(
                            if MainMenuProcess then
                                if not MainMenuProcess.Game then
                                    MainMenuProcess.AskResetGame = true
                                    print('[HOST] Set MainMenuProcess.AskResetGame = true')
                                elseif MainMenuProcess.Game.GameWorld then
                                    local gw = MainMenuProcess.Game.GameWorld
                                    if gw.OnCinematicEnd then
                                        gw:OnCinematicEnd(true)
                                        local av = MainMenuProcess.Game.Avatar
                                        if av and av.Avatar then av.Avatar:SetVisibility(true); av._ControllerListenerActive = true end
                                    elseif gw.OnRunStart then
                                        gw:OnRunStart()
                                        print('[HOST] Triggered GameWorld:OnRunStart()')
                                    end
                                end
                            end
                        )LUA";
                        luaL_dostring(L, launch_cmd);
                    }
                } else {
                    if (!(event.key.repeat && event.key.keysym.scancode == g_config.key_rewind)) handle_key(event.key.keysym.sym);   // (a held rewind key is one press)
                }
            }
        }

        Uint64 cur_counter = SDL_GetPerformanceCounter();
        double elapsed_sec = (double)(cur_counter - prev_counter) / (double)perf_freq;
        prev_counter = cur_counter;
        const double wall_ms_raw = elapsed_sec * 1000.0;   // (the real time since the last frame, before the cap below)

        // Cap maximum delta time to avoid spiral of death
        if (elapsed_sec > 0.1) elapsed_sec = 0.1;

        if (perf_mode) elapsed_sec = 1.0 / 30.0;

        if (!recording) PadCursor_Update(window, pad, (float)elapsed_sec);

        Renderer_BeginFrame();

        Uint64 tick_start = SDL_GetPerformanceCounter();
        if (perf_mode || max_ticks_per_frame <= 1) {
            LuaHost_Tick((float)elapsed_sec);
        } else if (recording) {
            LuaHost_Tick((float)sim_step);   // one fixed step per video frame, whatever the render speed
        } else {
            // The game scripts advance one fixed step (1/60 s) per tick, so the simulation speed is
            // tied to the number of ticks: run as many as the elapsed real time asks for (a slow frame
            // gets a second tick instead of the game running in slow motion).
            sim_accumulator += elapsed_sec;
            int ticks = 0;
            while (sim_accumulator >= sim_step * 0.9 && ticks < max_ticks_per_frame) {
                LuaHost_Tick((float)sim_step);
                sim_accumulator -= sim_step;
                ++ticks;
            }
            if (sim_accumulator > sim_step) sim_accumulator = sim_step;   // drop what we could not catch up
            if (sim_accumulator < 0.0) sim_accumulator = 0.0;
        }
        {   // "Do you want to quit?" - YES: the menu scripts ask the engine to leave its loop with this global
            lua_State* QL = LuaHost_GetState();
            if (QL) {
                lua_getglobal(QL, "AskExitSpark2Loop");
                const bool quit_asked = lua_toboolean(QL, -1) != 0;
                lua_pop(QL, 1);
                if (quit_asked) { std::cout << "[HOST] The game asked to quit" << std::endl; running = false; }
            }
        }
        Uint64 render_start = SDL_GetPerformanceCounter();
        Renderer_RenderScene(LuaHost_GetState());
        Uint64 render_end = SDL_GetPerformanceCounter();
        if (current_frame > 90) {
            Log_FrameTime(current_frame, 1000.0 * (double)(render_start - tick_start) / (double)perf_freq,
                          1000.0 * (double)(render_end - render_start) / (double)perf_freq);
        }
#if TIMERUN_DEBUG
        static double tick_ms_total = 0.0;
        static double render_ms_total = 0.0;
        tick_ms_total += 1000.0 * (double)(render_start - tick_start) / (double)perf_freq;
        render_ms_total += 1000.0 * (double)(render_end - render_start) / (double)perf_freq;
        if (current_frame % 30 == 0) {
            std::cout << "[PERF] Frame " << current_frame << " avg Lua tick: " << tick_ms_total / 30.0
                      << " ms, render: " << render_ms_total / 30.0 << " ms" << std::endl;
            tick_ms_total = 0.0;
            render_ms_total = 0.0;
        }
#endif

        {
            static double acc_tick = 0, acc_render = 0, acc_swap = 0, acc_frame = 0, max_frame = 0;
            static int acc_n = 0;
            static Uint64 last_frame_start = 0;
            if (perf_mode && current_frame > 90) {
                const double tick_ms = 1000.0 * (double)(render_start - tick_start) / (double)perf_freq;
                const double render_ms = 1000.0 * (double)(render_end - render_start) / (double)perf_freq;
                acc_tick += tick_ms; acc_render += render_ms; ++acc_n;
                const double frame_ms = tick_ms + render_ms;
                acc_frame += frame_ms; if (frame_ms > max_frame) max_frame = frame_ms;
                if ((max_frames > 0 && current_frame >= max_frames) && acc_n > 0) {
                    { extern void Renderer_DumpGatherProf(); Renderer_DumpGatherProf(); }
                    std::cout << "[PERF-SUMMARY] frames=" << acc_n << " avg_tick_ms=" << acc_tick / acc_n
                              << " avg_render_ms=" << acc_render / acc_n << " avg_cpu_frame_ms=" << acc_frame / acc_n
                              << " max_cpu_frame_ms=" << max_frame << std::endl;
                }
            }
            (void)acc_swap; (void)last_frame_start;
        }

        if (recording && current_frame >= rec_from) {
            if (!rec_pipe) {
                char cmd[1536];
                snprintf(cmd, sizeof(cmd), "\"\"%s\" -y -loglevel error -f rawvideo -pix_fmt rgb24 -s %dx%d -framerate 60 -i - "
                         "-vf vflip -c:v libx264 -preset slow -crf 12 -pix_fmt yuv420p \"%s\"\"",
                         ffmpeg_path.c_str(), rec_w, rec_h, record_path.c_str());
                rec_pipe = _popen(cmd, "wb");
                if (!rec_pipe) { std::cerr << "[RECORD] could not start ffmpeg" << std::endl; break; }
                rec_pixels.resize((size_t)rec_w * rec_h * 3);
                std::cout << "[RECORD] writing " << rec_frames << " frames to " << record_path << std::endl;
            }
            Renderer_ReadFrameRGB(rec_pixels.data(), rec_w, rec_h);
            if (fwrite(rec_pixels.data(), 1, rec_pixels.size(), rec_pipe) != rec_pixels.size()) {
                std::cerr << "[RECORD] ffmpeg closed the pipe" << std::endl;
                break;
            }
            if (++rec_written >= rec_frames) { Renderer_EndFrame(window); break; }
        }

        // Debug aid: a script (--exec-file) sets the global __ShotRequest to a file name to get a screenshot of this frame.
        if (lua_State* SL = LuaHost_GetState()) {
            lua_getglobal(SL, "__ShotRequest");
            if (lua_isstring(SL, -1)) {
                Renderer_SaveScreenshot(lua_tostring(SL, -1));
                lua_pushnil(SL);
                lua_setglobal(SL, "__ShotRequest");
            }
            lua_pop(SL, 1);
        }
        for (int sf : shot_list) {
            if (sf == current_frame) Renderer_SaveScreenshot(("shot_" + std::to_string(sf) + ".bmp").c_str());
        }
        if (shot_frame > 0 && current_frame == shot_frame) {
            Renderer_SaveScreenshot(shot_name.c_str());
        }

        if (max_frames > 0 && current_frame >= max_frames) {
            Renderer_SaveScreenshot("screenshot_test.bmp");
            Renderer_EndFrame(window);
            std::cout << "[LOOP] Reached requested " << max_frames << " frames. Exiting cleanly." << std::endl;
            break;
        }

        const Uint64 swap_start = SDL_GetPerformanceCounter();
        Renderer_EndFrame(window);
        if (current_frame > 90 && !perf_mode) {
            RendererPerf rp; Renderer_TakePerf(rp);
            const double swap_ms = 1000.0 * (double)(SDL_GetPerformanceCounter() - swap_start) / (double)perf_freq;
            std::string page;
            double lua_kb = 0; int colliders = 0;
            if (lua_State* PL = LuaHost_GetState()) {
                lua_getglobal(PL, "__last_page_name");
                if (lua_isstring(PL, -1)) page = lua_tostring(PL, -1);
                lua_pop(PL, 1);
                lua_kb = (double)lua_gc(PL, LUA_GCCOUNT, 0);
                lua_getglobal(PL, "__PhysColliderCount");
                if (lua_isfunction(PL, -1) && lua_pcall(PL, 0, 1, 0) == 0) colliders = (int)lua_tonumber(PL, -1);
                lua_pop(PL, 1);
            }
            const double window_fps = Log_PerfFrame(current_frame, wall_ms_raw, 1000.0 * (double)(render_start - tick_start) / (double)perf_freq,
                          1000.0 * (double)(render_end - render_start) / (double)perf_freq, swap_ms, rp, page.c_str(), lua_kb, colliders);
            // A [PERF] window under 40 fps (at most once per 1500 frames): the Lua profile runs for the next 300 frames and its report goes to the log ([LUAPROF] slow window), without the setting
            if (lua_State* SL = LuaHost_GetState()) {
                if (!s_slow_prof_stop && window_fps > 0.0 && window_fps < 40.0 && !g_config.lua_profile && current_frame - s_slow_prof_last > 1500) {
                    luaL_dostring(SL, "if __LuaProfStart then __LuaProfStart() end");
                    s_slow_prof_stop = current_frame + 300;
                }
            }
        }

        if (g_config.mod_adaptive_particles) {   // the ambient particles are thinned out while a run needs more CPU than a frame at 60 fps has (docs/MODS.md, AdaptiveParticles)
            static double cpu_avg = 0.0;
            static float scale = 1.0f;
            static int adapt_frames = 0;
            static const double adapt_offset = Diag_Getenv("TIMERUN_ADAPT_OFFSET") ? std::atof(Diag_Getenv("TIMERUN_ADAPT_OFFSET")) : 0.0;   // (debug aid: pretend the frames are this much longer)
            const double cpu_ms = adapt_offset + 1000.0 * (double)(render_end - tick_start) / (double)perf_freq;
            cpu_avg += (std::min(cpu_ms, 40.0) - cpu_avg) * 0.05;   // (about twenty frames; a loading hitch counts for at most 40 ms)
            if (++adapt_frames % 45 == 0) {
                if (lua_State* AL = LuaHost_GetState()) {
                    lua_getglobal(AL, "__last_page_name");
                    const bool in_run = lua_isstring(AL, -1) && std::string(lua_tostring(AL, -1)) == "GamePage";
                    lua_pop(AL, 1);
                    float target = scale;
                    if (!in_run) target = 1.0f;
                    else if (cpu_avg > 15.2) target = std::max(0.3f, scale - 0.1f);
                    else if (cpu_avg < 14.0) target = std::min(1.0f, scale + 0.05f);   // (a dead band of about a millisecond: the density does not hunt)
                    if (target != scale) {
                        scale = target;
                        lua_pushnumber(AL, scale);
                        lua_setglobal(AL, "__ParticleScale");
                        static int logged = 0;
                        if (in_run && logged++ < 200) std::cout << "[ADAPT] ambient particles x" << scale << " (cpu " << cpu_avg << " ms per frame)" << std::endl;
                    }
                }
            }
        }
        {   // [PERFTRACE]: while the scripts ask for it (__PerfTrace = number of frames: after a hit, a rewind), every frame's times are logged
            static double tr_swap = 0;
            if (lua_State* TL = LuaHost_GetState()) {
                lua_getglobal(TL, "__PerfTrace");
                int left = lua_isnumber(TL, -1) ? (int)lua_tonumber(TL, -1) : 0;
                lua_pop(TL, 1);
                if (left > 0) {
                    lua_getglobal(TL, "__last_page_name");
                    const char* pg = lua_isstring(TL, -1) ? lua_tostring(TL, -1) : "?";
                    std::cout << "[PERFTRACE] wall " << wall_ms_raw << " ms, lua " << 1000.0 * (double)(render_start - tick_start) / (double)perf_freq
                              << ", render " << 1000.0 * (double)(render_end - render_start) / (double)perf_freq << ", page " << pg << std::endl;
                    lua_pop(TL, 1);
                    lua_pushinteger(TL, left - 1);
                    lua_setglobal(TL, "__PerfTrace");
                }
            }
            (void)tr_swap;
        }
        if (s_slow_prof_stop && current_frame >= s_slow_prof_stop) {   // (the end of the profile that a slow window started)
            if (lua_State* SL = LuaHost_GetState())
                luaL_dostring(SL, "if __LuaProfStop then print('[LUAPROF] slow window, page ' .. tostring(rawget(_G, '__last_page_name')) .. ', 300 frames'); __LuaProfStop(25) end");
            s_slow_prof_last = current_frame;
            s_slow_prof_stop = 0;
        }
        if (g_config.lua_profile && current_frame > 90) {   // (the Lua sampling profiler, a report every 2400 frames: see docs/LOGGING.md)
            static int prof_started = 0;
            if (lua_State* PL = LuaHost_GetState()) {
                if (!prof_started) { luaL_dostring(PL, "if __LuaProfStart then __LuaProfStart() end"); prof_started = current_frame; }
                else if (current_frame - prof_started >= 2400) {
                    luaL_dostring(PL, "if __LuaProfStop then print('[LUAPROF] window of 2400 frames, page ' .. tostring(rawget(_G, '__last_page_name'))); __LuaProfStop(22); __LuaProfStart() end");
                    prof_started = current_frame;
                }
            }
        }

        // Frame rate limiter
        if (perf_mode || recording) continue;
        Uint64 frame_end_counter = SDL_GetPerformanceCounter();
        double frame_elapsed = (double)(frame_end_counter - cur_counter) / (double)perf_freq;
        if (frame_elapsed < target_frame_time) {
            Uint32 delay_ms = (Uint32)((target_frame_time - frame_elapsed) * 1000.0);
            if (delay_ms > 0) {
                SDL_Delay(delay_ms);
            }
        }
    }

    if (rec_pipe) {
        int rc = _pclose(rec_pipe);
        std::cout << "[RECORD] " << rec_written << " frames written, ffmpeg exit " << rc << std::endl;
    }
    std::cout << "[SHUTDOWN] Exiting Time Run PC Port..." << std::endl;

    LuaHost_ReportState();
    Log_Summary(current_frame);
    if (pad) SDL_GameControllerClose(pad);
    LuaHost_Shutdown();
    Renderer_Shutdown();
    VFS_Shutdown();
    SDL_DestroyWindow(window);
    SDL_Quit();

    std::cout << "[SHUTDOWN] Clean exit complete." << std::endl;
    return 0;
}

#ifdef _WIN32
#include <windows.h>
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    (void)hInstance; (void)hPrevInstance; (void)lpCmdLine; (void)nCmdShow;
    return main(__argc, __argv);
}
#endif

