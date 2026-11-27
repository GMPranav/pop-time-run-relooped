// Meshes: loads the game's geometry files ("CG_v": vertex layout, vertices, indices, one or more sub meshes), keeps them in a cache by name,
// and holds the meshes the scripts build themselves (GeometryManager_SetDynamic: the quest map's lines, the text meshes).

#include "geometry_manager.h"
#include "log.h"
#include "vfs.h"
#include "gl_shaders.h"
#include <unordered_map>
#include <fstream>
#include <map>
#include <tuple>
#include <cmath>
#include <vector>
#include <iostream>
#include <cstring>
#include <algorithm>
#include <cctype>
#include <cstdlib>

static std::unordered_map<std::string, GeometryData> s_geom_cache;
static std::unordered_map<std::string, std::string> s_material_to_tex;

static uint32_t get_format_size(uint32_t fmt) {
    static const uint32_t sizes[40] = {
        1, 1, 1, 1, 2, 2, 2, 2, 2, 4,
        2, 2, 2, 2, 4, 4, 4, 4, 4, 8,
        3, 3, 3, 3, 6, 6, 6, 6, 6, 12,
        4, 4, 4, 4, 8, 8, 8, 8, 8, 16
    };
    if (fmt < 40) return sizes[fmt];
    return 4;
}

#ifdef _WIN32
#include <windows.h>
#endif
#include <GL/gl.h>

void GeometryManager_Shutdown() {
    for (auto& pair : s_geom_cache) {
        for (auto& sub : pair.second.submeshes) {
            if (sub.display_list != 0) {
                glDeleteLists(sub.display_list, 1);
                sub.display_list = 0;
            }
        }
    }
    s_geom_cache.clear();
    s_material_to_tex.clear();
}

void GeometryManager_SetDynamic(const std::string& mesh_name, const std::vector<float>& xyz, const std::vector<float>& uv,
                                const std::vector<uint32_t>& indices) {
    if (mesh_name.empty()) return;
    GeometryData& gd = s_geom_cache[mesh_name];
    gd.name = mesh_name;
    gd.dynamic = true;
    for (auto& sub : gd.submeshes) {
        if (sub.display_list != 0) glDeleteLists(sub.display_list, 1);
        if (sub.vbo != 0) GLShaders_DeleteBuffer(sub.vbo);
        if (sub.ibo != 0) GLShaders_DeleteBuffer(sub.ibo);
    }
    gd.submeshes.assign(1, GeometrySubMesh());
    GeometrySubMesh& sub = gd.submeshes[0];
    const size_t n = xyz.size() / 3;
    sub.vertices.resize(n);
    for (size_t i = 0; i < n; ++i) {
        GeometryVertex& v = sub.vertices[i];
        v.x = xyz[i * 3]; v.y = xyz[i * 3 + 1]; v.z = xyz[i * 3 + 2];
        v.nx = 0.0f; v.ny = 0.0f; v.nz = 1.0f;
        // The vertex buffers hold UV / 8 (the mesh shaders multiply by 8); the trail's shader does not.
        v.u = i * 2 + 1 < uv.size() ? uv[i * 2] * 8.0f : 0.0f;
        v.v = i * 2 + 1 < uv.size() ? uv[i * 2 + 1] * 8.0f : 0.0f;
    }
    for (uint32_t ix : indices) if (ix < n) sub.indices.push_back(ix);
}

void GeometryManager_Init() {
    GeometryManager_Shutdown();
}

void GeometryManager_Register(const std::string& mesh_name, GeometryData gd) {
    if (mesh_name.empty()) return;
    s_geom_cache[mesh_name] = std::move(gd);
}

