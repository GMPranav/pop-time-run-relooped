// Text: the port's stand-in for the engine's FreeType module (the Lua table NativeFreetypeManager).  Fonts are baked with stb_truetype into glyph
// atlases (with the outline the game's text classes ask for), and a text becomes a mesh with its texture (cached).

#include "freetype_stub.h"
#include "log.h"
#include "lua_include.h"
#include "geometry_manager.h"
#include "texture_manager.h"
#include "vfs/vfs.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#ifdef _WIN32
#include <windows.h>
#endif
#include <GL/gl.h>

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

#include <string>
#include <vector>
#include <unordered_map>
#include <fstream>
#include <iostream>
#include <algorithm>
#include <cmath>

// Outline radius (pixels) baked around every glyph.  The original FreeType
// stroker used FontOutlineThickness = 2 for every outlined PoP text class.
static constexpr int kOutlinePx = 2;

struct BakedFont {
    std::string font_name;
    float font_size = 20.0f;
    int tex_w = 512;
    int tex_h = 512;
    GLuint gl_tex_id = 0;        // alpha = glyph fill ("inner")
    GLuint gl_outer_tex_id = 0;  // alpha = glyph fill dilated by kOutlinePx ("outer")
    std::string tex_name;
    std::unordered_map<int, stbtt_packedchar> glyphs; // unicode codepoint -> packed glyph
    float ascent = 0.0f;
    float descent = 0.0f;
    float line_gap = 0.0f;
    float line_height = 20.0f;
    float baseline = 16.0f;
};

static std::unordered_map<std::string, BakedFont> s_fonts;
static std::unordered_map<std::string, std::vector<uint8_t>> s_ttf_data_cache;

struct CachedTextMesh {
    std::string mesh_name;
    float w = 0.0f;
    float h = 0.0f;
};
static std::unordered_map<std::string, CachedTextMesh> s_mesh_cache;
static int s_mesh_counter = 0;

static bool find_font_file(const std::string& name, std::string& out_path) {
    if (name.empty()) return false;

    // Check with .ttf / .otf
    if (VFS_FindFile(name + ".ttf", out_path)) return true;
    if (VFS_FindFile(name + ".otf", out_path)) return true;
    if (VFS_FindFile(name, out_path)) return true;
    if (VFS_Resolve(name + ".ttf", out_path)) return true;
    if (VFS_Resolve(name + ".otf", out_path)) return true;
    if (VFS_Resolve(name, out_path)) return true;

    // Try basename
    std::string base = name;
    size_t last_slash = base.find_last_of("/\\");
    if (last_slash != std::string::npos) base = base.substr(last_slash + 1);
    if (VFS_FindFile(base + ".ttf", out_path)) return true;
    if (VFS_FindFile(base + ".otf", out_path)) return true;
    if (VFS_FindFile(base, out_path)) return true;

    // Standard PoP fonts fallbacks
    if (VFS_FindFile("Albertus_Medium.ttf", out_path)) return true;
    if (VFS_FindFile("albr85w.ttf", out_path)) return true;
    if (VFS_FindFile("Arial.ttf", out_path)) return true;

    return false;
}

