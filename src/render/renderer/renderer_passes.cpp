// Part of renderer.cpp, split off it (shares what it needs through renderer_internal.h and renderer_types.h).
// Helpers of the render passes: the profile switch and its scope, the quest map's bend shader, the stencil shadow volumes of the Prince (the three
// materials: init, mark, apply) and the world bend shader.

#include <set>
#include <iostream>
#include "platform_compat.h"
#include "renderer_internal.h"

RenderProfile s_rprof;

void Renderer_SetProfile(bool on) { g_render.profile = on; }


// The quest map bends and twists its 3D world in the vertex shaders (QUESTMAP variants of the
// shaders).  Sprites, texts and particles of that layer go through the fixed-function pipeline,
// so they use this small program with the very same bend/twist so that the Prince indicator,
// node labels and spotlights stay on top of the nodes.
static const char* kQuestBendVS =
    "uniform vec4 u_BendParameters;\n"
    "uniform float u_BendPivotDistance;\n"
    "uniform vec4 u_TwistPosition;\n"
    "uniform float u_XScale;\n"
    "void main() {\n"
    "  vec4 p = gl_ModelViewProjectionMatrix * gl_Vertex;\n"
    "  float distance = abs(p.z - u_BendPivotDistance);\n"
    "  vec2 off = pow(vec2(distance, distance), u_BendParameters.xy) * u_BendParameters.zw;\n"
    "  off.x *= u_XScale;\n"
    "  p.xy += off;\n"
    "  p.xy /= p.w;\n"
    "  float depth = clamp(pow(p.z / u_TwistPosition.z * 0.35, 2.0), 0.0, 1.0);\n"
    "  p.x += sin(depth * 7.5 - 1.0) * (0.6 - depth / 2.0) * u_XScale;\n"
    "  p.xy *= p.w;\n"
    "  gl_Position = p;\n"
    "  gl_FrontColor = gl_Color;\n"
    "  gl_TexCoord[0] = gl_MultiTexCoord0;\n"
    "}\n";
static const char* kQuestBendFS =
    "uniform sampler2D u_Tex;\n"
    "void main() {\n"
    "  gl_FragColor = texture2D(u_Tex, gl_TexCoord[0].xy) * gl_Color;\n"
    "}\n";

bool quest_bend_begin(lua_State* L) {
    static bool registered = false;
    if (!registered) { GLShaders_RegisterEmbedded("__quest_bend_fixed", kQuestBendVS, kQuestBendFS); registered = true; }
    const GLShaderProgram* prog = GLShaders_Get("__quest_bend_fixed");
    if (!prog) return false;
    MeshRenderInfo dummy;
    GLShaders_Use(prog->program);
    for (const auto& u : prog->uniforms) {
        if (u.location < 0) continue;
        if (u.name.compare(0, 6, "_gl4es") == 0) continue;   // (gl4es sets its own matrices)
        if (u.name == "u_Tex") { GLShaders_Uniform1i(u.location, 0); continue; }
        if (u.name == "u_XScale") {   // the sideways bend and twist are in units of the window's width: on a window wider than the box they shrink with the box's share of it
            GLShaders_Uniform1f(u.location, QuestXScale());
            continue;
        }
        float v[4] = { 0, 0, 0, 0 };
        int n = lookup_shader_value(L, dummy, "static_blsrf_questmap", u.name.c_str(), v);
        if (n == 0) n = default_shader_value(u.name, v);
        if (u.name == "u_BendPivotDistance") GLShaders_Uniform1f(u.location, v[0]);
        else GLShaders_Uniform4f(u.location, v[0], v[1], v[2], v[3]);
    }
    return true;
}
void quest_bend_end() { GLShaders_Use(0); }

