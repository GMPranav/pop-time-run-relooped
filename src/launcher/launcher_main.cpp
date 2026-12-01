#include <windows.h>
#include <commdlg.h>
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <GL/gl.h>

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <thread>
#include <atomic>
#include <mutex>
#include <filesystem>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "imgui.h"
#include "backends/imgui_impl_sdl2.h"
#include "backends/imgui_impl_opengl2.h"

#include "../config.h"
#include "extractor.h"
#include "embedded_patches.h"

namespace fs = std::filesystem;

static std::string s_app_dir = ".";
static void init_app_dir() {
#ifdef _WIN32
    char exe_path[MAX_PATH];
    if (GetModuleFileNameA(NULL, exe_path, MAX_PATH)) {
        char *last_slash = strrchr(exe_path, '\\');
        if (!last_slash) last_slash = strrchr(exe_path, '/');
        if (last_slash) {
            *last_slash = '\0';
            s_app_dir = exe_path;
            SetCurrentDirectoryA(exe_path);
            return;
        }
    }
#endif
    s_app_dir = ".";
}

enum ViewState {
    VIEW_MAIN,
    VIEW_SETTINGS
};

static ViewState s_view = VIEW_MAIN;
static int s_settings_tab = 0;

// Backgrounds (src/launcher/art, compiled into the exe): the main page and one picture per settings tab
enum { ART_MAIN, ART_GRAPHICS, ART_CONTROLS, ART_MODS, ART_AUDIO, ART_COUNT };
static const char *const s_art_names[ART_COUNT] = { "main.jpg", "graphics.jpg", "controls.jpg", "mods.jpg", "audio.jpg" };
static GLuint s_art_tex[ART_COUNT];

// Extraction State
static std::atomic<float> s_extract_progress(0.0f);
static std::string s_extract_status = "Ready";
static std::mutex s_extract_mutex;
static std::atomic<bool> s_extract_done(false);
static std::atomic<bool> s_extract_success(false);
static std::atomic<bool> s_extracting(false);
static std::thread s_extract_thread;
static std::string s_status_line;          // result of the last extraction, shown above the buttons of the main page

// Control Rebinding State
static int s_rebinding_action = -1; // 0=Jump, 1=Slide, 2=Left, 3=Right, 4=Rewind, 5=Pause

static void cancel_rebinding() {
    s_rebinding_action = -1;
}

static GLuint load_texture_memory(const unsigned char *bytes, size_t size) {
    int w, h, channels;
    unsigned char *data = stbi_load_from_memory(bytes, (int)size, &w, &h, &channels, 4);
    if (!data) return 0;

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glBindTexture(GL_TEXTURE_2D, 0);

    stbi_image_free(data);
    return tex;
}

static void load_launcher_assets() {
    for (size_t i = 0; i < g_launcher_art_count; ++i) {
        for (int a = 0; a < ART_COUNT; ++a) {
            if (strcmp(g_launcher_art[i].path, s_art_names[a]) == 0) s_art_tex[a] = load_texture_memory(g_launcher_art[i].data, g_launcher_art[i].size);
        }
    }
}

static bool is_ipa_path(const std::string& path) {
    if (path.size() < 4) return false;
    std::string ext = path.substr(path.size() - 4);
    for (char& c : ext) c = (char)tolower((unsigned char)c);
    return ext == ".ipa";
}

static std::string open_ipa_dialog() {
    char filename[MAX_PATH] = "";
    OPENFILENAMEA ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = NULL;
    ofn.lpstrFilter = "iOS App Package (*.ipa)\0*.ipa\0";
    ofn.lpstrFile = filename;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = "Select Prince of Persia: Time Run IPA File";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (GetOpenFileNameA(&ofn)) {
        return std::string(filename);
    }
    return "";
}

static void start_extraction(const std::string& ipa_path) {
    if (s_extract_thread.joinable()) {
        s_extract_thread.join();
    }

    s_extract_progress.store(0.0f);
    {
        std::lock_guard<std::mutex> lock(s_extract_mutex);
        s_extract_status = "Initializing extraction...";
    }
    s_extract_done.store(false);
    s_extract_success.store(false);
    s_extracting.store(true);
    s_view = VIEW_MAIN;

    s_extract_thread = std::thread([ipa_path]() {
        bool ok = extract_ipa_to_dir(ipa_path.c_str(), s_app_dir.c_str(), [](float p, const char *msg) {
            s_extract_progress.store(p);
            std::lock_guard<std::mutex> lock(s_extract_mutex);
            s_extract_status = msg ? msg : "";
        });

        s_extract_success.store(ok);
        s_extract_done.store(true);
    });
}

