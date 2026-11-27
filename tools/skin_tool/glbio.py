"""Minimal glTF 2.0 binary (.glb) writer / reader for skinned meshes (what Blender imports and exports)."""
import json, struct
import numpy as np

# game space: z up, centimetres, the character faces +y.  glTF space: y up, metres.
# Blender's glTF importer turns glTF (x, y, z) into Blender (x, -z, y).
S = 0.01
A = np.array([[S, 0, 0], [0, 0, S], [0, -S, 0]], np.float64)          # game -> glTF
AINV = np.linalg.inv(A)
_D = np.array([[1, 0, 0], [0, 0, 1], [0, -1, 0]], np.float64)           # directions: the same swap without the scale


def to_gltf_points(p):
    return np.asarray(p, np.float64) @ A.T


def from_gltf_points(p):
    return np.asarray(p, np.float64) @ AINV.T


def to_gltf_dirs(n):
    return np.asarray(n, np.float64) @ _D.T


def from_gltf_dirs(n):
    return np.asarray(n, np.float64) @ _D


def _mat_to_trs(M):
    t = M[:3, 3].copy()
    sx = np.linalg.norm(M[:3, 0]); sy = np.linalg.norm(M[:3, 1]); sz = np.linalg.norm(M[:3, 2])
    R = M[:3, :3] / np.array([sx, sy, sz])
    tr = R[0, 0] + R[1, 1] + R[2, 2]
    if tr > 0:
        s = np.sqrt(tr + 1.0) * 2; w = 0.25 * s; x = (R[2, 1] - R[1, 2]) / s; y = (R[0, 2] - R[2, 0]) / s; z = (R[1, 0] - R[0, 1]) / s
    elif R[0, 0] > R[1, 1] and R[0, 0] > R[2, 2]:
        s = np.sqrt(1.0 + R[0, 0] - R[1, 1] - R[2, 2]) * 2; w = (R[2, 1] - R[1, 2]) / s; x = 0.25 * s; y = (R[0, 1] + R[1, 0]) / s; z = (R[0, 2] + R[2, 0]) / s
    elif R[1, 1] > R[2, 2]:
        s = np.sqrt(1.0 + R[1, 1] - R[0, 0] - R[2, 2]) * 2; w = (R[0, 2] - R[2, 0]) / s; x = (R[0, 1] + R[1, 0]) / s; y = 0.25 * s; z = (R[1, 2] + R[2, 1]) / s
    else:
        s = np.sqrt(1.0 + R[2, 2] - R[0, 0] - R[1, 1]) * 2; w = (R[1, 0] - R[0, 1]) / s; x = (R[0, 2] + R[2, 0]) / s; y = (R[1, 2] + R[2, 1]) / s; z = 0.25 * s
    return t, [x, y, z, w], [sx, sy, sz]


def write_glb(path, pos, nrm, uv, joints, weights, idx, skel_par, skel_world, png_bytes=None, name='mesh'):
    """pos/nrm in game space; uv (n,2); joints (n,4) joint indices; weights (n,4); idx flat triangle indices;
    skel_world: (n_joints,4,4) world matrices of the rest pose (game space)"""
    nj = len(skel_par)
    T = np.eye(4); T[:3, :3] = A
    Ti = np.linalg.inv(T)
    worlds = [T @ skel_world[j] @ Ti for j in range(nj)]
    nodes = []
    children = {j: [] for j in range(nj)}
    roots = []
    for j in range(nj):
        if skel_par[j] < 0:
            roots.append(j)
        else:
            children[skel_par[j]].append(j)
        local = worlds[j] if skel_par[j] < 0 else np.linalg.inv(worlds[skel_par[j]]) @ worlds[j]
        t, r, s = _mat_to_trs(local)
        nodes.append({'name': 'j%02d' % j, 'translation': [float(v) for v in t], 'rotation': [float(v) for v in r], 'scale': [float(v) for v in s]})
    for j in range(nj):
        if children[j]:
            nodes[j]['children'] = children[j]
    ibm = np.stack([np.linalg.inv(w).T for w in worlds]).astype(np.float32)          # glTF matrices are column-major
    buf = bytearray(); views = []; accs = []

    def add(arr, comp, typ, target=None, minmax=False):
        while len(buf) % 4:
            buf.append(0)
        off = len(buf); data = np.ascontiguousarray(arr).tobytes(); buf.extend(data)
        bv = {'buffer': 0, 'byteOffset': off, 'byteLength': len(data)}
        if target:
            bv['target'] = target
        views.append(bv)
        a = {'bufferView': len(views) - 1, 'componentType': comp, 'count': int(len(arr)), 'type': typ}
        if minmax:
            a['min'] = [float(v) for v in arr.min(0)]; a['max'] = [float(v) for v in arr.max(0)]
        accs.append(a)
        return len(accs) - 1

    P = to_gltf_points(pos).astype(np.float32); N = to_gltf_dirs(nrm).astype(np.float32)
    a_pos = add(P, 5126, 'VEC3', 34962, True); a_nrm = add(N, 5126, 'VEC3', 34962)
    a_uv = add(np.asarray(uv, np.float32), 5126, 'VEC2', 34962)
    a_j = add(np.asarray(joints, np.uint16), 5123, 'VEC4', 34962); a_w = add(np.asarray(weights, np.float32), 5126, 'VEC4', 34962)
    a_i = add(np.asarray(idx, np.uint32).reshape(-1), 5125, 'SCALAR', 34963)
    a_ibm = add(ibm, 5126, 'MAT4')
    gltf = {'asset': {'version': '2.0', 'generator': 'Time Run skin_tool'}, 'scene': 0, 'scenes': [{'nodes': roots + [nj]}]}
    prim = {'attributes': {'POSITION': a_pos, 'NORMAL': a_nrm, 'TEXCOORD_0': a_uv, 'JOINTS_0': a_j, 'WEIGHTS_0': a_w}, 'indices': a_i, 'mode': 4}
    nodes.append({'name': name, 'mesh': 0, 'skin': 0})
    gltf['nodes'] = nodes
    gltf['skins'] = [{'name': name + '_skin', 'joints': list(range(nj)), 'inverseBindMatrices': a_ibm, 'skeleton': roots[0]}]
    if png_bytes:
        while len(buf) % 4:
            buf.append(0)
        off = len(buf); buf.extend(png_bytes); views.append({'buffer': 0, 'byteOffset': off, 'byteLength': len(png_bytes)})
        gltf['images'] = [{'bufferView': len(views) - 1, 'mimeType': 'image/png'}]
        gltf['samplers'] = [{'magFilter': 9729, 'minFilter': 9987, 'wrapS': 10497, 'wrapT': 10497}]
        gltf['textures'] = [{'sampler': 0, 'source': 0}]
        gltf['materials'] = [{'name': 'skin', 'doubleSided': True, 'pbrMetallicRoughness': {'baseColorTexture': {'index': 0}, 'metallicFactor': 0.0, 'roughnessFactor': 1.0}}]
        prim['material'] = 0
    gltf['meshes'] = [{'name': name, 'primitives': [prim]}]
    gltf['accessors'] = accs; gltf['bufferViews'] = views; gltf['buffers'] = [{'byteLength': len(buf)}]
    js = json.dumps(gltf).encode(); js += b' ' * ((4 - len(js) % 4) % 4)
    while len(buf) % 4:
        buf.append(0)
    out = (struct.pack('<4sII', b'glTF', 2, 12 + 8 + len(js) + 8 + len(buf)) + struct.pack('<I4s', len(js), b'JSON') + js +
           struct.pack('<I4s', len(buf), b'BIN\x00') + bytes(buf))
    open(path, 'wb').write(out)