const GeometryData* GeometryManager_Get(const std::string& mesh_name) {
    if (mesh_name.empty()) return nullptr;

    auto it = s_geom_cache.find(mesh_name);
    if (it != s_geom_cache.end()) {
        return it->second.submeshes.empty() ? nullptr : &it->second;
    }

    SlowScope slow_scope("geometry", mesh_name);
    std::string path;
    if (!VFS_FindFile(mesh_name + ".geom_littleendian", path)) {
        if (!VFS_FindFile(mesh_name, path)) {
            if (!VFS_Resolve(mesh_name + ".geom_littleendian", path)) {
                VFS_Resolve(mesh_name, path);
            }
        }
    }
    if (path.empty()) {
        // Mark as empty so we don't repeatedly try to resolve non-existent meshes
        s_geom_cache[mesh_name] = GeometryData{ mesh_name, {} };
        return nullptr;
    }

    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        s_geom_cache[mesh_name] = GeometryData{ mesh_name, {} };
        return nullptr;
    }

    std::streamsize file_size = file.tellg();
    file.seekg(0, std::ios::beg);
    if (file_size < 17) {
        s_geom_cache[mesh_name] = GeometryData{ mesh_name, {} };
        return nullptr;
    }

    std::vector<uint8_t> buf(static_cast<size_t>(file_size));
    if (!file.read(reinterpret_cast<char*>(buf.data()), file_size)) {
        s_geom_cache[mesh_name] = GeometryData{ mesh_name, {} };
        return nullptr;
    }

    if (std::memcmp(buf.data(), "CG_v\0", 5) != 0) {
        s_geom_cache[mesh_name] = GeometryData{ mesh_name, {} };
        return nullptr;
    }

    uint32_t version = 0, num_submeshes = 0;
    std::memcpy(&version, buf.data() + 5, 4);
    std::memcpy(&num_submeshes, buf.data() + 9, 4);

    if (num_submeshes == 0 || num_submeshes > 100) {
        s_geom_cache[mesh_name] = GeometryData{ mesh_name, {} };
        return nullptr;
    }

    GeometryData gd;
    gd.name = mesh_name;

    size_t pos = 13;
    for (uint32_t s = 0; s < num_submeshes; ++s) {
        if (pos + 4 > buf.size()) break;

        uint32_t num_attr = 0;
        std::memcpy(&num_attr, buf.data() + pos, 4);
        pos += 4;

        if (num_attr > 32 || pos + num_attr * 8 > buf.size()) break;

        int pos_off = -1, pos_fmt = 0;
        int norm_off = -1, norm_fmt = 0;
        int uv_off = -1, uv_fmt = 0;
        int col_off = -1, bi_off = -1, bw_off = -1;
        uint32_t current_attr_off = 0;

        for (uint32_t a = 0; a < num_attr; ++a) {
            uint32_t sem = 0, fmt = 0;
            std::memcpy(&sem, buf.data() + pos, 4);
            std::memcpy(&fmt, buf.data() + pos + 4, 4);
            pos += 8;

            uint32_t sz = get_format_size(fmt);
            if (sem == 0 && pos_off == -1) { pos_off = current_attr_off; pos_fmt = fmt; }
            else if (sem == 1 && norm_off == -1) { norm_off = current_attr_off; norm_fmt = fmt; }
            else if (sem == 5 && uv_off == -1) { uv_off = current_attr_off; uv_fmt = fmt; }
            else if (sem == 4 && col_off == -1 && fmt == 32) { col_off = current_attr_off; }
            else if (sem == 13 && bi_off == -1 && fmt == 30) { bi_off = current_attr_off; }
            else if (sem == 14 && bw_off == -1 && fmt == 32) { bw_off = current_attr_off; }
            current_attr_off += sz;
        }

        if (pos + 16 > buf.size()) break;

        uint32_t v1 = 0, v2 = 0, vcount = 0, vstride = 0;
        std::memcpy(&v1, buf.data() + pos, 4);
        std::memcpy(&v2, buf.data() + pos + 4, 4);
        std::memcpy(&vcount, buf.data() + pos + 8, 4);
        std::memcpy(&vstride, buf.data() + pos + 12, 4);
        pos += 16;

        if (pos + static_cast<size_t>(vcount) * vstride > buf.size()) break;

        GeometrySubMesh submesh;
        submesh.vertices.reserve(vcount);
        submesh.has_color = col_off >= 0;
        submesh.has_blend_indices = bi_off >= 0;
        submesh.has_blend_weights = bw_off >= 0;

        for (uint32_t v = 0; v < vcount; ++v) {
            const uint8_t* vdata = buf.data() + pos + v * vstride;
            GeometryVertex vert{};

            // Position
            if (pos_off >= 0 && pos_fmt == 29) {
                std::memcpy(&vert.x, vdata + pos_off, 12);
            }

            // Normal
            if (norm_off >= 0 && norm_fmt == 33) {
                int8_t nx = static_cast<int8_t>(vdata[norm_off + 0]);
                int8_t ny = static_cast<int8_t>(vdata[norm_off + 1]);
                int8_t nz = static_cast<int8_t>(vdata[norm_off + 2]);
                vert.nx = nx / 127.0f;
                vert.ny = ny / 127.0f;
                vert.nz = nz / 127.0f;
                vert.grey = vdata[norm_off + 3] / 255.0f;
            } else {
                vert.nx = 0.0f; vert.ny = 0.0f; vert.nz = 1.0f;
            }

            // UV
            if (uv_off >= 0) {
                if (uv_fmt == 17) {
                    uint16_t u16 = 0, v16 = 0;
                    std::memcpy(&u16, vdata + uv_off + 0, 2);
                    std::memcpy(&v16, vdata + uv_off + 2, 2);
                    vert.u = u16 / 4096.0f;
                    vert.v = v16 / 4096.0f;
                    // The coin glow's quads carry their corners (-0.5 / +0.5 around the coin) as signed 16-bit values: read as unsigned
                    // they put the quad beside the coin and far too big.  (Other meshes only use these as texture coordinates, where
                    // the wrap is the same thing.)
                    if (mesh_name == "CoinGlow_batched") { vert.u = (int16_t)u16 / 4096.0f; vert.v = (int16_t)v16 / 4096.0f; }
                } else if (uv_fmt == 19) {
                    std::memcpy(&vert.u, vdata + uv_off + 0, 4);
                    std::memcpy(&vert.v, vdata + uv_off + 4, 4);
                }
            }

            if (col_off >= 0) {
                for (int c = 0; c < 4; ++c) vert.color[c] = vdata[col_off + c] / 255.0f;
            }
            if (bi_off >= 0) {
                for (int c = 0; c < 4; ++c) vert.blend_indices[c] = (float)vdata[bi_off + c];
            }
            if (bw_off >= 0) {
                for (int c = 0; c < 4; ++c) vert.blend_weights[c] = vdata[bw_off + c] / 255.0f;
            }

            submesh.vertices.push_back(vert);
        }
        pos += static_cast<size_t>(vcount) * vstride;

        if (pos + 8 > buf.size()) break;

        uint32_t icount = 0, istride = 0;
        std::memcpy(&icount, buf.data() + pos, 4);
        std::memcpy(&istride, buf.data() + pos + 4, 4);
        pos += 8;

        if (pos + static_cast<size_t>(icount) * istride > buf.size()) break;

        submesh.indices.reserve(icount);
        for (uint32_t i = 0; i < icount; ++i) {
            if (istride == 2) {
                uint16_t idx = 0;
                std::memcpy(&idx, buf.data() + pos + i * 2, 2);
                submesh.indices.push_back(idx);
            } else if (istride == 4) {
                uint32_t idx = 0;
                std::memcpy(&idx, buf.data() + pos + i * 4, 4);
                submesh.indices.push_back(idx);
            }
        }
        pos += static_cast<size_t>(icount) * istride;

        // Meshes that tile their (wrapping) texture up to 16 times store 16-bit UVs (u / 4096) that wrap at 16: a
        // triangle crossing a multiple of 16 has one vertex at ~0.1 and the others at ~15.9, and the texture is swept
        // across it 16 times (stripes on cliff sides, walls, curbs, paths, ramps, the vortex ring seam).  Small
        // triangles like that get the missing 16 (new vertices; the wrapping texture makes the values equivalent).
        // Batched meshes keep instance data in their UVs and large triangles may really tile, so neither is touched.
        if (uv_fmt == 17 && mesh_name.find("_batched") == std::string::npos) {
            std::map<std::tuple<uint32_t, int, int>, uint32_t> fixed;
            auto longest_edge = [&](size_t t) {
                float longest = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    const auto& p0 = submesh.vertices[submesh.indices[t + k]];
                    const auto& p1 = submesh.vertices[submesh.indices[t + (k + 1) % 3]];
                    longest = std::max(longest, std::sqrt((p0.x - p1.x) * (p0.x - p1.x) + (p0.y - p1.y) * (p0.y - p1.y) + (p0.z - p1.z) * (p0.z - p1.z)));
                }
                return longest;
            };
            // UV change per unit of length of the ordinary triangles of this mesh: a wrapped triangle changes far faster.
            std::vector<float> densities;
            for (size_t t = 0; t + 2 < submesh.indices.size(); t += 3) {
                const auto& a = submesh.vertices[submesh.indices[t]]; const auto& b = submesh.vertices[submesh.indices[t + 1]]; const auto& c = submesh.vertices[submesh.indices[t + 2]];
                const float span = std::max(std::max({ a.u, b.u, c.u }) - std::min({ a.u, b.u, c.u }), std::max({ a.v, b.v, c.v }) - std::min({ a.v, b.v, c.v }));
                const float len = longest_edge(t);
                if (span <= 8.0f && len > 0.01f) densities.push_back(span / len);
            }
            float median_density = 0.0f;
            if (!densities.empty()) { std::nth_element(densities.begin(), densities.begin() + densities.size() / 2, densities.end()); median_density = densities[densities.size() / 2]; }
            // (units differ between meshes, skinned ones are in centimetres: only the comparison with the mesh itself counts;
            // without ordinary triangles to compare with, only small triangles are taken for wrapped ones)
            for (size_t t = 0; t + 2 < submesh.indices.size(); t += 3) {
                float umin = 1e9f, umax = -1e9f, vmin = 1e9f, vmax = -1e9f;
                for (int k = 0; k < 3; ++k) {
                    const auto& vx = submesh.vertices[submesh.indices[t + k]];
                    umin = std::min(umin, vx.u); umax = std::max(umax, vx.u);
                    vmin = std::min(vmin, vx.v); vmax = std::max(vmax, vx.v);
                }
                const bool wrap_u = umax - umin > 8.0f, wrap_v = vmax - vmin > 8.0f;
                if (!wrap_u && !wrap_v) continue;
                {
                    // A large triangle can legitimately repeat the texture; it is only a wrap if its UVs change much
                    // faster along it than anywhere else in the mesh.
                    const float longest = longest_edge(t);
                    const float span = std::max(wrap_u ? umax - umin : 0.0f, wrap_v ? vmax - vmin : 0.0f);
                    const bool wrapped = median_density > 0.0f ? span / std::max(longest, 1e-4f) >= 3.0f * median_density : longest < 4.0f;
                    if (!wrapped) continue;
                }
                for (int k = 0; k < 3; ++k) {
                    const uint32_t vi = submesh.indices[t + k];
                    const int au = (wrap_u && submesh.vertices[vi].u < 8.0f) ? 16 : 0;
                    const int av = (wrap_v && submesh.vertices[vi].v < 8.0f) ? 16 : 0;
                    if (!au && !av) continue;
                    const auto key = std::make_tuple(vi, au, av);
                    auto it = fixed.find(key);
                    if (it == fixed.end()) {
                        GeometryVertex copy = submesh.vertices[vi];
                        copy.u += (float)au; copy.v += (float)av;
                        submesh.vertices.push_back(copy);
                        it = fixed.emplace(key, (uint32_t)(submesh.vertices.size() - 1)).first;
                    }
                    submesh.indices[t + k] = it->second;
                }
            }
        }

        gd.submeshes.push_back(std::move(submesh));
    }

    if (!gd.submeshes.empty()) {
        if (Log_Verbose()) std::cout << "[GEOM] Loaded 3D mesh '" << mesh_name << "' (" 
                  << gd.submeshes.size() << " submeshes, " 
                  << gd.submeshes[0].vertices.size() << " vtx, " 
                  << gd.submeshes[0].indices.size() << " idx)" << std::endl;
    }

    s_geom_cache[mesh_name] = std::move(gd);
    return s_geom_cache[mesh_name].submeshes.empty() ? nullptr : &s_geom_cache[mesh_name];
}

