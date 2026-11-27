// Post effects: the scene is drawn into an off-screen target (with multisampling and the render scale of the settings) and brought to the window
// with the weather preset's colour grading and bloom.  PostFX_BeginScene / EndScene bracket the world pass of the renderer.

#include "postfx.h"
#include "texture_manager.h"
#include <SDL.h>
#ifdef _WIN32
#include <windows.h>
#endif
#include <GL/gl.h>
#include "platform_compat.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>

#ifndef APIENTRYP
#define APIENTRYP APIENTRY *
#endif
typedef char pf_char;
typedef ptrdiff_t pf_sizeiptr;

#define PF_FRAMEBUFFER 0x8D40
#define PF_RENDERBUFFER 0x8D41
#define PF_COLOR_ATTACHMENT0 0x8CE0
#define PF_DEPTH_ATTACHMENT 0x8D00
#define PF_DEPTH_COMPONENT24 0x81A6
#define PF_DEPTH24_STENCIL8 0x88F0
#define PF_DEPTH_STENCIL_ATTACHMENT 0x821A
#define PF_READ_FRAMEBUFFER 0x8CA8
#define PF_DRAW_FRAMEBUFFER 0x8CA9
#define PF_MAX_SAMPLES 0x8D57
#define PF_FRAMEBUFFER_COMPLETE 0x8CD5
#define PF_CLAMP_TO_EDGE 0x812F
#define PF_TEXTURE0 0x84C0
#define PF_FRAGMENT_SHADER 0x8B30
#define PF_VERTEX_SHADER 0x8B31
#define PF_COMPILE_STATUS 0x8B81
#define PF_LINK_STATUS 0x8B82

