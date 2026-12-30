"""generate_quarters_textures.py - what the quarters are papered, carpeted and painted with -> Assets/Textures/Quarters
Clean patterns: the dirt is the game's material's (M_AH_HospitalPattern). Every one tiles. Murals: put your own over Mural_A/B/C.png (3:1)."""
import math, os, random
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont
from scipy.ndimage import gaussian_filter
HERE = os.path.dirname(os.path.abspath(__file__)); OUT = os.path.join(HERE, "..", "Assets", "Textures", "Quarters"); os.makedirs(OUT, exist_ok=True)
F = lambda s, k="SemiBold": ImageFont.truetype(os.path.join(HERE, "..", "Assets", "Fonts", "CrimsonText-%s.ttf" % k), s)
rng = np.random.default_rng(5)
sys.path.insert(0, os.path.join(HERE, 'surfaces'))
from bake_surfaces import noise, S
def up(a, n): return np.asarray(Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).resize((n, n), Image.LANCZOS), float)
def fuzz(n, s, a, m=None): x = gaussian_filter(rng.standard_normal((m or n, n)), s, mode="wrap"); return (x / x.std() * a)[..., None]
def save(name, a): Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).save(os.path.join(OUT, name + ".png")); print(name, a.shape)
def tiled(n, draw, ss=2):
    """draw(D, ox, oy, s) once for each neighbour, so what hangs over an edge comes back on the other side"""
    im = Image.new("RGB", (n * ss, n * ss)); D = ImageDraw.Draw(im); draw(D, None, None, ss)
    return np.asarray(im.resize((n, n), Image.LANCZOS), float)
def rep(D, n, ss, f):
    for i in (-1, 0, 1):
        for j in (-1, 0, 1): f(i * n * ss, j * n * ss)

def printed(a, seed, ground):
    """ink on paper, sixty years ago: it didn't take everywhere, it's gone yellow and pale, and the paper's got fibres and spots in it"""
    n = a.shape[0]; dx, dy = noise(n, 6, 90, 1.5, seed) * 1.1, noise(n, 6, 90, 1.5, seed + 1) * 1.1; y, x = np.mgrid[0:n, 0:n]; a = a[(y + dy).astype(int) % n, (x + dx).astype(int) % n]; g = np.array(ground, float); ink = np.clip(np.abs(a - g).sum(-1) / 150., 0, 1)
    grain, blot, fade = noise(n, 120, 1000, .5, seed + 2), noise(n, 12, 200, 1.2, seed + 3), noise(n, 1, 7, 1.5, seed + 4); lost = np.clip(S(1.0, 2.4, grain * .8 + blot * .7) * .75 + .16 * S(-.5, 1.8, fade), 0, .85) * ink; a = a * (1 - lost[..., None]) + g * lost[..., None]
    fibre = noise(n, 30, 900, .8, seed + 5, 1., 6.) * .5 + noise(n, 30, 900, .8, seed + 6, 6., 1.) * .5; a = a * (1 + .020 * fibre + .014 * grain + .028 * fade)[..., None]; a = a * np.array((1., .985, .93)) + np.array((3, 1, -2)) * fade[..., None]
    fox = S(2.35, 3.3, noise(n, 14, 120, 1.0, seed + 7))[..., None]; return a * (1 - .32 * fox) + np.array((112, 74, 38)) * .32 * fox
def trodden(a):
    """cut pile: every tuft a slightly different colour, leaning whichever way it was last walked on, and gone in places"""
    n = a.shape[0]; tuft, lean, wear, yarn = noise(n, 220, 900, .25, 341), noise(n, 3, 60, 1.4, 342), noise(n, 1, 8, 1.6, 343), noise(n, 60, 500, .7, 344); jit = noise(n, 60, 400, .6, 345) * 2.4; y, x = np.mgrid[0:n, 0:n]; a = a[(y + jit).astype(int) % n, (x + np.roll(jit, 700, 0)).astype(int) % n]
    a = a * (1 + .17 * tuft * .6 + .060 * lean + .055 * yarn)[..., None]; w = (S(.4, 2.2, wear + .35 * yarn) * .42)[..., None]; dull = a.mean(-1, keepdims=True) * np.array((1.05, .98, .86)); a = a * (1 - w) + (dull * .75 + np.array((40, 33, 25))) * w; lint = S(2.7, 3.4, noise(n, 60, 700, .6, 346))[..., None]; return a * (1 - .4 * lint) + np.array((150, 142, 126)) * .4 * lint
def carpet():                       # 1.6 m: big rings in orange, brown and mustard
    n = 1600
    def d(D, _, __, s):
        D.rectangle([0, 0, n * s, n * s], fill=(74, 38, 20)); C = [(168, 84, 24), (96, 46, 22), (190, 132, 44), (74, 34, 18), (150, 66, 22)]
        for cx, cy in ((0, 0), (n / 2, n / 2)):
            def ring(ox, oy):
                for k, r in enumerate((400, 318, 246, 168, 92)): D.rounded_rectangle([cx * s + ox - r * s, cy * s + oy - r * s, cx * s + ox + r * s, cy * s + oy + r * s], radius=r * s * .86, fill=C[k])
            rep(D, n, s, ring)
    a = tiled(n, d, 1); t = np.arange(n); loops = (np.sin(t * math.pi / 2.5)[None] * np.sin(t * math.pi / 2.5)[:, None])[..., None] * 9; save("Carpet", trodden(up(a, 2048)))
