// Part of lua_host.cpp, split off it (shares what it needs through lua_host_internal.h).
// Native collision against the triangles of a mesh (the Ramp and MeshCollision ingredients): the triangle tests, __Geom_RayMesh and __Geom_BoxMesh.

#include "lua_host.h"
#include "geometry_manager.h"
#include <cmath>
#include "lua_host_internal.h"

// ---- Static mesh collision (Ramp / MeshCollision ingredients) ---------------------------------
// The entity transform (position, orientation quaternion x,y,z,w, scale) is passed along with every
// query; triangles are tested in world space / mesh space and the results returned in world space.
struct MeshXform {
    float pos[3], q[4], sc[3];
    void rot(const float v[3], float out[3]) const {
        const float tx = 2 * (q[1] * v[2] - q[2] * v[1]), ty = 2 * (q[2] * v[0] - q[0] * v[2]), tz = 2 * (q[0] * v[1] - q[1] * v[0]);
        out[0] = v[0] + q[3] * tx + (q[1] * tz - q[2] * ty);
        out[1] = v[1] + q[3] * ty + (q[2] * tx - q[0] * tz);
        out[2] = v[2] + q[3] * tz + (q[0] * ty - q[1] * tx);
    }
    void rot_inv(const float v[3], float out[3]) const {
        const float qx = -q[0], qy = -q[1], qz = -q[2], qw = q[3];
        const float tx = 2 * (qy * v[2] - qz * v[1]), ty = 2 * (qz * v[0] - qx * v[2]), tz = 2 * (qx * v[1] - qy * v[0]);
        out[0] = v[0] + qw * tx + (qy * tz - qz * ty);
        out[1] = v[1] + qw * ty + (qz * tx - qx * tz);
        out[2] = v[2] + qw * tz + (qx * ty - qy * tx);
    }
    // world point -> mesh space
    void to_local(const float w[3], float out[3]) const {
        const float v[3] = { w[0] - pos[0], w[1] - pos[1], w[2] - pos[2] };
        rot_inv(v, out);
        out[0] /= sc[0]; out[1] /= sc[1]; out[2] /= sc[2];
    }
    // world direction -> mesh space (not normalised: ray parameters stay comparable)
    void dir_to_local(const float w[3], float out[3]) const {
        rot_inv(w, out);
        out[0] /= sc[0]; out[1] /= sc[1]; out[2] /= sc[2];
    }
    void to_world(const float l[3], float out[3]) const {
        const float v[3] = { l[0] * sc[0], l[1] * sc[1], l[2] * sc[2] };
        rot(v, out);
        out[0] += pos[0]; out[1] += pos[1]; out[2] += pos[2];
    }
    // mesh space face normal -> world space normal
    void normal_to_world(const float n[3], float out[3]) const {
        const float v[3] = { n[0] / sc[0], n[1] / sc[1], n[2] / sc[2] };
        rot(v, out);
        const float l = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
        if (l > 1e-12f) { out[0] /= l; out[1] /= l; out[2] /= l; }
    }
};

static void read_mesh_xform(lua_State* L, int i, MeshXform& x) {
    for (int k = 0; k < 3; ++k) x.pos[k] = (float)luaL_checknumber(L, i + k);
    for (int k = 0; k < 4; ++k) x.q[k] = (float)luaL_checknumber(L, i + 3 + k);
    for (int k = 0; k < 3; ++k) {
        x.sc[k] = (float)luaL_checknumber(L, i + 7 + k);
        if (std::fabs(x.sc[k]) < 1e-8f) x.sc[k] = 1e-8f;
    }
}

template <class F>
static void for_each_triangle(const GeometryData& g, F&& f) {
    for (const auto& sub : g.submeshes) {
        for (size_t i = 0; i + 2 < sub.indices.size(); i += 3) {
            const uint32_t a = sub.indices[i], b = sub.indices[i + 1], c = sub.indices[i + 2];
            if (a >= sub.vertices.size() || b >= sub.vertices.size() || c >= sub.vertices.size()) continue;
            const float v0[3] = { sub.vertices[a].x, sub.vertices[a].y, sub.vertices[a].z };
            const float v1[3] = { sub.vertices[b].x, sub.vertices[b].y, sub.vertices[b].z };
            const float v2[3] = { sub.vertices[c].x, sub.vertices[c].y, sub.vertices[c].z };
            f(v0, v1, v2);
        }
    }
}

static void tri_normal(const float a[3], const float b[3], const float c[3], float n[3]) {
    const float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
    n[0] = e1[1] * e2[2] - e1[2] * e2[1];
    n[1] = e1[2] * e2[0] - e1[0] * e2[2];
    n[2] = e1[0] * e2[1] - e1[1] * e2[0];
    const float l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (l > 1e-12f) { n[0] /= l; n[1] /= l; n[2] /= l; }
}