static void launch_game() {
    g_config.save("config.ini");

    STARTUPINFOA si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);

    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));

    std::string exe = "TimeRun_PC.exe";
    std::string path_in_dir = (fs::path(s_app_dir) / exe).string();

    std::vector<char> cmd_buf(path_in_dir.begin(), path_in_dir.end());
    cmd_buf.push_back('\0');

    if (CreateProcessA(NULL, cmd_buf.data(), NULL, NULL, FALSE, 0, NULL, s_app_dir.c_str(), &si, &pi)) {
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        exit(0);
    } else {
        char fallback[64] = "TimeRun_PC.exe";
        if (CreateProcessA(NULL, fallback, NULL, NULL, FALSE, 0, NULL, s_app_dir.c_str(), &si, &pi)) {
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
            exit(0);
        }
        MessageBoxA(NULL, "Failed to launch TimeRun_PC.exe. Make sure the executable exists.", "Launch Error", MB_ICONERROR);
    }
}

// Flat dark buttons with a thin grey frame on the artwork, like the launcher of the original Prince of Persia (2008)
static void apply_pop_style() {
    ImGuiStyle &style = ImGui::GetStyle();
    ImVec4 *colors = style.Colors;

    style.WindowRounding = 0.0f;
    style.FrameRounding = 0.0f;
    style.PopupRounding = 0.0f;
    style.ScrollbarRounding = 0.0f;
    style.GrabRounding = 0.0f;
    style.TabRounding = 0.0f;
    style.WindowBorderSize = 0.0f;
    style.FrameBorderSize = 1.0f;
    style.PopupBorderSize = 1.0f;
    style.WindowPadding = ImVec2(0, 0);
    style.FramePadding = ImVec2(8, 3);
    style.ItemSpacing = ImVec2(10, 8);
    style.ItemInnerSpacing = ImVec2(8, 4);

    colors[ImGuiCol_Text]                  = ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
    colors[ImGuiCol_TextDisabled]          = ImVec4(0.72f, 0.70f, 0.68f, 1.00f);
    colors[ImGuiCol_WindowBg]              = ImVec4(0.00f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_ChildBg]               = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_PopupBg]               = ImVec4(0.08f, 0.08f, 0.08f, 0.98f);
    colors[ImGuiCol_Border]                = ImVec4(0.31f, 0.31f, 0.31f, 1.00f);
    colors[ImGuiCol_BorderShadow]          = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_FrameBg]               = ImVec4(0.08f, 0.08f, 0.08f, 1.00f);
    colors[ImGuiCol_FrameBgHovered]        = ImVec4(0.18f, 0.18f, 0.18f, 1.00f);
    colors[ImGuiCol_FrameBgActive]         = ImVec4(0.24f, 0.24f, 0.24f, 1.00f);
    colors[ImGuiCol_CheckMark]             = ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
    colors[ImGuiCol_SliderGrab]            = ImVec4(0.96f, 0.96f, 0.96f, 1.00f);
    colors[ImGuiCol_SliderGrabActive]      = ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
    colors[ImGuiCol_Button]                = ImVec4(0.094f, 0.094f, 0.094f, 1.00f);
    colors[ImGuiCol_ButtonHovered]         = ImVec4(0.176f, 0.176f, 0.176f, 1.00f);
    colors[ImGuiCol_ButtonActive]          = ImVec4(0.235f, 0.235f, 0.235f, 1.00f);
    colors[ImGuiCol_Header]                = ImVec4(0.20f, 0.20f, 0.20f, 1.00f);
    colors[ImGuiCol_HeaderHovered]         = ImVec4(0.28f, 0.28f, 0.28f, 1.00f);
    colors[ImGuiCol_HeaderActive]          = ImVec4(0.34f, 0.34f, 0.34f, 1.00f);
    colors[ImGuiCol_Separator]             = ImVec4(0.31f, 0.31f, 0.31f, 0.65f);
}