def paper_a():                      # .8 m: little brown and green flowers on cream, in a trellis
    n = 1024
    def d(D, _, __, s):
        D.rectangle([0, 0, n * s, n * s], fill=(186, 172, 132)); q = n / 4
        for i in range(-1, 5):
            for j in range(-1, 5):
                cx, cy = (i + .5) * q * s, (j + .5) * q * s; o = q * s / 2
                for a, b in (((-o, 0), (0, -o)), ((0, -o), (o, 0)), ((o, 0), (0, o)), ((0, o), (-o, 0))): D.line([cx + a[0], cy + a[1], cx + b[0], cy + b[1]], fill=(150, 138, 98), width=5 * s)
                for k in range(6): t = k * math.pi / 3 + .3; r = 26 * s; x, y = cx + r * math.cos(t), cy + r * math.sin(t); D.ellipse([x - 15 * s, y - 15 * s, x + 15 * s, y + 15 * s], fill=(142, 86, 44) if (i + j) % 2 else (104, 112, 62))
                D.ellipse([cx - 13 * s, cy - 13 * s, cx + 13 * s, cy + 13 * s], fill=(204, 168, 74)); D.ellipse([cx - o - 9 * s, cy - 9 * s, cx - o + 9 * s, cy + 9 * s], fill=(132, 92, 52))
    save("Paper_A", printed(up(tiled(n, d), 2048), 321, (206, 192, 150)))
def paper_b():                      # .6 m: stripes, avocado and cream
    n = 768; x = np.arange(n) / n * 8; k = (np.abs((x % 1) - .5) < .22).astype(float); th = (np.abs((x % 1) - .06) < .012).astype(float); a = np.zeros((n, n, 3)) + (182, 170, 128); a = a * (1 - k[None, :, None]) + np.array((128, 132, 84)) * k[None, :, None]; a = a * (1 - th[None, :, None]) + np.array((150, 92, 44)) * th[None, :, None]; save("Paper_B", printed(up(a, 2048), 331, (200, 190, 150)))
def wood():                         # 1.2 m: teak-effect boards, each .15, sawn out of a tree: rings cut on the slant, pores, and no two boards off the same one
    n = 2048; w = n // 8; a = np.zeros((n, n, 3)); y = np.arange(n)[:, None] / n * 1.2; x = np.arange(w)[None] / w * .15; tau = 2 * np.pi
    def soft(sy, sx): q = gaussian_filter(rng.standard_normal((n, w)), (sy, sx), mode=("wrap", "nearest")); return q / q.std()
    for b in range(8):
        px, depth = rng.uniform(-.10, .25), rng.uniform(.015, .11) * rng.choice((.4, 1., 1.6)); lean = .035 * np.sin(tau * (y / 1.2 + rng.random())) + .012 * np.sin(tau * (2 * y / 1.2 + rng.random()))      # where the middle of the tree was, and how the board wanders off it
        d = np.sqrt((x - px + .010 * np.sin(tau * (y / 1.2 + rng.random())) + .0011 * soft(150, 24) + .00045 * soft(60, 7)) ** 2 + (depth + lean) ** 2); r = d / rng.uniform(.0042, .0085); r = r + .35 * np.sin(r * .37) + .06 * soft(90, 3)
        f = r % 1.; late = np.clip((f - .35) / .55, 0, 1) ** 2.2 * np.clip((1 - f) / .10, 0, 1); year = np.interp(np.floor(r) % 97, np.arange(97), rng.random(97)); fibre = soft(26, .7); fine = soft(9, .55); pore = np.clip((soft(16, .62) - 1.5) / .7, 0, 1) * (1 - .6 * late); band = soft(420, 34)
        t = .50 - .20 * late * (.5 + year) + .055 * fibre + .030 * fine + .055 * band; dark, pale = np.array((62, 31, 19)), np.array((146, 86, 52)); c = dark + (pale - dark) * np.clip(t + rng.uniform(-.13, .13), 0, 1)[..., None]
        c = c * (1 - .46 * pore)[..., None] * np.array((1., rng.uniform(.95, 1.03), rng.uniform(.90, 1.04))); e = np.minimum(np.arange(w), w - 1 - np.arange(w)) / (w * .02); c *= np.clip(.30 + .70 * e, .30, 1)[None, :, None]; a[:, b * w:(b + 1) * w] = c
    save("Wood", a)
