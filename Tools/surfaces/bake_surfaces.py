"""bake_surfaces.py - what things are made of, up close. Plain Python (numpy, scipy, Pillow), nothing downloaded: everything here is drawn by this file.
    python bake_surfaces.py <Assets/Textures/Surfaces> [name ...]
Every set tiles, and is two pictures: _C its colour (sRGB), and _R: red, green = relief (green down, the way Unreal likes it), blue = how rough (half = what the look says), alpha = how open it is
(0 = the bottom of a crack: dirt goes there, light doesn't). T_S_Chip is for all of them: where paint comes off first (red, evenly spread, so 0.1 = a tenth of it's gone), which way that edge faces (green, blue), scratches (alpha)."""
import os, sys
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter as gf, map_coordinates
from scipy.spatial import cKDTree

G = lambda a, s: gf(a, s, mode="wrap")
S = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))
mix = lambda a, b, t: a * (1 - t) + b * t

def grid(n): v, u = np.meshgrid((np.arange(n) + .5) / n, (np.arange(n) + .5) / n, indexing="ij"); return u, v

def noise(n, lo, hi, beta=1.8, seed=0, ax=1., ay=1.):
    """tiles. Waves from lo to hi to the tile, the slow ones louder; ax, ay: stretched (2 = twice as busy that way). Mean 0, spread 1"""
    r = np.random.default_rng(seed); f = np.fft.fft2(r.standard_normal((n, n))); k = np.fft.fftfreq(n) * n; ky, kx = np.meshgrid(k, k, indexing="ij"); q = np.hypot(kx / ax, ky / ay); q[0, 0] = 1e9
    a = q ** (-beta) * np.clip((q - lo * .7) / (lo * .3 + 1e-9), 0, 1) * np.exp(-(q / hi) ** 4); g = np.fft.ifft2(f * a).real; return (g / g.std()).astype(np.float32)

def flat01(a):
    """same picture, every value as likely as any other"""
    o = np.argsort(a, axis=None, kind="stable"); b = np.empty(a.size, np.float32); b[o] = (np.arange(a.size) + .5) / a.size; return b.reshape(a.shape)

def cells(n, count, seed=0, warp=None, jitter=1., ax=1.):
    """nearest and next nearest of so many points (tiles): distances in tiles, and which"""
    r = np.random.default_rng(seed); m = int(round(np.sqrt(count))); gy, gx = np.meshgrid(np.arange(m), np.arange(m), indexing="ij"); p = np.stack([(gx + .5 + (r.random((m, m)) - .5) * jitter) / m, (gy + .5 + (r.random((m, m)) - .5) * jitter) / m], -1).reshape(-1, 2) % 1.
    u, v = grid(n)
    if warp is not None: u, v = u + warp[0], v + warp[1]
    q = np.stack([u % 1., v % 1.], -1).reshape(-1, 2); q = np.where(q >= 1., 0., q); d, i = cKDTree(p, boxsize=1.).query(q, k=2, workers=-1); val = r.random(len(p)); return d[:, 0].reshape(n, n).astype(np.float32), d[:, 1].reshape(n, n).astype(np.float32), i[:, 0].reshape(n, n), val[i[:, 0]].reshape(n, n).astype(np.float32)

def relief(h, metres, k=1.):
    """height (m) over a tile that's so many metres -> normals"""
    n = h.shape[0]; px = metres / n; dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / (2 * px) * k; dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) / (2 * px) * k; z = 1 / np.sqrt(dx * dx + dy * dy + 1); return np.stack([-dx * z, -dy * z, z], -1)

def shade(h, metres, r=.03):
    """how far down it is against what's round it"""
    n = h.shape[0]; o = np.ones_like(h)
    for s in (r / 4, r / 2, r): o -= np.clip((G(h, s / metres * n) - h) / s * 1.1, 0, .5)
    return np.clip(o, .25, 1)

def low(h, metres, much=.4):
    """what's in a hollow, against what's within a hand's breadth and in real millimetres: a wall that's a shade out of true hasn't got shadows on it"""
    d = h - G(h, .045 / metres * h.shape[0]); return 1. - much * np.clip(-d / max(.0012, -np.percentile(d, 1)), 0, 1)