static const BakedFont* get_or_load_font(const std::string& font_name, float font_size) {
    SlowScope slow_scope("font", font_name + " " + std::to_string((int)font_size));
    if (font_size <= 0.0f) font_size = 20.0f;
    std::string key = font_name + "_" + std::to_string((int)font_size);
    auto it = s_fonts.find(key);
    if (it != s_fonts.end()) {
        return &it->second;
    }

    std::string font_path;
    if (!find_font_file(font_name, font_path)) {
        std::cerr << "[FONT] Could not find font file for: " << font_name << std::endl;
        return nullptr;
    }

    if (s_ttf_data_cache.find(font_path) == s_ttf_data_cache.end()) {
        std::ifstream f(font_path, std::ios::binary | std::ios::ate);
        if (!f.is_open()) {
            std::cerr << "[FONT] Failed to open font: " << font_path << std::endl;
            return nullptr;
        }
        std::streamsize sz = f.tellg();
        f.seekg(0, std::ios::beg);
        std::vector<uint8_t> data(static_cast<size_t>(sz));
        f.read(reinterpret_cast<char*>(data.data()), sz);
        s_ttf_data_cache[font_path] = std::move(data);
    }
    const auto& ttf_data = s_ttf_data_cache[font_path];

    BakedFont bf;
    bf.font_name = font_name;
    bf.font_size = font_size;

    // FreeType's FT_Set_Pixel_Sizes() sizes the *em square*; stb's
    // ScaleForPixelHeight() sizes ascent-descent instead, which renders glyphs
    // ~25% smaller than the original.  Pack with a negative size so stb uses the
    // em-based scale, matching the original text metrics.
    stbtt_fontinfo fi;
    const bool have_info = stbtt_InitFont(&fi, ttf_data.data(), 0) != 0;
    if (have_info) {
        int a = 0, d = 0, lg = 0;
        stbtt_GetFontVMetrics(&fi, &a, &d, &lg);
        float scale = stbtt_ScaleForMappingEmToPixels(&fi, font_size);
        bf.ascent = a * scale;
        bf.descent = d * scale;
        bf.line_gap = lg * scale;
        bf.line_height = (a - d + lg) * scale;
        bf.baseline = bf.ascent;
    } else {
        bf.line_height = font_size * 1.2f;
        bf.baseline = font_size * 0.8f;
        bf.ascent = font_size * 0.8f;
        bf.descent = -font_size * 0.2f;
    }

    // Basic Latin, Latin-1 supplement and a few typographic symbols used by
    // the English UI strings (curly quotes, ellipsis, TM, euro).
    struct CpRange { int first; int count; };
    static const CpRange kRanges[] = {
        { 32, 95 }, { 160, 96 }, { 0x0152, 2 }, { 0x2013, 2 }, { 0x2018, 8 },
        { 0x2026, 1 }, { 0x20AC, 1 }, { 0x2122, 1 },
    };
    constexpr int kNumRanges = (int)(sizeof(kRanges) / sizeof(kRanges[0]));

    int tex_w = font_size > 28.0f ? 1024 : 512;
    std::vector<unsigned char> alpha_bitmap;
    std::vector<std::vector<stbtt_packedchar>> packed(kNumRanges);
    bool packed_ok = false;
    for (; tex_w <= 4096 && !packed_ok; tex_w *= 2) {
        alpha_bitmap.assign((size_t)tex_w * tex_w, 0);
        stbtt_pack_context pc;
        if (!stbtt_PackBegin(&pc, alpha_bitmap.data(), tex_w, tex_w, 0, kOutlinePx * 2 + 1, nullptr)) break;
        std::vector<stbtt_pack_range> ranges(kNumRanges);
        for (int r = 0; r < kNumRanges; ++r) {
            packed[r].assign(kRanges[r].count, stbtt_packedchar{});
            ranges[r].font_size = -font_size; // negative => em height in pixels
            ranges[r].first_unicode_codepoint_in_range = kRanges[r].first;
            ranges[r].array_of_unicode_codepoints = nullptr;
            ranges[r].num_chars = kRanges[r].count;
            ranges[r].chardata_for_range = packed[r].data();
        }
        packed_ok = stbtt_PackFontRanges(&pc, ttf_data.data(), 0, ranges.data(), kNumRanges) != 0;
        stbtt_PackEnd(&pc);
    }
    if (!packed_ok) {
        std::cerr << "[FONT] Failed to pack glyph atlas for: " << font_name << " " << font_size << std::endl;
        return nullptr;
    }
    tex_w /= 2; // loop post-increment
    const int tex_h = tex_w;
    bf.tex_w = tex_w;
    bf.tex_h = tex_h;

    for (int r = 0; r < kNumRanges; ++r) {
        for (int i = 0; i < kRanges[r].count; ++i) {
            const stbtt_packedchar& pcb = packed[r][i];
            if (pcb.x1 > pcb.x0 || pcb.xadvance > 0.0f) bf.glyphs[kRanges[r].first + i] = pcb;
        }
    }

    // Outer mask: glyph fill dilated by kOutlinePx with a soft edge.  Every covered pixel is spread over its
    // neighbourhood (the atlas is mostly empty, so this is far cheaper than gathering for every pixel).
    std::vector<unsigned char> outer_bitmap(alpha_bitmap);
    {
        const int R = kOutlinePx;
        struct Tap { int dx, dy; float w; };
        std::vector<Tap> taps;
        for (int dy = -R; dy <= R; ++dy) {
            for (int dx = -R; dx <= R; ++dx) {
                float w = (float)R + 0.5f - std::sqrt((float)(dx * dx + dy * dy));
                if (w <= 0.0f) continue;
                if (w > 1.0f) w = 1.0f;
                taps.push_back({ dx, dy, w });
            }
        }
        for (int y = 0; y < tex_h; ++y) {
            for (int x = 0; x < tex_w; ++x) {
                const int a = alpha_bitmap[(size_t)y * tex_w + x];
                if (!a) continue;
                for (const Tap& t : taps) {
                    const int yy = y + t.dy, xx = x + t.dx;
                    if (yy < 0 || yy >= tex_h || xx < 0 || xx >= tex_w) continue;
                    const int v = (int)(a * t.w);
                    unsigned char& o = outer_bitmap[(size_t)yy * tex_w + xx];
                    if (v > o) o = (unsigned char)v;
                }
            }
        }
    }

    auto upload_alpha = [&](const std::vector<unsigned char>& alpha) {
        std::vector<unsigned char> rgba((size_t)tex_w * tex_h * 4);
        for (size_t i = 0; i < (size_t)tex_w * tex_h; ++i) {
            rgba[i * 4 + 0] = 255;
            rgba[i * 4 + 1] = 255;
            rgba[i * 4 + 2] = 255;
            rgba[i * 4 + 3] = alpha[i];
        }
        GLuint id = 0;
        glGenTextures(1, &id);
        glBindTexture(GL_TEXTURE_2D, id);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tex_w, tex_h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        return id;
    };
    bf.gl_tex_id = upload_alpha(alpha_bitmap);
    bf.gl_outer_tex_id = upload_alpha(outer_bitmap);

    bf.tex_name = "FontTexture_" + font_name + "_" + std::to_string((int)font_size);
    TextureManager_Register(bf.tex_name, bf.gl_tex_id, tex_w, tex_h);
    TextureManager_Register(bf.tex_name + "_outer", bf.gl_outer_tex_id, tex_w, tex_h);

    if (Log_Verbose()) std::cout << "[FONT] Loaded & baked font '" << font_name << "' (" << (int)font_size
              << "px, atlas " << tex_w << "x" << tex_h << ") -> GL ID " << bf.gl_tex_id << std::endl;

    s_fonts[key] = std::move(bf);
    return &s_fonts[key];
}

