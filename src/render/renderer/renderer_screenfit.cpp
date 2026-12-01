// The screen fit and the anchoring of the GUI: the wide capture (recording), the window area against the game's 640:1136 box, where the HUD layers,
// popups and widgets of a wide or tall window go (HudMap*, the popup hulls and ramps), the sky / backdrop fade state, the viewport, and how touches map
// back.  Split off renderer.cpp; the state it shares with the scene pass is declared in renderer_internal.h.

#include <set>
#include "diagnostics.h"
#include <iostream>
#include "renderer_internal.h"



void Renderer_SetWideCapture(bool on, float zoom, float cx, float cy) { g_render.wide_capture = on; g_render.wide_zoom = zoom > 0.1f ? zoom : 1.0f; g_render.wide_cx = cx; g_render.wide_cy = cy; }

// Screen fit: the 3D scene fills the whole window (taller screens see more above and below, the width stays the game's), while the GUI
// stays in a centred 640:1136 box (its layout is made for that shape).  Off: everything is letterboxed to 640:1136, as in the original.
void Renderer_SetScreenFit(bool on) { g_render.screen_fit = on; }
const float kGameAspect = 640.0f / 1136.0f;

// the letterboxed 640:1136 box in the window
void GameBox(int& x, int& y, int& w, int& h) {
    const float window_aspect = (float)g_render.window_w / (float)g_render.window_h;
    x = 0; y = 0; w = g_render.window_w; h = g_render.window_h;
    if (window_aspect > kGameAspect) { w = (int)(g_render.window_h * kGameAspect); x = (g_render.window_w - w) / 2; }
    else { h = (int)(g_render.window_w / kGameAspect); y = (g_render.window_h - h) / 2; }
    x += g_render.area_x; y += g_render.area_y;
}