std::string MaterialManager_GetTexture(const std::string& mat_name) {
    if (mat_name.empty()) return "";

    auto it = s_material_to_tex.find(mat_name);
    if (it != s_material_to_tex.end()) return it->second;

    // Dynamic font material: "Material_FontTexture_..."
    if (mat_name.rfind("Material_FontTexture_", 0) == 0) {
        size_t mesh_pos = mat_name.find("font_mesh_");
        if (mesh_pos != std::string::npos && mesh_pos > 9) {
            std::string font_tex = mat_name.substr(9, mesh_pos - 9);
            s_material_to_tex[mat_name] = font_tex;
            return font_tex;
        } else {
            std::string font_tex = mat_name.substr(9);
            s_material_to_tex[mat_name] = font_tex;
            return font_tex;
        }
    }

    std::string path;
    if (!VFS_FindFile(mat_name + ".jsm", path)) {
        if (!VFS_FindFile(mat_name, path)) {
            if (!VFS_Resolve(mat_name + ".jsm", path)) {
                VFS_Resolve(mat_name, path);
            }
        }
    }
    if (path.empty()) {
        s_material_to_tex[mat_name] = "";
        return "";
    }

    std::ifstream file(path);
    if (!file.is_open()) {
        s_material_to_tex[mat_name] = "";
        return "";
    }

    std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    std::string tex_name = "";

    // 1. Try finding "TextureName" : "value"
    size_t pos = content.find("\"TextureName\"");
    if (pos != std::string::npos) {
        size_t colon = content.find(':', pos);
        if (colon != std::string::npos) {
            size_t q1 = content.find('"', colon);
            if (q1 != std::string::npos) {
                size_t q2 = content.find('"', q1 + 1);
                if (q2 != std::string::npos) {
                    tex_name = content.substr(q1 + 1, q2 - q1 - 1);
                }
            }
        }
    }

    // 2. If no "TextureName", try finding "DiffuseTexture" , "value"
    if (tex_name.empty()) {
        size_t dt_pos = content.find("\"DiffuseTexture\"");
        if (dt_pos != std::string::npos) {
            size_t comma = content.find(',', dt_pos);
            if (comma != std::string::npos) {
                size_t q1 = content.find('"', comma);
                if (q1 != std::string::npos) {
                    size_t q2 = content.find('"', q1 + 1);
                    if (q2 != std::string::npos) {
                        std::string val = content.substr(q1 + 1, q2 - q1 - 1);
                        if (val != "AddressU" && val != "AddressV" && val != "Filter" && val != "Wrap" && val != "Clamp") {
                            tex_name = val;
                        }
                    }
                }
            }
        }
    }

    // Strip extension (.tga, .pvr, etc.)
    size_t dot = tex_name.rfind('.');
    if (dot != std::string::npos) {
        tex_name = tex_name.substr(0, dot);
    }

    s_material_to_tex[mat_name] = tex_name;
    return tex_name;
}

