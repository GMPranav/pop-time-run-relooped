#include "pad_cursor.h"
#include "config.h"
#include "input_manager.h"
#include "render/renderer/renderer.h"
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>

#ifdef __ANDROID__
void PadCursor_Update(SDL_Window*, SDL_GameController*, float) {}   // no mouse cursor on a phone
#else
namespace {
const float kDeadZone = 0.18f;       // part of the stick's travel that does nothing (a worn stick does not rest at zero)
const float kFullSpeed = 1.2f;       // window heights per second with the stick all the way out, at 100 % speed
const int kTriggerPress = 16000;     // trigger travel (0 .. 32767) that presses the button ...
const int kTriggerRelease = 9000;    // ... and below which it is let go again

float s_x = 0.0f, s_y = 0.0f;        // the cursor with the fraction of a pixel the system cursor cannot hold
int s_set_x = -10000, s_set_y = -10000;   // where the stick put it last
bool s_held = false;
int s_touch_x = 0, s_touch_y = 0;    // where the held button was reported last

void touch(const char* state, int x, int y) {
    float nx = 0.5f, ny = 0.5f;
    if (Renderer_WindowToViewport(x, y, nx, ny)) Input_PushTouch(0, state, nx, ny);   // (the same touch as the mouse's left button)
    s_touch_x = x;
    s_touch_y = y;
}

void release() {
    if (!s_held) return;
    s_held = false;
    touch("Released", s_touch_x, s_touch_y);
}
}

void PadCursor_Update(SDL_Window* window, SDL_GameController* pad, float dt) {
    if (!g_config.pad_mouse || !pad || !(SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS)) {   // (never move the cursor of another program)
        release();
        return;
    }
    int w = 0, h = 0, win_x = 0, win_y = 0, x = 0, y = 0;
    SDL_GetWindowSize(window, &w, &h);
    SDL_GetWindowPosition(window, &win_x, &win_y);
    SDL_GetGlobalMouseState(&x, &y);   // (also right when the mouse has left the window)
    x -= win_x;
    y -= win_y;

    const float sx = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_RIGHTX) / 32767.0f;
    const float sy = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_RIGHTY) / 32767.0f;
    const float length = std::sqrt(sx * sx + sy * sy);
    if (length > kDeadZone && w > 0 && h > 0) {
        if (std::abs(x - s_set_x) > 2 || std::abs(y - s_set_y) > 2) {   // the mouse moved the cursor since: go on from there
            s_x = (float)x;
            s_y = (float)y;
        }
        // squared: slow and exact near the middle, fast at the rim
        const float push = std::min(1.0f, (length - kDeadZone) / (1.0f - kDeadZone));
        const float step = push * push * kFullSpeed * (float)h * (float)g_config.pad_mouse_speed / 100.0f * dt;
        s_x = std::clamp(s_x + sx / length * step, 0.0f, (float)(w - 1));
        s_y = std::clamp(s_y + sy / length * step, 0.0f, (float)(h - 1));
        s_set_x = (int)std::lround(s_x);
        s_set_y = (int)std::lround(s_y);
        if (s_set_x != x || s_set_y != y) SDL_WarpMouseInWindow(window, s_set_x, s_set_y);
        x = s_set_x;
        y = s_set_y;
    }

    const int trigger = SDL_GameControllerGetAxis(pad, g_config.pad_mouse_left_trigger ? SDL_CONTROLLER_AXIS_TRIGGERLEFT : SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
    if (!s_held) {
        if (trigger > kTriggerPress && x >= 0 && y >= 0 && x < w && y < h) {
            s_held = true;
            touch("Pressed", x, y);
        }
    } else if (trigger < kTriggerRelease) {
        s_held = false;
        touch("Released", x, y);
    } else if (x != s_touch_x || y != s_touch_y) {
        touch("Moved", x, y);
    }
}
#endif