static int l_GetFontInfo(lua_State* L) {
    int off = (lua_istable(L, 1) || lua_isuserdata(L, 1)) ? 2 : 1;
    const char* fontName = luaL_optstring(L, off, "albr85w");
    float fontSize = (float)luaL_optnumber(L, off + 1, 20.0);
    const BakedFont* font = get_or_load_font(fontName, fontSize);
    if (!font) {
        lua_pushnil(L);
        return 1;
    }

    lua_newtable(L);
    lua_pushstring(L, font->font_name.c_str()); lua_setfield(L, -2, "FontName");
    lua_pushnumber(L, font->font_size);         lua_setfield(L, -2, "FontSize");
    if (lua_istable(L, off + 2)) {
        lua_pushvalue(L, off + 2);
        lua_setfield(L, -2, "FontFormatting");
    }
    lua_newtable(L);
    lua_pushstring(L, font->tex_name.c_str());
    lua_rawseti(L, -2, 1);
    lua_setfield(L, -2, "Textures");

    lua_pushnumber(L, font->font_size);         lua_setfield(L, -2, "Height");
    lua_pushnumber(L, font->line_height);       lua_setfield(L, -2, "LineHeight");
    lua_pushnumber(L, font->baseline);          lua_setfield(L, -2, "BaseLine");
    return 1;
}

static int l_LoadFont(lua_State* L) {
    return l_GetFontInfo(L);
}