typedef void (APIENTRYP PF_GenFramebuffers)(GLsizei, GLuint*);
typedef void (APIENTRYP PF_BindFramebuffer)(GLenum, GLuint);
typedef void (APIENTRYP PF_FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
typedef GLenum (APIENTRYP PF_CheckFramebufferStatus)(GLenum);
typedef void (APIENTRYP PF_GenRenderbuffers)(GLsizei, GLuint*);
typedef void (APIENTRYP PF_BindRenderbuffer)(GLenum, GLuint);
typedef void (APIENTRYP PF_RenderbufferStorage)(GLenum, GLenum, GLsizei, GLsizei);
typedef void (APIENTRYP PF_FramebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint);
typedef void (APIENTRYP PF_RenderbufferStorageMultisample)(GLenum, GLsizei, GLenum, GLsizei, GLsizei);
typedef void (APIENTRYP PF_BlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
typedef void (APIENTRYP PF_DeleteFramebuffers)(GLsizei, const GLuint*);
typedef void (APIENTRYP PF_DeleteRenderbuffers)(GLsizei, const GLuint*);
typedef void (APIENTRYP PF_ActiveTexture)(GLenum);
typedef GLuint (APIENTRYP PF_CreateShader)(GLenum);
typedef void (APIENTRYP PF_ShaderSource)(GLuint, GLsizei, const pf_char* const*, const GLint*);
typedef void (APIENTRYP PF_CompileShader)(GLuint);
typedef void (APIENTRYP PF_GetShaderiv)(GLuint, GLenum, GLint*);
typedef void (APIENTRYP PF_GetShaderInfoLog)(GLuint, GLsizei, GLsizei*, pf_char*);
typedef GLuint (APIENTRYP PF_CreateProgram)(void);
typedef void (APIENTRYP PF_AttachShader)(GLuint, GLuint);
typedef void (APIENTRYP PF_LinkProgram)(GLuint);
typedef void (APIENTRYP PF_GetProgramiv)(GLuint, GLenum, GLint*);
typedef void (APIENTRYP PF_UseProgram)(GLuint);
typedef GLint (APIENTRYP PF_GetUniformLocation)(GLuint, const pf_char*);
typedef void (APIENTRYP PF_Uniform1i)(GLint, GLint);
typedef void (APIENTRYP PF_Uniform1f)(GLint, GLfloat);
typedef void (APIENTRYP PF_Uniform2f)(GLint, GLfloat, GLfloat);
typedef void (APIENTRYP PF_Uniform3f)(GLint, GLfloat, GLfloat, GLfloat);
typedef void (APIENTRYP PF_Uniform4f)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);

static PF_GenFramebuffers gl_GenFramebuffers;
static PF_BindFramebuffer gl_BindFramebuffer;
static PF_FramebufferTexture2D gl_FramebufferTexture2D;
static PF_CheckFramebufferStatus gl_CheckFramebufferStatus;
static PF_GenRenderbuffers gl_GenRenderbuffers;
static PF_BindRenderbuffer gl_BindRenderbuffer;
static PF_RenderbufferStorage gl_RenderbufferStorage;
static PF_FramebufferRenderbuffer gl_FramebufferRenderbuffer;
static PF_RenderbufferStorageMultisample gl_RenderbufferStorageMultisample;
static PF_BlitFramebuffer gl_BlitFramebuffer;
static PF_DeleteFramebuffers gl_DeleteFramebuffers;
static PF_DeleteRenderbuffers gl_DeleteRenderbuffers;
static PF_ActiveTexture gl_ActiveTexture;
static PF_CreateShader gl_CreateShader;
static PF_ShaderSource gl_ShaderSource;
static PF_CompileShader gl_CompileShader;
static PF_GetShaderiv gl_GetShaderiv;
static PF_GetShaderInfoLog gl_GetShaderInfoLog;
static PF_CreateProgram gl_CreateProgram;
static PF_AttachShader gl_AttachShader;
static PF_LinkProgram gl_LinkProgram;
static PF_GetProgramiv gl_GetProgramiv;
static PF_UseProgram gl_UseProgram;
static PF_GetUniformLocation gl_GetUniformLocation;
static PF_Uniform1i gl_Uniform1i;
static PF_Uniform1f gl_Uniform1f;
static PF_Uniform2f gl_Uniform2f;
static PF_Uniform3f gl_Uniform3f;
static PF_Uniform4f gl_Uniform4f;

template <typename T>
static bool pf_load(T& fn, const char* name, const char* ext_name = nullptr) {
    fn = reinterpret_cast<T>(TR_GetGLProc(name));
    if (!fn && ext_name) fn = reinterpret_cast<T>(TR_GetGLProc(ext_name));
    return fn != nullptr;
}

// ---------------------------------------------------------------------------
// Shaders.  Maths copied from the original PMaterial_BloomMask / Blur / Compositing_BL_CG
// shaders (GLSL ES 1.00 there), re-targeted at desktop GLSL 1.20 with the fixed-function
// vertex inputs so no attribute plumbing is needed.
// ---------------------------------------------------------------------------
static const char* k_vs =
    "#version 120\n"
    "varying vec2 v_TexCoord;\n"
    "void main(){ v_TexCoord = gl_MultiTexCoord0.xy; gl_Position = gl_Vertex; }\n";

static const char* k_fs_mask =
    "#version 120\n"
    "uniform sampler2D u_InputTexture;\n"
    "uniform vec3 u_BloomMaskParamaters;\n"   // x = ThresholdMin, y = ThresholdMax, z = SkyFactor
    "varying vec2 v_TexCoord;\n"
    "void main(){\n"
    " vec4 color = texture2D(u_InputTexture, v_TexCoord);\n"
    " float luminance = dot(color.rgb, vec3(0.299, 0.587, 0.114));\n"
    " float bloom = (luminance - u_BloomMaskParamaters.x) * u_BloomMaskParamaters.y * mix(u_BloomMaskParamaters.z, 1.0, 1.0 - color.a);\n"
    " gl_FragColor = vec4(bloom);\n"
    "}\n";

static const char* k_fs_blur =
    "#version 120\n"
    "uniform sampler2D u_InputTexture;\n"
    "uniform vec2 u_Step;\n"                   // texel offset direction * 1.0
    "varying vec2 v_TexCoord;\n"
    "void main(){\n"
    " vec4 c = texture2D(u_InputTexture, v_TexCoord - u_Step * 3.5);\n"
    " c += texture2D(u_InputTexture, v_TexCoord - u_Step * 1.5);\n"
    " c += texture2D(u_InputTexture, v_TexCoord);\n"
    " c += texture2D(u_InputTexture, v_TexCoord + u_Step * 1.5);\n"
    " c += texture2D(u_InputTexture, v_TexCoord + u_Step * 3.5);\n"
    " gl_FragColor = c * 0.2;\n"
    "}\n";

// PMaterial_RadialBlur: eight taps from the pixel towards the blur centre (the original computes the
// tap coordinates in the vertex shader, they are linear so the result is the same).
static const char* k_fs_rblur =
    "#version 120\n"
    "uniform sampler2D u_InputTexture;\n"
    "uniform vec2 u_BlurCenter;\n"
    "uniform float u_BlurSize;\n"
    "varying vec2 v_TexCoord;\n"
    "void main(){\n"
    " vec2 delta = (u_BlurCenter - v_TexCoord) * u_BlurSize;\n"
    " vec2 uv = v_TexCoord;\n"
    " vec4 c = vec4(0.0);\n"
    " for (int i = 0; i < 8; ++i) { c += texture2D(u_InputTexture, uv); uv += delta; }\n"
    " gl_FragColor = c / 8.0;\n"
    "}\n";

// PMaterial_GodRaysMask
static const char* k_fs_grmask =
    "#version 120\n"
    "uniform sampler2D u_InputTexture;\n"
    "uniform vec4 u_GodRayColor;\n"
    "varying vec2 v_TexCoord;\n"
    "void main(){\n"
    " vec4 color = texture2D(u_InputTexture, v_TexCoord);\n"
    " float luma = dot(color.rgb, vec3(0.299, 0.587, 0.114));\n"
    " gl_FragColor = vec4(mix(color.rgb, u_GodRayColor.rgb * luma, u_GodRayColor.a), 1.0 - color.a);\n"
    "}\n";

// u_UseBloom / u_UseGrading select the original _UseBloom / _UseColorGrading variants.
static const char* k_fs_comp =
    "#version 120\n"
    "uniform sampler2D u_InputTexture;\n"
    "uniform sampler2D u_BloomTexture1;\n"
    "uniform sampler2D u_BloomTexture2;\n"
    "uniform sampler2D u_BloomTexture3;\n"
    "uniform sampler2D u_ColorGradingTexture;\n"
    "uniform vec3 u_BloomColor;\n"
    "uniform float u_UseBloom;\n"
    "uniform float u_UseGrading;\n"
    "uniform sampler2D u_RadialBlurTexture;\n"
    "uniform sampler2D u_GodRaysTexture;\n"
    "uniform float u_RadialBlurBlend;\n"
    "uniform vec4 u_GodRaysParams;\n"
    "uniform float u_GodAspect;\n"
    "varying vec2 v_TexCoord;\n"
    "vec3 ApplyColorGrading(vec3 color){\n"
    " float slice = color.z * 15.0;\n"
    " float slice1 = floor(slice);\n"
    " float slice2 = ceil(slice);\n"
    " vec2 uv1 = vec2(color.x * 0.05859375 + slice1 * 0.0625 + 0.001953125, 0.9375 * color.y + 0.03125);\n"
    " vec2 uv2 = vec2(color.x * 0.05859375 + slice2 * 0.0625 + 0.001953125, 0.9375 * color.y + 0.03125);\n"
    " vec3 c1 = texture2D(u_ColorGradingTexture, uv1).xyz;\n"
    " vec3 c2 = texture2D(u_ColorGradingTexture, uv2).xyz;\n"
    " return mix(c1, c2, slice - slice1);\n"
    "}\n"
    "void main(){\n"
    " vec4 color = texture2D(u_InputTexture, v_TexCoord);\n"
    " if (u_RadialBlurBlend > 0.0) color.rgb = mix(color.rgb, texture2D(u_RadialBlurTexture, v_TexCoord).rgb, u_RadialBlurBlend);\n"
    " if (u_GodRaysParams.z > 0.0) {\n"
    "  vec4 g = texture2D(u_GodRaysTexture, v_TexCoord);\n"
    "  vec2 d = (u_GodRaysParams.xy - v_TexCoord) * vec2(u_GodAspect, 1.0);\n"
    "  float f = max(0.0, 1.0 - u_GodRaysParams.w * dot(d, d));\n"
    "  color.rgb += u_GodRaysParams.z * g.rgb * f * (1.0 - g.a);\n"
    "  color.rgb = color.rgb / max(1.0, max(color.r, max(color.g, color.b)));\n"
    " }\n"
    " if (u_UseBloom > 0.5) {\n"
    "  float b = texture2D(u_BloomTexture1, v_TexCoord).r + texture2D(u_BloomTexture2, v_TexCoord).r + texture2D(u_BloomTexture3, v_TexCoord).r;\n"
    "  color.rgb = clamp(color.rgb + u_BloomColor * b, 0.0, 1.0);\n"
    " }\n"
    " if (u_UseGrading > 0.5) color.rgb = ApplyColorGrading(clamp(color.rgb, 0.0, 1.0));\n"
    " gl_FragColor = color;\n"
    "}\n";

struct PFProgram {
    GLuint prog = 0;
    GLint loc_input = -1, loc_mask = -1, loc_step = -1;
    GLint loc_bloom[3] = {-1, -1, -1}, loc_lut = -1, loc_bloom_color = -1, loc_use_bloom = -1, loc_use_grading = -1;
    GLint loc_center = -1, loc_size = -1, loc_ray_color = -1, loc_rb_tex = -1, loc_gr_tex = -1, loc_rb_blend = -1, loc_gr_params = -1, loc_gr_aspect = -1;
};

static bool s_enabled = true;
static bool s_init_tried = false;
static bool s_ok = false;
static bool s_active = false;       // scene currently redirected into the FBO
static PFProgram s_mask, s_blur, s_comp, s_rblur, s_grmask;

static GLuint s_scene_fbo = 0, s_scene_tex = 0, s_scene_depth = 0;
// Multisampled scene target (resolved into s_scene_tex before the post passes).
static int s_samples_wanted = 0, s_samples = 0;
static GLuint s_ms_fbo = 0, s_ms_color = 0, s_ms_depth = 0;
static bool s_ms_ok = false;
static int s_scene_w = 0, s_scene_h = 0;

struct PFLevel { GLuint fbo = 0, tex = 0; int w = 0, h = 0; };
static PFLevel s_a[3], s_b[3];       // per bloom level: blur result (A) and ping-pong (B)
static int s_level_base_w = 0, s_level_base_h = 0;

// State of the current frame.
static bool s_use_bloom = false, s_use_grading = false;
static float s_bloom_min = 0, s_bloom_max = 1, s_bloom_sky = 1;
static float s_bloom_color[3] = {1, 1, 1};
static GLuint s_lut_tex = 0;
// Radial blur / god rays of the preset (quarter-size targets, the original's DownSample = 2).
static PFLevel s_fx[5];              // 0 = radial blur A, 1 = radial blur B, 2 = rays mask, 3 = rays A, 4 = rays B
static bool s_use_rb = false, s_use_gr = false;
static float s_rb_blend = 0, s_rb_size = 0.05f, s_rb_center[2] = {0.5f, 0.5f};
static float s_gr_intensity = 0, s_gr_decay = 2, s_gr_size = 0.1f, s_gr_color[4] = {1, 1, 1, 1};
static float s_sun_dir[3] = {0, 1, 0}, s_avatar[3] = {0, 0, 0};
static bool s_has_avatar = false;
static float s_cam_mv[16], s_cam_proj[16];
static bool s_has_cam = false;
static GLint s_saved_vp[4];
static int s_lua_getter = 0;         // registry ref of the preset reader (LUA_NOREF = 0 until created)

void PostFX_SetEnabled(bool enabled) { s_enabled = enabled; }

void PostFX_SetCamera(const float* modelview, const float* projection) {
    if (s_has_cam) return;               // first 3D camera of the frame (the game camera)
    for (int i = 0; i < 16; ++i) { s_cam_mv[i] = modelview[i]; s_cam_proj[i] = projection[i]; }
    s_has_cam = true;
}

// Direction (w = 0) or point (w = 1) -> clip-space xy / w of the game camera, false when behind it.
static bool project(const float v[3], float w, float out[2]) {
    const float* m = s_cam_mv; const float* P = s_cam_proj;
    float e[4], c[4];
    for (int r = 0; r < 4; ++r) e[r] = m[r] * v[0] + m[4 + r] * v[1] + m[8 + r] * v[2] + m[12 + r] * w;
    for (int r = 0; r < 4; ++r) c[r] = P[r] * e[0] + P[4 + r] * e[1] + P[8 + r] * e[2] + P[12 + r] * e[3];
    if (c[3] <= 1e-5f) return false;
    out[0] = c[0] / c[3]; out[1] = c[1] / c[3];
    return true;
}

static GLuint compile(GLenum type, const char* src) {
    GLuint sh = gl_CreateShader(type);
    gl_ShaderSource(sh, 1, &src, nullptr);
    gl_CompileShader(sh);
    GLint ok = 0;
    gl_GetShaderiv(sh, PF_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = {0};
        gl_GetShaderInfoLog(sh, sizeof(log) - 1, nullptr, log);
        std::cerr << "[POSTFX] shader compile error: " << log << std::endl;
        return 0;
    }
    return sh;
}

static bool build(PFProgram& p, const char* fs) {
    GLuint v = compile(PF_VERTEX_SHADER, k_vs), f = compile(PF_FRAGMENT_SHADER, fs);
    if (!v || !f) return false;
    p.prog = gl_CreateProgram();
    gl_AttachShader(p.prog, v);
    gl_AttachShader(p.prog, f);
    gl_LinkProgram(p.prog);
    GLint ok = 0;
    gl_GetProgramiv(p.prog, PF_LINK_STATUS, &ok);
    if (!ok) { std::cerr << "[POSTFX] link failed" << std::endl; return false; }
    auto U = [&](const char* n) { return gl_GetUniformLocation(p.prog, n); };
    p.loc_input = U("u_InputTexture");
    p.loc_mask = U("u_BloomMaskParamaters");
    p.loc_step = U("u_Step");
    p.loc_bloom[0] = U("u_BloomTexture1");
    p.loc_bloom[1] = U("u_BloomTexture2");
    p.loc_bloom[2] = U("u_BloomTexture3");
    p.loc_lut = U("u_ColorGradingTexture");
    p.loc_bloom_color = U("u_BloomColor");
    p.loc_use_bloom = U("u_UseBloom");
    p.loc_use_grading = U("u_UseGrading");
    p.loc_center = U("u_BlurCenter");
    p.loc_size = U("u_BlurSize");
    p.loc_ray_color = U("u_GodRayColor");
    p.loc_rb_tex = U("u_RadialBlurTexture");
    p.loc_gr_tex = U("u_GodRaysTexture");
    p.loc_rb_blend = U("u_RadialBlurBlend");
    p.loc_gr_params = U("u_GodRaysParams");
    p.loc_gr_aspect = U("u_GodAspect");
    return true;
}

static bool init_once() {
    if (s_init_tried) return s_ok;
    s_init_tried = true;
    bool ok = true;
    ok &= pf_load(gl_GenFramebuffers, "glGenFramebuffers", "glGenFramebuffersEXT");
    ok &= pf_load(gl_BindFramebuffer, "glBindFramebuffer", "glBindFramebufferEXT");
    ok &= pf_load(gl_FramebufferTexture2D, "glFramebufferTexture2D", "glFramebufferTexture2DEXT");
    ok &= pf_load(gl_CheckFramebufferStatus, "glCheckFramebufferStatus", "glCheckFramebufferStatusEXT");
    ok &= pf_load(gl_GenRenderbuffers, "glGenRenderbuffers", "glGenRenderbuffersEXT");
    ok &= pf_load(gl_BindRenderbuffer, "glBindRenderbuffer", "glBindRenderbufferEXT");
    ok &= pf_load(gl_RenderbufferStorage, "glRenderbufferStorage", "glRenderbufferStorageEXT");
    ok &= pf_load(gl_FramebufferRenderbuffer, "glFramebufferRenderbuffer", "glFramebufferRenderbufferEXT");
    s_ms_ok = pf_load(gl_RenderbufferStorageMultisample, "glRenderbufferStorageMultisample", "glRenderbufferStorageMultisampleEXT") &&
              pf_load(gl_BlitFramebuffer, "glBlitFramebuffer", "glBlitFramebufferEXT");
    ok &= pf_load(gl_DeleteFramebuffers, "glDeleteFramebuffers", "glDeleteFramebuffersEXT");
    ok &= pf_load(gl_DeleteRenderbuffers, "glDeleteRenderbuffers", "glDeleteRenderbuffersEXT");
    ok &= pf_load(gl_ActiveTexture, "glActiveTexture", "glActiveTextureARB");
    ok &= pf_load(gl_CreateShader, "glCreateShader");
    ok &= pf_load(gl_ShaderSource, "glShaderSource");
    ok &= pf_load(gl_CompileShader, "glCompileShader");
    ok &= pf_load(gl_GetShaderiv, "glGetShaderiv");
    ok &= pf_load(gl_GetShaderInfoLog, "glGetShaderInfoLog");
    ok &= pf_load(gl_CreateProgram, "glCreateProgram");
    ok &= pf_load(gl_AttachShader, "glAttachShader");
    ok &= pf_load(gl_LinkProgram, "glLinkProgram");
    ok &= pf_load(gl_GetProgramiv, "glGetProgramiv");
    ok &= pf_load(gl_UseProgram, "glUseProgram");
    ok &= pf_load(gl_GetUniformLocation, "glGetUniformLocation");
    ok &= pf_load(gl_Uniform1i, "glUniform1i");
    ok &= pf_load(gl_Uniform1f, "glUniform1f");
    ok &= pf_load(gl_Uniform2f, "glUniform2f");
    ok &= pf_load(gl_Uniform3f, "glUniform3f");
    ok &= pf_load(gl_Uniform4f, "glUniform4f");
    if (ok) ok = build(s_mask, k_fs_mask) && build(s_blur, k_fs_blur) && build(s_comp, k_fs_comp) &&
                build(s_rblur, k_fs_rblur) && build(s_grmask, k_fs_grmask);
    s_ok = ok;
    std::cout << "[POSTFX] " << (ok ? "available" : "unavailable (post effects off)") << std::endl;
    return ok;
}

static GLuint make_color_tex(int w, int h) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, PF_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, PF_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    return t;
}

