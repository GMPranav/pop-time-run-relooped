// GLSL programs: the OpenGL 2.0 entry points are loaded by hand (opengl32.dll does not export them), the game's shader files (GLSL ES 1.00,
// .vsh / .fsh from the data folders) are converted to desktop GLSL 1.20 and compiled on first use (GLShaders_Get), programs written directly in GLSL 1.20
// can be registered by name (GLShaders_RegisterEmbedded), and a few vertex-buffer helpers.

#include "gl_shaders.h"
#include "log.h"
#include "../vfs/vfs.h"
#include <SDL.h>
#ifdef _WIN32
#include <windows.h>
#endif
#include <GL/gl.h>
#include "platform_compat.h"
#include <iostream>
#include <unordered_map>
#include <fstream>
#include <sstream>

// ---------------------------------------------------------------------------
// OpenGL 2.0 entry points (not exported by opengl32.dll)
// ---------------------------------------------------------------------------
#ifndef APIENTRYP
#define APIENTRYP APIENTRY *
#endif
typedef char GLchar_t;
typedef ptrdiff_t GLsizeiptr_t;

#define GL_FRAGMENT_SHADER_ 0x8B30
#define GL_VERTEX_SHADER_ 0x8B31
#define GL_COMPILE_STATUS_ 0x8B81
#define GL_LINK_STATUS_ 0x8B82
#define GL_INFO_LOG_LENGTH_ 0x8B84
#define GL_ACTIVE_UNIFORMS_ 0x8B86
#define GL_ACTIVE_UNIFORM_MAX_LENGTH_ 0x8B87
#define GL_STATIC_DRAW_ 0x88E4

