// Textures: finds a texture by its game name (.png, .jpg, .tga, .pvr, tried in that order, so a .png wins over a .pvr), decodes it (PVRTC is decompressed in software and the
// result kept in a .cache file next to it), uploads it to OpenGL and caches it by name.  Textures made elsewhere (render targets, video, text) can be
// registered under a name too.

#include "texture_manager.h"
#include "log.h"
#include "platform_compat.h"
#include "vfs/vfs.h"
#include <unordered_map>
#include <unordered_set>
#include <SDL.h>
#include <iostream>
#include <fstream>
#include <vector>
#include <algorithm>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include "PVRTDecompress.h"

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

static std::unordered_map<std::string, std::pair<int, int>> s_size_cache;
static std::unordered_map<std::string, GLuint> s_tex_cache;
static std::unordered_set<GLuint> s_file_textures;   // created here from files (static content, safe to mipmap)
static std::unordered_set<GLuint> s_mipmapped;

static bool resolve_texture_file(const std::string& name, std::string& out_path) {
    if (name.empty()) return false;

    // 1. Try exact virtual path
    if (VFS_Resolve(name, out_path)) return true;

    // 2. Try with standard image extensions
    // The iOS build ships the platform texture (.pvr) and an older generic jpg for the loading
    // background; the device used the .pvr (the Prince / Dahaka artwork), so it wins when both exist.
    if (name == "POP_LOADING_Background" && VFS_Resolve(name + ".pvr", out_path)) return true;
    std::string extensions[] = { ".png", ".jpg", ".tga", ".pvr", ".PNG", ".JPG", ".PVR" };
    for (const auto& ext : extensions) {
        if (VFS_Resolve(name + ext, out_path)) return true;
    }

    // 3. Try finding by basename in indexed files
    std::string basename = name;
    size_t last_slash = basename.find_last_of("/\\");
    if (last_slash != std::string::npos) {
        basename = basename.substr(last_slash + 1);
    }

    if (VFS_FindFile(basename, out_path)) return true;
    for (const auto& ext : extensions) {
        if (VFS_FindFile(basename + ext, out_path)) return true;
    }

    return false;
}

static bool read_pvr_size(const std::string& file_path, int& out_w, int& out_h) {
    std::ifstream file(file_path, std::ios::binary);
    if (!file.is_open()) return false;

    uint32_t header[13];
    file.read(reinterpret_cast<char*>(header), sizeof(header));
    if (file.gcount() < (std::streamsize)sizeof(header)) return false;

    // Check PVRv3 (magic: 0x03525650 = 'P' 'V' 'R' 3)
    if (header[0] == 0x03525650) {
        out_h = static_cast<int>(header[6]);
        out_w = static_cast<int>(header[7]);
        return (out_w > 0 && out_h > 0);
    }

    // Check PVRv2 (headerLength: 52)
    if (header[0] == 52) {
        out_h = static_cast<int>(header[1]);
        out_w = static_cast<int>(header[2]);
        return (out_w > 0 && out_h > 0);
    }

    return false;
}

static unsigned char* load_pvr(const std::string& file_path, int& out_w, int& out_h) {
    std::ifstream file(file_path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) return nullptr;

    std::streamsize size = file.tellg();
    file.seekg(0, std::ios::beg);

    if (size < 52) return nullptr;

    // Only the header is needed while the RGBA disk cache is valid: the (compressed) body is read afterwards if the
    // cache has to be built.
    std::vector<uint8_t> buffer((size_t)std::min<std::streamsize>(size, 128));
    if (!file.read(reinterpret_cast<char*>(buffer.data()), (std::streamsize)buffer.size())) {
        return nullptr;
    }

    const uint32_t* header = reinterpret_cast<const uint32_t*>(buffer.data());
    int w = 0, h = 0;
    size_t data_offset = 0;
    uint32_t do2bitMode = 0;

    // Check PVRv3
    if (header[0] == 0x03525650) {
        h = static_cast<int>(header[6]);
        w = static_cast<int>(header[7]);
        uint32_t pixelFormat = header[2]; // low 32 bits
        uint32_t metaSize = header[12];
        data_offset = 52 + metaSize;
        if (pixelFormat == 0 || pixelFormat == 1) {
            do2bitMode = 1;
        } else {
            do2bitMode = 0; // 4bpp
        }
    } else if (header[0] == 52) { // PVRv2
        h = static_cast<int>(header[1]);
        w = static_cast<int>(header[2]);
        uint32_t flags = header[4];
        uint32_t pixelFormat = flags & 0xFF;
        data_offset = 52;
        if (pixelFormat == 0x18 || pixelFormat == 0x19) {
            do2bitMode = 1;
        } else {
            do2bitMode = 0;
        }
    } else {
        return nullptr;
    }

    if (w <= 0 || h <= 0 || data_offset >= (size_t)size) {
        return nullptr;
    }

    size_t expected_size = (size_t)w * (size_t)h * 4;
    std::string cache_path = file_path + ".cache";

    // Fast-path: Check disk cache (.cache file next to .pvr)
    std::ifstream cache_in(cache_path, std::ios::binary | std::ios::ate);
    if (cache_in.is_open()) {
        if ((size_t)cache_in.tellg() == expected_size) {
            cache_in.seekg(0, std::ios::beg);
            unsigned char* cached_rgba = new unsigned char[expected_size];
            if (cache_in.read(reinterpret_cast<char*>(cached_rgba), expected_size)) {
                out_w = w;
                out_h = h;
                if (Log_Verbose()) std::cout << "[TEX CACHE] Loaded cached PVRTC '" << file_path << "' (" << w << "x" << h << ")" << std::endl;
                return cached_rgba;
            }
            delete[] cached_rgba;
        }
        cache_in.close();
    }

    buffer.resize((size_t)size);
    file.clear();
    file.seekg((std::streamoff)128, std::ios::beg);
    if (size > 128 && !file.read(reinterpret_cast<char*>(buffer.data()) + 128, size - 128)) {
        return nullptr;
    }
    unsigned char* rgba = new unsigned char[expected_size];
    pvr::PVRTDecompressPVRTC(buffer.data() + data_offset, do2bitMode, w, h, rgba);

    // Save to disk cache for instantaneous subsequent launches
    std::ofstream cache_out(cache_path, std::ios::binary);
    if (cache_out.is_open()) {
        cache_out.write(reinterpret_cast<const char*>(rgba), expected_size);
        if (Log_Verbose()) std::cout << "[TEX CACHE] Saved PVRTC disk cache to '" << cache_path << "'" << std::endl;
    }

    out_w = w;
    out_h = h;
    return rgba;
}

