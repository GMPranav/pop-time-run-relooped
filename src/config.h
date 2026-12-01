#ifndef CONFIG_H
#define CONFIG_H

#include <string>
#include <SDL_scancode.h>
#include <SDL_gamecontroller.h>

const char* get_bind_name(int scancode);
const char* get_pad_name(int pad_btn);

struct GameConfig {
    // Graphics Settings
    int window_width = 640;
    int window_height = 1136;
    bool fullscreen = false;
    bool vsync = true;
    bool screen_fit = true;    // the 3D scene fills the window, the GUI keeps its 9:16 box (on by default)
    float render_scale = 1.0f; // 3D scene resolution relative to the window (0.5 .. 2; above 1 is supersampling)
    int antialiasing = 4; // MSAA samples for the 3D scene (0 = off, 2 / 4 / 8)
    int target_fps = 60; // 30, 60, 120, 144, 240
    int aspect_preset = 0; // 0: 640x1136, 1: 720x1280, 2: 1080x1920, 3: Custom
    std::string window_title = "Prince of Persia: Time Run Relooped";

    // Primary Keyboard Controls (SDL_Scancode)
    int key_up = SDL_SCANCODE_W;        // W: Jump
    int key_down = SDL_SCANCODE_S;      // S: Slide / Roll
    int key_left = SDL_SCANCODE_A;      // A: Turn / Dodge Left
    int key_right = SDL_SCANCODE_D;     // D: Turn / Dodge Right
    int key_jump = SDL_SCANCODE_SPACE;  // Space: Jump
    int key_slide = SDL_SCANCODE_LSHIFT;// Left Shift: Slide
    int key_rewind = SDL_SCANCODE_R;    // R: Time Rewind
    int key_back = SDL_SCANCODE_ESCAPE; // Esc: Back / Cancel
    int key_pause = SDL_SCANCODE_P;     // P: Pause Game

    // Secondary Keyboard Controls (SDL_Scancode)
    int key_sec_up = SDL_SCANCODE_UP;
    int key_sec_down = SDL_SCANCODE_DOWN;
    int key_sec_left = SDL_SCANCODE_LEFT;
    int key_sec_right = SDL_SCANCODE_RIGHT;

    // Gamepad Controls (SDL_GameControllerButton)
    int pad_up = SDL_CONTROLLER_BUTTON_DPAD_UP;
    int pad_down = SDL_CONTROLLER_BUTTON_DPAD_DOWN;
    int pad_left = SDL_CONTROLLER_BUTTON_DPAD_LEFT;
    int pad_right = SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
    int pad_jump = SDL_CONTROLLER_BUTTON_A;
    int pad_slide = SDL_CONTROLLER_BUTTON_B;
    int pad_rewind = SDL_CONTROLLER_BUTTON_X;
    int pad_back = SDL_CONTROLLER_BUTTON_BACK;
    int pad_pause = SDL_CONTROLLER_BUTTON_START;

    // The game controller as a mouse (PC, src/runtime/pad_cursor.cpp)
    bool pad_mouse = false;              // the right stick moves the mouse cursor, a trigger clicks
    bool pad_mouse_left_trigger = false; // which trigger is the left button (false: the right one)
    int pad_mouse_speed = 100;           // cursor speed in percent (25 .. 300)

    // Soft mods: optional changes to the game's progression / content (see docs/MODS.md).  On by default, except the ones marked off.
    bool mod_remove_social = true;    // always on: the social / online features and the buy buttons are taken out of the menus (docs/MODS.md)
    bool lua_profile = false;        // log which scripts the Lua time goes to ([LUAPROF], every 2400 frames); slows the game a little
    bool immersive = true;            // Android: the status bar and the navigation buttons are hidden
    bool show_launcher = false;       // Android: the launcher / settings screen is shown at every start (otherwise: from the app shortcut)
    bool mod_unlock_all_skins = true;   // every character skin is available in the shop from the start
    bool mod_adaptive_particles = true; // when a run is too slow for 60 fps the ambient particles (leaves, embers) are thinned out until it is not, and come back after
    bool mod_custom_skins = false;       // OFF by default: character models and textures in game/data/mods/custom_skins replace the game's own (made with tools/skin_tool, docs/SKIN_TOOL.md)
    bool diagnostics = false;           // [Debug] Diagnostics: the developer diagnostics (verbose log, TIMERUN_* switches, --log-anims ...) in a release build; a debug build always has them (src/diagnostics.h)
    bool mod_dahaka_lightning = true;   // home screen: the lightning bolt comes out of Dahaka's right palm with his fingers in front of it (docs/MODS.md, DahakaLightningDepth)
    bool mod_quest_rings = true;        // a quest run marks the parkour spots of the vortex barriers with a ring too (the original game does it in the endless run only)
    bool mod_carpet_feet = true;        // cave carpet ride: the carpet is raised or lowered to meet the rider's feet (docs/MODS.md, CarpetFollowsFeet)

    // Audio Settings
    int music_volume = 100;
    int sfx_volume = 100;

    void reset_to_defaults();
    bool load(const char *path = "config.ini");
    bool save(const char *path = "config.ini") const;
};

extern GameConfig g_config;

void Config_Init();

#endif // CONFIG_H
