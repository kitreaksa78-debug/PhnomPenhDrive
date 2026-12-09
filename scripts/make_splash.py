#!/usr/bin/env python3
"""Builds app/src/main/assets/splash.png (loading-screen art with logo and motorbike).

The motorbike is cut out of the project's own actor atlas (tex/actor_atlas.pptex).
Run from the repo root:  python3 scripts/make_splash.py
"""
import math, os, random, struct, glob
from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageOps, ImageChops

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "app/src/main/assets/splash.png")
ATLAS = os.path.join(ROOT, "app/src/main/assets/tex/actor_atlas.pptex")
W, H, S = 1600, 720, 2          # final size, supersample factor
w, h = W * S, H * S
random.seed(7)

def font(names, size):
    for pat in names:
        for p in glob.glob(pat, recursive=True):
            try:
                return ImageFont.truetype(p, size)
            except Exception:
                pass
    return ImageFont.load_default()

ANTON = ["/usr/share/fonts/truetype/google-fonts/ofl/anton/*.ttf"]
POP_BI = ["/usr/share/fonts/truetype/google-fonts/Poppins-BoldItalic.ttf"]
POP_M = ["/usr/share/fonts/truetype/google-fonts/Poppins-Medium.ttf"]

def lerp(a, b, t): return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))

# ---- sky --------------------------------------------------------------
HOR = int(h * 0.64)
sky = Image.new("RGB", (w, h))
px = ImageDraw.Draw(sky)
stops = [(0.0, (14, 12, 44)), (0.35, (58, 24, 88)), (0.62, (176, 52, 96)),
         (0.82, (255, 118, 58)), (1.0, (255, 190, 96))]
for y in range(HOR):
    t = y / HOR
    for i in range(len(stops) - 1):
        if stops[i][0] <= t <= stops[i + 1][0]:
            k = (t - stops[i][0]) / (stops[i + 1][0] - stops[i][0])
            px.line([(0, y), (w, y)], fill=lerp(stops[i][1], stops[i + 1][1], k))
            break
img = sky.copy()
# sun glow
sun = Image.new("RGB", (w, h), (0, 0, 0))
sd = ImageDraw.Draw(sun)
cx, cy = int(w * 0.70), HOR - int(h * 0.02)
for r, c in ((int(h * 0.60), (60, 24, 10)), (int(h * 0.38), (130, 55, 18)),
             (int(h * 0.20), (230, 120, 40)), (int(h * 0.095), (255, 224, 150))):
    sd.ellipse([cx - r, cy - r, cx + r, cy + r], fill=c)
sun = sun.filter(ImageFilter.GaussianBlur(h * 0.05))
img = ImageChops.add(img, sun)
d = ImageDraw.Draw(img)
# thin clouds
for _ in range(14):
    y = random.randint(int(h * 0.08), int(h * 0.50)); x = random.randint(-200, w)
    L = random.randint(300, 900); th = random.randint(6, 16)
    cl = Image.new("L", (w, h), 0)
    ImageDraw.Draw(cl).ellipse([x, y, x + L, y + th], fill=70)
    cl = cl.filter(ImageFilter.GaussianBlur(10))
    img = Image.composite(Image.new("RGB", (w, h), (255, 170, 120)), img, cl)
d = ImageDraw.Draw(img)