typedef GLuint (APIENTRYP PFN_CreateShader)(GLenum);
typedef void (APIENTRYP PFN_ShaderSource)(GLuint, GLsizei, const GLchar_t* const*, const GLint*);
typedef void (APIENTRYP PFN_CompileShader)(GLuint);
typedef void (APIENTRYP PFN_GetShaderiv)(GLuint, GLenum, GLint*);
typedef void (APIENTRYP PFN_GetShaderInfoLog)(GLuint, GLsizei, GLsizei*, GLchar_t*);
typedef GLuint (APIENTRYP PFN_CreateProgram)(void);
typedef void (APIENTRYP PFN_AttachShader)(GLuint, GLuint);
typedef void (APIENTRYP PFN_BindAttribLocation)(GLuint, GLuint, const GLchar_t*);
typedef void (APIENTRYP PFN_LinkProgram)(GLuint);
typedef void (APIENTRYP PFN_GetProgramiv)(GLuint, GLenum, GLint*);
typedef void (APIENTRYP PFN_GetProgramInfoLog)(GLuint, GLsizei, GLsizei*, GLchar_t*);
typedef void (APIENTRYP PFN_DeleteShader)(GLuint);
typedef void (APIENTRYP PFN_UseProgram)(GLuint);
typedef void (APIENTRYP PFN_GetActiveUniform)(GLuint, GLuint, GLsizei, GLsizei*, GLint*, GLenum*, GLchar_t*);
typedef GLint (APIENTRYP PFN_GetUniformLocation)(GLuint, const GLchar_t*);
typedef void (APIENTRYP PFN_Uniform1i)(GLint, GLint);
typedef void (APIENTRYP PFN_Uniform1f)(GLint, GLfloat);
typedef void (APIENTRYP PFN_Uniform2f)(GLint, GLfloat, GLfloat);
typedef void (APIENTRYP PFN_Uniform3f)(GLint, GLfloat, GLfloat, GLfloat);
typedef void (APIENTRYP PFN_Uniform4f)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
typedef void (APIENTRYP PFN_Uniform1fv)(GLint, GLsizei, const GLfloat*);
typedef void (APIENTRYP PFN_UniformMatrix4fv)(GLint, GLsizei, GLboolean, const GLfloat*);
typedef void (APIENTRYP PFN_VertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
typedef void (APIENTRYP PFN_EnableVertexAttribArray)(GLuint);
typedef void (APIENTRYP PFN_DisableVertexAttribArray)(GLuint);
typedef void (APIENTRYP PFN_GenBuffers)(GLsizei, GLuint*);
typedef void (APIENTRYP PFN_BindBuffer)(GLenum, GLuint);
typedef void (APIENTRYP PFN_BufferData)(GLenum, GLsizeiptr_t, const void*, GLenum);
typedef void (APIENTRYP PFN_DeleteBuffers)(GLsizei, const GLuint*);
typedef void (APIENTRYP PFN_BlendFuncSeparate)(GLenum, GLenum, GLenum, GLenum);

static PFN_CreateShader p_CreateShader;
static PFN_ShaderSource p_ShaderSource;
static PFN_CompileShader p_CompileShader;
static PFN_GetShaderiv p_GetShaderiv;
static PFN_GetShaderInfoLog p_GetShaderInfoLog;
static PFN_CreateProgram p_CreateProgram;
static PFN_AttachShader p_AttachShader;
static PFN_BindAttribLocation p_BindAttribLocation;
static PFN_LinkProgram p_LinkProgram;
static PFN_GetProgramiv p_GetProgramiv;
static PFN_GetProgramInfoLog p_GetProgramInfoLog;
static PFN_DeleteShader p_DeleteShader;
static PFN_UseProgram p_UseProgram;
static PFN_GetActiveUniform p_GetActiveUniform;
static PFN_GetUniformLocation p_GetUniformLocation;
static PFN_Uniform1i p_Uniform1i;
static PFN_Uniform1f p_Uniform1f;
static PFN_Uniform2f p_Uniform2f;
static PFN_Uniform3f p_Uniform3f;
static PFN_Uniform4f p_Uniform4f;
static PFN_Uniform1fv p_Uniform1fv;
static PFN_UniformMatrix4fv p_UniformMatrix4fv;
static PFN_VertexAttribPointer p_VertexAttribPointer;
static PFN_EnableVertexAttribArray p_EnableVertexAttribArray;
static PFN_DisableVertexAttribArray p_DisableVertexAttribArray;
static PFN_GenBuffers p_GenBuffers;
static PFN_BindBuffer p_BindBuffer;
static PFN_BufferData p_BufferData;
static PFN_DeleteBuffers p_DeleteBuffers;
static PFN_BlendFuncSeparate p_BlendFuncSeparate;

static bool s_available = false;
static bool s_enabled = true;
static std::unordered_map<std::string, GLShaderProgram> s_programs;
static std::unordered_map<std::string, std::pair<std::string, std::string>> s_embedded;   // name -> (vs, fs) sources written in code

template <typename T>
static bool load_proc(T& fn, const char* name) {
    fn = reinterpret_cast<T>(TR_GetGLProc(name));
    return fn != nullptr;
}

bool GLShaders_Init() {
    bool ok = true;
    ok &= load_proc(p_CreateShader, "glCreateShader");
    ok &= load_proc(p_ShaderSource, "glShaderSource");
    ok &= load_proc(p_CompileShader, "glCompileShader");
    ok &= load_proc(p_GetShaderiv, "glGetShaderiv");
    ok &= load_proc(p_GetShaderInfoLog, "glGetShaderInfoLog");
    ok &= load_proc(p_CreateProgram, "glCreateProgram");
    ok &= load_proc(p_AttachShader, "glAttachShader");
    ok &= load_proc(p_BindAttribLocation, "glBindAttribLocation");
    ok &= load_proc(p_LinkProgram, "glLinkProgram");
    ok &= load_proc(p_GetProgramiv, "glGetProgramiv");
    ok &= load_proc(p_GetProgramInfoLog, "glGetProgramInfoLog");
    ok &= load_proc(p_DeleteShader, "glDeleteShader");
    ok &= load_proc(p_UseProgram, "glUseProgram");
    ok &= load_proc(p_GetActiveUniform, "glGetActiveUniform");
    ok &= load_proc(p_GetUniformLocation, "glGetUniformLocation");
    ok &= load_proc(p_Uniform1i, "glUniform1i");
    ok &= load_proc(p_Uniform1f, "glUniform1f");
    ok &= load_proc(p_Uniform2f, "glUniform2f");
    ok &= load_proc(p_Uniform3f, "glUniform3f");
    ok &= load_proc(p_Uniform4f, "glUniform4f");
    ok &= load_proc(p_Uniform1fv, "glUniform1fv");
    ok &= load_proc(p_UniformMatrix4fv, "glUniformMatrix4fv");
    ok &= load_proc(p_VertexAttribPointer, "glVertexAttribPointer");
    ok &= load_proc(p_EnableVertexAttribArray, "glEnableVertexAttribArray");
    ok &= load_proc(p_DisableVertexAttribArray, "glDisableVertexAttribArray");
    ok &= load_proc(p_GenBuffers, "glGenBuffers");
    ok &= load_proc(p_BindBuffer, "glBindBuffer");
    ok &= load_proc(p_BufferData, "glBufferData");
    ok &= load_proc(p_DeleteBuffers, "glDeleteBuffers");
    ok &= load_proc(p_BlendFuncSeparate, "glBlendFuncSeparate");
    s_available = ok;
    std::cout << "[SHADER] GLSL entry points " << (ok ? "available" : "MISSING (falling back to fixed function)") << std::endl;
    return ok;
}

bool GLShaders_Available() { return s_available && s_enabled; }
void GLShaders_SetEnabled(bool enabled) { s_enabled = enabled; }

static bool read_text(const std::string& virtual_path, std::string& out) {
    std::string real;
    if (!VFS_Resolve(virtual_path, real)) return false;
    std::ifstream f(real, std::ios::binary);
    if (!f.is_open()) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

// "#if defined NAME" -> "#if defined(NAME)": the shaders use the first spelling, which the preprocessor of gl4es (Android) does not know.
static std::string parenthesize_defined(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 64);
    for (size_t i = 0; i < s.size();) {
        const bool word_start = (i == 0) || !(isalnum((unsigned char)s[i - 1]) || s[i - 1] == '_');
        if (word_start && s.compare(i, 7, "defined") == 0 && i + 7 < s.size() && (s[i + 7] == ' ' || s[i + 7] == '\t')) {
            size_t j = i + 7;
            while (j < s.size() && (s[j] == ' ' || s[j] == '\t')) ++j;
            if (j < s.size() && (isalpha((unsigned char)s[j]) || s[j] == '_')) {
                size_t k = j;
                while (k < s.size() && (isalnum((unsigned char)s[k]) || s[k] == '_')) ++k;
                out += "defined(" + s.substr(j, k - j) + ")";
                i = k;
                continue;
            }
        }
        out.push_back(s[i++]);
    }
    return out;
}

// GLSL ES 1.00 -> desktop GLSL 1.20.
static std::string convert_source(const std::string& src0) {
    const std::string src = parenthesize_defined(src0);
    std::string body;
    size_t vpos = src.find("#version");
    size_t line_end = 0;
    if (vpos != std::string::npos) {
        line_end = src.find('\n', vpos);
        if (line_end == std::string::npos) line_end = src.size();
        body = src.substr(0, vpos) + src.substr(line_end);
    } else {
        body = src;
    }
    return std::string("#version 120\n#define highp\n#define mediump\n#define lowp\n#line 1\n") + body;
}

static GLuint compile_stage(unsigned type, const std::string& source, const std::string& label) {
    GLuint sh = p_CreateShader(type);
    // (a source that ends in "#endif" without a line break is refused by some compilers: "preprocessor expected #endif")
    const std::string terminated = (!source.empty() && source.back() != '\n') ? source + "\n" : source;
    const GLchar_t* ptr = terminated.c_str();
    p_ShaderSource(sh, 1, &ptr, nullptr);
    p_CompileShader(sh);
    GLint status = 0;
    p_GetShaderiv(sh, GL_COMPILE_STATUS_, &status);
    if (!status) {
        GLint len = 0;
        p_GetShaderiv(sh, GL_INFO_LOG_LENGTH_, &len);
        std::string log((size_t)(len > 1 ? len : 1), '\0');
        p_GetShaderInfoLog(sh, (GLsizei)log.size(), nullptr, &log[0]);
        std::cerr << "[SHADER] compile error in " << label << ":\n" << log.c_str() << std::endl;
        p_DeleteShader(sh);
        return 0;
    }
    return sh;
}

const GLShaderProgram* GLShaders_Get(const std::string& name) {
    if (!GLShaders_Available() || name.empty()) return nullptr;
    auto it = s_programs.find(name);
    if (it != s_programs.end()) return it->second.valid ? &it->second : nullptr;

    const Uint64 t_begin = SDL_GetPerformanceCounter();
    GLShaderProgram prog;
    prog.name = name;

    std::string vs, fs;
    bool have_vs = false, have_fs = false;
    auto emb = s_embedded.find(name);
    if (emb != s_embedded.end()) { vs = emb->second.first; fs = emb->second.second; have_vs = have_fs = true; }
    else {
    have_vs = read_text("Media/PRELOAD/SHADERS_HIGH_END/" + name + "_ios.vsh", vs) ||
                   read_text("Media/PRELOAD/SHADERS/" + name + "_ios.vsh", vs);
    have_fs = read_text("Media/PRELOAD/SHADERS/" + name + "_ios.fsh", fs) ||
                   read_text("Media/PRELOAD/SHADERS_HIGH_END/" + name + "_ios.fsh", fs);
    }
    if (!have_vs || !have_fs) {
        s_programs[name] = prog;
        return nullptr;
    }

    // The Quest Map's shaders bend and twist the map sideways in clip space, i.e. in units of the window's width: on a window wider than the game's box
    // (screen fit) the box's share of the width, u_QuestXScale, shrinks both, so the map looks inside the box as it does at the native shape.
    if (name.find("uestmap") != std::string::npos || name.find("QUESTMAP") != std::string::npos) {
        auto replace_once = [&](const char* from, const char* to) { const size_t p = vs.find(from); if (p != std::string::npos) vs.replace(p, strlen(from), to); };
        replace_once("uniform highp vec4 u_BendParameters;", "uniform highp vec4 u_BendParameters;\nuniform highp float u_QuestXScale;");
        replace_once("* u_BendParameters.zw;", "* u_BendParameters.zw * vec2(u_QuestXScale, 1.0);");
        replace_once("* (0.6 - depth/2.0);", "* (0.6 - depth/2.0) * u_QuestXScale;");
    }
    GLuint v = compile_stage(GL_VERTEX_SHADER_, convert_source(vs), name + ".vsh");
    GLuint f = v ? compile_stage(GL_FRAGMENT_SHADER_, convert_source(fs), name + ".fsh") : 0;
    if (!v || !f) {
        if (v) p_DeleteShader(v);
        if (f) p_DeleteShader(f);
        s_programs[name] = prog;
        return nullptr;
    }

    GLuint p = p_CreateProgram();
    p_AttachShader(p, v);
    p_AttachShader(p, f);
    p_BindAttribLocation(p, ATTR_POSITION, "a_Position");
    p_BindAttribLocation(p, ATTR_NORMAL, "a_Normal");
    p_BindAttribLocation(p, ATTR_TEXCOORD, "a_TexCoord");
    p_BindAttribLocation(p, ATTR_COLOR, "a_Color");
    p_BindAttribLocation(p, ATTR_BLENDWEIGHT, "a_BlendWeight");
    p_BindAttribLocation(p, ATTR_BLENDINDICES, "a_BlendIndices");
    p_LinkProgram(p);
    p_DeleteShader(v);
    p_DeleteShader(f);

    GLint linked = 0;
    p_GetProgramiv(p, GL_LINK_STATUS_, &linked);
    if (!linked) {
        GLint len = 0;
        p_GetProgramiv(p, GL_INFO_LOG_LENGTH_, &len);
        std::string log((size_t)(len > 1 ? len : 1), '\0');
        p_GetProgramInfoLog(p, (GLsizei)log.size(), nullptr, &log[0]);
        std::cerr << "[SHADER] link error in " << name << ":\n" << log.c_str() << std::endl;
        s_programs[name] = prog;
        return nullptr;
    }

    prog.program = p;
    prog.valid = true;

    GLint count = 0, max_len = 0;
    p_GetProgramiv(p, GL_ACTIVE_UNIFORMS_, &count);
    p_GetProgramiv(p, GL_ACTIVE_UNIFORM_MAX_LENGTH_, &max_len);
    std::string buf((size_t)(max_len > 1 ? max_len : 64), '\0');
    for (GLint i = 0; i < count; ++i) {
        GLsizei len = 0;
        GLint size = 0;
        GLenum type = 0;
        p_GetActiveUniform(p, (GLuint)i, (GLsizei)buf.size(), &len, &size, &type, &buf[0]);
        GLShaderUniform u;
        u.name.assign(buf.c_str(), (size_t)len);
        u.location = p_GetUniformLocation(p, u.name.c_str());
        size_t br = u.name.find('[');
        if (br != std::string::npos) u.name.resize(br);
        u.type = type;
        u.size = size;
        prog.uniforms.push_back(u);
        if (u.name == "u_WorldViewProjectionMatrix") prog.u_wvp = u.location;
        else if (u.name == "u_WorldMatrix") prog.u_world = u.location;
        else if (u.name == "u_WorldMatrixInverse") prog.u_world_inv = u.location;
        else if (u.name == "u_WorldViewMatrixInverse") prog.u_worldview_inv = u.location;
        else if (u.name == "u_MaterialDiffuseTexture") prog.u_diffuse = u.location;
        else if (u.name == "u_BoneMatrices") { prog.u_bones = u.location; prog.u_bones_size = size; prog.bones_type = type; }
    }

    {
        // Compiling on first use costs a hitch in the frame that first draws something with the shader.
        static int slow_logged = 0;
        const double ms = (double)(SDL_GetPerformanceCounter() - t_begin) * 1000.0 / (double)SDL_GetPerformanceFrequency();
        Log_AddAssetTime("shader", ms);
        if (ms > 10.0 && slow_logged++ < 80) std::cout << "[SHADER] compiled '" << name << "' in " << (int)ms << " ms" << std::endl;
    }
    auto ins = s_programs.emplace(name, std::move(prog));
    return &ins.first->second;
}

void GLShaders_Use(unsigned program) { if (p_UseProgram) p_UseProgram(program); }
void GLShaders_Uniform1i(int loc, int v) { if (loc >= 0) p_Uniform1i(loc, v); }
void GLShaders_Uniform1f(int loc, float v) { if (loc >= 0) p_Uniform1f(loc, v); }
void GLShaders_Uniform2f(int loc, float a, float b) { if (loc >= 0) p_Uniform2f(loc, a, b); }
void GLShaders_Uniform3f(int loc, float a, float b, float c) { if (loc >= 0) p_Uniform3f(loc, a, b, c); }
void GLShaders_Uniform4f(int loc, float a, float b, float c, float d) { if (loc >= 0) p_Uniform4f(loc, a, b, c, d); }
void GLShaders_UniformMatrix4(int loc, int count, const float* m) { if (loc >= 0) p_UniformMatrix4fv(loc, count, GL_FALSE, m); }
void GLShaders_Uniform1fv(int loc, int count, const float* v) { if (loc >= 0) p_Uniform1fv(loc, count, v); }

unsigned GLShaders_CreateBuffer(unsigned target, const void* data, size_t bytes) {
    GLuint b = 0;
    p_GenBuffers(1, &b);
    p_BindBuffer(target, b);
    p_BufferData(target, (GLsizeiptr_t)bytes, data, GL_STATIC_DRAW_);
    p_BindBuffer(target, 0);
    return b;
}
void GLShaders_BindBuffer(unsigned target, unsigned buffer) { p_BindBuffer(target, buffer); }
void GLShaders_DeleteBuffer(unsigned buffer) { if (buffer) p_DeleteBuffers(1, &buffer); }
void GLShaders_VertexAttrib(unsigned slot, int components, unsigned gl_type, bool normalized, int stride, size_t offset) {
    p_VertexAttribPointer(slot, components, gl_type, normalized ? GL_TRUE : GL_FALSE, stride, reinterpret_cast<const void*>(offset));
}
void GLShaders_EnableAttrib(unsigned slot, bool enable) {
    if (enable) p_EnableVertexAttribArray(slot); else p_DisableVertexAttribArray(slot);
}

void GLShaders_BlendFuncSeparate(unsigned src_rgb, unsigned dst_rgb, unsigned src_a, unsigned dst_a) {
    if (p_BlendFuncSeparate) p_BlendFuncSeparate(src_rgb, dst_rgb, src_a, dst_a);
}

// Registers a program written directly in GLSL 1.20 (not converted); compiled on first GLShaders_Get(name).
void GLShaders_RegisterEmbedded(const std::string& name, const std::string& vs, const std::string& fs) {
    s_embedded[name] = { vs, fs };
}
