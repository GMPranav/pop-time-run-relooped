// Part of renderer.cpp, split off it (shares what it needs through renderer_internal.h and renderer_types.h).
// Reading the Lua entities: shader parameters (vec4, float), the quest map's bent geometry, numbers and colours, the font style and the material of a mesh,
// and lua_get_prop (an entity property read the way the class system would, with its verification statistics).

#include <set>
#include "diagnostics.h"
#include <iostream>
#include "renderer_internal.h"

void quat_to_gl_matrix(float qx, float qy, float qz, float qw, float m[16]) {
    m[0] = 1.0f - 2.0f * (qy * qy + qz * qz);
    m[1] = 2.0f * (qx * qy + qz * qw);
    m[2] = 2.0f * (qx * qz - qy * qw);
    m[3] = 0.0f;

    m[4] = 2.0f * (qx * qy - qz * qw);
    m[5] = 1.0f - 2.0f * (qx * qx + qz * qz);
    m[6] = 2.0f * (qy * qz + qx * qw);
    m[7] = 0.0f;

    m[8] = 2.0f * (qx * qz + qy * qw);
    m[9] = 2.0f * (qy * qz - qx * qw);
    m[10] = 1.0f - 2.0f * (qx * qx + qy * qy);
    m[11] = 0.0f;

    m[12] = 0.0f;
    m[13] = 0.0f;
    m[14] = 0.0f;
    m[15] = 1.0f;
}

bool read_matrix(lua_State* L, int idx, MatrixTransform& out_m) {
    if (!lua_istable(L, idx)) return false;
    if (idx < 0) idx = lua_gettop(L) + idx + 1;

    // 1. Check if it has raw 4x4 matrix elements (_m)
    lua_getfield(L, idx, "_m");
    if (lua_istable(L, -1)) {
        for (int i = 0; i < 16; ++i) {
            lua_rawgeti(L, -1, i + 1);
            if (lua_isnumber(L, -1)) {
                out_m.m[i] = (float)lua_tonumber(L, -1);
            }
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        out_m.valid = true;
        return true;
    }
    lua_pop(L, 1);

    // 2. Check if it has _pos, _scale, _rot
    float px = 0.0f, py = 0.0f, pz = 0.0f;
    float sx = 1.0f, sy = 1.0f, sz = 1.0f;
    float qx = 0.0f, qy = 0.0f, qz = 0.0f, qw = 1.0f;
    bool has_trs = false;

    lua_getfield(L, idx, "_pos");
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, "x"); if (lua_isnumber(L, -1)) { px = (float)lua_tonumber(L, -1); has_trs = true; } lua_pop(L, 1);
        lua_getfield(L, -1, "y"); if (lua_isnumber(L, -1)) { py = (float)lua_tonumber(L, -1); has_trs = true; } lua_pop(L, 1);
        lua_getfield(L, -1, "z"); if (lua_isnumber(L, -1)) { pz = (float)lua_tonumber(L, -1); has_trs = true; } lua_pop(L, 1);
    }
    lua_pop(L, 1);

    lua_getfield(L, idx, "_scale");
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, "x"); if (lua_isnumber(L, -1)) { sx = (float)lua_tonumber(L, -1); has_trs = true; } lua_pop(L, 1);
        lua_getfield(L, -1, "y"); if (lua_isnumber(L, -1)) { sy = (float)lua_tonumber(L, -1); has_trs = true; } lua_pop(L, 1);
        lua_getfield(L, -1, "z"); if (lua_isnumber(L, -1)) { sz = (float)lua_tonumber(L, -1); has_trs = true; } lua_pop(L, 1);
    }
    lua_pop(L, 1);

    lua_getfield(L, idx, "_rot");
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, "x"); if (lua_isnumber(L, -1)) { qx = (float)lua_tonumber(L, -1); has_trs = true; } lua_pop(L, 1);
        lua_getfield(L, -1, "y"); if (lua_isnumber(L, -1)) { qy = (float)lua_tonumber(L, -1); has_trs = true; } lua_pop(L, 1);
        lua_getfield(L, -1, "z"); if (lua_isnumber(L, -1)) { qz = (float)lua_tonumber(L, -1); has_trs = true; } lua_pop(L, 1);
        lua_getfield(L, -1, "w"); if (lua_isnumber(L, -1)) { qw = (float)lua_tonumber(L, -1); has_trs = true; } lua_pop(L, 1);
    }
    lua_pop(L, 1);

    if (has_trs) {
        float rot_m[16];
        quat_to_gl_matrix(qx, qy, qz, qw, rot_m);
        out_m.m[0]  = rot_m[0] * sx; out_m.m[1]  = rot_m[4] * sy; out_m.m[2]  = rot_m[8] * sz; out_m.m[3]  = px;
        out_m.m[4]  = rot_m[1] * sx; out_m.m[5]  = rot_m[5] * sy; out_m.m[6]  = rot_m[9] * sz; out_m.m[7]  = py;
        out_m.m[8]  = rot_m[2] * sx; out_m.m[9]  = rot_m[6] * sy; out_m.m[10] = rot_m[10] * sz; out_m.m[11] = pz;
        out_m.m[12] = 0.0f;          out_m.m[13] = 0.0f;          out_m.m[14] = 0.0f;           out_m.m[15] = 1.0f;
        out_m.valid = true;
        return true;
    }

    return false;
}


