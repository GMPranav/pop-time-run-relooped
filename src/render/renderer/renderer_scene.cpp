// Part of renderer.cpp, split off it (shares what it needs through renderer_internal.h and renderer_types.h).
// Renderer_RenderScene: one pass over every camera of the scene.  Per frame: GatherCameras and GatherMeshes read the entities from Lua (a mesh is read by ReadMesh in
// steps: colours, transform, scissor, skeleton, geometry, texture, flags, identity), SortMeshesForDrawing
// orders the meshes, then every camera is drawn by RenderCamera, in four stages that share a CameraPass (and, across cameras, a SceneFrame):
//   BeginCameraPass   screen-fit anchoring of the layer, the sky fade, the clears, the projection and view matrices
//   PrepareLayer      what the layer's meshes need before they are drawn (HUD anchors, the side menu's parts, the top bar's shadow)
//   DrawLayerMeshes   the meshes in their groups (DrawMesh draws one), the particles between them, the shadow volumes
//   DrawDebugMarkers  the weapon markers and the per-camera diagnostics
// FinishFrame ends the frame (black bars of a wide window, the black cover).

#include <set>
#include "diagnostics.h"
#include "skeletal.h"
#include "texture_manager.h"
#include "particles.h"
#include "postfx.h"
#include <iostream>
#include <unordered_set>
#include "config.h"
#include <map>
#include "renderer_internal.h"

// 1. Fetch the cameras of the scene (__ActiveCameras): the live ones, sorted by priority.  False: the scene has no camera table (nothing to draw).
static bool GatherCameras(lua_State* L, std::vector<CamRenderInfo>& cameras, bool do_diag) {
    lua_getglobal(L, "__ActiveCameras");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        return false;
    }

    int num_cams = (int)lua_objlen(L, -1);
    for (int i = 1; i <= num_cams; ++i) {
        lua_rawgeti(L, -1, i);
        if (lua_istable(L, -1)) {
            lua_getfield(L, -1, "IsDestroyed");
            bool destroyed = lua_toboolean(L, -1);
            lua_pop(L, 1);
            if (destroyed) {
                lua_pop(L, 1);
                continue;
            }

            lua_get_prop(L, -1, "CameraEnabled");
            bool enabled = lua_isboolean(L, -1) ? lua_toboolean(L, -1) : true;
            lua_pop(L, 1);
            if (!enabled) {
                lua_pop(L, 1);
                continue;
            }

            lua_get_prop(L, -1, "VisibilityFlag");
            std::string cflag = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "";
            lua_pop(L, 1);

            if (do_diag) {
                std::cout << "  [CAM EVAL " << i << "/" << num_cams << "] flag=" << cflag 
                          << " enabled=" << enabled << " destroyed=" << destroyed << std::endl;
            }

            CamRenderInfo ci;
                ci.priority = 0.0f;
                ci.ortho_w = 2.0f;
                ci.ortho_h = 3.55f;
                ci.flag = cflag;
                ci.proj = "Perspective";
                ci.auto_clear_depth = true;
                ci.auto_clear_color = false;

                lua_get_prop(L, -1, "AutoClearDepth");
                if (lua_isboolean(L, -1)) ci.auto_clear_depth = (lua_toboolean(L, -1) != 0);
                lua_pop(L, 1);

                lua_get_prop(L, -1, "AutoClearColor");
                if (lua_isboolean(L, -1)) ci.auto_clear_color = (lua_toboolean(L, -1) != 0);
                lua_pop(L, 1);

                lua_get_prop(L, -1, "RenderingPriority");
                if (lua_isnumber(L, -1)) ci.priority = (float)lua_tonumber(L, -1);
                lua_pop(L, 1);

                lua_get_prop(L, -1, "VisibilityFlag");
                if (lua_type(L, -1) == LUA_TSTRING) ci.flag = lua_tostring(L, -1);
                lua_pop(L, 1);

                lua_get_prop(L, -1, "CameraProjectionType");
                if (lua_type(L, -1) == LUA_TSTRING) {
                    std::string pstr = lua_tostring(L, -1);
                    if (!pstr.empty()) ci.proj = pstr;
                }
                lua_pop(L, 1);

                lua_get_prop(L, -1, "FovY");
                if (lua_isnumber(L, -1)) ci.fov_y = (float)lua_tonumber(L, -1);
                lua_pop(L, 1);

                lua_get_prop(L, -1, "NearClipDistance");
                if (lua_isnumber(L, -1)) ci.near_clip = (float)lua_tonumber(L, -1);
                lua_pop(L, 1);

                lua_get_prop(L, -1, "FarClipDistance");
                if (lua_isnumber(L, -1)) ci.far_clip = (float)lua_tonumber(L, -1);
                lua_pop(L, 1);

                lua_getfield(L, -1, "Position");
                if (lua_istable(L, -1)) {
                    read_field_number(L, "x", ci.px);
                    read_field_number(L, "y", ci.py);
                    read_field_number(L, "z", ci.pz);
                }
                lua_pop(L, 1);

                lua_getfield(L, -1, "Orientation");
                if (lua_istable(L, -1)) {
                    read_field_number(L, "x", ci.qx);
                    read_field_number(L, "y", ci.qy);
                    read_field_number(L, "z", ci.qz);
                    read_field_number(L, "w", ci.qw);
                }
                lua_pop(L, 1);

                lua_get_prop(L, -1, "CameraOrthoWindowSize");
                if (lua_istable(L, -1)) {
                    lua_getfield(L, -1, "x");
                    if (lua_isnumber(L, -1)) ci.ortho_w = (float)lua_tonumber(L, -1);
                    lua_pop(L, 1);
                    lua_getfield(L, -1, "y");
                    if (lua_isnumber(L, -1)) ci.ortho_h = (float)lua_tonumber(L, -1);
                    lua_pop(L, 1);
                }
                lua_pop(L, 1);

                cameras.push_back(ci);
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);

    std::sort(cameras.begin(), cameras.end(), [](const CamRenderInfo& a, const CamRenderInfo& b) {
        return a.priority < b.priority;
    });
    return true;
}

// 2. Fetch the meshes of the scene (__ActiveMeshes): the visible ones with everything the draw needs, read from their Lua entities.  False: no mesh table.
// The entity is on top of the stack for all the Read* steps; each leaves the stack as it found it.
// The colour and the ambient colour.
static void ReadColors(lua_State* L, MeshRenderInfo& mi) {
    lua_get_prop(L, -1, "Color");
    if (lua_istable(L, -1)) {
        read_field_number(L, "r", mi.r);
        read_field_number(L, "g", mi.g);
        read_field_number(L, "b", mi.b);
        read_field_number(L, "a", mi.a);
    }
    lua_pop(L, 1);

    lua_get_prop(L, -1, "AmbientColor");
    read_color_at(L, -1, mi.amb);
    lua_pop(L, 1);

}

// Position, scale, orientation (and the render transform a script sets through TransformMatrix).
static void ReadTransform(lua_State* L, MeshRenderInfo& mi) {
    lua_get_prop(L, -1, "Position");
    if (lua_istable(L, -1)) {
        read_field_number(L, "x", mi.px);
        read_field_number(L, "y", mi.py);
        read_field_number(L, "z", mi.pz);
    }
    lua_pop(L, 1);

    lua_get_prop(L, -1, "Scale");
    if (lua_istable(L, -1)) {
        read_field_number(L, "x", mi.sx);
        read_field_number(L, "y", mi.sy);
        read_field_number(L, "z", mi.sz);
    }
    lua_pop(L, 1);

    lua_get_prop(L, -1, "Orientation");
    if (lua_istable(L, -1)) {
        read_field_number(L, "x", mi.qx);
        read_field_number(L, "y", mi.qy);
        read_field_number(L, "z", mi.qz);
        read_field_number(L, "w", mi.qw);
    }
    lua_pop(L, 1);

    // Render transform set through TransformMatrix (quaternion x,y,z,w then scale x,y,z): see
    // SET_TransformMatrix in lua_host.cpp.
    lua_pushstring(L, "_tmRender");
    lua_rawget(L, -2);
    if (lua_istable(L, -1)) {
        float v[7];
        bool ok = true;
        for (int k = 0; k < 7; ++k) {
            lua_rawgeti(L, -1, k + 1);
            if (lua_isnumber(L, -1)) v[k] = (float)lua_tonumber(L, -1); else ok = false;
            lua_pop(L, 1);
        }
        if (ok) { mi.qx = v[0]; mi.qy = v[1]; mi.qz = v[2]; mi.qw = v[3]; mi.sx = v[4]; mi.sy = v[5]; mi.sz = v[6]; }
    }
    lua_pop(L, 1);

}

// The scissor box of a scrolled list.
static void ReadScissor(lua_State* L, MeshRenderInfo& mi) {
    lua_get_prop(L, -1, "Scissor");
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, "Position");
        if (lua_istable(L, -1)) {
            read_field_number(L, "x", mi.scissor_x);
            read_field_number(L, "y", mi.scissor_y);
        }
        lua_pop(L, 1);
        lua_getfield(L, -1, "Scale");
        if (lua_istable(L, -1)) {
            read_field_number(L, "x", mi.scissor_half_w);
            read_field_number(L, "y", mi.scissor_half_h);
            mi.has_scissor = mi.scissor_half_w > 0.0f && mi.scissor_half_h > 0.0f;
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);

}

