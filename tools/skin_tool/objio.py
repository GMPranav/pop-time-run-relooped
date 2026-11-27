"""Wavefront .obj writer / reader (what Blender 2.7x and every other 3D tool can load), in the same axis convention as the .glb files:
game space (z up, cm, faces +y)  <->  obj space (y up, metres; Blender's importer turns it into z up with the character facing +y)."""
import os
import numpy as np
from glbio import to_gltf_points, from_gltf_points, to_gltf_dirs, from_gltf_dirs


def write_obj(path, pos, nrm, uv, idx, texture_name=None, name='mesh'):
    base = os.path.splitext(os.path.basename(path))[0]
    P = to_gltf_points(pos); N = to_gltf_dirs(nrm)
    N = N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    with open(path, 'w') as f:
        f.write('# Time Run skin_tool: %d vertices, %d triangles (y up, metres)\n' % (len(P), len(idx)))
        if texture_name:
            f.write('mtllib %s.mtl\n' % base)
        f.write('o %s\n' % name)
        for p in P: f.write('v %.6f %.6f %.6f\n' % tuple(p))
        for u in uv: f.write('vt %.6f %.6f\n' % (u[0], 1.0 - u[1]))
        for n in N: f.write('vn %.5f %.5f %.5f\n' % tuple(n))
        if texture_name:
            f.write('usemtl skin\n')
        f.write('s 1\n')
        for t in np.asarray(idx).reshape(-1, 3):
            f.write('f %d/%d/%d %d/%d/%d %d/%d/%d\n' % tuple(v for k in t for v in (k + 1, k + 1, k + 1)))
    if texture_name:
        with open(os.path.join(os.path.dirname(path), base + '.mtl'), 'w') as f:
            f.write('newmtl skin\nKa 1 1 1\nKd 1 1 1\nKs 0 0 0\nd 1\nillum 1\nmap_Kd %s\n' % texture_name)


def read_obj(path):
    """-> dict(pos, nrm, uv, idx): vertices are the distinct (position, uv, normal) combinations of the faces, as the game needs them"""
    v, vt, vn = [], [], []
    faces = []
    for line in open(path, 'r', errors='replace'):
        if line.startswith('v '): v.append([float(x) for x in line.split()[1:4]])
        elif line.startswith('vt '): vt.append([float(x) for x in line.split()[1:3]])
        elif line.startswith('vn '): vn.append([float(x) for x in line.split()[1:4]])
        elif line.startswith('f '):
            corners = []
            for tok in line.split()[1:]:
                p = tok.split('/')
                vi = int(p[0]); ti = int(p[1]) if len(p) > 1 and p[1] else 0; ni = int(p[2]) if len(p) > 2 and p[2] else 0
                vi = vi - 1 if vi > 0 else len(v) + vi
                ti = ti - 1 if ti > 0 else (len(vt) + ti if ti < 0 else -1)
                ni = ni - 1 if ni > 0 else (len(vn) + ni if ni < 0 else -1)
                corners.append((vi, ti, ni))
            for k in range(1, len(corners) - 1):
                faces.append((corners[0], corners[k], corners[k + 1]))
    v = np.array(v, np.float64); vt = np.array(vt, np.float64).reshape(-1, 2); vn = np.array(vn, np.float64).reshape(-1, 3)
    key = {}; pos = []; uv = []; nr = []; idx = []
    for tri in faces:
        row = []
        for c in tri:
            if c not in key:
                key[c] = len(pos)
                pos.append(v[c[0]]); uv.append([vt[c[1], 0], 1.0 - vt[c[1], 1]] if c[1] >= 0 and len(vt) else [0.0, 0.0])
                nr.append(vn[c[2]] if c[2] >= 0 and len(vn) else [0.0, 1.0, 0.0])
            row.append(key[c])
        idx.append(row)
    return dict(pos=from_gltf_points(np.array(pos)), nrm=from_gltf_dirs(np.array(nr)), uv=np.array(uv), idx=np.array(idx, np.int64).reshape(-1))


def transfer_weights(new_pos, donor_pos, donor_bi, donor_bw, k=6):
    """skin weights for edited vertices: the weights of the nearest original vertices, blended by distance (exact for vertices that did not move)"""
    n = len(new_pos)
    bi = np.zeros((n, 4), np.int64); bw = np.zeros((n, 4), np.float64)
    donor_pos = donor_pos.astype(np.float32)
    for s0 in range(0, n, 1500):
        P = new_pos[s0:s0 + 1500].astype(np.float32)
        d2 = ((P[:, None, :] - donor_pos[None, :, :]) ** 2).sum(2)
        nn = np.argpartition(d2, k, axis=1)[:, :k]
        for r in range(len(P)):
            acc = {}
            for j in nn[r]:
                w = 1.0 / (np.sqrt(d2[r, j]) + 0.25) ** 2
                for b, ww in zip(donor_bi[j], donor_bw[j]):
                    if ww > 0: acc[int(b)] = acc.get(int(b), 0.0) + w * float(ww)
            top = sorted(acc.items(), key=lambda kv: -kv[1])[:4]
            tot = sum(x for _, x in top) or 1.0
            for q, (b, x) in enumerate(top): bi[s0 + r, q] = b; bw[s0 + r, q] = x / tot
    return bi, bw