static int l_UnloadFontTextures(lua_State* L) {
    return 0;
}

static int l_UnloadFont(lua_State* L) {
    lua_pushboolean(L, 1);
    return 1;
}

static std::string extract_lua_string(lua_State* L, int idx) {
    if (lua_isstring(L, idx)) {
        const char* s = lua_tostring(L, idx);
        return s ? s : "";
    }
    if (lua_istable(L, idx) || lua_isuserdata(L, idx)) {
        lua_getfield(L, idx, "_str");
        if (lua_isstring(L, -1)) {
            std::string s = lua_tostring(L, -1);
            lua_pop(L, 1);
            return s;
        }
        lua_pop(L, 1);

        if (luaL_callmeta(L, idx, "__tostring")) {
            if (lua_isstring(L, -1)) {
                std::string s = lua_tostring(L, -1);
                lua_pop(L, 1);
                return s;
            }
            lua_pop(L, 1);
        }
    }
    return "";
}

static int l_GetTextMesh(lua_State* L) {
    int off = (lua_istable(L, 1) || lua_isuserdata(L, 1)) ? 2 : 1;
    const char* fontName = luaL_optstring(L, off, "albr85w");
    float fontSize = (float)luaL_optnumber(L, off + 1, 20.0);

    std::string text = "";
    std::string h_align = "Center";
    std::string v_align = "Center";
    bool line_wrap = false;
    float max_area_w = 0.0f;
    float max_area_h = 0.0f;
    bool normalized_space = true;

    // Check if arg off+5 is a table: GetTextMesh(font, size, fmt, curveInt, curve2D, textFormatting)
    if (lua_istable(L, off + 5)) {
        int fmt_idx = off + 5;
        lua_getfield(L, fmt_idx, "NormalizedSpace");
        if (lua_isboolean(L, -1)) normalized_space = lua_toboolean(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, fmt_idx, "Texts");
        if (lua_istable(L, -1)) {
            lua_rawgeti(L, -1, 1);
            if (lua_istable(L, -1)) {
                lua_getfield(L, -1, "Text");
                text = extract_lua_string(L, -1);
                lua_pop(L, 1);

                lua_getfield(L, -1, "HorizontalAlignment");
                if (lua_isstring(L, -1)) h_align = lua_tostring(L, -1);
                lua_pop(L, 1);

                lua_getfield(L, -1, "VerticalAlignment");
                if (lua_isstring(L, -1)) v_align = lua_tostring(L, -1);
                lua_pop(L, 1);

                lua_getfield(L, -1, "LineWrap");
                if (lua_isboolean(L, -1)) line_wrap = lua_toboolean(L, -1);
                lua_pop(L, 1);

                lua_getfield(L, -1, "TextAreaSize");
                if (lua_istable(L, -1)) {
                    lua_getfield(L, -1, "x");
                    if (lua_isnumber(L, -1)) max_area_w = (float)lua_tonumber(L, -1);
                    lua_pop(L, 1);
                    lua_getfield(L, -1, "y");
                    if (lua_isnumber(L, -1)) max_area_h = (float)lua_tonumber(L, -1);
                    lua_pop(L, 1);
                }
                lua_pop(L, 1);
            }
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
    }
    // Check if arg off+3 is a string / UString: GetTextMesh(font, size, fmt, text, color, lineSpacing)
    else if (!lua_isnoneornil(L, off + 3)) {
        text = extract_lua_string(L, off + 3);
    }
    

    auto push_vec2 = [](lua_State* L, float x, float y) {
        lua_getglobal(L, "Vector2");
        if (lua_isfunction(L, -1)) {
            lua_pushnumber(L, x);
            lua_pushnumber(L, y);
            lua_call(L, 2, 1);
        } else {
            lua_pop(L, 1);
            lua_newtable(L);
            lua_pushnumber(L, x); lua_setfield(L, -2, "x");
            lua_pushnumber(L, y); lua_setfield(L, -2, "y");
        }
    };

    auto push_vec2_zero = [](lua_State* L) {
        lua_getglobal(L, "Vector2_Zero");
        if (lua_isnil(L, -1)) {
            lua_pop(L, 1);
            lua_getglobal(L, "Vector2");
            if (lua_isfunction(L, -1)) {
                lua_pushnumber(L, 0); lua_pushnumber(L, 0); lua_call(L, 2, 1);
            } else {
                lua_pop(L, 1);
                lua_newtable(L);
                lua_pushnumber(L, 0); lua_setfield(L, -2, "x");
                lua_pushnumber(L, 0); lua_setfield(L, -2, "y");
            }
        }
    };

    // The game's text elements ship with a "GARBAGETEXT" placeholder that the device never shows
    if (text == "GARBAGETEXT" || text == "GARBAGETEXT2") text.clear();

    if (text.empty()) {
        lua_pushstring(L, "");
        push_vec2_zero(L);
        push_vec2_zero(L);
        lua_pushnumber(L, 0);
        return 4;
    }

    if (text.find("GARBAGE") != std::string::npos) {
        lua_getglobal(L, "debug");
        if (lua_istable(L, -1)) {
            lua_getfield(L, -1, "traceback");
            if (lua_isfunction(L, -1)) {
                lua_call(L, 0, 1);
                std::cout << "[GARBAGE TRACE] text='" << text << "' traceback:\n" << lua_tostring(L, -1) << std::endl;
                lua_pop(L, 1);
            } else {
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
    }

    // The mesh is also the key of the text's material (Material_<texture><mesh>: its fill and outline colours), so two texts with the same string, font and
    // size but different colours (the "SHOP" under the main screen's button and the one of the chest menu) must not share one: the last one to set its
    // colours would paint both (the blue glow around the SHOP label).  The colours are part of the cache key.
    std::string style_key;
    if (lua_istable(L, off + 2)) {
        auto colour = [&](const char* field) {
            lua_getfield(L, off + 2, field);
            if (lua_istable(L, -1)) {
                for (const char* c : { "r", "g", "b", "a" }) {
                    lua_getfield(L, -1, c);
                    style_key += lua_isnumber(L, -1) ? std::to_string((int)(lua_tonumber(L, -1) * 255.0 + 0.5)) : std::string("-");
                    style_key += ",";
                    lua_pop(L, 1);
                }
            }
            lua_pop(L, 1);
            style_key += "|";
        };
        colour("OutlineColor");
        colour("InnerColor");
        lua_getfield(L, off + 2, "OutlineType");
        if (lua_isnumber(L, -1)) style_key += "t" + std::to_string((int)lua_tonumber(L, -1));
        lua_pop(L, 1);
    }

    // Check mesh cache
    std::string ckey = std::string(fontName) + "_" + std::to_string((int)fontSize) + "_" + text + "_" + h_align + "_" + (normalized_space ? "1" : "0") +
                       (line_wrap ? "_w" + std::to_string((int)max_area_w) : std::string()) +
                       "_a" + std::to_string((int)max_area_w) + "x" + std::to_string((int)max_area_h) + v_align + "#" + style_key;
    auto it = s_mesh_cache.find(ckey);
    if (it != s_mesh_cache.end()) {
        lua_pushstring(L, it->second.mesh_name.c_str());
        push_vec2(L, it->second.w, it->second.h);
        push_vec2_zero(L);
        lua_pushnumber(L, 0);
        return 4;
    }

    const BakedFont* font = get_or_load_font(fontName, fontSize);
    if (!font) {
        lua_pushstring(L, "");
        push_vec2_zero(L);
        push_vec2_zero(L);
        lua_pushnumber(L, 0);
        return 4;
    }

    // Decode UTF-8 into codepoints
    std::vector<int> cps;
    {
        size_t i = 0;
        while (i < text.size()) {
            unsigned char c = (unsigned char)text[i];
            int cp = c;
            int extra = 0;
            if (c >= 0xF0) { cp = c & 0x07; extra = 3; }
            else if (c >= 0xE0) { cp = c & 0x0F; extra = 2; }
            else if (c >= 0xC0) { cp = c & 0x1F; extra = 1; }
            ++i;
            for (int e = 0; e < extra && i < text.size(); ++e, ++i) cp = (cp << 6) | ((unsigned char)text[i] & 0x3F);
            cps.push_back(cp);
        }
    }

    auto glyph_advance = [&](int cp) -> float {
        auto g = font->glyphs.find(cp);
        return g == font->glyphs.end() ? 0.0f : g->second.xadvance;
    };
    auto measure = [&](const std::vector<int>& line) {
        float w = 0.0f;
        for (int cp : line) w += glyph_advance(cp);
        return w;
    };

    // Split into lines (explicit newlines + optional word wrapping)
    std::vector<std::vector<int>> lines;
    {
        std::vector<std::vector<int>> paragraphs(1);
        for (int cp : cps) {
            if (cp == '\n') paragraphs.emplace_back();
            else if (cp != '\r') paragraphs.back().push_back(cp);
        }
        const bool wrap = line_wrap && max_area_w > 8.0f;
        // (the box of a label is the width of its text in the original font: a few tenths of a pixel of difference in ours -- "DEATH IS JUST THE BEGINNING"
        // came out 365.9 wide in a 365.4 box -- must not send the last word to a second line)
        const float wrap_w = max_area_w * 1.03f + 1.0f;
        for (auto& para : paragraphs) {
            if (!wrap || measure(para) <= wrap_w) {
                lines.push_back(std::move(para));
                continue;
            }
            std::vector<int> cur;
            std::vector<int> word;
            auto flush_word = [&]() {
                if (word.empty()) return;
                std::vector<int> trial = cur;
                if (!trial.empty()) trial.push_back(' ');
                trial.insert(trial.end(), word.begin(), word.end());
                if (!cur.empty() && measure(trial) > wrap_w) {
                    lines.push_back(std::move(cur));
                    cur = word;
                } else {
                    cur = std::move(trial);
                }
                word.clear();
            };
            for (int cp : para) {
                if (cp == ' ') flush_word();
                else word.push_back(cp);
            }
            flush_word();
            lines.push_back(std::move(cur));
        }
    }

    // Measure line widths
    std::vector<float> line_widths;
    float max_w = 0.0f;
    for (const auto& line : lines) {
        float lw = measure(line);
        line_widths.push_back(lw);
        if (lw > max_w) max_w = lw;
    }
    if (max_w < 1.0f) max_w = 1.0f;

    float total_h = (float)lines.size() * font->line_height;
    if (total_h < 1.0f) total_h = font->font_size;

    // Text is aligned relative to its TextAreaSize ("Text aligned with
    // HorizontalAlignment and VerticalAlignment will be aligned relatively to
    // the TextAreaSize").  Flash-imported labels get TextAreaSize = size of the
    // design-time placeholder text, so e.g. a Left/Right aligned label keeps
    // its edge fixed while the real string is longer/shorter.  Glyphs are
    // positioned relative to the centre of that area; the mesh itself is still
    // normalized by the real text size (which is what GetTextSize() reports and
    // what the GUI scales the mesh by), so it is simply not centred on the origin.
    float box_w = max_w;
    float box_h = total_h;
    // (A centered, wrapped label keeps the arbitrary default 512x512 area; only
    // non-centered labels carry a meaningful Flash-authored area.)
    if (max_area_w > 4.0f && h_align != "Center") box_w = max_area_w;
    if (max_area_h > 0.0f && v_align != "Center") box_h = max_area_h;   // e.g. 3D hints: 800 x 0.1 area, Bottom aligned = grows upward

    GeometrySubMesh submesh;
    uint32_t v_idx = 0;
    const float pad = (float)kOutlinePx; // quads include the baked outline margin

    for (size_t l_idx = 0; l_idx < lines.size(); ++l_idx) {
        const auto& line = lines[l_idx];
        float lw = line_widths[l_idx];

        // Horizontal alignment relative to max_w (centered around 0)
        float start_x = -lw * 0.5f; // Center default
        if (h_align == "Left") {
            start_x = -box_w * 0.5f;
        } else if (h_align == "Right") {
            start_x = box_w * 0.5f - lw;
        }

        // Baseline y in screen coordinates (downward):
        float block_top = -total_h * 0.5f;
        if (v_align == "Top") {
            block_top = -box_h * 0.5f;
        } else if (v_align == "Bottom") {
            block_top = box_h * 0.5f - total_h;
        }
        float cur_y = block_top + (float)l_idx * font->line_height + font->baseline;
        float cur_x = start_x;

        for (int cp : line) {
            auto g = font->glyphs.find(cp);
            if (g == font->glyphs.end()) continue;
            const stbtt_packedchar& pc = g->second;

            if (pc.x1 > pc.x0) {
                float gx0 = cur_x + pc.xoff - pad;
                float gx1 = cur_x + pc.xoff2 + pad;
                float gy0 = cur_y + pc.yoff - pad;
                float gy1 = cur_y + pc.yoff2 + pad;
                float s0 = ((float)pc.x0 - pad) / (float)font->tex_w;
                float s1 = ((float)pc.x1 + pad) / (float)font->tex_w;
                float t0 = ((float)pc.y0 - pad) / (float)font->tex_h;
                float t1 = ((float)pc.y1 + pad) / (float)font->tex_h;

                // Normalized coordinates: center is (0, 0) in [-0.5, 0.5]
                float x0 = normalized_space ? (gx0 / max_w) : gx0;
                float x1 = normalized_space ? (gx1 / max_w) : gx1;
                // Spark2 coordinate system: +Z is UP, -Z is DOWN
                // y increases downwards, so invert sign
                float z0 = normalized_space ? (-gy0 / total_h) : -gy0;
                float z1 = normalized_space ? (-gy1 / total_h) : -gy1;

                submesh.vertices.push_back({ x0, 0.0f, z0,  0.0f, 1.0f, 0.0f,  s0, t0 });
                submesh.vertices.push_back({ x1, 0.0f, z0,  0.0f, 1.0f, 0.0f,  s1, t0 });
                submesh.vertices.push_back({ x1, 0.0f, z1,  0.0f, 1.0f, 0.0f,  s1, t1 });
                submesh.vertices.push_back({ x0, 0.0f, z1,  0.0f, 1.0f, 0.0f,  s0, t1 });

                submesh.indices.push_back(v_idx + 0);
                submesh.indices.push_back(v_idx + 1);
                submesh.indices.push_back(v_idx + 2);
                submesh.indices.push_back(v_idx + 0);
                submesh.indices.push_back(v_idx + 2);
                submesh.indices.push_back(v_idx + 3);

                v_idx += 4;
            }
            cur_x += pc.xadvance;
        }
    }

    std::string mesh_name = "font_mesh_" + std::to_string(++s_mesh_counter);
    GeometryData gd;
    gd.name = mesh_name;
    gd.text_mode = normalized_space ? 1 : 2;
    gd.submeshes.push_back(std::move(submesh));
    GeometryManager_Register(mesh_name, std::move(gd));

    s_mesh_cache[ckey] = { mesh_name, max_w, total_h };

    if (Log_Verbose()) std::cout << "[FONT] GetTextMesh: " << mesh_name << " text='" << text << "' font=" << fontName << " size=" << fontSize << " w=" << max_w << " h=" << total_h << " norm=" << normalized_space << std::endl;

    lua_pushstring(L, mesh_name.c_str());
    push_vec2(L, max_w, total_h);
    push_vec2_zero(L);
    lua_pushnumber(L, 0);
    return 4;
}

void FreetypeStub_Register(lua_State* L) {
    lua_getglobal(L, "NativeFreetypeManager");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_pushvalue(L, -1);
        lua_setglobal(L, "NativeFreetypeManager");
    }

    lua_pushcfunction(L, l_LoadFont);           lua_setfield(L, -2, "LoadFont");
    lua_pushcfunction(L, l_GetFontInfo);         lua_setfield(L, -2, "GetFontInfo");
    lua_pushcfunction(L, l_GetTextMesh);        lua_setfield(L, -2, "GetTextMesh");
    lua_pushcfunction(L, l_UnloadFont);          lua_setfield(L, -2, "UnloadFont");
    lua_pushcfunction(L, l_UnloadFontTextures);  lua_setfield(L, -2, "UnloadFontTextures");
    lua_pop(L, 1);
}
