#pragma once
#include <array>
#include <functional>
#include <string>
#include <vector>

struct lua_State;

// Native side of the Spark2 "Spartikles" particle system.
//
// The Lua classes (PakParticleEmitter / PakParticleRenderer / EditableSpartikles)
// decide *when* and *how* to spawn particles and hand every new particle to
// EmitParticle().  The original engine simulated them natively on a small
// compute graph (static force, velocity integration, lifetime, curves over
// lifetime) and drew them with the ParticleBillboard* shaders.  This module
// reproduces that behaviour on the CPU with the fixed-function renderer.
//
// Lua-visible entry points (installed by Particles_Register):
//   __Particles_Emit(entity, data)       __Particles_SetValue(entity, name, value)
//   __Particles_GetValue(entity, name)   __Particles_Count(entity)
//   __Particles_Simulate(entity)         __Particles_Deleted(entity)
void Particles_Register(lua_State* L);
void Particles_Shutdown(lua_State* L);

struct ParticleCamera {
    bool perspective = true;
    float px = 0.0f, py = 0.0f, pz = 0.0f;           // camera position (world)
    float qx = 0.0f, qy = 0.0f, qz = 0.0f, qw = 1.0f; // camera orientation
    std::string scene;                                 // visibility flag the camera renders
    bool box_on = false; int box[4] = { 0, 0, 0, 0 };   // fit mode, a layer drawn over the whole window: the screen-space clips are made for the game's box
    bool run_hud = false;                              // the run's HUD layer ("GamePage")
    float hud_half_w = 0.0f;                           // (and half its width: the emitters are anchored sideways too)
    float side_dx = 0.0f;                              // the side menu is drawn at the left edge (this far to the left): so are the particles placed on its parts (their click effects)
    std::vector<std::array<float, 4>> side_rects;      // (the parts' places before the shift: x, z, width, height)
    bool clip_to_box = false;                          // the shop's scene: whatever has no clip of its own is cut to the box (the mist's clip is set a frame or two after it appears)
    bool hull_on = false; float hull[4] = { 0, 0, 0, 0 };   // a popup in this HUD layer stays where it is (x0, x1, z0, z1 over the layer's centre, in half sizes): so do its click effects
    float dz = 0.0f;                                   // (a popup page's parts are drawn down: so are its particles)
    float hud_half_h = 0.0f;                           // > 0: a HUD layer of the fit mode (half the layer's height): the emitters move out as the HUD widgets do
    float vortex_scale = 1.0f;                         // > 1: the fortune cards' vortex and smoke (FxVortexFortune*) are drawn this much larger (a wider window: the corners of their rings showed black)
    int phase = 1;                                     // 0 = "Opaque" group, 1 = "Transparent"/other, 2 = "Overlay"
    // The game's particle shaders bend and twist with the level like the 3D geometry (except the *_NoBend ones):
    // when set, bend_on() installs a program that does it around each emitter's drawing, bend_off() removes it.
    std::function<bool()> bend_on;
    std::function<void()> bend_off;
};

// Called once per rendered frame, before the cameras: what the emitter entities say about themselves is read once per frame.
void Particles_BeginFrame();

// Draws every visible emitter that matches the camera's visibility flag.
// Must be called with the camera's projection/view already installed.
void Particles_Render(lua_State* L, const ParticleCamera& cam);

// Debug aid (--no-particles): skip particle drawing entirely.
void Particles_SetEnabled(bool enabled);