// HUD layers (their camera's VisibilityFlag): drawn over the whole window, their widgets pinned to the window's top and bottom edges.
// The other GUI layers stay in the 640:1136 box: they park parts of themselves beyond the screen's edges (pages slide in from there), which a
// taller view would show.  The HUD widgets near an edge are moved outwards by the extra height of the window, so what they park there moves away too.
// The pages whose buttons sit at the bottom edge of the screen (the credits, the fortune cards) pin their layer like the HUD while they are shown
void Renderer_SetEdgePinned(bool on) { g_render.edge_pinned = on; }
void Renderer_SetBlackCover(bool on) { g_render.black_cover = on; }
void Renderer_SetSkyClear(bool on) { g_render.sky_clear = on; }
// The quest map's page and the credits have only a Back button at the bottom: its layer (CommonLayer, CommonMiddleLayer) anchors the bottom band sideways,
// like the run's HUD (the Back button goes to the bottom left corner of the window); the main menu's bottom buttons stay at the centre.
// The quest complete / failed scene's backdrop is a flat picture in the 3D scene: where it ends on a wide window (its corners in clip space, from the
// draw of the sprite) the sides are faded to black
static std::string s_bottom_sides;   // the layer whose bottom band goes to the sides ("": none)
// A popup that lives in a HUD layer (the quit dialog, the run's pause popup) stays where it is: its place over the layer's centre, in half sizes (x0, x1, z0, z1),
// per layer, for its touches and click effects
void Renderer_SetBottomSides(const char* layer) { s_bottom_sides = layer ? layer : ""; }
// (whether the bottom band of a HUD layer stays at the centre when the window is wider than the box)
bool CentreBottom(const char* flag) {
    if (!flag) return true;
    return std::strcmp(flag, "GamePage") != 0 && s_bottom_sides != flag;
}
bool Renderer_IsHudLayer(const char* flag) {
    return flag && (std::strcmp(flag, "GamePage") == 0 || std::strcmp(flag, "CommonLayer") == 0 || std::strcmp(flag, "TopPopuplayer") == 0 ||
                    (g_render.edge_pinned && std::strcmp(flag, "CommonMiddleLayer") == 0));
}
// layers drawn over the whole window without moving their widgets: the BlurCamera's giant quad is the dimming behind popups
bool IsFullWindowLayer(const char* flag) { return Renderer_IsHudLayer(flag) || (flag && (std::strcmp(flag, "BlurCamera") == 0 || std::strcmp(flag, "CommonMiddleLayer") == 0)); }
// extra height of the window over the box, in units of the box's half height (0 unless the screen fit is on and the window is taller)
float Renderer_HudExtra();
float HudExtra() {
    if (!g_render.screen_fit || g_render.window_w <= 0 || g_render.window_h <= 0) return 0.0f;
    int bx, by, bw, bh;
    GameBox(bx, by, bw, bh);
    return bh > 0 ? std::max(0.0f, (float)g_render.window_h / (float)bh - 1.0f) : 0.0f;
}
float Renderer_HudExtra() { return HudExtra(); }
float Renderer_HudMapZ(float dz, float half_h);
static const float kRampLo = 0.3f, kRampHi = 0.7f;   // widgets above kRampHi (the bar, the side menu button, the HUD) are pinned to the edge, below kRampLo they stay
// the window's size over the box's, per axis (1 where the box already spans the window)
// The radius of the smallest sphere around the origin of a geometry that holds all its vertices (worked out once: meshes are tested against the camera with it).
const bool s_no_cull_behind = Diag_Getenv("TIMERUN_NO_BEHIND_CULL") != nullptr;   // (debug aid: draw everything, for a comparison)
float geometry_radius(const GeometryData* g) {
    static std::unordered_map<const GeometryData*, float> cache;
    auto it = cache.find(g);
    if (it != cache.end()) return it->second;
    float r2 = 0.0f;
    for (const auto& sub : g->submeshes)
        for (const auto& v : sub.vertices) r2 = std::max(r2, v.x * v.x + v.y * v.y + v.z * v.z);
    const float r = std::sqrt(r2);
    cache.emplace(g, r);
    return r;
}
void WindowOverBox(float& ew, float& eh) {
    int bx, by, bw, bh;
    GameBox(bx, by, bw, bh);
    ew = bw > 0 ? (float)g_render.window_w / (float)bw : 1.0f;
    eh = bh > 0 ? (float)g_render.window_h / (float)bh : 1.0f;
}
// The popups of a run (pause, quit) have parts in the HUD layers too: only what sits near the top / bottom edge (the bars, the buttons) is
// moved out, so that a popup in the middle of the screen keeps its parts together
static void RampFor(const char*, float& lo, float& hi, bool) { lo = 0.44f; hi = 0.50f; }
// A popup (its panel rises from the bottom edge of the screen) is anchored to the bottom edge: all its parts move down by the extra height, so it ends
// at the bottom of the area as at the native shape; only the top bar (above kPopupTopLo..Hi) goes up to the top edge.
static const float kPopupTopLo = 0.80f, kPopupTopHi = 0.86f;   // (the right-hand mode buttons of the menu sit at 0.5 and 0.74: they move alike; popup parts reach 0.43)
// where a widget at normalized height y (+1: top of the box) is drawn: the ones near the edges are moved out, the middle stays
float HudMap(float y, const char* flag) {
    const float extra = HudExtra();
    if (extra <= 0.0f) return y;
    if (g_render.popup_ramp) {
        const float tp = std::min(1.0f, std::max(0.0f, (y - kPopupTopLo) / (kPopupTopHi - kPopupTopLo)));
        return y + extra * (2.0f * tp - 1.0f);
    }
    float lo, hi; RampFor(flag, lo, hi, y > 0.0f);
    const float t = std::min(1.0f, std::max(0.0f, (std::fabs(y) - lo) / (hi - lo)));
    return y + (y > 0.0f ? extra : -extra) * t;
}
float Renderer_HudMapZ(float dz, float half_h) { return HudMap(dz / half_h) * half_h; }

