// Text: the port's stand-in for the engine's FreeType module (the Lua table NativeFreetypeManager).  A font at a size has a glyph atlas (with the outline
// the game's text classes ask for), and a text becomes a mesh with its texture (cached).  A character is drawn into the atlas with stb_truetype when a
// text first uses it (drawing all of a language's several hundred at once stalled the pages of Chinese, Japanese and Korean); a character the asked
// font lacks is taken from another font.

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
#include <unordered_set>
#include <set>
#include <fstream>
#include <iostream>
#include <algorithm>
#include <cmath>

// Outline radius (pixels) baked around every glyph.  The original FreeType
// stroker used FontOutlineThickness = 2 for every outlined PoP text class.
static constexpr int kOutlinePx = 2;

struct FontFile;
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
    const FontFile* primary = nullptr;
    int shelf_x = 0, shelf_y = 0, shelf_h = 0;   // where the next glyph goes: left to right in rows
    std::unordered_set<int> unavailable;         // in no font, or no room: not looked for again
    std::unordered_set<int> asked;   // the language's characters beyond the Latin ones that the atlas was made large enough for
    unsigned charset_version = 0;    // the character set it was last checked against
};

static std::unordered_map<std::string, BakedFont> s_fonts;
// A font file, read once; ok is false when it could not be read or is no font.
struct FontFile {
    std::vector<uint8_t> data;
    stbtt_fontinfo info{};
    bool ok = false;
    bool false_cyrillic = false;   // the game's Latin fonts: Albertus has accented Latin letters at the places of the Cyrillic ones
    bool wide_accents = false;     // the Chinese fonts: their accented Latin letters are as wide as a Chinese character ("Portugu ê s")
    bool has(int cp) const {
        if ((false_cyrillic && cp >= 0x400 && cp < 0x530) || (wide_accents && cp >= 0xC0 && cp < 0x250)) return false;
        return stbtt_FindGlyphIndex(&info, cp) != 0;
    }
};
static std::unordered_map<std::string, FontFile> s_font_files;
static std::set<int> s_charset;          // the current language's characters beyond Latin-1
static unsigned s_charset_version = 1;
static int s_bake_counter = 0;

// (UTF-8 to code points; a broken sequence gives whatever its bytes say, it only ends up as a character no font has)
static std::vector<int> decode_utf8(const std::string& text) {
    std::vector<int> cps;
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
    return cps;
}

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

static const FontFile& font_file(const std::string& path) {
    auto it = s_font_files.find(path);
    if (it != s_font_files.end()) return it->second;
    FontFile& file = s_font_files[path];
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f.is_open()) return file;
    const std::streamsize sz = f.tellg();
    if (sz <= 0) return file;
    f.seekg(0, std::ios::beg);
    file.data.resize(static_cast<size_t>(sz));
    f.read(reinterpret_cast<char*>(file.data.data()), sz);
    const int offset = stbtt_GetFontOffsetForIndex(file.data.data(), 0);   // (a .ttc collection: its first font)
    file.ok = offset >= 0 && stbtt_InitFont(&file.info, file.data.data(), offset) != 0;
    file.false_cyrillic = path.find("Albertus_Medium") != std::string::npos || path.find("albr85w") != std::string::npos;
    file.wide_accents = path.find("DFPGB") != std::string::npos || path.find("DFGB") != std::string::npos;
    return file;
}

// Where a character comes from when the asked font lacks it, in this order: the game's fonts, then one of the system's for what none of them has
// (a character of the Japanese text is in no font of the game).  Null past the last one.
static const FontFile* fallback_font(size_t index) {
    static const char* const game_fonts[] = { "Albertus_Medium", "HelveticaLTStd-Roman", "zh_DFPGB_Y9", "ja_DF-MaruMojiRD-W7", "NotoSansKR-Bold",
                                              "DFGB_H7", "MD_Gasung_M" };
    static const char* const system_fonts[] = { "C:/Windows/Fonts/meiryob.ttc", "C:/Windows/Fonts/msgothic.ttc",
                                                "/system/fonts/NotoSansCJK-Regular.ttc", "/system/fonts/DroidSansFallback.ttf" };
    constexpr size_t n_game = sizeof(game_fonts) / sizeof(game_fonts[0]), n_system = sizeof(system_fonts) / sizeof(system_fonts[0]);
    static const FontFile none;
    if (index >= n_game + n_system) return nullptr;
    if (index >= n_game) return &font_file(system_fonts[index - n_game]);
    std::string path;
    if (!VFS_FindFile(std::string(game_fonts[index]) + ".ttf", path) && !VFS_FindFile(std::string(game_fonts[index]) + ".otf", path)) return &none;
    return &font_file(path);
}