// __Geom_RayMesh(mesh, pos(3), quat(4), scale(3), origin(3), dir(3), maxLen) -> t, nx, ny, nz | nil
int lua_Geom_RayMesh(lua_State* L) {
    const GeometryData* g = GeometryManager_Get(luaL_checkstring(L, 1));
    if (!g) { lua_pushnil(L); return 1; }
    MeshXform x;
    read_mesh_xform(L, 2, x);
    const float ow[3] = { (float)luaL_checknumber(L, 12), (float)luaL_checknumber(L, 13), (float)luaL_checknumber(L, 14) };
    const float dw[3] = { (float)luaL_checknumber(L, 15), (float)luaL_checknumber(L, 16), (float)luaL_checknumber(L, 17) };
    const float maxlen = (float)luaL_checknumber(L, 18);
    float o[3], d[3];
    x.to_local(ow, o);
    x.dir_to_local(dw, d);
    float best = maxlen, bn[3] = { 0, 0, 0 };
    bool hit = false;
    for_each_triangle(*g, [&](const float* a, const float* b, const float* c) {
        const float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
        const float p[3] = { d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0] };
        const float det = e1[0] * p[0] + e1[1] * p[1] + e1[2] * p[2];
        if (std::fabs(det) < 1e-12f) return;
        const float inv = 1.0f / det;
        const float tv[3] = { o[0] - a[0], o[1] - a[1], o[2] - a[2] };
        const float u = (tv[0] * p[0] + tv[1] * p[1] + tv[2] * p[2]) * inv;
        if (u < -1e-4f || u > 1.0001f) return;   // (a hair of slack: a ray on the shared edge of two triangles must hit one of them)
        const float q[3] = { tv[1] * e1[2] - tv[2] * e1[1], tv[2] * e1[0] - tv[0] * e1[2], tv[0] * e1[1] - tv[1] * e1[0] };
        const float v = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) * inv;
        if (v < -1e-4f || u + v > 1.0001f) return;
        const float t = (e2[0] * q[0] + e2[1] * q[1] + e2[2] * q[2]) * inv;
        if (t < 0.0f || t > best) return;
        best = t;
        hit = true;
        tri_normal(a, b, c, bn);
        if (bn[0] * d[0] + bn[1] * d[1] + bn[2] * d[2] > 0) { bn[0] = -bn[0]; bn[1] = -bn[1]; bn[2] = -bn[2]; }
    });
    if (!hit) { lua_pushnil(L); return 1; }
    float nw[3];
    x.normal_to_world(bn, nw);
    lua_pushnumber(L, best);
    for (int k = 0; k < 3; ++k) lua_pushnumber(L, nw[k]);
    return 4;
}

// Triangle / box overlap (separating axis test) for a box with half extents h centred at the origin.
static bool tri_box_overlap(const float h[3], const float v[3][3]) {
    for (int ax = 0; ax < 3; ++ax) {
        const float mn = std::min(v[0][ax], std::min(v[1][ax], v[2][ax]));
        const float mx = std::max(v[0][ax], std::max(v[1][ax], v[2][ax]));
        if (mn > h[ax] || mx < -h[ax]) return false;
    }
    const float e[3][3] = { { v[1][0] - v[0][0], v[1][1] - v[0][1], v[1][2] - v[0][2] },
                            { v[2][0] - v[1][0], v[2][1] - v[1][1], v[2][2] - v[1][2] },
                            { v[0][0] - v[2][0], v[0][1] - v[2][1], v[0][2] - v[2][2] } };
    const float n[3] = { e[0][1] * e[1][2] - e[0][2] * e[1][1], e[0][2] * e[1][0] - e[0][0] * e[1][2], e[0][0] * e[1][1] - e[0][1] * e[1][0] };
    {
        const float r = h[0] * std::fabs(n[0]) + h[1] * std::fabs(n[1]) + h[2] * std::fabs(n[2]);
        const float d = n[0] * v[0][0] + n[1] * v[0][1] + n[2] * v[0][2];
        if (std::fabs(d) > r) return false;
    }
    for (int i = 0; i < 3; ++i) {
        for (int ax = 0; ax < 3; ++ax) {
            const float u[3] = { ax == 0 ? 1.0f : 0.0f, ax == 1 ? 1.0f : 0.0f, ax == 2 ? 1.0f : 0.0f };
            const float axis[3] = { e[i][1] * u[2] - e[i][2] * u[1], e[i][2] * u[0] - e[i][0] * u[2], e[i][0] * u[1] - e[i][1] * u[0] };
            const float p0 = v[0][0] * axis[0] + v[0][1] * axis[1] + v[0][2] * axis[2];
            const float p1 = v[1][0] * axis[0] + v[1][1] * axis[1] + v[1][2] * axis[2];
            const float p2 = v[2][0] * axis[0] + v[2][1] * axis[1] + v[2][2] * axis[2];
            const float r = h[0] * std::fabs(axis[0]) + h[1] * std::fabs(axis[1]) + h[2] * std::fabs(axis[2]);
            if (std::min(p0, std::min(p1, p2)) > r || std::max(p0, std::max(p1, p2)) < -r) return false;
        }
    }
    return true;
}