// ---------------------------------------------------------------------------
// .jsm material description parsing
// ---------------------------------------------------------------------------
namespace {

struct JVal {
    enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
    bool b = false;
    double n = 0.0;
    std::string s;
    std::vector<JVal> a;
    std::vector<std::pair<std::string, JVal>> o;
};

struct JParser {
    const std::string& t;
    size_t i = 0;
    explicit JParser(const std::string& text) : t(text) {}

    void ws() { while (i < t.size() && std::isspace((unsigned char)t[i])) ++i; }

    bool parse(JVal& out) {
        ws();
        if (i >= t.size()) return false;
        char c = t[i];
        if (c == '{') {
            ++i; out.type = JVal::Obj;
            ws();
            if (i < t.size() && t[i] == '}') { ++i; return true; }
            while (i < t.size()) {
                ws();
                JVal key;
                if (!parse(key) || key.type != JVal::Str) return false;
                ws();
                if (i >= t.size() || t[i] != ':') return false;
                ++i;
                JVal val;
                if (!parse(val)) return false;
                out.o.emplace_back(key.s, std::move(val));
                ws();
                if (i < t.size() && t[i] == ',') { ++i; continue; }
                if (i < t.size() && t[i] == '}') { ++i; return true; }
                return false;
            }
            return false;
        }
        if (c == '[') {
            ++i; out.type = JVal::Arr;
            ws();
            if (i < t.size() && t[i] == ']') { ++i; return true; }
            while (i < t.size()) {
                JVal val;
                if (!parse(val)) return false;
                out.a.push_back(std::move(val));
                ws();
                if (i < t.size() && t[i] == ',') { ++i; continue; }
                if (i < t.size() && t[i] == ']') { ++i; return true; }
                return false;
            }
            return false;
        }
        if (c == '"') {
            ++i; out.type = JVal::Str;
            while (i < t.size() && t[i] != '"') {
                if (t[i] == '\\' && i + 1 < t.size()) ++i;
                out.s.push_back(t[i++]);
            }
            if (i >= t.size()) return false;
            ++i;
            return true;
        }
        if (t.compare(i, 4, "true") == 0) { out.type = JVal::Bool; out.b = true; i += 4; return true; }
        if (t.compare(i, 5, "false") == 0) { out.type = JVal::Bool; out.b = false; i += 5; return true; }
        if (t.compare(i, 4, "null") == 0) { out.type = JVal::Null; i += 4; return true; }
        char* end = nullptr;
        out.n = std::strtod(t.c_str() + i, &end);
        if (end == t.c_str() + i) return false;
        out.type = JVal::Num;
        i = (size_t)(end - t.c_str());
        return true;
    }
};

unsigned blend_factor(const std::string& name, unsigned fallback) {
    if (name == "Zero") return GL_ZERO;
    if (name == "One") return GL_ONE;
    if (name == "SrcColor") return GL_SRC_COLOR;
    if (name == "OneMinusSrcColor") return GL_ONE_MINUS_SRC_COLOR;
    if (name == "DstColor") return GL_DST_COLOR;
    if (name == "OneMinusDstColor") return GL_ONE_MINUS_DST_COLOR;
    if (name == "SrcAlpha") return GL_SRC_ALPHA;
    if (name == "OneMinusSrcAlpha") return GL_ONE_MINUS_SRC_ALPHA;
    if (name == "DstAlpha") return GL_DST_ALPHA;
    if (name == "OneMinusDstAlpha") return GL_ONE_MINUS_DST_ALPHA;
    return fallback;
}

std::string strip_ext(std::string n) {
    size_t dot = n.rfind('.');
    if (dot != std::string::npos) n = n.substr(0, dot);
    return n;
}

std::unordered_map<std::string, MaterialInfo> s_material_info;
std::unordered_map<std::string, bool> s_material_info_missing;

bool read_float_array(const JVal& v, float* out, size_t n) {
    if (v.type != JVal::Arr || v.a.size() < n) return false;
    for (size_t k = 0; k < n; ++k) {
        if (v.a[k].type != JVal::Num) return false;
        out[k] = (float)v.a[k].n;
    }
    return true;
}

} // namespace