// The first font that has the character: the atlas's own, then the fallbacks.
static const FontFile* source_of(const FontFile& primary, int cp) {
    if (primary.has(cp)) return &primary;
    for (size_t i = 0; const FontFile* other = fallback_font(i); ++i)
        if (other->ok && other->has(cp)) return other;
    return nullptr;
}

// Draws into the atlas those of the characters that it does not hold yet: the glyph and its outline mask (the fill widened by kOutlinePx with a soft
// edge), each into its texture.
static void add_glyphs(BakedFont& font, const std::vector<int>& cps) {
    constexpr int R = kOutlinePx, kGap = kOutlinePx * 2 + 1;   // (between two glyphs)
    constexpr int M = R + 1;                                    // (how far around a glyph is uploaded: its outline and what filtering reads)
    struct Tap { int dx, dy; float w; };
    static const std::vector<Tap> taps = [] {
        std::vector<Tap> t;
        for (int dy = -R; dy <= R; ++dy) {
            for (int dx = -R; dx <= R; ++dx) {
                const float w = (float)R + 0.5f - std::sqrt((float)(dx * dx + dy * dy));
                if (w > 0.0f) t.push_back({ dx, dy, std::min(w, 1.0f) });
            }
        }
        return t;
    }();
    std::vector<unsigned char> fill, outline, rgba;
    for (int cp : cps) {
        if (cp < 32 || font.glyphs.count(cp) || font.unavailable.count(cp)) continue;
        const FontFile* src = source_of(*font.primary, cp);
        if (!src) { font.unavailable.insert(cp); continue; }
        SlowScope slow_scope("font", font.font_name + " glyph");
        // FreeType's FT_Set_Pixel_Sizes() sizes the *em square*; the em-based scale matches the original text metrics.
        const float scale = stbtt_ScaleForMappingEmToPixels(&src->info, font.font_size);
        const int glyph = stbtt_FindGlyphIndex(&src->info, cp);
        int advance = 0, bearing = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        stbtt_GetGlyphHMetrics(&src->info, glyph, &advance, &bearing);
        stbtt_GetGlyphBitmapBox(&src->info, glyph, scale, scale, &x0, &y0, &x1, &y1);
        const int w = x1 - x0, h = y1 - y0;
        stbtt_packedchar pc{};
        pc.xadvance = advance * scale;
        if (w > 0 && h > 0) {
            if (font.shelf_x + w + 2 * kGap > font.tex_w) {
                font.shelf_x = 0;
                font.shelf_y += font.shelf_h;
                font.shelf_h = 0;
            }
            if (w + 2 * kGap > font.tex_w || font.shelf_y + h + 2 * kGap > font.tex_h) {
                std::cerr << "[FONT] No room in the atlas of " << font.font_name << " " << font.font_size << " for character " << cp << std::endl;
                font.unavailable.insert(cp);
                continue;
            }
            const int px = font.shelf_x + kGap, py = font.shelf_y + kGap;
            font.shelf_x += w + kGap;
            font.shelf_h = std::max(font.shelf_h, h + kGap);

            const int rw = w + 2 * M, rh = h + 2 * M;
            fill.assign((size_t)rw * rh, 0);
            stbtt_MakeGlyphBitmap(&src->info, fill.data() + (size_t)M * rw + M, w, h, rw, scale, scale, glyph);
            outline = fill;
            // every covered pixel is spread over its neighbourhood
            for (int y = M; y < M + h; ++y) {
                for (int x = M; x < M + w; ++x) {
                    const int a = fill[(size_t)y * rw + x];
                    if (!a) continue;
                    for (const Tap& t : taps) {
                        unsigned char& o = outline[(size_t)(y + t.dy) * rw + (x + t.dx)];
                        const int v = (int)(a * t.w);
                        if (v > o) o = (unsigned char)v;
                    }
                }
            }
            auto upload = [&](GLuint id, const std::vector<unsigned char>& alpha) {
                rgba.assign((size_t)rw * rh * 4, 255);
                for (size_t i = 0; i < (size_t)rw * rh; ++i) rgba[i * 4 + 3] = alpha[i];
                glBindTexture(GL_TEXTURE_2D, id);
                glTexSubImage2D(GL_TEXTURE_2D, 0, px - M, py - M, rw, rh, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
            };
            upload(font.gl_tex_id, fill);
            upload(font.gl_outer_tex_id, outline);

            pc.x0 = (unsigned short)px;
            pc.y0 = (unsigned short)py;
            pc.x1 = (unsigned short)(px + w);
            pc.y1 = (unsigned short)(py + h);
            pc.xoff = (float)x0;
            pc.yoff = (float)y0;
            pc.xoff2 = (float)x1;
            pc.yoff2 = (float)y1;
        }
        font.glyphs[cp] = pc;
    }
}

static BakedFont* get_or_load_font(const std::string& font_name, float font_size) {
    SlowScope slow_scope("font", font_name + " " + std::to_string((int)font_size));
    if (font_size <= 0.0f) font_size = 20.0f;
    std::string key = font_name + "_" + std::to_string((int)font_size);
    auto it = s_fonts.find(key);
    if (it != s_fonts.end()) {
        BakedFont& have = it->second;
        if (have.charset_version == s_charset_version) return &have;
        // The language changed: the atlas stays if it was made large enough for all the characters wanted now, otherwise a new one is begun.  (The old
        // textures stay: the meshes made with them still use them.)
        if (std::all_of(s_charset.begin(), s_charset.end(), [&](int cp) { return have.asked.count(cp) != 0; })) {
            have.charset_version = s_charset_version;
            return &have;
        }
    }

    std::string font_path;
    if (!find_font_file(font_name, font_path)) {
        std::cerr << "[FONT] Could not find font file for: " << font_name << std::endl;
        return nullptr;
    }

    const FontFile& primary = font_file(font_path);
    if (!primary.ok) {
        std::cerr << "[FONT] Failed to read font: " << font_path << std::endl;
        return nullptr;
    }

    BakedFont bf;
    bf.font_name = font_name;
    bf.font_size = font_size;

    bf.primary = &primary;
    {
        int a = 0, d = 0, lg = 0;
        stbtt_GetFontVMetrics(&primary.info, &a, &d, &lg);
        const float scale = stbtt_ScaleForMappingEmToPixels(&primary.info, font_size);
        bf.ascent = a * scale;
        bf.descent = d * scale;
        bf.line_gap = lg * scale;
        bf.line_height = (a - d + lg) * scale;
        bf.baseline = bf.ascent;
    }
    // The Russian and the Korean font place their letters high and low in the line (the labels are laid out for the Latin one: Korean names lay on
    // the bar below them): their letters are centred where the Latin font's capitals are, in a line of its height.  (In em: line, baseline.)
    static const struct { const char* name; float line, baseline; } placed[] = { { "HelveticaLTStd-Roman", 1.233f, 0.958f }, { "MD_Gasung_M", 1.233f, 0.968f } };
    for (const auto& p : placed) {
        if (font_name != p.name) continue;
        bf.line_height = p.line * font_size;
        bf.ascent = bf.baseline = p.baseline * font_size;
        bf.line_gap = 0.0f;
    }

    // The atlas is a square with room for the Latin characters and all of the language's, so that it never has to grow while texts use it (their
    // meshes hold places as fractions of its size).  (A Latin cell is narrower than a Chinese one.)
    const size_t n_wide = (size_t)std::count_if(s_charset.begin(), s_charset.end(), [](int cp) { return cp >= 0x1100; });
    const size_t n_narrow = 200 + s_charset.size() - n_wide;
    const float wide = 0.95f * font_size + 5.5f;
    const float area = (float)n_narrow * (0.65f * font_size + 5.5f) * (font_size + 5.5f) + (float)n_wide * wide * wide;
    int tex_w = font_size > 28.0f ? 1024 : 512;
    while (tex_w < 4096 && (float)tex_w * tex_w < 1.08f * area) tex_w *= 2;
    const int tex_h = tex_w;
    bf.tex_w = tex_w;
    bf.tex_h = tex_h;
    bf.asked.insert(s_charset.begin(), s_charset.end());
    bf.charset_version = s_charset_version;

    // (left unfilled: only what add_glyphs uploads is ever read)
    auto empty_texture = [&]() {
        GLuint id = 0;
        glGenTextures(1, &id);
        glBindTexture(GL_TEXTURE_2D, id);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tex_w, tex_h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        return id;
    };
    bf.gl_tex_id = empty_texture();
    bf.gl_outer_tex_id = empty_texture();

    bf.tex_name = "FontTexture_" + font_name + "_" + std::to_string((int)font_size) + "_" + std::to_string(++s_bake_counter);
    TextureManager_Register(bf.tex_name, bf.gl_tex_id, tex_w, tex_h);
    TextureManager_Register(bf.tex_name + "_outer", bf.gl_outer_tex_id, tex_w, tex_h);

    if (Log_Verbose()) std::cout << "[FONT] New atlas for font '" << font_name << "' (" << (int)font_size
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

// Whether a line may end between two characters that no space separates: next to a Chinese or Japanese character, but not before closing punctuation,
// small kana and the like, and not after an opening bracket.
static bool may_break_between(int before, int after) {
    auto ideographic = [](int c) { return (c >= 0x3000 && c <= 0x30FF) || (c >= 0x3400 && c <= 0x9FFF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFF00 && c <= 0xFF60); };
    if (!ideographic(before) && !ideographic(after)) return false;
    static const std::unordered_set<int> never_first = { 0x3001, 0x3002, 0xFF0C, 0xFF0E, 0xFF01, 0xFF1F, 0xFF1A, 0xFF1B, 0xFF09, 0x300D, 0x300F, 0x3011, 0x300B,
        0x3009, 0x30FC, 0x2026, 0x30FB, 0x3041, 0x3043, 0x3045, 0x3047, 0x3049, 0x3063, 0x3083, 0x3085, 0x3087, 0x30A1, 0x30A3, 0x30A5, 0x30A7, 0x30A9, 0x30C3,
        0x30E3, 0x30E5, 0x30E7, 0x3005, ',', '.', '!', '?', ':', ';', ')', '%' };
    static const std::unordered_set<int> never_last = { 0xFF08, 0x300C, 0x300E, 0x3010, 0x300A, 0x3008, '(' };
    return never_first.count(after) == 0 && never_last.count(before) == 0;
}

// Host_SetFontCharacters(text): the characters beyond the Latin ones that the atlases need room for from now on (any text that contains them all).
static int l_SetFontCharacters(lua_State* L) {
    size_t len = 0;
    const char* text = luaL_checklstring(L, 1, &len);
    std::set<int> wanted;
    for (int cp : decode_utf8(std::string(text, len)))
        if (cp > 0xFF) wanted.insert(cp);
    if (wanted != s_charset) {
        s_charset.swap(wanted);
        ++s_charset_version;
    }
    return 0;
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

    BakedFont* font = get_or_load_font(fontName, fontSize);
    if (!font) {
        lua_pushstring(L, "");
        push_vec2_zero(L);
        push_vec2_zero(L);
        lua_pushnumber(L, 0);
        return 4;
    }

    // Check mesh cache (a mesh holds places in one atlas: its name is part of the key)
    std::string ckey = font->tex_name + "_" + text + "_" + h_align + "_" + (normalized_space ? "1" : "0") +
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

    const std::vector<int> cps = decode_utf8(text);
    add_glyphs(*font, { ' ' });   // (wrapping measures it, whether the text has one or not)
    add_glyphs(*font, cps);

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
            bool spaced = false;   // (a space stood before the word: it goes back in when the word joins the line)
            auto flush_word = [&]() {
                if (word.empty()) return;
                std::vector<int> trial = cur;
                if (!trial.empty() && spaced) trial.push_back(' ');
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
                if (cp == ' ') { flush_word(); spaced = true; continue; }
                // Chinese and Japanese are written without spaces: a line may also end between two characters
                if (!word.empty() && may_break_between(word.back(), cp)) { flush_word(); spaced = false; }
                word.push_back(cp);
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
    lua_register(L, "Host_SetFontCharacters", l_SetFontCharacters);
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
