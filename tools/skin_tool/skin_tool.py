#!/usr/bin/env python3
"""Time Run skin tool: take a character's model and texture out of the game, edit them in any tool (Blender, Krita, Photoshop, Substance...), put them back.

  python skin_tool.py export  --char 4             model (.glb, with the skeleton and skin weights) + texture (.png) + UV guide  ->  skin_work/char4/
  python skin_tool.py preview --char 4             front / side / back pictures of what the game will show (no Blender needed)
  python skin_tool.py preview --char 4 --work      the same for your edited files in skin_work/char4 (add --kind shop for the shop model)
  python skin_tool.py preview --char 4 --work --kind shop --watch   a window that redraws each time you save the texture or export the model
  python skin_tool.py import  --char 4 --glb skin_work/char4/char4_run.glb [--kind run|shop|both] [--texture my.png]
  python skin_tool.py texture --char 4 --png skin_work/char4/char4_texture.png
  python skin_tool.py reset   --char 4 --yes       remove the edited files of that character (the game uses its own again)

The results are written to game/data/mods/custom_skins/ (the 'Custom skins' mod folder), so the setting CustomSkins must be on.
See docs/SKIN_TOOL.md for the Blender and paint workflow."""
import argparse, io, os, shutil, struct, sys
import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from cgv import read_cgv
from skel import read_skel
import glbio, objio
from render import render

GAME = os.path.normpath(os.path.join(HERE, '..', '..', 'game'))
KINDS = {
    'run':  ('CHARACTER__NoPreload',     'com_char_prince_%d'),
    'shop': ('SHOPCHARACTER__NoPreload', 'com_char_prince_%dshop'),
}


def media(game): return os.path.join(game, 'data', 'extracted_PoPRunner', 'Media')
def overlay(game): return os.path.join(game, 'data', 'mods', 'custom_skins', 'Media')


def geom_rel(char, kind):
    part, nm = KINDS[kind]
    return os.path.join(part, 'Char_%d' % char, 'GEOMETRIES', 'LITTLE_SKIN', (nm % char) + '.geom_littleendian')


def skel_rel(char, kind):
    part, nm = KINDS[kind]
    return os.path.join(part, 'Char_%d' % char, 'GEOMETRIES', 'SKEL', (nm % char) + '.skel_v2')


def tex_dir_rel(char, kind):
    return os.path.join(KINDS[kind][0], 'Char_%d' % char, 'TEXTURES_iOS')


def find_geom(game, char, kind, from_mod):
    ov = os.path.join(overlay(game), geom_rel(char, kind))
    if from_mod and os.path.exists(ov): return ov, True
    return os.path.join(media(game), geom_rel(char, kind)), False


def load_texture(game, char, from_mod):
    """-> PIL RGBA image in 'file orientation' (the row of a texel is v * height, what glTF and every paint program show)"""
    name = 'com_char_tex_prince_%d' % char
    if from_mod:
        for kind in KINDS:
            p = os.path.join(overlay(game), tex_dir_rel(char, kind), name + '.png')
            if os.path.exists(p):
                return Image.open(p).convert('RGBA').transpose(Image.FLIP_TOP_BOTTOM), True     # the game flips PNGs on load: stored upside down
    cache = os.path.join(media(game), tex_dir_rel(char, 'shop'), name + '.pvr.cache')           # raw RGBA of the game's own texture
    raw = open(cache, 'rb').read()
    side = int(round((len(raw) / 4) ** 0.5))
    assert side * side * 4 == len(raw), 'unexpected texture cache size %d' % len(raw)
    return Image.fromarray(np.frombuffer(raw, np.uint8).reshape(side, side, 4).copy(), 'RGBA'), False


def save_texture(game, char, img, kinds=('run', 'shop')):
    name = 'com_char_tex_prince_%d' % char
    for kind in kinds:
        d = os.path.join(overlay(game), tex_dir_rel(char, kind)); os.makedirs(d, exist_ok=True)
        img.convert('RGBA').transpose(Image.FLIP_TOP_BOTTOM).save(os.path.join(d, name + '.png'))
        print('texture ->', os.path.join(d, name + '.png'))
    # a stale PVR cache of an edited texture is never used (the PNG is tried first), nothing to clean up