// The skeleton of a character (its id and the bone matrices a script hands over).  False: the character has no pose yet, skip it this frame.
static bool ReadSkeleton(lua_State* L, MeshRenderInfo& mi) {
    lua_getfield_raw(L, -1, "__EdgeInst");
    if (lua_isnumber(L, -1)) mi.skel_id = (int)lua_tonumber(L, -1);
    lua_pop(L, 1);
    if (!mi.skel_id) {
        // a mesh that copies another entity's u_BoneMatrices (the Prince's shadow volume) follows its skeleton
        lua_pushstring(L, "__BoneSource");
        lua_rawget(L, -2);
        if (lua_istable(L, -1)) {
            lua_getfield_raw(L, -1, "__EdgeInst");
            if (lua_isnumber(L, -1)) mi.skel_id = (int)lua_tonumber(L, -1);
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
    }
    if (mi.skel_id && Skeletal_IsAwaitingFirstPose(mi.skel_id)) {
        return false;   // (new character not animated yet: it would show for a frame in its T-pose)
    }

    lua_getfield_raw(L, -1, "_shaderParams");
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, "u_BoneMatrices");
        if (lua_istable(L, -1)) {
            const int n = std::min((int)lua_objlen(L, -1), 64);
            mi.bone_override.assign((size_t)n * 16, 0.0f);
            for (int k = 0; k < n; ++k) {
                lua_rawgeti(L, -1, k + 1);
                if (lua_istable(L, -1)) {
                    lua_getfield(L, -1, "_m");
                    if (lua_istable(L, -1)) {
                        for (int e = 0; e < 16; ++e) {
                            lua_rawgeti(L, -1, e + 1);
                            // Spark2 matrices are row-major; GL wants column-major.
                            if (lua_isnumber(L, -1)) mi.bone_override[(size_t)k * 16 + (e % 4) * 4 + (e / 4)] = (float)lua_tonumber(L, -1);
                            lua_pop(L, 1);
                        }
                    }
                    lua_pop(L, 1);
                }
                lua_pop(L, 1);
            }
            // The game's matrices are clip-space ones of its own 640:1136 projection: on another window shape (fit mode) the
            // projection keeps the width (taller) or the height (wider), the matrices are corrected the same way
            if (g_render.screen_fit && g_render.window_w > 0 && g_render.window_h > 0) {
                const float asp = (float)g_render.window_w / (float)g_render.window_h;
                const float cx = asp > kGameAspect ? kGameAspect / asp : 1.0f, cy = asp < kGameAspect ? asp / kGameAspect : 1.0f;
                if (cx != 1.0f || cy != 1.0f)
                    for (int k = 0; k < n; ++k)
                        for (int col = 0; col < 4; ++col) { mi.bone_override[(size_t)k * 16 + col * 4 + 0] *= cx; mi.bone_override[(size_t)k * 16 + col * 4 + 1] *= cy; }
            }
        }
        lua_pop(L, 1);
        lua_getfield(L, -1, "u_Rotations");
        if (lua_istable(L, -1)) {
            const int n = std::min((int)lua_objlen(L, -1), 64);
            mi.rot_override.assign((size_t)n, 0.0f);
            for (int k = 0; k < n; ++k) {
                lua_rawgeti(L, -1, k + 1);
                if (lua_isnumber(L, -1)) mi.rot_override[k] = (float)lua_tonumber(L, -1);
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);

    return true;
}

// The mesh name, and the batched quads of a batched geometry.
static void ReadGeometry(lua_State* L, MeshRenderInfo& mi) {
    // Mesh name
    lua_get_prop(L, -1, "Mesh");
    if (lua_type(L, -1) == LUA_TSTRING) mi.mesh_name = lua_tostring(L, -1);
    lua_pop(L, 1);


    // Check batched geometries (__Geometries)
    if (!mi.mesh_name.empty()) {
        lua_getglobal(L, "__Geometries");
        if (lua_istable(L, -1)) {
            lua_getfield(L, -1, mi.mesh_name.c_str());
            if (lua_istable(L, -1)) {
                int sub_count = (int)lua_objlen(L, -1);
                for (int s = 1; s <= sub_count; ++s) {
                    lua_rawgeti(L, -1, s);
                    if (lua_istable(L, -1)) {
                        SubQuadInfo sq;
                        lua_getfield(L, -1, "Transform");
                        read_matrix(L, -1, sq.transform);
                        lua_pop(L, 1);

                        lua_getfield(L, -1, "Transforms");
                        if (lua_istable(L, -1)) {
                            lua_getfield(L, -1, "UVs0");
                            if (read_matrix(L, -1, sq.uv_transform)) {
                                sq.has_uv_transform = true;
                            }
                            lua_pop(L, 1);
                        }
                        lua_pop(L, 1);

                        mi.batched_quads.push_back(sq);
                    }
                    lua_pop(L, 1);
                }
            }
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
    }

}

// The texture: the TextureResource, the atlas, the sub mesh, the Texture property, then the material the mesh or its geometry names.
static void ReadTexture(lua_State* L, MeshRenderInfo& mi) {
    // Texture / Atlas
    // 1. TextureResource
    lua_get_prop(L, -1, "TextureResource");
    if (lua_type(L, -1) == LUA_TSTRING) {
        std::string s = lua_tostring(L, -1);
        if (s != "0") mi.texture = s;
    }
    lua_pop(L, 1);

    // 2. AtlasName
    if (mi.texture.empty()) {
        lua_get_prop(L, -1, "AtlasName");
        if (lua_type(L, -1) == LUA_TSTRING) {
            std::string s = lua_tostring(L, -1);
            if (s != "0") mi.texture = s;
        }
        lua_pop(L, 1);
    }

    // 3. SubMesh texture
    if (mi.texture.empty()) {
        lua_getfield_raw(L, -1, "_subMeshTextures");
        if (lua_istable(L, -1)) {
            lua_rawgeti(L, -1, 1);
            if (lua_type(L, -1) == LUA_TSTRING) {
                std::string s = lua_tostring(L, -1);
                if (s != "0") mi.texture = s;
            }
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
    }

    // 4. Texture property
    if (mi.texture.empty()) {
        lua_get_prop(L, -1, "Texture");
        if (lua_type(L, -1) == LUA_TSTRING) {
            std::string s = lua_tostring(L, -1);
            if (s != "0") mi.texture = s;
        }
        lua_pop(L, 1);
    }

    // 5. Material resolution via _subMeshMatNames or GeometryToMaterial
    if (mi.texture.empty() && !mi.mesh_name.empty()) {
        std::string matName = "";
        lua_getfield_raw(L, -1, "_subMeshMatNames");
        if (lua_istable(L, -1)) {
            lua_rawgeti(L, -1, 1);
            if (lua_type(L, -1) == LUA_TSTRING) matName = lua_tostring(L, -1);
            lua_pop(L, 1);
        }
        lua_pop(L, 1);

        if (matName.empty()) {
            lua_getglobal(L, "GeometryToMaterial");
            if (lua_istable(L, -1)) {
                lua_getfield(L, -1, mi.mesh_name.c_str());
                if (lua_istable(L, -1)) {
                    lua_rawgeti(L, -1, 1);
                    if (lua_istable(L, -1)) {
                        lua_getfield(L, -1, "MaterialName");
                        if (lua_type(L, -1) == LUA_TSTRING) matName = lua_tostring(L, -1);
                        lua_pop(L, 1);
                    }
                    lua_pop(L, 1);
                }
                lua_pop(L, 1);
            }
            lua_pop(L, 1);
        }

        if (!matName.empty()) {
            mi.texture = MaterialManager_GetTexture(matName);
        }
    }

    // Material tables ({ShaderName=..., u_Diffuse="tex"}) assigned directly to an entity (video screen)
    {
        lua_getfield_raw(L, -1, "_Material");
        if (lua_istable(L, -1)) {
            lua_rawgeti(L, -1, 1);
            if (lua_istable(L, -1)) {
                lua_getfield(L, -1, "u_Diffuse");
                if (lua_type(L, -1) == LUA_TSTRING) mi.texture = lua_tostring(L, -1);
                lua_pop(L, 1);
            }
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
    }

}

// The texture transform, the visibility flags, the Z order, the font or material information.
static void ReadRenderFlags(lua_State* L, MeshRenderInfo& mi) {
    // TextureTransform (for Atlas sub-sprites)
    lua_get_prop(L, -1, "TextureTransform");
    if (read_matrix(L, -1, mi.tex_transform)) {
        mi.has_tex_transform = true;
    }
    lua_pop(L, 1);

    // VisibilityFlags
    lua_get_prop(L, -1, "VisibilityFlags");
    if (lua_istable(L, -1)) {
        int nflags = (int)lua_objlen(L, -1);
        if (nflags == 0) mi.hidden_empty_flags = true;
        for (int f = 1; f <= nflags; ++f) {
            lua_rawgeti(L, -1, f);
            if (lua_istable(L, -1)) {
                lua_rawgeti(L, -1, 1);
                if (lua_type(L, -1) == LUA_TSTRING) mi.vis_flags.push_back(lua_tostring(L, -1));
                lua_pop(L, 1);
                lua_rawgeti(L, -1, 2);
                if (lua_type(L, -1) == LUA_TSTRING) {
                    mi.vis_flags.push_back(lua_tostring(L, -1));
                    if (std::string(lua_tostring(L, -1)) == "Overlay") mi.overlay = true;
                    if (std::string(lua_tostring(L, -1)) == "Transparent") mi.transparent_group = true;
                }
                lua_pop(L, 1);
            } else if (lua_type(L, -1) == LUA_TSTRING) {
                mi.vis_flags.push_back(lua_tostring(L, -1));
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);

    lua_get_prop(L, -1, "ZOrder");
    if (lua_isnumber(L, -1)) mi.z_order = (float)lua_tonumber(L, -1);
    lua_pop(L, 1);

    if (mi.mesh_name.rfind("font_mesh_", 0) == 0) {
        mi.is_font = true;
        read_font_style(L, mi);
        // World texts of the game scene are drawn after the opaque world, or the
        // floor sections that follow them in the depth-sorted list paint over them.
        for (const auto& f : mi.vis_flags) if (f == "DefaultScene") mi.overlay = true;
        for (const auto& f : mi.vis_flags) if (f == "FortuneCardScene" || f == "FortuneCardScene1") mi.fortune_text = true;
    } else if (!mi.mesh_name.empty()) {
        read_material_info(L, mi);
    }

}

// The id, the class, the parent (and the visibility flags a mesh inherits from it).
static void ReadIdentity(lua_State* L, MeshRenderInfo& mi) {
    lua_get_prop(L, -1, "Id");
    if (lua_type(L, -1) == LUA_TSTRING) mi.entity_id = lua_tostring(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, -1, "ClassName");
    if (lua_type(L, -1) == LUA_TSTRING) mi.class_name = lua_tostring(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, -1, "Parent");
    if (lua_istable(L, -1)) {
        lua_get_prop(L, -1, "Id");
        if (lua_type(L, -1) == LUA_TSTRING) mi.parent_id = lua_tostring(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, -1, "ClassName");
        if (lua_type(L, -1) == LUA_TSTRING) mi.parent_class = lua_tostring(L, -1);
        lua_pop(L, 1);

        // If this mesh only has default vis_flags, inherit from Parent if parent has specific flags
        if (mi.vis_flags.empty() || (mi.vis_flags.size() == 1 && mi.vis_flags[0] == "DefaultScene")) {
            lua_get_prop(L, -1, "VisibilityFlags");
            if (lua_istable(L, -1)) {
                std::vector<std::string> parent_flags;
                int pn = (int)lua_objlen(L, -1);
                for (int pf = 1; pf <= pn; ++pf) {
                    lua_rawgeti(L, -1, pf);
                    if (lua_type(L, -1) == LUA_TSTRING) {
                        parent_flags.push_back(lua_tostring(L, -1));
                    } else if (lua_istable(L, -1)) {
                        lua_rawgeti(L, -1, 1);
                        if (lua_type(L, -1) == LUA_TSTRING) parent_flags.push_back(lua_tostring(L, -1));
                        lua_pop(L, 1);
                    }
                    lua_pop(L, 1);
                }
                if (!parent_flags.empty() && !(parent_flags.size() == 1 && parent_flags[0] == "DefaultScene")) {
                    mi.vis_flags = std::move(parent_flags);
                }
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);

}

// Everything the draw needs of one mesh entity (on top of the stack).  False: the mesh is not drawn (fully transparent, a character without a pose, hidden by empty flags).
static bool ReadMesh(lua_State* L, MeshRenderInfo& mi) {
    ReadColors(L, mi);
    // Skip fully transparent elements
    if (mi.a <= 0.001f) return false;
    ReadTransform(L, mi);
    ReadScissor(L, mi);
    if (!ReadSkeleton(L, mi)) return false;
    ReadGeometry(L, mi);
    ReadTexture(L, mi);
    ReadRenderFlags(L, mi);
    ReadIdentity(L, mi);
    return !mi.hidden_empty_flags;
}


static bool GatherMeshes(lua_State* L, std::vector<MeshRenderInfo>& meshes) {
    lua_getglobal(L, "__ActiveMeshes");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        return false;
    }

    int num_meshes = (int)lua_objlen(L, -1);
    for (int i = 1; i <= num_meshes; ++i) {
        lua_rawgeti(L, -1, i);
        if (lua_istable(L, -1)) {
            // Raw reads: a live entity has neither field set as a hidden / destroyed one does, and going through
            // the class system for a missing key was the dominant per-mesh cost of the gather.
            lua_pushstring(L, "IsDestroyed");
            lua_rawget(L, -2);
            bool destroyed = lua_toboolean(L, -1);
            lua_pop(L, 1);
            if (destroyed) {
                lua_pop(L, 1);
                continue;
            }
            lua_pushstring(L, "_Visible");
            lua_rawget(L, -2);
            bool hidden = lua_isboolean(L, -1) && !lua_toboolean(L, -1);
            lua_pop(L, 1);
            if (hidden) {
                lua_pop(L, 1);
                continue;
            }

            lua_get_prop(L, -1, "Visible");
            bool vis = lua_isboolean(L, -1) ? lua_toboolean(L, -1) : true;
            lua_pop(L, 1);

            if (vis) {
                MeshRenderInfo mi;
                if (ReadMesh(L, mi)) meshes.push_back(std::move(mi));
            }
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    return true;
}

// 3. The draw order of the meshes (the order of the vector after this is the order they are drawn in).
static void SortMeshesForDrawing(std::vector<MeshRenderInfo>& meshes) {
    // Sort meshes by py (depth) or z_order: higher depth is drawn first, lower depth on top
    std::vector<int> order(meshes.size());
    for (size_t oi = 0; oi < order.size(); ++oi) order[oi] = (int)oi;
    std::sort(order.begin(), order.end(), [&meshes](int ia, int ib) {
        const MeshRenderInfo& a = meshes[ia];
        const MeshRenderInfo& b = meshes[ib];
        // The quest map vortex is the backdrop (depth func Always) of its own layer: it goes under the
        // sprites and texts, which would otherwise be tinted by it.  The home screen vortex shares
        // the scene with the city meshes and is painted over them (see the glsl_blended pass below).
        if (a.vortex_backdrop != b.vortex_backdrop) return a.vortex_backdrop;
        // The texts of the fortune cards sit just in front of the card faces: the card (a blended game shader, drawn late)
        // would paint over them, so they come last.
        if (a.fortune_text != b.fortune_text) return !a.fortune_text;
        if (a.glsl_blended != b.glsl_blended) return !a.glsl_blended;
        if (a.transparent_group != b.transparent_group) return !a.transparent_group;
        // The vortex parts blend against the destination alpha, so their relative order (ZOrder, set by
        // the vortex script) matters; as a group they stay behind the models like their depth says.
        const float ay = a.vortex_part ? 1.0e6f : a.py, by = b.vortex_part ? 1.0e6f : b.py;
        if (ay != by) return ay > by;
        if (a.z_order != b.z_order) return a.z_order < b.z_order;
        return ia < ib;   // (parts at the same depth stay in the order they were made: std::sort alone leaves them in an order that differs between platforms, and a panel's background landed over its rows)
    });
    {   // the meshes are big: sort indices (same comparisons, same result), move each mesh once
        std::vector<MeshRenderInfo> sorted;
        sorted.reserve(meshes.size());
        for (int oi : order) sorted.push_back(std::move(meshes[oi]));
        meshes.swap(sorted);
    }
}

// The end of the frame: black bars at the sides of a window wider than 16:9, and the black cover of a page hop.
static void FinishFrame() {
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_SCISSOR_TEST);
    if (g_render.area_x > 0) {   // a window wider than 16:9: the bars at the sides are black (whatever a camera cleared there)
        GLfloat cc[4]; glGetFloatv(GL_COLOR_CLEAR_VALUE, cc);
        glViewport(0, 0, g_render.real_w, g_render.real_h);
        glEnable(GL_SCISSOR_TEST);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glScissor(0, 0, g_render.area_x, g_render.real_h);
        glClear(GL_COLOR_BUFFER_BIT);
        glScissor(g_render.area_x + g_render.window_w, 0, g_render.real_w - g_render.area_x - g_render.window_w, g_render.real_h);
        glClear(GL_COLOR_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
        glClearColor(cc[0], cc[1], cc[2], cc[3]);
    }
    if (g_render.black_cover) {   // (a page hop the player should not see: the frame is black)
        GLfloat cc[4]; glGetFloatv(GL_COLOR_CLEAR_VALUE, cc);
        glViewport(0, 0, g_render.real_w, g_render.real_h);
        glDisable(GL_SCISSOR_TEST);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glClearColor(cc[0], cc[1], cc[2], cc[3]);
    }
}


// What the cameras of one frame share (the references are the locals of Renderer_RenderScene).
struct SceneFrame {
    lua_State* L;
    std::vector<CamRenderInfo>& cameras;
    std::vector<MeshRenderInfo>& meshes;
    bool do_diag;
    RenderVec4& quest_bend;
    RenderVec4& quest_twist;
    float& quest_bend_pivot;
    bool has_quest_bend;
    bool& postfx_on;
    bool& postfx_resolved;
    bool& sky_fade_done;
    bool& sky_sides_done;
    size_t last_persp;
};

struct PopupHull { bool on = false; float x0 = 0, x1 = 0, z0 = 0, z1 = 0; };
struct SideRect { float x, z, sx, sz; };
struct SmallIcon { float x, z; };

// What the stages of one camera pass (BeginCameraPass, PrepareLayer, DrawLayerMeshes, DrawDebugMarkers) share.
struct CameraPass {
    CameraPass(const CamRenderInfo& camera, size_t index) : cam(camera), c_idx(index) {}
    const CamRenderInfo& cam;
    size_t c_idx;
    bool is_perspective = false;
    float cull_view[16] = {};
    bool cull_view_ok = false;
    bool mid_pin = false;                 // the side menu layer: anchored to the left edge of the area
    bool popup_page = false;              // the page layer while a popup is anchored to the bottom
    std::string cam_scene;
    int cam_mesh_count = 0;
    std::vector<std::array<float, 4>> side_particle_rects;   // (the side menu's parts, for the click effects placed on them)
    bool has_late = false;                // meshes drawn after the post effects are resolved (the player's face marker on the quest map)
    std::vector<const MeshRenderInfo*> shadow_list;
    std::unordered_map<std::string, float> hud_anchor;       // the parts of a HUD widget keep together
    std::unordered_map<std::string, float> hud_anchor_x;
    PopupHull popup_hull;
    std::unordered_set<std::string> side_ids;                // the side menu's parts
    std::vector<SideRect> side_rects;
    std::vector<SmallIcon> hud_icons;     // small sprites: a text right below one of them (its label) moves with it
};

static void DrawParticlePhase(SceneFrame& f, CameraPass& p, int particle_phase);
static bool IsDimMesh(SceneFrame& f, CameraPass& p, const MeshRenderInfo& mm);
static bool IsDimQuad(SceneFrame& f, CameraPass& p, const MeshRenderInfo& mm);
static bool InSide(SceneFrame& f, CameraPass& p, const MeshRenderInfo& mm);

// The particles of the camera layer for one phase of its draw (0: under the opaque models, 1 / 2: after the opaque / transparent group).
static void DrawParticlePhase(SceneFrame& f, CameraPass& p, int particle_phase) {
    lua_State* L = f.L;
    auto& cameras = f.cameras; auto& meshes = f.meshes;
    const bool do_diag = f.do_diag;
    RenderVec4& quest_bend = f.quest_bend; RenderVec4& quest_twist = f.quest_twist; float& quest_bend_pivot = f.quest_bend_pivot;
    const bool has_quest_bend = f.has_quest_bend;
    bool& postfx_on = f.postfx_on; bool& postfx_resolved = f.postfx_resolved; bool& sky_fade_done = f.sky_fade_done; bool& sky_sides_done = f.sky_sides_done;
    const size_t last_persp = f.last_persp;
    const CamRenderInfo& cam = p.cam; const size_t c_idx = p.c_idx;
    bool& is_perspective = p.is_perspective;
    float (&cull_view)[16] = p.cull_view; bool& cull_view_ok = p.cull_view_ok;
    bool& mid_pin = p.mid_pin; bool& popup_page = p.popup_page;
    std::string& cam_scene = p.cam_scene; int& cam_mesh_count = p.cam_mesh_count;
    auto& side_particle_rects = p.side_particle_rects;
    bool& has_late = p.has_late; auto& shadow_list = p.shadow_list;
    auto& hud_anchor = p.hud_anchor; auto& hud_anchor_x = p.hud_anchor_x;
    PopupHull& popup_hull = p.popup_hull;
    auto& side_ids = p.side_ids; auto& side_rects = p.side_rects; auto& hud_icons = p.hud_icons;
    auto draw_particles = [&](int particle_phase) { DrawParticlePhase(f, p, particle_phase); };
    auto is_dim_mesh = [&](const MeshRenderInfo& mm) -> bool { return IsDimMesh(f, p, mm); };
    auto is_dim_quad = [&](const MeshRenderInfo& mm) -> bool { return IsDimQuad(f, p, mm); };
    auto in_side = [&](const MeshRenderInfo& mm) -> bool { return InSide(f, p, mm); };
    ParticleCamera pc;
    if (mid_pin && !side_particle_rects.empty()) { pc.side_dx = HudExtraX() * cam.ortho_w * 0.5f; pc.side_rects = side_particle_rects; }
    pc.perspective = is_perspective;
    pc.px = cam.px; pc.py = cam.py; pc.pz = cam.pz;
    pc.qx = cam.qx; pc.qy = cam.qy; pc.qz = cam.qz; pc.qw = cam.qw;
    pc.scene = cam_scene;
    if (g_render.screen_fit && !is_perspective && IsFullWindowLayer(cam.flag.c_str())) { pc.box_on = true; GameBox(pc.box[0], pc.box[1], pc.box[2], pc.box[3]); }
    if (g_render.screen_fit && !is_perspective && Renderer_IsHudLayer(cam.flag.c_str())) { pc.hud_half_h = cam.ortho_h * 0.5f; pc.hud_half_w = cam.ortho_w * 0.5f; pc.run_hud = !CentreBottom(cam.flag.c_str()); }
    if (popup_page) pc.dz = -HudExtra() * cam.ortho_h * 0.5f;
    pc.phase = particle_phase;
    if (g_render.screen_fit && ((is_perspective && cam_scene == "FortuneCardScene") || cam.flag == "CommonMiddleLayer")) { float ew, eh; WindowOverBox(ew, eh); pc.vortex_scale = std::pow(std::max(ew, eh), cam.flag == "CommonMiddleLayer" ? 1.0f : 0.75f); }
    { auto h = g_render.popup_hulls.find(cam.flag); if (h != g_render.popup_hulls.end()) { pc.hull_on = true; pc.hull[0] = h->second.x0; pc.hull[1] = h->second.x1; pc.hull[2] = h->second.z0; pc.hull[3] = h->second.z1; } }
    if (g_render.screen_fit && is_perspective && cam.flag.find("Shop") != std::string::npos) {   // (the clips of the shop's mist and glow are made for the box's width, not the window's)
        int bx, by, bw, bh; GameBox(bx, by, bw, bh);
        // the box as the popup sits on the screen: at the bottom edge when the popup is anchored there (a taller window), centred otherwise
        const int box_y = (g_render.popup_layer_bottom || g_render.popup_page_bottom || HudExtra() > 0.0f) ? g_render.area_y : by;
        pc.box_on = true; pc.clip_to_box = bw < g_render.window_w || bh < g_render.window_h; pc.box[0] = bx; pc.box[1] = box_y; pc.box[2] = bw; pc.box[3] = bh;
    }
    const bool qb = (cam.flag == "QuestMapLayer") && quest_bend_begin(L);
    // The shop scenes have no world bend: the global values are the game world's, left over from the last run (a
    // character picked in the shop rebuilds the world), and bent the orbs of Elika's weapons away from their hand.
    const bool shop_scene = cam.flag.find("Shop") != std::string::npos;
    if (is_perspective && cam.flag != "QuestMapLayer" && !shop_scene) {
        pc.bend_on = [L]() { return world_bend_begin(L); };
        pc.bend_off = []() { GLShaders_Use(0); };
    }
    { const auto perf_t = std::chrono::steady_clock::now(); Particles_Render(L, pc); g_perf.particles_ms += perf_ms(perf_t, std::chrono::steady_clock::now()); }
    if (qb) quest_bend_end();
}

// The dimming behind a page is a mesh of its own (the mod / popup background).
static bool IsDimMesh(SceneFrame& f, CameraPass& p, const MeshRenderInfo& mm) {
    lua_State* L = f.L;
    auto& cameras = f.cameras; auto& meshes = f.meshes;
    const bool do_diag = f.do_diag;
    RenderVec4& quest_bend = f.quest_bend; RenderVec4& quest_twist = f.quest_twist; float& quest_bend_pivot = f.quest_bend_pivot;
    const bool has_quest_bend = f.has_quest_bend;
    bool& postfx_on = f.postfx_on; bool& postfx_resolved = f.postfx_resolved; bool& sky_fade_done = f.sky_fade_done; bool& sky_sides_done = f.sky_sides_done;
    const size_t last_persp = f.last_persp;
    const CamRenderInfo& cam = p.cam; const size_t c_idx = p.c_idx;
    bool& is_perspective = p.is_perspective;
    float (&cull_view)[16] = p.cull_view; bool& cull_view_ok = p.cull_view_ok;
    bool& mid_pin = p.mid_pin; bool& popup_page = p.popup_page;
    std::string& cam_scene = p.cam_scene; int& cam_mesh_count = p.cam_mesh_count;
    auto& side_particle_rects = p.side_particle_rects;
    bool& has_late = p.has_late; auto& shadow_list = p.shadow_list;
    auto& hud_anchor = p.hud_anchor; auto& hud_anchor_x = p.hud_anchor_x;
    PopupHull& popup_hull = p.popup_hull;
    auto& side_ids = p.side_ids; auto& side_rects = p.side_rects; auto& hud_icons = p.hud_icons;
    auto draw_particles = [&](int particle_phase) { DrawParticlePhase(f, p, particle_phase); };
    auto is_dim_mesh = [&](const MeshRenderInfo& mm) -> bool { return IsDimMesh(f, p, mm); };
    auto is_dim_quad = [&](const MeshRenderInfo& mm) -> bool { return IsDimQuad(f, p, mm); };
    auto in_side = [&](const MeshRenderInfo& mm) -> bool { return InSide(f, p, mm); };
    return !mm.is_font && (mm.entity_id == "TransparentBg" || mm.texture == "TransparentBg" || mm.texture == "BigBlackBg" || mm.texture == "RewindBarGradeBlack");
}


static bool IsDimQuad(SceneFrame& f, CameraPass& p, const MeshRenderInfo& mm) {
    lua_State* L = f.L;
    auto& cameras = f.cameras; auto& meshes = f.meshes;
    const bool do_diag = f.do_diag;
    RenderVec4& quest_bend = f.quest_bend; RenderVec4& quest_twist = f.quest_twist; float& quest_bend_pivot = f.quest_bend_pivot;
    const bool has_quest_bend = f.has_quest_bend;
    bool& postfx_on = f.postfx_on; bool& postfx_resolved = f.postfx_resolved; bool& sky_fade_done = f.sky_fade_done; bool& sky_sides_done = f.sky_sides_done;
    const size_t last_persp = f.last_persp;
    const CamRenderInfo& cam = p.cam; const size_t c_idx = p.c_idx;
    bool& is_perspective = p.is_perspective;
    float (&cull_view)[16] = p.cull_view; bool& cull_view_ok = p.cull_view_ok;
    bool& mid_pin = p.mid_pin; bool& popup_page = p.popup_page;
    std::string& cam_scene = p.cam_scene; int& cam_mesh_count = p.cam_mesh_count;
    auto& side_particle_rects = p.side_particle_rects;
    bool& has_late = p.has_late; auto& shadow_list = p.shadow_list;
    auto& hud_anchor = p.hud_anchor; auto& hud_anchor_x = p.hud_anchor_x;
    PopupHull& popup_hull = p.popup_hull;
    auto& side_ids = p.side_ids; auto& side_rects = p.side_rects; auto& hud_icons = p.hud_icons;
    auto draw_particles = [&](int particle_phase) { DrawParticlePhase(f, p, particle_phase); };
    auto is_dim_mesh = [&](const MeshRenderInfo& mm) -> bool { return IsDimMesh(f, p, mm); };
    auto is_dim_quad = [&](const MeshRenderInfo& mm) -> bool { return IsDimQuad(f, p, mm); };
    auto in_side = [&](const MeshRenderInfo& mm) -> bool { return InSide(f, p, mm); };
    return (mid_pin || (g_render.screen_fit && !is_perspective && Renderer_IsHudLayer(cam.flag.c_str()))) && is_dim_mesh(mm);   // (and on a HUD layer: the run's own dimming, e.g. behind the rewind tutorial, is a box-wide quad too)
}

// A mesh that belongs to the side menu (by name, by parent, or a label lying on one of its parts).
static bool InSide(SceneFrame& f, CameraPass& p, const MeshRenderInfo& mm) {
    lua_State* L = f.L;
    auto& cameras = f.cameras; auto& meshes = f.meshes;
    const bool do_diag = f.do_diag;
    RenderVec4& quest_bend = f.quest_bend; RenderVec4& quest_twist = f.quest_twist; float& quest_bend_pivot = f.quest_bend_pivot;
    const bool has_quest_bend = f.has_quest_bend;
    bool& postfx_on = f.postfx_on; bool& postfx_resolved = f.postfx_resolved; bool& sky_fade_done = f.sky_fade_done; bool& sky_sides_done = f.sky_sides_done;
    const size_t last_persp = f.last_persp;
    const CamRenderInfo& cam = p.cam; const size_t c_idx = p.c_idx;
    bool& is_perspective = p.is_perspective;
    float (&cull_view)[16] = p.cull_view; bool& cull_view_ok = p.cull_view_ok;
    bool& mid_pin = p.mid_pin; bool& popup_page = p.popup_page;
    std::string& cam_scene = p.cam_scene; int& cam_mesh_count = p.cam_mesh_count;
    auto& side_particle_rects = p.side_particle_rects;
    bool& has_late = p.has_late; auto& shadow_list = p.shadow_list;
    auto& hud_anchor = p.hud_anchor; auto& hud_anchor_x = p.hud_anchor_x;
    PopupHull& popup_hull = p.popup_hull;
    auto& side_ids = p.side_ids; auto& side_rects = p.side_rects; auto& hud_icons = p.hud_icons;
    auto draw_particles = [&](int particle_phase) { DrawParticlePhase(f, p, particle_phase); };
    auto is_dim_mesh = [&](const MeshRenderInfo& mm) -> bool { return IsDimMesh(f, p, mm); };
    auto is_dim_quad = [&](const MeshRenderInfo& mm) -> bool { return IsDimQuad(f, p, mm); };
    auto in_side = [&](const MeshRenderInfo& mm) -> bool { return InSide(f, p, mm); };
    if (!mid_pin) return false;
    if (side_ids.count(mm.entity_id) || side_ids.count(mm.parent_id)) return true;
    if (mm.is_font)
        for (const auto& r : side_rects)
            if (std::fabs(mm.px - r.x) < r.sx * 0.5f + 0.05f && std::fabs(mm.pz - r.z) < r.sz * 0.5f + 0.05f) return true;
    return false;
}

// The first stage of a camera pass: screen-fit anchoring of the layer, the sky fade, the clears and the projection / view matrices.  False: this camera is not drawn.
static bool BeginCameraPass(SceneFrame& f, CameraPass& p) {
    lua_State* L = f.L;
    auto& cameras = f.cameras; auto& meshes = f.meshes;
    const bool do_diag = f.do_diag;
    RenderVec4& quest_bend = f.quest_bend; RenderVec4& quest_twist = f.quest_twist; float& quest_bend_pivot = f.quest_bend_pivot;
    const bool has_quest_bend = f.has_quest_bend;
    bool& postfx_on = f.postfx_on; bool& postfx_resolved = f.postfx_resolved; bool& sky_fade_done = f.sky_fade_done; bool& sky_sides_done = f.sky_sides_done;
    const size_t last_persp = f.last_persp;
    const CamRenderInfo& cam = p.cam; const size_t c_idx = p.c_idx;
    bool& is_perspective = p.is_perspective;
    float (&cull_view)[16] = p.cull_view; bool& cull_view_ok = p.cull_view_ok;
    bool& mid_pin = p.mid_pin; bool& popup_page = p.popup_page;
    std::string& cam_scene = p.cam_scene; int& cam_mesh_count = p.cam_mesh_count;
    auto& side_particle_rects = p.side_particle_rects;
    bool& has_late = p.has_late; auto& shadow_list = p.shadow_list;
    auto& hud_anchor = p.hud_anchor; auto& hud_anchor_x = p.hud_anchor_x;
    PopupHull& popup_hull = p.popup_hull;
    auto& side_ids = p.side_ids; auto& side_rects = p.side_rects; auto& hud_icons = p.hud_icons;
        static const bool list_cams_env = Diag_Getenv("TIMERUN_LIST_CAMS") != nullptr;
        if (is_perspective && list_cams_env) {   // (debug aid: every distinct perspective camera, once, with the frame it was first drawn)
            static std::set<std::string> seen_cams;
            char key[200]; snprintf(key, sizeof key, "%s prio=%d pos=%.2f,%.2f,%.2f", cam.flag.c_str(), (int)cam.priority, cam.px, cam.py, cam.pz);
            if (seen_cams.insert(key).second) std::cout << "[CAMS] " << key << std::endl;
        }
        if (g_render.screen_fit && is_perspective) {   // before the post effects read the viewport size
            int down = 0;   // (the shop's models are part of its popup: they go down with it to the bottom edge)
            if (cam.flag.find("Shop") != std::string::npos && (g_render.popup_layer_bottom || g_render.popup_page_bottom || HudExtra() > 0.0f)) { int bx, by, bw, bh; GameBox(bx, by, bw, bh); down = (g_render.window_h - bh) / 2; }   // (the shop popup of a taller window sits at the bottom edge from its first frame, before the layers say so)
            glViewport(g_render.area_x, g_render.area_y - down, g_render.window_w, g_render.window_h);
        }
        // Post effects (colour grading / bloom) apply to the 3D scene only: render it into an FBO
        // and resolve it to the back buffer before the first GUI camera.
        if (is_perspective && !postfx_resolved && !postfx_on) {
            GLint vp[4]; glGetIntegerv(GL_VIEWPORT, vp);
            PERF_POSTFX(postfx_on = PostFX_BeginScene(L, vp[2], vp[3]));
        } else if (!is_perspective && postfx_on) {
            PERF_POSTFX(PostFX_EndScene()); postfx_on = false; postfx_resolved = true;
        }
        // The side menu (page MenuScreen, layer CommonMiddleLayer) is anchored to the left edge of the area, with its whole body: this layer is drawn over
        // the whole area then, and everything else of it stays clipped to the box (what a page parks beside the screen stays hidden)
        mid_pin = g_render.screen_fit && !is_perspective && cam.flag == "CommonMiddleLayer" && !Renderer_IsHudLayer(cam.flag.c_str()) && HudExtraX() > 0.0f;
        // The popups of the popup layer (their panel rises from the bottom edge and ends there at the native shape) are anchored to the bottom of the area:
        // the whole layer is drawn down, so every part and animation of a popup moves with it; a dialog in the middle of the screen stays in the middle
        bool popup_bottom = false;
        if (g_render.screen_fit && !is_perspective && (cam.flag == "PopUpLayer" || (cam.flag == "CommonMiddleLayer" && !g_render.edge_pinned)) && HudExtra() > 0.0f) {   // (a pinned page layer is anchored part by part, not as a popup)
            const float half_h = cam.ortho_h * 0.5f;
            for (const auto& mm : meshes) {
                if (mm.is_font || mm.sx < 1.0f || mm.sz > 3.6f) continue;
                bool in_layer = false;
                for (const auto& f : mm.vis_flags) if (f == cam.flag) in_layer = true;
                if (!in_layer) continue;
                const float bottom = ((mm.pz - cam.pz) - mm.sz * 0.5f) / half_h, top = ((mm.pz - cam.pz) + mm.sz * 0.5f) / half_h;
                if (top >= -0.9f && bottom <= -0.97f) { popup_bottom = true; break; }   // on screen, and reaching (or sliding past) the bottom edge
            }
        }
        // (the fortune cards' Done / Try Again buttons are in this layer: while that page is shown, the layer is always anchored to the bottom edge; deciding it
        // from the parts at the bottom made it jump when a click's feedback part came and went)
        if (g_render.screen_fit && !is_perspective && cam.flag == "PopUpLayer" && g_render.edge_pinned && HudExtra() > 0.0f) popup_bottom = true;
        if (cam.flag == "PopUpLayer") g_render.popup_layer_bottom = popup_bottom;
        // (on the page layer, which also holds the side menu and the dimming, the popup's parts are moved down one by one, by the same amount)
        popup_page = popup_bottom && cam.flag == "CommonMiddleLayer";
        if (cam.flag == "CommonMiddleLayer") g_render.popup_page_bottom = popup_page;
        if (cam.flag == "CommonMiddleLayer") popup_bottom = false;
        if (g_render.screen_fit && !is_perspective) {
            if (Renderer_IsHudLayer(cam.flag.c_str()) || mid_pin || cam.flag == "BlurCamera") glViewport(g_render.area_x, g_render.area_y, g_render.window_w, g_render.window_h);   // the whole area: the widgets are anchored to its edges
            else if (IsFullWindowLayer(cam.flag.c_str())) { int bx, by, bw, bh; GameBox(bx, by, bw, bh); glViewport(bx, g_render.area_y, bw, g_render.window_h); }   // the box's width (what pages park beside it stays hidden), the area's height
            else if (popup_bottom) { int bx, by, bw, bh; GameBox(bx, by, bw, bh); glViewport(bx, g_render.area_y, bw, bh); }   // the box, at the bottom of the area
            else { int bx, by, bw, bh; GameBox(bx, by, bw, bh); glViewport(bx, by, bw, bh); }
        }
        // The quest complete scene (a backdrop that ends a bit above the top of a tall window): the part it does not cover goes to black, softly
        // (the black is drawn over the finished 3D scene, before the first GUI layer)
        if (g_render.sky_clear && g_render.screen_fit && !is_perspective && !sky_fade_done && c_idx > last_persp) {
            sky_fade_done = true;
            int bx, by, bw, bh; GameBox(bx, by, bw, bh);
            const float e = g_render.window_h > 0 ? 1.0f - (float)bh / (float)g_render.window_h : 0.0f;   // the share of the window's height outside the 9:16 box
            if (e > 0.01f && !g_render.sky_covers) {
                const float solid = 0.12f * e, fade = 0.62f * e, peak = 0.82f;   // of the window's height, from the top (peak: the darkest the top gets)
                glViewport(g_render.area_x, g_render.area_y, g_render.window_w, g_render.window_h);
                glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity(); glOrtho(0, 1, 0, 1, -1, 1);
                glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
                GLShaders_Use(0);
                glDisable(GL_LIGHTING); glDisable(GL_DEPTH_TEST); glDisable(GL_TEXTURE_2D); glDisable(GL_CULL_FACE);
                glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                const int N = 12;
                glBegin(GL_QUAD_STRIP);
                for (int i = 0; i <= N; ++i) {
                    const float t = (float)i / N;                        // 0 at the top, 1 at the end of the fade
                    float a = peak;
                    const float y = solid + (fade - solid) * t;          // down from the top
                    if (i > 0) { const float k = 1.0f - t; a = peak * k * k * (3.0f - 2.0f * k); }
                    const float yy = i == 0 ? 0.0f : y;
                    glColor4f(0, 0, 0, i == 0 ? peak : a);
                    glVertex2f(0, 1.0f - yy); glVertex2f(1, 1.0f - yy);
                }
                glEnd();
                glColor4f(1, 1, 1, 1);
                glMatrixMode(GL_PROJECTION); glPopMatrix(); glMatrixMode(GL_MODELVIEW); glPopMatrix();
            }
        }
        // ... and its sides, where the backdrop does not reach the edges of a wide window (it ends in slanted edges there): black outside them, fading into the picture
        if (g_render.sky_clear && g_render.screen_fit && !is_perspective && g_render.sky_quad_ok && c_idx > last_persp && !sky_sides_done) {
            sky_sides_done = true;
            // the edges as lines x(y) in window fractions (y: 0 bottom, 1 top), from the left / right corners
            auto edge_x = [&](int top, int bottom, float y) {
                const float x0 = (g_render.sky_quad[bottom][0] + 1.0f) * 0.5f, y0 = (g_render.sky_quad[bottom][1] + 1.0f) * 0.5f;
                const float x1 = (g_render.sky_quad[top][0] + 1.0f) * 0.5f, y1 = (g_render.sky_quad[top][1] + 1.0f) * 0.5f;
                return std::fabs(y1 - y0) < 1e-4f ? x0 : x0 + (x1 - x0) * (y - y0) / (y1 - y0);
            };
            const float lt = edge_x(0, 3, 1.0f), lb = edge_x(0, 3, 0.0f), rt = edge_x(1, 2, 1.0f), rb = edge_x(1, 2, 0.0f);
            if (std::max(lt, lb) > 0.003f || std::min(rt, rb) < 0.997f) {
                const float fw = 0.22f, peak = 0.92f;   // the fade into the picture (a share of the width), the darkness outside
                glViewport(g_render.area_x, g_render.area_y, g_render.window_w, g_render.window_h);
                glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity(); glOrtho(0, 1, 0, 1, -1, 1);
                glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
                GLShaders_Use(0);
                glDisable(GL_LIGHTING); glDisable(GL_DEPTH_TEST); glDisable(GL_TEXTURE_2D); glDisable(GL_CULL_FACE);
                glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                for (int side = 0; side < 2; ++side) {
                    const float xt = side == 0 ? lt : rt, xb = side == 0 ? lb : rb;   // the edge at the top / at the bottom
                    const float sgn = side == 0 ? 1.0f : -1.0f;                      // into the picture
                    const float wall = side == 0 ? 0.0f : 1.0f;                      // the window's edge
                    auto clampx = [](float v) { return std::min(1.0f, std::max(0.0f, v)); };
                    // solid black from the window's edge to the picture's edge
                    glColor4f(0, 0, 0, peak);
                    glBegin(GL_QUADS);
                    glVertex2f(wall, 1.0f); glVertex2f(clampx(xt), 1.0f); glVertex2f(clampx(xb), 0.0f); glVertex2f(wall, 0.0f);
                    glEnd();
                    // and the fade over the picture along the edge
                    const int N = 32;
                    glBegin(GL_QUAD_STRIP);
                    for (int i = 0; i <= N; ++i) {
                        const float u = (float)i / N;                                // 0 at the edge, 1 at the end of the fade
                        const float k = 1.0f - u;
                        const float sm = k * k * (3.0f - 2.0f * k);                   // (smoothstep twice: a long, soft tail)
                        glColor4f(0, 0, 0, peak * sm * sm);
                        glVertex2f(clampx(xt + sgn * fw * u), 1.0f); glVertex2f(clampx(xb + sgn * fw * u), 0.0f);
                    }
                    glEnd();
                }
                glColor4f(1, 1, 1, 1);
                glMatrixMode(GL_PROJECTION); glPopMatrix(); glMatrixMode(GL_MODELVIEW); glPopMatrix();
            }
        }
        // Debug aid: "--hide-mesh @ortho" hides every orthographic (GUI) camera.
        if (!is_perspective && (g_render.wide_capture || std::find(g_render.debug_hide.begin(), g_render.debug_hide.end(), "@ortho") != g_render.debug_hide.end())) return false;

        if (cam.auto_clear_depth) {
            glClear(GL_DEPTH_BUFFER_BIT);
        }
        // The fortune cards' scene starts from a black screen: its camera wipes what the page underneath (the quest
        // complete scene, blurred) drew, so only the cards, the green smoke and the layers above it are seen.
        if (cam.auto_clear_color && (c_idx == 0 || cam.flag == "FortuneCardScene")) {
            glClear(GL_COLOR_BUFFER_BIT);
        }

        if (is_perspective) {
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_LEQUAL);
            glDepthMask(GL_TRUE);

            glEnable(GL_LIGHTING);
            glEnable(GL_LIGHT0);
            glEnable(GL_NORMALIZE);
            glEnable(GL_COLOR_MATERIAL);
            glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);

            glMatrixMode(GL_PROJECTION);
            glLoadIdentity();
            float fov_y = cam.fov_y > 0 ? cam.fov_y : (60.0f * 3.14159265f / 180.0f);
            float near_c = cam.near_clip > 0 ? cam.near_clip : 0.1f;
            float far_c = cam.far_clip > near_c ? cam.far_clip : 1000.0f;
            // Skyboxes etc. need a long far plane, but the quest map's world bending/twist is a
            // function of clip-space depth: keep the camera's authored far plane there (200).
            if (far_c < 3500.0f && cam.flag != "QuestMapLayer") {
                far_c = 3500.0f;
            }
            float aspect = SceneAspect();
            float ymax = near_c * tanf(fov_y * 0.5f);
            if (g_render.screen_fit) {
                // keep the game's width on a screen that is taller than 9:16; on a wider one the height stays and more is seen at the sides
                aspect = (float)g_render.window_w / (float)g_render.window_h;
                if (aspect < kGameAspect) ymax *= kGameAspect / aspect;
            }
            // Wide capture: zoom narrows the view, and the centre (normalized device coordinates of the unzoomed view)
            // moves the zoomed window onto the subject.
            float cen_x = 0.0f, cen_y = 0.0f;
            if (g_render.wide_capture) { cen_x = g_render.wide_cx * ymax * aspect; cen_y = g_render.wide_cy * ymax; ymax /= g_render.wide_zoom; }
            float ymin = cen_y - ymax;
            float xmax = cen_x + ymax * aspect;
            float xmin = cen_x - ymax * aspect;
            ymax += cen_y;
            glFrustum(xmin, xmax, ymin, ymax, near_c, far_c);

            glMatrixMode(GL_MODELVIEW);
            glLoadIdentity();

            // Now apply Camera View Transform:
            // Spark2: World has +Y forward, +Z up. Map to OpenGL -Z forward, +Y up.
            glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
            float view_rot[16];
            quat_to_gl_matrix(-cam.qx, -cam.qy, -cam.qz, cam.qw, view_rot);
            glMultMatrixf(view_rot);
            glTranslatef(-cam.px, -cam.py, -cam.pz);
            glGetFloatv(GL_MODELVIEW_MATRIX, cull_view);   // (the view matrix: the meshes behind the camera are not drawn, below)
            cull_view_ok = !s_no_cull_behind;
            if (postfx_on) {
                float pf_mv[16], pf_proj[16];
                glGetFloatv(GL_MODELVIEW_MATRIX, pf_mv);
                glGetFloatv(GL_PROJECTION_MATRIX, pf_proj);
                PostFX_SetCamera(pf_mv, pf_proj);
            }

            // Supply the directional light in eye space after installing the view transform.
            GLfloat light_dir[] = { 0.15f, 0.45f, 0.88f, 0.0f };
            GLfloat light_diffuse[] = { 0.75f, 0.72f, 0.68f, 1.0f };
            GLfloat light_ambient[] = { 0.75f, 0.73f, 0.70f, 1.0f };
            GLfloat light_specular[] = { 0.25f, 0.25f, 0.25f, 1.0f };

            glLightfv(GL_LIGHT0, GL_POSITION, light_dir);
            glLightfv(GL_LIGHT0, GL_DIFFUSE, light_diffuse);
            glLightfv(GL_LIGHT0, GL_AMBIENT, light_ambient);
            glLightfv(GL_LIGHT0, GL_SPECULAR, light_specular);
            glLightModelfv(GL_LIGHT_MODEL_AMBIENT, light_ambient);
        } else {
            glDisable(GL_LIGHTING);
            glDisable(GL_NORMALIZE);
            glDisable(GL_DEPTH_TEST);
            glDepthMask(GL_FALSE);

            float hw = cam.ortho_w * 0.5f;
            float hh = cam.ortho_h * 0.5f;
            if (g_render.screen_fit && IsFullWindowLayer(cam.flag.c_str())) hh *= 1.0f + HudExtra();   // the area's height
            if (g_render.screen_fit && (Renderer_IsHudLayer(cam.flag.c_str()) || mid_pin || cam.flag == "BlurCamera")) { float ew, eh; WindowOverBox(ew, eh); hw *= ew; }   // (the dimming behind popups covers the whole area)   // and width: one scale on both axes, nothing is stretched

            glMatrixMode(GL_PROJECTION);
            glLoadIdentity();
            glOrtho(-hw, hw, -hh, hh, -100.0f, 100.0f);

            glMatrixMode(GL_MODELVIEW);
            glLoadIdentity();
            // Spark2: Looking down at X-Z plane with +Z as up (+Y in eye space)
            glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
            glTranslatef(-cam.px, -cam.py, -cam.pz);
        }

    return true;
}

// The second stage: what the layer's meshes need before they are drawn (the HUD anchors, the side menu parts, the top bar's shadow).
static void PrepareLayer(SceneFrame& f, CameraPass& p) {
    lua_State* L = f.L;
    auto& cameras = f.cameras; auto& meshes = f.meshes;
    const bool do_diag = f.do_diag;
    RenderVec4& quest_bend = f.quest_bend; RenderVec4& quest_twist = f.quest_twist; float& quest_bend_pivot = f.quest_bend_pivot;
    const bool has_quest_bend = f.has_quest_bend;
    bool& postfx_on = f.postfx_on; bool& postfx_resolved = f.postfx_resolved; bool& sky_fade_done = f.sky_fade_done; bool& sky_sides_done = f.sky_sides_done;
    const size_t last_persp = f.last_persp;
    const CamRenderInfo& cam = p.cam; const size_t c_idx = p.c_idx;
    bool& is_perspective = p.is_perspective;
    float (&cull_view)[16] = p.cull_view; bool& cull_view_ok = p.cull_view_ok;
    bool& mid_pin = p.mid_pin; bool& popup_page = p.popup_page;
    std::string& cam_scene = p.cam_scene; int& cam_mesh_count = p.cam_mesh_count;
    auto& side_particle_rects = p.side_particle_rects;
    bool& has_late = p.has_late; auto& shadow_list = p.shadow_list;
    auto& hud_anchor = p.hud_anchor; auto& hud_anchor_x = p.hud_anchor_x;
    PopupHull& popup_hull = p.popup_hull;
    auto& side_ids = p.side_ids; auto& side_rects = p.side_rects; auto& hud_icons = p.hud_icons;
    auto draw_particles = [&](int particle_phase) { DrawParticlePhase(f, p, particle_phase); };
    auto is_dim_mesh = [&](const MeshRenderInfo& mm) -> bool { return IsDimMesh(f, p, mm); };
    auto is_dim_quad = [&](const MeshRenderInfo& mm) -> bool { return IsDimQuad(f, p, mm); };
    auto in_side = [&](const MeshRenderInfo& mm) -> bool { return InSide(f, p, mm); };
        cam_scene = cam.flag;
        if (cam_scene.empty()) {
            cam_scene = is_perspective ? "DefaultScene" : "DefaultLayer";
        }

        // Render groups inside a camera layer: Opaque/Transparent first, particles in
        // between, "Overlay" meshes (e.g. 3D text) last.
        // The player's face marker on the quest map is not part of the graded scene: it is drawn after the
        // post effects have been resolved (second pass over this camera).
        // The parts of a HUD widget (its icon, its label) keep together: a part that hangs below a mesh of the layer, close to it, is moved as that mesh is
        // The parts of a popup that are in a HUD layer (the close button and texts of the run's pause popup; its panel is in another layer) stay with it:
        // what lies within the on-screen parts of the popups (children of "...Popup") is not anchored sideways
        if (g_render.screen_fit && !is_perspective && Renderer_IsHudLayer(cam.flag.c_str()) && cam.flag != "GamePage" && HudExtraX() > 0.0f) {
            const float hh_ = cam.ortho_h * 0.5f, hw_ = cam.ortho_w * 0.5f;
            for (const auto& mm : meshes) {
                if (mm.is_font || mm.parent_id.size() < 5 || (mm.parent_id.compare(mm.parent_id.size() - 5, 5, "Popup") != 0 && mm.parent_id != "PopupSmall")) continue;   // (the quit dialog's panel is "PopupSmall")
                const float yy = (mm.pz - cam.pz) / hh_, xx = (mm.px - cam.px) / hw_;
                if (yy <= -1.0f || yy >= 1.0f || std::fabs(xx) > 1.2f) continue;   // (parked beyond the screen: not shown)
                const float ax0 = mm.px - mm.sx * 0.5f, ax1 = mm.px + mm.sx * 0.5f, az0 = mm.pz - mm.sz * 0.5f, az1 = mm.pz + mm.sz * 0.5f;
                if (!popup_hull.on) { popup_hull = { true, ax0, ax1, az0, az1 }; }
                else { popup_hull.x0 = std::min(popup_hull.x0, ax0); popup_hull.x1 = std::max(popup_hull.x1, ax1); popup_hull.z0 = std::min(popup_hull.z0, az0); popup_hull.z1 = std::max(popup_hull.z1, az1); }
            }
        }
        if (Renderer_IsHudLayer(cam.flag.c_str()) && !is_perspective) {
            if (popup_hull.on) {
                const float hh_ = cam.ortho_h * 0.5f, hw_ = cam.ortho_w * 0.5f, m_ = 0.04f;
                g_render.popup_hulls[cam.flag] = { (popup_hull.x0 - cam.px) / hw_ - m_, (popup_hull.x1 - cam.px) / hw_ + m_, (popup_hull.z0 - cam.pz) / hh_ - m_, (popup_hull.z1 - cam.pz) / hh_ + m_ };
            } else g_render.popup_hulls.erase(cam.flag);
        }
        // the side menu's parts (the panel, the tab, their buttons, labels and feedback): by name and by parent, the labels by the part they lie on
        if (mid_pin) {
            for (const char* sd : { "MenuScreen", "MenuPanel", "MenuButton", "MenuButton1", "LeftArrow", "LeftArrow1" }) side_ids.insert(sd);
            for (int pass = 0; pass < 3; ++pass)
                for (const auto& mm : meshes)
                    if (!mm.entity_id.empty() && !mm.parent_id.empty() && side_ids.count(mm.parent_id)) side_ids.insert(mm.entity_id);
            for (const auto& mm : meshes) if (!mm.is_font && side_ids.count(mm.entity_id)) { side_rects.push_back({ mm.px, mm.pz, mm.sx, mm.sz }); side_particle_rects.push_back({ mm.px, mm.pz, mm.sx, mm.sz }); }
        }
        static const bool list_layers_env = Diag_Getenv("TIMERUN_LIST_LAYERS") != nullptr;
        if (!is_perspective && list_layers_env)   // (debug aid: the parts of every 2D layer, once per change)
            for (const auto& mm : meshes) {
                bool in_layer = false;
                for (const auto& f : mm.vis_flags) if (f == cam.flag) in_layer = true;
                if (!in_layer || (mm.entity_id.empty() && !mm.is_font)) continue;
                static std::set<std::string> listed_layers;
                const std::string key = cam.flag + " " + (mm.entity_id.empty() ? mm.mesh_name : mm.entity_id) + " parent=" + mm.parent_id + (mm.is_font ? " font" : "");
                if (listed_layers.insert(key).second) std::cout << "[LAYER] " << key << " tex=" << mm.texture << " sx=" << mm.sx << " sz=" << mm.sz << " x=" << mm.px << " y=" << (mm.pz - cam.pz) / (cam.ortho_h * 0.5f) << std::endl;
            }
        g_render.popup_ramp = false;
        if (g_render.screen_fit && !is_perspective && Renderer_IsHudLayer(cam.flag.c_str()))
            for (const auto& mm : meshes) {
                if (mm.entity_id.empty() || mm.is_font) continue;
                hud_anchor[mm.entity_id] = mm.pz;
                hud_anchor_x[mm.entity_id] = mm.px;
                if (mm.entity_id == "WeeklyHuntIcon" && cam.flag == "CommonLayer") g_render.weekly_icon_pz = mm.pz;
                if (mm.entity_id == "EndlessPopup" || mm.entity_id == "DCBg3" || mm.entity_id == "DCBg4") g_render.popup_ramp = true;   // (DCBg3/4: the compact buy gems / buy orbs popup)
                static const bool list_hud_env = Diag_Getenv("TIMERUN_LIST_HUD") != nullptr; if (list_hud_env) std::cout << "[HUD] " << cam.flag << " " << mm.entity_id << " x=" << mm.px << " y=" << (mm.pz - cam.pz) / (cam.ortho_h * 0.5f) << " sx=" << mm.sx << " sz=" << mm.sz << std::endl;
                // (the invisible instance nodes of a layout, 0.025 wide, are no icons: a title above one of them was taken for its label and followed it to the top edge)
                if (mm.sx < 0.5f && mm.sz < 0.5f && mm.sx >= 0.05f && mm.sz >= 0.05f) hud_icons.push_back({ mm.px, mm.pz });
            }
        // A soft shadow behind what the top bar keeps (the gems and the orbs, see the RemoveMicrotransactions mod): they float over the scene
        if (g_render.screen_fit && !is_perspective && g_config.mod_remove_social && cam.flag == "TopPopuplayer") {
            const MeshRenderInfo* gem = nullptr;
            const MeshRenderInfo* orb = nullptr;
            for (const auto& mm : meshes) {
                // (only the icons at the top of the screen: the Try Again button of the fortune cards has a gem icon of its own, at the bottom)
                if ((mm.pz - cam.pz) < cam.ortho_h * 0.5f * 0.85f) continue;
                if (mm.entity_id == "GemIcon") gem = &mm;
                else if (mm.entity_id == "CrystalIcon") orb = &mm;
            }
            if (gem && orb) {
                static GLuint shadow_tex = 0;
                if (!shadow_tex) {   // a rounded box that fades out to its edges
                    const int N = 64;
                    std::vector<unsigned char> px((size_t)N * N * 4);
                    for (int y = 0; y < N; ++y)
                        for (int x = 0; x < N; ++x) {
                            const float u = (x + 0.5f) / N * 2.0f - 1.0f, v = (y + 0.5f) / N * 2.0f - 1.0f;
                            // a solid core with soft ends: along the bar (u) the left 35% fade, the right 10%, across it (v) a smooth bell
                            const float fx = u < 0.0f ? std::min(1.0f, std::max(0.0f, (-u - 0.65f) / 0.35f))      // the left end fades softly (short),
                                                      : std::min(1.0f, std::max(0.0f, (u - 0.90f) / 0.10f));    // the right end (the screen's edge) shortly
                            const float fy = std::min(1.0f, std::fabs(v));   // across the bar: a smooth bell (no flat edge)
                            const float ax = 1.0f - fx * fx * (3.0f - 2.0f * fx), ay = 1.0f - fy * fy * (3.0f - 2.0f * fy);
                            const float a = ax * ay;
                            unsigned char* o = &px[((size_t)y * N + x) * 4];
                            o[0] = o[1] = o[2] = 0; o[3] = (unsigned char)(a * 255.0f);
                        }
                    glGenTextures(1, &shadow_tex);
                    glBindTexture(GL_TEXTURE_2D, shadow_tex);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, N, N, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
                }
                const float half_h = cam.ortho_h * 0.5f;
                const float zc = HudMap((gem->pz - cam.pz) / half_h, cam.flag.c_str()) * half_h + cam.pz;
                const float side = HudExtraX() * cam.ortho_w * 0.5f;   // (the counts are pinned to the right edge of a wide area: the containers go with them)
                const float x_right = cam.px + cam.ortho_w * 0.5f + side + 0.015f;     // the orbs' container ends a little before the right edge
                const float hz = 0.155f, zb = zc - 0.015f;   // (the top as before; the frame reaches lower, so the icons and the counts sit higher in it)   // (tall enough for the icons to sit inside the frame with the counts centred)
                GLShaders_Use(0);
                glDisable(GL_LIGHTING);
                glDisable(GL_DEPTH_TEST);
                glEnable(GL_TEXTURE_2D);
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                // The container of the run HUD (the "QuestHUD" picture: a wooden frame), one for each count.  Stretched in the middle only: the
                // frame's ends (14 of its 187 pixels) keep their shape.
                const GLuint frame = TextureManager_GetTexture("POPMainAtlas");
                // (its place in the atlas: x, y, w, h as fractions, from the atlas file)
                const float ax0 = 0.69189453125f, ay0 = 0.23876953125f, aw = 0.09130859375f, ah = 0.04052734375f;
                auto container = [&](float x0, float x1, bool flip) {
                    glBindTexture(GL_TEXTURE_2D, frame ? frame : shadow_tex);
                    glColor4f(1.0f, 1.0f, 1.0f, frame ? 1.0f : 0.75f);
                    const float cap = frame ? std::min((x1 - x0) * 0.5f, 2.0f * hz * 14.0f / 83.0f) : 0.0f;
                    const float cu = 14.0f / 187.0f;
                    const float xs[4] = { x0, x0 + cap, x1 - cap, x1 };
                    const float us[4] = { 0.0f, frame ? cu : 0.35f, frame ? 1.0f - cu : 0.9f, 1.0f };
                    auto U = [&](float t) { if (flip) t = 1.0f - t; return frame ? ax0 + aw * t : t; };   // (flip: the picture mirrored)
                    const float vb = frame ? 1.0f - (ay0 + ah) : 0.0f, vt = frame ? 1.0f - ay0 : 1.0f;   // (bottom / top of the picture)
                    glBegin(GL_QUADS);
                    for (int i = 0; i < 3; ++i) {
                        glTexCoord2f(U(us[i]), vb); glVertex3f(xs[i], gem->py, zb - hz);
                        glTexCoord2f(U(us[i + 1]), vb); glVertex3f(xs[i + 1], gem->py, zb - hz);
                        glTexCoord2f(U(us[i + 1]), vt); glVertex3f(xs[i + 1], gem->py, zb + hz);
                        glTexCoord2f(U(us[i]), vt); glVertex3f(xs[i], gem->py, zb + hz);
                    }
                    glEnd();
                };
                const float orb_x0 = orb->px + side - 0.12f;     // from just left of each icon
                const float gem_x0 = gem->px + side - 0.15f;   // (the same distance from both icons' centres)
                if (gem_x0 < orb_x0) { container(gem_x0, orb_x0, false); container(orb_x0, x_right, true); }
                else                  { container(orb_x0, gem_x0, false); container(gem_x0, x_right, true); }
                glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            }
        }
}

// The third stage: the meshes of the camera layer in their groups (opaque, transparent, overlay), the particles between them, and the shadow volumes.
// One mesh of the camera layer: whether it belongs to this group and camera (phase, late pass, visibility flags), then its state (scissor, material, matrices) and the draw.
static void DrawMesh(SceneFrame& f, CameraPass& p, const MeshRenderInfo& m, int phase, int late_pass) {
    lua_State* L = f.L;
    auto& cameras = f.cameras; auto& meshes = f.meshes;
    const bool do_diag = f.do_diag;
    RenderVec4& quest_bend = f.quest_bend; RenderVec4& quest_twist = f.quest_twist; float& quest_bend_pivot = f.quest_bend_pivot;
    const bool has_quest_bend = f.has_quest_bend;
    bool& postfx_on = f.postfx_on; bool& postfx_resolved = f.postfx_resolved; bool& sky_fade_done = f.sky_fade_done; bool& sky_sides_done = f.sky_sides_done;
    const size_t last_persp = f.last_persp;
    const CamRenderInfo& cam = p.cam; const size_t c_idx = p.c_idx;
    bool& is_perspective = p.is_perspective;
    float (&cull_view)[16] = p.cull_view; bool& cull_view_ok = p.cull_view_ok;
    bool& mid_pin = p.mid_pin; bool& popup_page = p.popup_page;
    std::string& cam_scene = p.cam_scene; int& cam_mesh_count = p.cam_mesh_count;
    auto& side_particle_rects = p.side_particle_rects;
    bool& has_late = p.has_late; auto& shadow_list = p.shadow_list;
    auto& hud_anchor = p.hud_anchor; auto& hud_anchor_x = p.hud_anchor_x;
    PopupHull& popup_hull = p.popup_hull;
    auto& side_ids = p.side_ids; auto& side_rects = p.side_rects; auto& hud_icons = p.hud_icons;
    auto draw_particles = [&](int particle_phase) { DrawParticlePhase(f, p, particle_phase); };
    auto is_dim_mesh = [&](const MeshRenderInfo& mm) -> bool { return IsDimMesh(f, p, mm); };
    auto is_dim_quad = [&](const MeshRenderInfo& mm) -> bool { return IsDimQuad(f, p, mm); };
    auto in_side = [&](const MeshRenderInfo& mm) -> bool { return InSide(f, p, mm); };
    if (m.overlay != (phase == 1)) return;
    const bool late_mesh = is_perspective && cam.flag == "QuestMapLayer" && m.mesh_name == "sprite" &&
        (m.texture == "GuestProfileIcon" || m.texture == "UserProfileIcon");
    if (late_pass == 1) { if (!late_mesh) return; }
    else if (late_mesh && postfx_on) { has_late = true; return; }
    bool match = false;
    if (m.vis_flags.empty()) {
        if (cam_scene == "DefaultLayer" || cam_scene == "DefaultScene" || cam_scene == "GUIDefaultLayer") {
            match = true;
        }
    } else {
        for (const auto& f : m.vis_flags) {
            if (f == cam_scene) {
                match = true;
                break;
            }
            if ((f == "DefaultScene" || f == "DefaultLayer") && (cam_scene == "DefaultScene" || cam_scene == "DefaultLayer")) {
                match = true;
                break;
            }
            if ((f == "GUIDefaultLayer" || f == "DefaultLayer") && (cam_scene == "GUIDefaultLayer" || cam_scene == "DefaultLayer")) {
                match = true;
                break;
            }
        }
    }
    if (!match) return;

    if (is_perspective && m.parent_class == "PrinceShadow" && shadow_role(m) != SHADOW_NONE) {
        shadow_list.push_back(&m);
        return;
    }

    // Fully transparent GUI sprite (AmbientColor.a == 0, e.g. hidden-by-fade
    // Flash elements such as the energy "+1" popup).  Text fades through
    // its shader parameters instead.
    if (!is_perspective && !m.is_font && m.amb[3] <= 0.001f) return;

    const GeometryData* geom = GeometryManager_Get(m.mesh_name);

    // A mesh that lies entirely behind the camera cannot be seen (about four in ten of the meshes of a run's 3D scene: the sections the Prince has left
    // are kept for a while).  Its sphere around its own origin is tested against the camera's depth; only static geometry (no skeleton, no instancing,
    // no vertices rebuilt as the game plays, no text) and with a margin for the world's bending.
    if (cull_view_ok && geom && !geom->dynamic && geom->text_mode == 0 && !m.is_font && m.skel_id == 0 && m.bone_override.empty() && m.batched_quads.empty() && !m.vortex_part) {
        const float r0 = geometry_radius(geom);
        if (r0 > 0.0f) {
            const float zv = cull_view[2] * m.px + cull_view[6] * m.py + cull_view[10] * m.pz + cull_view[14];   // (view space: the camera looks down -z)
            const float rw = r0 * std::max(std::fabs(m.sx), std::max(std::fabs(m.sy), std::fabs(m.sz)));
            if (zv > rw + 12.0f) return;
        }
    }

    GLuint tex = 0;
    if (!m.texture.empty()) {
        tex = TextureManager_GetTexture(m.texture);
    }

    // Do not draw untextured placeholder quads (invisible layout containers/anchors)
    if (!geom && tex == 0 && m.batched_quads.empty()) {
        return;
    }

    // Suppress internal UI instance placeholders and invisible stencil shadow volumes
    bool is_tiny_instance_placeholder = m.entity_id.rfind("i_InstanceNode", 0) == 0 &&
        m.sx < 0.03f && m.sz < 0.03f;
    bool debug_hidden = false;
    for (const auto& h : g_render.debug_hide) {
        if (m.mesh_name.find(h) != std::string::npos || m.entity_id.find(h) != std::string::npos || m.texture.find(h) != std::string::npos ||
            m.class_name.find(h) != std::string::npos || m.parent_class.find(h) != std::string::npos) {
            debug_hidden = true;
            break;
        }
    }
    if (debug_hidden) return;

    // Instanced coin batches (CoinPool) place every crystal through the shader's bone
    // matrices; without the native instancing they would all pile up at the origin.
    // Instanced batches without their per-instance matrices yet would pile up at the origin.
    const bool unsupported_batch = m.mesh_name.find("_batched") != std::string::npos && m.bone_override.empty();
    if (m.mesh_name == "ShadowVolumeBoundingBox" || unsupported_batch ||
        is_tiny_instance_placeholder ||
        (m.parent_id.rfind("MissionBase-", 0) == 0 && m.sx < 0.03f && m.sz < 0.03f) ||
        m.parent_class == "PrinceShadow" ||
        (m.mesh_name.size() > 7 && m.mesh_name.rfind("_shadow") == m.mesh_name.size() - 7)) {
        return;
    }

    {   // Developer aid (TIMERUN_LIST_NOMAT=1): the meshes that are drawn although no material name reached the renderer (like the coin glow was)
        static const bool list_nomat = Diag_Getenv("TIMERUN_LIST_NOMAT") != nullptr;
        if (list_nomat && geom && m.material.empty() && !m.is_font) {
            static std::set<std::string> listed;
            const std::string key = cam.flag + " | mesh=" + m.mesh_name + " | class=" + m.class_name + " | tex=" + m.texture;
            if (listed.insert(key).second) std::cout << "[NOMAT] " << key << std::endl;
        }
    }

    if (do_diag) {
        std::cout << "[RENDER DRAW] Cam=" << cam.flag << " (" << cam.proj << ")"
                  << " Mesh=" << m.mesh_name << (geom ? " [3D GEOM]" : "")
                  << " Id=" << (m.entity_id.empty() ? "(none)" : m.entity_id)
                  << " Class=" << (m.class_name.empty() ? "(none)" : m.class_name)
                  << " ParentId=" << (m.parent_id.empty() ? "(none)" : m.parent_id)
                  << " ParentClass=" << (m.parent_class.empty() ? "(none)" : m.parent_class)
                  << " Tex=" << m.texture << " (GL=" << tex << ")"
                  << " Pos=(" << m.px << "," << m.py << "," << m.pz << ")"
                  << " Scale=(" << m.sx << "," << m.sy << "," << m.sz << ")"
                  << " Alpha=" << m.a << " Batched=" << m.batched_quads.size()
                  << " Mat=" << (m.material.empty() ? "-" : m.material)
                  << " Shader=" << ([&]{ const MaterialInfo* mi = MaterialManager_Get(m.material); return mi ? mi->shader : std::string("-"); })()
                  << std::endl;
    }

    if (m.has_scissor) {
        // Scissor rectangles are authored in normalized screen coordinates
        // ([-1, 1] on both axes, centre + half extents), see
        // PakLocalTransform2D.CenterPosition2D / Scale2D.
        GLint viewport[4];
        glGetIntegerv(GL_VIEWPORT, viewport);
        const float scx = (g_render.screen_fit && !is_perspective && Renderer_IsHudLayer(cam.flag.c_str())) ? HudMapX(m.scissor_x, m.scissor_y, CentreBottom(cam.flag.c_str())) : m.scissor_x;
        const float side_dx = (mid_pin && in_side(m)) ? HudExtraX() : 0.0f;   // (the side menu's clips move with it)
        const float left = scx - side_dx - m.scissor_half_w;
        const float right = scx - side_dx + m.scissor_half_w;
        // the HUD widgets of a tall window are moved out to the edges (HudMap): their clips move with them
        const float sy = (g_render.screen_fit && !is_perspective && Renderer_IsHudLayer(cam.flag.c_str())) ? HudMap(m.scissor_y, cam.flag.c_str()) : m.scissor_y;
        const float sy_pop = (popup_page && !in_side(m) && !is_dim_mesh(m)) ? sy - HudExtra() : sy;   // (a popup page's clips go down with it)
        const float bottom = sy_pop - m.scissor_half_h;
        const float top = sy_pop + m.scissor_half_h;
        // the rectangles are made for the game's box: a layer drawn over the whole window (fit mode) maps them onto the box
        int rx = viewport[0], ry = viewport[1], rw = viewport[2], rh = viewport[3];
        if (g_render.screen_fit && !is_perspective && IsFullWindowLayer(cam.flag.c_str())) GameBox(rx, ry, rw, rh);
        int x = rx + (int)std::floor((left * 0.5f + 0.5f) * rw);
        const int lift = 0;
        const int y = ry + (int)std::floor((bottom * 0.5f + 0.5f) * rh) + lift;
        int x2 = rx + (int)std::ceil((right * 0.5f + 0.5f) * rw);
        if (mid_pin && !in_side(m) && !is_dim_quad(m)) { int bx, by, bw, bh; GameBox(bx, by, bw, bh); x = std::max(x, bx); x2 = std::min(x2, bx + bw); }   // the rest of the layer stays in the box
        const int y2 = ry + (int)std::ceil((top * 0.5f + 0.5f) * rh) + lift;
        glEnable(GL_SCISSOR_TEST);
        {   // (a rectangle partly outside the window is cut to it: the phone's GL layer ignores one whose origin is negative, and the clip of the previous
            // rectangle stays: the first row of a list was cut off for good after the page had slid in)
            int cx = std::max(0, x), cy = std::max(0, y), cx2 = std::max(cx, x2), cy2 = std::max(cy, y2);
            glScissor(cx, cy, cx2 - cx, cy2 - cy);
        }
    } else if (mid_pin && !in_side(m) && !is_dim_quad(m)) {   // the rest of the layer stays in the box
        int bx, by, bw, bh; GameBox(bx, by, bw, bh);
        glEnable(GL_SCISSOR_TEST);
        glScissor(bx, g_render.area_y, bw, g_render.window_h);
    } else {
        glDisable(GL_SCISSOR_TEST);
    }

    if (tex != 0) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, tex);
    } else {
        glDisable(GL_TEXTURE_2D);
    }

    float draw_col[4] = { m.r, m.g, m.b, m.a };
    if (!is_perspective && !m.is_font) {
        draw_col[0] *= m.amb[0]; draw_col[1] *= m.amb[1]; draw_col[2] *= m.amb[2]; draw_col[3] *= m.amb[3];
    }
    if (m.has_tint && !m.is_font) {
        draw_col[0] *= m.tint[0]; draw_col[1] *= m.tint[1]; draw_col[2] *= m.tint[2];
    }
    glColor4f(draw_col[0], draw_col[1], draw_col[2], draw_col[3]);

    // Material render state from the .jsm description (blend factors, depth state)
    const MaterialInfo* draw_mat = m.is_font ? nullptr : MaterialManager_Get(m.material);
    bool mat_state_applied = false;
    if (draw_mat) {
        if (draw_mat->has_blend) {
            unsigned src_f = draw_mat->blend_src;
            // The vortex shaders blend with the framebuffer destination alpha (front-to-back
            // compositing); there is no destination alpha here, so use source alpha (additive).
            if (src_f == GL_DST_ALPHA) src_f = GL_SRC_ALPHA;
            glBlendFunc(src_f, draw_mat->blend_dst);
            mat_state_applied = true;
        }
        if (draw_mat->depth_write_set) { glDepthMask(draw_mat->depth_write ? GL_TRUE : GL_FALSE); mat_state_applied = true; }
        if (is_perspective && draw_mat->depth_func == "Always") { glDisable(GL_DEPTH_TEST); mat_state_applied = true; }
    }

    // The loading screen's picture covers the whole window (and with it the HUD layers, which are drawn over the window)
    struct CoverScope {
        bool on = false;
        int bx = 0, by = 0, bw = 0, bh = 0;
        ~CoverScope() {
            if (!on) return;
            glMatrixMode(GL_PROJECTION);
            glPopMatrix();
            glMatrixMode(GL_MODELVIEW);
            glViewport(bx, by, bw, bh);
        }
    } cover_scope;
    float cover_scale = 1.0f;
    // (the pages keep their size and place: they end at the bottom of the game's box)
    const float page_bg_extend = 0.0f;
    if (g_render.screen_fit && !is_perspective && !m.is_font && (m.texture == "POP_LOADING_Background" || m.entity_id == "RewindBarGradeBlack" || m.entity_id == "TransparentBg" || m.texture == "RewindBarGradeBlack" || m.texture == "TransparentBg") && !IsFullWindowLayer(cam.flag.c_str())) {
        float ew, eh;
        WindowOverBox(ew, eh);
        if (ew > 1.001f || eh > 1.001f) {
            { GLint vpn[4]; glGetIntegerv(GL_VIEWPORT, vpn); cover_scope.bx = vpn[0]; cover_scope.by = vpn[1]; cover_scope.bw = vpn[2]; cover_scope.bh = vpn[3]; }   // (back to the layer's own viewport)
            glViewport(g_render.area_x, g_render.area_y, g_render.window_w, g_render.window_h);
            glMatrixMode(GL_PROJECTION);
            glPushMatrix();
            glLoadIdentity();
            const float chw = cam.ortho_w * 0.5f * ew, chh = cam.ortho_h * 0.5f * eh;
            glOrtho(-chw, chw, -chh, chh, -100.0f, 100.0f);
            glMatrixMode(GL_MODELVIEW);
            cover_scope.on = true;
            cover_scale = std::max(1.0f, std::max(2.0f * chw / std::max(m.sx, 0.001f), 2.0f * chh / std::max(m.sz, 0.001f)));
        }
    }

    // The page layer is drawn over the whole window (pages rise from its bottom edge): what it parks above the top of the game's box (centre beyond the top edge) stays unseen
    if (g_render.screen_fit && !is_perspective && cam.flag == "CommonMiddleLayer" && (m.pz - cam.pz) > cam.ortho_h * 0.5f) return;   // (texts too: the labels of the settings list wait there with a placeholder text)

    glPushMatrix();
    bool is_skybox = (m.mesh_name == "skybox");
    if (is_skybox) {
        glTranslatef(cam.px, cam.py, cam.pz);
    } else if (page_bg_extend > 0.0f) {
        glTranslatef(m.px, m.py, m.pz - page_bg_extend * 0.5f);   // the bottom edge goes down, the top edge stays
    } else if (g_render.screen_fit && !is_perspective && Renderer_IsHudLayer(cam.flag.c_str())) {
        const float half_h = cam.ortho_h * 0.5f;   // the widget's height moves as the HUD layout (and its touch test) expect
        float anchor = m.pz, anchor_x = m.px;
        bool anchored = false, icon_label = false;
        if (!m.parent_id.empty()) {
            auto it = hud_anchor.find(m.parent_id);
            if (it != hud_anchor.end() && std::fabs(it->second - m.pz) < 0.6f) { anchor = it->second; anchored = true; auto ax = hud_anchor_x.find(m.parent_id); if (ax != hud_anchor_x.end()) anchor_x = ax->second; }
        }
        if (!anchored && m.is_font && m.parent_id == "Perfect") {   // (the "PERFECT STREAK" label goes with the kill streak banner (the crossed swords) it is under, as the shift of the HUD moves that: the same gap on every screen)
            auto cb = hud_anchor.find("CombatBanner");
            if (cb != hud_anchor.end()) { anchor = cb->second; anchored = true; icon_label = true; auto ax = hud_anchor_x.find("CombatBanner"); if (ax != hud_anchor_x.end()) anchor_x = ax->second; }
        }
        const bool on_popup = popup_hull.on && m.px >= popup_hull.x0 - 0.05f && m.px <= popup_hull.x1 + 0.05f && m.pz >= popup_hull.z0 - 0.05f && m.pz <= popup_hull.z1 + 0.05f;
        if (!anchored && m.is_font && !g_render.popup_ramp && !on_popup && m.parent_id != "Perfect") {   // (the "PERFECT STREAK" label stays where it is: it took the kill streak icon, the banner or nothing for its icon as these came and went, and jumped between them)   // a label hangs right below its icon (not in a popup: its texts stay with the panel)
            float best = 0.6f;
            for (const auto& ic : hud_icons) {
                const float dz = ic.z - m.pz;
                if (dz > 0.05f && dz < best && std::fabs(ic.x - m.px) < 0.3f) { best = dz; anchor = ic.z; anchor_x = ic.x; icon_label = true; }
            }
        }
        const float mapped = HudMap((anchor - cam.pz) / half_h, cam.flag.c_str()) * half_h + cam.pz;
        float extra_dz = 0.0f;   // Weekly Hunt (its icon and label) sits a little lower than the stack the same shift would make
        {
            auto w = hud_anchor.find("WeeklyHuntIcon");
            if (w != hud_anchor.end() && HudExtra() > 0.0f && cam.flag == "CommonLayer" && std::fabs(anchor - w->second) < 0.005f) extra_dz = kWeeklyHuntDrop;
        }
        // sideways: by the place of the widget's anchor (its parent / the icon above a label), so that its parts keep together
        const float ybox = (anchor - cam.pz) / half_h;
        const float half_w = cam.ortho_w * 0.5f;
        const float axrel = anchor_x - cam.px;
        const bool top_bar_count = cam.flag != "GamePage" && ybox > 0.85f && (IsTopBarCount(m.entity_id) || (m.is_font && IsTopBarCount(m.parent_id)));
        const bool in_popup = on_popup && !icon_label;
        const float dx = top_bar_count ? HudExtraX() * half_w                      // the top bar's counts: the right edge, as a group
                       : in_popup ? 0.0f                                           // a popup's parts stay together
                                  : (HudMapX(axrel / half_w, ybox, CentreBottom(cam.flag.c_str())) - axrel / half_w) * half_w;
        glTranslatef(m.px + dx, m.py, m.pz + (mapped - anchor) + extra_dz);
    } else {
        // (the side menu: the whole body to the left edge; a popup page: all its parts down to the bottom edge)
        const float dz_popup = (popup_page && !in_side(m) && !is_dim_mesh(m)) ? -HudExtra() * cam.ortho_h * 0.5f : 0.0f;
        glTranslatef(mid_pin && in_side(m) ? m.px - HudExtraX() * cam.ortho_w * 0.5f : m.px, m.py, m.pz + dz_popup);
    }
    // The dark strip behind the run's quest text (the top of the HUD) is as wide as the game's box: on a wider window it is stretched sideways to the
    // area's width (it is a plain fade, so only its width changes)
    if (g_render.screen_fit && !is_perspective && cam.flag == "GamePage" && m.entity_id == "HUDBlack") { float ew, eh; WindowOverBox(ew, eh); if (ew > 1.001f) glScalef(ew, 1.0f, 1.0f); }
    float rot_m[16];
    quat_to_gl_matrix(m.qx, m.qy, m.qz, m.qw, rot_m);
    glMultMatrixf(rot_m);
    if (cover_scale != 1.0f) glScalef(cover_scale, 1.0f, cover_scale);
    if (is_dim_quad(m)) { float ew, eh; WindowOverBox(ew, eh); const float c = std::max(ew, eh); glScalef(c, 1.0f, c); }   // (uniform: it only has to cover)
    // The vortex behind the fortune cards is a stack of rings that only reaches the box's width: on a wider (or taller) window the black shows at the
    // corners, so the rings are scaled up (all of them by the same factor, around their centre) until they cover the whole area.
    if (g_render.screen_fit && m.vortex_part) {
        bool fortune = false;
        for (const auto& f : m.vis_flags) if (f == "FortuneCardScene" || f == "FortuneCardScene1") fortune = true;
        if (fortune) { float ew, eh; WindowOverBox(ew, eh); const float c = std::pow(std::max(ew, eh), 0.75f); if (c > 1.001f) glScalef(c, 1.0f, c); }   // (the rings are squares a little larger than the box: this much of the width ratio reaches the corners)
    }
    if (page_bg_extend > 0.0f) glScalef(1.0f, 1.0f, (m.sz + page_bg_extend) / m.sz);
    const bool is_font = m.is_font;
    // GUI text meshes are laid out in a normalized [-0.5, 0.5] box; the
    // original FreeType mesh spans [-1, 1] (GUI ortho width is 2 units
    // for 640 px), so layout scale needs a factor of 2.  World-space
    // texts (pixel-unit meshes) use the entity Scale as-is.
    const float render_scale = (is_font && geom && geom->text_mode == 1) ? 2.0f : 1.0f;
    // World-space texts of the game scene (tutorial hints, "MARKET STREETS / 530 BC") stand
    // upright on the floor (bottom aligned) and are depth tested against the world.
    bool world_scene_text = false;
    if (is_font && is_perspective) {
        for (const auto& f : m.vis_flags) if (f == "DefaultScene") { world_scene_text = true; break; }
    }
    // The tutorial arrows ("swipe left / right", ArrowEntityLeft / Right ...) are flat sprites standing in the
    // level: they follow its bend and twist like the texts do.
    const bool world_scene_sprite = is_perspective && !is_font && m.mesh_name == "sprite" &&
                                    cam.flag != "QuestMapLayer" &&
                                    (m.class_name.find("Arrow") != std::string::npos || m.class_name == "CoinPoolGlow");
    // The arrow images are authored for the opposite handedness (ArrowEntityLeft carries the "Right" arrow): mirrored
    // across the arrow's own horizontal axis they point the way the swipe goes, whatever the roll the script gives them.
    const float arrow_flip = (world_scene_sprite && m.class_name.find("Arrow") != std::string::npos) ? -1.0f : 1.0f;
    glScalef(m.sx * render_scale * arrow_flip, m.sy, m.sz * render_scale);

    const GLShaderProgram* glsl_prog = nullptr;
    if (geom && is_perspective && !is_font && !(m.mesh_name == "sprite") && draw_mat && !draw_mat->shader.empty()) {
        glsl_prog = GLShaders_Get(draw_mat->shader);
    }
    static const bool list_meshes_env = Diag_Getenv("TIMERUN_LIST_MESHES") != nullptr;
    if (list_meshes_env && is_perspective) {
        static std::set<std::string> listed_all;
        const std::string key = cam.flag + " | " + m.class_name + " | mesh=" + m.mesh_name + " | tex=" + m.texture +
                                " | shader=" + (draw_mat ? draw_mat->shader : std::string("-"));
        if (listed_all.insert(key).second) {
            std::cout << "[MESH] " << key << std::endl;
            static const char* dump_uv_env = Diag_Getenv("TIMERUN_DUMP_UV");
            if (geom && dump_uv_env && m.mesh_name == dump_uv_env) {
                int tris = 0, wide = 0;
                for (const auto& sub : geom->submeshes) {
                    for (size_t ii = 0; ii + 2 < sub.indices.size(); ii += 3) {
                        const auto& a = sub.vertices[sub.indices[ii]]; const auto& b = sub.vertices[sub.indices[ii + 1]]; const auto& c = sub.vertices[sub.indices[ii + 2]];
                        const float su = std::max({ a.u, b.u, c.u }) - std::min({ a.u, b.u, c.u });
                        const float sv = std::max({ a.v, b.v, c.v }) - std::min({ a.v, b.v, c.v });
                        ++tris; if (su > 8.0f || sv > 8.0f) { ++wide; if (wide <= 6) std::cout << "[UV]   wide tri uv (" << a.u << "," << a.v << ") (" << b.u << "," << b.v << ") (" << c.u << "," << c.v << ") pos (" << a.x << "," << a.y << "," << a.z << ") (" << b.x << "," << b.y << "," << b.z << ")" << std::endl; }
                    }
                }
                std::cout << "[UV] triangles=" << tris << " with a UV span > 8: " << wide << std::endl;
                // vertices grouped by the dominant axis of their normal
                for (int axis = 0; axis < 3; ++axis) for (int sign = -1; sign <= 1; sign += 2) {
                    float u0 = 1e9f, u1 = -1e9f, v0 = 1e9f, v1 = -1e9f; int n = 0;
                    for (const auto& sub : geom->submeshes) for (const auto& v : sub.vertices) {
                        const float a[3] = { v.nx, v.ny, v.nz };
                        const float ab[3] = { std::fabs(v.nx), std::fabs(v.ny), std::fabs(v.nz) };
                        if (ab[axis] < 0.7f || (a[axis] > 0) != (sign > 0)) continue;
                        ++n; u0 = std::min(u0, v.u); u1 = std::max(u1, v.u); v0 = std::min(v0, v.v); v1 = std::max(v1, v.v);
                    }
                    if (n) std::cout << "[UV] normal " << (sign > 0 ? "+" : "-") << "xyz"[axis] << " verts=" << n << " u=[" << u0 << ".." << u1 << "] v=[" << v0 << ".." << v1 << "]" << std::endl;
                }
            }
            if (geom) {
                for (size_t si = 0; si < geom->submeshes.size(); ++si) {
                    float u0 = 1e9f, u1 = -1e9f, v0 = 1e9f, v1 = -1e9f;
                    for (const auto& v : geom->submeshes[si].vertices) { u0 = std::min(u0, v.u); u1 = std::max(u1, v.u); v0 = std::min(v0, v.v); v1 = std::max(v1, v.v); }
                    std::cout << "[MESH]    submesh " << si << " verts=" << geom->submeshes[si].vertices.size() << " uv=[" << u0 << ".." << u1 << "] x [" << v0 << ".." << v1 << "]" << std::endl;
                }
            }
        }
    }
    static const bool list_bend_env = Diag_Getenv("TIMERUN_LIST_BEND") != nullptr;   // (debug aid: which shaders of the world meshes have the bend and twist parameters)
    if (list_bend_env && is_perspective && geom && glsl_prog) {
        static std::set<std::string> listed;
        bool bend = false, twist = false;
        for (const auto& u : glsl_prog->uniforms) { if (u.name.find("Bend") != std::string::npos) bend = true; if (u.name.find("Twist") != std::string::npos) twist = true; }
        const std::string key = draw_mat->shader + " | class=" + m.class_name + " | bend=" + (bend ? "yes" : "NO") + " twist=" + (twist ? "yes" : "NO");
        if (listed.insert(key).second) std::cout << "[BEND] " << cam.flag << " | " << key << " | mesh=" << m.mesh_name << std::endl;
    }
    static const bool list_unbent_env = Diag_Getenv("TIMERUN_LIST_UNBENT") != nullptr;
    if (list_unbent_env && is_perspective && !(geom && glsl_prog)) {
        static std::set<std::string> listed;
        const std::string key = cam.flag + " | " + m.class_name + " | parent=" + m.parent_class + " | mesh=" + m.mesh_name +
                                " | tex=" + m.texture + " | font=" + (is_font ? "1" : "0") + " | text=" + (world_scene_text ? "1" : "0") +
                                " | sprite=" + (world_scene_sprite ? "1" : "0");
        if (listed.insert(key).second) std::cout << "[UNBENT] " << key << std::endl;
    }
    const bool quest_fixed = ((cam.flag == "QuestMapLayer") && !(geom && glsl_prog) && quest_bend_begin(L)) ||
                             (world_scene_text && geom && world_bend_begin(L)) ||
                             (world_scene_sprite && world_bend_begin(L));
    if (geom && glsl_prog) {
        GlslDrawContext gctx;
        gctx.cam_pos[0] = cam.px; gctx.cam_pos[1] = cam.py; gctx.cam_pos[2] = cam.pz;
        glPushMatrix();
        glLoadIdentity();
        if (is_skybox) glTranslatef(cam.px, cam.py, cam.pz); else glTranslatef(m.px, m.py, m.pz);
        glMultMatrixf(rot_m);
        glScalef(m.sx, m.sy, m.sz);
        glGetFloatv(GL_MODELVIEW_MATRIX, gctx.world);
        glPopMatrix();
        draw_geometry_glsl(L, m, *geom, *glsl_prog, *draw_mat, tex, gctx);
    } else if (geom) {
        // The source Quest Map shader edits post-projection vertices.
        // Its parameters are authored for the original GLES matrix
        // precision and can place the full mesh outside a desktop
        // compatibility-context clip volume.  Keep the normal geometry
        // path until this is implemented with a real shader program.
        const bool bend_quest_map = false;
        // Soft decals (PakSprite, e.g. the shop character ground shadows) are
        // alpha-blended in the original and must not write depth, otherwise
        // they hide geometry behind/below them (clipped shop name text).
        const bool is_decal = (m.mesh_name == "sprite");
        if (is_skybox || is_font || is_decal || bend_quest_map) {
            glDisable(GL_LIGHTING);
            glDepthMask(GL_FALSE);
        }
        // 3D text uses DepthFunc = "Always" (see PakGUIText2D / PakGeeaText).
        // (the fortune card texts say DepthFunc = "Less": they are hidden behind a card that is turned away)
        if (is_font && is_perspective && !world_scene_text && !m.fortune_text) glDisable(GL_DEPTH_TEST);
        auto draw_submeshes = [&]() {
            for (const auto& sub : geom->submeshes) {
                if (sub.display_list != 0) {
                    glCallList(sub.display_list);
                } else {
                    GLuint dl = glGenLists(1);
                    if (dl != 0) {
                        glNewList(dl, GL_COMPILE_AND_EXECUTE);
                        glBegin(GL_TRIANGLES);
                        for (uint32_t idx : sub.indices) {
                            if (idx < sub.vertices.size()) {
                                const auto& v = sub.vertices[idx];
                                glTexCoord2f(v.u, v.v);
                                glNormal3f(v.nx, v.ny, v.nz);
                                glVertex3f(v.x, v.y, v.z);
                            }
                        }
                        glEnd();
                        glEndList();
                        const_cast<GeometrySubMesh&>(sub).display_list = dl;
                    } else {
                        glBegin(GL_TRIANGLES);
                        for (uint32_t idx : sub.indices) {
                            if (idx < sub.vertices.size()) {
                                const auto& v = sub.vertices[idx];
                                glTexCoord2f(v.u, v.v);
                                glNormal3f(v.nx, v.ny, v.nz);
                                glVertex3f(v.x, v.y, v.z);
                            }
                        }
                        glEnd();
                    }
                }
            }
        };
        if (bend_quest_map) {
            draw_bent_geometry(*geom, quest_bend, quest_bend_pivot, quest_twist);
        } else if (is_font) {
            // Emulates FontSimpleAlpha / FontOutlinedAlpha: an outline
            // pass (dilated glyph mask) under the inner-fill pass.
            float inner[4] = { m.r, m.g, m.b, m.a };
            if (m.font_has_inner) {
                inner[0] = m.font_inner[0]; inner[1] = m.font_inner[1];
                inner[2] = m.font_inner[2]; inner[3] = m.font_inner[3] * m.a;
            }
            if (m.font_outlined) {
                // (diagnostic: a text whose outline colour differs from the first one seen for its class, e.g. the blue glow of the "SHOP" label)
                {
                    static std::map<std::string, std::array<float, 3>> class_outline;
                    static std::set<std::string> reported;
                    const std::string cls = m.parent_class.empty() ? m.class_name : m.parent_class;
                    auto it = class_outline.find(cls);
                    if (it == class_outline.end()) class_outline[cls] = { m.font_outline[0], m.font_outline[1], m.font_outline[2] };
                    else if ((std::fabs(it->second[0] - m.font_outline[0]) + std::fabs(it->second[1] - m.font_outline[1]) + std::fabs(it->second[2] - m.font_outline[2])) > 0.05f &&
                             reported.insert(cls + "/" + m.parent_id).second)
                        std::cout << "[TEXTSTYLE] " << cls << " " << m.parent_id << " outline (" << m.font_outline[0] << "," << m.font_outline[1] << "," << m.font_outline[2]
                                  << ") differs from the first seen (" << it->second[0] << "," << it->second[1] << "," << it->second[2] << ")" << std::endl;
                }
                GLuint outer_tex = TextureManager_GetTexture(m.texture + "_outer");
                if (outer_tex != 0) {
                    glBindTexture(GL_TEXTURE_2D, outer_tex);
                    glColor4f(m.font_outline[0], m.font_outline[1], m.font_outline[2], m.font_outline[3] * m.a);
                    draw_submeshes();
                    glBindTexture(GL_TEXTURE_2D, tex);
                }
            }
            glColor4f(inner[0], inner[1], inner[2], inner[3]);
            draw_submeshes();
        } else {
            draw_submeshes();
        }
        if (is_skybox || is_font || is_decal || bend_quest_map) {
            if (is_perspective) {
                glEnable(GL_LIGHTING);
            }
            glDepthMask(GL_TRUE);
        }
        if (is_font && is_perspective) glEnable(GL_DEPTH_TEST);
    } else if (!m.batched_quads.empty()) {
        glBegin(GL_QUADS);
        for (const auto& sq : m.batched_quads) {
            float u0 = 0.0f, v0 = 1.0f, u1 = 1.0f, v1 = 1.0f, u2 = 1.0f, v2 = 0.0f, u3 = 0.0f, v3 = 0.0f;
            float dummy_z;
            if (sq.has_uv_transform) {
                sq.uv_transform.transform(0.0f, 1.0f, 0.0f, u0, v0, dummy_z);
                sq.uv_transform.transform(1.0f, 1.0f, 0.0f, u1, v1, dummy_z);
                sq.uv_transform.transform(1.0f, 0.0f, 0.0f, u2, v2, dummy_z);
                sq.uv_transform.transform(0.0f, 0.0f, 0.0f, u3, v3, dummy_z);
            }
            float p0x, p0y, p0z, p1x, p1y, p1z, p2x, p2y, p2z, p3x, p3y, p3z;
            // Top-left: (-0.5, 0, 0.5) -> (u0, v0)
            sq.transform.transform(-0.5f, 0.0f,  0.5f, p0x, p0y, p0z);
            // Top-right: (0.5, 0, 0.5) -> (u1, v1)
            sq.transform.transform( 0.5f, 0.0f,  0.5f, p1x, p1y, p1z);
            // Bottom-right: (0.5, 0, -0.5) -> (u2, v2)
            sq.transform.transform( 0.5f, 0.0f, -0.5f, p2x, p2y, p2z);
            // Bottom-left: (-0.5, 0, -0.5) -> (u3, v3)
            sq.transform.transform(-0.5f, 0.0f, -0.5f, p3x, p3y, p3z);

            glTexCoord2f(u0, v0); glVertex3f(p0x, p0y, p0z);
            glTexCoord2f(u1, v1); glVertex3f(p1x, p1y, p1z);
            glTexCoord2f(u2, v2); glVertex3f(p2x, p2y, p2z);
            glTexCoord2f(u3, v3); glVertex3f(p3x, p3y, p3z);
        }
        glEnd();
    } else if (m.mesh_name != "box") {
        // (a particle emitter entity names the mesh "box", which has no geometry: its particles are drawn by Particles_Render,
        // and the unit quad below made the Prince's scarf emitter show as a big square of its texture at the start of a run)
        float u0 = 0.0f, v0 = 1.0f, u1 = 1.0f, v1 = 1.0f, u2 = 1.0f, v2 = 0.0f, u3 = 0.0f, v3 = 0.0f;
        float dummy_z;
        if (m.has_tex_transform) {
            m.tex_transform.transform(0.0f, 1.0f, 0.0f, u0, v0, dummy_z);
            m.tex_transform.transform(1.0f, 1.0f, 0.0f, u1, v1, dummy_z);
            m.tex_transform.transform(1.0f, 0.0f, 0.0f, u2, v2, dummy_z);
            m.tex_transform.transform(0.0f, 0.0f, 0.0f, u3, v3, dummy_z);
        }

        // PakSprite decals (e.g. shop ground shadows) are alpha-blended, unlit and must not write depth.
        const bool decal_quad = is_perspective && m.mesh_name == "sprite";
        if (decal_quad && g_render.sky_clear && m.texture.find("skydome_Victory") != std::string::npos) {   // (where the backdrop's corners are on the screen)
            float mv[16], pr[16];
            glGetFloatv(GL_MODELVIEW_MATRIX, mv);
            glGetFloatv(GL_PROJECTION_MATRIX, pr);
            const float cx[4] = { -0.5f, 0.5f, 0.5f, -0.5f }, cz[4] = { 0.5f, 0.5f, -0.5f, -0.5f };
            // The backdrop is a flat picture that is made to cover the window: it is moved up (a tall window shows more above than the picture reaches) and,
            // where that is not enough, zoomed about its centre (a wide window shows more at the sides than its slanted edges reach).  The least zoom
            // that works, and for it the least move.
            auto corners = [&](float zoom, float dz, float out[4][2]) {
                for (int k = 0; k < 4; ++k) {
                    const RenderVec4 clip = multiply_gl_matrix(pr, multiply_gl_matrix(mv, { cx[k] * zoom, 0.0f, cz[k] * zoom + dz, 1.0f }));
                    if (clip.w < 0.01f) return false;
                    out[k][0] = clip.x / clip.w; out[k][1] = clip.y / clip.w;
                }
                return true;
            };
            auto edge_x_at = [](const float q[4][2], int a, int b, float y) {   // x of the edge from corner a to corner b at height y
                const float dy = q[b][1] - q[a][1];
                return std::fabs(dy) < 1e-5f ? q[a][0] : q[a][0] + (q[b][0] - q[a][0]) * (y - q[a][1]) / dy;
            };
            auto edge_y_at = [](const float q[4][2], int a, int b, float x) {   // y of the edge from corner a to corner b at x
                const float dx = q[b][0] - q[a][0];
                return std::fabs(dx) < 1e-5f ? q[a][1] : q[a][1] + (q[b][1] - q[a][1]) * (x - q[a][0]) / dx;
            };
            auto covers = [&](const float q[4][2]) {
                return edge_x_at(q, 3, 0, 1.0f) <= -1.0f && edge_x_at(q, 3, 0, -1.0f) <= -1.0f &&      // the left edge (bottom left -> top left)
                       edge_x_at(q, 2, 1, 1.0f) >= 1.0f && edge_x_at(q, 2, 1, -1.0f) >= 1.0f &&        // the right edge
                       edge_y_at(q, 0, 1, -1.0f) >= 1.0f && edge_y_at(q, 0, 1, 1.0f) >= 1.0f &&        // the top edge
                       edge_y_at(q, 3, 2, -1.0f) <= -1.0f && edge_y_at(q, 3, 2, 1.0f) <= -1.0f;        // the bottom edge
            };
            float zoom = 1.0f, shift = 0.0f;
            float q[4][2];
            bool ok = corners(1.0f, 0.0f, q), found = false;
            for (float z = 1.0f; ok && z < 3.0f && !found; z += 0.02f) {
                for (float d = 0.0f; d < 0.7f; d += 0.01f) {
                    float c[4][2];
                    if (!corners(z, d, c)) break;
                    if (covers(c)) { zoom = z; shift = d; found = true; for (int k = 0; k < 4; ++k) { q[k][0] = c[k][0]; q[k][1] = c[k][1]; } break; }
                    // (moving up further only loses the bottom: stop when that edge has left the window's bottom)
                    if (edge_y_at(c, 3, 2, -1.0f) > -1.0f || edge_y_at(c, 3, 2, 1.0f) > -1.0f) break;
                }
            }
            if (!found) corners(1.0f, 0.0f, q);
            if (ok) {
                glTranslatef(0.0f, 0.0f, shift);
                glScalef(zoom, 1.0f, zoom);
                for (int k = 0; k < 4; ++k) { g_render.sky_quad[k][0] = q[k][0]; g_render.sky_quad[k][1] = q[k][1]; }
            }
            g_render.sky_covers = found;
            g_render.sky_quad_ok = ok;
        }
        if (decal_quad) {
            glDisable(GL_LIGHTING);
            glDepthMask(GL_FALSE);
        }
        glBegin(GL_QUADS);
        // Top-left: (-0.5, 0, 0.5) -> (u0, v0)
        glTexCoord2f(u0, v0); glVertex3f(-0.5f, 0.0f,  0.5f);
        // Top-right: (0.5, 0, 0.5) -> (u1, v1)
        glTexCoord2f(u1, v1); glVertex3f( 0.5f, 0.0f,  0.5f);
        // Bottom-right: (0.5, 0, -0.5) -> (u2, v2)
        glTexCoord2f(u2, v2); glVertex3f( 0.5f, 0.0f, -0.5f);
        // Bottom-left: (-0.5, 0, -0.5) -> (u3, v3)
        glTexCoord2f(u3, v3); glVertex3f(-0.5f, 0.0f, -0.5f);
        glEnd();
        if (decal_quad) {
            glEnable(GL_LIGHTING);
            glDepthMask(GL_TRUE);
        }
    }

    if (quest_fixed) quest_bend_end();
    if (mat_state_applied) {
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_TRUE);
        if (is_perspective) glEnable(GL_DEPTH_TEST);
    }
    cam_mesh_count++; ++g_perf.drawn;
    glPopMatrix();
}

static void DrawLayerMeshes(SceneFrame& f, CameraPass& p) {
    lua_State* L = f.L;
    auto& cameras = f.cameras; auto& meshes = f.meshes;
    const bool do_diag = f.do_diag;
    RenderVec4& quest_bend = f.quest_bend; RenderVec4& quest_twist = f.quest_twist; float& quest_bend_pivot = f.quest_bend_pivot;
    const bool has_quest_bend = f.has_quest_bend;
    bool& postfx_on = f.postfx_on; bool& postfx_resolved = f.postfx_resolved; bool& sky_fade_done = f.sky_fade_done; bool& sky_sides_done = f.sky_sides_done;
    const size_t last_persp = f.last_persp;
    const CamRenderInfo& cam = p.cam; const size_t c_idx = p.c_idx;
    bool& is_perspective = p.is_perspective;
    float (&cull_view)[16] = p.cull_view; bool& cull_view_ok = p.cull_view_ok;
    bool& mid_pin = p.mid_pin; bool& popup_page = p.popup_page;
    std::string& cam_scene = p.cam_scene; int& cam_mesh_count = p.cam_mesh_count;
    auto& side_particle_rects = p.side_particle_rects;
    bool& has_late = p.has_late; auto& shadow_list = p.shadow_list;
    auto& hud_anchor = p.hud_anchor; auto& hud_anchor_x = p.hud_anchor_x;
    PopupHull& popup_hull = p.popup_hull;
    auto& side_ids = p.side_ids; auto& side_rects = p.side_rects; auto& hud_icons = p.hud_icons;
    auto draw_particles = [&](int particle_phase) { DrawParticlePhase(f, p, particle_phase); };
    auto is_dim_mesh = [&](const MeshRenderInfo& mm) -> bool { return IsDimMesh(f, p, mm); };
    auto is_dim_quad = [&](const MeshRenderInfo& mm) -> bool { return IsDimQuad(f, p, mm); };
    auto in_side = [&](const MeshRenderInfo& mm) -> bool { return InSide(f, p, mm); };
        for (int late_pass = 0; late_pass < 2; ++late_pass) {
        if (late_pass == 1) {
            if (!has_late || !postfx_on) break;
            PERF_POSTFX(PostFX_EndScene()); postfx_on = false; postfx_resolved = true;
            glClear(GL_DEPTH_BUFFER_BIT);
        } else {
            draw_particles(0); // "Opaque" group effects go under the models
        }
        for (int phase = 0; phase < 2; ++phase) {
        for (const auto& m : meshes) {
            DrawMesh(f, p, m, phase, late_pass);
        }

        if (late_pass == 0) draw_particles(phase == 0 ? 1 : 2);
        } // phase
        if (late_pass == 0 && !shadow_list.empty()) {
            const float cp[3] = { cam.px, cam.py, cam.pz };
            draw_shadow_volumes(L, shadow_list, cp);
        }
        } // late_pass

}

// The last stage: the weapon markers (TIMERUN_WEAPON_MARKERS) and the per-camera diagnostics.
static void DrawDebugMarkers(SceneFrame& f, CameraPass& p) {
    lua_State* L = f.L;
    auto& cameras = f.cameras; auto& meshes = f.meshes;
    const bool do_diag = f.do_diag;
    RenderVec4& quest_bend = f.quest_bend; RenderVec4& quest_twist = f.quest_twist; float& quest_bend_pivot = f.quest_bend_pivot;
    const bool has_quest_bend = f.has_quest_bend;
    bool& postfx_on = f.postfx_on; bool& postfx_resolved = f.postfx_resolved; bool& sky_fade_done = f.sky_fade_done; bool& sky_sides_done = f.sky_sides_done;
    const size_t last_persp = f.last_persp;
    const CamRenderInfo& cam = p.cam; const size_t c_idx = p.c_idx;
    bool& is_perspective = p.is_perspective;
    float (&cull_view)[16] = p.cull_view; bool& cull_view_ok = p.cull_view_ok;
    bool& mid_pin = p.mid_pin; bool& popup_page = p.popup_page;
    std::string& cam_scene = p.cam_scene; int& cam_mesh_count = p.cam_mesh_count;
    auto& side_particle_rects = p.side_particle_rects;
    bool& has_late = p.has_late; auto& shadow_list = p.shadow_list;
    auto& hud_anchor = p.hud_anchor; auto& hud_anchor_x = p.hud_anchor_x;
    PopupHull& popup_hull = p.popup_hull;
    auto& side_ids = p.side_ids; auto& side_rects = p.side_rects; auto& hud_icons = p.hud_icons;
        // Debug aid (TIMERUN_WEAPON_MARKERS=1): small crosses at the points the weapon is placed from (see __WeaponMarkers in 01_edge_anim.lua):
        // green = the hand bone, red = the weapon's origin, blue = the weapon's second joint (the blade), white = the Prince's own position
        if (is_perspective && cam.flag == "DefaultScene") {
            static const bool markers = Diag_Getenv("TIMERUN_WEAPON_MARKERS") != nullptr;
            lua_getglobal(L, "__WeaponMarkers");
            if (markers && lua_isfunction(L, -1) && lua_pcall(L, 0, 1, 0) == 0 && lua_istable(L, -1)) {
                const int n = (int)lua_objlen(L, -1);
                glPushAttrib(GL_ENABLE_BIT | GL_LINE_BIT | GL_CURRENT_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                GLShaders_Use(0);
                glDisable(GL_LIGHTING); glDisable(GL_TEXTURE_2D); glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST);
                glLineWidth(3.0f);
                glBegin(GL_LINES);
                for (int i = 1; i + 5 <= n; i += 6) {
                    float v[6];
                    for (int k = 0; k < 6; ++k) { lua_rawgeti(L, -1, i + k); v[k] = (float)lua_tonumber(L, -1); lua_pop(L, 1); }
                    const float r = 0.05f;
                    glColor3f(v[3], v[4], v[5]);
                    glVertex3f(v[0] - r, v[1], v[2]); glVertex3f(v[0] + r, v[1], v[2]);
                    glVertex3f(v[0], v[1] - r, v[2]); glVertex3f(v[0], v[1] + r, v[2]);
                    glVertex3f(v[0], v[1], v[2] - r); glVertex3f(v[0], v[1], v[2] + r);
                }
                glEnd();
                glPopAttrib();
            }
            lua_settop(L, lua_gettop(L) - 1);
        }

        if (do_diag) {
            std::cout << "  [CAM PASS " << c_idx << "] flag=" << cam.flag << " prio=" << cam.priority
                      << " proj=" << cam.proj
                      << " pos=(" << cam.px << "," << cam.py << "," << cam.pz << ")"
                      << " rot=(" << cam.qx << "," << cam.qy << "," << cam.qz << "," << cam.qw << ")"
                      << " -> drawn: " << cam_mesh_count << " meshes" << std::endl;
        }
}

// One camera of the scene.
static void RenderCamera(SceneFrame& f, size_t c_idx) {
    const auto& cam = f.cameras[c_idx];
    CameraPass p(cam, c_idx);
    p.is_perspective = (cam.proj != "Orthographic");
    PerfCamTimer perf_cam_timer(p.is_perspective ? &g_perf.scene3d_ms : &g_perf.gui_ms);
    if (!BeginCameraPass(f, p)) return;
    PrepareLayer(f, p);
    DrawLayerMeshes(f, p);
    DrawDebugMarkers(f, p);
}

void Renderer_RenderScene(lua_State* L) {
    RenderProfileScope rprof_scope;
    if (!L) return;
    const auto perf_t_start = std::chrono::steady_clock::now();
    {   // (once: what the frames below ran on)
        static bool told = false;
        if (!told) {
            told = true;
            const char* r = (const char*)glGetString(GL_RENDERER); const char* v = (const char*)glGetString(GL_VENDOR); const char* ver = (const char*)glGetString(GL_VERSION);
            std::cout << "[PERF] device: " << (r ? r : "?") << " | " << (v ? v : "?") << " | " << (ver ? ver : "?") << " | window " << g_render.real_w << "x" << g_render.real_h << std::endl;
        }
    }

#if TIMERUN_DEBUG
    static int s_frame_diag = 0;
    bool do_diag = (s_frame_diag++ % 30 == 0);
#else
    constexpr bool do_diag = false;
#endif

    // 1. Fetch Cameras
    std::vector<CamRenderInfo> cameras;
    if (!GatherCameras(L, cameras, do_diag)) return;

    if (g_render.profile) s_rprof.mark_cams();
    Particles_BeginFrame();
    // 2. Fetch Meshes
    std::vector<MeshRenderInfo> meshes;
    if (!GatherMeshes(L, meshes)) return;

    SortMeshesForDrawing(meshes);

    RenderVec4 quest_bend;
    RenderVec4 quest_twist;
    float quest_bend_pivot = 0.0f;
    const bool has_quest_bend =
        read_shader_vec4(L, "u_BendParameters", quest_bend) &&
        read_shader_float(L, "u_BendPivotDistance", quest_bend_pivot) &&
        read_shader_vec4(L, "u_TwistPosition", quest_twist);

    if (do_diag) {
        std::unordered_map<std::string, int> flag_counts;
        int untex = 0;
        for (const auto& m : meshes) {
            std::string fl = m.vis_flags.empty() ? "(empty)" : m.vis_flags[0];
            flag_counts[fl]++;
            if (m.texture.empty()) untex++;
        }
        std::cout << "[MESH DIAG] Total meshes: " << meshes.size() << " untextured: " << untex << std::endl;
        for (const auto& pair : flag_counts) {
            std::cout << "  Flag: " << pair.first << " count=" << pair.second << std::endl;
        }
    }

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_CULL_FACE);

#ifdef __ANDROID__
    {
        static int dbg_frames = 0;
        if (dbg_frames++ % 600 == 0) {
            int persp = 0;
            for (const auto& c : cameras) if (c.proj != "Orthographic") ++persp;
            std::cout << "[RENDER] frame " << dbg_frames << ": " << meshes.size() << " meshes, " << cameras.size() << " cameras (" << persp << " perspective), viewport " << g_render.window_w << "x" << g_render.window_h << std::endl;
        }
    }
#endif
    bool postfx_on = false, postfx_resolved = false, sky_fade_done = false, sky_sides_done = false;
    size_t last_persp = 0;   // (the camera after which the 3D scene is complete)
    for (size_t i = 0; i < cameras.size(); ++i) if (cameras[i].proj != "Orthographic") last_persp = i;
    if (g_render.profile) s_rprof.mark_gather();
    g_perf.gather_ms = perf_ms(perf_t_start, std::chrono::steady_clock::now());
    g_perf.meshes = (int)meshes.size();
    SceneFrame frame{ L, cameras, meshes, do_diag, quest_bend, quest_twist, quest_bend_pivot, has_quest_bend,
                      postfx_on, postfx_resolved, sky_fade_done, sky_sides_done, last_persp };
    for (size_t c_idx = 0; c_idx < cameras.size(); ++c_idx) RenderCamera(frame, c_idx);
    if (postfx_on) PERF_POSTFX(PostFX_EndScene());

    FinishFrame();
}
