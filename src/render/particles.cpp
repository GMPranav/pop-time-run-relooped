// Particles: the particle emitter entities of the scripts are simulated and drawn natively.  An Emitter keeps its particles and the curves read from the
// Lua entity (colour, scale / rotation, sprite frame over the lifetime); __Particles_Simulate advances one step with the game's Dt, Particles_Render
// draws them for a camera.

#include "particles.h"
#include "diagnostics.h"
#include "log.h"
#include "config.h"
#include "lua_include.h"
#include "texture_manager.h"
#include "geometry_manager.h"
#include "render/renderer/renderer.h"

#include <cstring>
#ifdef _WIN32
#include <windows.h>
#endif
#include <GL/gl.h>

#include <algorithm>
#include <cmath>
#include <set>
#include <cstdlib>
#include <iostream>
#include <unordered_map>
#include <unordered_set>
#include <vector>
void LuaHost_TimedRegister(struct lua_State* L, const char* name, int (*fn)(struct lua_State*));
#undef lua_register
#define lua_register(L, n, f) LuaHost_TimedRegister(L, n, f)

namespace {

constexpr int kCurveSamples = 64;

struct Particle {
    float pos[3] = { 0, 0, 0 };
    float vel[3] = { 0, 0, 0 };
    float life = 0.0f;
    float start_life = 1.0f;
    float bias[3] = { 1, 1, 0 };   // scale_rot_bias:      (scale x, scale y, rotation)
    float amp[3] = { 0, 0, 0 };    // scale_rot_amplitude
    float color[4] = { 0, 0, 0, 0 };
    float srot[3] = { 0, 0, 0 };   // current scale x/y (half extents) and rotation
    float anim = 0.0f;             // normalized sprite-sheet position
};

struct Curve {
    bool valid = false;
    float samples[kCurveSamples] = {};
    float eval(float t) const {
        if (t <= 0.0f) return samples[0];
        if (t >= 1.0f) return samples[kCurveSamples - 1];
        float f = t * (kCurveSamples - 1);
        int i = (int)f;
        float frac = f - (float)i;
        return samples[i] * (1.0f - frac) + samples[i + 1] * frac;
    }
};

struct Emitter {
    int ref = LUA_NOREF;          // registry reference to the Lua entity
    std::vector<Particle> particles;
    float gravity[3] = { 0, 0, 0 };
    Curve color[4];               // r, g, b, a over lifetime
    Curve scale_rot[3];           // scale x, scale y, rotation over lifetime
    Curve anim;                   // sprite-sheet frame over lifetime
    // What the entity says about itself, read once per frame (the renderer asks for every camera and group).
    unsigned frame_stamp = 0;
    bool destroyed = false, visible = true;
    int group_phase = 1;
    std::vector<std::string> flags;
};
unsigned s_frame = 0;

std::unordered_map<const void*, Emitter> s_emitters;

float get_number(lua_State* L, int idx, const char* field, float def) {
    lua_getfield(L, idx, field);
    float v = lua_isnumber(L, -1) ? (float)lua_tonumber(L, -1) : def;
    lua_pop(L, 1);
    return v;
}

bool read_vec3(lua_State* L, int idx, float out[3]) {
    if (!lua_istable(L, idx)) return false;
    if (idx < 0) idx = lua_gettop(L) + idx + 1;
    out[0] = get_number(L, idx, "x", out[0]);
    out[1] = get_number(L, idx, "y", out[1]);
    out[2] = get_number(L, idx, "z", out[2]);
    return true;
}

// The samples of a HermiteCurve straight from its control points (the same arithmetic as HermiteCurve_mt:Eval in spark2_math.cpp): `params` is the table at
// `pidx` ({ {xmin,xmax}, {ymin,ymax}, {x,y,tangent} ... }).  A curve of an emitter was sampled with 64 calls of its Lua Eval, hundreds of Lua calls for each
// emitter that is made (a third of the time the quest map takes to open).
bool hermite_samples(lua_State* L, int pidx, float* samples) {
    const int n = (int)lua_objlen(L, pidx);
    struct Pt { double x, y, t; };
    std::vector<Pt> pts;
    for (int i = 3; i <= n; ++i) {
        lua_rawgeti(L, pidx, i);
        if (!lua_istable(L, -1)) { lua_pop(L, 1); return false; }
        Pt pt = { 0, 0, 0 };
        lua_rawgeti(L, -1, 1); if (lua_isnumber(L, -1)) pt.x = lua_tonumber(L, -1); lua_pop(L, 1);
        lua_rawgeti(L, -1, 2); if (lua_isnumber(L, -1)) pt.y = lua_tonumber(L, -1); lua_pop(L, 1);
        lua_rawgeti(L, -1, 3); if (lua_isnumber(L, -1)) pt.t = lua_tonumber(L, -1); lua_pop(L, 1);
        lua_pop(L, 1);
        pts.push_back(pt);
    }
    for (int k = 0; k < kCurveSamples; ++k) {
        const double t = (double)k / (double)(kCurveSamples - 1);
        double v;
        if (n < 3) v = t;
        else if (n == 3) v = pts[0].y;
        else if (t <= pts.front().x) v = pts.front().y;
        else if (t >= pts.back().x) v = pts.back().y;
        else {
            v = pts.back().y;
            for (size_t i = 0; i + 1 < pts.size(); ++i) {
                const Pt& a = pts[i];
                const Pt& b = pts[i + 1];
                if (t >= a.x && t <= b.x) {
                    const double dx = b.x - a.x;
                    if (dx <= 0) { v = b.y; break; }
                    const double s = (t - a.x) / dx, s2 = s * s, s3 = s * s * s;
                    v = (2 * s3 - 3 * s2 + 1) * a.y + (s3 - 2 * s2 + s) * dx * a.t + (-2 * s3 + 3 * s2) * b.y + (s3 - s2) * dx * b.t;
                    break;
                }
            }
        }
        samples[k] = (float)v;
    }
    return true;
}

// Samples a Lua curve object (SampledCurve / HermiteCurve) through its Eval method.
bool sample_curve(lua_State* L, int idx, Curve& out) {
    out.valid = false;
    if (!lua_istable(L, idx)) return false;
    if (idx < 0) idx = lua_gettop(L) + idx + 1;
    {   // a HermiteCurve, or a SampledCurve around one: worked out here, without the Lua calls
        lua_pushstring(L, "Params");
        lua_rawget(L, idx);
        bool done = false;
        if (lua_istable(L, -1)) done = hermite_samples(L, lua_gettop(L), out.samples);
        lua_pop(L, 1);
        if (!done) {
            lua_pushstring(L, "Curve");
            lua_rawget(L, idx);
            if (lua_istable(L, -1)) {
                lua_pushstring(L, "Params");
                lua_rawget(L, -2);
                if (lua_istable(L, -1)) done = hermite_samples(L, lua_gettop(L), out.samples);
                lua_pop(L, 1);
            }
            lua_pop(L, 1);
        }
        if (done) {
            static const bool verify = Diag_Getenv("TIMERUN_CURVE_VERIFY") != nullptr;   // (debug aid: compares with the Lua Eval of the curve)
            if (verify) {
                float worst = 0.0f; int bad = 0;
                for (int i = 0; i < kCurveSamples; ++i) {
                    lua_getfield(L, idx, "Eval");
                    lua_pushvalue(L, idx);
                    lua_pushnumber(L, (double)i / (double)(kCurveSamples - 1));
                    if (lua_pcall(L, 2, 1, 0) != 0) { lua_pop(L, 1); bad = -1; break; }
                    const float ref = lua_isnumber(L, -1) ? (float)lua_tonumber(L, -1) : 0.0f;
                    lua_pop(L, 1);
                    worst = std::max(worst, std::fabs(ref - out.samples[i]));
                }
                static int reported = 0, checked = 0;
                ++checked;
                if ((worst > 1e-4f || bad) && reported++ < 10) std::cout << "[CURVEVERIFY] mismatch: worst " << worst << (bad ? " (Lua Eval failed)" : "") << std::endl;
                if (checked % 200 == 0) std::cout << "[CURVEVERIFY] " << checked << " curves compared, " << reported << " mismatches" << std::endl;
            }
            out.valid = true;
            return true;
        }
    }
    lua_getfield(L, idx, "Eval");
    if (!lua_isfunction(L, -1)) {
        lua_pop(L, 1);
        return false;
    }
    lua_pop(L, 1);
    for (int i = 0; i < kCurveSamples; ++i) {
        lua_getfield(L, idx, "Eval");
        lua_pushvalue(L, idx);
        lua_pushnumber(L, (double)i / (double)(kCurveSamples - 1));
        if (lua_pcall(L, 2, 1, 0) != 0) {
            lua_pop(L, 1);
            return false;
        }
        out.samples[i] = lua_isnumber(L, -1) ? (float)lua_tonumber(L, -1) : 0.0f;
        lua_pop(L, 1);
    }
    out.valid = true;
    return true;
}

Emitter& get_emitter(lua_State* L, int idx) {
    const void* key = lua_topointer(L, idx);
    auto it = s_emitters.find(key);
    if (it == s_emitters.end()) {
        Emitter e;
        lua_pushvalue(L, idx);
        e.ref = luaL_ref(L, LUA_REGISTRYINDEX);
        it = s_emitters.emplace(key, std::move(e)).first;
    }
    return it->second;
}

// __Particles_Emit(entity, data)
int l_Emit(lua_State* L) {
    if (!lua_istable(L, 1) || !lua_istable(L, 2)) return 0;
    Emitter& em = get_emitter(L, 1);
    Particle p;
    lua_getfield(L, 2, "position");     read_vec3(L, -1, p.pos);   lua_pop(L, 1);
    lua_getfield(L, 2, "velocity");     read_vec3(L, -1, p.vel);   lua_pop(L, 1);
    lua_getfield(L, 2, "scale_rot_bias");      read_vec3(L, -1, p.bias); lua_pop(L, 1);
    lua_getfield(L, 2, "scale_rot_amplitude"); read_vec3(L, -1, p.amp);  lua_pop(L, 1);
    p.life = get_number(L, 2, "lifetime", 1.0f);
    p.start_life = get_number(L, 2, "start_lifetime", p.life);
    if (p.start_life <= 0.0001f) p.start_life = 0.0001f;
    p.srot[0] = p.bias[0]; p.srot[1] = p.bias[1]; p.srot[2] = p.bias[2];
    em.particles.push_back(p);
    return 0;
}

// __Particles_EmitFlat(entity, px,py,pz, vx,vy,vz, biasx,biasy,biasz, ampx,ampy,ampz, lifetime): the same as Emit, with the numbers as they are (the
// spawn of an emitter ran about a dozen small tables and vectors per particle just to carry them here)
int l_EmitFlat(lua_State* L) {
    if (!lua_istable(L, 1)) return 0;
    Emitter& em = get_emitter(L, 1);
    Particle p;
    for (int i = 0; i < 3; ++i) {
        p.pos[i] = (float)lua_tonumber(L, 2 + i);
        p.vel[i] = (float)lua_tonumber(L, 5 + i);
        p.bias[i] = (float)lua_tonumber(L, 8 + i);
        p.amp[i] = (float)lua_tonumber(L, 11 + i);
        p.srot[i] = p.bias[i];
    }
    p.life = (float)lua_tonumber(L, 14);
    p.start_life = p.life;
    if (p.start_life <= 0.0001f) p.start_life = 0.0001f;
    em.particles.push_back(p);
    return 0;
}

// __Particles_SetValue(entity, name, value)
int l_SetValue(lua_State* L) {
    if (!lua_istable(L, 1) || !lua_isstring(L, 2)) return 0;
    Emitter& em = get_emitter(L, 1);
    std::string name = lua_tostring(L, 2);
    if (name == "gravity") {
        read_vec3(L, 3, em.gravity);
    } else if (name == "color_curve" && lua_istable(L, 3)) {
        for (int c = 0; c < 4; ++c) {
            lua_rawgeti(L, 3, c + 1);
            sample_curve(L, -1, em.color[c]);
            lua_pop(L, 1);
        }
    } else if (name == "scale_rot_curves" && lua_istable(L, 3)) {
        for (int c = 0; c < 3; ++c) {
            lua_rawgeti(L, 3, c + 1);
            sample_curve(L, -1, em.scale_rot[c]);
            lua_pop(L, 1);
        }
    } else if (name == "animation_curve") {
        sample_curve(L, 3, em.anim);
    }
    return 0;
}

int l_GetValue(lua_State* L) {
    if (!lua_istable(L, 1) || !lua_isstring(L, 2)) { lua_pushnil(L); return 1; }
    Emitter& em = get_emitter(L, 1);
    std::string name = lua_tostring(L, 2);
    if (name == "gravity") {
        lua_getglobal(L, "Vector3");
        lua_pushnumber(L, em.gravity[0]);
        lua_pushnumber(L, em.gravity[1]);
        lua_pushnumber(L, em.gravity[2]);
        lua_call(L, 3, 1);
        return 1;
    }
    lua_pushnil(L);
    return 1;
}

int l_Count(lua_State* L) {
    if (!lua_istable(L, 1)) { lua_pushnumber(L, 0); return 1; }
    auto it = s_emitters.find(lua_topointer(L, 1));
    lua_pushnumber(L, it == s_emitters.end() ? 0 : (double)it->second.particles.size());
    return 1;
}

// __Particles_Discard(entity, index): removes the particle at the 1-based `index` (the scarf drops its
// "head" particle every frame before emitting the new one).
int l_Discard(lua_State* L) {
    if (!lua_istable(L, 1)) return 0;
    auto it = s_emitters.find(lua_topointer(L, 1));
    if (it == s_emitters.end()) return 0;
    const int idx = (int)lua_tonumber(L, 2);
    auto& ps = it->second.particles;
    if (idx >= 1 && idx <= (int)ps.size()) ps.erase(ps.begin() + (idx - 1));
    return 0;
}

int l_Deleted(lua_State* L) {
    lua_newtable(L);
    return 1;
}

// __Particles_Simulate(entity): one simulation step with the global frame time Dt
int l_Simulate(lua_State* L) {
    if (!lua_istable(L, 1)) return 0;
    auto it = s_emitters.find(lua_topointer(L, 1));
    if (it == s_emitters.end()) return 0;
    Emitter& em = it->second;

    lua_getglobal(L, "Dt");
    float dt = lua_isnumber(L, -1) ? (float)lua_tonumber(L, -1) : (1.0f / 60.0f);
    lua_pop(L, 1);
    if (dt <= 0.0f) return 0;
    if (dt > 0.25f) dt = 0.25f;

    auto& ps = em.particles;
    size_t w = 0;
    for (size_t r = 0; r < ps.size(); ++r) {
        Particle& p = ps[r];
        for (int k = 0; k < 3; ++k) p.vel[k] += em.gravity[k] * dt;
        for (int k = 0; k < 3; ++k) p.pos[k] += p.vel[k] * dt;
        p.life -= dt;
        if (p.life <= 0.0f) continue;

        float t = 1.0f - p.life / p.start_life;
        t = std::min(std::max(t, 0.0f), 1.0f);
        for (int c = 0; c < 4; ++c) p.color[c] = em.color[c].valid ? em.color[c].eval(t) : 1.0f;
        for (int c = 0; c < 3; ++c) {
            float curve = em.scale_rot[c].valid ? em.scale_rot[c].eval(t) : 0.5f;
            p.srot[c] = p.bias[c] + p.amp[c] * curve;
        }
        p.anim = em.anim.valid ? em.anim.eval(t) : t;
        if (w != r) ps[w] = p; else if (w < ps.size()) ps[w] = p;
        ++w;
    }
    ps.resize(w);
    return 0;
}

// ---------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------

struct Vec3 { float x, y, z; };

Vec3 rotate_by_quat(float qx, float qy, float qz, float qw, Vec3 v) {
    // v' = v + 2*cross(q.xyz, cross(q.xyz, v) + w*v)
    Vec3 u{ qx, qy, qz };
    Vec3 c1{ u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x };
    c1.x += qw * v.x; c1.y += qw * v.y; c1.z += qw * v.z;
    Vec3 c2{ u.y * c1.z - u.z * c1.y, u.z * c1.x - u.x * c1.z, u.x * c1.y - u.y * c1.x };
    return { v.x + 2.0f * c2.x, v.y + 2.0f * c2.y, v.z + 2.0f * c2.z };
}

// Reads obj.<name> or obj._<name>
void get_prop(lua_State* L, int idx, const char* name) {
    if (idx < 0) idx = lua_gettop(L) + idx + 1;
    lua_getfield(L, idx, name);
    if (!lua_isnil(L, -1)) return;
    lua_pop(L, 1);
    std::string priv = std::string("_") + name;
    lua_getfield(L, idx, priv.c_str());
}

bool scene_matches(const std::vector<std::string>& flags, const std::string& cam_scene) {
    if (flags.empty()) {
        return cam_scene == "DefaultLayer" || cam_scene == "DefaultScene" || cam_scene == "GUIDefaultLayer";
    }
    for (const auto& f : flags) {
        if (f == cam_scene) return true;
        if ((f == "DefaultScene" || f == "DefaultLayer") && (cam_scene == "DefaultScene" || cam_scene == "DefaultLayer")) return true;
        if ((f == "GUIDefaultLayer" || f == "DefaultLayer") && (cam_scene == "GUIDefaultLayer" || cam_scene == "DefaultLayer")) return true;
    }
    return false;
}

struct DrawItem {
    const Particle* p;
    float dist;
};

} // namespace