// Text with the drop shadow the artwork needs
static void shadow_text(ImDrawList *dl, ImVec2 pos, const char *text) {
    dl->AddText(ImVec2(pos.x + 1, pos.y + 1), IM_COL32(0, 0, 0, 255), text);
    dl->AddText(pos, IM_COL32(255, 255, 255, 255), text);
}
static void shadow_text_centered(ImDrawList *dl, float cx, float y, const char *text) {
    ImVec2 sz = ImGui::CalcTextSize(text);
    shadow_text(dl, ImVec2(cx - sz.x * 0.5f, y), text);
}
// A flat button at a fixed place of the window (the artwork is laid out for 750x510)
static bool flat_button(const char *label, float x, float y, float w, float h, bool enabled = true) {
    ImGui::SetCursorPos(ImVec2(x, y));
    if (!enabled) ImGui::BeginDisabled();
    bool pressed = ImGui::Button(label, ImVec2(w, h));
    if (!enabled) ImGui::EndDisabled();
    return pressed && enabled;
}
// Settings tabs: grey buttons, only the active one dark with a lighter frame
static bool tab_button(const char *label, float x, float y, float w, float h, bool active) {
    ImGui::SetCursorPos(ImVec2(x, y));
    ImGui::PushStyleColor(ImGuiCol_Button, active ? ImVec4(0.07f, 0.07f, 0.07f, 1) : ImVec4(0.243f, 0.243f, 0.243f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, active ? ImVec4(0.07f, 0.07f, 0.07f, 1) : ImVec4(0.29f, 0.29f, 0.29f, 1));
    ImGui::PushStyleColor(ImGuiCol_Border, active ? ImVec4(0.47f, 0.47f, 0.47f, 1) : ImVec4(0.36f, 0.36f, 0.36f, 1));
    bool pressed = ImGui::Button(label, ImVec2(w, h));
    ImGui::PopStyleColor(3);
    return pressed;
}

int main(int argc, char* argv[]) {
    init_app_dir();
    g_config.load("config.ini");

    // CLI headless extraction mode (similar to SnF PC Port)
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--extract") == 0 && i + 1 < argc) {
            const char *ipa_path = argv[++i];
            printf("[Launcher CLI] Extracting IPA '%s' into %s...\n", ipa_path, s_app_dir.c_str());
            bool ok = extract_ipa_to_dir(ipa_path, s_app_dir.c_str(), [](float p, const char *msg) {
                printf("[Extraction %3.0f%%] %s\n", p * 100.0f, msg ? msg : "");
            });
            if (ok) {
                printf("[Launcher CLI] Extraction successful! All game assets populated.\n");
                return 0;
            } else {
                fprintf(stderr, "[-] Extraction failed!\n");
                return 1;
            }
        }
    }

    std::string startup_ipa = "";
    if (argc > 1 && argv[1][0] != '-') {
        if (is_ipa_path(argv[1])) startup_ipa = argv[1];
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_EVENTS) < 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 16);

    const int WIN_W = 750;
    const int WIN_H = 510;

    SDL_Window *window = SDL_CreateWindow(
        "Prince of Persia: Time Run Relooped - Launcher",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        WIN_W,
        WIN_H,
        SDL_WINDOW_SHOWN | SDL_WINDOW_OPENGL
    );

    if (!window) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_GLContext gl_ctx = SDL_GL_CreateContext(window);
    SDL_GL_MakeCurrent(window, gl_ctx);
    SDL_GL_SetSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = NULL; // Do not create imgui.ini
    {   // Tahoma, like the original launcher (the built-in pixel font where the system has none)
        const char *windir = getenv("WINDIR");
        std::string tahoma = std::string(windir ? windir : "C:/Windows") + "/Fonts/tahoma.ttf";
        if (fs::exists(tahoma)) io.Fonts->AddFontFromFileTTF(tahoma.c_str(), 15.0f);
    }

    apply_pop_style();

    ImGui_ImplSDL2_InitForOpenGL(window, gl_ctx);
    ImGui_ImplOpenGL2_Init();

    load_launcher_assets();

    // Test aid: --tab N opens the settings on tab N (0..3)
    for (int i = 1; i + 1 < argc; ++i) {
        if (strcmp(argv[i], "--tab") == 0) { s_view = VIEW_SETTINGS; s_settings_tab = atoi(argv[i + 1]) & 3; }
    }

    if (!startup_ipa.empty()) {
        start_extraction(startup_ipa);
    }

    std::string shot_path;
    int frame_no = 0;
    for (int i = 1; i + 1 < argc; ++i) {
        if (strcmp(argv[i], "--shot") == 0) shot_path = argv[i + 1];
    }
    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL2_ProcessEvent(&event);
            if (event.type == SDL_QUIT) {
                running = false;
            }
            if (event.type == SDL_DROPFILE) {
                // Dropping the IPA onto the window is the same as picking it
                std::string dropped = event.drop.file;
                SDL_free(event.drop.file);
                if (s_view == VIEW_MAIN && !s_extracting.load() && is_ipa_path(dropped)) start_extraction(dropped);
            }
            if (event.type == SDL_KEYDOWN) {
                if (s_rebinding_action >= 0) {
                    int sc = (int)event.key.keysym.scancode;
                    if (sc == SDL_SCANCODE_ESCAPE) {
                        cancel_rebinding();
                    } else {
                        switch (s_rebinding_action) {
                            case 0: g_config.key_jump = sc; break;
                            case 1: g_config.key_slide = sc; break;
                            case 2: g_config.key_left = sc; break;
                            case 3: g_config.key_right = sc; break;
                            case 4: g_config.key_rewind = sc; break;
                            case 5: g_config.key_pause = sc; break;
                        }
                        s_rebinding_action = -1;
                    }
                }
            }
        }

        ImGui_ImplOpenGL2_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2((float)WIN_W, (float)WIN_H));
        ImGuiWindowFlags win_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings;

        ImGui::Begin("LauncherWindow", NULL, win_flags);
        ImDrawList *dl = ImGui::GetWindowDrawList();
        const ImVec2 origin = ImGui::GetWindowPos();
        auto at = [&](float x, float y) { return ImVec2(origin.x + x, origin.y + y); };

        // The extraction thread is finished: pick up its result
        if (s_extracting.load() && s_extract_done.load()) {
            if (s_extract_thread.joinable()) s_extract_thread.join();
            s_extracting.store(false);
            std::lock_guard<std::mutex> lock(s_extract_mutex);
            s_status_line = s_extract_success.load() ? "Game assets extracted. Ready to play." : ("Extraction failed: " + s_extract_status);
        }
        const bool extracting = s_extracting.load();
        const bool installed = is_game_installed(s_app_dir.c_str());

        // ==========================================
        // VIEW: MAIN LAUNCHER
        // ==========================================
        if (s_view == VIEW_MAIN) {
            if (s_art_tex[ART_MAIN]) dl->AddImage((ImTextureID)(intptr_t)s_art_tex[ART_MAIN], at(0, 0), at((float)WIN_W, (float)WIN_H));

            std::string status;
            if (extracting) {
                std::lock_guard<std::mutex> lock(s_extract_mutex);
                status = s_extract_status;
            } else if (!s_status_line.empty()) {
                status = s_status_line;
            } else if (installed) {
                status = "Game data found. Ready to play.";
            } else {
                status = "Game data not found: use \"Extract Game Assets\" with your .ipa (or drop it on this window).";
            }
            shadow_text_centered(dl, WIN_W * 0.5f, 384.0f, status.c_str());

            if (extracting) {
                const float p = s_extract_progress.load();
                dl->AddRectFilled(at(170, 404), at(577, 414), IM_COL32(10, 10, 10, 255));
                dl->AddRect(at(170, 404), at(577, 414), IM_COL32(128, 128, 128, 255));
                dl->AddRectFilled(at(171, 405), at(171 + 405 * p, 413), IM_COL32(90, 170, 220, 255));
            }

            if (flat_button("Extract Game Assets", 275, 427, 200, 22, !extracting)) {
                std::string ipa = open_ipa_dialog();
                if (!ipa.empty()) start_extraction(ipa);
            }
            if (flat_button("Launch the game!", 170, 460, 125, 24, installed && !extracting)) {
                launch_game();
            }
            if (flat_button("Settings", 314, 460, 123, 24, !extracting)) {
                s_view = VIEW_SETTINGS;
                s_settings_tab = 0;
            }
            if (flat_button("Quit", 456, 460, 121, 24, !extracting)) {
                running = false;
            }
        }

        // ==========================================
        // VIEW: SETTINGS
        // ==========================================
        else if (s_view == VIEW_SETTINGS) {
            static const char *const tab_names[4] = { "Graphics", "Controls", "Mods", "Audio" };
            static const int tab_art[4] = { ART_GRAPHICS, ART_CONTROLS, ART_MODS, ART_AUDIO };
            const float art_x = 8, art_y = 36;
            if (s_art_tex[tab_art[s_settings_tab]]) {
                dl->AddImage((ImTextureID)(intptr_t)s_art_tex[tab_art[s_settings_tab]], at(art_x, art_y), at(art_x + 630, art_y + 450));
            }
            for (int t = 0; t < 4; ++t) {
                if (tab_button(tab_names[t], 6.0f + t * 76.0f, 6, 72, 24, t == s_settings_tab)) {
                    s_settings_tab = t;
                    cancel_rebinding();
                }
            }

            if (flat_button("Default", 650, 36, 92, 26)) {
                g_config.reset_to_defaults();
                cancel_rebinding();
            }
            if (flat_button("OK", 650, 68, 92, 26)) {
                g_config.save("config.ini");
                cancel_rebinding();
                s_view = VIEW_MAIN;
            }
            if (flat_button("Cancel", 650, 100, 92, 26)) {
                g_config.load("config.ini");
                cancel_rebinding();
                s_view = VIEW_MAIN;
            }

            // The settings sit on the picture, right of the logo's column
            const float cx = art_x + 124, cy = art_y + 84;
            ImGui::SetCursorPos(ImVec2(cx, cy));
            ImGui::BeginGroup();
            ImGui::PushItemWidth(170);

            if (s_settings_tab == 0) {
                // Graphics
                // Window sizes from the tallest phones to 16:9 landscape (the game fits its screen to the window: nothing is stretched, a window
                // wider than 16:9 gets bars). The last entry is a size of your own.
                struct WinPreset { const char* label; int w, h; };
                static const WinPreset presets[] = {
                    { "9:21 tall phone  (540 x 1260)", 540, 1260 },
                    { "9:20 tall phone  (576 x 1280)", 576, 1280 },
                    { "9:19.5 phone  (590 x 1280)", 590, 1280 },
                    { "9:18 phone  (640 x 1280)", 640, 1280 },
                    { "9:16 original  (640 x 1136)", 640, 1136 },
                    { "9:16  (720 x 1280)", 720, 1280 },
                    { "9:16  (1080 x 1920)", 1080, 1920 },
                    { "3:5  (720 x 1200)", 720, 1200 },
                    { "2:3  (720 x 1080)", 720, 1080 },
                    { "3:4 tablet  (768 x 1024)", 768, 1024 },
                    { "4:5  (864 x 1080)", 864, 1080 },
                    { "1:1 square  (960 x 960)", 960, 960 },
                    { "5:4  (1200 x 960)", 1200, 960 },
                    { "4:3 landscape  (1280 x 960)", 1280, 960 },
                    { "3:2 landscape  (1260 x 840)", 1260, 840 },
                    { "16:10 landscape  (1280 x 800)", 1280, 800 },
                    { "16:9 widest  (1280 x 720)", 1280, 720 },
                    { "16:9 widest  (1920 x 1080)", 1920, 1080 },
                };
                const int n_presets = (int)(sizeof(presets) / sizeof(presets[0]));
                const char* resolutions[32];
                for (int i = 0; i < n_presets; ++i) resolutions[i] = presets[i].label;
                resolutions[n_presets] = "Custom size";
                // the preset shown is the one that matches the size in use (the stored index only says "custom" or not)
                int current_res = n_presets;
                for (int i = 0; i < n_presets; ++i)
                    if (presets[i].w == g_config.window_width && presets[i].h == g_config.window_height) { current_res = i; break; }
                static bool s_custom_picked = false;
                if (s_custom_picked && current_res != n_presets) current_res = n_presets;
                ImGui::PushItemWidth(260);
                if (ImGui::Combo("Window size", &current_res, resolutions, n_presets + 1)) {
                    if (current_res < n_presets) {
                        s_custom_picked = false;
                        g_config.window_width = presets[current_res].w;
                        g_config.window_height = presets[current_res].h;
                    } else {
                        s_custom_picked = true;
                    }
                    g_config.aspect_preset = current_res < n_presets ? 0 : 3;
                }
                ImGui::PopItemWidth();
                if (current_res == n_presets) {
                    ImGui::InputInt("Width", &g_config.window_width);
                    ImGui::InputInt("Height", &g_config.window_height);
                    g_config.aspect_preset = 3;
                } else {
                    ImGui::TextDisabled("Dimensions: %d x %d", g_config.window_width, g_config.window_height);
                }
                ImGui::Spacing();
                ImGui::Checkbox("Fullscreen", &g_config.fullscreen);
                ImGui::Checkbox("VSync", &g_config.vsync);
                ImGui::Spacing();
                int fps_options[] = { 30, 60, 120, 144, 240 };
                const char *fps_labels[] = { "30 FPS", "60 FPS (Recommended)", "120 FPS", "144 FPS", "240 FPS" };
                int fps_idx = 1;
                for (int i = 0; i < 5; ++i) {
                    if (g_config.target_fps == fps_options[i]) {
                        fps_idx = i;
                        break;
                    }
                }
                if (ImGui::Combo("Framerate", &fps_idx, fps_labels, 5)) {
                    g_config.target_fps = fps_options[fps_idx];
                }
                ImGui::Spacing();
                int aa_options[] = { 0, 2, 4, 8 };
                const char *aa_labels[] = { "Off", "2x MSAA", "4x MSAA (Default)", "8x MSAA" };
                int aa_idx = 2;
                for (int i = 0; i < 4; ++i) {
                    if (g_config.antialiasing == aa_options[i]) {
                        aa_idx = i;
                        break;
                    }
                }
                if (ImGui::Combo("Anti-aliasing", &aa_idx, aa_labels, 4)) {
                    g_config.antialiasing = aa_options[aa_idx];
                }
                const float rs_options[] = { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
                const char *rs_labels[] = { "75% of the window", "100% (Default)", "125%", "150%", "200% (supersampling)" };
                int rs_idx = 1;
                for (int i = 0; i < 5; ++i) {
                    if (g_config.render_scale > rs_options[i] - 0.01f && g_config.render_scale < rs_options[i] + 0.01f) rs_idx = i;
                }
                if (ImGui::Combo("Render resolution", &rs_idx, rs_labels, 5)) {
                    g_config.render_scale = rs_options[rs_idx];
                }
                ImGui::TextDisabled("Draws the 3D scene at this size, then scales it to the window. Menus stay sharp.");
                ImGui::Checkbox("Fill the window", &g_config.screen_fit);
                ImGui::TextDisabled("For windows taller or wider than the game (9:16): the 3D scene fills the window, the menus keep their shape.");
            } else if (s_settings_tab == 1) {
                // Controls
                ImGui::TextDisabled("Click a key, then press the new one. W A S D and the arrow keys always work too.");
                ImGui::Spacing();
                auto render_bind_row = [](const char *label, int action_id, int &code) {
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted(label);
                    ImGui::SameLine(160);
                    char btn_text[64];
                    if (s_rebinding_action == action_id) {
                        snprintf(btn_text, sizeof(btn_text), "press a key...");
                    } else {
                        snprintf(btn_text, sizeof(btn_text), "%s##bind%d", get_bind_name(code), action_id);
                    }
                    if (ImGui::Button(btn_text, ImVec2(120, 22))) {
                        s_rebinding_action = action_id;
                    }
                };
                render_bind_row("Jump / Vault", 0, g_config.key_jump);
                render_bind_row("Slide / Roll", 1, g_config.key_slide);
                render_bind_row("Turn Left", 2, g_config.key_left);
                render_bind_row("Turn Right", 3, g_config.key_right);
                render_bind_row("Rewind", 4, g_config.key_rewind);
                render_bind_row("Pause Game", 5, g_config.key_pause);
                ImGui::Spacing();
                ImGui::PushTextWrapPos(cx + 270);
                ImGui::TextDisabled("Gamepad: D-Pad to move, A to jump, B to slide, X to rewind, Start to pause, Back to go back.");
                ImGui::PopTextWrapPos();
                ImGui::Checkbox("Right stick moves the mouse cursor", &g_config.pad_mouse);
                ImGui::BeginDisabled(!g_config.pad_mouse);
                const char *click_labels[] = { "Right trigger", "Left trigger" };
                int click_idx = g_config.pad_mouse_left_trigger ? 1 : 0;
                if (ImGui::Combo("Click with", &click_idx, click_labels, 2)) g_config.pad_mouse_left_trigger = (click_idx == 1);
                ImGui::SliderInt("Cursor speed", &g_config.pad_mouse_speed, 25, 300, "%d%%", ImGuiSliderFlags_AlwaysClamp);
                ImGui::EndDisabled();
            } else if (s_settings_tab == 2) {
                // Soft mods (docs/MODS.md)
                ImGui::PushTextWrapPos(cx + 270);
                ImGui::TextDisabled("Optional changes to the game's progression. They do not touch your save.");
                ImGui::PopTextWrapPos();
                ImGui::Spacing();
                ImGui::Checkbox("Unlock all skins and weapons", &g_config.mod_unlock_all_skins);
                ImGui::PushTextWrapPos(cx + 270);
                ImGui::TextDisabled("Every character and every weapon is available in the shop from the start.");
                ImGui::PopTextWrapPos();
                ImGui::Spacing();
                ImGui::Checkbox("Custom skins (your own models)", &g_config.mod_custom_skins);
                ImGui::Checkbox("Dahaka's fingers in front of the lightning", &g_config.mod_dahaka_lightning);
                ImGui::Checkbox("Parkour rings in quest runs", &g_config.mod_quest_rings);
                ImGui::PushTextWrapPos(cx + 270);
                ImGui::TextDisabled("Marks the spots where a jump or slide turns into the stylish parkour move (the endless run shows them, the original quests do not).");
                ImGui::PopTextWrapPos();
                ImGui::Spacing();
                ImGui::Checkbox("Carpet stays under the rider's feet", &g_config.mod_carpet_feet);
                ImGui::PushTextWrapPos(cx + 270);
                ImGui::TextDisabled("Cave carpet ride: the carpet is raised or lowered to meet the feet, which in the original animations leave it and dip into it.");
                ImGui::PopTextWrapPos();
                ImGui::Spacing();
                ImGui::Checkbox("Thin out ambient particles on a slow run", &g_config.mod_adaptive_particles);
                ImGui::PushTextWrapPos(cx + 270);
                ImGui::TextDisabled("When a run needs more than a frame at 60 fps, the blowing leaves and sparks of a biome are thinned out until it does not.");
                ImGui::PopTextWrapPos();
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Checkbox("Developer diagnostics", &g_config.diagnostics);
                ImGui::PushTextWrapPos(cx + 270);
                ImGui::TextDisabled("Off by default. Turns on the verbose log and the debug switches (docs/LOGGING.md). The normal log, with errors, [PERF] and [HITCH] lines, is always written.");
                ImGui::PopTextWrapPos();
            } else {
                // Audio
                ImGui::SliderInt("Music volume", &g_config.music_volume, 0, 100);
                ImGui::SliderInt("Sound effects", &g_config.sfx_volume, 0, 100);
                ImGui::Spacing();
                ImGui::Spacing();
                ImGui::PushTextWrapPos(cx + 270);
                ImGui::TextDisabled("Prince of Persia: Time Run PC Port - native C++20 recreation of the Spark2 engine runtime. "
                                    "The game's assets are loaded from the data folder without modifying the original files.");
                ImGui::PopTextWrapPos();
            }
            ImGui::PopItemWidth();
            ImGui::EndGroup();
        }

        ImGui::End();

        ImGui::Render();
        glViewport(0, 0, (int)io.DisplaySize.x, (int)io.DisplaySize.y);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());
        // Test aid: --shot file.bmp saves the window once it has settled and quits
        if (!shot_path.empty() && ++frame_no == 20) {
            std::vector<unsigned char> px((size_t)((WIN_W * 3 + 3) & ~3) * WIN_H);      // BMP rows are padded to 4 bytes, like GL_PACK_ALIGNMENT 4
            glPixelStorei(GL_PACK_ALIGNMENT, 4);
            glReadPixels(0, 0, WIN_W, WIN_H, GL_BGR_EXT, GL_UNSIGNED_BYTE, px.data());
            unsigned char hdr[54] = { 'B', 'M' };
            const unsigned int size = 54 + (unsigned int)px.size(), off = 54, dib = 40;
            memcpy(hdr + 2, &size, 4); memcpy(hdr + 10, &off, 4); memcpy(hdr + 14, &dib, 4);
            const int bw = WIN_W, bh = WIN_H; memcpy(hdr + 18, &bw, 4); memcpy(hdr + 22, &bh, 4);
            hdr[26] = 1; hdr[28] = 24;
            if (FILE *f = fopen(shot_path.c_str(), "wb")) { fwrite(hdr, 1, 54, f); fwrite(px.data(), 1, px.size(), f); fclose(f); }
            running = false;
        }
        SDL_GL_SwapWindow(window);

        SDL_Delay(16);
    }

    if (s_extract_thread.joinable()) {
        s_extract_thread.join();
    }

    ImGui_ImplOpenGL2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();

    SDL_GL_DeleteContext(gl_ctx);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}
