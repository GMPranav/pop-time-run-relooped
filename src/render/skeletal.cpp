// Skeletons and animations ("Edge", the engine's animation system): reads .skel_v2 skeletons and the animation files, blends poses and works out the
// skinning matrices that the renderer uploads.  The Lua side (the nodes, players and the skeleton owner) is assets/scripts/edge_anim/01_edge_anim.lua; it calls this
// through the __Edge_* functions.

#include "skeletal.h"
#include "log.h"
#include "lua_include.h"
#include "vfs.h"
#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <unordered_map>
void LuaHost_TimedRegister(struct lua_State* L, const char* name, int (*fn)(struct lua_State*));
#undef lua_register
#define lua_register(L, n, f) LuaHost_TimedRegister(L, n, f)

// ---------------------------------------------------------------------------------------
// File formats (little endian).  All "offsets" below are relative to the address of the
// field that holds them unless noted otherwise.
//
// .skel_v2  ("60SE")
//   +0x10 u32 numJoints      +0x14 u32 numUserChannels
//   +0x18 offset -> base pose, numJoints * 48 bytes: rotation xyzw, translation xyz1, scale xyz1
//   +0x20 offset -> numJoints u32 joint name hashes (~crc32(name))
//   +0x3c u32 number of hierarchy entries, +0x40: entries of (u16 joint, u16 parent), 0x7fff = no parent
//
// .anim_v2  ("60AE")
//   +0x04 f32 duration, +0x08 f32 sample rate, +0x0e u16 numJoints, +0x10 u16 numFrames,
//   +0x12 u16 numFrameSetEntries (frame sets + 1 sentinel)
//   +0x16..+0x24 u16 counts: rotConst, transConst, scaleConst, chanConst,
//                            rotAnim,  transAnim,  scaleAnim,  chanAnim
//   +0x38 -> per frame set {u32 ?, u32 absolute data offset}        (8 bytes each)
//   +0x3c -> per frame set entry {u16 first frame, u16 frame count} (4 bytes each)
//   +0x40 -> const rotation keys (6 bytes), +0x44 -> const translation keys (3 floats),
//   +0x48 -> const scale keys (3 floats), +0x4c -> const channel keys
//   +0x60    u16 joint index lists, one after the other, in the order of the counts above
//            (the first list is padded to 8 entries, the others to 4).
//
//   Rotation keys are 6 bytes: three 15 bit components (smallest-three quaternion) plus a
//   2 bit index of the dropped component.
//
//   Frame set (covers `count`+1 frames): 16 byte header of 8 u16 block sizes, then the
//   "first key" blocks (rot/trans/scale/chan), a bit array that says on which frames each
//   animated joint component has an intermediate key (`count` bits per component, MSB
//   first, bit k <-> frame k+1), the intermediate key blocks (rot/trans/scale/chan) and
//   finally (16 byte aligned) the "last key" blocks, preceded by a u64 of three u16 sizes.
//   A component's value at frame f is interpolated between the previous and the next key
//   (the key for frame 0 is the "first key", the key for frame count+1 the "last key").
// ---------------------------------------------------------------------------------------

namespace {

constexpr size_t kPad = 64;

inline uint16_t rd16(const uint8_t* p) { uint16_t v; std::memcpy(&v, p, 2); return v; }
inline uint32_t rd32(const uint8_t* p) { uint32_t v; std::memcpy(&v, p, 4); return v; }
inline float rdf(const uint8_t* p) { float v; std::memcpy(&v, p, 4); return v; }

// Follows a self-relative offset field; returns nullptr for 0.
inline const uint8_t* rel(const uint8_t* base, size_t field) {
    uint32_t v = rd32(base + field);
    return v ? base + field + v : nullptr;
}

// ---- small matrix helpers (column-major 4x4) ----
void mat_identity(float* m) {
    for (int i = 0; i < 16; ++i) m[i] = (i % 5 == 0) ? 1.0f : 0.0f;
}

void mat_mul(const float* a, const float* b, float* out) {
    float r[16];
    for (int c = 0; c < 4; ++c)
        for (int row = 0; row < 4; ++row) {
            float s = 0;
            for (int k = 0; k < 4; ++k) s += a[k * 4 + row] * b[c * 4 + k];
            r[c * 4 + row] = s;
        }
    std::memcpy(out, r, sizeof(r));
}

bool mat_invert(const float* m, float* out) {
    double inv[16], det;
    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
    det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (std::fabs(det) < 1e-20) { mat_identity(out); return false; }
    det = 1.0 / det;
    for (int i = 0; i < 16; ++i) out[i] = (float)(inv[i] * det);
    return true;
}

void trs_to_mat(const JointTRS& j, float* m) {
    const float x = j.q[0], y = j.q[1], z = j.q[2], w = j.q[3];
    const float xx = x * x, yy = y * y, zz = z * z;
    const float xy = x * y, xz = x * z, yz = y * z, wx = w * x, wy = w * y, wz = w * z;
    // columns of the rotation matrix, scaled
    m[0] = (1 - 2 * (yy + zz)) * j.s[0]; m[1] = 2 * (xy + wz) * j.s[0];     m[2] = 2 * (xz - wy) * j.s[0];     m[3] = 0;
    m[4] = 2 * (xy - wz) * j.s[1];       m[5] = (1 - 2 * (xx + zz)) * j.s[1]; m[6] = 2 * (yz + wx) * j.s[1];   m[7] = 0;
    m[8] = 2 * (xz + wy) * j.s[2];       m[9] = 2 * (yz - wx) * j.s[2];     m[10] = (1 - 2 * (xx + yy)) * j.s[2]; m[11] = 0;
    m[12] = j.t[0]; m[13] = j.t[1]; m[14] = j.t[2]; m[15] = 1;
}

// Rotation matrix (columns already normalised) -> quaternion xyzw.
void mat_to_quat(const float* m, float* q) {
    const float m00 = m[0], m10 = m[1], m20 = m[2];
    const float m01 = m[4], m11 = m[5], m21 = m[6];
    const float m02 = m[8], m12 = m[9], m22 = m[10];
    const float tr = m00 + m11 + m22;
    if (tr > 0) {
        float s = std::sqrt(tr + 1.0f) * 2;
        q[3] = 0.25f * s; q[0] = (m21 - m12) / s; q[1] = (m02 - m20) / s; q[2] = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        float s = std::sqrt(1.0f + m00 - m11 - m22) * 2;
        q[3] = (m21 - m12) / s; q[0] = 0.25f * s; q[1] = (m01 + m10) / s; q[2] = (m02 + m20) / s;
    } else if (m11 > m22) {
        float s = std::sqrt(1.0f + m11 - m00 - m22) * 2;
        q[3] = (m02 - m20) / s; q[0] = (m01 + m10) / s; q[1] = 0.25f * s; q[2] = (m12 + m21) / s;
    } else {
        float s = std::sqrt(1.0f + m22 - m00 - m11) * 2;
        q[3] = (m10 - m01) / s; q[0] = (m02 + m20) / s; q[1] = (m12 + m21) / s; q[2] = 0.25f * s;
    }
    float n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (n > 0) for (int i = 0; i < 4; ++i) q[i] /= n;
}

// ---- quaternion helpers ----
void quat_slerp(const float* a_in, const float* b, float t, float* out) {
    float a[4] = { a_in[0], a_in[1], a_in[2], a_in[3] };
    float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    if (d < 0) { for (float& v : a) v = -v; d = -d; }
    float wa, wb;
    if (d > 0.9995f) {
        wa = 1.0f - t; wb = t;
    } else {
        float th = std::acos(std::min(d, 1.0f));
        float s = std::sin(th);
        wa = std::sin((1.0f - t) * th) / s;
        wb = std::sin(t * th) / s;
    }
    float r[4];
    for (int i = 0; i < 4; ++i) r[i] = wa * a[i] + wb * b[i];
    float n = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2] + r[3] * r[3]);
    if (n > 0) for (int i = 0; i < 4; ++i) r[i] /= n;
    std::memcpy(out, r, sizeof(r));
}

