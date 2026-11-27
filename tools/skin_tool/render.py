"""A small software renderer (numpy) for previews: textured, back-face culled, z-buffered.  No GPU, no Blender needed."""
import numpy as np
from PIL import Image


def render(pos, tris, uv, tex, rot_z_deg=0.0, size=700, cull=True, bg=(52, 54, 66), span=None):
    """pos (n,3) game space (z up, faces +y); tris (m,3); uv (n,2); tex PIL RGBA/RGB image in file orientation (row = v * height)"""
    texa = np.asarray(tex.convert('RGBA'), np.float32)
    th = np.radians(rot_z_deg); c, s = np.cos(th), np.sin(th)
    p = np.stack([pos[:, 0] * c - pos[:, 1] * s, pos[:, 0] * s + pos[:, 1] * c, pos[:, 2]], 1)
    # the camera looks along +y: points with a smaller y are nearer
    mn = p.min(0); mx = p.max(0)
    span = span or max(mx[0] - mn[0], mx[2] - mn[2]) * 1.06
    sc = size / span
    cx = (mn[0] + mx[0]) / 2; cz = (mn[2] + mx[2]) / 2
    sx = (p[:, 0] - cx) * sc + size / 2; sy = size / 2 - (p[:, 2] - cz) * sc; sz = -p[:, 1]
    img = np.zeros((size, size, 3), np.float32); img[:] = bg
    zb = np.full((size, size), -1e18, np.float32)
    L = np.array([0.35, -0.55, 0.75]); L /= np.linalg.norm(L)
    H, W = texa.shape[:2]
    for tri in tris:
        a, b, d = tri
        x0, y0, x1, y1, x2, y2 = sx[a], sy[a], sx[b], sy[b], sx[d], sy[d]
        area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
        if abs(area) < 1e-9:
            continue
        n = np.cross(p[b] - p[a], p[d] - p[a]); nn = np.linalg.norm(n)
        if nn <= 0:
            continue
        if cull and n[1] > 0:
            continue
        shade = 0.6 + 0.4 * abs(float(np.dot(n / nn, L)))
        minx = max(int(min(x0, x1, x2)), 0); maxx = min(int(max(x0, x1, x2)) + 1, size - 1)
        miny = max(int(min(y0, y1, y2)), 0); maxy = min(int(max(y0, y1, y2)) + 1, size - 1)
        if minx > maxx or miny > maxy:
            continue
        xs, ys = np.meshgrid(np.arange(minx, maxx + 1) + 0.5, np.arange(miny, maxy + 1) + 0.5)
        w0 = ((x1 - xs) * (y2 - ys) - (x2 - xs) * (y1 - ys)) / area
        w1 = ((x2 - xs) * (y0 - ys) - (x0 - xs) * (y2 - ys)) / area
        w2 = 1 - w0 - w1
        m = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
        if not m.any():
            continue
        z = w0 * sz[a] + w1 * sz[b] + w2 * sz[d]
        sub = zb[miny:maxy + 1, minx:maxx + 1]
        ok = m & (z > sub)
        if not ok.any():
            continue
        u = (w0 * uv[a, 0] + w1 * uv[b, 0] + w2 * uv[d, 0]) % 1.0
        v = (w0 * uv[a, 1] + w1 * uv[b, 1] + w2 * uv[d, 1]) % 1.0
        col = texa[np.clip((v * H).astype(int), 0, H - 1), np.clip((u * W).astype(int), 0, W - 1)]
        ok &= col[..., 3] > 128
        if not ok.any():
            continue
        reg = img[miny:maxy + 1, minx:maxx + 1]
        reg[ok] = col[..., :3][ok] * shade
        sub[ok] = z[ok]
    return Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))
