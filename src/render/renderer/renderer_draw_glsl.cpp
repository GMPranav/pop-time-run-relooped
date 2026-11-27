// Part of renderer.cpp, split off it (shares what it needs through renderer_internal.h and renderer_types.h).
// GlslDrawContext and draw_geometry_glsl: draws one mesh with the original game shader of its material (uniforms, textures, skinning, blending).

#include <set>
#include "diagnostics.h"
#include "skeletal.h"
#include "texture_manager.h"
#include <iostream>
#include "renderer_internal.h"

void draw_geometry_glsl(lua_State* L, const MeshRenderInfo& m, const GeometryData& geom,
                               const GLShaderProgram& prog, const MaterialInfo& mat, GLuint tex,
                               const GlslDrawContext& ctx) {
    float mv[16], proj[16], wvp[16], mv_inv[16], world_inv[16];
    glGetFloatv(GL_MODELVIEW_MATRIX, mv);
    glGetFloatv(GL_PROJECTION_MATRIX, proj);
    mat4_mul(proj, mv, wvp);
    if (!mat4_invert(mv, mv_inv)) for (int i = 0; i < 16; ++i) mv_inv[i] = (i % 5 == 0) ? 1.0f : 0.0f;
    if (!mat4_invert(ctx.world, world_inv)) for (int i = 0; i < 16; ++i) world_inv[i] = (i % 5 == 0) ? 1.0f : 0.0f;

    gl_check("before shader use");
    GLShaders_Use(prog.program);
    gl_check("GLShaders_Use");
    GLShaders_UniformMatrix4(prog.u_wvp, 1, wvp);
    GLShaders_UniformMatrix4(prog.u_world, 1, ctx.world);
    GLShaders_UniformMatrix4(prog.u_world_inv, 1, world_inv);
    // Spark2 camera space is X right, Y forward, Z up; OpenGL eye space is X right, Y up, -Z forward.
    // Shaders read the view direction as mat3(u_WorldViewMatrixInverse)[1] (the forward axis in
    // object space), so hand them the inverse of the *Spark2* world-view matrix: inverse(MV_gl) * P with
    // P mapping Spark2 eye axes to GL eye axes.  (The translation column, the camera position, is unchanged.)
    static const float kSparkToGl[16] = { 1, 0, 0, 0,   0, 0, -1, 0,   0, 1, 0, 0,   0, 0, 0, 1 };
    float mv_inv_spark[16];
    mat4_mul(mv_inv, kSparkToGl, mv_inv_spark);
    GLShaders_UniformMatrix4(prog.u_worldview_inv, 1, mv_inv_spark);
    GLShaders_Uniform1i(prog.u_diffuse, 0);

    static std::vector<float> s_bone_scratch;
    for (const auto& u : prog.uniforms) {
        if (u.location < 0) continue;
        if (u.name == "u_WorldViewProjectionMatrix" || u.name == "u_WorldMatrix" ||
            u.name == "u_WorldMatrixInverse" || u.name == "u_WorldViewMatrixInverse" ||
            u.type == GL_SAMPLER_2D) {
            continue;
        }
        if (u.name == "u_BoneMatrices") {
            // Skinning matrices of the entity's skeletal animation; identity (bind pose) without one.
            if (u.type == GL_FLOAT_MAT4) {
                const size_t need = (size_t)u.size * 16;
                int palette_count = 0;
                if (m.skel_id) EnsureSkinBindOffset(m.skel_id, geom);
                const float* palette = m.skel_id ? Skeletal_GetPalette(m.skel_id, palette_count) : nullptr;
                if (!m.bone_override.empty()) { palette = m.bone_override.data(); palette_count = (int)(m.bone_override.size() / 16); }
                { static const bool log_skin = Diag_Getenv("TIMERUN_LOG_SKIN") != nullptr; if (log_skin && m.skel_id) LogSkinVsJoint(m.skel_id, geom, palette, palette_count); }
                s_bone_scratch.assign(need, 0.0f);
                for (size_t b = 0; b < need / 16; ++b) {
                    if (palette && (int)b < palette_count) {
                        std::memcpy(&s_bone_scratch[b * 16], palette + b * 16, 16 * sizeof(float));
                    } else {
                        for (int d = 0; d < 4; ++d) s_bone_scratch[b * 16 + d * 5] = 1.0f;
                    }
                }
                GLShaders_UniformMatrix4(u.location, u.size, s_bone_scratch.data());
            }
            continue;
        }
        if (u.name == "u_Rotations") {
            if (u.type == GL_FLOAT && !m.rot_override.empty()) {
                std::vector<float> r((size_t)u.size, 0.0f);
                for (size_t k = 0; k < r.size() && k < m.rot_override.size(); ++k) r[k] = m.rot_override[k];
                GLShaders_Uniform1fv(u.location, u.size, r.data());
            }
            continue;
        }
        if (u.name == "u_ViewProjectionMatrix") {
            GLShaders_UniformMatrix4(u.location, 1, ctx.viewproj);
            continue;
        }
        if (u.name == "u_CameraPosition") {
            GLShaders_Uniform4f(u.location, ctx.cam_pos[0], ctx.cam_pos[1], ctx.cam_pos[2], 1.0f);
            continue;
        }
        if (u.size > 1) continue;
        float v[4] = { 0, 0, 0, 0 };
        int n = lookup_shader_value(L, m, prog.name, u.name.c_str(), v);
        if (n == 0) {
            n = default_shader_value(u.name, v);
            // Debug aid: TIMERUN_LOG_UNIFORMS=1 lists uniforms that no preset / material supplied.
            static const bool log_uniforms = Diag_Getenv("TIMERUN_LOG_UNIFORMS") != nullptr;
            if (log_uniforms) {
                static std::unordered_map<std::string, bool> seen;
                std::string key = prog.name + ":" + u.name;
                if (!seen[key]) { seen[key] = true; std::cout << "[UNIFORM-DEFAULT] " << key << (n ? "" : " (zero)") << std::endl; }
            }
        }
        if (n == 0) continue;
        {
            // TIMERUN_LOG_UNIFORMS=values: print the value of every uniform once per shader.
            static const char* mode = Diag_Getenv("TIMERUN_LOG_UNIFORMS");
            if (mode && std::string(mode) == "values") {
                static std::unordered_map<std::string, bool> seen_v;
                std::string key = prog.name + ":" + u.name;
                if (!seen_v[key]) { seen_v[key] = true; std::cout << "[UNIFORM] " << key << " = " << v[0] << ", " << v[1] << ", " << v[2] << ", " << v[3] << std::endl; }
            }
        }
        if (u.name == "u_ObjectAlpha" && n >= 1) {
            // Entity alpha (fades) multiplies the object alpha unless the game drives it itself.
            bool explicit_param = false;
            for (const auto& sp : m.shader_params) if (sp.name == "u_ObjectAlpha") explicit_param = true;
            if (!explicit_param) v[0] *= m.a;
        }
        switch (u.type) {
            case GL_FLOAT: GLShaders_Uniform1f(u.location, v[0]); break;
            case GL_FLOAT_VEC2: GLShaders_Uniform2f(u.location, v[0], v[1]); break;
            case GL_FLOAT_VEC3: GLShaders_Uniform3f(u.location, v[0], v[1], v[2]); break;
            case GL_FLOAT_VEC4: GLShaders_Uniform4f(u.location, v[0], v[1], v[2], n >= 4 ? v[3] : 1.0f); break;
            default: break;
        }
    }

    // Render state described by the material (.jsm).
    if (mat.has_blend) {
        glEnable(GL_BLEND);
        if (mat.blend_separate) GLShaders_BlendFuncSeparate(mat.blend_src, mat.blend_dst, mat.blend_src_a, mat.blend_dst_a);
        else glBlendFunc(mat.blend_src, mat.blend_dst);
    } else {
        glDisable(GL_BLEND);
    }
    glDepthMask((mat.depth_write_set && !mat.depth_write) ? GL_FALSE : GL_TRUE);
    if (mat.depth_func == "Always") glDisable(GL_DEPTH_TEST);

    if (tex != 0) {
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, mat.wrap_u ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, mat.wrap_v ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        // Mip filtering for the materials that ask for it (the game says nearest mip level for most; trilinear is used for all, since
        // the hard steps between levels are visible as bands on long grazing walls).
        if (mat.mip_filter) TextureManager_EnsureMipmaps(tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                        mat.mip_filter ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    }

    const GLsizei stride = (GLsizei)sizeof(PackedVertex);
    // The game's materials cull the faces turned away, unless the material file says "FaceCulling" false (twenty of them do): the
    // back faces of closed meshes never show, but those of the shop's light shafts and fog volumes added their light (the shop
    // was far too bright), and every fragment of a back face was drawn for nothing.  TIMERUN_NOCULL=1 draws both sides again.
    static const bool cull_disabled = Diag_Getenv("TIMERUN_NOCULL") != nullptr;
    const bool do_cull = mat.cull_back || (!cull_disabled && !mat.cull_off && m.material.rfind("ShadowVolume", 0) != 0);   // (the shadow volumes set their own face culling)
    if (do_cull) { glEnable(GL_CULL_FACE); glCullFace(GL_BACK); }
    for (unsigned slot = 0; slot < ATTR_COUNT; ++slot) GLShaders_EnableAttrib(slot, true);
    for (const auto& sub_const : geom.submeshes) {
        GeometrySubMesh& sub = const_cast<GeometrySubMesh&>(sub_const);
        if (sub.indices.empty() || sub.vertices.empty()) continue;
        ensure_submesh_buffers(sub);
        GLShaders_BindBuffer(GL_ARRAY_BUFFER, sub.vbo);
        GLShaders_BindBuffer(GL_ELEMENT_ARRAY_BUFFER, sub.ibo);
        GLShaders_VertexAttrib(ATTR_POSITION, 3, GL_FLOAT, false, stride, offsetof(PackedVertex, pos));
        GLShaders_VertexAttrib(ATTR_NORMAL, 4, GL_FLOAT, false, stride, offsetof(PackedVertex, normal));
        GLShaders_VertexAttrib(ATTR_TEXCOORD, 2, GL_FLOAT, false, stride, offsetof(PackedVertex, uv));
        GLShaders_VertexAttrib(ATTR_COLOR, 4, GL_FLOAT, false, stride, offsetof(PackedVertex, color));
        GLShaders_VertexAttrib(ATTR_BLENDWEIGHT, 4, GL_FLOAT, false, stride, offsetof(PackedVertex, blend_weights));
        GLShaders_VertexAttrib(ATTR_BLENDINDICES, 4, GL_FLOAT, false, stride, offsetof(PackedVertex, blend_indices));
        glDrawElements(GL_TRIANGLES, (GLsizei)sub.indices.size(), GL_UNSIGNED_INT, nullptr);
        gl_check("glDrawElements (mesh)");
    }
    if (do_cull) glDisable(GL_CULL_FACE);
    GLShaders_BindBuffer(GL_ARRAY_BUFFER, 0);
    GLShaders_BindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    for (unsigned slot = 0; slot < ATTR_COUNT; ++slot) GLShaders_EnableAttrib(slot, false);
    GLShaders_Use(0);

    if (tex != 0) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
}