const MaterialInfo* MaterialManager_Get(const std::string& mat_name) {
    if (mat_name.empty()) return nullptr;
    auto it = s_material_info.find(mat_name);
    if (it != s_material_info.end()) return &it->second;
    if (s_material_info_missing.count(mat_name)) return nullptr;

    std::string path;
    if (!VFS_FindFile(mat_name + ".jsm", path) && !VFS_FindFile(mat_name, path) &&
        !VFS_Resolve(mat_name + ".jsm", path) && !VFS_Resolve(mat_name, path)) {
        s_material_info_missing[mat_name] = true;
        return nullptr;
    }
    std::ifstream file(path);
    if (!file.is_open()) {
        s_material_info_missing[mat_name] = true;
        return nullptr;
    }
    std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    JVal root;
    JParser parser(content);
    if (!parser.parse(root) || root.type != JVal::Obj || root.o.empty()) {
        s_material_info_missing[mat_name] = true;
        return nullptr;
    }

    // { "<name>" : { "Type": [...], "Data": [ [key, values...], ... ] } }
    // Multi-pass materials ("Pass": [ [entries...], [entries...] ]) have no "Data": the first pass is the
    // material and the second one is drawn over it with its own blending.
    const JVal* data = nullptr;
    const JVal* pass2 = nullptr;
    for (const auto& kv : root.o[0].second.o) {
        if (kv.first == "Data" && kv.second.type == JVal::Arr) data = &kv.second;
        if (kv.first == "Pass" && kv.second.type == JVal::Arr && !kv.second.a.empty() && kv.second.a[0].type == JVal::Arr) {
            data = &kv.second.a[0];
            if (kv.second.a.size() > 1 && kv.second.a[1].type == JVal::Arr) pass2 = &kv.second.a[1];
        }
    }
    MaterialInfo mi;
    if (pass2) {
        for (const JVal& entry : pass2->a) {
            if (entry.type == JVal::Arr && entry.a.size() >= 4 && entry.a[0].type == JVal::Str && entry.a[0].s == "Blending" &&
                entry.a[2].type == JVal::Str && entry.a[3].type == JVal::Str) {
                mi.has_pass2 = true;
                mi.pass2_src = blend_factor(entry.a[2].s, GL_SRC_ALPHA);
                mi.pass2_dst = blend_factor(entry.a[3].s, GL_ONE_MINUS_SRC_ALPHA);
            } else if (entry.type == JVal::Arr && entry.a.size() >= 2 && entry.a[0].type == JVal::Str && entry.a[0].s == "Blending") {
                mi.has_pass2 = true;   // "Alpha"
            }
        }
    }
    if (data) {
        for (const JVal& entry : data->a) {
            if (entry.type != JVal::Arr || entry.a.empty() || entry.a[0].type != JVal::Str) continue;
            const std::string& key = entry.a[0].s;
            if (key == "ShaderName" && entry.a.size() > 1 && entry.a[1].type == JVal::Str) {
                mi.shader = entry.a[1].s;
            } else if (key == "DiffuseTexture" && entry.a.size() > 1) {
                const JVal& tv = entry.a[1];
                if (tv.type == JVal::Str) {
                    mi.texture = strip_ext(tv.s);
                } else if (tv.type == JVal::Obj) {
                    for (const auto& kv : tv.o) {
                        if (kv.first == "TextureName" && kv.second.type == JVal::Str) mi.texture = strip_ext(kv.second.s);
                        else if (kv.first == "AddressU" && kv.second.type == JVal::Str) mi.wrap_u = (kv.second.s == "Wrap" || kv.second.s == "Mirror");
                        else if (kv.first == "AddressV" && kv.second.type == JVal::Str) mi.wrap_v = (kv.second.s == "Wrap" || kv.second.s == "Mirror");
                        else if (kv.first == "Filter" && kv.second.type == JVal::Str)
                            mi.mip_filter = kv.second.s.find("MipPoint") != std::string::npos ? 1 : (kv.second.s.find("MipLinear") != std::string::npos ? 2 : 0);
                    }
                }
            } else if (key == "Blending" && entry.a.size() >= 4 && entry.a[2].type == JVal::Str && entry.a[3].type == JVal::Str) {
                // [ "Blending", <rgb equation>, <src rgb>, <dst rgb>, <alpha equation>, <src a>, <dst a> ]
                mi.has_blend = true;
                mi.blend_src = blend_factor(entry.a[2].s, GL_SRC_ALPHA);
                mi.blend_dst = blend_factor(entry.a[3].s, GL_ONE_MINUS_SRC_ALPHA);
                mi.blend_src_a = mi.blend_src;
                mi.blend_dst_a = mi.blend_dst;
                if (entry.a.size() >= 7 && entry.a[5].type == JVal::Str && entry.a[6].type == JVal::Str) {
                    mi.blend_separate = true;
                    mi.blend_src_a = blend_factor(entry.a[5].s, mi.blend_src);
                    mi.blend_dst_a = blend_factor(entry.a[6].s, mi.blend_dst);
                }
            } else if (key == "DepthWrite" && entry.a.size() > 1 && entry.a[1].type == JVal::Bool) {
                mi.depth_write_set = true;
                mi.depth_write = entry.a[1].b;
            } else if (key == "DepthFunc" && entry.a.size() > 1 && entry.a[1].type == JVal::Str) {
                mi.depth_func = entry.a[1].s;
            } else if (key == "FaceCulling" && entry.a.size() > 1 && entry.a[1].type == JVal::Bool) {
                mi.cull_off = !entry.a[1].b;
                mi.cull_back = entry.a.size() > 2 && entry.a[2].type == JVal::Bool && entry.a[2].b;
            } else if (key == "u_Pivot" && entry.a.size() > 1) {
                mi.has_pivot = read_float_array(entry.a[1], mi.pivot, 2);
            } else if (key == "u_AnimationLayout" && entry.a.size() > 1) {
                mi.has_anim_layout = read_float_array(entry.a[1], mi.anim_layout, 4);
            }
        }
    }
    auto ins = s_material_info.emplace(mat_name, std::move(mi));
    return &ins.first->second;
}
