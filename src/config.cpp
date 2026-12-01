// The settings: GameConfig (config.h) read from and written to game/config.ini (sections such as [Graphics], [Keyboard], [Mods]).
// reset_to_defaults() holds every default; load() ignores unknown keys, so an old config file keeps working; save() writes the whole file back.

#include "platform_compat.h"
#include "config.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <filesystem>
#include <SDL.h>

GameConfig g_config;

static void trim(char *s) {
    char *p = s;
    while (*p && isspace((unsigned char)*p)) p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) {
        s[--len] = '\0';
    }
}

void GameConfig::reset_to_defaults() {
#ifdef __ANDROID__
    window_width = 640;
    window_height = 1136;
    fullscreen = false;
#else
    // PC: borderless fullscreen (the desktop's size is used), 16:9 when windowed: the widest shape the GUI is laid out for (docs/SCREEN_FIT.md)
    window_width = 1280;
    window_height = 720;
    fullscreen = true;
#endif
    vsync = true;
    antialiasing = 4;
    render_scale = 1.0f;
    screen_fit = true;
    target_fps = 60;
    aspect_preset = 0;
    window_title = "Prince of Persia: Time Run Relooped";

    key_up = SDL_SCANCODE_W;
    key_down = SDL_SCANCODE_S;
    key_left = SDL_SCANCODE_A;
    key_right = SDL_SCANCODE_D;
    key_jump = SDL_SCANCODE_SPACE;
    key_slide = SDL_SCANCODE_LSHIFT;
    key_rewind = SDL_SCANCODE_R;
    key_back = SDL_SCANCODE_ESCAPE;
    key_pause = SDL_SCANCODE_P;

    key_sec_up = SDL_SCANCODE_UP;
    key_sec_down = SDL_SCANCODE_DOWN;
    key_sec_left = SDL_SCANCODE_LEFT;
    key_sec_right = SDL_SCANCODE_RIGHT;

    pad_up = SDL_CONTROLLER_BUTTON_DPAD_UP;
    pad_down = SDL_CONTROLLER_BUTTON_DPAD_DOWN;
    pad_left = SDL_CONTROLLER_BUTTON_DPAD_LEFT;
    pad_right = SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
    pad_jump = SDL_CONTROLLER_BUTTON_A;
    pad_slide = SDL_CONTROLLER_BUTTON_B;
    pad_rewind = SDL_CONTROLLER_BUTTON_X;
    pad_back = SDL_CONTROLLER_BUTTON_BACK;
    pad_pause = SDL_CONTROLLER_BUTTON_START;
    pad_mouse = false;
    pad_mouse_left_trigger = false;
    pad_mouse_speed = 100;

    diagnostics = false;
    mod_dahaka_lightning = true;
    mod_unlock_all_skins = true;
    mod_custom_skins = false;
    mod_quest_rings = true;
    mod_carpet_feet = true;
    mod_adaptive_particles = true;
    mod_remove_social = true;

    music_volume = 100;
    sfx_volume = 100;
}

static int parse_bind_value(const char *val) {
    if (!val || val[0] == '\0') return 0;
    char *end = nullptr;
    long num = strtol(val, &end, 10);
    if (end && *end == '\0') return (int)num;
    SDL_Scancode sc = SDL_GetScancodeFromName(val);
    if (sc != SDL_SCANCODE_UNKNOWN) return (int)sc;
    return 0;
}

static int parse_pad_value(const char *val) {
    if (!val || val[0] == '\0') return -1;
    char *end = nullptr;
    long num = strtol(val, &end, 10);
    if (end && *end == '\0') return (int)num;
    if (_stricmp(val, "A") == 0) return SDL_CONTROLLER_BUTTON_A;
    if (_stricmp(val, "B") == 0) return SDL_CONTROLLER_BUTTON_B;
    if (_stricmp(val, "X") == 0) return SDL_CONTROLLER_BUTTON_X;
    if (_stricmp(val, "Y") == 0) return SDL_CONTROLLER_BUTTON_Y;
    if (_stricmp(val, "Back") == 0) return SDL_CONTROLLER_BUTTON_BACK;
    if (_stricmp(val, "Start") == 0) return SDL_CONTROLLER_BUTTON_START;
    if (_stricmp(val, "DpadUp") == 0) return SDL_CONTROLLER_BUTTON_DPAD_UP;
    if (_stricmp(val, "DpadDown") == 0) return SDL_CONTROLLER_BUTTON_DPAD_DOWN;
    if (_stricmp(val, "DpadLeft") == 0) return SDL_CONTROLLER_BUTTON_DPAD_LEFT;
    if (_stricmp(val, "DpadRight") == 0) return SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
    return -1;
}