// The Prince's shadow: a stencil shadow volume built from his skinned "_shadow" mesh.  Three meshes of the PrinceShadow
// entity are drawn in this order (materials ShadowVolumeStencilInitMat / MarkMat / ApplyMat of the game script):
//   init:  the bounding box's back faces replace the stencil with 16 where the scene lies inside the box,
//   mark:  the volume (faces away from the light pushed along u_ExtrusionVector); depth func Greater, so only faces
//          behind the scene count: back faces decrement, front faces increment, a point inside the volume ends at 15,
//   apply: the bounding box's back faces draw u_Color (black, 20 % alpha) where the stencil is below 16.
typedef void (APIENTRY *SV_StencilOpSeparate)(GLenum, GLenum, GLenum, GLenum);
typedef void (APIENTRY *SV_StencilFuncSeparate)(GLenum, GLenum, GLint, GLuint);
ShadowRole shadow_role(const MeshRenderInfo& m) {
    if (m.material == "ShadowVolumeStencilInitMat") return SHADOW_INIT;
    if (m.material == "ShadowVolumeStencilMarkMat") return SHADOW_MARK;
    if (m.material == "ShadowVolumeStencilApplyMat") return SHADOW_APPLY;
    return SHADOW_NONE;
}
void draw_shadow_volumes(lua_State* L, const std::vector<const MeshRenderInfo*>& list, const float cam_pos[3]) {
    static SV_StencilOpSeparate stencil_op = nullptr;
    static SV_StencilFuncSeparate stencil_func = nullptr;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        stencil_op = (SV_StencilOpSeparate)TR_GetGLProc("glStencilOpSeparate");
        stencil_func = (SV_StencilFuncSeparate)TR_GetGLProc("glStencilFuncSeparate");
    }
    if (!stencil_op || !stencil_func) return;
    GLint stencil_bits = 0;
    glGetIntegerv(GL_STENCIL_BITS, &stencil_bits);
    if (stencil_bits < 5) return;
    const MeshRenderInfo *init = nullptr, *mark = nullptr, *apply = nullptr;
    for (const MeshRenderInfo* m : list) {
        switch (shadow_role(*m)) {
            case SHADOW_INIT: init = m; break;
            case SHADOW_MARK: mark = m; break;
            case SHADOW_APPLY: apply = m; break;
            default: break;
        }
    }
    if (!mark || !apply) return;
    const GLShaderProgram* p_init = GLShaders_Get("ShadowVolumeNoFrag");
    const GLShaderProgram* p_mark = GLShaders_Get("ShadowVolumeMarkSkin4");
    const GLShaderProgram* p_apply = GLShaders_Get("ShadowVolumeApply");
    if (!p_init || !p_mark || !p_apply) return;

    float proj[16], mv[16], viewproj[16];
    glGetFloatv(GL_PROJECTION_MATRIX, proj);
    glGetFloatv(GL_MODELVIEW_MATRIX, mv);
    mat4_mul(proj, mv, viewproj);

    // The engine's winding convention; if the volume comes out inverted, swap these.
    const GLenum engine_front = GL_FRONT;
    const GLenum engine_back = GL_BACK;

    const float box_unscale = mark->sx;
    auto draw = [&](const MeshRenderInfo& m, const GLShaderProgram& prog, const MaterialInfo& mat) {
        const GeometryData* g = GeometryManager_Get(m.mesh_name);
        if (!g) return;
        GlslDrawContext ctx;
        ctx.cam_pos[0] = cam_pos[0]; ctx.cam_pos[1] = cam_pos[1]; ctx.cam_pos[2] = cam_pos[2];
        std::memcpy(ctx.viewproj, viewproj, sizeof(viewproj));
        float rot_m[16];
        quat_to_gl_matrix(m.qx, m.qy, m.qz, m.qw, rot_m);
        // The script sizes the boxes as BoundingBox.Size * the skeleton mesh scale, but Size is already scaled here;
        // undo that second scaling (the boxes are unit cubes).
        const float box_k = (m.mesh_name == "ShadowVolumeBoundingBox" && box_unscale > 0.0f) ? 1.0f / box_unscale : 1.0f;
        glPushMatrix();
        glLoadIdentity();
        glTranslatef(m.px, m.py, m.pz);
        glMultMatrixf(rot_m);
        glScalef(m.sx * box_k, m.sy * box_k, m.sz * box_k);
        glGetFloatv(GL_MODELVIEW_MATRIX, ctx.world);
        glPopMatrix();
        glPushMatrix();
        glTranslatef(m.px, m.py, m.pz);
        glMultMatrixf(rot_m);
        glScalef(m.sx * box_k, m.sy * box_k, m.sz * box_k);
        draw_geometry_glsl(L, m, *g, prog, mat, 0, ctx);
        glPopMatrix();
    };

    glEnable(GL_STENCIL_TEST);
    glStencilMask(0xFF);
    glClearStencil(16);
    glClear(GL_STENCIL_BUFFER_BIT);
    glStencilMask(31);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_GREATER);
    glEnable(GL_CULL_FACE);

    MaterialInfo mat;
    mat.depth_write_set = true;
    mat.depth_write = false;

    if (init) {
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glCullFace(engine_front);
        stencil_func(engine_back, GL_ALWAYS, 16, 31);
        stencil_op(engine_back, GL_KEEP, GL_KEEP, GL_REPLACE);
        stencil_func(engine_front, GL_NEVER, 16, 31);
        stencil_op(engine_front, GL_KEEP, GL_KEEP, GL_KEEP);
        draw(*init, *p_init, mat);
    }
    {
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glDisable(GL_CULL_FACE);
        stencil_func(engine_front, GL_ALWAYS, 0, 31);
        stencil_op(engine_front, GL_KEEP, GL_KEEP, GL_INCR);
        stencil_func(engine_back, GL_ALWAYS, 0, 31);
        stencil_op(engine_back, GL_KEEP, GL_KEEP, GL_DECR);
        draw(*mark, *p_mark, mat);
    }
    {
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glEnable(GL_CULL_FACE);
        glCullFace(engine_front);
        stencil_func(GL_FRONT_AND_BACK, GL_GREATER, 16, 159);
        stencil_op(GL_FRONT_AND_BACK, GL_KEEP, GL_KEEP, GL_KEEP);
        MaterialInfo apply_mat = mat;
        apply_mat.has_blend = true;
        apply_mat.blend_src = GL_SRC_ALPHA;
        apply_mat.blend_dst = GL_ONE_MINUS_SRC_ALPHA;
        apply_mat.blend_separate = true;
        apply_mat.blend_src_a = GL_ZERO;
        apply_mat.blend_dst_a = GL_ONE;
        draw(*apply, *p_apply, apply_mat);
    }

    glDisable(GL_STENCIL_TEST);
    glStencilMask(0xFF);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDisable(GL_CULL_FACE);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    GLShaders_Use(0);
}

