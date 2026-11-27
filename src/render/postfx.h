#pragma once
#include "lua_include.h"

// Post processing of the 3D scene, driven by the PostFX node of the current weather preset
// (CurrentPreset.PostFX: ColorGradingEnable / ColorGradingTexture / BloomEnable / Bloom.*).
// Same maths as the original PMaterial_Bloom* / PMaterial_Compositing_BL_CG shaders:
//   scene -> FBO -> [bloom mask -> blur chain] -> colour grading (16 slice 256x16 LUT) -> screen.
// The GUI cameras are drawn afterwards straight to the back buffer.

void PostFX_SetEnabled(bool enabled);                 // --no-postfx
void PostFX_SetSamples(int samples);                  // MSAA samples of the scene target (0 / 1 = off)
void PostFX_SetRenderScale(float scale);              // scene target size relative to the window (1 = same, 2 = supersampled)
bool PostFX_BeginScene(lua_State* L, int vp_w, int vp_h);   // redirect rendering into the scene FBO if the preset asks for post effects
void PostFX_EndScene();                               // run the post pass into the back buffer (no-op if BeginScene was not active)
void PostFX_SetCamera(const float* modelview, const float* projection);   // game camera matrices (sun / avatar screen positions)