// __Geom_BoxMesh(mesh, pos(3), quat(4), scale(3), boxCentre(3), boxHalf(3)) -> px,py,pz, nx,ny,nz | nil
// The box is axis aligned in world space.  The contact reported is on the most floor-like touching
// triangle: the surface point straight under/over the box centre and the triangle normal facing the box.
int lua_Geom_BoxMesh(lua_State* L) {
    const GeometryData* g = GeometryManager_Get(luaL_checkstring(L, 1));
    if (!g) { lua_pushnil(L); return 1; }
    MeshXform x;
    read_mesh_xform(L, 2, x);
    const float c[3] = { (float)luaL_checknumber(L, 12), (float)luaL_checknumber(L, 13), (float)luaL_checknumber(L, 14) };
    const float h[3] = { (float)luaL_checknumber(L, 15), (float)luaL_checknumber(L, 16), (float)luaL_checknumber(L, 17) };
    bool hit = false;
    float best_up = -2.0f, best_n[3] = { 0, 0, 1 }, best_p[3] = { c[0], c[1], c[2] };
    // The surface straight under the box centre (a triangle that covers the centre seen from above, facing up, not above the box's top): the first choice for
    // the contact.  The most upward facing triangle that merely touches the box can be a flat piece ahead of a slope, and its plane lifted the Prince above the
    // slope he was climbing (the ground ray found the slope, 0.5 below him: a fall and an automatic roll).
    bool under = false;
    float under_z = 0, under_n[3] = { 0, 0, 1 };
    for_each_triangle(*g, [&](const float* a, const float* b, const float* cc) {
        float wa[3], wb[3], wc[3];
        x.to_world(a, wa);
        x.to_world(b, wb);
        x.to_world(cc, wc);
        const float rel[3][3] = { { wa[0] - c[0], wa[1] - c[1], wa[2] - c[2] },
                                  { wb[0] - c[0], wb[1] - c[1], wb[2] - c[2] },
                                  { wc[0] - c[0], wc[1] - c[1], wc[2] - c[2] } };
        if (!tri_box_overlap(h, rel)) return;
        float n[3];
        tri_normal(wa, wb, wc, n);
        const float dist = n[0] * (c[0] - wa[0]) + n[1] * (c[1] - wa[1]) + n[2] * (c[2] - wa[2]);
        if (dist < 0) { n[0] = -n[0]; n[1] = -n[1]; n[2] = -n[2]; }
        const float up = std::fabs(n[2]);
        if (n[2] > 0.05f) {
            // (is the centre inside the triangle, seen from above?)
            const float d1 = (c[0] - wb[0]) * (wa[1] - wb[1]) - (wa[0] - wb[0]) * (c[1] - wb[1]);
            const float d2 = (c[0] - wc[0]) * (wb[1] - wc[1]) - (wb[0] - wc[0]) * (c[1] - wc[1]);
            const float d3 = (c[0] - wa[0]) * (wc[1] - wa[1]) - (wc[0] - wa[0]) * (c[1] - wa[1]);
            const bool neg = d1 < -1e-5f || d2 < -1e-5f || d3 < -1e-5f, pos = d1 > 1e-5f || d2 > 1e-5f || d3 > 1e-5f;
            if (!(neg && pos)) {
                const float zs = wa[2] - (n[0] * (c[0] - wa[0]) + n[1] * (c[1] - wa[1])) / n[2];
                if (zs <= c[2] + h[2] && (!under || zs > under_z)) {
                    under = true;
                    under_z = zs;
                    under_n[0] = n[0]; under_n[1] = n[1]; under_n[2] = n[2];
                }
            }
        }
        if (up > best_up) {
            best_up = up;
            hit = true;
            best_n[0] = n[0]; best_n[1] = n[1]; best_n[2] = n[2];
            if (up > 0.05f) {
                best_p[0] = c[0];
                best_p[1] = c[1];
                best_p[2] = wa[2] - (n[0] * (c[0] - wa[0]) + n[1] * (c[1] - wa[1])) / n[2];
            } else {
                best_p[0] = (wa[0] + wb[0] + wc[0]) / 3;
                best_p[1] = (wa[1] + wb[1] + wc[1]) / 3;
                best_p[2] = (wa[2] + wb[2] + wc[2]) / 3;
            }
        }
    });
    if (!hit) { lua_pushnil(L); return 1; }
    if (under) {
        best_p[0] = c[0]; best_p[1] = c[1]; best_p[2] = under_z;
        for (int k = 0; k < 3; ++k) best_n[k] = under_n[k];
    }
    for (int k = 0; k < 3; ++k) lua_pushnumber(L, best_p[k]);
    for (int k = 0; k < 3; ++k) lua_pushnumber(L, best_n[k]);
    return 6;
}