// In-game world texts ("MARKET STREETS", tutorial hints) are fixed-function meshes, while the level
// geometry is bent and twisted in its vertex shaders (HIGH_END ApplyWorldBendingAndTwist).  Without
// the same deformation the text stays straight on curves and slopes and appears to float or sink
// into the floor, so it goes through this program, which replays that deformation.
static const char* kWorldBendVS =
    "uniform vec4 u_BendParameters;\n"
    "uniform float u_BendPivotDistance;\n"
    "uniform vec4 u_TwistPosition;\n"
    "uniform vec4 u_AxisFrequency;\n"
    "uniform vec4 u_TimeFrequency;\n"
    "uniform float u_BendingTime;\n"
    "void main() {\n"
    "  vec4 p = gl_ModelViewProjectionMatrix * gl_Vertex;\n"
    "  float distance = abs(p.z - u_BendPivotDistance);\n"
    "  p.xy += pow(vec2(distance, distance), u_BendParameters.xy) * u_BendParameters.zw;\n"
    "  p.xy /= p.w;\n"
    "  float depth = clamp(pow(p.z / u_TwistPosition.z, 2.0), 0.0, 1.0);\n"
    "  vec4 displacement = cos(p.xyxy * u_AxisFrequency + u_BendingTime * u_TimeFrequency);\n"
    "  p.xy += displacement.xz * displacement.yw * (0.03 * depth * u_TwistPosition.w);\n"
    "  p.x += sin(depth * 3.14) * cos(u_BendingTime * 0.5) * 0.2 * u_TwistPosition.w;\n"
    "  p.xy = mix(p.xy, u_TwistPosition.xy, vec2(0.8, 0.6) * (depth * u_TwistPosition.w));\n"
    "  p.xy *= p.w;\n"
    "  gl_Position = p;\n"
    "  gl_FrontColor = gl_Color;\n"
    "  gl_TexCoord[0] = gl_MultiTexCoord0;\n"
    "}\n";

bool world_bend_begin(lua_State* L) {
    static bool registered = false;
    if (!registered) { GLShaders_RegisterEmbedded("__world_bend_fixed", kWorldBendVS, kQuestBendFS); registered = true; }
    const GLShaderProgram* prog = GLShaders_Get("__world_bend_fixed");
    if (!prog) return false;
    MeshRenderInfo dummy;
    GLShaders_Use(prog->program);
    for (const auto& u : prog->uniforms) {
        if (u.location < 0) continue;
        if (u.name.compare(0, 6, "_gl4es") == 0) continue;   // (the matrices gl4es adds for the fixed-function inputs: it sets them itself; writing one as a vec4 is an OpenGL error every time)
        if (u.name == "u_Tex") { GLShaders_Uniform1i(u.location, 0); continue; }
        float v[4] = { 0, 0, 0, 0 };
        int n = lookup_shader_value(L, dummy, "static_blsrf", u.name.c_str(), v);
        if (n == 0) n = default_shader_value(u.name, v);
        if (u.name == "u_BendPivotDistance" || u.name == "u_BendingTime") GLShaders_Uniform1f(u.location, v[0]);
        else GLShaders_Uniform4f(u.location, v[0], v[1], v[2], v[3]);
    }
    return true;
}