def sub_arrays(path):
    g = read_cgv(path); s = g['subs'][0]
    assert len(g['subs']) == 1, 'one submesh expected'
    return g, s


def write_cgv(template_path, out_path, pos, nrm, uv, bi, bw, idx):
    """same layout as the template (attributes, stride), new vertices.  The baked occlusion (w of the normal) is kept when the vertex count is unchanged, else set to 1."""
    g, s = sub_arrays(template_path)
    allowed = {0, 1, 5, 13, 14}
    assert {a[0] for a in s.attrs} <= allowed, 'unknown vertex attributes %s' % [a[0] for a in s.attrs]
    vc = len(pos); stride = s.vs
    buf = np.zeros((vc, stride), np.uint8)
    old = np.frombuffer(s.raw, np.uint8).reshape(s.vc, s.vs)
    for sem, fmt, off in s.attrs:
        if sem == 0:
            buf[:, off:off + 12] = np.asarray(pos, np.float32).view(np.uint8).reshape(vc, 12)
        elif sem == 1:
            n = np.asarray(nrm, np.float64); n = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
            n8 = np.clip(np.round(n * 127.0), -127, 127).astype(np.int8)
            w = old[:, off + 3].view(np.int8)[:, None] if vc == s.vc else np.full((vc, 1), 127, np.int8)
            buf[:, off:off + 4] = np.concatenate([n8, w], axis=1).view(np.uint8)
        elif sem == 5:
            u = np.clip(np.round((np.asarray(uv, np.float64) % 16.0) * 4096.0), 0, 65535).astype(np.uint16)
            buf[:, off:off + 4] = u.view(np.uint8).reshape(vc, 4)
        elif sem == 13:
            buf[:, off:off + 4] = np.asarray(bi, np.uint8)
        elif sem == 14:
            w8 = np.clip(np.round(np.asarray(bw, np.float64) * 255.0), 0, 255).astype(np.uint8)
            diff = 255 - w8.sum(axis=1).astype(int); w8[np.arange(vc), np.argmax(w8, axis=1)] += diff.astype(np.uint8)
            buf[:, off:off + 4] = w8
    raw = g['raw']
    hdr_end = 13 + 4 + 8 * len(s.attrs) + 16
    head = bytearray(raw[:hdr_end]); struct.pack_into('<I', head, hdr_end - 8, vc)
    idx = np.asarray(idx).reshape(-1)
    idx_t = idx.astype(np.uint16) if idx.max() < 65536 else idx.astype(np.uint32)
    out = bytes(head) + buf.tobytes() + struct.pack('<II', len(idx), idx_t.itemsize) + idx_t.tobytes() + g['tail']
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    open(out_path, 'wb').write(out)


def uv_guide(img, uv, idx):
    g = img.convert('RGB').copy(); d = ImageDraw.Draw(g, 'RGBA'); W, H = g.size
    for t in np.asarray(idx).reshape(-1, 3):
        q = uv[t]
        if (q > 1.0).any() or (q < 0.0).any(): continue
        pts = [(q[i, 0] * W, q[i, 1] * H) for i in range(3)]
        d.line(pts + [pts[0]], fill=(255, 255, 255, 150), width=1)
    return g


