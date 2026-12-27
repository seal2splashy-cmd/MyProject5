"""generate_farm_textures.py - what the farm's made of -> Assets/Textures/Farm. Clean patterns that tile; the game's material puts the dirt on (M_AH_HospitalPattern)."""
import math, os, random
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont
from scipy.ndimage import gaussian_filter
HERE = os.path.dirname(os.path.abspath(__file__)); OUT = os.path.join(HERE, "..", "Assets", "Textures", "Farm"); os.makedirs(OUT, exist_ok=True)
F = lambda s, k="SemiBold": ImageFont.truetype(os.path.join(HERE, "..", "Assets", "Fonts", "CrimsonText-%s.ttf" % k), s)
rng = np.random.default_rng(12)
def blur(n, s): x = gaussian_filter(rng.standard_normal((n, n)), s, mode="wrap"); return x / x.std()
def fuzz(n, s, a): return (blur(n, s) * a)[..., None]
def save(name, a): Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).save(os.path.join(OUT, name + ".png")); print(name, a.shape)
def base(n, c): return np.zeros((n, n, 3)) + np.array(c, float)
def veins(n, count, seed, w0=5., grow=1.):
    """branching lines that tile: 0..1"""
    r = random.Random(seed); im = Image.new("L", (n, n), 0); D = ImageDraw.Draw(im)
    def go(x, y, a, w, L):
        while L > 0 and w > .6:
            q = (x + math.cos(a) * 9, y + math.sin(a) * 9)
            for i in (-n, 0, n):
                for j in (-n, 0, n): D.line([x + i, y + j, q[0] + i, q[1] + j], fill=int(90 + 165 * min(1, w / w0)), width=max(1, int(w)))
            x, y = q; a += r.gauss(0, .17); L -= 9; w *= .994
            if r.random() < .045: go(x, y, a + r.choice((-1, 1)) * r.uniform(.4, 1.1), w * .66, L * .7)
            x %= n; y %= n
    for _ in range(count): go(r.uniform(0, n), r.uniform(0, n), r.uniform(0, 6.3), w0 * r.uniform(.6, 1.2), n * r.uniform(.5, 1.1) * grow)
    return np.asarray(im, float) / 255

def panel():                        # 1.2 m: white insulated panel, ribbed, a joint each side
    n = 1024; x = np.arange(n) / n; rib = np.where((x * 24 % 1) < .16, -9., 0.) + np.where((x * 24 % 1) > .9, 5., 0.); a = base(n, (190, 192, 184)) + rib[None, :, None]; j = np.minimum(x, 1 - x); a -= (np.clip(1 - j / .012, 0, 1) * 120)[None, :, None] - (np.clip(1 - abs(j - .02) / .006, 0, 1) * 22)[None, :, None]; save("Panel", a + fuzz(n, 1, 1.5) + fuzz(n, 60, 3))
def resin():                        # 2 m: poured floor, chips in it
    n = 1200; a = base(n, (92, 98, 92)); f = blur(n, 1.6); a += np.where(f > 1.7, 40, 0)[..., None] - np.where(f < -1.8, 34, 0)[..., None] + fuzz(n, 3, 3) + fuzz(n, 45, 6); s = blur(n, 1)[:, :]; save("Resin", a + s[..., None] * 3)
def white():                        # 1.2 m: white tiles .15, laid like bricks
    n = 1024; g = 128; y, x = np.mgrid[0:n, 0:n]; x = x + (y // g % 2) * g // 2; v = rng.uniform(-1, 1, (8, 9))[y // g, x % n // g]; e = np.minimum(np.minimum(x % g, g - 1 - x % g), np.minimum(y % g, g - 1 - y % g)); a = base(n, (198, 200, 188)) * (1 + .035 * v)[..., None]; a *= np.clip(.88 + e / 90, .88, 1)[..., None]; a[e < 3] = (104, 98, 84); save("White", a + fuzz(n, 1, 1.5))
def grate():                        # .4 m: steel grating
    n = 512; y, x = np.mgrid[0:n, 0:n] / n; a = base(n, (16, 16, 17)); b = (x * 8 % 1 < .17); c = (y * 2 % 1 < .06); a[b] = (120, 122, 122); a[c] = (134, 136, 134); save("Grate", a + fuzz(n, 1, 4))
def soil():                         # 1 m: not only soil
    n = 1024; h = blur(n, 2) * .5 + blur(n, 6) * .7 + blur(n, 20) * .5; a = base(n, (50, 33, 25)) * (1 + .33 * h)[..., None]; r = random.Random(8); im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)); D = ImageDraw.Draw(im)
    for _ in range(420):
        x, y, L, t = r.uniform(0, n), r.uniform(0, n), r.uniform(5, 34), r.uniform(0, 6.3); c = r.choice([(150, 138, 112), (118, 96, 72), (104, 40, 32), (128, 120, 104)])
        for i in (-n, 0, n):
            for j in (-n, 0, n): D.line([x + i, y + j, x + i + math.cos(t) * L, y + j + math.sin(t) * L], fill=c, width=r.randint(1, 4))
    save("Soil", np.asarray(im.filter(ImageFilter.GaussianBlur(.8)), float) + fuzz(n, 1, 6))
