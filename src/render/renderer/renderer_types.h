#pragma once
// The records the scene pass works on (a camera, a mesh with its material and shader parameters ...) and the structs the parts of the renderer share.
// Not a public interface: the rest of the program uses renderer.h.
#include "geometry_manager.h"
#include "gl_shaders.h"
#include "lua_include.h"
#include <string>
#include <vector>
#include <unordered_map>
#include <cmath>
#include <cstring>
#include <SDL.h>
#ifdef _WIN32
#include <windows.h>
#endif
#include <GL/gl.h>

// OpenGL 2 constants the GL header of the platform may not have
#ifndef GL_FLOAT_VEC2
#define GL_FLOAT_VEC2 0x8B50
#define GL_FLOAT_VEC3 0x8B51
#define GL_FLOAT_VEC4 0x8B52
#define GL_FLOAT_MAT4 0x8B5C
#define GL_SAMPLER_2D 0x8B5E
#endif
#ifndef GL_ARRAY_BUFFER
#define GL_ARRAY_BUFFER 0x8892
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

struct MatrixTransform {
    float m[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };
    bool valid = false;

    void transform(float x, float y, float z, float& ox, float& oy, float& oz) const {
        ox = m[0] * x + m[1] * y + m[2] * z + m[3];
        oy = m[4] * x + m[5] * y + m[6] * z + m[7];
        oz = m[8] * x + m[9] * y + m[10] * z + m[11];
    }
};

struct CamRenderInfo {
    std::string flag;
    std::string proj;
    float priority = 0.0f;
    float ortho_w = 2.0f;
    float ortho_h = 3.55f;
    float fov_y = 60.0f * 3.14159265f / 180.0f;
    float near_clip = 0.1f;
    float far_clip = 1000.0f;
    float px = 0.0f, py = 0.0f, pz = 0.0f;
    float qx = 0.0f, qy = 0.0f, qz = 0.0f, qw = 1.0f;
    bool auto_clear_depth = true;
    bool auto_clear_color = false;
};

struct SubQuadInfo {
    MatrixTransform transform;
    MatrixTransform uv_transform;
    bool has_uv_transform = false;
};

struct ShaderParamValue {
    std::string name;
    float v[4] = { 0, 0, 0, 0 };
    int n = 0;
};

struct MeshRenderInfo {
    std::string mesh_name;
    std::string texture;
    std::vector<std::string> vis_flags;
    float px = 0.0f, py = 0.0f, pz = 0.0f;
    float sx = 1.0f, sy = 1.0f, sz = 1.0f;
    float qx = 0.0f, qy = 0.0f, qz = 0.0f, qw = 1.0f;
    float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
    // AmbientColor is the tint/alpha of GUI sprites (PakGUIElement2D.Alpha writes
    // AmbientColor.a); the GUISimpleDiffuse shader multiplied it into the texture.
    float amb[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    float z_order = 0.0f;
    MatrixTransform tex_transform;
    bool has_tex_transform = false;
    std::vector<SubQuadInfo> batched_quads;
    bool hidden_empty_flags = false; // VisibilityFlags explicitly set to {} (e.g. CoinPool coins draw through their batch)
    int skel_id = 0;                // skeletal animation instance (Skeletal_GetPalette), 0 = none
    // Instanced batches (CoinPool): the game computes one clip-space matrix (and rotation) per
    // instance and hands them over as the u_BoneMatrices / u_Rotations shader parameters.
    std::vector<float> bone_override;   // count * 16, column-major
    std::vector<float> rot_override;
    std::string entity_id;
    std::string class_name;
    std::string parent_id;
    std::string parent_class;
    bool has_scissor = false;
    float scissor_x = 0.0f, scissor_y = 0.0f;
    float scissor_half_w = 0.0f, scissor_half_h = 0.0f;

    // Text (font_mesh_N) styling, resolved from the entity's shader material
    // parameters (u_InnerColor / u_OutlineColor) the way the original
    // FontSimpleAlpha / FontOutlinedAlpha shaders consumed them.
    std::string material;           // material (.jsm) name, if known
    bool has_tint = false;          // u_Color shader parameter (per mesh or per shader)
    float tint[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    std::vector<ShaderParamValue> shader_params;   // per-mesh SetShaderParameter overrides
    bool transparent_group = false;  // second VisibilityFlags entry == "Transparent": drawn after opaque meshes of the camera
    bool fortune_text = false;      // text of a fortune card: in front of the card (DepthFunc Less), so drawn after it and depth tested
    bool vortex_part = false;       // vortex rings/stars/lightning: drawn in ZOrder order, behind the scene models
    bool vortex_backdrop = false;   // vortex of a layer of its own (quest map): under everything else there
    bool glsl_blended = false;      // drawn with a GLSL shader and a blending material (after the opaque meshes)
    bool overlay = false;           // second VisibilityFlags entry == "Overlay" (drawn after Opaque/Transparent groups)
    bool is_font = false;
    bool font_outlined = false;
    bool font_has_inner = false;
    float font_inner[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    float font_outline[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
};

struct RenderVec4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 0.0f;
};

struct PackedVertex {
    float pos[3];
    float normal[4];
    float uv[2];
    float color[4];
    float blend_indices[4];
    float blend_weights[4];
};

struct GlslDrawContext {
    float cam_pos[3];
    float world[16];
    float viewproj[16] = {};   // camera view-projection only (the shadow volume shaders transform world space themselves)
};

enum ShadowRole { SHADOW_NONE, SHADOW_INIT, SHADOW_MARK, SHADOW_APPLY };

struct RenderProfile {
    double t_cams = 0, t_gather = 0, t_draw = 0;
    int frames = 0;
    Uint64 t0 = 0, t1 = 0, t2 = 0;
    void begin() { t0 = SDL_GetPerformanceCounter(); }
    void mark_cams() { t1 = SDL_GetPerformanceCounter(); }
    void mark_gather() { t2 = SDL_GetPerformanceCounter(); }
    void end() {
        const double f = 1000.0 / (double)SDL_GetPerformanceFrequency();
        const Uint64 t3 = SDL_GetPerformanceCounter();
        if (t1 < t0) t1 = t0;
        if (t2 < t1) t2 = t1;
        t_cams += (t1 - t0) * f; t_gather += (t2 - t1) * f; t_draw += (t3 - t2) * f;
        if (++frames % 100 == 0) {
            std::cout << "[RPROF] cams=" << t_cams / 100 << " gather=" << t_gather / 100 << " draw=" << t_draw / 100 << " ms/frame" << std::endl;
            t_cams = t_gather = t_draw = 0;
        }
    }
};
extern RenderProfile s_rprof;