RenderVec4 multiply_gl_matrix(const float m[16], const RenderVec4& v) {
    // OpenGL exposes matrices in column-major order.
    return {
        m[0] * v.x + m[4] * v.y + m[8]  * v.z + m[12] * v.w,
        m[1] * v.x + m[5] * v.y + m[9]  * v.z + m[13] * v.w,
        m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14] * v.w,
        m[3] * v.x + m[7] * v.y + m[11] * v.z + m[15] * v.w,
    };
}

bool read_shader_vec4(lua_State* L, const char* name, RenderVec4& out) {
    lua_getglobal(L, "__RenderShaderParameters");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        return false;
    }

    lua_getfield(L, -1, name);
    const bool is_value = lua_istable(L, -1);
    if (is_value) {
        lua_getfield(L, -1, "x"); if (lua_isnumber(L, -1)) out.x = (float)lua_tonumber(L, -1); lua_pop(L, 1);
        lua_getfield(L, -1, "y"); if (lua_isnumber(L, -1)) out.y = (float)lua_tonumber(L, -1); lua_pop(L, 1);
        lua_getfield(L, -1, "z"); if (lua_isnumber(L, -1)) out.z = (float)lua_tonumber(L, -1); lua_pop(L, 1);
        lua_getfield(L, -1, "w"); if (lua_isnumber(L, -1)) out.w = (float)lua_tonumber(L, -1); lua_pop(L, 1);
    }
    lua_pop(L, 2);
    return is_value;
}

bool read_shader_float(lua_State* L, const char* name, float& out) {
    lua_getglobal(L, "__RenderShaderParameters");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        return false;
    }
    lua_getfield(L, -1, name);
    const bool is_value = lua_isnumber(L, -1);
    if (is_value) out = (float)lua_tonumber(L, -1);
    lua_pop(L, 2);
    return is_value;
}

static RenderVec4 bend_quest_map_vertex(
    const RenderVec4& clip, const RenderVec4& bend, float pivot, const RenderVec4& twist) {
    RenderVec4 result = clip;
    const float xs = QuestXScale();   // (the sideways offsets shrink with the box's share of a wider window)
    const float distance = std::fabs(result.z - pivot);
    result.x += std::pow(distance, bend.x) * bend.z * xs;
    result.y += std::pow(distance, bend.y) * bend.w;

    // This is the QUESTMAP branch of ApplyWorldBendingAndTwist from the
    // original Lava_questmap/static_blsrf_questmap vertex shaders.
    if (std::fabs(result.w) > 0.00001f && std::fabs(twist.z) > 0.00001f) {
        float depth = result.z / twist.z * 0.35f;
        depth = std::clamp(depth * depth, 0.0f, 1.0f);
        const float offset = std::sin(depth * 7.5f - 1.0f) * (0.6f - depth * 0.5f);
        result.x += offset * xs * result.w;
    }
    return result;
}

void draw_bent_geometry(const GeometryData& geom, const RenderVec4& bend, float pivot, const RenderVec4& twist) {
    float model_view[16];
    float projection[16];
    glGetFloatv(GL_MODELVIEW_MATRIX, model_view);
    glGetFloatv(GL_PROJECTION_MATRIX, projection);

    // Passing post-projection homogeneous coordinates with identity matrices
    // reproduces the GLES shader's clip-space edits exactly enough for the
    // compatibility renderer, including the Quest Map's deliberate S curve.
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    for (const auto& sub : geom.submeshes) {
        glBegin(GL_TRIANGLES);
        for (uint32_t idx : sub.indices) {
            if (idx >= sub.vertices.size()) continue;
            const auto& v = sub.vertices[idx];
            const RenderVec4 eye = multiply_gl_matrix(model_view, {v.x, v.y, v.z, 1.0f});
            const RenderVec4 clip = multiply_gl_matrix(projection, eye);
            const RenderVec4 bent = bend_quest_map_vertex(clip, bend, pivot, twist);
            glTexCoord2f(v.u, v.v);
            glVertex4f(bent.x, bent.y, bent.z, bent.w);
        }
        glEnd();
    }

    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
}