# ----------------------------------------------------------------------------------------------------------------- commands
def cmd_export(a):
    out = a.out or os.path.join('skin_work', 'char%d' % a.char)
    os.makedirs(out, exist_ok=True)
    tex, mod = load_texture(a.game, a.char, a.from_mod)
    tpath = os.path.join(out, 'char%d_texture.png' % a.char)
    tex.save(tpath); print('texture      ', tpath, tex.size, '(from the mod)' if mod else '(the game\'s own)')
    buf = io.BytesIO(); tex.save(buf, 'PNG')
    for kind in (['run', 'shop'] if a.kind == 'both' else [a.kind]):
        gp, from_ov = find_geom(a.game, a.char, kind, a.from_mod)
        g, s = sub_arrays(gp)
        n, par, M = read_skel(os.path.join(media(a.game), skel_rel(a.char, kind)))
        idx = s.idx.reshape(-1, 3).astype(np.int64)
        if a.format in ('glb', 'both'):
            path = os.path.join(out, 'char%d_%s.glb' % (a.char, kind))
            glbio.write_glb(path, s.pos.astype(np.float64), s.nrm.astype(np.float64), s.uv.astype(np.float64), s.bi.astype(np.int64), s.bw.astype(np.float64),
                            idx, par, M, buf.getvalue(), name='char%d_%s' % (a.char, kind))
            print('model %-5s  ' % kind, path, '%d vertices, %d triangles, %d joints' % (s.vc, len(idx), n), '(from the mod)' if from_ov else '', '(Blender 2.8+: with skeleton and weights)')
        if a.format in ('obj', 'both'):
            opath = os.path.join(out, 'char%d_%s.obj' % (a.char, kind))
            objio.write_obj(opath, s.pos.astype(np.float64), s.nrm.astype(np.float64), s.uv.astype(np.float64), idx, 'char%d_texture.png' % a.char, 'char%d_%s' % (a.char, kind))
            print('model %-5s  ' % kind, opath, '(Blender 2.7x and every other tool: shape and UV edits, weights are carried over automatically)')
        guide = uv_guide(tex, s.uv.astype(np.float64), idx)
        guide.save(os.path.join(out, 'char%d_%s_uv_guide.png' % (a.char, kind)))
    print('UV guide     ', os.path.join(out, 'char%d_<kind>_uv_guide.png' % a.char))


def joint_map(names, nj):
    m = {}
    for i, nm in enumerate(names):
        if nm.startswith('j') and nm[1:].isdigit() and int(nm[1:]) < nj: m[i] = int(nm[1:])
    if len(m) != len(names):
        print('warning: some joints are not named jNN; those are mapped by their order in the file')
        for i in range(len(names)): m.setdefault(i, min(i, nj - 1))
    return m