void TextureManager_Register(const std::string& name, GLuint tex_id, int w, int h) {
    if (name.empty()) return;
    s_tex_cache[name] = tex_id;
    s_size_cache[name] = { w, h };
}

void TextureManager_Init() {
    s_size_cache.clear();
    s_tex_cache.clear();
}

void TextureManager_Shutdown() {
    for (auto& pair : s_tex_cache) {
        if (pair.second != 0) {
            glDeleteTextures(1, &pair.second);
        }
    }
    s_tex_cache.clear();
    s_size_cache.clear();
}

bool TextureManager_GetTextureSize(const std::string& name, int& out_w, int& out_h) {
    if (name.empty()) {
        out_w = 640;
        out_h = 1136;
        return false;
    }

    auto it = s_size_cache.find(name);
    if (it != s_size_cache.end()) {
        out_w = it->second.first;
        out_h = it->second.second;
        return true;
    }

    std::string real_path;
    if (!resolve_texture_file(name, real_path)) {
        out_w = 640;
        out_h = 1136;
        return false;
    }

    // Check if PVR file
    std::string lower = real_path;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    if (lower.length() >= 4 && lower.substr(lower.length() - 4) == ".pvr") {
        if (read_pvr_size(real_path, out_w, out_h)) {
            s_size_cache[name] = { out_w, out_h };
            return true;
        }
    }

    // Use stb_image info for PNG, JPG, TGA, etc.
    int w = 0, h = 0, comp = 0;
    if (stbi_info(real_path.c_str(), &w, &h, &comp)) {
        out_w = w;
        out_h = h;
        s_size_cache[name] = { out_w, out_h };
        return true;
    }

    out_w = 640;
    out_h = 1136;
    return false;
}

GLuint TextureManager_GetTexture(const std::string& name) {
    if (name.empty()) return 0;

    auto it = s_tex_cache.find(name);
    if (it != s_tex_cache.end()) {
        return it->second;
    }

    const Uint64 t_begin = SDL_GetPerformanceCounter();
    std::string real_path;
    if (!resolve_texture_file(name, real_path)) {
        std::cerr << "[TEX] missing texture '" << name << "'" << std::endl;   // cached below: once per name
        s_tex_cache[name] = 0;
        return 0;
    }

    int w = 0, h = 0, comp = 0;
    unsigned char* data = nullptr;
    bool is_pvr = false;

    std::string lower = real_path;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    if (lower.length() >= 4 && lower.substr(lower.length() - 4) == ".pvr") {
        data = load_pvr(real_path, w, h);
        is_pvr = true;
    } else {
        stbi_set_flip_vertically_on_load(true);
        data = stbi_load(real_path.c_str(), &w, &h, &comp, 4);
    }

    if (!data) {
        std::cerr << "[TEX] could not decode '" << real_path << "'" << std::endl;
        s_tex_cache[name] = 0;
        return 0;
    }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);

    if (is_pvr) {
        delete[] data;
    } else {
        stbi_image_free(data);
    }

    if (Log_Verbose()) std::cout << "[TEX] Loaded texture '" << name << "' (" << (is_pvr ? "PVRTC" : "STB") << ") " 
              << w << "x" << h << " -> GL ID " << tex << " from " << real_path << std::endl;

    s_tex_cache[name] = tex;
    s_size_cache[name] = { w, h };
    s_file_textures.insert(tex);
    {
        // A texture that takes long to decode / upload shows up as a hitch on the frame that first draws it.
        static int slow_logged = 0;
        const double ms = (double)(SDL_GetPerformanceCounter() - t_begin) * 1000.0 / (double)SDL_GetPerformanceFrequency();
        Log_AddAssetTime("texture", ms);
        if (ms > 15.0 && slow_logged++ < 60) std::cout << "[TEX] slow load '" << name << "' " << w << "x" << h << " " << (int)ms << " ms" << std::endl;
    }
    return tex;
}

void TextureManager_EnsureMipmaps(GLuint tex) {
    if (tex == 0 || !s_file_textures.count(tex) || s_mipmapped.count(tex)) return;
    s_mipmapped.insert(tex);
    typedef void (APIENTRY* GenerateMipmapFn)(GLenum);
    static GenerateMipmapFn gen = (GenerateMipmapFn)TR_GetGLProc("glGenerateMipmap");
    static bool tried_ext = false;
    if (!gen && !tried_ext) { tried_ext = true; gen = (GenerateMipmapFn)TR_GetGLProc("glGenerateMipmapEXT"); }
    if (gen) {
        glBindTexture(GL_TEXTURE_2D, tex);
        gen(GL_TEXTURE_2D);
    }
}