def skin():                         # .5 m: pale, thin, too many veins
    n = 1400; v = gaussian_filter(veins(n, 16, 4, 7), 3.2, mode="wrap"); w = gaussian_filter(veins(n, 34, 5, 3.4), 1.6, mode="wrap"); m = blur(n, 26); p = blur(n, 1.3); k = np.abs(blur(n, 5)); a = base(n, (196, 158, 138))
    a += m[..., None] * np.array((4, -1.5, -1.5)) + blur(n, 9)[..., None] * np.array((2.5, -.5, 0)); a = a * (1 - .55 * v[..., None]) + np.array((96, 84, 118)) * .55 * v[..., None]; a = a * (1 - .5 * w[..., None]) + np.array((158, 52, 58)) * .5 * w[..., None]; a -= (np.clip(p, 1.2, 3) - 1.2)[..., None] * 26; a -= (np.exp(-(k / .09) ** 2) * 9)[..., None]; save("Skin", a + fuzz(n, .8, 3))
def flesh():                        # .4 m: wet, fibres one way
    n = 1024; f = gaussian_filter(rng.standard_normal((n, n)), (26, 1.8), mode="wrap"); f /= f.std(); g = gaussian_filter(rng.standard_normal((n, n)), (60, 9), mode="wrap"); g /= g.std(); a = base(n, (120, 26, 22)) * (1 + .22 * f + .2 * g)[..., None]; fat = np.clip(gaussian_filter(rng.standard_normal((n, n)), (40, 5), mode="wrap") * 130 - 2.6, 0, 1)[..., None]; a = a * (1 - fat) + np.array((206, 170, 122)) * fat; v = gaussian_filter(veins(n, 9, 7, 5), 1.6, mode="wrap")[..., None]; save("Flesh", a * (1 - .6 * v) + np.array((58, 6, 14)) * .6 * v + fuzz(n, 1, 4))
def sheet():                        # 2 x 2.2 m: a skin on a frame with a lamp behind it. Not tiled
    n = 1400; v = gaussian_filter(veins(n, 12, 11, 11, 1.2), 3.2); w = gaussian_filter(veins(n, 40, 12, 4), 1.5); y, x = np.mgrid[0:n, 0:n] / n; e = np.minimum(np.minimum(x, 1 - x), np.minimum(y, 1 - y)); m = blur(n, 60); t = np.clip(.62 + .13 * m + .06 * blur(n, 12), .2, 1) * np.clip(.35 + e * 7, 0, 1)
    a = np.stack([236 * t ** .7, 112 * t ** 1.25, 104 * t ** 1.1], -1); a *= (1 - .72 * v - .42 * w)[..., None]
    r = random.Random(3)
    for _ in range(3): cx, cy, s = r.uniform(.2, .8), r.uniform(.2, .8), r.uniform(.012, .026); d = np.hypot((x - cx) * 1.4, y - cy) / s; a *= (1 - .85 * np.exp(-d ** 2))[..., None]              # a mole. It was somebody's
    nx, ny = .5, .30; d = np.hypot(x - nx, y - ny); a *= (1 - .55 * np.exp(-(d / .016) ** 2))[..., None]; save("Sheet", a + fuzz(n, 1, 3))
def hazard():                       # .4 m
    n = 512; y, x = np.mgrid[0:n, 0:n] / n; k = ((x + y) * 2 % 1 < .5)[..., None]; save("Hazard", np.where(k, np.array((196, 152, 34.)), np.array((26, 24, 22.))) + fuzz(n, 1, 4))
