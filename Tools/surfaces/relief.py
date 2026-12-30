"""relief.py - what you'd feel if you ran a hand over the floors' own patterns (Assets/Textures/<floor>/*.png).
    python relief.py <Assets/Textures/Surfaces> [name ...]
One picture each, T_R_<name>: red, green = relief (green down), blue = how rough (half = what the look says), alpha = how open it is (0 = the bottom of a crack: dirt goes there, light doesn't).
Same size on the wall as the pattern it goes with."""
import os, sys
import numpy as np
from PIL import Image
from scipy.ndimage import zoom
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from bake_surfaces import G, S, mix, grid, noise, cells, relief, shade
TEX = os.path.join(HERE, "..", "..", "Assets", "Textures")

def picture(where, n):
    a = np.asarray(Image.open(os.path.join(TEX, where + ".png")).convert("RGB").resize((n, n), Image.LANCZOS), np.float32) / 255.; return a, a @ np.float32([.30, .59, .11])
def near(x): f = x - np.floor(x); return np.minimum(f, 1 - f)                       # to the nearest whole one
def joints(n, m, across, down, half, slope, shift=.5, warp=0., seed=3):
    """so many bricks across and rows down, m metres in all: 1 on the face, 0 in the joint; and which one"""
    u, v = grid(n)
    if warp: u, v = u + noise(n, 4, 50, 1.7, seed) * warp / m, v + noise(n, 4, 50, 1.7, seed + 1) * warp / m
    y = v * down; row = np.floor(y); x = u * across + shift * (row % 2); e = np.minimum(near(x) * m / across, near(y) * m / down); i = (np.floor(x) % across + across * (row % down)).astype(int); return S(half, half + slope, e), i, x - np.floor(x), y - row, e
def each(i, seed, k=1.): r = np.random.default_rng(seed).random(int(i.max()) + 1) - .5; return (r[i] * 2 * k).astype(np.float32)

R = {}
def one(where, metres, n=1024):
    def f(g): R[where.split("/")[1]] = (where, metres, n, g); return g
    return f
# ---- every one gives back: how high (m), how rough
def glazed(n, m, across, down, half, slope, shift, seed, deep=.0016):
    f, i, x, y, e = joints(n, m, across, down, half, slope, shift, .0003, seed); w = each(i, seed) * (x - .5) + each(i, seed + 1) * (y - .5); wave = noise(n, 3, 24, 1.6, seed + 2); chip = S(1.9, 2.5, noise(n, 20, 260, 1.3, seed + 3)) * S(half + slope * 3.5, half, e)
    h = f * deep + f * (w * .0009 + each(i, seed + 4) * .0004 + wave * .00005) - chip * deep * .8 + (1 - f) * noise(n, 60, 500, .8, seed + 5) * .00012; gone = each(i, seed + 6) > .955; h = np.where(gone, noise(n, 10, 200, 1.4, seed + 7) * .0005 - .0032, h); return h, np.where(gone, .95, .42 + .5 * (1 - f) + .35 * chip + .03 * wave)
@one("Quarters/PoolTile", 1.6, 2048)
def _(n, m, a, l): return glazed(n, m, 16, 16, .0016, .0022, 0., 5)
@one("Quarters/PoolFloor", 1.0, 2048)
def _(n, m, a, l): return glazed(n, m, 10, 10, .0016, .0024, 0., 15, .0012)
@one("Quarters/KitchenTile", 1.2, 2048)
def _(n, m, a, l): return glazed(n, m, 12, 12, .0014, .0020, 0., 25)
@one("Farm/White", 1.2, 2048)
def _(n, m, a, l): return glazed(n, m, 8, 8, .0018, .0025, .5, 35)
@one("Archive/Tile", .9, 2048)
def _(n, m, a, l): return glazed(n, m, 4, 12, .0020, .0055, .5, 45, .0030)
@one("Quarters/Brick", 1.2, 2048)
def _(n, m, a, l):
    f, i, x, y, e = joints(n, m, 6, 16, .0046, .0028, .5, .0006, 55); fire = noise(n, 20, 700, 1.2, 57); w = each(i, 58) * (x - .5) + each(i, 59) * (y - .5); return f * .0042 + f * (w * .0022 + each(i, 60) * .0012) + fire * .00022 * (1.3 - .5 * f), .5 + .04 * fire + .12 * (1 - f)