def srgb(c): c = np.clip(c, 0, 1); return np.where(c <= .0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - .055)
def put(out, name, a, mode): a = np.clip(np.round(a * 255), 0, 255).astype(np.uint8); Image.fromarray(a, mode).save(os.path.join(out, "T_S_%s.png" % name), optimize=True)
def save(out, name, colour, h, rough, metres, k=1., ao=None):
    """rough: .5 = as the look says"""
    N = relief(h, metres, k); lo, hi = np.percentile(h, (1, 99)); o = (shade(h, metres) if ao is None else ao) * low(h, metres); o = np.clip(o / np.percentile(o, 90), 0, 1)
    put(out, name + "_C", srgb(colour), "RGB"); put(out, name + "_R", np.stack([N[..., 0] * .5 + .5, N[..., 1] * .5 + .5, np.clip(rough, 0, 1), o], -1), "RGBA")
    m = colour.reshape(-1, 3).mean(0); print("%-10s %4d px %.2f m  mean colour %.3f %.3f %.3f  relief %.1f mm" % (name, h.shape[0], metres, *m, 1000 * (hi - lo)), flush=True)
rgb = lambda *c: np.array(c, np.float32)

SETS = {}
def one(f): SETS[f.__name__] = f; return f

@one
def Chip(out):
    """2 m. Plates let go together, along the cracks"""
    n = 2048; w = [noise(n, 6, 60, 1.6, s) * .0045 for s in (1, 2)]; big = noise(n, 2, 14, 1.5, 3); mid = noise(n, 9, 90, 1.5, 4); fine = noise(n, 60, 700, 1.2, 5)
    d1, d2, _, a = cells(n, 5200, 6, w); e1, e2, _, b = cells(n, 900, 7, w); _, _, _, c = cells(n, 42000, 8, [k * .5 for k in w])
    f = .46 * mid + .52 * big + .78 * (a - .5) * 2 + .70 * (b - .5) * 2 + .28 * (c - .5) * 2 + .10 * fine; f = f + .55 * (S(.0016, .0, d2 - d1) + S(.0022, .0, e2 - e1)) * .25; f = flat01(-f)      # small = first to go
    s = G(f, 1.3); gx = np.roll(s, -1, 1) - np.roll(s, 1, 1); gy = np.roll(s, -1, 0) - np.roll(s, 1, 0); m = np.sqrt(gx * gx + gy * gy) + 1e-6; k = np.clip(m / .035, 0, 1); gx, gy = gx / m * k, gy / m * k
    # scratches: short, all ways, deeper at one end
    r = np.random.default_rng(9); sc = np.zeros((n, n), np.float32)
    for _ in range(2600):
        L = int(r.exponential(70)) + 8; t = r.random() * np.pi * 2 if r.random() < .5 else r.normal(0, .25); x0, y0 = r.random(2) * n; q = np.arange(L); bend = r.normal(0, .004); xs = x0 + np.cos(t + bend * q) * q; ys = y0 + np.sin(t + bend * q) * q; sc[ys.astype(int) % n, xs.astype(int) % n] += r.random() * np.linspace(1, .2, L)
    sc = np.clip(G(sc, .7) * 2.2, 0, 1); put(out, "Chip", np.stack([f, gx * .5 + .5, gy * .5 + .5, sc], -1), "RGBA"); print("Chip")