def burlap():                       # .3 m
    n = 768; y, x = np.mgrid[0:n, 0:n] / n; w = np.sin(x * 2 * math.pi * 40) * np.sign(np.sin(y * math.pi * 40 + .01)) * .5 + np.sin(y * 2 * math.pi * 40) * .5; save("Burlap", base(n, (140, 112, 74)) * (1 + .22 * w)[..., None] + fuzz(n, 2, 9) + fuzz(n, 20, 5))
def muslin():                       # .4 m: what they wrap it in, and it's come through
    n = 1024; y, x = np.mgrid[0:n, 0:n] / n; w = np.sin(x * 2 * math.pi * 90) * .5 + np.sin(y * 2 * math.pi * 90) * .5; s = np.clip(blur(n, 40) * .8 + blur(n, 12) * .3 - .5, 0, 1)[..., None]; a = base(n, (190, 180, 154)) * (1 + .06 * w)[..., None]; save("Muslin", a * (1 - s * .8) + np.array((104, 26, 20)) * s * .8 + fuzz(n, 1, 4))
SIGNS = [("HALL A", "HANDS"), ("HALL B", "HEARTS"), ("HALL C", "SKIN"), ("HALL D", "EARS. SPEAK SOFTLY"), ("THE ORCHARD", "DO NOT PICK"), ("CUTTING ROOM", "HANDS IN"), ("PENS", "KEEP THEM CALM"), ("GOODS OUT", "ALL FOUR BREAKERS OFF"),
         ("LIGHT IS GROWTH", "LAMPS OFF BEFORE YOU ENTER"), ("NO TORCHES", "THEY LIKE IT"), ("NITROGEN", "IT WILL HURT"), ("GAS", "ONE SPARK"), ("BREAKER A", "HALL A"), ("BREAKER B", "HALL B"), ("BREAKER C", "HALL C"), ("BREAKER D", "HALL D")]
def signs():                        # an atlas, 2 x 8 plates, each 4:1
    W, H = 2048, 2048; im = Image.new("RGB", (W, H)); D = ImageDraw.Draw(im); w, h = W // 2, H // 8
    for k, (a, b) in enumerate(SIGNS):
        x, y = (k % 2) * w, (k // 2) * h; warn = k in (8, 9, 10, 11); bg, fg = ((188, 146, 30), (22, 18, 14)) if warn else ((206, 204, 190), (60, 26, 92)) if k < 8 else ((34, 32, 34), (222, 214, 196)); D.rectangle([x, y, x + w, y + h], fill=bg); D.rectangle([x + 10, y + 10, x + w - 10, y + h - 10], outline=fg, width=6)
        s = 122
        while D.textlength(a, font=F(s, "Bold")) > w - 90: s -= 4
        D.text((x + w / 2, y + h * .40), a, font=F(s, "Bold"), fill=fg, anchor="mm"); D.text((x + w / 2, y + h * .78), b, font=F(50), fill=fg, anchor="mm")
    save("Signs", np.asarray(im.filter(ImageFilter.GaussianBlur(.7)), float) + rng.standard_normal((H, W, 1)) * 3)
def chart():                        # what the manager looks at: how fast it's all growing
    n = 1024; im = Image.new("RGB", (n, 640), (8, 10, 14)); D = ImageDraw.Draw(im); r = random.Random(2)
    for i in range(1, 8): D.line([60, i * 72, 980, i * 72], fill=(30, 34, 46), width=2)
    for k, c in enumerate(((190, 110, 250), (240, 90, 100), (240, 190, 130), (120, 220, 200))): P = [(60 + 920 * i / 40, 560 - (30 + 440 * (i / 40) ** (1.5 + k * .5) + r.uniform(-12, 12))) for i in range(41)]; D.line(P, fill=c, width=5); D.text((78, 26 + k * 40), "HALL " + "ABCD"[k], font=F(34), fill=c)
    D.text((970, 600), "YIELD", font=F(40), fill=(220, 220, 220), anchor="rm"); a = np.asarray(im, float); a *= (.86 + .14 * np.sin(np.arange(640) * math.pi / 2))[:, None, None]; save("Chart", a)
if __name__ == "__main__":
    for f in (panel, resin, white, grate, soil, skin, flesh, sheet, hazard, burlap, muslin, signs, chart): f()