// 6 byte smallest-three rotation key.
void decode_quat(const uint8_t* b, float* q) {
    const uint32_t A = ((b[0] & 0x7f) << 8) | b[1];
    const uint32_t B = (b[2] << 7) | (b[3] >> 1);
    const uint32_t C = ((b[3] & 1u) << 14) | (b[4] << 6) | (b[5] >> 2);
    const int drop = b[5] & 3;
    const float s1 = 4.3159689084859565e-05f;
    const float comp[3] = { ((float)A - 16383.5f) * s1, ((float)B - 16383.5f) * s1, ((float)C - 16383.5f) * s1 };
    float w2 = 1.0f - comp[0] * comp[0] - comp[1] * comp[1] - comp[2] * comp[2];
    float w = std::sqrt(std::max(w2, 0.0f));
    int k = 0;
    for (int i = 0; i < 4; ++i) q[i] = (i == drop) ? w : comp[k++];
}

// ---- 128 bit MSB-first bit windows ----
struct B128 { uint64_t hi = 0, lo = 0; };

B128 load_window(const uint8_t* s, uint32_t bitoff) {
    const uint8_t* p = s + (bitoff >> 3);
    const unsigned sh = bitoff & 7;
    uint64_t a = 0, b = 0;
    for (int i = 0; i < 8; ++i) a = (a << 8) | p[i];
    for (int i = 0; i < 8; ++i) b = (b << 8) | p[8 + i];
    const uint64_t c = p[16];
    if (sh == 0) return { a, b };
    return { (a << sh) | (b >> (64 - sh)), (b << sh) | (c >> (8 - sh)) };
}

// Mask with the top n (0..128) bits set.
B128 top_mask(int n) {
    B128 m;
    if (n <= 0) return m;
    if (n >= 128) { m.hi = ~0ull; m.lo = ~0ull; return m; }
    if (n <= 64) { m.hi = (n == 64) ? ~0ull : ~(~0ull >> n); return m; }
    m.hi = ~0ull; m.lo = ~(~0ull >> (n - 64));
    return m;
}

inline B128 op_and(B128 a, B128 b) { return { a.hi & b.hi, a.lo & b.lo }; }
inline bool is_zero(B128 a) { return (a.hi | a.lo) == 0; }
inline int popcount(B128 a) { return __builtin_popcountll(a.hi) + __builtin_popcountll(a.lo); }
// Index (MSB = 0) of the first set bit; 128 when empty.
inline int first_bit(B128 a) {
    if (a.hi) return __builtin_clzll(a.hi);
    if (a.lo) return 64 + __builtin_clzll(a.lo);
    return 128;
}
// Index of the last set bit; -1 when empty.
inline int last_bit(B128 a) {
    if (a.lo) return 127 - __builtin_ctzll(a.lo);
    if (a.hi) return 63 - __builtin_ctzll(a.hi);
    return -1;
}

struct KeyRef { const uint8_t* a; const uint8_t* b; float t; };

