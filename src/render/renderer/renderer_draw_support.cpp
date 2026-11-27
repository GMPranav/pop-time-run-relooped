// Part of renderer.cpp, split off it (shares what it needs through renderer_internal.h and renderer_types.h).
// Support of the GLSL draw: 4x4 matrix helpers, the lookup of a shader's values and the defaults of the engine's own ones, packed vertex buffers of a
// sub mesh, and the bind offset / hand checks of skinned meshes.

#include <set>
#include "skeletal.h"
#include "log.h"
#include <iostream>
#include "renderer_internal.h"

// ---------------------------------------------------------------------------
// GLSL path: draws a mesh with the original game shader of its material.
// ---------------------------------------------------------------------------

void mat4_mul(const float a[16], const float b[16], float out[16]) {
    // column-major: out = a * b
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) sum += a[k * 4 + r] * b[c * 4 + k];
            out[c * 4 + r] = sum;
        }
    }
}

bool mat4_invert(const float m[16], float inv[16]) {
    float t[16];
    t[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    t[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    t[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    t[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    t[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    t[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    t[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    t[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    t[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    t[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    t[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    t[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    t[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    t[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    t[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    t[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
    float det = m[0] * t[0] + m[1] * t[4] + m[2] * t[8] + m[3] * t[12];
    if (std::fabs(det) < 1e-20f) return false;
    det = 1.0f / det;
    for (int i = 0; i < 16; ++i) inv[i] = t[i] * det;
    return true;
}

// Finds a shader uniform value: per-mesh override first, then the shader's own globals,
// then the shared global parameters.  Returns the component count (0 = not found).
int lookup_shader_value(lua_State* L, const MeshRenderInfo& m, const std::string& shader,
                               const char* name, float out[4]) {
    for (const auto& sp : m.shader_params) {
        if (sp.name == name) {
            for (int k = 0; k < 4; ++k) out[k] = sp.v[k];
            return sp.n;
        }
    }
    int n = 0;
    if (!m.material.empty()) {
        // Material parameters written by the game (Resource_SetShaderMaterialParam stores them in
        // MaterialResources_GetShaderMaterial(name)[1]): the weather presets' lighting lives here.
        lua_getglobal(L, "__ShaderMaterials");
        if (lua_istable(L, -1)) {
            lua_getfield(L, -1, m.material.c_str());
            if (lua_istable(L, -1)) {
                lua_rawgeti(L, -1, 1);
                if (lua_istable(L, -1)) {
                    lua_getfield(L, -1, name);
                    n = read_floats_at(L, -1, out);
                    lua_pop(L, 1);
                }
                lua_pop(L, 1);
            }
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        if (n > 0) return n;
    }
    lua_getglobal(L, "__ShaderGlobals");
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, shader.c_str());
        if (lua_istable(L, -1)) {
            lua_getfield(L, -1, name);
            n = read_floats_at(L, -1, out);
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    if (n > 0) return n;
    lua_getglobal(L, "__RenderShaderParameters");
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, name);
        n = read_floats_at(L, -1, out);
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    return n;
}

// The Quest Map's bend and twist are sideways offsets in clip space (units of the window's width): on a window wider than the game's box they are
// made smaller by the box's share of the width, so the map looks inside the box as it does at the native shape (1 everywhere else).
float QuestXScale() {
    if (!g_render.screen_fit || g_render.window_w <= 0 || g_render.window_h <= 0) return 1.0f;
    int bx, by, bw, bh;
    GameBox(bx, by, bw, bh);
    return std::min(1.0f, (float)bw / (float)g_render.window_w);
}

int default_shader_value(const std::string& name, float out[4]) {
    auto set = [&](float a, float b, float c, float d, int n) { out[0] = a; out[1] = b; out[2] = c; out[3] = d; return n; };
    if (name == "u_QuestXScale") return set(QuestXScale(), 0, 0, 0, 1);
    if (name == "u_ObjectAlpha") return set(1, 0, 0, 0, 1);
    if (name == "u_Color" || name == "u_AmbientColor") return set(1, 1, 1, 1, 4);
    if (name == "u_DesaturationContrast") return set(0, 1, 0, 0, 3);
    if (name == "u_DirLightColor" || name == "u_DirLightSpecularColor") return set(0, 0, 0, 1, 4);
    if (name == "u_DirLightDirection") return set(0, 0, -1, 0, 3);
    if (name == "u_FogColor") return set(0, 0, 0, 1, 4);
    if (name == "u_VerticalFogParameters") return set(-100000.0f, 1, 0, 0, 2);
    if (name == "u_BendParameters") return set(1, 1, 0, 0, 4);
    if (name == "u_TwistPosition") return set(0, 0, 1, 0, 4);
    if (name == "u_MaterialAmbientColor") return set(1, 1, 1, 1, 4);
    if (name == "u_LavaFade") return set(-1, -1, 0, 0, 2);
    if (name == "u_AxisFrequency" || name == "u_TimeFrequency") return set(1, 1, 1, 1, 4);
    return 0;
}

void ensure_submesh_buffers(GeometrySubMesh& sub) {
    if (sub.vbo != 0) return;
    SlowScope slow_scope("buffers", std::to_string(sub.vertices.size()) + " vertices", 8.0);
    std::vector<PackedVertex> packed(sub.vertices.size());
    for (size_t i = 0; i < sub.vertices.size(); ++i) {
        const GeometryVertex& v = sub.vertices[i];
        PackedVertex& p = packed[i];
        p.pos[0] = v.x; p.pos[1] = v.y; p.pos[2] = v.z;
        p.normal[0] = v.nx; p.normal[1] = v.ny; p.normal[2] = v.nz; p.normal[3] = v.grey;
        // The shaders multiply a_TexCoord by 8 (the vertex format stores UV / 8).
        p.uv[0] = v.u / 8.0f; p.uv[1] = v.v / 8.0f;
        for (int k = 0; k < 4; ++k) {
            p.color[k] = v.color[k];
            p.blend_indices[k] = v.blend_indices[k];
            p.blend_weights[k] = v.blend_weights[k];
        }
    }
    sub.vbo = GLShaders_CreateBuffer(GL_ARRAY_BUFFER, packed.data(), packed.size() * sizeof(PackedVertex));
    sub.ibo = GLShaders_CreateBuffer(GL_ELEMENT_ARRAY_BUFFER, sub.indices.data(), sub.indices.size() * sizeof(uint32_t));
}


// A skinned mesh is normally made in the rest pose of its skeleton.  The giant snake of the dungeon is not: its mesh lies about 19 m beside the joints,
// so every vertex swung on a lever that long and the snake came apart into long thin shards.  The offset of a mesh from its skeleton is measured once
// (the mean of vertex minus the weighted joints it hangs on) and, when it is large, handed to the skeleton as part of the inverse bind.
void EnsureSkinBindOffset(int skel_id, const GeometryData& geom) {
    const EdgeSkeleton* sk = Skeletal_GetInstanceSkeleton(skel_id);
    if (!sk || sk->num_joints <= 0 || sk->base_model.size() < (size_t)sk->num_joints * 16) return;
    struct Off { float t[3]; };
    static std::unordered_map<std::string, Off> cache;
    const std::string key = geom.name + "|" + sk->name;
    auto it = cache.find(key);
    if (it == cache.end()) {
        Off off = { { 0, 0, 0 } };
        double sum[3] = { 0, 0, 0 }; size_t count = 0;
        float mn[3] = { 1e30f, 1e30f, 1e30f }, mx[3] = { -1e30f, -1e30f, -1e30f };
        bool usable = true;
        for (const auto& sub : geom.submeshes) {
            if (!sub.has_blend_weights) { usable = false; break; }
            for (const auto& v : sub.vertices) {
                int idx[4] = { 0, 0, 0, 0 }; float w[4] = { 0, 0, 0, 0 };
                if (sub.has_blend_indices) { for (int k = 0; k < 4; ++k) { idx[k] = (int)(v.blend_indices[k] + 0.5f); w[k] = v.blend_weights[k]; } }
                else { idx[0] = (int)(v.blend_weights[2] * 255.0f + 0.5f); idx[1] = (int)(v.blend_weights[3] * 255.0f + 0.5f); w[0] = v.blend_weights[0]; w[1] = v.blend_weights[1]; }   // two bones packed in one attribute
                float wsum = w[0] + w[1] + w[2] + w[3];
                if (wsum <= 0.0f) continue;
                float jp[3] = { 0, 0, 0 };
                for (int k = 0; k < 4; ++k) {
                    if (w[k] <= 0.0f) continue;
                    if (idx[k] < 0 || idx[k] >= sk->num_joints) { usable = false; break; }
                    const float* m = &sk->base_model[(size_t)idx[k] * 16];
                    for (int c = 0; c < 3; ++c) jp[c] += w[k] / wsum * m[12 + c];
                }
                if (!usable) break;
                const float p3[3] = { v.x, v.y, v.z };
                for (int c = 0; c < 3; ++c) { sum[c] += p3[c] - jp[c]; mn[c] = std::min(mn[c], p3[c]); mx[c] = std::max(mx[c], p3[c]); }
                ++count;
            }
            if (!usable) break;
        }
        if (usable && count > 0) {
            const float mean[3] = { (float)(sum[0] / count), (float)(sum[1] / count), (float)(sum[2] / count) };
            const float diag = std::sqrt((mx[0]-mn[0])*(mx[0]-mn[0]) + (mx[1]-mn[1])*(mx[1]-mn[1]) + (mx[2]-mn[2])*(mx[2]-mn[2]));
            const float len = std::sqrt(mean[0]*mean[0] + mean[1]*mean[1] + mean[2]*mean[2]);
            if (diag > 0.0f && len > 0.25f * diag) { for (int c = 0; c < 3; ++c) off.t[c] = mean[c]; std::cout << "[SKIN] " << key << ": the mesh lies (" << mean[0] << "," << mean[1] << "," << mean[2] << ") from its skeleton's rest pose: bind offset applied" << std::endl; }
        }
        it = cache.emplace(key, off).first;
    }
    Skeletal_SetBindOffset(skel_id, it->second.t);
}

// Debug aid (TIMERUN_LOG_SKIN=1, with --log-anims): where the skin of a Prince's hand is drawn against where its joint is.  The mean of the vertices that hang on the
// right hand joint, moved by the palette that is handed to the shader, is compared to the joint's position (both in model space, in 1/100 m): they should be one
// place, and the weapon is placed from the joint.
void LogSkinVsJoint(int skel_id, const GeometryData& geom, const float* palette, int palette_count) {
    if (!palette || geom.name.find("prince") == std::string::npos) return;
    static std::unordered_map<std::string, int> calls;   // (per mesh: the shop's meshes are drawn far more often than the run's)
    if (++calls[geom.name] % 90 != 1) return;
    const int j = Skeletal_FindJointByName(skel_id, "BipPrince_R_Hand");
    float jp[3];
    if (j < 0 || !Skeletal_GetJointModelPos(skel_id, j, jp)) return;
    double sum[3] = { 0, 0, 0 }; size_t count = 0;
    for (const auto& sub : geom.submeshes) {
        if (!sub.has_blend_weights) continue;
        for (const auto& v : sub.vertices) {
            int idx[4]; float w[4];
            if (sub.has_blend_indices) { for (int k = 0; k < 4; ++k) { idx[k] = (int)(v.blend_indices[k] + 0.5f); w[k] = v.blend_weights[k]; } }
            else { idx[0] = (int)(v.blend_weights[2] * 255.0f + 0.5f); idx[1] = (int)(v.blend_weights[3] * 255.0f + 0.5f); idx[2] = idx[3] = 0; w[0] = v.blend_weights[0]; w[1] = v.blend_weights[1]; w[2] = w[3] = 0; }
            float best = 0; int bi = -1;
            for (int k = 0; k < 4; ++k) if (w[k] > best) { best = w[k]; bi = idx[k]; }
            if (bi != j || best < 0.9f) continue;   // (the vertices that hang on the hand joint alone)
            const float* m = palette + (size_t)j * 16;
            if (j >= palette_count) continue;
            sum[0] += m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12];
            sum[1] += m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13];
            sum[2] += m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14];
            ++count;
        }
    }
    if (count == 0) return;
    const float mean[3] = { (float)(sum[0] / count), (float)(sum[1] / count), (float)(sum[2] / count) };
    // (the vertices hang a fixed distance from the joint, whichever way the hand turns: the distance at the first call is the one to expect)
    const float d = std::sqrt((mean[0] - jp[0]) * (mean[0] - jp[0]) + (mean[1] - jp[1]) * (mean[1] - jp[1]) + (mean[2] - jp[2]) * (mean[2] - jp[2]));
    static std::unordered_map<std::string, float> rest_map;   // (the distance at the first call, per mesh)
    float& rest_d = rest_map.emplace(geom.name, d).first->second;
    std::cout << "[SKIN] hand skin from its joint: " << d << " (first " << rest_d << ")" << (std::fabs(d - rest_d) > 1.0f ? "  <-- MISMATCH" : "") << " skel=" << skel_id << " mesh=" << geom.name << std::endl;
}
