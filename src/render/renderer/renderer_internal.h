#pragma once
// Shared by the parts of the renderer (renderer.cpp and the renderer_*.cpp files that were split off it): the state of the screen fit and the helpers
// the scene pass uses.  Not a public interface: the rest of the program uses renderer.h.
#include "renderer.h"
#include "renderer_types.h"
#include <chrono>
#include <iostream>
#include <GL/gl.h>
#include <string>
#include <unordered_map>

struct GeometryData;

// the supported area of the window (renderer.cpp)
extern const float kMaxAspect;

// the screen fit (renderer_screenfit.cpp)
extern const float kGameAspect;
void GameBox(int& x, int& y, int& w, int& h);
struct PopupHullN { float x0, x1, z0, z1; };

// The state the renderer's files share (one object instead of a loose global for each).
struct RenderContext {
    // The supported area: the window, but never wider than 16:9 (a wider window gets black bars left and right).  window_w / window_h are the area's size,
    // area_x / area_y its place in the window; every viewport, scissor and touch coordinate of the renderer is made from them (renderer.cpp).
    int window_w = 640;
    int window_h = 1136;
    int area_x = 0, area_y = 0;
    int real_w = 640, real_h = 1136;

    // The screen fit (renderer_screenfit.cpp): the 3D scene fills the whole window, the GUI stays in a centred 640:1136 box.
    bool wide_capture = false;
    float wide_zoom = 1.0f;
    float wide_cx = 0.0f, wide_cy = 0.0f;
    bool screen_fit = false;
    bool edge_pinned = false;
    bool black_cover = false;            // a page hop the player should not see: the frame is black
    bool sky_clear = false;
    float sky_quad[4][2] = {};           // top left, top right, bottom right, bottom left (clip space x, y)
    bool sky_quad_ok = false;
    bool sky_covers = false;             // the backdrop covers the whole window (zoomed / moved up): no fade needed
    std::unordered_map<std::string, PopupHullN> popup_hulls;
    bool popup_page_bottom = false;      // (the page layer: its popup's parts are moved down)
    bool popup_layer_bottom = false;     // the popup layer holds a panel that reaches the bottom edge: the layer is drawn down
    bool popup_ramp = false;             // the layer being drawn holds a popup panel: its parts stay with it, only the bar at the very top moves out
    float weekly_icon_pz = -1.0e9f;

    // Diagnostics
    std::vector<std::string> debug_hide;   // --hide-mesh
    bool profile = false;                  // --perf: the render phases are timed
};
extern RenderContext g_render;
struct RenderProfileScope {   // (the phases of a frame are timed while g_render.profile is on)
    RenderProfileScope() { if (g_render.profile) s_rprof.begin(); }
    ~RenderProfileScope() { if (g_render.profile) s_rprof.end(); }
};
bool CentreBottom(const char* flag);
bool IsFullWindowLayer(const char* flag);
float HudExtra();
float HudExtraX();
float HudMap(float y, const char* flag = nullptr);
float HudMapX(float x, float y, bool centre_bottom = true);
bool IsTopBarCount(const std::string& id);
extern const bool s_no_cull_behind;
float geometry_radius(const GeometryData* g);
void WindowOverBox(float& ew, float& eh);
extern const float kWeeklyHuntDrop;
float SceneAspect();

// the OpenGL error check (Android: the first few errors are reported where they happen)
#ifdef __ANDROID__
inline void gl_check(const char* where) {
    static int reported = 0;
    for (GLenum e; reported < 60 && (e = glGetError()) != GL_NO_ERROR;) {
        ++reported;
        std::cerr << "[GLERR] 0x" << std::hex << e << std::dec << " after " << where << std::endl;
    }
}
#else
inline void gl_check(const char*) {}
#endif

// the timing of a frame (renderer.cpp)
extern RendererPerf g_perf;
inline double perf_ms(std::chrono::steady_clock::time_point a, std::chrono::steady_clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); }
struct PerfCamTimer {   // (a camera's pass: its cost goes to the 3D or the GUI sum, whatever way the pass ends)
    std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
    double* sink;
    explicit PerfCamTimer(double* s) : sink(s) {}
    ~PerfCamTimer() { *sink += perf_ms(t0, std::chrono::steady_clock::now()); }
};
#define PERF_POSTFX(stmt) do { const auto perf_t = std::chrono::steady_clock::now(); stmt; g_perf.postfx_ms += perf_ms(perf_t, std::chrono::steady_clock::now()); } while (0)

// functions of the parts (renderer_readers.cpp, renderer_draw_support.cpp, renderer_draw_glsl.cpp, renderer_passes.cpp)
void quat_to_gl_matrix(float qx, float qy, float qz, float qw, float m[16]);
bool read_matrix(lua_State* L, int idx, MatrixTransform& out_m);
RenderVec4 multiply_gl_matrix(const float m[16], const RenderVec4& v);
bool read_shader_vec4(lua_State* L, const char* name, RenderVec4& out);
bool read_shader_float(lua_State* L, const char* name, float& out);
float QuestXScale();
void draw_bent_geometry(const GeometryData& geom, const RenderVec4& bend, float pivot, const RenderVec4& twist);
int read_floats_at(lua_State* L, int idx, float out[4]);
bool read_color_at(lua_State* L, int idx, float out[4]);
void lua_getfield_raw(lua_State* L, int idx, const char* name);
void read_font_style(lua_State* L, MeshRenderInfo& mi);
void read_material_info(lua_State* L, MeshRenderInfo& mi);
void lua_get_prop(lua_State* L, int idx, const char* name);
// The number in the field `name` of the table on top of the stack (a plain lua_getfield); `out` keeps its value when the field is missing or not a number.
inline void read_field_number(lua_State* L, const char* name, float& out) {
    lua_getfield(L, -1, name);
    if (lua_isnumber(L, -1)) out = (float)lua_tonumber(L, -1);
    lua_pop(L, 1);
}
void EnsureSkinBindOffset(int skel_id, const GeometryData& geom);
void LogSkinVsJoint(int skel_id, const GeometryData& geom, const float* palette, int palette_count);
int default_shader_value(const std::string& name, float out[4]);
void ensure_submesh_buffers(GeometrySubMesh& sub);
int lookup_shader_value(lua_State* L, const MeshRenderInfo& m, const std::string& shader, const char* name, float out[4]);
bool mat4_invert(const float m[16], float inv[16]);
void mat4_mul(const float a[16], const float b[16], float out[16]);
void draw_geometry_glsl(lua_State* L, const MeshRenderInfo& m, const GeometryData& geom, const GLShaderProgram& prog, const MaterialInfo& mat, GLuint tex, const GlslDrawContext& ctx);
void draw_shadow_volumes(lua_State* L, const std::vector<const MeshRenderInfo*>& list, const float cam_pos[3]);
bool quest_bend_begin(lua_State* L);
void quest_bend_end();
bool world_bend_begin(lua_State* L);
ShadowRole shadow_role(const MeshRenderInfo& m);
