#include "input_manager.h"
#include "config.h"
#include <SDL.h>
#include <vector>
#include <iostream>

static std::vector<NativeTouchEvent> s_pending_events;
static std::vector<NativeTouchEvent> s_active_events;
// Events of a key-generated swipe that are delivered a few frames later: scroll lists derive the
// swipe speed from the time between press and release, which a keypress would make zero.
struct DelayedEvent { int frames; NativeTouchEvent ev; };
static std::vector<DelayedEvent> s_delayed;

void Input_Init() {
    s_pending_events.clear();
    s_active_events.clear();
}

void Input_PushTouch(int id, const char* state, float norm_x, float norm_y) {
    NativeTouchEvent ev;
    ev.id = id;
    ev.state = state;
    ev.x = norm_x;
    ev.y = norm_y;
    ev.timestamp = (double)SDL_GetTicks() * 0.001;
    s_pending_events.push_back(ev);
}

bool Input_IsKey(int sdl_keycode, int config_scancode) {
    return config_scancode != 0 && sdl_keycode == (int)SDL_GetKeyFromScancode((SDL_Scancode)config_scancode);
}

InputAction Input_ActionForKey(int key) {
    const GameConfig& c = g_config;
    if (Input_IsKey(key, c.key_up) || Input_IsKey(key, c.key_sec_up) || Input_IsKey(key, c.key_jump)) return InputAction::Up;
    if (Input_IsKey(key, c.key_down) || Input_IsKey(key, c.key_sec_down) || Input_IsKey(key, c.key_slide)) return InputAction::Down;
    if (Input_IsKey(key, c.key_left) || Input_IsKey(key, c.key_sec_left)) return InputAction::Left;
    if (Input_IsKey(key, c.key_right) || Input_IsKey(key, c.key_sec_right)) return InputAction::Right;
    return InputAction::None;
}

InputAction Input_ActionForPadButton(int button) {
    const GameConfig& c = g_config;
    if (button == c.pad_up || button == c.pad_jump) return InputAction::Up;
    if (button == c.pad_down || button == c.pad_slide) return InputAction::Down;
    if (button == c.pad_left) return InputAction::Left;
    if (button == c.pad_right) return InputAction::Right;
    return InputAction::None;
}

const char* Input_ActionName(InputAction action) {
    switch (action) {
        case InputAction::Up: return "Up";
        case InputAction::Down: return "Down";
        case InputAction::Left: return "Left";
        case InputAction::Right: return "Right";
        default: return nullptr;
    }
}

bool Input_IsFlyKey(int key) { return Input_IsKey(key, g_config.key_jump); }

void Input_PushActionGesture(InputAction action) {
    double now = (double)SDL_GetTicks() * 0.001;
    // Map actions to directional swipes in normalized [0, 1] coordinates
    if (action == InputAction::Down) {
        // Swipe Down on screen = Slide / Roll (PoPSwipeListener: delta.y > 0)
        s_pending_events.push_back({ 0, "Pressed", 0.5f, 0.25f, now });
        s_pending_events.push_back({ 0, "Moved",   0.5f, 0.65f, now + 0.01 });
        s_pending_events.push_back({ 0, "Released",0.5f, 0.80f, now + 0.02 });
    } else if (action == InputAction::Up) {
        // Swipe Up on screen = Jump (PoPSwipeListener: delta.y < 0)
        s_pending_events.push_back({ 0, "Pressed", 0.5f, 0.75f, now });
        s_pending_events.push_back({ 0, "Moved",   0.5f, 0.35f, now + 0.01 });
        s_pending_events.push_back({ 0, "Released",0.5f, 0.20f, now + 0.02 });
    } else if (action == InputAction::Left) {
        // Swipe Left (dodge left / previous shop item).  Kept just above the 0.1 swipe threshold:
        // list widgets turn the swipe length into scroll speed, and a key press is instantaneous.
        s_pending_events.push_back({ 0, "Pressed", 0.535f, 0.50f, now });
        s_delayed.push_back({ 2, { 0, "Moved",   0.50f, 0.50f, 0.0 } });
        s_delayed.push_back({ 4, { 0, "Released",0.465f, 0.50f, 0.0 } });
    } else if (action == InputAction::Right) {
        s_pending_events.push_back({ 0, "Pressed", 0.465f, 0.50f, now });
        s_delayed.push_back({ 2, { 0, "Moved",   0.50f, 0.50f, 0.0 } });
        s_delayed.push_back({ 4, { 0, "Released",0.535f, 0.50f, 0.0 } });
    }
}

void Input_PushListScroll(InputAction action) {
    if (action != InputAction::Up && action != InputAction::Down) return;
    // The finger drags the list, so it goes against the arrow.  The drag stays in the lower half of the screen: every upright list reaches there
    // (the achievements one starts below its header, and ignores a finger that leaves it).
    const float from = action == InputAction::Up ? 0.55f : 0.75f, to = action == InputAction::Up ? 0.75f : 0.55f;
    s_pending_events.push_back({ 0, "Pressed", 0.5f, from, (double)SDL_GetTicks() * 0.001 });
    s_delayed.push_back({ 2, { 0, "Moved",    0.5f, (from + to) * 0.5f, 0.0 } });
    s_delayed.push_back({ 4, { 0, "Released", 0.5f, to, 0.0 } });
}

const std::vector<NativeTouchEvent>& Input_GetTouchEvents() {
    if (!s_pending_events.empty()) {
        s_active_events.insert(s_active_events.end(), s_pending_events.begin(), s_pending_events.end());
        s_pending_events.clear();
    }
    return s_active_events;
}

void Input_EndFrame() {
    for (size_t i = 0; i < s_delayed.size();) {
        if (--s_delayed[i].frames <= 0) {
            s_delayed[i].ev.timestamp = (double)SDL_GetTicks() * 0.001;
            s_pending_events.push_back(s_delayed[i].ev);
            s_delayed.erase(s_delayed.begin() + (long)i);
        } else {
            ++i;
        }
    }
    s_active_events.clear();
}