static void make_level(PFLevel& l, int w, int h) {
    l.w = w < 1 ? 1 : w; l.h = h < 1 ? 1 : h;
    l.tex = make_color_tex(l.w, l.h);
    gl_GenFramebuffers(1, &l.fbo);
    gl_BindFramebuffer(PF_FRAMEBUFFER, l.fbo);
    gl_FramebufferTexture2D(PF_FRAMEBUFFER, PF_COLOR_ATTACHMENT0, GL_TEXTURE_2D, l.tex, 0);
}

static void free_level(PFLevel& l) {
    if (l.fbo) gl_DeleteFramebuffers(1, &l.fbo);
    if (l.tex) glDeleteTextures(1, &l.tex);
    l = PFLevel();
}

static int s_base_w = 0, s_base_h = 0;   // window-sized dimensions: the bloom / ray levels are sized from these, whatever the render scale
static float s_render_scale = 1.0f;
static GLuint s_scene_stencil = 0;   // separate stencil buffer when there is no packed depth-stencil

static bool ensure_targets(int w, int h, int bw, int bh, bool need_bloom) {
    if (s_scene_fbo == 0 || s_scene_w != w || s_scene_h != h || s_base_w != bw || s_base_h != bh) {
        s_base_w = bw; s_base_h = bh;
        if (s_scene_fbo) gl_DeleteFramebuffers(1, &s_scene_fbo);
        if (s_scene_tex) glDeleteTextures(1, &s_scene_tex);
        if (s_scene_depth) gl_DeleteRenderbuffers(1, &s_scene_depth);
        if (s_scene_stencil) { gl_DeleteRenderbuffers(1, &s_scene_stencil); s_scene_stencil = 0; }
        if (s_ms_fbo) gl_DeleteFramebuffers(1, &s_ms_fbo);
        if (s_ms_color) gl_DeleteRenderbuffers(1, &s_ms_color);
        if (s_ms_depth) gl_DeleteRenderbuffers(1, &s_ms_depth);
        s_ms_fbo = s_ms_color = s_ms_depth = 0; s_samples = 0;
        for (int i = 0; i < 3; ++i) { free_level(s_a[i]); free_level(s_b[i]); }
        for (int i = 0; i < 5; ++i) free_level(s_fx[i]);
        s_scene_tex = make_color_tex(w, h);
        gl_GenRenderbuffers(1, &s_scene_depth);
        gl_BindRenderbuffer(PF_RENDERBUFFER, s_scene_depth);
        gl_RenderbufferStorage(PF_RENDERBUFFER, PF_DEPTH24_STENCIL8, w, h);
        gl_GenFramebuffers(1, &s_scene_fbo);
        gl_BindFramebuffer(PF_FRAMEBUFFER, s_scene_fbo);
        gl_FramebufferTexture2D(PF_FRAMEBUFFER, PF_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_scene_tex, 0);
        gl_FramebufferRenderbuffer(PF_FRAMEBUFFER, PF_DEPTH_STENCIL_ATTACHMENT, PF_RENDERBUFFER, s_scene_depth);
        s_scene_w = w; s_scene_h = h;
        if (w != bw || h != bh) std::cout << "[POSTFX] scene drawn at " << w << "x" << h << " (window " << bw << "x" << bh << ")" << std::endl;
        GLenum scene_status = gl_CheckFramebufferStatus(PF_FRAMEBUFFER);
        if (scene_status != PF_FRAMEBUFFER_COMPLETE) {
            // No packed depth-stencil (OpenGL ES without OES_packed_depth_stencil, or through gl4es): separate depth and stencil buffers, and
            // lastly depth only.  Each step is logged.
            struct Variant { GLenum depth_fmt; bool stencil; const char* name; };
            const Variant variants[] = { { PF_DEPTH_COMPONENT24, true, "depth24 + stencil8" }, { 0x81A5, true, "depth16 + stencil8" },
                                         { PF_DEPTH_COMPONENT24, false, "depth24" }, { 0x81A5, false, "depth16" } };
            gl_FramebufferRenderbuffer(PF_FRAMEBUFFER, PF_DEPTH_STENCIL_ATTACHMENT, PF_RENDERBUFFER, 0);
            {   // OpenGL ES: the packed depth-stencil buffer is attached to the depth and to the stencil attachment point, both
                gl_BindRenderbuffer(PF_RENDERBUFFER, s_scene_depth);
                gl_RenderbufferStorage(PF_RENDERBUFFER, PF_DEPTH24_STENCIL8, w, h);
                gl_FramebufferRenderbuffer(PF_FRAMEBUFFER, PF_DEPTH_ATTACHMENT, PF_RENDERBUFFER, s_scene_depth);
                gl_FramebufferRenderbuffer(PF_FRAMEBUFFER, 0x8D20 /* STENCIL_ATTACHMENT */, PF_RENDERBUFFER, s_scene_depth);
                scene_status = gl_CheckFramebufferStatus(PF_FRAMEBUFFER);
                std::cout << "[POSTFX] scene target with depth24-stencil8 (both attachment points): 0x" << std::hex << scene_status << std::dec << std::endl;
            }
            for (const Variant& v : variants) {
                if (scene_status == PF_FRAMEBUFFER_COMPLETE) break;
                gl_BindRenderbuffer(PF_RENDERBUFFER, s_scene_depth);
                gl_RenderbufferStorage(PF_RENDERBUFFER, v.depth_fmt, w, h);
                gl_FramebufferRenderbuffer(PF_FRAMEBUFFER, PF_DEPTH_ATTACHMENT, PF_RENDERBUFFER, s_scene_depth);
                if (v.stencil) {
                    if (!s_scene_stencil) gl_GenRenderbuffers(1, &s_scene_stencil);
                    gl_BindRenderbuffer(PF_RENDERBUFFER, s_scene_stencil);
                    gl_RenderbufferStorage(PF_RENDERBUFFER, 0x8D48 /* STENCIL_INDEX8 */, w, h);
                    gl_FramebufferRenderbuffer(PF_FRAMEBUFFER, 0x8D20 /* STENCIL_ATTACHMENT */, PF_RENDERBUFFER, s_scene_stencil);
                } else {
                    gl_FramebufferRenderbuffer(PF_FRAMEBUFFER, 0x8D20, PF_RENDERBUFFER, 0);
                }
                scene_status = gl_CheckFramebufferStatus(PF_FRAMEBUFFER);
                std::cout << "[POSTFX] scene target with " << v.name << ": 0x" << std::hex << scene_status << std::dec << std::endl;
                if (scene_status == PF_FRAMEBUFFER_COMPLETE) break;
            }
        }
        if (scene_status != PF_FRAMEBUFFER_COMPLETE) {
            std::cerr << "[POSTFX] scene framebuffer incomplete (0x" << std::hex << scene_status << std::dec << ", " << w << "x" << h << "), disabling post effects" << std::endl;
            gl_BindFramebuffer(PF_FRAMEBUFFER, 0);
            s_ok = false;
            return false;
        }
        if (s_samples_wanted > 1 && s_ms_ok) {
            GLint max_samples = 0;
            glGetIntegerv(PF_MAX_SAMPLES, &max_samples);
            int n = s_samples_wanted < max_samples ? s_samples_wanted : (int)max_samples;
            if (n > 1) {
                gl_GenRenderbuffers(1, &s_ms_color);
                gl_BindRenderbuffer(PF_RENDERBUFFER, s_ms_color);
                gl_RenderbufferStorageMultisample(PF_RENDERBUFFER, n, GL_RGBA8, w, h);
                gl_GenRenderbuffers(1, &s_ms_depth);
                gl_BindRenderbuffer(PF_RENDERBUFFER, s_ms_depth);
                gl_RenderbufferStorageMultisample(PF_RENDERBUFFER, n, PF_DEPTH24_STENCIL8, w, h);
                gl_GenFramebuffers(1, &s_ms_fbo);
                gl_BindFramebuffer(PF_FRAMEBUFFER, s_ms_fbo);
                gl_FramebufferRenderbuffer(PF_FRAMEBUFFER, PF_COLOR_ATTACHMENT0, PF_RENDERBUFFER, s_ms_color);
                gl_FramebufferRenderbuffer(PF_FRAMEBUFFER, PF_DEPTH_STENCIL_ATTACHMENT, PF_RENDERBUFFER, s_ms_depth);
                if (gl_CheckFramebufferStatus(PF_FRAMEBUFFER) != PF_FRAMEBUFFER_COMPLETE) {   // (OpenGL ES: both attachment points)
                    gl_FramebufferRenderbuffer(PF_FRAMEBUFFER, PF_DEPTH_STENCIL_ATTACHMENT, PF_RENDERBUFFER, 0);
                    gl_FramebufferRenderbuffer(PF_FRAMEBUFFER, PF_DEPTH_ATTACHMENT, PF_RENDERBUFFER, s_ms_depth);
                    gl_FramebufferRenderbuffer(PF_FRAMEBUFFER, 0x8D20, PF_RENDERBUFFER, s_ms_depth);
                }
                if (gl_CheckFramebufferStatus(PF_FRAMEBUFFER) == PF_FRAMEBUFFER_COMPLETE) {
                    s_samples = n;
                    std::cout << "[POSTFX] " << n << "x multisampled scene target" << std::endl;
                } else {
                    std::cerr << "[POSTFX] multisampled framebuffer incomplete, antialiasing off" << std::endl;
                    gl_DeleteFramebuffers(1, &s_ms_fbo);
                    gl_DeleteRenderbuffers(1, &s_ms_color);
                    gl_DeleteRenderbuffers(1, &s_ms_depth);
                    s_ms_fbo = s_ms_color = s_ms_depth = 0;
                }
            }
        }
    }
    if (need_bloom && s_a[0].fbo == 0) {
        // Original: DownSample = 2 (quarter size), then one more halving per level.
        for (int i = 0; i < 3; ++i) {
            int div = 4 << i;
            make_level(s_a[i], bw / div, bh / div);
            make_level(s_b[i], bw / div, bh / div);
        }
    }
    if ((s_use_rb || s_use_gr) && s_fx[0].fbo == 0) {
        for (int i = 0; i < 5; ++i) make_level(s_fx[i], bw / 4, bh / 4);
    }
    gl_BindFramebuffer(PF_FRAMEBUFFER, s_ms_fbo ? s_ms_fbo : s_scene_fbo);
    return true;
}