// Horizontal anchors of the HUD widgets, on a window wider than the 9:16 box (the area is at most 16:9).  Same idea as the heights: the widgets
// near the left / right side of the box are moved out to the left / right edge of the area (the side menu tab: left edge; the right-hand column
// and the counts: right edge), the ones in the middle stay.  The bottom row (the three buttons and their panel) stays at the centre, and so does
// everything of a popup (its parts keep together).  The gem and orb counts of the top bar are one group: they go to the right edge together.
static const float kBottomBandY = -0.55f;     // below this height (box units) the widgets are centred
static const float kSideLo = 0.45f, kSideHi = 0.52f;
float HudExtraX() {
    if (!g_render.screen_fit || g_render.window_w <= 0 || g_render.window_h <= 0) return 0.0f;
    float ew, eh; WindowOverBox(ew, eh);
    return std::max(0.0f, ew - 1.0f);
}
// (the run's HUD, layer "GamePage": its bottom-left dial goes to the left edge, so only the menu's layers centre their bottom band)
float HudMapX(float x, float y, bool centre_bottom) {
    const float ex = HudExtraX();
    if (ex <= 0.0f || g_render.popup_ramp || (centre_bottom && y < kBottomBandY)) return x;
    const float t = std::min(1.0f, std::max(0.0f, (std::fabs(x) - kSideLo) / (kSideHi - kSideLo)));
    return x + (x > 0.0f ? ex : -ex) * t;
}
bool IsTopBarCount(const std::string& id) { return id == "GemIcon" || id == "TotalGemText" || id == "CrystalIcon" || id == "TotalCrystalText"; }
float Renderer_HudMapXZ(float dx, float dz, float half_w, float half_h, bool run_hud) { return HudMapX(dx / half_w, dz / half_h, !run_hud) * half_w; }
// the inverse, for touches: the normalized position of a touch -> the position of the widget under it
void Renderer_HudTouchPos(const char* flag, float x, float y, float& out_x, float& out_y);
// the Weekly Hunt button (its icon and label) is drawn a little lower than the stack the same shift makes (see the HUD widgets): its click effect (a particle
// placed at the button's node) goes with it
const float kWeeklyHuntDrop = -0.07f;
float Renderer_HudExtraDropZ(float z, float half_h) {
    if (HudExtra() <= 0.0f || g_render.weekly_icon_pz < -1.0e8f) return 0.0f;
    return std::fabs(z - g_render.weekly_icon_pz) < 0.04f * half_h ? kWeeklyHuntDrop : 0.0f;
}
// the inverse, for touches: the normalized height of a touch -> the height of the widget under it
float Renderer_HudTouchY(const char* flag, float y) {
    const float extra = HudExtra();
    if (extra > 0.0f && flag && ((g_render.popup_layer_bottom && std::strcmp(flag, "PopUpLayer") == 0) || (g_render.popup_page_bottom && std::strcmp(flag, "CommonMiddleLayer") == 0))) return y + extra;   // (drawn down by the extra height)
    if (extra <= 0.0f || !Renderer_IsHudLayer(flag)) return y;
    if (g_render.popup_ramp) {   // the inverse of the popup's anchor to the bottom edge
        if (y <= kPopupTopLo - extra) return y + extra;
        if (y >= kPopupTopHi + extra) return y - extra;
        const float k = extra / (kPopupTopHi - kPopupTopLo);
        return (y + extra + 2.0f * k * kPopupTopLo) / (1.0f + 2.0f * k);
    }
    float lo, hi; RampFor(flag, lo, hi, y >= 0.0f);
    const float s = y >= 0.0f ? 1.0f : -1.0f;
    const float a = std::fabs(y);
    const float k = extra / (hi - lo);
    if (a <= lo) return y;
    if (a <= hi + extra) return s * (a + lo * k) / (1.0f + k);
    return s * (a - extra);
}