// Reads a numeric Lua value or a Vector2/3/4 / Color / array table into out[0..3].
// Returns the number of components found (0 = not a numeric value).
int read_floats_at(lua_State* L, int idx, float out[4]) {
    if (idx < 0) idx = lua_gettop(L) + idx + 1;
    if (lua_isnumber(L, idx)) { out[0] = (float)lua_tonumber(L, idx); return 1; }
    if (lua_isboolean(L, idx)) { out[0] = lua_toboolean(L, idx) ? 1.0f : 0.0f; return 1; }
    if (!lua_istable(L, idx)) return 0;
    static const char* const xyzw[4] = { "x", "y", "z", "w" };
    static const char* const rgba[4] = { "r", "g", "b", "a" };
    int n = 0;
    for (int set = 0; set < 3 && n == 0; ++set) {
        int cnt = 0;
        for (int k = 0; k < 4; ++k) {
            if (set == 0) lua_getfield(L, idx, xyzw[k]);
            else if (set == 1) lua_getfield(L, idx, rgba[k]);
            else lua_rawgeti(L, idx, k + 1);
            if (lua_isnumber(L, -1)) { out[k] = (float)lua_tonumber(L, -1); cnt = k + 1; }
            lua_pop(L, 1);
            if (cnt != k + 1) break;
        }
        n = cnt;
    }
    return n;
}

bool read_color_at(lua_State* L, int idx, float out[4]) {
    if (!lua_istable(L, idx)) return false;
    if (idx < 0) idx = lua_gettop(L) + idx + 1;
    lua_getfield(L, idx, "r"); if (lua_isnumber(L, -1)) out[0] = (float)lua_tonumber(L, -1); lua_pop(L, 1);
    lua_getfield(L, idx, "g"); if (lua_isnumber(L, -1)) out[1] = (float)lua_tonumber(L, -1); lua_pop(L, 1);
    lua_getfield(L, idx, "b"); if (lua_isnumber(L, -1)) out[2] = (float)lua_tonumber(L, -1); lua_pop(L, 1);
    lua_getfield(L, idx, "a"); if (lua_isnumber(L, -1)) out[3] = (float)lua_tonumber(L, -1); lua_pop(L, 1);
    return true;
}

// Reads the fill/outline colors of a text mesh (mesh table at stack top).
// A stored ("_name" / "__name") entity field: read raw, a missing one must not go through the class system.
void lua_getfield_raw(lua_State* L, int idx, const char* name) {
    if (idx < 0) idx = lua_gettop(L) + idx + 1;
    lua_pushstring(L, name);
    lua_rawget(L, idx);
}

void read_font_style(lua_State* L, MeshRenderInfo& mi) {
    std::string mat_name;
    lua_getfield_raw(L, -1, "_subMeshMatNames");
    if (lua_istable(L, -1)) {
        lua_rawgeti(L, -1, 1);
        if (lua_type(L, -1) == LUA_TSTRING) mat_name = lua_tostring(L, -1);
        lua_pop(L, 1);
    }
    lua_pop(L, 1);

    if (!mat_name.empty()) {
        lua_getglobal(L, "__ShaderMaterials");
        if (lua_istable(L, -1)) {
            lua_getfield(L, -1, mat_name.c_str());
            if (lua_istable(L, -1)) {
                lua_rawgeti(L, -1, 1);
                if (lua_istable(L, -1)) {
                    lua_getfield(L, -1, "ShaderName");
                    if (lua_type(L, -1) == LUA_TSTRING) {
                        mi.font_outlined = std::string(lua_tostring(L, -1)).find("Outlined") != std::string::npos;
                    }
                    lua_pop(L, 1);
                    lua_getfield(L, -1, "u_InnerColor");
                    if (read_color_at(L, -1, mi.font_inner)) mi.font_has_inner = true;
                    lua_pop(L, 1);
                    lua_getfield(L, -1, "u_OutlineColor");
                    read_color_at(L, -1, mi.font_outline);
                    lua_pop(L, 1);
                }
                lua_pop(L, 1);
            }
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
    }

    // Per-mesh overrides set through SetShaderParameter after creation
    lua_getfield_raw(L, -1, "_shaderParams");
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, "u_InnerColor");
        if (read_color_at(L, -1, mi.font_inner)) mi.font_has_inner = true;
        lua_pop(L, 1);
        lua_getfield(L, -1, "u_OutlineColor");
        read_color_at(L, -1, mi.font_outline);
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
}