// Reads CurrentPreset.PostFX through the weather loader the game scripts use (plus the avatar position, which
// the game's PostFX class uses as the centre of the radial blur).
static bool read_preset(lua_State* L) {
    static const char* kSrc =
        "return function()\n"
        " local M = rawget(_G, 'MainMenuProcess'); local ld = M and M.MSLoader\n"
        " local vl = ld and ld.VariableList; local cp = vl and vl.CurrentPreset; local p = cp and cp.PostFX\n"
        " if not p then return false end\n"
        " local r = { global = p.GlobalEnable, cg = p.ColorGradingEnable, cgtex = p.ColorGradingTexture,\n"
        "  bloom = p.BloomEnable, rb_on = p.RadialBlurEnable, gr_on = p.GodRaysEnable }\n"
        " local b = p.Bloom or {}; local c = b.Color or {}\n"
        " r.bmin, r.bmax, r.bsky, r.br, r.bg, r.bb = b.ThresholdMin, b.ThresholdMax, b.LuminanceFactor, c.r, c.g, c.b\n"
        " local rb = p.RadialBlur or {}; local rc = rb.Center or {}\n"
        " r.rb_i, r.rb_s, r.rb_x, r.rb_y = rb.Intensity, rb.Size, rc.x, rc.y\n"
        " local g = p.GodRays or {}; local gc = g.Color or {}; local sd = g.SunDirection3D or {}\n"
        " r.gr_i, r.gr_d, r.gr_s = g.Intensity, g.Decay, g.Size\n"
        " r.gr_r, r.gr_g, r.gr_b, r.gr_a = gc.r, gc.g, gc.b, gc.a\n"
        " r.sx, r.sy, r.sz = sd.x, sd.y, sd.z\n"
        " local G = M and M.Game; local av = G and G.Avatar; local ap = av and av.Position\n"
        " if ap then r.ax, r.ay, r.az = ap.x, ap.y, ap.z end\n"
        " return r\n"
        "end\n";
    if (!s_lua_getter) {
        if (luaL_loadstring(L, kSrc) != 0 || lua_pcall(L, 0, 1, 0) != 0) {
            std::cerr << "[POSTFX] preset reader failed: " << lua_tostring(L, -1) << std::endl;
            lua_pop(L, 1);
            s_lua_getter = -1;
        } else {
            s_lua_getter = luaL_ref(L, LUA_REGISTRYINDEX);
        }
    }
    if (s_lua_getter <= 0) return false;
    // (the reader walks the weather loader's tree of variables, about thirty reads through the class system: a sixth of the Lua time of a slow window on
    // the phone.  The values change slowly -- a weather blend, the radial blur's centre on the avatar -- so the table is read again every fourth frame.)
    static int s_cache_ref = 0, s_cache_age = 0;
    if (s_cache_ref > 0 && s_cache_age < 3) {
        ++s_cache_age;
        lua_rawgeti(L, LUA_REGISTRYINDEX, s_cache_ref);
    } else {
        lua_rawgeti(L, LUA_REGISTRYINDEX, s_lua_getter);
        if (lua_pcall(L, 0, 1, 0) != 0) { lua_pop(L, 1); return false; }
        if (!lua_istable(L, -1)) {
            lua_pop(L, 1);
            if (s_cache_ref > 0) { luaL_unref(L, LUA_REGISTRYINDEX, s_cache_ref); s_cache_ref = 0; }
            return false;
        }
        if (s_cache_ref > 0) luaL_unref(L, LUA_REGISTRYINDEX, s_cache_ref);
        lua_pushvalue(L, -1);
        s_cache_ref = luaL_ref(L, LUA_REGISTRYINDEX);
        s_cache_age = 0;
    }
    auto num = [&](const char* k, float def) {
        lua_getfield(L, -1, k);
        float v = lua_isnumber(L, -1) ? (float)lua_tonumber(L, -1) : def;
        lua_pop(L, 1);
        return v;
    };
    auto flag = [&](const char* k) {
        lua_getfield(L, -1, k);
        bool v = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);
        return v;
    };
    bool global = flag("global");
    bool cg = flag("cg");
    bool bloom = flag("bloom");
    std::string cg_name;
    lua_getfield(L, -1, "cgtex");
    if (lua_isstring(L, -1)) cg_name = lua_tostring(L, -1);
    lua_pop(L, 1);
    s_bloom_min = num("bmin", 0.0f);
    s_bloom_max = num("bmax", 1.0f);
    s_bloom_sky = num("bsky", 1.0f);
    s_bloom_color[0] = num("br", 1.0f);
    s_bloom_color[1] = num("bg", 1.0f);
    s_bloom_color[2] = num("bb", 1.0f);

    s_use_rb = global && flag("rb_on");
    s_use_gr = global && flag("gr_on");
    s_rb_blend = num("rb_i", 0.0f);
    s_rb_size = num("rb_s", 0.05f);
    s_rb_center[0] = num("rb_x", 0.5f);
    s_rb_center[1] = num("rb_y", 0.5f);
    s_gr_intensity = num("gr_i", 0.0f);
    s_gr_decay = num("gr_d", 2.0f);
    s_gr_size = num("gr_s", 0.1f);
    s_gr_color[0] = num("gr_r", 1.0f); s_gr_color[1] = num("gr_g", 1.0f);
    s_gr_color[2] = num("gr_b", 1.0f); s_gr_color[3] = num("gr_a", 1.0f);
    s_sun_dir[0] = num("sx", 0.0f); s_sun_dir[1] = num("sy", 1.0f); s_sun_dir[2] = num("sz", 0.0f);
    lua_getfield(L, -1, "ax");
    s_has_avatar = lua_isnumber(L, -1) != 0;
    lua_pop(L, 1);
    if (s_has_avatar) { s_avatar[0] = num("ax", 0.0f); s_avatar[1] = num("ay", 0.0f); s_avatar[2] = num("az", 0.0f); }
    lua_pop(L, 1);

    s_use_bloom = global && bloom;
    s_use_grading = false;
    s_lut_tex = 0;
    if (global && cg && !cg_name.empty()) {
        GLuint t = TextureManager_GetTexture(cg_name);
        if (t) {
            glBindTexture(GL_TEXTURE_2D, t);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            s_lut_tex = t;
            s_use_grading = true;
        }
    }
    return s_use_bloom || s_use_grading || s_use_rb || s_use_gr;
}

