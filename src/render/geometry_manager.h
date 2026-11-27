#pragma once
#include <string>
#include <vector>
#include <cstdint>

struct GeometryVertex {
    float x, y, z;
    float nx, ny, nz;
    float u, v;
    // Extra attributes consumed by the original GLSL shaders (see gl_shaders.h).
    float grey = 1.0f;                       // a_Normal.w: baked greyscale occlusion
    float color[4] = { 1, 1, 1, 1 };         // a_Color (VRGB vertex colours)
    float blend_indices[4] = { 0, 0, 0, 0 }; // a_BlendIndices (bone ids)
    float blend_weights[4] = { 1, 0, 0, 0 }; // a_BlendWeight
};

struct GeometrySubMesh {
    std::vector<GeometryVertex> vertices;
    std::vector<uint32_t> indices;
    uint32_t display_list = 0;
    // Lazily created by the renderer for the GLSL path.
    uint32_t vbo = 0;
    uint32_t ibo = 0;
    bool has_color = false;
    bool has_blend_indices = false;
    bool has_blend_weights = false;
};

struct GeometryData {
    std::string name;
    std::vector<GeometrySubMesh> submeshes;
    // Text meshes only: layout space of the generated vertices.
    //   0 = not a text mesh, 1 = normalized ([-0.5,0.5] box, scaled by GetTextSize),
    //   2 = pixel units (world-space texts that rely on the entity Scale directly).
    int text_mode = 0;
    // Geometry the game rebuilds while it plays (GeometryManager_SetDynamic): its extent is not worked out once.
    bool dynamic = false;
};

void GeometryManager_Init();
void GeometryManager_Shutdown();
const GeometryData* GeometryManager_Get(const std::string& mesh_name);
void GeometryManager_Register(const std::string& mesh_name, GeometryData gd);
// Geometry that the game rebuilds while it plays (the sword trails): one submesh whose vertices (x y z, u v) and
// 0-based indices are replaced in place; the buffers made from the old contents are freed.
void GeometryManager_SetDynamic(const std::string& mesh_name, const std::vector<float>& xyz, const std::vector<float>& uv,
                                const std::vector<uint32_t>& indices);
std::string MaterialManager_GetTexture(const std::string& mat_name);

// Parsed subset of a .jsm shader material (see Media/**/GEOMETRIES/MATERIAL).
// Raw GL enum values are stored so this header does not depend on GL.
struct MaterialInfo {
    std::string shader;                 // "ShaderName"
    std::string texture;                // diffuse texture (extension stripped)
    bool has_blend = false;             // "Blending" present
    unsigned blend_src = 0x0302;        // GL_SRC_ALPHA
    unsigned blend_dst = 0x0303;        // GL_ONE_MINUS_SRC_ALPHA
    unsigned blend_src_a = 0x0302;      // alpha channel factors (Blending entries 5 and 6)
    unsigned blend_dst_a = 0x0303;
    bool blend_separate = false;
    bool has_pass2 = false;             // multi-pass material: second pass drawn over the first
    unsigned pass2_src = 0x0302;
    unsigned pass2_dst = 0x0303;
    bool depth_write_set = false;       // "DepthWrite" present
    bool depth_write = true;
    std::string depth_func;             // "DepthFunc" ("Always", "LessOrEqual", ...), empty if absent
    bool cull_off = false;              // "FaceCulling" false
    bool cull_back = false;             // "FaceCulling" with a second flag set: the faces turned away are not drawn (the shield bubble: only its near side)
    bool wrap_u = false;                // DiffuseTexture AddressU == "Wrap"
    bool wrap_v = false;                // DiffuseTexture AddressV == "Wrap"
    int mip_filter = 0;                 // DiffuseTexture Filter: 0 none, 1 "...MipPoint" (nearest mip), 2 "...MipLinear"
    bool has_pivot = false;             // "u_Pivot"
    float pivot[2] = { 0.0f, 0.0f };
    bool has_anim_layout = false;       // "u_AnimationLayout" (columns, rows, total, variants)
    float anim_layout[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
};
// Returns nullptr when the material has no .jsm description.
const MaterialInfo* MaterialManager_Get(const std::string& mat_name);
