#pragma once
#include <SDL_gamecontroller.h>
struct SDL_Window;

// The game controller as a mouse (PC; off by default, the launcher's Controls tab): the right stick moves the mouse cursor over the game's window
// and one of the triggers is the left button: a tap on the screen, or a drag while it is held and the stick moves.
// Call once per frame after the SDL events; pad may be null (no controller), dt is the frame's time in seconds.
void PadCursor_Update(SDL_Window* window, SDL_GameController* pad, float dt);