void PostFX_SetSamples(int samples) { s_samples_wanted = samples; }
void PostFX_SetRenderScale(float scale) { s_render_scale = scale < 0.25f ? 0.25f : (scale > 4.0f ? 4.0f : scale); }

bool PostFX_BeginScene(lua_State* L, int vp_w, int vp_h) {
    s_active = false;
    s_has_cam = false;
    if (!s_enabled || vp_w < 8 || vp_h < 8) return false;
    if (!init_once() || !s_ok) return false;
    const bool scaled = s_render_scale < 0.999f || s_render_scale > 1.001f;
    if (!read_preset(L)) {
        // no weather preset: nothing to post-process, but a render scale still needs the offscreen target
        if (!scaled) return false;
        s_use_bloom = s_use_grading = s_use_rb = s_use_gr = false;
        s_has_cam = false;
    }
    GLfloat clear[4];
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);
    glGetIntegerv(GL_VIEWPORT, s_saved_vp);
    int sw = (int)(vp_w * s_render_scale + 0.5f), sh = (int)(vp_h * s_render_scale + 0.5f);
    GLint max_tex = 4096; glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_tex);
    if (sw > max_tex || sh > max_tex) { const float k = (float)max_tex / (float)(sw > sh ? sw : sh); sw = (int)(sw * k); sh = (int)(sh * k); }
    if (!ensure_targets(sw, sh, vp_w, vp_h, s_use_bloom)) return false;
    glViewport(0, 0, sw, sh);
    glClearColor(clear[0], clear[1], clear[2], clear[3]);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    s_active = true;
    return true;
}