// Resolves the material (.jsm) name of the mesh table at the stack top and its u_Color tint
// (per-mesh SetShaderParameter override first, otherwise the shader's global value).
void read_material_info(lua_State* L, MeshRenderInfo& mi) {
    lua_getfield_raw(L, -1, "_subMeshMatNames");
    if (lua_istable(L, -1)) {
        lua_rawgeti(L, -1, 1);
        if (lua_type(L, -1) == LUA_TSTRING) mi.material = lua_tostring(L, -1);
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    if (mi.material.empty()) {
        lua_getfield_raw(L, -1, "_Material");
        if (lua_type(L, -1) == LUA_TSTRING) mi.material = lua_tostring(L, -1);
        lua_pop(L, 1);
    }
    if (mi.material.empty()) {
        lua_getglobal(L, "GeometryToMaterial");
        if (lua_istable(L, -1)) {
            lua_getfield(L, -1, mi.mesh_name.c_str());
            if (lua_istable(L, -1)) {
                lua_rawgeti(L, -1, 1);
                if (lua_istable(L, -1)) {
                    lua_getfield(L, -1, "MaterialName");
                    if (lua_type(L, -1) == LUA_TSTRING) mi.material = lua_tostring(L, -1);
                    lua_pop(L, 1);
                }
                lua_pop(L, 1);
            }
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
    }

    if (!mi.material.empty() && GLShaders_Available()) {
        const MaterialInfo* mat0 = MaterialManager_Get(mi.material);
        if (mat0 && mat0->has_blend && !mat0->shader.empty() && GLShaders_Get(mat0->shader)) mi.glsl_blended = true;
    }
    if (mi.material.rfind("mat_vortex", 0) == 0 || mi.material.rfind("fx_vortex", 0) == 0) { mi.vortex_part = true; mi.vortex_backdrop = mi.vis_flags.empty() || mi.vis_flags[0] != "DefaultScene"; }

    lua_getfield_raw(L, -1, "_shaderParams");
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, "u_Color");
        if (read_color_at(L, -1, mi.tint)) mi.has_tint = true;
        lua_pop(L, 1);
        lua_pushnil(L);
        while (lua_next(L, -2) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING) {
                ShaderParamValue sp;
                sp.n = read_floats_at(L, -1, sp.v);
                if (sp.n > 0) {
                    sp.name = lua_tostring(L, -2);
                    mi.shader_params.push_back(sp);
                }
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    if (!mi.has_tint && !mi.material.empty()) {
        const MaterialInfo* mat = MaterialManager_Get(mi.material);
        if (mat && !mat->shader.empty()) {
            lua_getglobal(L, "__ShaderGlobals");
            if (lua_istable(L, -1)) {
                lua_getfield(L, -1, mat->shader.c_str());
                if (lua_istable(L, -1)) {
                    lua_getfield(L, -1, "u_Color");
                    if (read_color_at(L, -1, mi.tint)) mi.has_tint = true;
                    lua_pop(L, 1);
                }
                lua_pop(L, 1);
            }
            lua_pop(L, 1);
        }
    }
}

struct GetPropStat { double ms = 0; long n = 0, fallback = 0, mismatch = 0; };
static std::unordered_map<std::string, GetPropStat> s_gp_stats;

// Reads entity property `name` the way the class system would: through its getter, then the stored "_name" field.
static void lua_get_prop_slow(lua_State* L, int idx, const char* name) {
    lua_getfield(L, idx, name);
    if (!lua_isnil(L, -1)) return;
    lua_pop(L, 1);
    std::string private_name = std::string("_") + name;
    lua_getfield(L, idx, private_name.c_str());
}

static bool gp_equal(lua_State* L, int a, int b, int depth = 0) {
    a = lua_gettop(L) + a + 1; b = lua_gettop(L) + b + 1;
    if (lua_type(L, a) != lua_type(L, b)) return false;
    if (lua_rawequal(L, a, b)) return true;
    if (lua_type(L, a) != LUA_TTABLE || depth > 2) return false;
    static const char* keys[] = { "x", "y", "z", "w", "r", "g", "b", "a", "_m", "Position", "Scale", "Min", "Max" };
    bool any = false;
    for (const char* k : keys) {
        lua_getfield(L, a, k); lua_getfield(L, b, k);
        const bool both_nil = lua_isnil(L, -1) && lua_isnil(L, -2);
        const bool eq = both_nil || gp_equal(L, -2, -1, depth + 1);
        lua_pop(L, 2);
        if (!both_nil) any = true;
        if (!eq) return false;
    }
    if (!any) {   // arrays (VisibilityFlags and the like)
        if (lua_objlen(L, a) != lua_objlen(L, b)) return false;
        for (int i = 1; i <= (int)lua_objlen(L, a); ++i) {
            lua_rawgeti(L, a, i); lua_rawgeti(L, b, i);
            const bool eq = gp_equal(L, -2, -1, depth + 1);
            lua_pop(L, 2);
            if (!eq) return false;
        }
    }
    return true;
}

// Entity properties: the stored "_name" field is the value whenever it is set (the getters of the mesh stubs and the
// transform classes return it), so it is read directly; only a missing field goes through the class system.
void lua_get_prop(lua_State* L, int idx, const char* name) {
    static const bool verify = Diag_Getenv("TIMERUN_GATHER_VERIFY") != nullptr;
    static std::unordered_map<const char*, std::string> private_names;
    if (idx < 0) idx = lua_gettop(L) + idx + 1;
    auto it = private_names.find(name);
    if (it == private_names.end()) it = private_names.emplace(name, std::string("_") + name).first;
    // The properties that most meshes simply do not have (a name, a scissor, an atlas transform): when the lookup found nothing, the mesh says so with a
    // `false` in the private field, and the next frames skip the two class-system lookups it takes to find that out (about a third of the gather).  A plain
    // field assigned since (o.Scissor = ...: there is no setter, it lands under the plain name) is still found; a setter that stores under the private
    // name overwrites the marker.
    static const bool no_neg = Diag_Getenv("TIMERUN_NO_NEGCACHE") != nullptr;   // (debug aid: the old lookups, for a comparison)
    const bool neg_cacheable = !no_neg && (!strcmp(name, "Id") || !strcmp(name, "Scissor") || !strcmp(name, "TextureTransform"));
    lua_pushstring(L, it->second.c_str());
    lua_rawget(L, idx);
    if (neg_cacheable && lua_type(L, -1) == LUA_TBOOLEAN && !lua_toboolean(L, -1)) {
        lua_pop(L, 1);
        lua_pushstring(L, name);
        lua_rawget(L, idx);
        goto got;
    }
    if (lua_isnil(L, -1) && strcmp(name, "TextureResource") == 0) {
        // The sprites' getter of the property is "the texture of the first sub mesh", which the stubs keep in _subMeshTextures: read it here instead of two
        // Lua calls for each sprite every frame (62 in the menu).
        lua_pop(L, 1);
        lua_pushstring(L, "_subMeshTextures");
        lua_rawget(L, idx);
        if (lua_istable(L, -1)) {
            lua_rawgeti(L, -1, 1);
            lua_remove(L, -2);
            if (lua_type(L, -1) == LUA_TSTRING && lua_objlen(L, -1) > 0) goto got;
            lua_pop(L, 1);
        } else {
            lua_pop(L, 1);
        }
        lua_pushnil(L);
    }
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_get_prop_slow(L, idx, name);
        if (neg_cacheable && lua_isnil(L, -1)) {
            lua_pushstring(L, it->second.c_str());
            lua_pushboolean(L, 0);
            lua_rawset(L, idx);
        }
    }
    got:
    if (verify) {
        lua_get_prop_slow(L, idx, name);
        GetPropStat& s = s_gp_stats[name];
        ++s.n;
        const bool marker_only = lua_isnil(L, -2) && lua_type(L, -1) == LUA_TBOOLEAN && !lua_toboolean(L, -1);   // (the slow lookup also finds the "nothing here" marker)
        if (!marker_only && !gp_equal(L, -2, -1)) {
            ++s.mismatch;
            if (s.mismatch <= 3) {
                lua_getfield(L, idx, "ClassName");
                std::cout << "[GVERIFY] mismatch " << name << " class=" << (lua_isstring(L, -1) ? lua_tostring(L, -1) : "?") << " fast type=" << lua_typename(L, lua_type(L, -3)) << " slow type=" << lua_typename(L, lua_type(L, -2)) << std::endl;
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);   // drop the slow value, keep the fast one
    }
}
void Renderer_DumpGatherProf() {
    for (auto& kv : s_gp_stats) std::cout << "[GVERIFY] " << kv.first << " n=" << kv.second.n << " mismatches=" << kv.second.mismatch << std::endl;
}
