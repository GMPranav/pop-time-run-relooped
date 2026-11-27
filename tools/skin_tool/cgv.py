"""Reader / writer of the game's 'CG_v' geometry files (.geom_littleendian), as GeometryManager reads them."""
import struct, numpy as np

FMT_SIZE = {17: 4, 19: 8, 29: 12, 30: 4, 32: 4, 33: 4}   # sizes seen so far; others reported

def fmt_size(f, table=None):
    if f in FMT_SIZE: return FMT_SIZE[f]
    raise ValueError('unknown vertex format %d' % f)

class Sub:
    pass

def read_cgv(path):
    b = open(path, 'rb').read()
    assert b[:5] == b'CG_v\0', b[:8]
    ver, ns = struct.unpack_from('<II', b, 5)
    pos = 13
    subs = []
    for s in range(ns):
        na, = struct.unpack_from('<I', b, pos); pos += 4
        attrs = []
        off = 0
        for a in range(na):
            sem, fmt = struct.unpack_from('<II', b, pos); pos += 8
            attrs.append((sem, fmt, off)); off += fmt_size(fmt)
        v1, v2, vc, vs = struct.unpack_from('<IIII', b, pos); pos += 16
        raw = b[pos:pos + vc * vs]; pos += vc * vs
        ic, ist = struct.unpack_from('<II', b, pos); pos += 8
        idx = np.frombuffer(b[pos:pos + ic * ist], dtype=np.uint16 if ist == 2 else np.uint32); pos += ic * ist
        sm = Sub(); sm.attrs = attrs; sm.v1 = v1; sm.v2 = v2; sm.vc = vc; sm.vs = vs; sm.raw = raw; sm.idx = idx.copy(); sm.ist = ist
        arr = np.frombuffer(raw, dtype=np.uint8).reshape(vc, vs)
        def col(sem, fmt=None):
            for (sm_, f_, o_) in attrs:
                if sm_ == sem and (fmt is None or f_ == fmt): return f_, o_
            return None
        p = col(0)
        sm.pos = arr[:, p[1]:p[1] + 12].copy().view(np.float32).reshape(vc, 3) if p else None
        n = col(1)
        sm.nrm = arr[:, n[1]:n[1] + 4].copy().view(np.int8).reshape(vc, 4)[:, :3].astype(np.float32) / 127.0 if n else None
        u = col(5)
        if u:
            if u[0] == 17: sm.uv = arr[:, u[1]:u[1] + 4].copy().view(np.uint16).reshape(vc, 2).astype(np.float32) / 4096.0
            else: sm.uv = arr[:, u[1]:u[1] + 8].copy().view(np.float32).reshape(vc, 2)
        else: sm.uv = None
        bi = col(13, 30); bw = col(14, 32)
        sm.bi = arr[:, bi[1]:bi[1] + 4].copy() if bi else None
        sm.bw = arr[:, bw[1]:bw[1] + 4].copy().astype(np.float32) / 255.0 if bw else None
        subs.append(sm)
    return {'version': ver, 'subs': subs, 'raw': b, 'tail': b[pos:]}

if __name__ == '__main__':
    import sys
    g = read_cgv(sys.argv[1])
    print('version', g['version'], 'submeshes', len(g['subs']), 'tail bytes', len(g['tail']))
    for i, s in enumerate(g['subs']):
        print(i, 'attrs', s.attrs, 'verts', s.vc, 'stride', s.vs, 'indices', len(s.idx), 'v1/v2', s.v1, s.v2)
        if s.pos is not None: print('   bbox', s.pos.min(0).round(3), s.pos.max(0).round(3))