static void quad() {
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex3f(-1, -1, 0);
    glTexCoord2f(1, 0); glVertex3f(1, -1, 0);
    glTexCoord2f(1, 1); glVertex3f(1, 1, 0);
    glTexCoord2f(0, 1); glVertex3f(-1, 1, 0);
    glEnd();
}

static void bind_tex(int unit, GLuint tex) {
    gl_ActiveTexture(PF_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, tex);
}

static void pass(const PFLevel& dst, const PFProgram& p, GLuint src, float stepx, float stepy) {
    gl_BindFramebuffer(PF_FRAMEBUFFER, dst.fbo);
    glViewport(0, 0, dst.w, dst.h);
    gl_UseProgram(p.prog);
    bind_tex(0, src);
    gl_Uniform1i(p.loc_input, 0);
    if (p.loc_step >= 0) gl_Uniform2f(p.loc_step, stepx, stepy);
    quad();
}

// Two radial blur iterations (the original's BlurIterations = 2): src -> a -> b.
static void radial_blur(GLuint src, float cx, float cy, float size, const PFLevel& a, const PFLevel& b) {
    gl_UseProgram(s_rblur.prog);
    gl_Uniform2f(s_rblur.loc_center, cx, cy);
    gl_Uniform1f(s_rblur.loc_size, size);
    pass(a, s_rblur, src, 0, 0);
    pass(b, s_rblur, a.tex, 0, 0);
}

