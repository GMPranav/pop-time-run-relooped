// First-run screen of the Android app: the game data is extracted from the user's own IPA, which the system file picker hands to the
// app (TimeRunActivity.java copies it into the app's folder).  When the extraction is done the app restarts into its launcher settings.
#include <SDL.h>
#include <jni.h>
#include "platform_compat.h"
#include <GL/gl.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

#include "stb_image.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "backends/imgui_impl_sdl2.h"
#include "backends/imgui_impl_opengl2.h"

#include "extractor.h"
#include "config.h"
#include "embedded_patches.h"

namespace {

std::mutex s_mutex;
std::string s_imported_ipa;                 // set by the Java side once the picked file has been copied
std::atomic<int> s_copy_percent{ -1 };      // -1: no import running
std::atomic<bool> s_import_event{ false };  // the Java side has answered (path set, or empty on cancel / failure)

std::atomic<float> s_progress{ 0.0f };
std::string s_status;
std::atomic<bool> s_extracting{ false }, s_extract_done{ false }, s_extract_ok{ false };
std::thread s_thread;

void call_activity(const char* method) {
    JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
    if (!env || !activity) return;
    jclass cls = env->GetObjectClass(activity);
    jmethodID mid = env->GetMethodID(cls, method, "()V");
    if (mid) env->CallVoidMethod(activity, mid);
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
}

int call_activity_int(const char* method) {
    JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
    if (!env || !activity) return 0;
    jclass cls = env->GetObjectClass(activity);
    jmethodID mid = env->GetMethodID(cls, method, "()I");
    int r = mid ? env->CallIntMethod(activity, mid) : 0;
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    return r;
}

std::uintmax_t dir_size(const char* path) {
    std::uintmax_t total = 0;
    std::error_code ec;
    for (std::filesystem::recursive_directory_iterator it(path, std::filesystem::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e2;
        if (it->is_regular_file(e2)) total += it->file_size(e2);
    }
    return total;
}

std::string pretty_size(std::uintmax_t b) {
    char buf[32];
    if (b >= (1ull << 30)) std::snprintf(buf, sizeof(buf), "%.2f GB", (double)b / (double)(1ull << 30));
    else if (b >= (1ull << 20)) std::snprintf(buf, sizeof(buf), "%.1f MB", (double)b / (double)(1ull << 20));
    else std::snprintf(buf, sizeof(buf), "%.0f KB", (double)b / 1024.0);
    return buf;
}

std::atomic<std::uintmax_t> s_data_bytes{ 0 }, s_save_bytes{ 0 };
std::atomic<bool> s_sizes_ready{ false };

GLuint load_texture(const unsigned char* bytes, size_t size, int* w, int* h) {
    int ch;
    unsigned char* data = stbi_load_from_memory(bytes, (int)size, w, h, &ch, 4);
    if (!data) return 0;
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, *w, *h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    stbi_image_free(data);
    return tex;
}

}  // namespace

// 1: started from the "Settings" shortcut of the app icon, 2: restarted by this screen (go straight to the game), 0: normal start
int AndroidLauncher_Request() { return call_activity_int("launchRequest"); }

extern "C" {
JNIEXPORT void JNICALL Java_org_timerun_relooped_TimeRunActivity_nativeIpaProgress(JNIEnv*, jclass, jint percent) { s_copy_percent.store(percent); }
JNIEXPORT void JNICALL Java_org_timerun_relooped_TimeRunActivity_nativeIpaReady(JNIEnv* env, jclass, jstring path) {
    const char* c = path ? env->GetStringUTFChars(path, nullptr) : nullptr;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_imported_ipa = c ? c : "";
    }
    if (c) env->ReleaseStringUTFChars(path, c);
    s_copy_percent.store(-1);
    s_import_event.store(true);
}
}

