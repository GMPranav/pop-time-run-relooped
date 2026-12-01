#pragma once
struct SDL_Window;   // (all this header needs of SDL)

struct RendererConfig {
    int logical_width = 640;
    int logical_height = 1136;
};

// What the last frame cost inside the renderer (ms), for the performance log.
struct RendererPerf {
    double gather_ms = 0, scene3d_ms = 0, gui_ms = 0, particles_ms = 0, postfx_ms = 0;   // (particles are part of the camera times)
    int meshes = 0, drawn = 0;
};
void Renderer_TakePerf(RendererPerf& out);   // the cost of the frame just rendered
struct lua_State;

bool Renderer_Init(SDL_Window* window, bool vsync);
void Renderer_Shutdown();
void Renderer_BeginFrame();
void Renderer_RenderScene(lua_State* L);
void Renderer_SetProfile(bool on);   // --perf: print per-phase timings every 100 frames
void Renderer_EndFrame(SDL_Window* window);
void Renderer_SetViewport(int w, int h);
bool Renderer_WindowToViewport(int win_x, int win_y, float& out_norm_x, float& out_norm_y);
// A finger position (0..1 of the window) through the game's box: the window's size now (it changes: the Android window grows when the system bars go away)
bool Renderer_FingerToViewport(float fx, float fy, float& out_norm_x, float& out_norm_y);
void Renderer_SaveScreenshot(const char* filename);

// Wide capture (--record): the 3D scene is rendered at the window's own aspect ratio instead of the
// game's 640:1136 and the 2D GUI is not drawn, so the menu scene can fill e.g. a 16:9 frame.
bool Renderer_IsHudLayer(const char* visibility_flag);   // GUI layers drawn over the whole window with their widgets pinned to its edges
float Renderer_HudMapXZ(float dx, float dz, float half_w, float half_h, bool run_hud);   // the same sideways: a HUD widget's place across the layer's centre -> where it is drawn
void Renderer_HudTouchPos(const char* visibility_flag, float x, float y, float& out_x, float& out_y);   // touch (normalized, box) -> the position of the HUD widget under it
float Renderer_HudExtraDropZ(float z, float half_h);   // the extra drop of the Weekly Hunt button's click effect (z: where the effect is placed, before the shift)
float Renderer_HudMapZ(float dz, float half_h);   // a HUD widget's height over the layer's centre -> where it is drawn (fit mode)
void Renderer_SetSkyClear(bool on);     // the area the 3D scene does not cover (the quest complete scene on a tall window) is cleared to sky blue
void Renderer_SetBottomSides(const char* layer);   // the quest map, the credits: the Back button on that layer goes to the bottom left corner (null: none)
void Renderer_SetBlackCover(bool on);    // the whole frame is drawn black (a page hop the player should not see)
void Renderer_SetEdgePinned(bool on);   // the layer of the pages (credits, fortune cards) is pinned like the HUD
float Renderer_HudExtra();   // the window's extra height over the game's box, in units of the box's half height (0: none)
float Renderer_HudTouchY(const char* visibility_flag, float y);   // touch height (normalized, box) -> the height of the HUD widget under it
void Renderer_SetScreenFit(bool on);   // the 3D scene fills the window, the GUI stays in a centred 640:1136 box
void Renderer_SetWideCapture(bool on, float zoom = 1.0f, float cx = 0.0f, float cy = 0.0f);   // zoom > 1 narrows the field of view
// Reads the frame just rendered (before the buffer swap) as tightly packed RGB, bottom row first.
void Renderer_ReadFrameRGB(unsigned char* out, int w, int h);

// Debug aid: comma separated substrings; any mesh whose name or entity id contains one is not drawn.
void Renderer_SetDebugHideList(const char* comma_separated);