void PostFX_EndScene() {
    if (!s_active) return;
    s_active = false;

    if (s_ms_fbo) {
        // resolve the multisampled scene into the texture the post passes read
        glDisable(GL_SCISSOR_TEST);
        gl_BindFramebuffer(PF_READ_FRAMEBUFFER, s_ms_fbo);
        gl_BindFramebuffer(PF_DRAW_FRAMEBUFFER, s_scene_fbo);
        gl_BlitFramebuffer(0, 0, s_scene_w, s_scene_h, 0, 0, s_scene_w, s_scene_h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        gl_BindFramebuffer(PF_FRAMEBUFFER, s_scene_fbo);
    }

    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_VIEWPORT_BIT | GL_TEXTURE_BIT | GL_CURRENT_BIT);
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
    glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST); glDisable(GL_LIGHTING); glDisable(GL_FOG); glDisable(GL_ALPHA_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_FALSE);
    glColor4f(1, 1, 1, 1);

    if (s_use_bloom) {
        // Mask of the bright parts at quarter size, then a separable blur per level; levels 2 and 3
        // blur the previous level at half the resolution (the original builds 3 bloom textures too).
        gl_UseProgram(s_mask.prog);
        // The original sets u_BloomMaskParamaters = (Min, 1 / (Max - Min), SkyFactor) (PostEffect Materials).
        float range = s_bloom_max - s_bloom_min;
        if (range < 1e-4f) range = 1e-4f;
        gl_Uniform3f(s_mask.loc_mask, s_bloom_min, 1.0f / range, s_bloom_sky);
        pass(s_a[0], s_mask, s_scene_tex, 0, 0);
        for (int i = 0; i < 3; ++i) {
            if (i > 0) {
                // reduce previous level (linear filtered) into B[i], blurred horizontally
                pass(s_b[i], s_blur, s_a[i - 1].tex, 1.0f / s_a[i - 1].w, 0);
            } else {
                pass(s_b[i], s_blur, s_a[i].tex, 1.0f / s_a[i].w, 0);
            }
            pass(s_a[i], s_blur, s_b[i].tex, 0, 1.0f / s_b[i].h);
        }
    }

    // Radial blur: the game centres it on the avatar's screen x (PostFX:OnUpdate), y stays at the preset's.
    float rb_blend = 0.0f;
    GLuint rb_tex = s_scene_tex, gr_tex = s_scene_tex;
    float gr_params[4] = { 0.5f, 0.5f, 0.0f, 0.0f };
    if (s_use_rb && s_rb_blend > 0.0f && s_fx[0].fbo) {
        float cx = s_rb_center[0], cy = s_rb_center[1], ndc[2];
        if (s_has_avatar && s_has_cam && project(s_avatar, 1.0f, ndc)) { cx = ndc[0] * 0.5f + 0.5f; }
        radial_blur(s_scene_tex, cx, cy, s_rb_size, s_fx[0], s_fx[1]);
        rb_tex = s_fx[1].tex;
        rb_blend = s_rb_blend;
    }
    // God rays: bright/sky mask, blurred radially away from the sun; added in the composite with a falloff
    // around the sun (PostEffect_GodRays: factor = 1 - max(|x|, |y|)^2 while the sun is in front of the camera).
    if (s_use_gr && s_gr_intensity > 0.0f && s_has_cam && s_fx[2].fbo) {
        float ndc[2];
        if (project(s_sun_dir, 0.0f, ndc)) {
            const float m = std::max(std::fabs(ndc[0]), std::fabs(ndc[1]));
            if (m < 1.0f) {
                const float factor = 1.0f - m * m;
                const float su = ndc[0] * 0.5f + 0.5f, sv = ndc[1] * 0.5f + 0.5f;
                gl_UseProgram(s_grmask.prog);
                gl_Uniform4f(s_grmask.loc_ray_color, s_gr_color[0], s_gr_color[1], s_gr_color[2], s_gr_color[3]);
                pass(s_fx[2], s_grmask, s_scene_tex, 0, 0);
                radial_blur(s_fx[2].tex, su, sv, s_gr_size, s_fx[3], s_fx[4]);
                gr_tex = s_fx[4].tex;
                gr_params[0] = su; gr_params[1] = sv; gr_params[2] = factor * s_gr_intensity; gr_params[3] = s_gr_decay;
            }
        }
    }

    gl_BindFramebuffer(PF_FRAMEBUFFER, 0);
    glViewport(s_saved_vp[0], s_saved_vp[1], s_saved_vp[2], s_saved_vp[3]);
    gl_UseProgram(s_comp.prog);
    bind_tex(5, rb_tex);
    gl_Uniform1i(s_comp.loc_rb_tex, 5);
    bind_tex(6, gr_tex);
    gl_Uniform1i(s_comp.loc_gr_tex, 6);
    gl_Uniform1f(s_comp.loc_rb_blend, rb_blend);
    gl_Uniform4f(s_comp.loc_gr_params, gr_params[0], gr_params[1], gr_params[2], gr_params[3]);
    // The glow around the sun falls off with the distance from the sun in texture coordinates: on a tall screen that is an oval, taller than wide (a texture unit is
    // the window's width across and its height up).  The horizontal distance is scaled by the aspect so that the glow is round, with the height it had.
    gl_Uniform1f(s_comp.loc_gr_aspect, s_saved_vp[3] > 0 ? (float)s_saved_vp[2] / (float)s_saved_vp[3] : 1.0f);
    bind_tex(0, s_scene_tex);
    gl_Uniform1i(s_comp.loc_input, 0);
    for (int i = 0; i < 3; ++i) {
        bind_tex(1 + i, s_use_bloom ? s_a[i].tex : s_scene_tex);
        gl_Uniform1i(s_comp.loc_bloom[i], 1 + i);
    }
    bind_tex(4, s_use_grading ? s_lut_tex : s_scene_tex);
    gl_Uniform1i(s_comp.loc_lut, 4);
    gl_Uniform3f(s_comp.loc_bloom_color, s_bloom_color[0], s_bloom_color[1], s_bloom_color[2]);
    gl_Uniform1f(s_comp.loc_use_bloom, s_use_bloom ? 1.0f : 0.0f);
    gl_Uniform1f(s_comp.loc_use_grading, s_use_grading ? 1.0f : 0.0f);
    quad();

    gl_UseProgram(0);
    for (int u = 6; u >= 1; --u) { bind_tex(u, 0); }
    gl_ActiveTexture(PF_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW); glPopMatrix();
    glPopAttrib();
    // glPopAttrib brings back the scene target's viewport (origin 0,0); the GUI that follows is drawn into the window's
    // letterboxed viewport, which is centred when the window is not 640:1136.
    glViewport(s_saved_vp[0], s_saved_vp[1], s_saved_vp[2], s_saved_vp[3]);
}