_COMP = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
_NUM = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}


def _read_acc(g, binb, i):
    a = g['accessors'][i]; bv = g['bufferViews'][a['bufferView']]
    dt = np.dtype(_COMP[a['componentType']]); k = _NUM[a['type']]
    off = bv.get('byteOffset', 0) + a.get('byteOffset', 0); stride = bv.get('byteStride') or dt.itemsize * k
    n = a['count']
    if stride == dt.itemsize * k:
        arr = np.frombuffer(binb, dt, n * k, off).reshape(n, k)
    else:
        arr = np.stack([np.frombuffer(binb, dt, k, off + i_ * stride) for i_ in range(n)])
    if a.get('normalized'):
        arr = arr.astype(np.float64) / np.iinfo(dt).max
    return arr


def read_glb(path):
    """-> dict(pos, nrm, uv, joints, weights, idx, joint_names): game space, the primitives concatenated"""
    b = open(path, 'rb').read()
    magic, ver, ln = struct.unpack_from('<4sII', b, 0)
    assert magic == b'glTF', 'not a .glb file'
    pos = 12; g = None; binb = b''
    while pos < len(b):
        cl, ct = struct.unpack_from('<I4s', b, pos); data = b[pos + 8:pos + 8 + cl]; pos += 8 + cl
        if ct == b'JSON':
            g = json.loads(data)
        elif ct.startswith(b'BIN'):
            binb = data
    P, N, U, J, W, I = [], [], [], [], [], []; base = 0
    skin = g['skins'][0] if g.get('skins') else None
    names = [g['nodes'][j].get('name', '') for j in skin['joints']] if skin else []
    for mesh in g['meshes']:
        for pr in mesh['primitives']:
            at = pr['attributes']
            p = _read_acc(g, binb, at['POSITION']).astype(np.float64); n = len(p)
            nr = _read_acc(g, binb, at['NORMAL']).astype(np.float64) if 'NORMAL' in at else np.tile([0, 1, 0.0], (n, 1))
            uv = _read_acc(g, binb, at['TEXCOORD_0']).astype(np.float64) if 'TEXCOORD_0' in at else np.zeros((n, 2))
            jj = _read_acc(g, binb, at['JOINTS_0']).astype(np.int64) if 'JOINTS_0' in at else np.zeros((n, 4), np.int64)
            ww = _read_acc(g, binb, at['WEIGHTS_0']).astype(np.float64) if 'WEIGHTS_0' in at else np.tile([1, 0, 0, 0.0], (n, 1))
            ix = _read_acc(g, binb, pr['indices']).reshape(-1).astype(np.int64) if 'indices' in pr else np.arange(n)
            P.append(p); N.append(nr); U.append(uv); J.append(jj); W.append(ww); I.append(ix + base); base += n
    return dict(pos=from_gltf_points(np.concatenate(P)), nrm=from_gltf_dirs(np.concatenate(N)), uv=np.concatenate(U), joints=np.concatenate(J),
                weights=np.concatenate(W), idx=np.concatenate(I), joint_names=names)
