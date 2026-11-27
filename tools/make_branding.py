"""Branding: the "Relooped" logo (original logo + a RELOOPED line) and the game / launcher icons.
python tools/make_branding.py
  tools/launcher_art_src/logo.png                      the logo the launcher pictures are built from (make_launcher_art.py)
  tools/data_patches/.../BackGroundLogo.png (x2)       the same logo for the in-game loading screens (copied over the extracted one)
  src/resources/game.ico, launcher.ico                 the icons of the two exes (src/resources/timerun.rc)"""
import os
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "tools", "launcher_art_src")
FONT = os.path.join(ROOT, "game", "data", "extracted_PoPRunner", "Media", "UI__Preload", "FILES", "Albertus_Medium.ttf")
GOLD_TOP, GOLD_BOT, EDGE = (252, 204, 92), (214, 150, 52), (88, 40, 8)

def spaced_text_mask(text, font, tracking):
    widths = [font.getlength(c) for c in text]
    w = int(sum(widths) + tracking * (len(text) - 1)) + 4
    m = Image.new("L", (w, int(font.size * 1.4)), 0); d = ImageDraw.Draw(m); x = 2
    for c, cw in zip(text, widths):
        d.text((x, 0), c, font=font, fill=255); x += cw + tracking
    return m.crop(m.getbbox())

def gold_text(text, height, tracking, stroke, top=GOLD_TOP, bot=GOLD_BOT, edge=EDGE):
    font = ImageFont.truetype(FONT, int(height * 1.45))
    m = spaced_text_mask(text, font, tracking)
    pad = stroke + 6
    big = Image.new("L", (m.width + 2 * pad, m.height + 2 * pad), 0); big.paste(m, (pad, pad))
    outline = big.filter(ImageFilter.MaxFilter(stroke * 2 + 1)).filter(ImageFilter.GaussianBlur(0.6))
    out = Image.new("RGBA", big.size, (0, 0, 0, 0))
    out.paste(Image.new("RGBA", big.size, edge + (255,)), (0, 0), outline)
    grad = Image.new("RGBA", big.size)
    for y in range(big.height):
        t = max(0.0, min(1.0, (y - pad) / max(1, m.height)))
        col = tuple(int(top[i] + (bot[i] - top[i]) * t) for i in range(3))
        ImageDraw.Draw(grad).line([(0, y), (big.width, y)], fill=col + (255,))
    out.paste(grad, (0, 0), big)
    return out

def build_logo():
    orig = Image.open(os.path.join(SRC, "logo_original.png")).convert("RGBA")
    W, H = orig.size
    k = 0.74
    small = orig.resize((round(W * k), round(H * k)), Image.LANCZOS)
    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    canvas.alpha_composite(small, ((W - small.width) // 2, 0))
    txt = gold_text("RELOOPED", 38, 24, 3, top=(226, 170, 255), bot=(160, 84, 226), edge=(40, 10, 76))
    sh = Image.new("RGBA", txt.size, (0, 0, 0, 0)); sh.paste((0, 0, 0, 150), (0, 0), txt.getchannel("A"))
    sh = sh.filter(ImageFilter.GaussianBlur(4))
    x = (W - txt.width) // 2; y = H - txt.height - 2
    layer = Image.new("RGBA", (W, H), (0, 0, 0, 0)); layer.alpha_composite(sh, (x + 2, y + 4)); layer.alpha_composite(txt, (x, y))
    canvas = Image.alpha_composite(canvas, layer)
    canvas.save(os.path.join(SRC, "logo.png"))
    for rel in ("extracted_PoPRunner/Media/Graph/Common", "extracted_PoPRunner/LiveUpdate/Common/Media"):
        d = os.path.join(ROOT, "tools", "data_patches", rel); os.makedirs(d, exist_ok=True)
        canvas.save(os.path.join(d, "BackGroundLogo.png"))
    return canvas

def badge(size, kind):
    """A round badge: a gold loop arrow (game) or a gear (launcher) on dark brown."""
    S = size * 4
    im = Image.new("RGBA", (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    c = S / 2
    d.ellipse([2, 2, S - 3, S - 3], fill=(50, 22, 8, 255), outline=GOLD_TOP + (255,), width=max(2, S // 16))
    import math
    if kind == "loop":
        r = S * 0.27; w = max(3, S // 9)
        d.arc([c - r, c - r, c + r, c + r], start=-40, end=250, fill=GOLD_TOP + (255,), width=w)
        a = math.radians(250); ex, ey = c + r * math.cos(a), c + r * math.sin(a)
        tx, ty = -math.sin(a), math.cos(a); rx, ry = math.cos(a), math.sin(a); hl = S * 0.15
        d.polygon([(ex + tx * hl * 1.3, ey + ty * hl * 1.3), (ex + rx * hl * 1.1, ey + ry * hl * 1.1), (ex - rx * hl * 1.1, ey - ry * hl * 1.1)], fill=GOLD_TOP + (255,))
    else:
        n = 8; ro, ri = S * 0.31, S * 0.23
        pts = []
        for i in range(n * 2):
            ang = math.pi * i / n; rr = ro if i % 2 == 0 else ri
            for off in (-0.28, 0.28):
                pts.append((c + rr * math.cos(ang + off * math.pi / n), c + rr * math.sin(ang + off * math.pi / n)))
        d.polygon(pts, fill=GOLD_TOP + (255,)); d.ellipse([c - S * 0.1, c - S * 0.1, c + S * 0.1, c + S * 0.1], fill=(50, 22, 8, 255))
    return im.resize((size, size), Image.LANCZOS)

def build_icons():
    base = Image.open(os.path.join(ROOT, "game", "app_icon.png")).convert("RGBA")
    out = os.path.join(ROOT, "src", "resources"); os.makedirs(out, exist_ok=True)
    for name, kind in (("game", None), ("launcher", "gear")):
        big = base.copy()
        if kind:                                    # the game keeps the artwork as it is; the launcher gets the gear badge
            b = badge(round(base.width * 0.42), kind)
            big.alpha_composite(b, (base.width - b.width - 6, base.height - b.height - 6))
        big.save(os.path.join(out, name + ".ico"), sizes=[(256, 256), (128, 128), (64, 64), (48, 48), (32, 32), (24, 24), (16, 16)])
        big.save(os.path.join(SRC, "icon_" + name + ".png"))

if __name__ == "__main__":
    build_logo(); build_icons(); print("ok")