@one
def Block(out):
    """2.4 m: breeze blocks 400 x 200, painted over three or four times. Colour's what's under the paint"""
    n, M = 2048, 2.4; u, v = grid(n); wob = [noise(n, 5, 60, 1.8, s) * .00042 for s in (11, 12)]; x, y = (u + wob[0]) * 6, (v + wob[1]) * 12; row = np.floor(y); x = x + .5 * (row % 2); i, j = np.floor(x) % 6, row % 12; r = np.random.default_rng(13); idx = (j * 6 + i).astype(int); fx, fy = x - np.floor(x), y - row
    ex, ey = np.minimum(fx, 1 - fx) * .4, np.minimum(fy, 1 - fy) * .2; rag = noise(n, 60, 500, 1.3, 14); e = -np.log(np.exp(-ex / .004) + np.exp(-ey / .004)) * .004 + rag * .0007                 # to the middle of the joint, m
    high, tone = (r.random(72) - .5)[idx], (r.random(72) - .5)[idx]; tx, ty = (r.random(72) - .5)[idx], (r.random(72) - .5)[idx]
    face = S(.0040, .0072, e); arris = S(.0040, .013, e)
    pit1, pit2, _, pv = cells(n, 90000, 15); pores = S(.0019, .0006, pit1) * (pv > .52); open_ = noise(n, 40, 420, 1.0, 16); stone = noise(n, 90, 900, .6, 17)
    raw = face * (.0027 + high * .0026 + tx * (fx - .5) * .0026 + ty * (fy - .5) * .0016) + arris * .0007 + (open_ * .00022 + stone * .00012 - pores * .0011) * (.35 + .65 * face)
    # paint fills it in, and runs a bit, and somebody used a roller
    lap = noise(n, 90, 420, .9, 18); h = G(raw, 1.05) * .85 + G(raw, 3.) * .15 + lap * .000026 + noise(n, 5, 30, 1.6, 19) * .00022; run = noise(n, 26, 60, 1.2, 20, 3., .25); h = h + S(1.3, 2.6, run) * .00042 * face
    c = mix(rgb(.155, .147, .130), rgb(.300, .285, .250), S(-1.4, 1.5, stone * .6 + open_ * .7 + tone * 2)[..., None]); c = mix(c, c * .52, (1 - face)[..., None] * .8); c = mix(c, rgb(.045, .042, .037), (pores * .8)[..., None])
    rough = .50 + .10 * S(.5, -1.2, lap) + .05 * rag * .5 + .16 * (1 - face); o = shade(raw * .5 + h * .5, M, .02); save(out, "Block", c, h, rough, M, 1.15, o)

@one
def Glaze(out):
    """0.8 m: anything fired or sprayed. Not quite flat, and it's crazed"""
    n, M = 1024, .8; w = [noise(n, 6, 40, 1.4, s) * .004 for s in (21, 22)]; d1, d2, _, a = cells(n, 2600, 23, w); e1, e2, _, b = cells(n, 380, 24, w); fine = noise(n, 60, 500, 1.1, 25); wave = noise(n, 2, 9, 1.6, 26); peel = noise(n, 45, 110, .8, 27)
    cr = np.maximum(S(.0011, .0, d2 - d1) * (S(-.4, 1.2, noise(n, 2, 8, 1.5, 28))), S(.0014, .0, e2 - e1) * .8); h = wave * .00012 + peel * .0000060 - cr * .00004; dust = S(.2, 2.2, noise(n, 3, 200, 1.6, 29) + fine * .4)
    c = mix(rgb(1., 1., 1.), rgb(.62, .54, .42), (cr * .75)[..., None]) * (1 - .10 * S(-.5, 2., noise(n, 2, 30, 1.6, 30)))[..., None]; c = c / c.reshape(-1, 3).mean(0) * .8; save(out, "Glaze", c, h, .46 + .22 * dust + .25 * cr + .03 * fine, M, 1.)

@one
def Paint(out):
    """1 m: painted metal, wood, whatever it was by now. Brush marks, drips, knocks"""
    n, M = 1024, 1.; brush = noise(n, 12, 300, 1.1, 31, 5., .35); peel = noise(n, 50, 160, .9, 32); knock1, _, _, kv = cells(n, 700, 33); knock = S(.006, .0, knock1) * (kv > .8); lump = noise(n, 3, 16, 1.6, 34); fine = noise(n, 80, 500, 1., 35)
    h = brush * .000022 + peel * .000018 + lump * .00016 - knock * .0004; c = np.ones((n, n, 3), np.float32) * .8 * (1 + .035 * brush + .05 * S(-1, 2, lump) - .02)[..., None]; save(out, "Paint", c, h, .50 + .035 * brush + .10 * S(.3, 2.4, noise(n, 3, 120, 1.5, 36)) + .02 * fine, M, 1.)

