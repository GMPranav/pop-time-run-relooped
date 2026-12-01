#pragma once
#include <string>
#include <vector>

struct NativeTouchEvent {
    int id;
    std::string state; // "Pressed", "Moved", "Released", "Canceled"
    float x;
    float y;
    double timestamp;
};

void Input_Init();
void Input_PushTouch(int id, const char* state, float norm_x, float norm_y);
// What a key or a gamepad button means in the game.  The bindings are the ones of config.ini (src/config.h): the primary, secondary,
// jump and slide keys, and the pad buttons; they come from the launcher's Controls tab.
enum class InputAction { None, Up, Down, Left, Right };   // Up = jump, Down = slide / roll
InputAction Input_ActionForKey(int sdl_keycode);
InputAction Input_ActionForPadButton(int controller_button);
const char* Input_ActionName(InputAction action);          // "Up", "Down", "Left", "Right" (the names the game's OnSwipe handlers use)
bool Input_IsFlyKey(int sdl_keycode);                      // the jump key: held on the carpet ride it is the fly button
bool Input_IsKey(int sdl_keycode, int config_scancode);    // sdl_keycode is the key bound to that scancode
void Input_PushActionGesture(InputAction action);          // the action as a short swipe on the screen (menus)
void Input_PushListScroll(InputAction action);             // Up / Down on a page with an upright list (or the quest map): moves the view that way
const std::vector<NativeTouchEvent>& Input_GetTouchEvents();
void Input_EndFrame();