// Finds the two keys bracketing frame `fi` (+frac) of one animated component.
KeyRef find_keys(const uint8_t* bits, uint32_t bitoff, int count, int fi, float frac,
                 const uint8_t* first, const uint8_t*& mid, const uint8_t* last, int ksz) {
    B128 w = count > 0 ? load_window(bits, bitoff) : B128{};
    const B128 total = top_mask(count);
    const B128 before_mask = top_mask(fi);
    const B128 in_total = op_and(w, total);
    const int total_cnt = popcount(in_total);
    const B128 before = op_and(in_total, before_mask);
    const int before_cnt = popcount(before);
    const int prev = last_bit(before);                 // -1: first key
    B128 nxt = { in_total.hi & ~before_mask.hi, in_total.lo & ~before_mask.lo };
    nxt.hi |= ~total.hi; nxt.lo |= ~total.lo;           // sentinel bits outside the set
    const int next = first_bit(nxt);                    // 128 when nothing (count == 128)

    KeyRef r;
    r.a = before_cnt == 0 ? first : mid + (size_t)(before_cnt - 1) * ksz;
    r.b = before_cnt == total_cnt ? last : mid + (size_t)before_cnt * ksz;
    const float denom = (float)(next - prev);
    r.t = denom != 0 ? ((float)(fi - prev - 1) + frac) / denom : 0.0f;
    mid += (size_t)total_cnt * ksz;
    return r;
}

// ---- resources ----
std::unordered_map<std::string, std::unique_ptr<EdgeSkeleton>> s_skeletons;
std::unordered_map<std::string, std::unique_ptr<EdgeAnim>> s_anims;

bool read_file_bytes(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f.is_open()) return false;
    std::streamsize n = f.tellg();
    f.seekg(0);
    out.resize((size_t)n + kPad, 0);
    return (bool)f.read(reinterpret_cast<char*>(out.data()), n);
}