void Particles_Register(lua_State* L) {
    lua_register(L, "__Particles_Emit", l_Emit);
    lua_register(L, "__Particles_EmitFlat", l_EmitFlat);
    lua_register(L, "__Particles_SetValue", l_SetValue);
    lua_register(L, "__Particles_GetValue", l_GetValue);
    lua_register(L, "__Particles_Count", l_Count);
    lua_register(L, "__Particles_Simulate", l_Simulate);
    lua_register(L, "__Particles_Deleted", l_Deleted);
    lua_register(L, "__Particles_Discard", l_Discard);
}

void Particles_Shutdown(lua_State* L) {
    if (L) {
        for (auto& kv : s_emitters) {
            if (kv.second.ref != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, kv.second.ref);
        }
    }
    s_emitters.clear();
}

static bool s_enabled = true;
void Particles_SetEnabled(bool enabled) { s_enabled = enabled; }

static bool dbg_particles_env() { static const bool v = Diag_Getenv("DBG_PARTICLES") != nullptr; return v; }
static bool list_unbent_env() { static const bool v = Diag_Getenv("TIMERUN_LIST_UNBENT") != nullptr; return v; }

void Particles_BeginFrame() { ++s_frame; }

void Particles_Render(lua_State* L, const ParticleCamera& cam) {
    if (dbg_particles_env()) {
        static std::unordered_map<std::string, int> seen;
        int& cnt = seen[cam.scene + (cam.perspective ? "/persp" : "/ortho")];
        if (cnt++ % 300 == 0) {
            size_t with = 0; for (auto& kv : s_emitters) if (!kv.second.particles.empty()) ++with;
            if (Log_Verbose()) std::cout << "[PARTICLES] cam scene=" << cam.scene << (cam.perspective ? " persp" : " ortho") << " phase=" << cam.phase << " emitters=" << s_emitters.size() << " with_particles=" << with << std::endl;
        }
    }
    if (!s_enabled || s_emitters.empty()) return;

    // Camera basis (Spark2: +X right, +Y forward, +Z up)
    Vec3 cam_right = rotate_by_quat(cam.qx, cam.qy, cam.qz, cam.qw, { 1, 0, 0 });
    Vec3 cam_up = rotate_by_quat(cam.qx, cam.qy, cam.qz, cam.qw, { 0, 0, 1 });
    float rl = std::sqrt(cam_right.x * cam_right.x + cam_right.y * cam_right.y);
    Vec3 flat_right = rl > 1e-5f ? Vec3{ cam_right.x / rl, cam_right.y / rl, 0.0f } : Vec3{ 1, 0, 0 };

    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    if (cam.box_on) for (int i = 0; i < 4; ++i) viewport[i] = cam.box[i];

    glDisable(GL_LIGHTING);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);

    std::vector<const void*> dead;
    for (auto& kv : s_emitters) {
        Emitter& em = kv.second;
        if (em.frame_stamp != s_frame) {
            em.frame_stamp = s_frame;
            lua_rawgeti(L, LUA_REGISTRYINDEX, em.ref);
            const int eobj = lua_gettop(L);
            lua_pushstring(L, "IsDestroyed");
            lua_rawget(L, eobj);
            em.destroyed = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
            em.visible = true;
            em.group_phase = 1;
            em.flags.clear();
            if (!em.destroyed && !em.particles.empty()) {
                get_prop(L, eobj, "Visible");
                em.visible = lua_isboolean(L, -1) ? lua_toboolean(L, -1) != 0 : true;
                lua_pop(L, 1);
                get_prop(L, eobj, "VisibilityFlags");
                if (lua_istable(L, -1)) {
                    int n = (int)lua_objlen(L, -1);
                    for (int f = 1; f <= n; ++f) {
                        lua_rawgeti(L, -1, f);
                        if (lua_istable(L, -1)) {
                            lua_rawgeti(L, -1, 1);
                            if (lua_type(L, -1) == LUA_TSTRING) em.flags.push_back(lua_tostring(L, -1));
                            lua_pop(L, 1);
                            lua_rawgeti(L, -1, 2);
                            if (lua_type(L, -1) == LUA_TSTRING) {
                                em.flags.push_back(lua_tostring(L, -1));
                                const std::string g = lua_tostring(L, -1);
                                if (g == "Overlay") em.group_phase = 2;
                                else if (g == "Opaque") em.group_phase = 0;
                            }
                            lua_pop(L, 1);
                        } else if (lua_type(L, -1) == LUA_TSTRING) {
                            em.flags.push_back(lua_tostring(L, -1));
                        }
                        lua_pop(L, 1);
                    }
                }
                lua_pop(L, 1);
                // Blended, non-depth-writing particles belong to the transparent pass even when the entity
                // is tagged "Opaque": drawn under the models they would be painted over by them (e.g. the
                // lightning and the princess in front of Dahaka on the home screen).
                if (em.group_phase == 0) {
                    lua_getfield(L, eobj, "_Material");
                    const MaterialInfo* early = lua_type(L, -1) == LUA_TSTRING ? MaterialManager_Get(lua_tostring(L, -1)) : nullptr;
                    lua_pop(L, 1);
                    if (early && early->has_blend && early->depth_write_set && !early->depth_write) em.group_phase = 1;
                }
            }
            lua_pop(L, 1);
        }
        if (em.destroyed) { dead.push_back(kv.first); continue; }
        if (em.particles.empty() || !em.visible) continue;
        if (em.group_phase != cam.phase || !scene_matches(em.flags, cam.scene)) continue;

        lua_rawgeti(L, LUA_REGISTRYINDEX, em.ref);
        const int obj = lua_gettop(L);
        Vec3 epos{ 0, 0, 0 }, escale{ 1, 1, 1 };
        float q[4] = { 0, 0, 0, 1 };
        get_prop(L, obj, "Position");
        if (lua_istable(L, -1)) { float v[3] = { 0, 0, 0 }; read_vec3(L, -1, v); epos = { v[0], v[1], v[2] }; }
        lua_pop(L, 1);
        const Vec3 epos_native = epos;
        if (cam.hud_half_h > 0.0f) {   // like the HUD widgets (fit mode)
            const float hx = cam.hud_half_w > 0.0f ? (epos.x - cam.px) / cam.hud_half_w : 0.0f, hz = (epos.z - cam.pz) / cam.hud_half_h;
            const bool in_hull = cam.hull_on && hx >= cam.hull[0] && hx <= cam.hull[1] && hz >= cam.hull[2] && hz <= cam.hull[3];
            const float dx_hud = cam.hud_half_w > 0.0f && !in_hull ? Renderer_HudMapXZ(epos.x - cam.px, epos.z - cam.pz, cam.hud_half_w, cam.hud_half_h, cam.run_hud) - (epos.x - cam.px) : 0.0f;
            epos.z = Renderer_HudMapZ(epos.z - cam.pz, cam.hud_half_h) + cam.pz + Renderer_HudExtraDropZ(epos.z, cam.hud_half_h);
            epos.x += dx_hud;
        }
        {   // Debug aid (TIMERUN_LIST_HUDFX=1): the effects of the HUD layers, where the game puts them and where the fit mode draws them (once per place)
            static const bool list_hudfx = Diag_Getenv("TIMERUN_LIST_HUDFX") != nullptr;
            if (list_hudfx && cam.hud_half_h > 0.0f) {
                get_prop(L, obj, "FxPreset");
                const std::string preset = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "?";
                lua_pop(L, 1);
                char line[320];
                snprintf(line, sizeof line, "%s %s x=%.2f z=%.2f -> x=%.2f z=%.2f (the layer's half height %.2f, extra %.3f)", cam.scene.c_str(), preset.c_str(), epos_native.x - cam.px, epos_native.z - cam.pz, epos.x - cam.px, epos.z - cam.pz, cam.hud_half_h, Renderer_HudExtra());
                static std::set<std::string> told;
                if (told.insert(line).second) std::cout << "[HUDFX] " << line << std::endl;
            }
        }
        if (cam.side_dx > 0.0f)   // an effect on a part of the side menu goes with it
            for (const auto& r : cam.side_rects)
                if (std::fabs(epos.x - r[0]) <= r[2] * 0.5f + 0.05f && std::fabs(epos.z - r[1]) <= r[3] * 0.5f + 0.05f) { epos.x -= cam.side_dx; break; }
        epos.z += cam.dz;
        get_prop(L, obj, "Scale");
        if (lua_istable(L, -1)) { float v[3] = { 1, 1, 1 }; read_vec3(L, -1, v); escale = { v[0], v[1], v[2] }; }
        lua_pop(L, 1);
        if (cam.vortex_scale > 1.001f) {
            get_prop(L, obj, "FxPreset");
            if (Diag_Getenv("TIMERUN_LIST_PARTICLES")) { static std::set<std::string> told; const std::string nm = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "?"; if (told.insert(cam.scene + "|" + nm).second) std::cout << "[PARTICLES] " << cam.scene << " preset=" << nm << std::endl; }
            const bool vortex = lua_type(L, -1) == LUA_TSTRING && (std::strncmp(lua_tostring(L, -1), "FxVortexFortune", 15) == 0 ||
                                                                std::strncmp(lua_tostring(L, -1), "FxRewardScreenSpiral", 20) == 0);   // (and the swirl of the reward screens)
            lua_pop(L, 1);
            if (vortex) { escale.x *= cam.vortex_scale; escale.z *= cam.vortex_scale; }
        }
        get_prop(L, obj, "Orientation");
        if (lua_istable(L, -1)) {
            q[0] = get_number(L, -1, "x", 0); q[1] = get_number(L, -1, "y", 0);
            q[2] = get_number(L, -1, "z", 0); q[3] = get_number(L, -1, "w", 1);
        }
        lua_pop(L, 1);

        // Optional screen-space clip (normalized [-1,1] coordinates, half extents)
        bool has_scissor = false;
        float sc_x = 0, sc_y = 0, sc_hw = 0, sc_hh = 0;
        get_prop(L, obj, "Scissor");
        if (lua_istable(L, -1)) {
            lua_getfield(L, -1, "Position");
            if (lua_istable(L, -1)) { sc_x = get_number(L, -1, "x", 0); sc_y = get_number(L, -1, "y", 0); }
            lua_pop(L, 1);
            lua_getfield(L, -1, "Scale");
            if (lua_istable(L, -1)) { sc_hw = get_number(L, -1, "x", 0); sc_hh = get_number(L, -1, "y", 0); }
            lua_pop(L, 1);
            has_scissor = sc_hw > 0.0f && sc_hh > 0.0f;
            if (has_scissor && cam.hud_half_h > 0.0f) {   // like the HUD widgets (fit mode): the clip moves with them
                if (!(cam.hull_on && sc_x >= cam.hull[0] && sc_x <= cam.hull[1] && sc_y >= cam.hull[2] && sc_y <= cam.hull[3])) sc_x = Renderer_HudMapXZ(sc_x, sc_y, 1.0f, 1.0f, cam.run_hud);
                sc_y = Renderer_HudMapZ(sc_y, 1.0f);
            }
        }
        lua_pop(L, 1);

        bool trail = false;
        lua_getfield(L, obj, "RenderMethod");
        if (lua_type(L, -1) == LUA_TSTRING) trail = std::strcmp(lua_tostring(L, -1), "Trail") == 0;
        lua_pop(L, 1);

        std::string mat_name;
        lua_getfield(L, obj, "_Material");
        if (lua_type(L, -1) == LUA_TSTRING) mat_name = lua_tostring(L, -1);
        lua_pop(L, 1);
        // A texture set on the emitter replaces the material's (the Prince's scarf: char_scarf_<skin>).
        std::string tex_override;
        get_prop(L, obj, "Texture");
        if (lua_type(L, -1) == LUA_TSTRING) tex_override = lua_tostring(L, -1);
        lua_pop(L, 1);
        std::string fx_preset = "?";
        static std::unordered_set<std::string> s_seen_fx;   // (the first emitter of each material in each scene is named in the log: [PARTICLE] lines)
        const bool first_fx = cam.perspective && s_seen_fx.insert(cam.scene + "|" + mat_name).second;
        if (first_fx) { get_prop(L, obj, "FxPreset"); if (lua_type(L, -1) == LUA_TSTRING) fx_preset = lua_tostring(L, -1); lua_pop(L, 1); }
        lua_pop(L, 1); // entity

        const MaterialInfo* mat = MaterialManager_Get(mat_name);
        std::string tex_name = mat ? mat->texture : std::string();
        GLuint tex = tex_name.empty() ? 0 : TextureManager_GetTexture(tex_name);
        if (!tex_override.empty()) {
            const size_t dot = tex_override.rfind('.');
            if (dot != std::string::npos) tex_override.erase(dot);
            const GLuint t2 = TextureManager_GetTexture(tex_override);
            if (t2) tex = t2;
        }
        if (tex == 0) {
            if (dbg_particles_env()) {
                static std::unordered_map<std::string, int> miss;
                if (miss[mat_name]++ == 0) std::cout << "[PARTICLES] no texture: material='" << mat_name << "' tex='" << tex_name << "' mat=" << (mat ? 1 : 0) << std::endl;
            }
            continue;
        }

        const std::string shader = mat ? mat->shader : std::string();
        struct BendGuard {
            const ParticleCamera& c; bool on;
            ~BendGuard() { if (on && c.bend_off) c.bend_off(); }
        } bend_guard{ cam, cam.bend_on && shader.find("NoBend") == std::string::npos && cam.bend_on() };
        if (first_fx) {
            static std::unordered_map<std::string, int> listed;
            const std::string key = cam.scene + " | preset=" + fx_preset + " | material=" + mat_name + " | shader=" + shader + " | bent=" + (cam.bend_on && shader.find("NoBend") == std::string::npos ? "yes" : "no");
            if (listed[key]++ == 0) std::cout << "[PARTICLE] " << key << std::endl;
        }
        const bool horizontal = shader.find("Horizontal") != std::string::npos;
        const bool speed_dir = shader.find("SpeedDirection") != std::string::npos;
        const float pivot_x = (mat && mat->has_pivot) ? mat->pivot[0] : 0.0f;
        const float pivot_y = (mat && mat->has_pivot) ? mat->pivot[1] : 0.0f;
        const bool animated = mat && mat->has_anim_layout;

        unsigned src = GL_SRC_ALPHA, dst = GL_ONE_MINUS_SRC_ALPHA;
        if (mat && mat->has_blend) {
            src = mat->blend_src;
            dst = mat->blend_dst;
            // Vortex shaders composite against the destination alpha; with no destination alpha
            // available use source alpha (plain additive) instead.
            if (src == GL_DST_ALPHA) src = GL_SRC_ALPHA;
        }
        const bool additive = dst == GL_ONE;

        if (has_scissor) {
            glEnable(GL_SCISSOR_TEST);
            const int x0 = viewport[0] + (int)std::floor(((sc_x - sc_hw) * 0.5f + 0.5f) * viewport[2]);
            const int x1 = viewport[0] + (int)std::ceil(((sc_x + sc_hw) * 0.5f + 0.5f) * viewport[2]);
            const int y0 = viewport[1] + (int)std::floor(((sc_y - sc_hh) * 0.5f + 0.5f) * viewport[3]);
            const int y1 = viewport[1] + (int)std::ceil(((sc_y + sc_hh) * 0.5f + 0.5f) * viewport[3]);
            glScissor(x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0));
        } else if (cam.clip_to_box) {
            glEnable(GL_SCISSOR_TEST); glScissor(cam.box[0], cam.box[1], cam.box[2], cam.box[3]);
        } else {
            glDisable(GL_SCISSOR_TEST);
        }

        if (dbg_particles_env()) {
            static int frame = 0;
            if ((frame++ % 600) < 12) {
                const Particle& p0 = em.particles[0];
                if (Log_Verbose()) std::cout << "[PARTICLES] scene=" << cam.scene << " mat=" << mat_name << " shader=" << shader << " n=" << em.particles.size()
                          << " epos=(" << epos.x << "," << epos.y << "," << epos.z << ") escale=(" << escale.x << "," << escale.y << "," << escale.z << ")"
                          << " p0pos=(" << p0.pos[0] << "," << p0.pos[1] << "," << p0.pos[2] << ") srot=(" << p0.srot[0] << "," << p0.srot[1] << "," << p0.srot[2] << ")"
                          << " col=(" << p0.color[0] << "," << p0.color[1] << "," << p0.color[2] << "," << p0.color[3] << ")" << std::endl;
            }
        }
        // MOD (DahakaLightningDepth, docs/MODS.md): on the home screen the lightning
        // between Dahaka's hands is one billboard authored nearer to the camera than Dahaka himself, so
        // it is painted over both hands.  The end at Dahaka's right hand (screen left) is moved back along
        // the view ray, so the bolt comes out of the palm with the fingers in front of it; the end at his
        // left hand is left as authored.  The billboard is cut into strips so the push can ramp across it.
        const bool depth_push = g_config.mod_dahaka_lightning && cam.perspective && mat_name == "fx_anim_home_lightning_a";
        const float push_units = 1.1f;       // eye-space units; palm ~27.5-28.3, fingers ~26.7-27.3, bolt authored at ~26.3
        const int push_strips = 24;
        // The billboard stands still while his hands move, and the burst of sparks at its left end stuck out beside and below the palm.  The end of the
        // bolt is therefore carried to the palm every frame (__DahakaPalm, assets/scripts/overrides/11_run_effects.lua): fully up to anchor_full
        // (a share of the billboard's width), fading to nothing at anchor_none.  (anchor_u, anchor_v) is the middle of the burst in the sprite.
        const float anchor_u = 0.108f, anchor_v = 0.463f, anchor_full = 0.2f, anchor_none = 0.5f;
        bool has_palm = false;
        Vec3 palm{ 0, 0, 0 };
        if (depth_push) {
            const int top = lua_gettop(L);
            lua_getglobal(L, "__DahakaPalm");
            if (lua_isfunction(L, -1)) {
                if (lua_pcall(L, 0, 3, 0) != 0) {
                    if (Log_Limit("dahaka-palm")) std::cerr << "[LUA] __DahakaPalm: " << (lua_tostring(L, -1) ? lua_tostring(L, -1) : "?") << std::endl;
                } else if (lua_isnumber(L, -3)) {
                    palm = { (float)lua_tonumber(L, -3), (float)lua_tonumber(L, -2), (float)lua_tonumber(L, -1) };
                    has_palm = true;
                }
            }
            lua_settop(L, top);
        }
        Vec3 view_fwd = rotate_by_quat(cam.qx, cam.qy, cam.qz, cam.qw, { 0, 1, 0 });
        glBindTexture(GL_TEXTURE_2D, tex);
        glBlendFunc(src, dst);
        glDepthMask((mat && mat->depth_write_set) ? (mat->depth_write ? GL_TRUE : GL_FALSE) : GL_FALSE);
        if (cam.perspective && !(mat && mat->depth_func == "Always") && !Diag_Getenv("DBG_PARTICLES_NODEPTH")) glEnable(GL_DEPTH_TEST);
        else glDisable(GL_DEPTH_TEST);

        if (trail && em.particles.size() >= 2) {
            // Ribbon through the particles in emission order (oldest first), extruded sideways by
            // the camera right vector (the shader's billboard normal is the up axis; a tangent based extrusion
            // collapses because the scarf runs along the view direction).
            const size_t n = em.particles.size();
            std::vector<Vec3> wp(n);
            for (size_t i = 0; i < n; ++i) {
                const Particle& p = em.particles[i];
                Vec3 w = rotate_by_quat(q[0], q[1], q[2], q[3], { p.pos[0] * escale.x, p.pos[1] * escale.y, p.pos[2] * escale.z });
                wp[i] = { epos.x + w.x, epos.y + w.y, epos.z + w.z };
            }
            glBegin(GL_QUAD_STRIP);
            for (size_t i = 0; i < n; ++i) {
                const Particle& p = em.particles[i];
                const Vec3 d = flat_right;
                const float half = p.srot[0] * escale.x;
                const float u = (float)i / (float)(n - 1);
                glColor4f(p.color[0], p.color[1], p.color[2], p.color[3]);
                glTexCoord2f(u, 0.0f);
                glVertex3f(wp[i].x - d.x * half, wp[i].y - d.y * half, wp[i].z - d.z * half);
                glTexCoord2f(u, 1.0f);
                glVertex3f(wp[i].x + d.x * half, wp[i].y + d.y * half, wp[i].z + d.z * half);
            }
            glEnd();
            continue;
        }

        // World positions + depth sort (back to front) for alpha-blended effects
        std::vector<DrawItem> items;
        items.reserve(em.particles.size());
        for (const Particle& p : em.particles) {
            Vec3 local{ p.pos[0] * escale.x, p.pos[1] * escale.y, p.pos[2] * escale.z };
            Vec3 w = rotate_by_quat(q[0], q[1], q[2], q[3], local);
            float dx = epos.x + w.x - cam.px, dy = epos.y + w.y - cam.py, dz = epos.z + w.z - cam.pz;
            items.push_back({ &p, dx * dx + dy * dy + dz * dz });
        }
        if (!additive) {
            std::sort(items.begin(), items.end(), [](const DrawItem& a, const DrawItem& b) { return a.dist > b.dist; });
        }

        const int passes = (mat && mat->has_pass2) ? 2 : 1;
        for (int pass = 0; pass < passes; ++pass) {
        if (pass == 1) glBlendFunc(mat->pass2_src == GL_DST_ALPHA ? GL_SRC_ALPHA : mat->pass2_src, mat->pass2_dst);
        glBegin(GL_QUADS);
        for (const DrawItem& it : items) {
            const Particle& p = *it.p;
            Vec3 local{ p.pos[0] * escale.x, p.pos[1] * escale.y, p.pos[2] * escale.z };
            Vec3 c = rotate_by_quat(q[0], q[1], q[2], q[3], local);
            c = { epos.x + c.x, epos.y + c.y, epos.z + c.z };

            const float hx = p.srot[0] * escale.x;
            const float hy = p.srot[1] * escale.z;
            const float cr = std::cos(p.srot[2]), sr = std::sin(p.srot[2]);

            // Sprite-sheet cell
            float u_off = 0.0f, v_off = 0.0f, u_mul = 1.0f, v_mul = 1.0f;
            if (animated) {
                const float cols = mat->anim_layout[0], rows = mat->anim_layout[1], total = mat->anim_layout[2];
                float sprite = std::floor(p.anim * (total - 1.0f));
                u_off = std::fmod(sprite, cols);
                v_off = rows - 1.0f - std::floor(sprite / cols);
                u_mul = 1.0f / cols;
                v_mul = 1.0f / rows;
            }

            Vec3 sdir{ 1, 0, 0 }, side{ 0, 0, 1 };
            if (speed_dir) {
                float vl = std::sqrt(p.vel[0] * p.vel[0] + p.vel[1] * p.vel[1] + p.vel[2] * p.vel[2]);
                if (vl > 1e-5f) {
                    Vec3 vw = rotate_by_quat(q[0], q[1], q[2], q[3], { p.vel[0], p.vel[1], p.vel[2] });
                    sdir = { vw.x / vl, vw.y / vl, vw.z / vl };
                }
                // side = cross(camUp, dir)
                side = { cam_up.y * sdir.z - cam_up.z * sdir.y, cam_up.z * sdir.x - cam_up.x * sdir.z, cam_up.x * sdir.y - cam_up.y * sdir.x };
                float sl = std::sqrt(side.x * side.x + side.y * side.y + side.z * side.z);
                if (sl > 1e-5f) side = { side.x / sl, side.y / sl, side.z / sl };
            }

            glColor4f(p.color[0], p.color[1], p.color[2], p.color[3]);
            static const float corner[4][2] = { { 0, 1 }, { 1, 1 }, { 1, 0 }, { 0, 0 } }; // TL, TR, BR, BL
            const int strips = depth_push ? push_strips : 1;
            // How far the middle of the left burst is from the palm, measured in the billboard's own depth (the palm is moved along the view ray)
            Vec3 to_palm{ 0, 0, 0 };
            if (depth_push && has_palm) {
                const float ex = (2.0f * anchor_u - 1.0f - pivot_x) * hx, ey = (2.0f * anchor_v - 1.0f - pivot_y) * hy;
                const float rx = ex * cr - ey * sr, ry = ex * sr + ey * cr;
                const Vec3 burst{ c.x + flat_right.x * rx, c.y + flat_right.y * rx, c.z + ry };
                const float e_burst = (burst.x - cam.px) * view_fwd.x + (burst.y - cam.py) * view_fwd.y + (burst.z - cam.pz) * view_fwd.z;
                const float e_palm = (palm.x - cam.px) * view_fwd.x + (palm.y - cam.py) * view_fwd.y + (palm.z - cam.pz) * view_fwd.z;
                if (e_burst > 1.0f && e_palm > 1.0f) {
                    const float k_ray = e_burst / e_palm;
                    to_palm = { cam.px + (palm.x - cam.px) * k_ray - burst.x, cam.py + (palm.y - cam.py) * k_ray - burst.y, cam.pz + (palm.z - cam.pz) * k_ray - burst.z };
                }
            }
            for (int strip = 0; strip < strips; ++strip)
            for (int k = 0; k < 4; ++k) {
                float cu = corner[k][0];
                const float cv = corner[k][1];
                if (strips > 1) cu = ((float)strip + cu) / (float)strips;
                float ex = (2.0f * cu - 1.0f - pivot_x) * hx;
                float ey = (2.0f * cv - 1.0f - pivot_y) * hy;
                float rx = ex * cr - ey * sr;
                float ry = ex * sr + ey * cr;
                Vec3 pos;
                if (horizontal) {
                    pos = { c.x + rx, c.y + ry, c.z };
                } else if (speed_dir) {
                    pos = { c.x + sdir.x * rx + side.x * ry, c.y + sdir.y * rx + side.y * ry, c.z + sdir.z * rx + side.z * ry };
                } else {
                    pos = { c.x + flat_right.x * rx, c.y + flat_right.y * rx, c.z + ry };
                }
                if (depth_push) {
                    float a = (anchor_none - cu) / (anchor_none - anchor_full); a = a < 0.0f ? 0.0f : (a > 1.0f ? 1.0f : a);
                    a = a * a * (3.0f - 2.0f * a);
                    pos = { pos.x + to_palm.x * a, pos.y + to_palm.y * a, pos.z + to_palm.z * a };
                    // 1 at the screen-left end of the bolt, 0 from the middle on (smoothstep)
                    float t = (0.6f - cu) / 0.3f; t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
                    const float ez = (pos.x - cam.px) * view_fwd.x + (pos.y - cam.py) * view_fwd.y + (pos.z - cam.pz) * view_fwd.z;
                    if (ez > 1.0f) {
                        const float kv = (ez + push_units * t * t * (3.0f - 2.0f * t)) / ez;
                        pos = { cam.px + (pos.x - cam.px) * kv, cam.py + (pos.y - cam.py) * kv, cam.pz + (pos.z - cam.pz) * kv };
                    }
                }
                glTexCoord2f((cu + u_off) * u_mul, (cv + v_off) * v_mul);
                glVertex3f(pos.x, pos.y, pos.z);
            }
        }
        glEnd();
        }
    }
    for (const void* k : dead) {
        auto it = s_emitters.find(k);
        if (it != s_emitters.end()) {
            if (it->second.ref != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, it->second.ref);
            s_emitters.erase(it);
        }
    }

    // Restore the state the mesh pass expects
    glDisable(GL_SCISSOR_TEST);
    glDepthMask(GL_TRUE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(1, 1, 1, 1);
    if (cam.perspective) {
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_LIGHTING);   // the mesh pass lights 3D models; Particles_Render turned it off
    } else {
        glDisable(GL_DEPTH_TEST);
    }
}