@one("Quarters/Paving", 2.0, 2048)
def _(n, m, a, l):
    f, i, x, y, e = joints(n, m, 16, 16, .0060, .0100, .5, .002, 65); w = noise(n, 6, 60, 1.5, 66); fine = noise(n, 60, 900, 1., 67); return f * .0060 * (1 + .25 * each(i, 68)) + S(.006, .045, e) * .0035 + w * .0006 + fine * .00018, .52 + .04 * fine - .10 * S(.5, 1.8, w)
@one("Quarters/Ceiling", 1.2)
def _(n, m, a, l):
    f, i, x, y, e = joints(n, m, 2, 2, .012, .003, 0.); hole = G((l < G(l, 6) - .05).astype(np.float32), .8); return f * -.0030 + each(i, 70) * .0008 * f + f * ((x - .5) ** 2 + (y - .5) ** 2) * -.004 - hole * .0014 + noise(n, 40, 500, .8, 71) * .00012, np.full_like(l, .55)
@one("Quarters/Wood", 1.2, 2048)
def _(n, m, a, l):
    u, _ = grid(n); e = near(u * 8) * .15; b = np.floor(u * 8).astype(int) % 8; g = l - G(l, 14); return S(.0006, .0022, e) * .0016 + each(b, 72) * .0005 + g * .0011 + noise(n, 2, 14, 1.6, 73, 1.6, .5) * .00010, .5 - 1.0 * g + .35 * (1 - S(.0005, .003, e))
@one("Quarters/Lino", 1.2, 2048)
def _(n, m, a, l):
    f, i, x, y, e = joints(n, m, 4, 4, .0003, .0010, 0.); curl = S(.075, .0, np.hypot(np.minimum(x, 1 - x), np.minimum(y, 1 - y)) * .3) * (each(i, 74) > .3); return f * .0008 + curl * .0016 + noise(n, 3, 40, 1.6, 75) * .00016, .50 + .10 * S(.2, 2.2, noise(n, 3, 200, 1.4, 76)) + .4 * (1 - f)
@one("Quarters/Paper_A", .8, 2048)
def _(n, m, a, l): emb = G(np.abs(l - G(l, 26)), 1.0); return emb * .0010 + noise(n, 60, 500, 1., 77) * .000035 + noise(n, 2, 12, 1.7, 78, 1.8, .5) * .00030, .5 - .5 * emb
@one("Quarters/Paper_B", .6, 2048)
def _(n, m, a, l): emb = G(l - G(l, 40), 1.0); return emb * .0008 + noise(n, 60, 500, 1., 79) * .000035 + noise(n, 2, 12, 1.7, 80, 1.8, .5) * .00026, .5 - .3 * emb
@one("Quarters/Carpet", 1.6, 2048)
def _(n, m, a, l):
    u, v = grid(n); k = 320; t = (np.sin(np.pi * u * k) ** 2) * (np.sin(np.pi * v * k) ** 2); r = noise(n, 200, 1000, .4, 81); trod = noise(n, 1, 6, 1.6, 82); return t * (.0016 + .0005 * r) + trod * .0007, .52 - .05 * S(.4, 2., trod)