def cmd_import(a):
    kinds = ['run', 'shop'] if a.kind == 'both' else [a.kind]
    if a.glb:
        d = glbio.read_glb(a.glb)
    else:
        d = objio.read_obj(a.obj)
    for kind in kinds:
        tpl, _ = find_geom(a.game, a.char, kind, False)
        n, par, M = read_skel(os.path.join(media(a.game), skel_rel(a.char, kind)))
        if a.glb:
            jm = joint_map(d['joint_names'], n)
            bi = np.vectorize(lambda j: jm.get(int(j), 0))(d['joints']).astype(np.int64)
            bw = np.clip(d['weights'], 0, None)
            zero = (bw.sum(1) <= 1e-6)
            bw[zero] = [1, 0, 0, 0]; bi[zero] = [0, 0, 0, 0]
            bw = bw / np.maximum(bw.sum(1, keepdims=True), 1e-9)
            # at most 4 influences, the same joint listed twice is merged
            for i in range(len(bi)):
                seen = {}
                for q in range(4):
                    if bw[i, q] > 0: seen[bi[i, q]] = seen.get(bi[i, q], 0.0) + bw[i, q]
                items = sorted(seen.items(), key=lambda kv: -kv[1])[:4]
                bi[i] = 0; bw[i] = 0
                for q, (j, w) in enumerate(items): bi[i, q] = j; bw[i, q] = w
        else:
            # no skeleton in an .obj: the weights of the nearest vertices of the model as it is now (the mod's if there is one, else the game's)
            dpath, _ = find_geom(a.game, a.char, kind, True)
            ds = sub_arrays(dpath)[1]
            bi, bw = objio.transfer_weights(d['pos'], ds.pos.astype(np.float64), ds.bi.astype(np.int64), ds.bw.astype(np.float64))
        dst = os.path.join(overlay(a.game), geom_rel(a.char, kind))
        write_cgv(tpl, dst, d['pos'], d['nrm'], d['uv'], bi, bw, d['idx'].reshape(-1, 3))
        print('model %-5s  ->' % kind, dst, '(%d vertices, %d triangles)' % (len(d['pos']), len(d['idx']) // 3))
    if a.texture:
        save_texture(a.game, a.char, Image.open(a.texture))


def cmd_texture(a):
    save_texture(a.game, a.char, Image.open(a.png))


def resolve_work_files(a):
    """--work: fill in a.obj/a.glb/a.png from skin_work/charN unless they were given."""
    kind = 'run' if a.kind == 'both' else a.kind
    if a.work:                                         # the files of skin_work/charN (what export wrote and you edited)
        wd = os.path.join('skin_work', 'char%d' % a.char); base = os.path.join(wd, 'char%d_' % a.char)
        if not (a.glb or a.obj):
            for ext, key in (('.obj', 'obj'), ('.glb', 'glb')):
                if os.path.isfile(base + kind + ext): setattr(a, key, base + kind + ext); break
        if not a.png and os.path.isfile(base + 'texture.png'): a.png = base + 'texture.png'


def make_sheet(a):
    """Render the front / side / back sheet of the files named in a (or the live files). Returns the picture."""
    kind = 'run' if a.kind == 'both' else a.kind
    tex, _ = load_texture(a.game, a.char, True)
    tex_src = 'the mod/game texture'
    if a.png: tex = Image.open(a.png).convert('RGBA'); tex_src = a.png
    if a.glb or a.obj:
        d = glbio.read_glb(a.glb) if a.glb else objio.read_obj(a.obj); pos, uv, idx = d['pos'], d['uv'], d['idx'].reshape(-1, 3)
        model_src = a.glb or a.obj
    else:
        gp, _ = find_geom(a.game, a.char, kind, True)
        s = sub_arrays(gp)[1]; pos, uv, idx = s.pos.astype(np.float64), s.uv.astype(np.float64), s.idx.reshape(-1, 3).astype(np.int64)
        model_src = 'the mod/game %s model' % kind
    print('preview of: model = %s | texture = %s' % (model_src, tex_src))
    if not (a.glb or a.obj or a.png): print('  (these are the live game files; use --work to preview your skin_work folder)')
    span = max(np.ptp(pos[:, 0]), np.ptp(pos[:, 2])) * 1.06
    views = [render(pos, idx, uv, tex, r, a.size, span=span) for r in (0, 90, 180)]       # front (the character faces +y: seen from +y), side, back
    views[0], views[2] = render(pos, idx, uv, tex, 180, a.size, span=span), render(pos, idx, uv, tex, 0, a.size, span=span)
    sheet = Image.new('RGB', (a.size * 3, a.size))
    for i, v in enumerate(views): sheet.paste(v, (i * a.size, 0))
    return sheet


def watch_preview(a):
    """--watch: a window with the sheet that redraws whenever the model or texture file is saved or exported again."""
    import time, tkinter
    from PIL import ImageTk
    files = [f for f in (a.obj or a.glb, a.png) if f]
    if not files: sys.exit('--watch needs files to watch: add --work (or --obj / --glb / --png)')
    root = tkinter.Tk(); root.title('skin preview (char %d, %s): redraws when the files change' % (a.char, a.kind))
    status = tkinter.Label(root, anchor='w'); status.pack(side='bottom', fill='x')
    vbar = tkinter.Scrollbar(root, orient='vertical'); vbar.pack(side='right', fill='y')
    hbar = tkinter.Scrollbar(root, orient='horizontal'); hbar.pack(side='bottom', fill='x')
    canvas = tkinter.Canvas(root, highlightthickness=0, xscrollcommand=hbar.set, yscrollcommand=vbar.set)
    canvas.pack(side='left', fill='both', expand=True)
    vbar.configure(command=canvas.yview); hbar.configure(command=canvas.xview)
    item = canvas.create_image(0, 0, anchor='nw')
    canvas.bind('<MouseWheel>', lambda e: canvas.yview_scroll(-1 if e.delta > 0 else 1, 'units'))             # wheel: up / down
    canvas.bind('<Shift-MouseWheel>', lambda e: canvas.xview_scroll(-1 if e.delta > 0 else 1, 'units'))       # shift + wheel: left / right
    state = {'stamp': None, 'photo': None, 'sized': False}

    def poll():
        try:
            stamp = tuple(os.path.getmtime(f) for f in files)
        except OSError:
            stamp = None                                # a file is being rewritten right now: try again next time
        if stamp and stamp != state['stamp']:
            t0 = time.time()
            try:
                sheet = make_sheet(a)
                state['photo'] = ImageTk.PhotoImage(sheet); canvas.itemconfigure(item, image=state['photo'])
                canvas.configure(scrollregion=(0, 0, sheet.width, sheet.height))
                if not state['sized']:                  # first picture: open at its size, but never bigger than the screen; resize the window freely afterwards (the scroll bars follow)
                    state['sized'] = True
                    w = min(sheet.width + vbar.winfo_reqwidth(), root.winfo_screenwidth() - 80)
                    h = min(sheet.height + hbar.winfo_reqheight() + status.winfo_reqheight(), root.winfo_screenheight() - 120)
                    root.geometry('%dx%d' % (w, h))
                state['stamp'] = stamp
                status.configure(text='drawn %s in %.1f s from %s' % (time.strftime('%H:%M:%S'), time.time() - t0, ', '.join(files)))
            except Exception as e:                      # half-written file etc.: keep the old picture, try again when it changes again
                state['stamp'] = stamp
                status.configure(text='could not draw (%s: %s), waiting for the next save' % (type(e).__name__, e))
        root.after(500, poll)
    poll(); root.mainloop()


def cmd_preview(a):
    resolve_work_files(a)
    if a.watch: return watch_preview(a)
    sheet = make_sheet(a)
    out = a.out or os.path.join('skin_work', 'char%d' % a.char, 'char%d_preview.png' % a.char)
    os.makedirs(os.path.dirname(out) or '.', exist_ok=True)
    sheet.save(out); print('preview ->', out)


def cmd_reset(a):
    root = overlay(a.game); n = 0
    for kind in KINDS:
        d = os.path.join(root, KINDS[kind][0], 'Char_%d' % a.char)
        if os.path.isdir(d):
            print('removing', d)
            if a.yes: shutil.rmtree(d); n += 1
    if not a.yes: print('(nothing removed: add --yes)')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--game', default=GAME, help='the game folder (default: ../../game)')
    sp = ap.add_subparsers(dest='cmd', required=True)
    for name in ('export', 'import', 'texture', 'preview', 'reset'):
        p = sp.add_parser(name); p.add_argument('--char', type=int, required=True, help='character number (4 = the princess)')
        if name in ('export', 'preview', 'import'): p.add_argument('--kind', choices=['run', 'shop', 'both'], default='both' if name != 'preview' else 'run')
        if name == 'export': p.add_argument('--format', choices=['glb', 'obj', 'both'], default='both'); p.add_argument('--out'); p.add_argument('--from-mod', action='store_true', help='start from the current mod files instead of the game\'s own')
        if name == 'import': g = p.add_mutually_exclusive_group(required=True); g.add_argument('--glb'); g.add_argument('--obj'); p.add_argument('--texture')
        if name == 'texture': p.add_argument('--png', required=True)
        if name == 'preview': p.add_argument('--glb'); p.add_argument('--obj'); p.add_argument('--png'); p.add_argument('--out'); p.add_argument('--size', type=int, default=700); p.add_argument('--watch', action='store_true', help='open a window that redraws whenever the model or texture file changes (needs --work or --obj/--glb/--png)'); p.add_argument('--work', action='store_true', help='preview the files in skin_work/charN (model for --kind, and the texture) instead of the live game files')
        if name == 'reset': p.add_argument('--yes', action='store_true')
    a = ap.parse_args()
    {'export': cmd_export, 'import': cmd_import, 'texture': cmd_texture, 'preview': cmd_preview, 'reset': cmd_reset}[a.cmd](a)


if __name__ == '__main__':
    main()