@one
def Rust(out):
    """1 m: it's had water on it for years"""
    n, M = 1024, 1.; a = noise(n, 3, 200, 1.35, 41); b = noise(n, 20, 480, 1.1, 42); d1, d2, _, v = cells(n, 5200, 43, [noise(n, 10, 90, 1.5, s) * .004 for s in (44, 45)]); scale = S(.0, .008, d2 - d1) * (.35 + .65 * v); pit = S(.0045, .001, d1) * (v > .7)
    t = S(-1.5, 1.7, a * .7 + b * .55); c = mix(rgb(.040, .017, .010), rgb(.165, .062, .022), t[..., None]); c = mix(c, rgb(.300, .135, .045), (S(.9, 2., b * .8 + a * .5) * .8)[..., None]); c = mix(c, rgb(.022, .013, .010), (pit * .8)[..., None])
    save(out, "Rust", c, scale * .00055 + a * .00028 + b * .00013 - pit * .0008, .58 + .06 * b, M, 1.)

@one
def Concrete(out):
    """1.5 m: poured, or trowelled"""
    n, M = 1024, 1.5; big = noise(n, 1, 6, 1.4, 51); mid = noise(n, 5, 80, 1.5, 52); fine = noise(n, 60, 900, 1., 53); p1, _, _, pv = cells(n, 6500, 54); hole = np.where(pv > .80, .0008 + .0022 * (pv - .8) / .2, 0); pores = S(1.05, .55, p1 / np.maximum(hole * 2, 1e-6)) * (hole > 0)
    w = [noise(n, 3, 50, 1.6, s) * .012 for s in (55, 56)]; e1, e2, _, _ = cells(n, 9, 57, w); crack = S(.0011, .0002, e2 - e1) * S(.3, 1.1, noise(n, 1, 6, 1.4, 58)); sand = noise(n, 200, 1000, .4, 59)
    t = S(-1.8, 1.9, big * .8 + mid * .55 + fine * .22); c = mix(rgb(.135, .128, .114), rgb(.305, .292, .262), t[..., None]); c = mix(c, rgb(.050, .046, .040), np.clip(pores * .8 + crack * .9, 0, 1)[..., None])
    save(out, "Concrete", c, mid * .00035 + big * .0007 + fine * .00010 + sand * .000035 - pores * .0016 - crack * .0016, .50 + .05 * mid + .05 * fine + .2 * crack, M, 1.1)

@one
def Cloth(out):
    """0.24 m: over, under. And it's been washed a lot"""
    n, M = 1024, .24; u, v = grid(n); w = [noise(n, 3, 60, 1.5, s) * .0016 for s in (61, 62)]; K = 128; x, y = (u + w[0]) * K, (v + w[1]) * K; a, b = np.sin(np.pi * x) ** 2, np.sin(np.pi * y) ** 2; over = ((np.floor(x) + np.floor(y)) % 2) * 1.; r = np.random.default_rng(63)
    tx, ty = (r.random(K))[(np.floor(x) % K).astype(int)], (r.random(K))[(np.floor(y) % K).astype(int)]; warp, weft = a * (.55 + .45 * over) * (.75 + .5 * tx), b * (.55 + .45 * (1 - over)) * (.75 + .5 * ty); h = np.maximum(warp, weft); fuzz = noise(n, 60, 500, .9, 64); crease = noise(n, 2, 24, 1.7, 65)
    c = np.ones((n, n, 3), np.float32) * (.52 + .42 * h * (.8 + .25 * np.where(warp > weft, tx, ty)) + .035 * fuzz)[..., None]; save(out, "Cloth", c * .85, h * .00042 + fuzz * .00004 + crease * .00025, .55 - .06 * h, M, .9)