uint32_t crc32_inv(const char* s) {
    uint32_t crc = 0xffffffffu;
    for (; *s; ++s) {
        crc ^= (uint8_t)*s;
        for (int i = 0; i < 8; ++i) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return crc;   // the engine does not apply the final inversion
}

void build_skeleton_matrices(EdgeSkeleton& sk) {
    const int n = sk.num_joints;
    sk.base_model.assign((size_t)n * 16, 0.0f);
    sk.inv_bind.assign((size_t)n * 16, 0.0f);
    for (int j = 0; j < n; ++j) {
        float local[16];
        trs_to_mat(sk.base[j], local);
        float* m = &sk.base_model[(size_t)j * 16];
        if (sk.parent[j] >= 0 && sk.parent[j] < j) mat_mul(&sk.base_model[(size_t)sk.parent[j] * 16], local, m);
        else std::memcpy(m, local, sizeof(local));
        mat_invert(m, &sk.inv_bind[(size_t)j * 16]);
    }
}

// ---- animation instances ----
struct Instance {
    const EdgeSkeleton* skel = nullptr;
    std::vector<JointTRS> local;
    std::vector<float> model;
    std::vector<float> palette;
    float bind_off[3] = { 0, 0, 0 };   // where the mesh lies from the rest pose (see Skeletal_SetBindOffset)
    bool has_off = false;
    bool prevent_move = false;
    bool alive = false;
    bool posed = false;          // an animation tree was evaluated at least once
    uint32_t created_ms = 0;
};
std::vector<Instance> s_instances;   // id = index + 1

void update_matrices(Instance& in) {
    const EdgeSkeleton& sk = *in.skel;
    const int n = sk.num_joints;
    for (int j = 0; j < n; ++j) {
        float local[16];
        trs_to_mat(in.local[j], local);
        float* m = &in.model[(size_t)j * 16];
        if (sk.parent[j] >= 0 && sk.parent[j] < j) mat_mul(&in.model[(size_t)sk.parent[j] * 16], local, m);
        else std::memcpy(m, local, sizeof(local));
        float* pal = &in.palette[(size_t)j * 16];
        mat_mul(m, &sk.inv_bind[(size_t)j * 16], pal);
        if (in.has_off) {   // palette * translate(-offset): the mesh is made `offset` away from the rest pose
            for (int c = 0; c < 3; ++c) pal[12 + c] -= pal[c] * in.bind_off[0] + pal[4 + c] * in.bind_off[1] + pal[8 + c] * in.bind_off[2];
        }
    }
}

Instance* get_instance(int id) {
    if (id < 1 || id > (int)s_instances.size() || !s_instances[id - 1].alive) return nullptr;
    return &s_instances[id - 1];
}

// ---- animation tree evaluation ----
enum NodeKind { NK_LEAF = 1, NK_LINEAR = 2, NK_ADDITIVE = 3 };

struct EvalCtx {
    const EdgeSkeleton* skel;
};

bool eval_node(lua_State* L, int idx, const EvalCtx& ctx, std::vector<JointTRS>& out, int depth);

// Weighted blend of the children of a branch node (table at idx, children in field "c").
bool eval_branch(lua_State* L, int idx, const EvalCtx& ctx, std::vector<JointTRS>& out, int kind, int depth) {
    const int n = ctx.skel->num_joints;
    std::vector<std::vector<JointTRS>> poses;
    std::vector<float> weights;
    lua_getfield(L, idx, "c");
    if (lua_istable(L, -1)) {
        const int count = (int)lua_objlen(L, -1);
        for (int i = 1; i <= count; ++i) {
            lua_rawgeti(L, -1, i);
            if (lua_istable(L, -1)) {
                lua_getfield(L, -1, "w");
                float w = lua_isnumber(L, -1) ? (float)lua_tonumber(L, -1) : 0.0f;
                lua_pop(L, 1);
                if (w > 1e-5f) {
                    std::vector<JointTRS> p(ctx.skel->base);
                    if (eval_node(L, lua_gettop(L), ctx, p, depth + 1)) {
                        poses.push_back(std::move(p));
                        weights.push_back(w);
                    }
                }
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    if (poses.empty()) return false;

    if (kind == NK_ADDITIVE && poses.size() > 1) {
        out = poses[0];
        for (size_t k = 1; k < poses.size(); ++k) {
            const float w = std::min(weights[k], 1.0f);
            for (int j = 0; j < n; ++j) {
                const JointTRS& b = ctx.skel->base[j];
                const JointTRS& a = poses[k][j];
                float inv_b[4] = { -b.q[0], -b.q[1], -b.q[2], b.q[3] };
                // delta = a * inverse(base)
                float d[4] = {
                    a.q[3] * inv_b[0] + a.q[0] * inv_b[3] + a.q[1] * inv_b[2] - a.q[2] * inv_b[1],
                    a.q[3] * inv_b[1] - a.q[0] * inv_b[2] + a.q[1] * inv_b[3] + a.q[2] * inv_b[0],
                    a.q[3] * inv_b[2] + a.q[0] * inv_b[1] - a.q[1] * inv_b[0] + a.q[2] * inv_b[3],
                    a.q[3] * inv_b[3] - a.q[0] * inv_b[0] - a.q[1] * inv_b[1] - a.q[2] * inv_b[2] };
                const float ident[4] = { 0, 0, 0, 1 };
                float dw[4];
                quat_slerp(ident, d, w, dw);
                JointTRS& o = out[j];
                float r[4] = {
                    dw[3] * o.q[0] + dw[0] * o.q[3] + dw[1] * o.q[2] - dw[2] * o.q[1],
                    dw[3] * o.q[1] - dw[0] * o.q[2] + dw[1] * o.q[3] + dw[2] * o.q[0],
                    dw[3] * o.q[2] + dw[0] * o.q[1] - dw[1] * o.q[0] + dw[2] * o.q[3],
                    dw[3] * o.q[3] - dw[0] * o.q[0] - dw[1] * o.q[1] - dw[2] * o.q[2] };
                std::memcpy(o.q, r, sizeof(r));
                for (int c = 0; c < 3; ++c) {
                    o.t[c] += w * (a.t[c] - b.t[c]);
                    if (b.s[c] != 0) o.s[c] *= 1.0f + w * (a.s[c] / b.s[c] - 1.0f);
                }
            }
        }
        return true;
    }

    float sum = 0;
    for (float w : weights) sum += w;
    for (int j = 0; j < n; ++j) {
        float q[4] = { 0, 0, 0, 0 }, t[3] = { 0, 0, 0 }, s[3] = { 0, 0, 0 };
        const float* ref = poses[0][j].q;
        for (size_t k = 0; k < poses.size(); ++k) {
            const float w = weights[k] / sum;
            const JointTRS& p = poses[k][j];
            const float dot = ref[0] * p.q[0] + ref[1] * p.q[1] + ref[2] * p.q[2] + ref[3] * p.q[3];
            const float sg = dot < 0 ? -1.0f : 1.0f;
            for (int c = 0; c < 4; ++c) q[c] += sg * w * p.q[c];
            for (int c = 0; c < 3; ++c) { t[c] += w * p.t[c]; s[c] += w * p.s[c]; }
        }
        const float nq = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
        JointTRS& o = out[j];
        for (int c = 0; c < 4; ++c) o.q[c] = nq > 0 ? q[c] / nq : (c == 3 ? 1.0f : 0.0f);
        for (int c = 0; c < 3; ++c) { o.t[c] = t[c]; o.s[c] = s[c]; }
    }
    return true;
}

bool eval_node(lua_State* L, int idx, const EvalCtx& ctx, std::vector<JointTRS>& out, int depth) {
    if (depth > 16) return false;
    lua_getfield(L, idx, "k");
    int kind = lua_isnumber(L, -1) ? (int)lua_tonumber(L, -1) : NK_LEAF;
    lua_pop(L, 1);
    if (kind == NK_LEAF) {
        lua_getfield(L, idx, "a");
        const char* name = lua_isstring(L, -1) ? lua_tostring(L, -1) : nullptr;
        lua_pop(L, 1);
        if (!name || !*name) return false;
        lua_getfield(L, idx, "t");
        float time = lua_isnumber(L, -1) ? (float)lua_tonumber(L, -1) : 0.0f;
        lua_pop(L, 1);
        const EdgeAnim* anim = Skeletal_GetAnim(name);
        if (!anim) return false;
        const bool sampled = Skeletal_Sample(*anim, *ctx.skel, time, out);
        // An animation that cannot drive its skeleton leaves the object in its bind pose without a sign (this once
        // left a deadly barrier invisible): say so, once per pair.
        if (!sampled && Log_Limit("edge-anim-skel " + std::string(name) + "|" + ctx.skel->name))
            std::cerr << "[EDGE] animation '" << name << "' (" << anim->num_joints << " joints) cannot drive skeleton '"
                      << ctx.skel->name << "' (" << ctx.skel->num_joints << " joints)" << std::endl;
        return sampled;
    }
    return eval_branch(L, idx, ctx, out, kind, depth);
}

// ---- Lua bindings ----
int l_NewInstance(lua_State* L) {
    const char* name = luaL_checkstring(L, 1);
    const EdgeSkeleton* sk = Skeletal_GetSkeleton(name);
    if (!sk) { lua_pushnil(L); return 1; }
    Instance in;
    in.skel = sk;
    in.local = sk->base;
    in.model.assign((size_t)sk->num_joints * 16, 0.0f);
    in.palette.assign((size_t)sk->num_joints * 16, 0.0f);
    in.alive = true;
    in.created_ms = SDL_GetTicks();
    update_matrices(in);
    int id = 0;
    for (size_t i = 0; i < s_instances.size(); ++i) {
        if (!s_instances[i].alive) { s_instances[i] = std::move(in); id = (int)i + 1; break; }
    }
    if (!id) { s_instances.push_back(std::move(in)); id = (int)s_instances.size(); }
    lua_pushinteger(L, id);
    lua_pushinteger(L, sk->num_joints);
    return 2;
}

int l_FreeInstance(lua_State* L) {
    int id = (int)luaL_checkinteger(L, 1);
    if (Instance* in = get_instance(id)) { in->alive = false; in->local.clear(); in->model.clear(); in->palette.clear(); }
    return 0;
}

int l_AnimInfo(lua_State* L) {
    const EdgeAnim* a = Skeletal_GetAnim(luaL_checkstring(L, 1));
    if (!a) { lua_pushnil(L); return 1; }
    lua_pushnumber(L, a->duration);
    lua_pushnumber(L, a->fps);
    lua_pushinteger(L, a->num_frames);
    return 3;
}

// __Edge_Eval(id, tree, preventMove) -> bool (false: nothing to play, bind pose kept)
int l_Eval(lua_State* L) {
    Instance* in = get_instance((int)luaL_checkinteger(L, 1));
    if (!in || !lua_istable(L, 2)) { lua_pushboolean(L, 0); return 1; }
    EvalCtx ctx{ in->skel };
    std::vector<JointTRS> pose(in->skel->base);
    bool ok = eval_node(L, 2, ctx, pose, 0);
    if (!ok) pose = in->skel->base;
    if (lua_toboolean(L, 3) && in->skel->num_joints > 0) {
        pose[0].t[0] = in->skel->base[0].t[0];
        pose[0].t[1] = in->skel->base[0].t[1];
        pose[0].t[2] = in->skel->base[0].t[2];
    }
    in->local = std::move(pose);
    in->posed = true;
    update_matrices(*in);
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int l_BoneCount(lua_State* L) {
    Instance* in = get_instance((int)luaL_checkinteger(L, 1));
    lua_pushinteger(L, in ? in->skel->num_joints : 0);
    return 1;
}

int l_Parent(lua_State* L) {
    Instance* in = get_instance((int)luaL_checkinteger(L, 1));
    int j = (int)luaL_checkinteger(L, 2);
    lua_pushinteger(L, (in && j >= 0 && j < in->skel->num_joints) ? in->skel->parent[j] : -1);
    return 1;
}

int l_FindJoint(lua_State* L) {
    Instance* in = get_instance((int)luaL_checkinteger(L, 1));
    const char* name = luaL_checkstring(L, 2);
    int r = -1;
    if (in) {
        const uint32_t h = crc32_inv(name);
        for (int j = 0; j < in->skel->num_joints; ++j)
            if (in->skel->name_hashes[j] == h) { r = j; break; }
    }
    lua_pushinteger(L, r);
    return 1;
}

// __Edge_Bone(id, joint, space) -> px,py,pz, qx,qy,qz,qw, sx,sy,sz   (space "Parent" or model/"Entity")
int l_Bone(lua_State* L) {
    Instance* in = get_instance((int)luaL_checkinteger(L, 1));
    int j = (int)luaL_checkinteger(L, 2);
    const char* space = lua_isstring(L, 3) ? lua_tostring(L, 3) : "Entity";
    if (!in || j < 0 || j >= in->skel->num_joints) return 0;
    float v[10];
    if (std::strcmp(space, "Parent") == 0) {
        const JointTRS& p = in->local[j];
        std::memcpy(v, p.t, 12); std::memcpy(v + 3, p.q, 16); std::memcpy(v + 7, p.s, 12);
    } else {
        const float* m = &in->model[(size_t)j * 16];
        v[0] = m[12]; v[1] = m[13]; v[2] = m[14];
        float sc[3], r[16];
        std::memset(r, 0, sizeof(r));
        for (int c = 0; c < 3; ++c) {
            sc[c] = std::sqrt(m[c * 4] * m[c * 4] + m[c * 4 + 1] * m[c * 4 + 1] + m[c * 4 + 2] * m[c * 4 + 2]);
            const float inv = sc[c] > 1e-12f ? 1.0f / sc[c] : 0.0f;
            for (int k = 0; k < 3; ++k) r[c * 4 + k] = m[c * 4 + k] * inv;
        }
        mat_to_quat(r, v + 3);
        v[7] = sc[0]; v[8] = sc[1]; v[9] = sc[2];
    }
    for (int i = 0; i < 10; ++i) lua_pushnumber(L, v[i]);
    return 10;
}

} // namespace

// ---------------------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------------------

const EdgeSkeleton* Skeletal_GetSkeleton(const std::string& name) {
    if (name.empty()) return nullptr;
    auto it = s_skeletons.find(name);
    if (it != s_skeletons.end()) return it->second.get();

    std::unique_ptr<EdgeSkeleton> sk;
    std::string path;
    std::vector<uint8_t> d;
    if (VFS_FindFile(name + ".skel_v2", path) && read_file_bytes(path, d) && d.size() >= 0x40 + kPad &&
        std::memcmp(d.data(), "60SE", 4) == 0) {
        sk = std::make_unique<EdgeSkeleton>();
        sk->name = name;
        const int n = (int)rd32(d.data() + 0x10);
        sk->num_joints = n;
        sk->num_channels = (int)rd32(d.data() + 0x14);
        const uint8_t* base = rel(d.data(), 0x18);
        const uint8_t* hashes = rel(d.data(), 0x20);
        if (!base || n <= 0 || n > 512 || (size_t)(base - d.data()) + (size_t)n * 48 > d.size()) {
            sk.reset();
        } else {
            sk->base.resize(n);
            sk->name_hashes.assign(n, 0);
            for (int j = 0; j < n; ++j) {
                const uint8_t* p = base + (size_t)j * 48;
                JointTRS& t = sk->base[j];
                for (int i = 0; i < 4; ++i) t.q[i] = rdf(p + 4 * i);
                for (int i = 0; i < 3; ++i) t.t[i] = rdf(p + 16 + 4 * i);
                for (int i = 0; i < 3; ++i) t.s[i] = rdf(p + 32 + 4 * i);
                if (hashes) sk->name_hashes[j] = rd32(hashes + 4 * j);
            }
            sk->parent.assign(n, -1);
            const uint32_t entries = rd32(d.data() + 0x3c);
            for (uint32_t i = 0; i < entries && 0x40 + 4 * (size_t)i + 4 <= d.size(); ++i) {
                const uint16_t jn = rd16(d.data() + 0x40 + 4 * i);
                const uint16_t pa = rd16(d.data() + 0x42 + 4 * i);
                if (jn < n) sk->parent[jn] = (pa == 0x7fff || pa >= n) ? -1 : (int)pa;
            }
            build_skeleton_matrices(*sk);
            if (Log_Verbose()) std::cout << "[EDGE] Loaded skeleton '" << name << "' (" << n << " joints)" << std::endl;
        }
    }
    const EdgeSkeleton* r = sk.get();
    s_skeletons[name] = std::move(sk);
    return r;
}

const EdgeAnim* Skeletal_GetAnim(const std::string& name) {
    if (name.empty()) return nullptr;
    auto it = s_anims.find(name);
    if (it != s_anims.end()) return it->second.get();

    std::unique_ptr<EdgeAnim> a;
    std::string path;
    if (VFS_FindFile(name + ".anim_v2", path)) {
        auto tmp = std::make_unique<EdgeAnim>();
        if (read_file_bytes(path, tmp->data) && tmp->data.size() >= 0x60 + kPad &&
            std::memcmp(tmp->data.data(), "60AE", 4) == 0) {
            tmp->name = name;
            tmp->duration = rdf(tmp->data.data() + 4);
            tmp->fps = rdf(tmp->data.data() + 8);
            tmp->num_joints = rd16(tmp->data.data() + 0xe);
            tmp->num_frames = rd16(tmp->data.data() + 0x10);
            a = std::move(tmp);
        }
    }
    if (!a && Log_Limit("edge-anim-missing " + std::string(name))) std::cerr << "[EDGE] Animation '" << name << "' not found" << std::endl;
    const EdgeAnim* r = a.get();
    s_anims[name] = std::move(a);
    return r;
}

bool Skeletal_Sample(const EdgeAnim& anim, const EdgeSkeleton& skel, float time, std::vector<JointTRS>& pose) {
    const uint8_t* d = anim.data.data();
    const size_t size = anim.data.size() - kPad;
    // An animation may drive fewer joints than the skeleton has (the Palace jump barrier "lspec1": 9 animated of 10);
    // the tracks name their joints, the rest stay in the bind pose.  Requiring an exact match left such objects
    // unanimated (the barrier never rose, but still killed the Prince).
    if (anim.num_joints > skel.num_joints || size < 0x60) return false;
    pose = skel.base;

    const int nent = rd16(d + 0x12);
    const uint8_t* times = rel(d, 0x3c);
    const uint8_t* sets = rel(d, 0x38);
    if (nent < 2 || !times || !sets) return true;

    // frame set lookup
    const float frame = std::max(time * anim.fps, 0.0f);
    const uint32_t frame_i = (uint32_t)frame;
    int lo = 0, hi = nent - 1;
    while (lo + 1 < hi) {
        const int mid = (lo + hi) >> 1;
        if (frame_i >= rd16(times + mid * 4)) lo = mid; else hi = mid;
    }
    const uint32_t start = rd16(times + lo * 4);
    const int count = rd16(times + lo * 4 + 2);
    const float local = frame - (float)start;
    int fi = (int)local;
    float frac = local - (float)fi;
    if (fi > count) { frac = 1.0f; fi = count; }
    const uint32_t fs_off = rd32(sets + lo * 8 + 4);
    if (fs_off + 16 >= size) return true;
    const uint8_t* fs = d + fs_off;

    const int n_rc = rd16(d + 0x16), n_tc = rd16(d + 0x18), n_sc = rd16(d + 0x1a);
    const int n_ra = rd16(d + 0x1e), n_ta = rd16(d + 0x20), n_sa = rd16(d + 0x22), n_ca = rd16(d + 0x24);
    const int n_cc = rd16(d + 0x1c);
    const uint8_t* A_rot = rel(d, 0x40);
    const uint8_t* A_trn = rel(d, 0x44);
    const uint8_t* A_scl = rel(d, 0x48);

    auto pad4 = [](int x) { return (x + 3) & ~3; };
    const int off_rc = 0;
    const int off_tc = (n_rc + 7) & ~7;
    const int off_sc = off_tc + pad4(n_tc);
    const int off_cc = off_sc + pad4(n_sc);
    const int off_ra = off_cc + pad4(n_cc);
    const int off_ta = off_ra + pad4(n_ra);
    const int off_sa = off_ta + pad4(n_ta);
    const uint8_t* lists = d + 0x60;
    auto joint_at = [&](int off, int i) -> int { return rd16(lists + 2 * (size_t)(off + i)); };
    const int nj = skel.num_joints;

    // constant components
    for (int i = 0; i < n_rc && A_rot; ++i) {
        const int j = joint_at(off_rc, i);
        if (j < nj) decode_quat(A_rot + 6 * (size_t)i, pose[j].q);
    }
    for (int i = 0; i < n_tc && A_trn; ++i) {
        const int j = joint_at(off_tc, i);
        if (j < nj) for (int c = 0; c < 3; ++c) pose[j].t[c] = rdf(A_trn + 12 * (size_t)i + 4 * c);
    }
    for (int i = 0; i < n_sc && A_scl; ++i) {
        const int j = joint_at(off_sc, i);
        if (j < nj) for (int c = 0; c < 3; ++c) pose[j].s[c] = rdf(A_scl + 12 * (size_t)i + 4 * c);
    }

    // frame set blocks
    uint16_t sz[8];
    for (int i = 0; i < 8; ++i) sz[i] = rd16(fs + 2 * i);
    const uint8_t* B0 = fs + 16;
    const uint8_t* B1 = B0 + sz[0];
    const uint8_t* B2 = B1 + sz[1];
    const uint8_t* B3 = B2 + sz[2];
    const uint8_t* BIT = B3 + sz[3];
    const uint32_t nbits = (uint32_t)(n_ra + n_ta + n_sa + n_ca) * (uint32_t)count;
    const uint8_t* RM = BIT + ((nbits + 7) >> 3);
    const uint8_t* TM = RM + sz[4];
    const uint8_t* SM = TM + sz[5];
    const size_t o_sm_end = (size_t)(SM - d) + sz[6];
    const size_t o_cm = (o_sm_end + 3) & ~(size_t)3;
    const size_t x_off = (o_cm + sz[7] + 15) & ~(size_t)15;
    if (x_off + 16 > size) return true;
    const uint8_t* X = d + x_off;
    const uint64_t hdr = (uint64_t)rd32(X) | ((uint64_t)rd32(X + 4) << 32);
    X += 16;
    const uint8_t* RL = X;
    const uint8_t* TL = RL + (hdr & 0xffff);
    const uint8_t* SL = TL + ((hdr >> 16) & 0xffff);

    // animated rotations
    {
        const uint8_t* mid = RM;
        for (int i = 0; i < n_ra; ++i) {
            const int j = joint_at(off_ra, i);
            KeyRef k = find_keys(BIT, (uint32_t)i * (uint32_t)count, count, fi, frac, B0 + 6 * (size_t)i, mid, RL + 6 * (size_t)i, 6);
            if (j >= nj) continue;
            float qa[4], qb[4];
            decode_quat(k.a, qa);
            decode_quat(k.b, qb);
            quat_slerp(qa, qb, k.t, pose[j].q);
        }
    }
    // animated translations / scales
    auto vec3_group = [&](int n, int off_list, uint32_t bit_base, const uint8_t* first, const uint8_t* mid, const uint8_t* last, bool is_scale) {
        for (int i = 0; i < n; ++i) {
            const int j = joint_at(off_list, i);
            KeyRef k = find_keys(BIT, bit_base + (uint32_t)i * (uint32_t)count, count, fi, frac, first + 12 * (size_t)i, mid, last + 12 * (size_t)i, 12);
            if (j >= nj) continue;
            float* dst = is_scale ? pose[j].s : pose[j].t;
            for (int c = 0; c < 3; ++c) {
                const float a = rdf(k.a + 4 * c), b = rdf(k.b + 4 * c);
                dst[c] = a + (b - a) * k.t;
            }
        }
    };
    vec3_group(n_ta, off_ta, (uint32_t)n_ra * (uint32_t)count, B1, TM, TL, false);
    vec3_group(n_sa, off_sa, (uint32_t)(n_ra + n_ta) * (uint32_t)count, B2, SM, SL, true);
    return true;
}

void Skeletal_Register(lua_State* L) {
    lua_register(L, "__Edge_NewInstance", l_NewInstance);
    lua_register(L, "__Edge_FreeInstance", l_FreeInstance);
    lua_register(L, "__Edge_AnimInfo", l_AnimInfo);
    lua_register(L, "__Edge_Eval", l_Eval);
    lua_register(L, "__Edge_BoneCount", l_BoneCount);
    lua_register(L, "__Edge_Parent", l_Parent);
    lua_register(L, "__Edge_FindJoint", l_FindJoint);
    lua_register(L, "__Edge_Bone", l_Bone);
}

// Developer aid (--scan-anims): decodes every animation in data/ on the skeleton it belongs to and reports the ones that
// do not fit it or produce broken poses (NaN, unit quaternions that are not, absurd translations / scales).  The owner is
// the skeleton whose name starts the animation's name, else one with the same joint count in the animation's character /
// folder (the Prince's skeletons, the shop and cinematic variants, the weapons...).
int Skeletal_ScanAll(const std::string& data_dir) {
    namespace fs = std::filesystem;
    struct Sk { std::string name, folder; int n; int char_no; };
    auto char_no_of = [](const std::string& path) {
        size_t p = path.find("Char_");
        if (p == std::string::npos) return -1;
        p += 5;
        int v = 0, digits = 0;
        while (p < path.size() && path[p] >= '0' && path[p] <= '9') { v = v * 10 + (path[p] - '0'); ++p; ++digits; }
        return digits ? v : -1;
    };
    std::vector<Sk> skels;
    std::vector<std::pair<std::string, std::string>> anims;   // name, folder
    std::error_code ec;
    for (auto& e : fs::recursive_directory_iterator(data_dir, ec)) {
        if (!e.is_regular_file()) continue;
        const std::string ext = e.path().extension().string();
        const std::string folder = e.path().parent_path().generic_string();
        if (ext == ".skel_v2") {
            const EdgeSkeleton* s = Skeletal_GetSkeleton(e.path().stem().string());
            if (s) skels.push_back({ s->name, folder, s->num_joints, char_no_of(folder) });
        } else if (ext == ".anim_v2") {
            anims.push_back({ e.path().stem().string(), folder });
        }
    }
    int ok = 0, no_skel = 0, broken = 0, partial = 0;
    for (const auto& [name, folder] : anims) {
        const EdgeAnim* a = Skeletal_GetAnim(name);
        if (!a) { std::cout << "[ANIMSCAN] cannot load " << name << std::endl; ++broken; continue; }
        const int cn = char_no_of(folder);
        const bool char_type = folder.find("CHAR_TYPE") != std::string::npos;
        const Sk* owner = nullptr;
        for (const Sk& s : skels)                       // name prefix
            if (name.compare(0, s.name.size(), s.name) == 0 && (!owner || s.name.size() > owner->name.size())) owner = &s;
        if (!owner) {
            for (const Sk& s : skels) {
                if (s.n != a->num_joints) continue;
                bool pool;
                if (cn >= 0) pool = s.char_no == cn;
                else if (char_type) pool = s.name.rfind("com_char_prince_", 0) == 0 && s.name.find("shop") == std::string::npos &&
                                           s.name.find("weapon") == std::string::npos;
                else if (folder.find("CINE") != std::string::npos) pool = s.char_no >= 0 || s.folder.find("CINE") != std::string::npos;
                else pool = s.folder == folder;
                if (pool) { owner = &s; break; }
            }
        }
        bool fallback = false;
        if (!owner) {   // last resort: any skeleton with the same joint count (the pairing is then a guess, say so)
            for (const Sk& s : skels) if (s.n == a->num_joints) { owner = &s; fallback = true; break; }
        }
        if (fallback) std::cout << "[ANIMSCAN] (guess) " << name << " -> " << owner->name << std::endl;
        if (!owner) {
            std::cout << "[ANIMSCAN] no skeleton for " << name << " (" << a->num_joints << " joints) in " << folder << std::endl;
            ++no_skel;
            continue;
        }
        const EdgeSkeleton* sk = Skeletal_GetSkeleton(owner->name);
        if (a->num_joints < sk->num_joints) ++partial;
        std::vector<JointTRS> pose;
        std::string problem;
        for (float f : { 0.0f, 0.1f, 0.25f, 0.5f, 0.75f, 0.9f, 1.0f }) {
            const float t = a->duration * f;
            if (!Skeletal_Sample(*a, *sk, t, pose)) { problem = "does not fit " + sk->name + " (" + std::to_string(sk->num_joints) + " joints)"; break; }
            for (int j = 0; j < (int)pose.size() && problem.empty(); ++j) {
                const JointTRS& p = pose[j];
                float qn = 0;
                for (int i = 0; i < 4; ++i) { if (!std::isfinite(p.q[i])) problem = "non-finite rotation"; qn += p.q[i] * p.q[i]; }
                for (int i = 0; i < 3; ++i) {
                    if (!std::isfinite(p.t[i]) || std::fabs(p.t[i]) > 1e5f) problem = "bad translation";
                    if (!std::isfinite(p.s[i]) || std::fabs(p.s[i]) > 1e3f) problem = "bad scale";
                }
                if (problem.empty() && std::fabs(std::sqrt(qn) - 1.0f) > 0.05f) problem = "rotation is not a unit quaternion (|q|=" + std::to_string(std::sqrt(qn)) + ")";
                if (!problem.empty()) problem += " at joint " + std::to_string(j) + ", t=" + std::to_string(t);
            }
            if (!problem.empty()) break;
        }
        if (problem.empty()) ++ok;
        else { ++broken; std::cout << "[ANIMSCAN] " << name << " on " << owner->name << ": " << problem << std::endl; }
    }
    std::cout << "[ANIMSCAN] animations=" << anims.size() << " fine=" << ok << " (of which driving fewer joints than the skeleton=" << partial
              << ") broken=" << broken << " no skeleton=" << no_skel << std::endl;
    return broken + no_skel;
}

void Skeletal_Shutdown() {
    s_instances.clear();
    s_skeletons.clear();
    s_anims.clear();
}

// A skeleton that was just created and has not been animated yet is in its bind pose (T-pose): the
// first frames of a new character must not be drawn until the script has evaluated its animation.
bool Skeletal_IsAwaitingFirstPose(int instance_id) {
    Instance* in = get_instance(instance_id);
    return in && !in->posed && (SDL_GetTicks() - in->created_ms) < 150;
}

const float* Skeletal_GetPalette(int instance_id, int& out_count) {
    Instance* in = get_instance(instance_id);
    if (!in) { out_count = 0; return nullptr; }
    out_count = in->skel->num_joints;
    return in->palette.data();
}

int Skeletal_FindJointByName(int instance_id, const char* name) {
    Instance* in = get_instance(instance_id);
    if (!in || !name) return -1;
    const uint32_t h = crc32_inv(name);
    for (int j = 0; j < in->skel->num_joints; ++j)
        if (in->skel->name_hashes[j] == h) return j;
    return -1;
}

bool Skeletal_GetJointModelPos(int instance_id, int joint, float out[3]) {
    Instance* in = get_instance(instance_id);
    if (!in || joint < 0 || joint >= in->skel->num_joints || in->model.size() < (size_t)(joint + 1) * 16) return false;
    for (int c = 0; c < 3; ++c) out[c] = in->model[(size_t)joint * 16 + 12 + c];
    return true;
}

const EdgeSkeleton* Skeletal_GetInstanceSkeleton(int instance_id) {
    Instance* in = get_instance(instance_id);
    return in ? in->skel : nullptr;
}

void Skeletal_SetBindOffset(int instance_id, const float t[3]) {
    Instance* in = get_instance(instance_id);
    if (!in) return;
    const bool on = std::fabs(t[0]) + std::fabs(t[1]) + std::fabs(t[2]) > 1e-3f;
    if (on == in->has_off && (!on || (in->bind_off[0] == t[0] && in->bind_off[1] == t[1] && in->bind_off[2] == t[2]))) return;
    in->has_off = on;
    for (int c = 0; c < 3; ++c) in->bind_off[c] = on ? t[c] : 0.0f;
    if (!in->model.empty()) update_matrices(*in);
}