@one("Quarters/Velvet", 1.0, 512)
def _(n, m, a, l): u, _ = grid(n); return np.sin(u * 2 * np.pi * 6) * .012 + noise(n, 2, 20, 1.6, 83, 2.2, .4) * .0016, np.full_like(l, .52)
def blades(n, m, l, k, seed): t = l - G(l, 5); return t * k + noise(n, 3, 30, 1.6, seed) * .002, .5 - .5 * t
@one("Quarters/Turf", .8)
def _(n, m, a, l): return blades(n, m, l, .010, 84)
@one("Lockdown/Lawn", 1.0)
def _(n, m, a, l): return blades(n, m, l, .012, 85)
@one("Archive/Verge", 1.5)
def _(n, m, a, l): return blades(n, m, l, .030, 86)
@one("Archive/Litter", 1.5)
def _(n, m, a, l): return blades(n, m, l, .022, 87)
@one("Archive/Bark", 1.0)
def _(n, m, a, l): f = G(l, 1.2); return S(.05, .32, f) * .012 + (l - G(l, 5)) * .010, .55 - .3 * (l - G(l, 8))
@one("Archive/Road", 3.0)
def _(n, m, a, l): t = l - G(l, 4); return t * .016 + noise(n, 2, 20, 1.6, 88) * .0030, .52 - .6 * t
@one("Farm/Soil", 1.0)
def _(n, m, a, l): t = l - G(l, 6); return t * .020 + noise(n, 4, 60, 1.5, 89) * .0034 + noise(n, 60, 700, 1., 90) * .0005, .5 - .5 * t
@one("Lockdown/Slab", 4.0, 2048)
def _(n, m, a, l):
    u, v = grid(n); w = [noise(n, 20, 300, 1.4, s) * .0009 for s in (91, 92)]; e = np.minimum(near(u * 2 + w[0]), near(v * 2 + w[1])) * 2.; j = S(.0050, .0075, e + noise(n, 40, 500, 1.2, 93) * .0011); ck = S(.06, .20, G(l, 14) - l) * S(.03, .06, e); chip = S(1.7, 2.4, noise(n, 30, 300, 1.3, 94)) * S(.045, .008, e)
    h = j * .0055 - ck * .0040 - chip * .0035 + noise(n, 1, 8, 1.6, 95) * .0016 + noise(n, 30, 900, 1.2, 96) * .00016; return h, .50 + .06 * noise(n, 4, 90, 1.4, 97) + .35 * (1 - j) + .25 * ck
@one("Lockdown/Slat", .6)
def _(n, m, a, l): _, v = grid(n); t = v * 6 % 1; h = np.sin(np.pi * np.clip(t * 1.10, 0, 1)) ** .6 * .011; h = np.where(t > .93, -.003, h); h = np.where((t > .86) & (t <= .93), .006, h); return G(h.astype(np.float32), 1.6) + noise(n, 3, 40, 1.6, 101, .4, 2.) * .00016, .5 + .10 * S(.3, 2., noise(n, 4, 200, 1.4, 102))
@one("Lockdown/Foam", .5)
def _(n, m, a, l): u, v = grid(n); k = 5; x, y = u * k % 1 * 2 - 1, v * k % 1 * 2 - 1; t = np.where((np.floor(u * k) + np.floor(v * k)) % 2 == 0, x, y); h = (1 - np.abs(((t * 1.5 + 1.5) % 1) * 2 - 1)); return G(h.astype(np.float32), 2.) * .026 + noise(n, 120, 500, .4, 103) * .0004, np.full_like(l, .55)
@one("Archive/Shutter", 2.4, 2048)
def _(n, m, a, l):
    _, v = grid(n); y = v * 12; e = near(y) * .2; b = np.floor(y).astype(int) % 12; gr = l - G(l, (18, 60)); hole = S(.12, .06, G(l, 1.)); return each(b, 104) * .0014 + S(.0, .0022, e) * .0016 + gr * .0045 - hole * .0100 - S(1.2, .5, cells(n, 9000, 105)[0] * m / .0025) * .0010 + noise(n, 60, 900, 1., 106) * .00010, .50 + .05 * noise(n, 5, 200, 1.3, 107)