def lino():                         # 1.2 m: check, .3. Marbled right through, every other one turned round
    n = 2048; i, j = (np.mgrid[0:n, 0:n] * 4 // n); k = (i + j) % 2; g = n // 4; y, x = np.mgrid[0:n, 0:n]; A = []
    for q in (0, 1):
        ax = (9., 1.) if q else (1., 9.); w = noise(n, 3, 40, 1.6, 301 + q); s = noise(n, 5, 420, 1.15, 303 + q, *ax) + .55 * w; f = noise(n, 40, 900, .8, 305 + q, *(np.array(ax) * .5 + .5)); A.append((s, f))
    s, f = np.where(k, A[0][0], A[1][0]), np.where(k, A[0][1], A[1][1]); tone = rng.uniform(-1, 1, (4, 4))[i, j]; pale, dark = np.array((158, 148, 118)), np.array((88, 47, 33)); vein = S(.7, 1.9, s)[..., None]; deep = S(-.6, -1.9, s)[..., None]
    a = np.where(k[..., None], pale, dark) * (1 + .05 * tone + .035 * s + .022 * f)[..., None]; a = a * (1 - .34 * vein) + np.where(k[..., None], np.array((196, 190, 168)), np.array((132, 92, 70))) * .34 * vein; a = a * (1 - .30 * deep); fleck = S(2.3, 3.0, noise(n, 90, 700, .5, 309))[..., None]
    a = a * (1 - .5 * fleck) + np.array((44, 40, 34)) * .5 * fleck; e = np.minimum(np.minimum(x % g, g - 1 - x % g), np.minimum(y % g, g - 1 - y % g)); a *= np.clip(.42 + e / 5., .42, 1)[..., None]; a *= (1 - .10 * np.exp(-e / 14.))[..., None]; save("Lino", a + fuzz(n, .9, 2))
def tiles(name, c1, c2, cells, n=2048, grout=(120, 112, 94), odd=.0):
    """fired in batches: no two quite the same colour, the glaze thin at the edges and thick in the middle, iron spots, and the odd one that's been replaced"""
    g = n / cells; q = np.arange(n); I, J = np.minimum((q / g).astype(int), cells - 1)[:, None] * np.ones((1, n), int), np.minimum((q / g).astype(int), cells - 1)[None] * np.ones((n, 1), int); fy, fx = (q[:, None] - I * g) / g, (q[None] - J * g) / g
    v, w, h, tx, ty = (rng.uniform(-1, 1, (cells, cells)) for _ in range(5)); w = (w + 1) / 2; pick = (w < odd) if odd else (np.arange(cells) % 6 == 0)[:, None] * np.ones((1, cells), bool); c = np.where(pick[..., None], np.array(c2), np.array(c1)) * (1 + .085 * v + .05 * (rng.random((cells, cells)) > .93))[..., None] * (1 + h[..., None] * np.array((.030, .004, -.045)))
    a = c[I, J]; e = np.minimum(np.minimum(fx, 1 - fx), np.minimum(fy, 1 - fy)); pool = np.clip(e / .22, 0, 1) ** .6; cloud = fuzz(n, 26, 1)[..., 0]; mott = fuzz(n, 5, 1)[..., 0]; grain = fuzz(n, .9, 1)[..., 0]
    a = a * (.90 + .10 * pool + .020 * cloud + .013 * mott + .010 * grain + .030 * (tx[I, J] * (fx - .5) + ty[I, J] * (fy - .5)))[..., None]; spot = np.clip((fuzz(n, 1.5, 1)[..., 0] - 3.05) / .5, 0, 1); a = a * (1 - .5 * spot)[..., None] + np.array((60, 38, 20)) * .5 * spot[..., None]
    m = 1.6 / 100 * (1 + .25 * fuzz(n, 7, 1)[..., 0] * .4) * (cells / 16) ** .35; k = np.clip((e - m * .8) / (m * .5), 0, 1)[..., None]; joint = np.array(grout) * (1 + .10 * fuzz(n, 3, 1) + .07 * fuzz(n, .8, 1)); save(name, joint * (1 - k) + a * k)
def paving():                       # 2 m: fake cobbles pressed in concrete, two kinds in arcs
    n = 1600; im = Image.new("RGB", (n, n), (70, 64, 56)); D = ImageDraw.Draw(im); r = random.Random(3); q = 100
    for i in range(16):
        for j in range(16):
            x, y = j * q + (q / 2 if i % 2 else 0), i * q; c = r.choice([(126, 116, 98), (112, 104, 90), (138, 126, 104), (118, 100, 84)]); w = r.randint(-6, 6)
            for ox in (0, -n): D.rounded_rectangle([x + ox + 5, y + 5, x + ox + q - 5, y + q - 5], radius=18 + w // 2, fill=tuple(v + w for v in c))
    save("Paving", gaussian_filter(np.asarray(im, float), (1.2, 1.2, 0), mode="wrap") + fuzz(n, 1.5, 6) + fuzz(n, 9, 4))
def brick():                        # 1.2 m: stretcher bond, sand-faced, fired unevenly. The joints are relief.py's, so the picture and the bumps agree
    import relief
    n = 2048; f, i, x, y, e = relief.joints(n, 1.2, 6, 16, .0046, .0028, .5, .0006, 55); r = np.random.default_rng(91); C = np.array([(136, 62, 42), (122, 52, 38), (150, 78, 52), (108, 46, 38), (92, 42, 40), (142, 70, 44), (128, 66, 50), (84, 44, 44)], float); C = (C * .80 + C.mean(1, keepdims=True) * .20) * .88
    pick = r.integers(0, len(C), int(i.max()) + 1)[i]; tone, burnt, bloom, end = ((r.random(int(i.max()) + 1))[i] for _ in range(4)); big, mid, fine, grit = noise(n, 8, 60, 1.5, 311), noise(n, 40, 320, 1.2, 312), noise(n, 200, 1000, .7, 313), noise(n, 300, 1023, .3, 314)
    a = C[pick] * (1 + .20 * (tone - .5) + .055 * big + .060 * mid + .050 * fine)[..., None]; k = (S(.62, 1., burnt) * S(.55 + .3 * end, 1., x + .10 * mid))[..., None]; a = a * (1 - .55 * k) + np.array((48, 34, 40)) * .55 * k          # the end that was nearest the fire
    crease = S(.05, .0, np.abs(noise(n, 10, 90, 1.5, 315, 1., 5.)))[..., None] * (tone > .4)[..., None]; a = a * (1 - .22 * crease); lime = (S(.55, 1., bloom) * S(.2, 1.7, big * .6 + mid * .7))[..., None]; a = a * (1 - .30 * lime) + np.array((186, 176, 160)) * .30 * lime; a += (S(2.2, 3.2, grit) * 46 - S(2.0, 3.1, -grit) * 40)[..., None]
    sand = noise(n, 250, 1023, .4, 316); m = np.array((140, 130, 108)) * (1 + .07 * mid + .10 * sand + .05 * big)[..., None]; m = m * (1 - .35 * S(.0046, .0020, e)[..., None] * 0) * (.72 + .28 * S(.0, .0036, e))[..., None]; save("Brick", m * (1 - f[..., None]) + a * f[..., None])
def ceiling():                      # 1.2 m: mineral fibre tiles, .6
    n = 1024; a = np.zeros((n, n, 3)) + (172, 166, 144); h = rng.random((n, n)); p = gaussian_filter((h > .9965).astype(float), 1.5, mode="wrap")[..., None]; a -= np.clip(p * 900, 0, 70); y, x = np.mgrid[0:n, 0:n] % 512; e = np.minimum(x, y)[..., None]; a = np.where(e < 12, np.array((196, 192, 174)), a); a = np.where((e >= 12) & (e < 15), a * .5, a); save("Ceiling", a + fuzz(n, 1, 3))
def turf(): n = 768; a = np.zeros((n, n, 3)) + (52, 74, 34); save("Turf", a + fuzz(n, 1.1, 17) + fuzz(n, 12, 6))
def velvet(): n = 512; x = np.arange(n) / n; a = np.zeros((n, n, 3)) + (112, 20, 18); save("Velvet", a * (.72 + .28 * np.sin(x * 2 * math.pi * 6))[None, :, None] + fuzz(n, 1, 4))
def sky():                          # 24 x 12 m: a summer's day by somebody who hadn't been out for a while
    W, H = 4096, 2048; t = np.linspace(0, 1, H)[:, None, None]; e = np.abs(t - .5) * 2; a = np.array((92, 150, 186)) * (1 - e ** 1.6) + np.array((206, 196, 164)) * e ** 1.6; a = np.repeat(a, W, 1); n = np.zeros((H, W))
    for s, k in ((130, 1.), (60, .55), (26, .32), (10, .17)): q = gaussian_filter(rng.standard_normal((H // 4, W // 4)), (s / 6, s / 2.6), mode="wrap"); n += np.asarray(Image.fromarray((q / q.std()).astype(np.float32)).resize((W, H), Image.BICUBIC)) * k
    c = np.clip((n - .55) / .75, 0, 1)[..., None]; sh = np.clip((np.roll(n, -46, 0) - n) * .45 + .5, 0, 1)[..., None]; a = a * (1 - c) + (np.array((238, 230, 208)) * sh + np.array((176, 172, 168)) * (1 - sh)) * c
    q = np.round(a / 7) * 7; a = .55 * q + .45 * a; b = gaussian_filter(rng.standard_normal((H // 2, W // 2)), (1, 9), mode="wrap"); b = np.asarray(Image.fromarray((b / b.std()).astype(np.float32)).resize((W, H), Image.BICUBIC))[..., None]; x = np.arange(W) % 512; a = np.where((x < 3)[None, :, None], a * .72, a); save("Sky", a + b * 3.2)          # brush marks, and the joins between the boards

def figure(D, x, y, h, c):          # very tall, very thin, standing there
    w = h * .030; D.ellipse([x - w * .62, y - h, x + w * .62, y - h * .925], fill=c); D.polygon([(x - w, y - h * .90), (x + w, y - h * .90), (x + w * .7, y - h * .47), (x - w * .7, y - h * .47)], fill=c)
    for s in (-1, 1): D.line([(x + s * w, y - h * .89), (x + s * w * 1.75, y - h * .60), (x + s * w * 1.6, y - h * .30)], fill=c, width=max(1, int(w * .42))); D.line([(x + s * w * .42, y - h * .48), (x + s * w * .55, y)], fill=c, width=max(1, int(w * .6)))
def murals():
    W, H = 3072, 1024
    def finish(im, name): a = np.asarray(im.filter(ImageFilter.GaussianBlur(1.6)), float); n = fuzz(W, 2.2, 5, H) + fuzz(W, 60, 7, H); save(name, a + n)
    def folk(D, r, x, y, h):         # flat, happy, a bit the wrong shape
        skin = r.choice([(222, 170, 128), (196, 138, 98), (150, 100, 70)]); c = r.choice([(196, 60, 40), (40, 96, 130), (222, 170, 60), (84, 122, 70), (230, 220, 190)]); w = h * .15
        D.rectangle([x - w * .7, y - h * .45, x - w * .1, y], fill=skin); D.rectangle([x + w * .1, y - h * .45, x + w * .7, y], fill=skin); D.rounded_rectangle([x - w, y - h * .80, x + w, y - h * .36], radius=int(w * .5), fill=c)
        for s in (-1, 1): D.line([(x + s * w, y - h * .74), (x + s * w * 2.0, y - h * r.uniform(.5, 1.05))], fill=skin, width=int(w * .5))
        D.ellipse([x - w * .8, y - h, x + w * .8, y - h * .80], fill=skin); D.pieslice([x - w * .85, y - h * 1.02, x + w * .85, y - h * .82], 180, 360, fill=r.choice([(60, 36, 22), (120, 70, 30), (30, 26, 24)])); D.arc([x - w * .4, y - h * .92, x + w * .4, y - h * .84], 20, 160, fill=(120, 30, 26), width=max(2, int(h * .012)))
    r = random.Random(4); im = Image.new("RGB", (W, H)); D = ImageDraw.Draw(im)
    for y in range(H): t = y / 560; D.line([0, y, W, y], fill=tuple(int(a + (b - a) * min(t, 1)) for a, b in zip((222, 96, 40), (246, 196, 104))))
    for k in range(14): D.polygon([(1500, 560), (1500 + 3000 * math.cos(math.pi + k * math.pi / 13 - .05), 560 + 3000 * math.sin(math.pi + k * math.pi / 13 - .05)), (1500 + 3000 * math.cos(math.pi + k * math.pi / 13 + .05), 560 + 3000 * math.sin(math.pi + k * math.pi / 13 + .05))], fill=(240, 150, 66))
    D.ellipse([1290, 350, 1710, 770], fill=(252, 226, 150)); D.rectangle([0, 560, W, 720], fill=(44, 112, 128)); [D.line([r.randint(0, W), y, r.randint(0, W), y], fill=(92, 156, 156), width=4) for y in range(576, 716, 12)]; figure(D, 2240, 606, 150, (28, 30, 34)); D.line([2226, 610, 2254, 610], fill=(20, 60, 70), width=3)
    D.rectangle([260, 500, 1000, 516], fill=(110, 70, 44)); [D.rectangle([x, 516, x + 8, 640], fill=(96, 60, 38)) for x in range(280, 1000, 60)]; D.polygon([(560, 500), (560, 430), (640, 380), (720, 430), (720, 500)], fill=(206, 80, 50)); D.polygon([(0, 720), (W, 700), (W, H), (0, H)], fill=(226, 190, 120))
    for k in range(12): x = 150 + k * 250 + r.randint(-60, 60); folk(D, r, x, 930 + r.randint(-60, 70), 230 + r.randint(-60, 30))
    for x in (700, 1900, 2700): D.pieslice([x - 150, 700, x + 150, 960], 180, 360, fill=(200, 58, 40)); [D.pieslice([x - 150, 700, x + 150, 960], 180 + a, 200 + a, fill=(240, 226, 190)) for a in (20, 60, 100, 140)]; D.line([x, 830, x, 990], fill=(90, 60, 40), width=8)
    finish(im, "Mural_A")
    im = Image.new("RGB", (W, H), (150, 190, 200)); D = ImageDraw.Draw(im); r = random.Random(7); D.ellipse([-400, 420, 1800, 1300], fill=(122, 150, 74)); D.ellipse([1200, 460, 3600, 1300], fill=(104, 136, 66)); [D.ellipse([x - 70, 400 + r.randint(-40, 40), x + 70, 560], fill=(56, 88, 50)) for x in range(0, W, 95)]; figure(D, 803, 556, 210, (24, 30, 28)); D.rectangle([0, 640, W, H], fill=(134, 160, 78))
    D.line([1536, 180, 1536, 860], fill=(230, 220, 190), width=16); C = [(196, 60, 40), (222, 170, 60), (40, 96, 130), (230, 220, 190)]
    for k in range(10): t = k / 9 * 2 - 1; D.line([1536, 190, 1536 + t * 620, 780 + 60 * (1 - t * t)], fill=C[k % 4], width=9); folk(D, r, 1536 + t * 640, 930 - 40 * abs(t), 220)
    D.polygon([(2300, 640), (2300, 430), (2480, 330), (2660, 430), (2660, 640)], fill=(220, 206, 170)); D.rectangle([2440, 520, 2520, 640], fill=(120, 60, 40)); [folk(D, r, 250 + k * 150, 960, 240) for k in range(5)]; [folk(D, r, 2450 + k * 140, 960, 230) for k in range(4)]; finish(im, "Mural_B")
    im = Image.new("RGB", (W, H), (206, 214, 190)); D = ImageDraw.Draw(im); r = random.Random(9); D.rectangle([0, 0, W, 330], fill=(230, 220, 184)); D.polygon([(0, 420), (W, 420), (W, H), (0, H)], fill=(66, 152, 164)); [D.line([0, 520 + k * 120, W, 520 + k * 120], fill=(214, 90, 50) if k % 2 else (236, 226, 190), width=12) for k in range(4)]
    for k in range(9): folk(D, r, 180 + k * 340, 400, 210)
    for k in range(9): x, y = 260 + k * 310, 560 + (k % 4) * 110; D.ellipse([x - 34, y - 60, x + 34, y + 10], fill=(214, 160, 118)); D.pieslice([x - 36, y - 64, x + 36, y], 180, 360, fill=C[k % 4]); D.ellipse([x - 90, y - 6, x + 90, y + 18], fill=(150, 206, 206))
    t = Image.new("RGBA", (W, H)); figure(ImageDraw.Draw(t), 1720, 460, 330, (18, 44, 52, 190)); t = t.transpose(Image.FLIP_TOP_BOTTOM); im.paste(t.crop((1500, H - 460, 1940, H - 100)), (1500, 470), t.crop((1500, H - 460, 1940, H - 100))); finish(im, "Mural_C")
def signs():                        # an atlas: 8 rows of shop names (4:.5), and notices underneath
    W, H = 2048, 2048; im = Image.new("RGB", (W, H), (60, 40, 28)); D = ImageDraw.Draw(im)
    for k, (s, bg, fg) in enumerate((("THE TEA ROOMS", (52, 74, 58), (222, 200, 140)), ("SWEETS & FANCIES", (150, 46, 40), (236, 222, 180)), ("BARBER", (34, 48, 74), (226, 210, 170)), ("POST OFFICE", (128, 28, 24), (232, 196, 96)), ("THE ANCHOR", (28, 34, 40), (206, 160, 76)), ("SOUVENIRS", (176, 108, 40), (244, 232, 196)), ("BINGO TONIGHT", (92, 34, 70), (244, 206, 96)), ("LOST PROPERTY", (74, 66, 50), (214, 202, 170)))):
        y = k * 128; D.rectangle([0, y, W, y + 128], fill=bg); D.rectangle([14, y + 12, W - 14, y + 116], outline=fg, width=4); D.text((W / 2, y + 60), s, font=F(92), fill=fg, anchor="mm")
    N = [("LIGHTS OUT\nMEANS BED", (196, 62, 40), (244, 232, 196)), ("HAVE YOU HAD\nYOUR CARD\nPUNCHED?", (232, 216, 170), (120, 34, 26)), ("BATHS\nare for\nEVERYBODY", (62, 128, 140), (244, 236, 206)), ("NOBODY\nIS STILL\nHUNGRY", (214, 162, 60), (74, 34, 20)), ("SMILE!\nYou are being\nlooked after", (244, 226, 170), (180, 80, 36)), ("DO NOT\nFEED THE\nWALLS", (228, 218, 186), (40, 34, 28)), ("WELCOME\nto the\nQUARTERS", (190, 84, 34), (250, 236, 200)), ("If you count\none too many\nTELL STAFF", (236, 228, 202), (30, 30, 34))]
    for k, (s, bg, fg) in enumerate(N): x, y = (k % 4) * 512, 1024 + (k // 4) * 512; D.rectangle([x, y, x + 512, y + 512], fill=bg); D.rectangle([x + 18, y + 18, x + 494, y + 494], outline=fg, width=5); D.multiline_text((x + 256, y + 250), s, font=F(74), fill=fg, anchor="mm", align="center", spacing=8)
    save("Signs", np.asarray(im, float) + fuzz(W, 1.2, 4) + fuzz(W, 30, 4))
def windows():                      # upstairs on the street, lit from behind: 4 x 2, each .84 x 1.12 m. Nobody lives there. In linear light, 1 = the lamp itself
    w, h = 768, 1024; v, u = np.mgrid[0:h, 0:w]; u, v = (u + .5) / w, (v + .5) / h; W = np.array((1., .60, .27)); r = random.Random(4)
    blob = lambda x, y, s: np.exp(-(((u - x) * .75) ** 2 + (v - y) ** 2) / (s * s)); soft = lambda s, a: 1 + fuzz(w, s, a, h)[..., 0]; dark = lambda im, s: gaussian_filter(np.asarray(im, float) / 255, s)
    def ink(draw, s): im = Image.new("L", (w, h), 0); draw(ImageDraw.Draw(im)); return dark(im, s)
    folds = lambda n, k=.6, d=.35: (1 - d) + d * np.abs(np.sin(math.pi * (n * u + k * np.sin(5 * u + 1) + .10 * np.sin(6 * v + 9 * u)))) ** .7
    cloth = lambda L: L * (1 + .06 * gaussian_filter(rng.standard_normal((h, w)), (1, 40)) / .02 * .25) * soft(60, .05) * soft(1, .015)
    def roller(L, end):             # a blind, down as far as end, with a bar in the hem and a ring on a string
        a = cloth(L * .52); a *= 1 - .45 * np.exp(-((v - end + .03) / .012) ** 2); a *= 1 - .8 * ink(lambda D: (D.line([w * .5, h * end, w * .5, h * (end + .03)], fill=255, width=3), D.ellipse([w * .5 - 11, h * (end + .03), w * .5 + 11, h * (end + .03) + 22], outline=255, width=4)), .8)
        return a * (1 - .28 * np.clip(fuzz(w, 38, 1, h)[..., 0] - 1.1, 0, 1)), v < end
    c = lambda L, t=W: L[..., None] * t
    def one():                      # down
        a, m = roller(.16 + .95 * blob(.34, .72, .42), .955); return c(np.where(m, a, .10 + .5 * blob(.34, .9, .5)))
    def nets():                     # nets, and a table lamp behind them
        L = (.10 + .62 * blob(.64, .60, .42)) + 1.1 * ink(lambda D: D.polygon([(w * .54, h * .50), (w * .72, h * .50), (w * .78, h * .66), (w * .48, h * .66)], fill=255), 9); f = folds(11) * (1 - .16 * (np.abs(np.sin(w * u * .42)) * np.abs(np.sin(h * v * .42))))
        hem = v > .86; lace = .62 + .38 * (np.sin(u * 2 * math.pi * 16) * np.sin(v * 2 * math.pi * 26) > .1); return c(L * f * np.where(hem, gaussian_filter(lace.astype(float), 1.5), 1.))
    def slats():                    # a venetian blind that's been leant on
        dv = .020 * np.exp(-((u - .7) / .10) ** 2) * np.exp(-((v - .46) / .05) ** 2); s = ((v + dv) * 27) % 1; L = .14 + .85 * blob(.42, .40, .5); a = L * np.where(s < .24, 1.0, .16 + .16 * s); a = gaussian_filter(a, .8); [np.multiply(a, 1 - .7 * np.exp(-((u - x) / .0035) ** 2), out=a) for x in (.17, .5, .83)]; return c(a)
    def ajar():                     # curtains, not quite drawn, and a bit of somebody's wall
        a = c(.34 + .40 * blob(.55, .1, .6)) * np.where((np.abs((u * 26) % 1 - .5) < .22)[..., None], np.array((.95, .82, .62)), np.array((.72, .78, .52)))
        fr = ink(lambda D: (D.rectangle([w * .47, h * .30, w * .63, h * .47], outline=255, width=9), D.rectangle([w * .49, h * .32, w * .61, h * .45], fill=120)), 1.6); a *= (1 - .85 * fr)[..., None]; e1, e2 = .37 + .02 * np.sin(v * 7), .72 + .015 * np.sin(v * 5 + 2); k = (u < e1) | (u > e2); f = folds(15, .5, .75)
        return np.where(k[..., None], c((.05 + .16 * blob(.55, .3, .5)) * f, np.array((1., .34, .10))), a * (1 - .5 * np.exp(-np.minimum(np.abs(u - e1), np.abs(u - e2)) / .012))[..., None])
    def half():                     # half down. A wardrobe, and plants that don't need water
        a, m = roller(.16 + .9 * blob(.3, .3, .5), .43); room = (.30 + .5 * blob(.3, .45, .5)) * (1 - .88 * ink(lambda D: (D.rectangle([w * .57, h * .60, w * .97, h], fill=255), D.rectangle([w * .55, h * .585, w * .99, h * .61], fill=255)), 3))
        def green(D):
            for k in range(60): x, y, t = w * r.gauss(.24, .07), h * r.uniform(.72, .96), r.uniform(-1.2, 1.2); D.ellipse([x - 15 - 9 * math.sin(t), y - 9, x + 15 + 9 * math.sin(t), y + 9], fill=255)
            D.rectangle([w * .16, h * .95, w * .32, h], fill=255)
        return c(np.where(m, a, room)) * (1 - .95 * ink(green, 1.2))[..., None]
    def somebody():                 # and one of them has somebody in it. Its head's down, or it wouldn't fit
        L = (.20 + .48 * blob(.5, .42, .55)) * folds(10, .5, .30)
        def limb(D, q, t):          # through these points, this thick at each of them
            P, T, n = [], [], len(q)
            for i in range(n - 1):
                p0, p1, p2, p3 = q[max(i - 1, 0)], q[i], q[i + 1], q[min(i + 2, n - 1)]
                for k in range(40): z = k / 40; P.append([.5 * (2 * p1[d] + (p2[d] - p0[d]) * z + (2 * p0[d] - 5 * p1[d] + 4 * p2[d] - p3[d]) * z * z + (3 * p1[d] - p0[d] - 3 * p2[d] + p3[d]) * z ** 3) for d in (0, 1)]); T.append(t[i] + (t[i + 1] - t[i]) * z)
            for (x, y), k in zip(P, T): D.ellipse([w * x - k, h * y - k, w * x + k, h * y + k], fill=255)
        def body(D):                # shoulders and a long way down, its neck up and over, and its head
            limb(D, ((.55, 1.05), (.555, .70), (.56, .42), (.56, .29)), (112, 118, 132, 104)); limb(D, ((.41, .335), (.475, .285), (.56, .265), (.645, .285), (.71, .335)), (36, 52, 60, 52, 36)); limb(D, ((.56, .27), (.572, .15), (.545, .05), (.47, .015), (.405, .05), (.372, .12)), (56, 37, 33, 33, 34, 36))
            limb(D, ((.374, .10), (.352, .155), (.332, .205), (.318, .252)), (56, 60, 44, 27)); limb(D, ((.71, .335), (.80, .56), (.772, .80), (.785, 1.04)), (36, 24, 25, 17)); limb(D, ((.41, .335), (.285, .54), (.302, .72)), (36, 23, 17))
        def fingers(D):             # flat on the glass
            limb(D, ((.302, .665), (.302, .715), (.300, .745)), (17, 33, 34))
            for q, t in ((((.276, .745), (.244, .805), (.236, .868)), (12, 9, 5)), (((.292, .755), (.279, .835), (.276, .912)), (12, 9, 5)), (((.310, .755), (.314, .840), (.322, .918)), (12, 9, 5)), (((.326, .748), (.345, .815), (.362, .878)), (12, 9, 5)), (((.330, .715), (.378, .748), (.404, .797)), (13, 10, 6))): limb(D, q, t)
        smooth = lambda f, s, b: gaussian_filter((ink(f, s) > .5).astype(float), b)
        return c(L * (1 - .93 * np.maximum(smooth(body, 9, 5), smooth(fingers, 3, 1.5))))
    def papered():                  # somebody's stuck newspaper over it from the inside
        a = np.zeros((h, w)) + 1.0; order = [(i, j) for i in range(3) for j in range(3)]; r.shuffle(order); t = Image.new("L", (w, h), 255); D = ImageDraw.Draw(t)
        for n, (i, j) in enumerate(order):
            S = Image.new("L", (300, 380), 72 + r.randint(-14, 16)); E = ImageDraw.Draw(S); E.rectangle([18, 16, 282, 16 + r.choice((26, 46))], fill=34); [E.line([18 + 90 * q, y, 18 + 90 * q + r.randint(54, 80), y], fill=48, width=3) for q in range(3) for y in range(84, 366, 9) if r.random() < .93]
            if r.random() < .5: E.rectangle([108, 150, 282, 250], fill=40)
            S = S.rotate(r.uniform(-7, 7), expand=True, fillcolor=0, resample=Image.BICUBIC); K = S.point(lambda q: 255 if q > 14 else 0); t.paste(S, (int(-20 + j * 252 + r.uniform(-14, 14)), int(-24 + i * 338 + r.uniform(-14, 14))), K)
        D.polygon([(w, h), (w * .80, h), (w * .84, h * .93), (w * .90, h * .90), (w * .93, h * .84), (w, h * .82)], fill=250); a = gaussian_filter(np.asarray(t, float) / 255, .9) ** 1.25; return c(a * (.30 + 1.1 * blob(.5, .5, .5)), np.array((1., .66, .34)))
    def candle():                   # heavy ones, drawn. There's something small alight
        g = np.exp(-np.abs(u - .47 - .012 * np.sin(v * 9)) / .010); return c((.018 + .26 * blob(.47, .86, .20)) * folds(13, .7, .7), np.array((1., .30, .09))) + c(g * (.05 + 1.0 * blob(.47, .88, .22)))
    A = np.zeros((2048, 2048, 3))
    for k, f in enumerate((one, nets, slats, ajar, half, somebody, papered, candle)):
        a = np.clip(f(), 0, 1); a *= (.55 + .45 * np.clip(np.minimum(np.minimum(u, 1 - u) * .84, np.minimum(v, 1 - v) * 1.12) / .05, 0, 1))[..., None]      # in the shade of its own frame
        a = np.where(a < .0031308, a * 12.92, 1.055 * np.maximum(a, 1e-9) ** (1 / 2.4) - .055) * 255; im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).resize((512, 1024), Image.LANCZOS); A[(k // 4) * 1024:(k // 4 + 1) * 1024, (k % 4) * 512:(k % 4 + 1) * 512] = np.asarray(im, float)
    save("Windows", A)
def screen():                       # the arcade machine: a maze that isn't any game
    n = 512; im = Image.new("RGB", (n, n), (4, 6, 14)); D = ImageDraw.Draw(im); r = random.Random(2)
    for i in range(16):
        for j in range(16): x, y = i * 32, j * 32; D.line([x, y, x + 32, y + 32] if r.random() < .5 else [x + 32, y, x, y + 32], fill=(60, 220, 150), width=4)
    D.rectangle([236, 236, 276, 276], fill=(250, 60, 50)); D.text((256, 60), "SUBJECT 19", font=F(58), fill=(255, 220, 90), anchor="mm"); a = np.asarray(im, float); a[::4] *= .5; save("Screen", a)
if __name__ == "__main__":
    carpet(); paper_a(); paper_b(); wood(); lino(); tiles("PoolTile", (142, 172, 164), (46, 92, 108), 16); tiles("PoolFloor", (166, 158, 132), (92, 120, 118), 10, odd=.18); tiles("KitchenTile", (178, 172, 146), (150, 92, 50), 12, odd=.10); paving(); brick(); ceiling(); turf(); velvet(); sky(); murals(); signs(); windows(); screen()