@one
def Wood(out):
    """1 m, the grain up and down it"""
    n, M = 1024, 1.; ring = noise(n, 5, 40, 1.2, 71, 5., .22); fibre = noise(n, 40, 500, .9, 72, 7., .16); pore = S(1.5, 2.6, noise(n, 90, 500, .5, 73, 4., .10)); wave = noise(n, 1, 6, 1.6, 74, 1.6, .6); g = np.sin(ring * 1.6 + wave * 2.4 + grid(n)[0] * np.pi * 2 * 9)
    t = np.clip(.5 + .30 * g + .13 * fibre, 0, 1); c = mix(rgb(.72, .62, .50), rgb(1.05, 1.02, .98), t[..., None]) * .8; c = mix(c, rgb(.20, .14, .09), (pore * .75)[..., None]); save(out, "Wood", c, g * .00005 + fibre * .00005 - pore * .00030, .50 + .05 * g + .14 * pore, M, 1.)

@one
def Hide(out):
    """0.3 m: leather, vinyl, skin that isn't anybody's"""
    n, M = 1024, .3; w = [noise(n, 8, 90, 1.4, s) * .005 for s in (81, 82)]; d1, d2, _, a = cells(n, 7800, 83, w); e1, e2, _, b = cells(n, 260, 84, w); bump = S(.0, .0065, d2 - d1); fold = S(.0055, .0, e2 - e1) * S(-.2, 1.4, noise(n, 2, 10, 1.4, 85)); fine = noise(n, 60, 500, 1., 86)
    h = bump * .00016 - fold * .0004 + noise(n, 2, 20, 1.6, 87) * .0002; c = np.ones((n, n, 3), np.float32) * (.70 + .16 * bump - .38 * fold + .02 * fine)[..., None]; save(out, "Hide", c, h, .52 - .06 * bump + .20 * fold, M, .9)

@one
def Pores(out):
    """45 mm: skin with your nose against it. Lines that cross, what's between them, and the holes hair came out of"""
    n, M = 1024, .045; w = [noise(n, 5, 40, 1.5, s) * .006 for s in (91, 92)]; d1, d2, _, a = cells(n, 2900, 93, w, 1.); e1, e2, _, _ = cells(n, 11000, 94, [k * .7 for k in w], 1.); p1, _, _, pv = cells(n, 2100, 95, None, 1.)
    line = S(.0052, .0, d2 - d1) * S(-1.6, .8, noise(n, 3, 14, 1.4, 96)); thin = S(.0028, .0, e2 - e1) * S(-1., 1.2, noise(n, 3, 18, 1.4, 97)); hole = S(.0052, .0010, p1) * S(.35, .75, pv); plate = (a - .5) * (1 - line); soft = noise(n, 4, 30, 1.6, 98); fine = noise(n, 80, 500, 1., 99)
    h = -line * .000060 - thin * .000022 - hole * .000105 + plate * .000030 + soft * .000022 + fine * .0000022; dip = np.clip(line * .5 + hole * .9 + thin * .2, 0, 1)
    c = np.ones((n, n, 3), np.float32) * (.80 + .05 * soft / 2 + .10 * plate)[..., None]; c = mix(c, c * rgb(.72, .52, .46), (hole * .8 + line * .25)[..., None]); save(out, "Pores", c, h, .50 + .10 * line + .16 * hole - .10 * plate + .04 * soft, M, 1., 1. - .55 * dip)

