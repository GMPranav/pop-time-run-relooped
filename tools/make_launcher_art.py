"""Builds the launcher backgrounds (src/launcher/art/{main,graphics,controls,mods,audio}.jpg) from tools/launcher_art_src:
the Time Run logo, the loading screen art (main page, 750x510) and the main menu poses of four skins (settings tabs, 630x450).
python tools/make_launcher_art.py
The jpgs are embedded into TimeRun_Launcher.exe by cmake/embed_launcher_art.cmake."""
import os
from PIL import Image, ImageEnhance, ImageFilter
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "tools", "launcher_art_src")
OUT = os.path.join(ROOT, "src", "launcher", "art")
logo = Image.open(os.path.join(SRC, "logo.png")).convert("RGBA")

def put_logo(im, x, y, w):
    lh = round(logo.height * w / logo.width); lg = logo.resize((w, lh), Image.LANCZOS)
    sh = Image.new("RGBA", im.size, (0, 0, 0, 0)); a = lg.getchannel("A").point(lambda v: v * 200 // 255)
    sh.paste((0, 0, 0, 255), (x + 2 * K, y + 3 * K), a); sh = sh.filter(ImageFilter.GaussianBlur(4 * K))
    im = Image.alpha_composite(im, sh)
    layer = Image.new("RGBA", im.size, (0, 0, 0, 0)); layer.paste(lg, (x, y))
    return Image.alpha_composite(im, layer)

def crop_to(im, w, h, top):                     # largest w:h window at the full width, starting `top` (0..1) of the free height
    cw = im.width; ch = round(cw * h / w)
    if ch > im.height: ch = im.height; cw = round(ch * w / h)
    x0 = (im.width - cw) // 2; y0 = round((im.height - ch) * top)
    return im.crop((x0, y0, x0 + cw, y0 + ch)).resize((w, h), Image.LANCZOS).convert("RGBA")

# main page: the loading screen art, darkened at the top (logo) and at the bottom (status line, buttons)
K = 2                                           # the launcher draws the pictures at 750x510 / 630x450: they are made at twice that, so they stay sharp on scaled displays
W, H = 750 * K, 510 * K
im = crop_to(Image.open(os.path.join(SRC, "loading_portrait.jpg")).convert("RGB"), W, H, 0.17)
g = Image.new("L", (1, H)); g.putdata([int(max(170 * max(0, 1 - y / (H * .42)), 190 * max(0, (y / H - .66) / .34))) for y in range(H)])
im = Image.composite(Image.new("RGBA", (W, H), (0, 0, 0, 255)), im, g.resize((W, H)))
put_logo(im, 125 * K, 24 * K, 500 * K).convert("RGB").save(os.path.join(OUT, "main.jpg"), quality=95, subsampling=0)

# settings tabs: a skin pose each, under a translucent black layer, the logo on top of it
W, H = 630 * K, 450 * K
for name in ("graphics", "controls", "mods", "audio"):
    im = crop_to(Image.open(os.path.join(SRC, "tab_%s.jpg" % name)).convert("RGB"), W, H, 0.0)
    im = ImageEnhance.Brightness(im).enhance(1.35)            # the menu scene is dark: lift it before the layer goes over it
    im = Image.composite(Image.new("RGBA", (W, H), (0, 0, 0, 255)), im, Image.new("L", (W, H), 105))
    put_logo(im, 22 * K, 20 * K, 240 * K).convert("RGB").save(os.path.join(OUT, name + ".jpg"), quality=95, subsampling=0)
print("ok")