bool GameConfig::load(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return false;

    char line[256];
    char section[64] = "";

    while (fgets(line, sizeof(line), f)) {
        trim(line);
        if (line[0] == ';' || line[0] == '#' || line[0] == '\0') continue;

        if (line[0] == '[' && line[strlen(line) - 1] == ']') {
            line[strlen(line) - 1] = '\0';
            strncpy(section, line + 1, sizeof(section) - 1);
            continue;
        }

        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char *key = line;
        char *val = eq + 1;
        trim(key);
        trim(val);

        if (_stricmp(section, "Graphics") == 0) {
            if (_stricmp(key, "Width") == 0) window_width = atoi(val);
            else if (_stricmp(key, "Height") == 0) window_height = atoi(val);
            else if (_stricmp(key, "Fullscreen") == 0) fullscreen = (atoi(val) != 0);
            else if (_stricmp(key, "VSync") == 0) vsync = (atoi(val) != 0);
            else if (_stricmp(key, "Antialiasing") == 0) antialiasing = atoi(val);
            else if (_stricmp(key, "RenderScale") == 0) render_scale = (float)atof(val);
            else if (_stricmp(key, "ScreenFit") == 0) screen_fit = (atoi(val) != 0);
            else if (_stricmp(key, "FPSLimit") == 0) target_fps = atoi(val);
            else if (_stricmp(key, "AspectPreset") == 0) aspect_preset = atoi(val);
        } else if (_stricmp(section, "Keyboard") == 0) {
            if (_stricmp(key, "KeyUp") == 0) key_up = parse_bind_value(val);
            else if (_stricmp(key, "KeyDown") == 0) key_down = parse_bind_value(val);
            else if (_stricmp(key, "KeyLeft") == 0) key_left = parse_bind_value(val);
            else if (_stricmp(key, "KeyRight") == 0) key_right = parse_bind_value(val);
            else if (_stricmp(key, "KeyJump") == 0) key_jump = parse_bind_value(val);
            else if (_stricmp(key, "KeySlide") == 0) key_slide = parse_bind_value(val);
            else if (_stricmp(key, "KeyRewind") == 0) key_rewind = parse_bind_value(val);
            else if (_stricmp(key, "KeyBack") == 0) key_back = parse_bind_value(val);
            else if (_stricmp(key, "KeyPause") == 0) key_pause = parse_bind_value(val);
            else if (_stricmp(key, "KeySecUp") == 0) key_sec_up = parse_bind_value(val);
            else if (_stricmp(key, "KeySecDown") == 0) key_sec_down = parse_bind_value(val);
            else if (_stricmp(key, "KeySecLeft") == 0) key_sec_left = parse_bind_value(val);
            else if (_stricmp(key, "KeySecRight") == 0) key_sec_right = parse_bind_value(val);
        } else if (_stricmp(section, "Gamepad") == 0) {
            if (_stricmp(key, "PadUp") == 0) pad_up = parse_pad_value(val);
            else if (_stricmp(key, "PadDown") == 0) pad_down = parse_pad_value(val);
            else if (_stricmp(key, "PadLeft") == 0) pad_left = parse_pad_value(val);
            else if (_stricmp(key, "PadRight") == 0) pad_right = parse_pad_value(val);
            else if (_stricmp(key, "PadJump") == 0) pad_jump = parse_pad_value(val);
            else if (_stricmp(key, "PadSlide") == 0) pad_slide = parse_pad_value(val);
            else if (_stricmp(key, "PadRewind") == 0) pad_rewind = parse_pad_value(val);
            else if (_stricmp(key, "PadBack") == 0) pad_back = parse_pad_value(val);
            else if (_stricmp(key, "PadPause") == 0) pad_pause = parse_pad_value(val);
            else if (_stricmp(key, "RightStickMouse") == 0) pad_mouse = (atoi(val) != 0);
            else if (_stricmp(key, "MouseClickTrigger") == 0) pad_mouse_left_trigger = (_stricmp(val, "Left") == 0);
            else if (_stricmp(key, "MouseSpeed") == 0) pad_mouse_speed = atoi(val);
        } else if (_stricmp(section, "Android") == 0) {
            if (_stricmp(key, "Immersive") == 0) immersive = (atoi(val) != 0);
            if (_stricmp(key, "ShowLauncher") == 0) show_launcher = (atoi(val) != 0);
            if (_stricmp(key, "LuaProfile") == 0) lua_profile = (atoi(val) != 0);
        } else if (_stricmp(section, "Enhancements") == 0) {
            // (old files: this was the only "enhancement"; it is a soft mod now, the key is still read so the choice is kept)
            if (_stricmp(key, "DahakaLightningDepth") == 0) mod_dahaka_lightning = (atoi(val) != 0);
        } else if (_stricmp(section, "Debug") == 0) {
            if (_stricmp(key, "Diagnostics") == 0) diagnostics = (atoi(val) != 0);
        } else if (_stricmp(section, "Mods") == 0) {
            if (_stricmp(key, "DahakaLightningDepth") == 0) mod_dahaka_lightning = (atoi(val) != 0);
            if (_stricmp(key, "UnlockAllSkins") == 0) mod_unlock_all_skins = (atoi(val) != 0);
            else if (_stricmp(key, "CustomSkins") == 0 || _stricmp(key, "AccurateSkins") == 0) mod_custom_skins = (atoi(val) != 0);   // (AccurateSkins: the former name)
            else if (_stricmp(key, "QuestSweetSpotRings") == 0) mod_quest_rings = (atoi(val) != 0);
            else if (_stricmp(key, "CarpetFollowsFeet") == 0) mod_carpet_feet = (atoi(val) != 0);
            else if (_stricmp(key, "AdaptiveParticles") == 0) mod_adaptive_particles = (atoi(val) != 0);
            // (RemoveMicrotransactions / RemoveSocial: no longer a setting, the social features and the buy buttons are always out of the menus; old files may still have the key)
        } else if (_stricmp(section, "Audio") == 0) {
            if (_stricmp(key, "MusicVolume") == 0) music_volume = atoi(val);
            else if (_stricmp(key, "SFXVolume") == 0) sfx_volume = atoi(val);
        }
    }
    fclose(f);

    if (window_width < 320) window_width = 640;
    if (window_height < 480) window_height = 1136;
    if (target_fps <= 0) target_fps = 60;
    if (pad_mouse_speed < 25) pad_mouse_speed = 25;
    if (pad_mouse_speed > 300) pad_mouse_speed = 300;

    printf("[Config] Loaded %s (%dx%d, Fullscreen=%d, VSync=%d, FPS=%d)\n",
           path, window_width, window_height, (int)fullscreen, (int)vsync, target_fps);
    return true;
}