@one("Archive/Terrazzo", 1.2, 2048)
def _(n, m, a, l): u, v = grid(n); e = np.minimum(near(u), near(v)) * m; return S(.0036, .0050, e) * .0004 + (l - G(l, 6)) * .00016 + noise(n, 2, 20, 1.6, 108) * .00010, .46 + .16 * S(.2, 2.2, noise(n, 3, 160, 1.4, 109)) + .2 * (1 - S(.0036, .005, e))
@one("Archive/Tread", .3)
def _(n, m, a, l): return S(.30, .46, G(l, 1.8)) * .0018 + noise(n, 3, 60, 1.5, 110) * .00006, .5 - .16 * S(.34, .46, G(l, 1.5)) + .03 * noise(n, 20, 400, 1.1, 111)
@one("Farm/Grate", .4, 512)
def _(n, m, a, l): return S(.12, .40, G(l, .8)) * .006, .5 + .04 * noise(n, 10, 200, 1.2, 112)
@one("Farm/Panel", 1.2)
def _(n, m, a, l): u, _ = grid(n); x = u * 24 % 1; h = np.where(x < .16, -.0016, 0.) + np.where(x > .90, .0006, 0.); j = near(u) * m; return G(h.astype(np.float32), 1.4) - S(.016, .008, j) * .010 + noise(n, 2, 14, 1.6, 113) * .00030, .48 + .10 * S(.3, 2.2, noise(n, 3, 200, 1.4, 114))
@one("Farm/Resin", 2.0)
def _(n, m, a, l): return noise(n, 4, 30, 1.6, 115) * .00020 + noise(n, 50, 400, 1., 116) * .00003 + S(1.9, 2.4, noise(n, 12, 200, 1.4, 117)) * -.0014, .42 + .24 * S(.2, 2., noise(n, 2, 160, 1.4, 118))
@one("Farm/Skin", .5)
def _(n, m, a, l):
    w = [noise(n, 8, 90, 1.4, s) * .005 for s in (119, 120)]; d1, d2, _, _ = cells(n, 9000, 121, w); vein = G(l, 9) - l; return S(0., .006, d2 - d1) * .00016 + S(.0, .10, vein) * .0012 + noise(n, 2, 24, 1.6, 122) * .0007, .5 - .10 * S(.5, 2., noise(n, 3, 60, 1.4, 123))
@one("Farm/Flesh", .4)
def _(n, m, a, l): t = l - G(l, 10); return t * .0060 + noise(n, 3, 40, 1.5, 124, 2., .5) * .0014, .5 + .3 * t
@one("Farm/Muslin", .4)
def _(n, m, a, l): u, v = grid(n); k = 200; return (np.sin(np.pi * u * k) ** 2 + np.sin(np.pi * v * k) ** 2) * .00022 + noise(n, 2, 30, 1.7, 125) * .0022, np.full_like(l, .52)
@one("Farm/Burlap", .3)
def _(n, m, a, l): u, v = grid(n); k = 60; w = [noise(n, 3, 60, 1.5, s) * .002 for s in (126, 127)]; x, y = (u + w[0]) * k, (v + w[1]) * k; o = (np.floor(x) + np.floor(y)) % 2; return np.maximum(np.sin(np.pi * x) ** 2 * (.5 + .5 * o), np.sin(np.pi * y) ** 2 * (1 - .5 * o)) * .0012 + noise(n, 60, 500, .9, 128) * .00012, np.full_like(l, .52)
@one("Farm/Hazard", .4, 512)
def _(n, m, a, l): return noise(n, 12, 200, 1.1, 129, 3., .5) * .00006 + S(.2, .6, G(l, 1.)) * .00018, .5 + .06 * noise(n, 6, 200, 1.3, 130)

if __name__ == "__main__":
    out = sys.argv[1]; os.makedirs(out, exist_ok=True)
    for k in sys.argv[2:] or R:
        where, m, n, g = R[k]; a, l = picture(where, n); h, r = g(n, m, a, l); h = np.asarray(h, np.float32); N = relief(h, m); o = shade(h, m, .02); lo, hi = np.percentile(h, (1, 99)); o = np.clip(o * (.55 + .45 * np.clip((h - lo) / max(1e-9, hi - lo), 0, 1)), 0, 1)
        p = np.stack([N[..., 0] * .5 + .5, N[..., 1] * .5 + .5, np.clip(np.broadcast_to(r, h.shape), 0, 1), o], -1); Image.fromarray(np.clip(np.round(p * 255), 0, 255).astype(np.uint8), "RGBA").save(os.path.join(out, "T_R_%s.png" % k), optimize=True); print("%-12s %4d px %.2f m  relief %5.1f mm" % (k, n, m, 1000 * (hi - lo)), flush=True)