void Renderer_HudTouchPos(const char* flag, float x, float y, float& out_x, float& out_y) {
    if (flag && std::strcmp(flag, "CommonMiddleLayer:side") == 0) {   // the side menu's own layer: its body is drawn at the left edge
        out_x = x + HudExtraX(); out_y = y; return;
    }
    out_y = Renderer_HudTouchY(flag, y);
    out_x = x;
    if (flag) {   // on the popup of this layer: its buttons are where they are drawn
        auto h = g_render.popup_hulls.find(flag);
        if (h != g_render.popup_hulls.end() && x >= h->second.x0 && x <= h->second.x1 && out_y >= h->second.z0 && out_y <= h->second.z1) return;
    }
    const float ex = HudExtraX();
    const bool run_hud = flag && !CentreBottom(flag);
    if (ex <= 0.0f || !Renderer_IsHudLayer(flag) || g_render.popup_ramp || (!run_hud && out_y < kBottomBandY)) return;
    const float s = x >= 0.0f ? 1.0f : -1.0f, a = std::fabs(x), k = ex / (kSideHi - kSideLo);
    if (a <= kSideLo) return;
    out_x = a <= kSideHi + ex ? s * (a + kSideLo * k) / (1.0f + k) : s * (a - ex);
}

// Aspect ratio the scene is rendered at: the game's 640:1136, or the window's own when capturing wide.
float SceneAspect() {
    if (g_render.wide_capture && g_render.window_h > 0) return (float)g_render.window_w / (float)g_render.window_h;
    return 640.0f / 1136.0f;
}

void Renderer_SetViewport(int w, int h) {
    g_render.real_w = w;
    g_render.real_h = h;
    int aw = w, ah = h;
    g_render.area_x = 0; g_render.area_y = 0;
    if (h > 0 && (float)w / (float)h > kMaxAspect) { aw = (int)(h * kMaxAspect); g_render.area_x = (w - aw) / 2; }   // wider than 16:9: bars at the sides
    g_render.window_w = aw;
    g_render.window_h = ah;

    // Calculate pillarbox/letterbox for 640:1136 aspect ratio
    float target_aspect = SceneAspect();
    float window_aspect = (float)aw / (float)ah;

    int vp_x = 0, vp_y = 0, vp_w = aw, vp_h = ah;
    if (g_render.screen_fit) {
        glViewport(g_render.area_x, 0, aw, ah);   // the GUI cameras switch to the game box themselves
        return;
    }
    if (window_aspect > target_aspect) {
        vp_w = (int)(ah * target_aspect);
        vp_x = (aw - vp_w) / 2;
    } else {
        vp_h = (int)(aw / target_aspect);
        vp_y = (ah - vp_h) / 2;
    }

    glViewport(g_render.area_x + vp_x, vp_y, vp_w, vp_h);
}

bool Renderer_FingerToViewport(float fx, float fy, float& out_norm_x, float& out_norm_y) {
    return Renderer_WindowToViewport((int)(fx * (float)g_render.real_w), (int)(fy * (float)g_render.real_h), out_norm_x, out_norm_y);
}

bool Renderer_WindowToViewport(int win_x, int win_y, float& out_norm_x, float& out_norm_y) {
    float target_aspect = SceneAspect();
    float window_aspect = (float)g_render.window_w / (float)g_render.window_h;

    int vp_x = g_render.area_x, vp_y = 0, vp_w = g_render.window_w, vp_h = g_render.window_h;
    if (window_aspect > target_aspect) {
        vp_w = (int)(g_render.window_h * target_aspect);
        vp_x = g_render.area_x + (g_render.window_w - vp_w) / 2;
    } else {
        vp_h = (int)(g_render.window_w / target_aspect);
        vp_y = (g_render.window_h - vp_h) / 2;
    }

    if (vp_w <= 0 || vp_h <= 0) return false;

    float nx = (float)(win_x - vp_x) / (float)vp_w;
    float ny = (float)(win_y - vp_y) / (float)vp_h;

    if (!g_render.screen_fit) {   // with the screen fit, a touch outside the game's box is meant for the HUD layers drawn there: it keeps its place
        if (nx < 0.0f) nx = 0.0f;
        if (nx > 1.0f) nx = 1.0f;
        if (ny < 0.0f) ny = 0.0f;
        if (ny > 1.0f) ny = 1.0f;
    }

    out_norm_x = nx;
    out_norm_y = ny;
    return true;
}