@one
def Grime(out):
    """What everything's got on it, at three sizes in the one picture (surfaces_ue59.py reads it at 5.9, 2.3 and .53 m). Every channel's spread evenly, so .9 = the worst tenth of it.
    red: where the wet's been, with the rings it left. green: grit, specks, fibres. blue: what ran down (up the picture is down the wall). alpha: mould in patches, and wiping"""
    n = 4096
    # red
    w = [noise(n, 3, 90, 1.5, s) * .011 for s in (201, 202)]; u, v = grid(n); base = noise(n, 1.5, 11, 1.7, 203); base = map_coordinates(base, [((v + w[1]) % 1) * n, ((u + w[0]) % 1) * n], order=1, mode="grid-wrap")
    mid, fine = noise(n, 12, 260, 1.30, 204), noise(n, 160, 1900, .95, 205); t = base + .10 * mid; ring = np.zeros_like(t)
    for L, k in ((.35, 1.), (.95, .8), (1.5, .7), (-.4, .35)): ring += k * np.exp(-np.clip(t - L, 0, None) / .055) * S(L - .018, L + .006, t)                    # sharp outside, fading in: how a puddle dries
    red = flat01(base + .46 * mid + .24 * fine + 1.9 * ring * S(-.6, 1.3, noise(n, 3, 40, 1.4, 206))); del w, t, ring, base
    # alpha
    patch = noise(n, 3, 26, 1.5, 211); a = .85 * noise(n, 5, 120, 1.35, 212) + .55 * noise(n, 60, 1500, 1.0, 213)
    for c, s, r0, k in ((26000, 214, .0030, 1.5), (120000, 215, .0013, 1.1)):
        d, _, _, q = cells(n, c, s); size = np.maximum(r0 * (.35 + .9 * q) * np.clip(.45 + .55 * patch, 0, 1.6), 1e-5); a += k * S(size, size * .45, d) * (q > .25)
    r = np.random.default_rng(216); wipe = noise(n, 6, 500, .9, 217, 1., 9.) * S(.4, 1.6, noise(n, 2, 7, 1.5, 218)); alpha = flat01(a - .55 * wipe); del a, wipe
    # green
    d, _, _, q = cells(n, 34000, 221); g = .8 * noise(n, 16, 420, 1.1, 222) + .75 * noise(n, 300, 2000, .7, 223) + 1.6 * S(.0032 * (.3 + q), .0009 * (.3 + q), d) * (q > .45); hair = np.zeros((n, n), np.float32); r = np.random.default_rng(224)
    for _ in range(1500):
        L = int(r.exponential(170)) + 30; th = r.random() * 6.283; b = r.normal(0, .006); m = np.arange(L); x = r.random() * n + np.cumsum(np.cos(th + b * m)); y = r.random() * n + np.cumsum(np.sin(th + b * m)); hair[y.astype(int) % n, x.astype(int) % n] = r.uniform(.4, 1.)
    green = flat01(g + 2.6 * G(hair, .8)); del g, hair
    # blue
    run = np.zeros((n, n), np.float32); r = np.random.default_rng(231); src = noise(n, 2, 9, 1.3, 232)[0]; p = np.exp(1.2 * src); p /= p.sum()
    for _ in range(3400):
        L = int(np.clip(r.exponential(900), 90, 3600)); wide = r.choice((1.2, 1.8, 2.6, 4., 7., 13.), p=(.26, .26, .2, .15, .09, .04)); x0 = r.choice(n, p=p); y0 = r.integers(n); m = np.arange(L); walk = G(np.cumsum(r.normal(0, .055, L)), 9.) + np.sin(m / r.uniform(120, 500) + r.random() * 6) * r.uniform(0, 1.6)
        k = int(wide * 3) + 2; o = np.arange(-k, k + 1); xs = (x0 + walk)[:, None] + o[None, :]; f = m / L; wd = wide * (1.15 - .55 * f) * (1 + .22 * G(r.standard_normal(L), 14.) * 5); q = np.abs(xs - np.floor(x0 + walk)[:, None] * 0 - (x0 + walk)[:, None]) / np.maximum(wd, .5)[:, None]
        edge = np.exp(-q ** 4) * .55 + np.exp(-((q - .92) / .22) ** 2) * .5                        # darker down both sides
        s = r.uniform(.35, 1.) * S(0, .03, f) * (1 - f) ** .55 * (1 + .30 * S(.90, .985, f)); np.maximum.at(run, (((y0 - m)[:, None] % n).repeat(len(o), 1), xs.astype(int) % n), (edge * s[:, None]).astype(np.float32))
    sheet = noise(n, 8, 900, 1.05, 233, 9., .75); blue = flat01(run * 5.5 + .42 * sheet + .14 * noise(n, 100, 1800, .8, 234))
    a = np.stack([red, green, blue, alpha], -1); put(out, "Grime", np.round(a * 63) / 63, "RGBA"); print("Grime")

if __name__ == "__main__":
    out = sys.argv[1]; os.makedirs(out, exist_ok=True)
    for k in sys.argv[2:] or SETS: SETS[k](out)