# ---- skyline ----------------------------------------------------------
def skyline(base, color, hmin, hmax, wmin, wmax, lit=0.0, seed=1):
    rnd = random.Random(seed)
    x = -40
    while x < w:
        bw = rnd.randint(wmin, wmax) * S // 2
        bh = rnd.randint(hmin, hmax) * S // 2
        d.rectangle([x, base - bh, x + bw, base], fill=color)
        if rnd.random() < 0.25:
            d.rectangle([x + bw * 0.4, base - bh - 24 * S // 2, x + bw * 0.6, base - bh], fill=color)
        if lit:
            for wy in range(base - bh + 10 * S // 2, base - 8, 14 * S // 2):
                for wx in range(int(x + 6 * S // 2), int(x + bw - 8 * S // 2), 12 * S // 2):
                    if rnd.random() < lit:
                        d.rectangle([wx, wy, wx + 4 * S // 2, wy + 6 * S // 2], fill=(255, 196, 110))
        x += bw + rnd.randint(0, 6) * S // 2
skyline(HOR, (72, 30, 84), 60, 170, 40, 90, 0.0, 3)
# Vattanac-style tower
tx = int(w * 0.47)
d.polygon([(tx, HOR), (tx, HOR - 330 * S // 2 * 1), (tx + 26 * S, HOR - 360 * S), (tx + 52 * S, HOR - 330 * S), (tx + 52 * S, HOR)], fill=(52, 22, 70))
skyline(HOR, (36, 16, 56), 40, 120, 36, 80, 0.18, 9)

# ---- Independence Monument -------------------------------------------
def monument(x0, base, scale, col, rim):
    u = scale * S
    tiers = [(60, 20), (52, 20), (44, 20), (36, 20), (28, 20)]
    y = base
    d.rectangle([x0 - 140 * u / 100, y - 14 * u / 100, x0 + 140 * u / 100, y], fill=col)
    y -= 14 * u / 100
    d.rectangle([x0 - 125 * u / 100, y - 14 * u / 100, x0 + 125 * u / 100, y], fill=col)
    y -= 14 * u / 100
    for tw, th in tiers:
        hh = th * u / 100 * 1.6
        d.rectangle([x0 - tw * u / 100, y - hh, x0 + tw * u / 100, y], fill=col)
        # naga-like corner spikes
        for sx in (-1, 1):
            d.polygon([(x0 + sx * tw * u / 100, y - hh), (x0 + sx * (tw + 7) * u / 100, y - hh - 8 * u / 100),
                       (x0 + sx * (tw - 4) * u / 100, y - hh - 4 * u / 100)], fill=col)
        d.line([(x0 - tw * u / 100, y - hh), (x0 + tw * u / 100, y - hh)], fill=rim, width=max(2, S))
        y -= hh
    d.polygon([(x0 - 22 * u / 100, y), (x0 + 22 * u / 100, y), (x0 + 3 * u / 100, y - 130 * u / 100),
               (x0 - 3 * u / 100, y - 130 * u / 100)], fill=col)
monument(int(w * 0.70), HOR + 6 * S, 120, (46, 18, 48), (255, 150, 80))
skyline(HOR + 10 * S, (24, 10, 36), 20, 70, 30, 70, 0.30, 21)
# trees along horizon
rnd = random.Random(5)
for _ in range(80):
    x = rnd.randint(0, w); r = rnd.randint(10, 22) * S // 2
    d.ellipse([x - r, HOR - r, x + r, HOR + 4 * S], fill=(18, 12, 30))

# ---- road -------------------------------------------------------------
road = Image.new("RGB", (w, h), (0, 0, 0))
rd = ImageDraw.Draw(road)
rd.rectangle([0, HOR + 8 * S, w, h], fill=(26, 22, 34))
for y in range(HOR + 8 * S, h):
    t = (y - HOR) / (h - HOR)
    rd.line([(0, y), (w, y)], fill=lerp((78, 40, 52), (16, 14, 22), min(1, t * 1.3)))
img.paste(road.crop((0, HOR + 8 * S, w, h)), (0, HOR + 8 * S))
d = ImageDraw.Draw(img)
vx = int(w * 0.70)
for lane in (0.0, 1.2):
    pts = []
    for i in range(14):
        t0 = (i / 14) ** 2.0; t1 = ((i + 0.55) / 14) ** 2.0
        y0 = HOR + 8 * S + (h - HOR - 8 * S) * t0; y1 = HOR + 8 * S + (h - HOR - 8 * S) * t1
        x0 = vx + lane * (0.2 + 2200 * t0 * S / 2); x1 = vx + lane * (0.2 + 2200 * t1 * S / 2)
        wd0 = (1 + 14 * t0) * S / 2; wd1 = (1 + 14 * t1) * S / 2
        d.polygon([(x0 - wd0, y0), (x0 + wd0, y0), (x1 + wd1, y1), (x1 - wd1, y1)], fill=(236, 214, 170))
# sun reflection on asphalt
refl = Image.new("L", (w, h), 0)
ImageDraw.Draw(refl).polygon([(vx - 18 * S, HOR + 8 * S), (vx + 18 * S, HOR + 8 * S),
                              (vx + 320 * S, h), (vx - 320 * S, h)], fill=70)
refl = refl.filter(ImageFilter.GaussianBlur(24 * S))
img = Image.composite(Image.new("RGB", (w, h), (255, 150, 70)), img, refl)

# ---- motorbike (from the game's own atlas) ---------------------------
raw = open(ATLAS, "rb").read()
aw, ah = struct.unpack("<HH", raw[8:12])
atlas = Image.frombytes("RGBA", (aw, ah), raw[14:14 + aw * ah * 4])
moto = atlas.crop((0, int(0.500651 * ah), int(0.333008 * aw), int(0.999349 * ah)))
moto = ImageOps.flip(moto)          # stored upside down in the atlas
# knock out the white matte that is connected to the image border, and fill the
# see-through holes the cut-out left in the rider's shirt
import numpy as np, cv2
from scipy import ndimage
arr = np.array(moto)
rgb = arr[..., :3].astype(int)
cand = (arr[..., 3] < 8) | ((rgb.min(axis=2) > 205) & ((rgb.max(axis=2) - rgb.min(axis=2)) < 22))
lab, n = ndimage.label(cand)
edge = set(np.unique(np.concatenate([lab[0], lab[-1], lab[:, 0], lab[:, -1]]))) - {0}
sizes = ndimage.sum(cand, lab, index=np.arange(1, n + 1))
big = {i + 1 for i, z in enumerate(sizes) if z > 3000}
bgmask = np.isin(lab, list(edge | big))
arr[bgmask, 3] = 0
trans = arr[..., 3] < 8
lab2, n2 = ndimage.label(trans)
border2 = set(np.unique(np.concatenate([lab2[0], lab2[-1], lab2[:, 0], lab2[:, -1]]))) - {0}
holes = trans & ~np.isin(lab2, list(border2))
box = np.zeros_like(holes); box[55:200, 185:305] = True       # torso / shirt only
holes &= box
holes = ndimage.binary_dilation(holes, iterations=2) & box
fixed = cv2.inpaint(np.ascontiguousarray(arr[..., :3][..., ::-1]), holes.astype(np.uint8) * 255, 4, cv2.INPAINT_TELEA)[..., ::-1]
arr[holes, :3] = fixed[holes]
arr[holes, 3] = 255
m = Image.fromarray(arr, "RGBA")
moto = m.crop(m.getbbox())
mwid = int(w * 0.36); mht = int(moto.height * mwid / moto.width)
moto = moto.resize((mwid, mht), Image.LANCZOS)
# warm sunset grade
tint = Image.new("RGBA", moto.size, (255, 150, 90, 0)); tint.putalpha(moto.getchannel("A").point(lambda v: int(v * 0.22)))
moto = Image.alpha_composite(moto, tint)
mx = int(w * 0.64) - mwid // 2; my = int(h * 0.915) - mht
# contact shadow
sh = Image.new("L", (w, h), 0)
ImageDraw.Draw(sh).ellipse([mx + mwid * 0.04, my + mht - 26 * S, mx + mwid * 0.98, my + mht + 20 * S], fill=190)
sh = sh.filter(ImageFilter.GaussianBlur(14 * S))
img = Image.composite(Image.new("RGB", (w, h), (4, 3, 8)), img, sh)
# rim light behind bike
rim = Image.new("RGBA", (w, h), (0, 0, 0, 0))
alpha = Image.new("L", (w, h), 0); alpha.paste(moto.getchannel("A"), (mx, my))
glow = alpha.filter(ImageFilter.GaussianBlur(18 * S)).point(lambda v: int(v * 0.55))
img = Image.composite(Image.new("RGB", (w, h), (255, 130, 60)), img, glow)
img = img.convert("RGBA"); img.alpha_composite(moto, (mx, my)); img = img.convert("RGB")

# ---- logo -------------------------------------------------------------
lg = Image.new("RGBA", (w, h), (0, 0, 0, 0))
def stroke_text(layer, xy, text, f, fill, outline=(8, 6, 16), ow=5, shadow=True):
    dr = ImageDraw.Draw(layer)
    if shadow:
        sl = Image.new("RGBA", layer.size, (0, 0, 0, 0))
        ImageDraw.Draw(sl).text((xy[0] + 8 * S, xy[1] + 10 * S), text, font=f, fill=(0, 0, 0, 170),
                                stroke_width=ow * S, stroke_fill=(0, 0, 0, 170))
        layer.alpha_composite(sl.filter(ImageFilter.GaussianBlur(6 * S)))
    dr.text(xy, text, font=f, fill=fill, stroke_width=ow * S, stroke_fill=outline)

fx, fy = 96 * S, 118 * S
f1 = font(ANTON, 118 * S); f2 = font(ANTON, 214 * S)
stroke_text(lg, (fx, fy), "PHNOM PENH", f1, (255, 255, 255, 255), ow=4)
# gradient fill for DRIVE
mask = Image.new("L", (w, h), 0)
ImageDraw.Draw(mask).text((fx - 4 * S, fy + 112 * S), "DRIVE", font=f2, fill=255)
grad = Image.new("RGBA", (w, h))
gp = grad.load()
top = fy + 112 * S + 40 * S; bot = top + 220 * S
gl = ImageDraw.Draw(grad)
for y in range(h):
    t = max(0, min(1, (y - top) / (bot - top)))
    gl.line([(0, y), (w, y)], fill=lerp((255, 214, 90), (255, 70, 60), t) + (255,))
stroke_text(lg, (fx - 4 * S, fy + 112 * S), "DRIVE", f2, (0, 0, 0, 0), ow=6)
lg.alpha_composite(Image.composite(grad, Image.new("RGBA", (w, h), (0, 0, 0, 0)), mask))
dr = ImageDraw.Draw(lg)
# Cambodian-flag accent bar
by = fy + 112 * S + 262 * S
bx = fx
for i, c in enumerate(((3, 46, 156), (224, 0, 37), (224, 0, 37), (3, 46, 156))):
    pass
dr.rectangle([bx, by, bx + 420 * S, by + 10 * S], fill=(3, 46, 156))
dr.rectangle([bx, by + 10 * S, bx + 420 * S, by + 34 * S], fill=(224, 0, 37))
dr.rectangle([bx, by + 34 * S, bx + 420 * S, by + 44 * S], fill=(3, 46, 156))
ft = font(POP_M, 26 * S)
dr.text((bx, by + 62 * S), "O P E N   W O R L D   \u2022   C A M B O D I A", font=ft, fill=(255, 236, 214, 235))
img = img.convert("RGBA"); img.alpha_composite(lg); img = img.convert("RGB")

# ---- vignette + bottom shade for the loading bar ---------------------
vg = Image.new("L", (w, h), 0)
vd = ImageDraw.Draw(vg)
for i in range(60):
    k = i / 60
    vd.rectangle([int(w * 0.5 * (1 - 1.0) ), 0, w, h], outline=None)
vg = Image.radial_gradient("L").resize((w, h)).point(lambda v: min(255, int(v * 1.0)))
vg = vg.filter(ImageFilter.GaussianBlur(8))
img = Image.composite(Image.new("RGB", (w, h), (4, 2, 12)), img, vg.point(lambda v: int(max(0, v - 110) * 1.1)))
sh2 = Image.new("L", (w, h), 0); s2 = ImageDraw.Draw(sh2)
for y in range(int(h * 0.82), h):
    s2.line([(0, y), (w, y)], fill=int(200 * (y - h * 0.82) / (h * 0.18)))
img = Image.composite(Image.new("RGB", (w, h), (4, 2, 12)), img, sh2)

img = img.resize((W, H), Image.LANCZOS)
os.makedirs(os.path.dirname(OUT), exist_ok=True)
img.save(OUT, optimize=True)
print("wrote", OUT, os.path.getsize(OUT), "bytes")