bool GameConfig::save(const char *path) const {
    FILE *f = fopen(path, "w");
    if (!f) return false;

    fprintf(f, "; Prince of Persia: Time Run Relooped Configuration\n\n");

    fprintf(f, "[Graphics]\n");
    fprintf(f, "Width = %d\n", window_width);
    fprintf(f, "Height = %d\n", window_height);
    fprintf(f, "Fullscreen = %d\n", fullscreen ? 1 : 0);
    fprintf(f, "VSync = %d\n", vsync ? 1 : 0);
    fprintf(f, "Antialiasing = %d\n", antialiasing);
    fprintf(f, "RenderScale = %.2f\n", render_scale);
    fprintf(f, "ScreenFit = %d\n", screen_fit ? 1 : 0);
    fprintf(f, "FPSLimit = %d\n", target_fps);
    fprintf(f, "AspectPreset = %d\n\n", aspect_preset);

    fprintf(f, "[Keyboard]\n");
    fprintf(f, "KeyUp = %d\n", key_up);
    fprintf(f, "KeyDown = %d\n", key_down);
    fprintf(f, "KeyLeft = %d\n", key_left);
    fprintf(f, "KeyRight = %d\n", key_right);
    fprintf(f, "KeyJump = %d\n", key_jump);
    fprintf(f, "KeySlide = %d\n", key_slide);
    fprintf(f, "KeyRewind = %d\n", key_rewind);
    fprintf(f, "KeyBack = %d\n", key_back);
    fprintf(f, "KeyPause = %d\n", key_pause);
    fprintf(f, "KeySecUp = %d\n", key_sec_up);
    fprintf(f, "KeySecDown = %d\n", key_sec_down);
    fprintf(f, "KeySecLeft = %d\n", key_sec_left);
    fprintf(f, "KeySecRight = %d\n\n", key_sec_right);

    fprintf(f, "[Gamepad]\n");
    fprintf(f, "PadUp = %d\n", pad_up);
    fprintf(f, "PadDown = %d\n", pad_down);
    fprintf(f, "PadLeft = %d\n", pad_left);
    fprintf(f, "PadRight = %d\n", pad_right);
    fprintf(f, "PadJump = %d\n", pad_jump);
    fprintf(f, "PadSlide = %d\n", pad_slide);
    fprintf(f, "PadRewind = %d\n", pad_rewind);
    fprintf(f, "PadBack = %d\n", pad_back);
    fprintf(f, "PadPause = %d\n", pad_pause);
    fprintf(f, "; PC: 1 = the right stick moves the mouse cursor and a trigger (Right or Left) is the left button; speed in percent (25 .. 300)\n");
    fprintf(f, "RightStickMouse = %d\n", pad_mouse ? 1 : 0);
    fprintf(f, "MouseClickTrigger = %s\n", pad_mouse_left_trigger ? "Left" : "Right");
    fprintf(f, "MouseSpeed = %d\n\n", pad_mouse_speed);

    fprintf(f, "[Mods]\n");
    fprintf(f, "; 1 = turn the soft mod on (docs/MODS.md)\n");
    fprintf(f, "DahakaLightningDepth = %d\n", mod_dahaka_lightning ? 1 : 0);
    fprintf(f, "UnlockAllSkins = %d\n", mod_unlock_all_skins ? 1 : 0);
    fprintf(f, "CustomSkins = %d\n", mod_custom_skins ? 1 : 0);
    fprintf(f, "QuestSweetSpotRings = %d\n", mod_quest_rings ? 1 : 0);
    fprintf(f, "CarpetFollowsFeet = %d\n", mod_carpet_feet ? 1 : 0);
    fprintf(f, "AdaptiveParticles = %d\n\n", mod_adaptive_particles ? 1 : 0);

    fprintf(f, "[Debug]\n");
    fprintf(f, "; 1 = developer diagnostics in a release build: verbose log and the TIMERUN_* debug switches (src/diagnostics.h, docs/LOGGING.md)\n");
    fprintf(f, "Diagnostics = %d\n\n", diagnostics ? 1 : 0);

    fprintf(f, "[Android]\n");
    fprintf(f, "; 1 = show the launcher / settings screen at every start (otherwise: long-press the app icon and choose Settings)\n");
    fprintf(f, "Immersive = %d\n", immersive ? 1 : 0);
    fprintf(f, "ShowLauncher = %d\n\n", show_launcher ? 1 : 0);

    fprintf(f, "[Audio]\n");
    fprintf(f, "MusicVolume = %d\n", music_volume);
    fprintf(f, "SFXVolume = %d\n", sfx_volume);

    fclose(f);
    printf("[Config] Saved configuration to %s\n", path);
    return true;
}