// Runs the first-run screen until the game data is extracted (then the app restarts) or the user leaves; with settings = true (the game data is
// there) it is the launcher: the settings, the data tools and the way into the game (the app restarts into it).
int AndroidLauncher_Run(bool settings) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) < 0) return 1;
    TR_SetGLVersionAttributes();
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_Window* window = SDL_CreateWindow("Prince of Persia: Time Run Relooped", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1080, 2400,
                                          SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!window) return 1;
    SDL_GLContext gl = SDL_GL_CreateContext(window);
    if (!gl) return 1;
    TR_InitGL4ES();
    SDL_GL_SetSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowBorderSize = 0.0f;
    style.FrameRounding = 6.0f;
    style.Colors[ImGuiCol_Button] = ImVec4(0.13f, 0.13f, 0.14f, 1.0f);
    style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.22f, 0.22f, 0.24f, 1.0f);
    style.Colors[ImGuiCol_ButtonActive] = ImVec4(0.30f, 0.30f, 0.33f, 1.0f);
    style.Colors[ImGuiCol_PlotHistogram] = ImVec4(0.35f, 0.66f, 0.86f, 1.0f);
    bool own_font = false;
    {
        int dw = 0, dh = 0;
        SDL_GL_GetDrawableSize(window, &dw, &dh);
        const float fu = (dw > 0 ? (float)dw : 1080.0f) / 360.0f;
        const char* candidates[] = { "/system/fonts/Roboto-Regular.ttf", "/system/fonts/DroidSans.ttf", "/system/fonts/NotoSans-Regular.ttf" };
        for (const char* path : candidates) {
            std::error_code ec;
            if (!std::filesystem::exists(path, ec)) continue;
            if (io.Fonts->AddFontFromFileTTF(path, 14.5f * fu)) { own_font = true; break; }   // (14.5 px on a 360 px wide screen, like the PC launcher)
        }
    }
    ImGui_ImplSDL2_InitForOpenGL(window, gl);
    ImGui_ImplOpenGL2_Init();

    int art_w = 0, art_h = 0;
    GLuint art = 0;
    for (size_t i = 0; i < g_launcher_art_count; ++i)
        if (std::strcmp(g_launcher_art[i].path, "main.jpg") == 0) art = load_texture(g_launcher_art[i].data, g_launcher_art[i].size, &art_w, &art_h);

    std::string failure;
    float restart_timer = -1.0f;
    bool running = true;
    bool settings_first_frame = true;
    float finger_scroll = 0.0f;     // the vertical motion of a finger since the last frame (pixels)
    bool reimport = false;          // settings: the game file is being imported again
    bool confirm_reset = false, saves_reset = false, logs_cleared = false;
    std::thread size_thread;
    if (settings) {
        g_config.load("config.ini");
        size_thread = std::thread([]() {
            s_data_bytes.store(dir_size("data"));
            s_save_bytes.store(dir_size("saves"));
            s_sizes_ready.store(true);
        });
    }
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            ImGui_ImplSDL2_ProcessEvent(&e);
            if (e.type == SDL_QUIT) running = false;
            if (e.type == SDL_FINGERMOTION) finger_scroll += e.tfinger.dy * ImGui::GetIO().DisplaySize.y;
        }

        // answers of the Java side
        if (s_import_event.exchange(false)) {
            std::string path;
            { std::lock_guard<std::mutex> lock(s_mutex); path = s_imported_ipa; }
            if (path.empty()) {
                failure = "No file was imported.";
                if (settings) reimport = false;
            } else {
                failure.clear();
                if (s_thread.joinable()) s_thread.join();
                s_extract_done.store(false);
                s_extract_ok.store(false);
                s_extracting.store(true);
                s_progress.store(0.0f);
                s_thread = std::thread([path]() {
                    const bool ok = extract_ipa_to_dir(path.c_str(), ".", [](float p, const char* msg) {
                        s_progress.store(p);
                        std::lock_guard<std::mutex> lock(s_mutex);
                        s_status = msg ? msg : "";
                    });
                    std::error_code ec;
                    std::filesystem::remove(path, ec);   // the imported copy is not needed any more
                    s_extract_ok.store(ok);
                    s_extract_done.store(true);
                });
            }
        }
        if (s_extracting.load() && s_extract_done.load()) {
            if (s_thread.joinable()) s_thread.join();
            s_extracting.store(false);
            if (s_extract_ok.load()) { restart_timer = 1.2f; if (settings) g_config.save("config.ini"); }
            else { std::lock_guard<std::mutex> lock(s_mutex); failure = "Extraction failed: " + s_status; }
        }

        ImGui_ImplOpenGL2_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        const float W = io.DisplaySize.x, H = io.DisplaySize.y;
        io.FontGlobalScale = own_font ? 1.0f : W / 360.0f;   // (the built-in font is 13 px: scaled up to about 39 px on a 1080 px wide screen)
        const float u = W / 360.0f;
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2(W, H));
        ImGui::Begin("##launcher", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings);
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(12, 6, 6, 255));
        style.FramePadding = ImVec2(6.0f * u, 5.0f * u);
        style.ItemSpacing = ImVec2(8.0f * u, 6.0f * u);
        style.GrabMinSize = 18.0f * u;
        style.ScrollbarSize = 5.0f * u;
        style.ScrollbarRounding = 4.0f * u;
        style.Colors[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
        style.Colors[ImGuiCol_ScrollbarGrab] = ImVec4(1, 1, 1, 0.22f);
        style.Colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(1, 1, 1, 0.30f);
        style.Colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(1, 1, 1, 0.38f);
        float y = H * 0.04f;
        if (art) {
            // the picture is the background: as wide as the screen, at the top, fading into the dark colour below it; darkened for the text
            const float ah = W * (float)art_h / (float)art_w;
            dl->AddImage((ImTextureID)(intptr_t)art, ImVec2(0, 0), ImVec2(W, ah));
            const float fade = ah * 0.35f;
            dl->AddRectFilledMultiColor(ImVec2(0, ah - fade), ImVec2(W, ah), IM_COL32(12, 6, 6, 0), IM_COL32(12, 6, 6, 0), IM_COL32(12, 6, 6, 255), IM_COL32(12, 6, 6, 255));
            dl->AddRectFilled(ImVec2(0, ah), ImVec2(W, H), IM_COL32(12, 6, 6, 255));
            dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, ah - fade), IM_COL32(8, 3, 3, settings ? 70 : 40));
            y = ah * (settings ? 0.31f : 0.80f);   // (below the logo of the picture)
        }
        const bool importing = s_copy_percent.load() >= 0;
        const bool extracting = s_extracting.load();
        const bool show_settings = settings && !importing && !extracting && !reimport && restart_timer < 0.0f;

        if (show_settings) {
            const ImVec4 head(0.95f, 0.78f, 0.45f, 1.0f);
            // the list spans the whole width (its scrollbar sits at the edge of the screen), the controls keep their margins
            ImGui::SetCursorPos(ImVec2(0.0f, y));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f * u, 0.0f));
            ImGui::BeginChild("##settings", ImVec2(W, H - y - 84.0f * u), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoBackground);
            ImGui::PopStyleVar();
            if (settings_first_frame) { ImGui::SetScrollY(0.0f); settings_first_frame = false; }
            ImGui::PushItemWidth(-1.0f);
            auto check = [&](const char* id, const char* label, bool* v) {
                ImGui::Checkbox(id, v);
                ImGui::SameLine();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(label);
            };

            ImGui::TextColored(head, "Graphics");
            {
                // the same choices as the PC launcher
                const float opts[] = { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
                const char* names[] = { "Render scale: 75% of the screen", "Render scale: 100% (default)", "Render scale: 125%", "Render scale: 150%", "Render scale: 200% (supersampling)" };
                int sel = 1;
                for (int k = 0; k < 5; ++k) if (g_config.render_scale > opts[k] - 0.01f && g_config.render_scale < opts[k] + 0.01f) sel = k;
                if (ImGui::Combo("##rs", &sel, names, 5)) g_config.render_scale = opts[sel];
            }
            check("##fit", "Fill the whole screen", &g_config.screen_fit);
            {
                // (applied at once: the activity reads the setting from the file)
                const bool before = g_config.immersive;
                check("##imm", "Immersive mode (hide the system bars)", &g_config.immersive);
                if (before != g_config.immersive) { g_config.save("config.ini"); call_activity("refreshSystemUi"); }
            }
            check("##lprof", "Log which scripts take the time (for finding what is slow; slows the game a little)", &g_config.lua_profile);
            {
                const int caps[] = { 30, 60, 90, 120 };
                const char* names[] = { "Frame rate cap: 30", "Frame rate cap: 60", "Frame rate cap: 90", "Frame rate cap: 120" };
                int sel = 1;
                for (int k = 0; k < 4; ++k) if (g_config.target_fps == caps[k]) sel = k;
                if (ImGui::Combo("##fps", &sel, names, 4)) g_config.target_fps = caps[sel];
            }
            {
                const int aas[] = { 0, 2, 4 };
                const char* names[] = { "Antialiasing: off", "Antialiasing: 2x (if the device allows)", "Antialiasing: 4x (if the device allows)" };
                int sel = 2;
                for (int k = 0; k < 3; ++k) if (g_config.antialiasing == aas[k]) sel = k;
                if (ImGui::Combo("##aa", &sel, names, 3)) g_config.antialiasing = aas[sel];
            }

            ImGui::Dummy(ImVec2(0, 2.0f * u));
            ImGui::TextColored(head, "Mods");
            check("##skins", "Unlock all character skins", &g_config.mod_unlock_all_skins);
            check("##cuskins", "Custom skins (your own models and textures)", &g_config.mod_custom_skins);
            check("##dahaka", "Dahaka's fingers in front of the home screen lightning", &g_config.mod_dahaka_lightning);
            check("##qrings", "Show the parkour rings in quest runs", &g_config.mod_quest_rings);
            check("##carpet", "Carpet stays under the rider's feet", &g_config.mod_carpet_feet);
            check("##adaptp", "Thin out the ambient particles when a run is too slow", &g_config.mod_adaptive_particles);

            ImGui::Dummy(ImVec2(0, 2.0f * u));
            ImGui::TextColored(head, "Developer");
            check("##diag", "Developer diagnostics (verbose log, debug switches)", &g_config.diagnostics);

            ImGui::Dummy(ImVec2(0, 2.0f * u));
            ImGui::TextColored(head, "Audio");
            ImGui::SliderInt("##mv", &g_config.music_volume, 0, 100, "Music volume %d%%");
            ImGui::SliderInt("##sv", &g_config.sfx_volume, 0, 100, "Effects volume %d%%");

            ImGui::Dummy(ImVec2(0, 2.0f * u));
            ImGui::TextColored(head, "Launcher");
            check("##showl", "Show this screen at every start", &g_config.show_launcher);
            ImGui::TextWrapped("Otherwise: long-press the app icon and choose Settings.");

            ImGui::Dummy(ImVec2(0, 2.0f * u));
            ImGui::TextColored(head, "Data");
            if (s_sizes_ready.load()) ImGui::Text("Game data %s, saves %s", pretty_size(s_data_bytes.load()).c_str(), pretty_size(s_save_bytes.load()).c_str());
            else ImGui::TextUnformatted("Measuring the storage used...");
            if (ImGui::Button("Import the game file (.ipa) again", ImVec2(-1.0f, 34.0f * u))) { reimport = true; failure.clear(); }
            if (!confirm_reset) {
                if (ImGui::Button(saves_reset ? "Save game deleted" : "Reset the save game", ImVec2(-1.0f, 34.0f * u)) && !saves_reset) confirm_reset = true;
            } else {
                ImGui::TextWrapped("All progress will be deleted. This cannot be undone.");
                const float hw = (ImGui::GetContentRegionAvail().x - style.ItemSpacing.x) * 0.5f;
                if (ImGui::Button("Delete", ImVec2(hw, 34.0f * u))) {
                    std::error_code ec;
                    std::filesystem::remove_all("saves", ec);
                    confirm_reset = false; saves_reset = true; s_save_bytes.store(0);
                }
                ImGui::SameLine();
                if (ImGui::Button("Keep", ImVec2(hw, 34.0f * u))) confirm_reset = false;
            }
            if (ImGui::Button("Share the log files", ImVec2(-1.0f, 34.0f * u))) call_activity("shareLogs");
            if (ImGui::Button(logs_cleared ? "Logs deleted" : "Delete the log files", ImVec2(-1.0f, 34.0f * u)) && !logs_cleared) {
                std::error_code ec;
                std::filesystem::remove_all("logs", ec);
                logs_cleared = true;
            }
            ImGui::PopItemWidth();
            if (std::getenv("TIMERUN_TALL")) ImGui::Dummy(ImVec2(0, 500.0f * u));   // (diagnostic: a list taller than the screen)
            // a finger dragged over the list scrolls it (the sliders and buttons keep their own drags)
            // a finger dragged over an empty place of the list (not over a control that has taken the touch) scrolls it
            {
                ImGuiContext& g = *ImGui::GetCurrentContext();
                ImGuiWindow* w = ImGui::GetCurrentWindow();
                const bool control_active = g.ActiveId != 0 && g.ActiveId != w->MoveId && g.ActiveId != w->RootWindow->MoveId && g.ActiveId != w->ID;
                if (finger_scroll != 0.0f && !control_active) ImGui::SetScrollY(ImGui::GetScrollY() - finger_scroll);
            }
            ImGui::EndChild();

            ImGui::SetCursorPos(ImVec2(16.0f * u, H - 72.0f * u));
            if (ImGui::Button("Save and play", ImVec2(W - 32.0f * u, 56.0f * u))) {
                g_config.save("config.ini");
                restart_timer = 0.05f;
            }
        } else {
            std::string status;
            if (restart_timer >= 0.0f) status = s_extract_done.load() ? (settings ? "Game data ready. Starting..." : "Game data ready. Opening the launcher...") : "Starting...";
            else if (extracting) { std::lock_guard<std::mutex> lock(s_mutex); status = s_status; }
            else if (importing) status = "Copying the selected file...";
            else if (!failure.empty()) status = failure;
            else status = "The game's data has to be extracted from your own copy of the game: choose the .ipa file of Prince of Persia: Time Run (v2.0.5).";

            ImGui::SetCursorPos(ImVec2(16.0f * u, y));
            ImGui::PushTextWrapPos(W - 16.0f * u);
            ImGui::TextUnformatted(status.c_str());
            ImGui::PopTextWrapPos();
            ImGui::Dummy(ImVec2(0, 10.0f * u));

            if (extracting || importing) {
                const float p = extracting ? s_progress.load() : (float)s_copy_percent.load() / 100.0f;
                ImGui::SetCursorPosX(16.0f * u);
                ImGui::ProgressBar(p, ImVec2(W - 32.0f * u, 22.0f * u));
            } else if (restart_timer < 0.0f) {
                ImGui::SetCursorPosX(16.0f * u);
                if (ImGui::Button(failure.empty() ? "Select game file (.ipa)" : "Try again", ImVec2(W - 32.0f * u, 52.0f * u))) {
                    failure.clear();
                    s_copy_percent.store(0);
                    call_activity("pickIpa");
                }
                if (settings && reimport) {
                    ImGui::SetCursorPosX(16.0f * u);
                    if (ImGui::Button("Back", ImVec2(W - 32.0f * u, 44.0f * u))) { reimport = false; failure.clear(); }
                }
            }
        }
        ImGui::End();

        if (restart_timer >= 0.0f) {
            restart_timer -= io.DeltaTime;
            if (restart_timer < 0.0f) {
                // after the first extraction the launcher settings open (to set the game up before the first run); every other restart goes into the game
                call_activity(settings ? "restartApp" : "openLauncherSettings");
                restart_timer = 1000.0f;
            }
        }

        finger_scroll = 0.0f;
        ImGui::Render();
        glViewport(0, 0, (int)W, (int)H);
        glClearColor(0.05f, 0.02f, 0.02f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(window);
    }

    if (s_thread.joinable()) s_thread.join();
    if (size_thread.joinable()) size_thread.join();
    ImGui_ImplOpenGL2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DeleteContext(gl);
    SDL_DestroyWindow(window);
    return 0;
}