const char* get_bind_name(int scancode) {
    if (scancode <= 0) return "None";
    const char *name = SDL_GetScancodeName((SDL_Scancode)scancode);
    if (!name || name[0] == '\0') return "Unknown";
    return name;
}

const char* get_pad_name(int pad_btn) {
    switch (pad_btn) {
        case SDL_CONTROLLER_BUTTON_A: return "A / Cross";
        case SDL_CONTROLLER_BUTTON_B: return "B / Circle";
        case SDL_CONTROLLER_BUTTON_X: return "X / Square";
        case SDL_CONTROLLER_BUTTON_Y: return "Y / Triangle";
        case SDL_CONTROLLER_BUTTON_BACK: return "Back / Select";
        case SDL_CONTROLLER_BUTTON_GUIDE: return "Guide";
        case SDL_CONTROLLER_BUTTON_START: return "Start";
        case SDL_CONTROLLER_BUTTON_LEFTSTICK: return "Left Stick Click";
        case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return "Right Stick Click";
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return "LB / L1";
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return "RB / R1";
        case SDL_CONTROLLER_BUTTON_DPAD_UP: return "D-Pad Up";
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return "D-Pad Down";
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return "D-Pad Left";
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return "D-Pad Right";
        default: return "Unassigned";
    }
}

void Config_Init() {
    g_config.reset_to_defaults();
    if (!g_config.load("config.ini")) {
        if (!g_config.load("game/config.ini")) {
            g_config.save("config.ini");
        }
    }
}
