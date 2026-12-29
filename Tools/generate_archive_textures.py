"""generate_archive_textures.py - what the archive's made of -> Assets/Textures/Archive. Clean patterns that tile; the game's material puts the dirt on (M_AH_HospitalPattern). The vaults' worlds are painted cloths."""
import math, os, random
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont
from scipy.ndimage import gaussian_filter, zoom
HERE = os.path.dirname(os.path.abspath(__file__)); OUT = os.path.join(HERE, "..", "Assets", "Textures", "Archive"); os.makedirs(OUT, exist_ok=True)
F = lambda s, k="SemiBold": ImageFont.truetype(os.path.join(HERE, "..", "Assets", "Fonts", "CrimsonText-%s.ttf" % k), int(s))
rng = np.random.default_rng(31)
def blur(n, s): x = gaussian_filter(rng.standard_normal((n, n)), s, mode="wrap"); return x / x.std()
def blur2(h, w, s): x = gaussian_filter(rng.standard_normal((h, w)), s, mode="wrap"); return x / x.std()
def fuzz(n, s, a): return (blur(n, s) * a)[..., None]
def save(name, a): Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).save(os.path.join(OUT, name + ".png")); print(name, a.shape)
def base(n, c): return np.zeros((n, n, 3)) + np.array(c, float)

def shutter():                      # 2.4 m: concrete with the boards it was poured against still in it. Boards run along
    n = 1536; k = 12; b = n // k; y, x = np.mgrid[0:n, 0:n]; r = rng.uniform(-1, 1, (k, 2)); row = y // b; joint = (rng.integers(0, n, k)[row] + 0); a = base(n, (134, 131, 122)); tone = r[row, 0] * 9 + np.where((x - joint) % n < n // 2, r[row, 1] * 5, 0)
    grain = gaussian_filter(rng.standard_normal((n, n)), (1.1, 60), mode="wrap"); grain /= grain.std(); knots = np.zeros((n, n)); q = np.random.default_rng(5)
    for _ in range(16): cx, cy = q.uniform(0, n), (q.integers(0, k) + .5) * b + q.uniform(-20, 20); d = np.hypot(((x - cx + n / 2) % n - n / 2) / 1.9, y - cy); knots += np.exp(-(d / 11) ** 2) * 1.2 + .5 * np.sin(d * .55) * np.exp(-(d / 34) ** 2)
    a += (tone + grain * 5.5 - knots * 13)[..., None]; e = y % b; a -= (np.exp(-(np.minimum(e, b - e) / 1.7) ** 2) * 46)[..., None]; a -= (((x - joint) % (n // 2) < 3) * 34)[..., None]
    p = blur(n, 1.5); a -= (np.clip(p, 2.1, 4) - 2.1)[..., None] * 60; a += fuzz(n, 70, 6) + fuzz(n, 1, 2.4)
    for i in range(2):
        for j in range(2): cx, cy = n * (.25 + .5 * i), n * (.25 + .5 * j) + b / 2; d = np.hypot(x - cx, y - cy); a = np.where((d < 15)[..., None], a * .38, a); a -= (np.exp(-((d - 17) / 3) ** 2) * 26)[..., None]          # where the ties went through
    save("Shutter", a)
def terrazzo():                     # 1.2 m: chips in it, a brass strip round each square
    n = 1400; a = base(n, (122, 118, 106)) + fuzz(n, 40, 4); im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)); D = ImageDraw.Draw(im); r = random.Random(3); C = [(196, 190, 172), (64, 66, 60), (150, 96, 70), (170, 164, 146), (92, 104, 92), (214, 208, 194)]
    for _ in range(9000):
        x, y, s, t = r.uniform(0, n), r.uniform(0, n), r.uniform(2, 11) * r.uniform(.5, 1), r.uniform(0, 6.3); P = [(x + math.cos(t + q) * s * r.uniform(.6, 1.1), y + math.sin(t + q) * s * r.uniform(.6, 1.1)) for q in (0, 1.2, 2.5, 3.6, 5)]; c = r.choice(C)
        for i in (-n, 0, n):
            for j in (-n, 0, n):
                if -20 < x + i < n + 20 and -20 < y + j < n + 20: D.polygon([(u + i, v + j) for u, v in P], fill=c)
    a = np.asarray(im.filter(ImageFilter.GaussianBlur(.7)), float); y, x = np.mgrid[0:n, 0:n]; e = np.minimum(np.minimum(x, n - 1 - x), np.minimum(y, n - 1 - y)); a[e < 4] = (132, 104, 52); a[(e >= 4) & (e < 6)] *= .5; save("Terrazzo", a + fuzz(n, 1, 2))
def tile():                         # .9 m: glazed bricks, bottle green, three to a metre
    n = 1080; w, h = 270, 90; y, x = np.mgrid[0:n, 0:n]; row = y // h; xx = (x + (row % 2) * w // 2) % n; col = xx // w; v = rng.uniform(-1, 1, (12, 4)); e = np.minimum(np.minimum(xx % w, w - 1 - xx % w), np.minimum(y % h, h - 1 - y % h)); a = base(n, (38, 66, 54)) * (1 + .16 * v[row, col] + .05 * blur(n, 12))[..., None]; a *= np.clip(.74 + e / 34, .74, 1)[..., None]
    c = np.abs(blur(n, 7)); a *= (1 - .22 * np.exp(-(c / .02) ** 2))[..., None]; a[e < 3] = (74, 68, 54); save("Tile", a + fuzz(n, 1, 1.5))
def tread():                        # .3 m: chequer plate
    n = 600; k = 6; g = n // k; y, x = np.mgrid[0:n, 0:n]; i, j = x // g, y // g; u, v = (x % g) / g - .5, (y % g) / g - .5; s = np.where((i + j) % 2, 1, -1); p, q = (u + s * v) * .7071, (v - s * u) * .7071; d = np.clip(1 - (p / .46) ** 2 - (q / .10) ** 2, 0, 1); a = base(n, (92, 94, 90)); a += (np.where(d > 0, 40, 0) + np.clip(q * 200, -22, 22) * (d > 0))[..., None]; save("Tread", a + fuzz(n, 1, 5) + fuzz(n, 24, 6))
def bark():                         # 1 m: up the trunk
    n = 1400; f = gaussian_filter(rng.standard_normal((n, n)), (46, 7), mode="wrap"); f /= f.std(); g = gaussian_filter(rng.standard_normal((n, n)), (9, 3), mode="wrap"); g /= g.std(); y, x = np.mgrid[0:n, 0:n] / n; crack = np.exp(-(np.abs(f) / .16) ** 2); a = base(n, (78, 68, 58)) * (1 + .20 * g + .12 * f)[..., None]; a *= (1 - .78 * crack)[..., None]; l = np.clip(blur(n, 22) * .7 - .6, 0, 1)[..., None]; a = a * (1 - l * .5) + np.array((104, 112, 92)) * l * .5; save("Bark", a + fuzz(n, 1, 5))
def litter():                       # 1.5 m: needles, leaves, and what's under them
    n = 1600; a = base(n, (38, 29, 22)) * (1 + .25 * blur(n, 5) * .5 + .2 * blur(n, 30))[..., None]; im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)); D = ImageDraw.Draw(im); r = random.Random(4); C = [(92, 60, 34), (116, 78, 42), (66, 46, 30), (84, 72, 50), (54, 36, 26), (128, 96, 58)]
    def wrap(f):
        for i in (-n, 0, n):
            for j in (-n, 0, n): f(i, j)
    for _ in range(2600):
        x, y, s, t, c = r.uniform(0, n), r.uniform(0, n), r.uniform(12, 34), r.uniform(0, 6.3), r.choice(C); k = r.uniform(.6, 1.05); c = tuple(int(v * k) for v in c); P = [(x + math.cos(t) * s * p - math.sin(t) * s * q, y + math.sin(t) * s * p + math.cos(t) * s * q) for p, q in ((-1, 0), (-.4, .36), (.3, .32), (1, 0), (.3, -.32), (-.4, -.36))]
        if x > 40 and y > 40 and x < n - 40 and y < n - 40: D.polygon([(u + 3, v + 4) for u, v in P], fill=(16, 12, 9)); D.polygon(P, fill=c); D.line([P[0], P[3]], fill=tuple(int(v * .6) for v in c), width=2)
        else: wrap(lambda i, j: (D.polygon([(u + i, v + j) for u, v in P], fill=c)))
    for _ in range(5200): x, y, t, L, c = r.uniform(0, n), r.uniform(0, n), r.uniform(0, 6.3), r.uniform(20, 70), r.choice(C); wrap(lambda i, j: D.line([x + i, y + j, x + i + math.cos(t) * L, y + j + math.sin(t) * L], fill=c, width=2))
    save("Litter", np.asarray(im.filter(ImageFilter.GaussianBlur(.6)), float) + fuzz(n, 1, 4))
def road():                         # 3 m: a lane: chippings, tar, mud
    n = 1500; a = base(n, (58, 56, 52)); f = blur(n, 2.2); a += np.where(f > 1.0, 26, 0)[..., None] - np.where(f < -1.2, 20, 0)[..., None] + fuzz(n, 1, 6) + fuzz(n, 9, 5); m = np.clip(blur(n, 60) * .8 + blur(n, 14) * .35 - .2, 0, 1)[..., None]; save("Road", a * (1 - m) + (np.array((60, 46, 32)) + fuzz(n, 3, 5)) * m)
def verge():                        # 1.5 m: long grass, gone over
    n = 1500; im = Image.new("RGB", (n, n), (26, 25, 16)); D = ImageDraw.Draw(im); r = random.Random(9); C = [(74, 78, 40), (96, 90, 52), (58, 66, 34), (118, 106, 66), (48, 54, 28)]
    for k in range(17000):
        x, y, t, L = r.uniform(0, n), r.uniform(0, n), r.gauss(-1.57, .5), r.uniform(20, 80); c = tuple(int(v * (.45 + .6 * k / 17000)) for v in r.choice(C))
        for i in (-n, 0, n):
            for j in (-n, 0, n): D.line([x + i, y + j, x + i + math.cos(t) * L, y + j + math.sin(t) * L], fill=c, width=r.choice((2, 3)))
    save("Verge", np.asarray(im, float) + fuzz(n, 1, 4) + fuzz(n, 60, 5))
def drawers():                      # not tiled: a drawer's front, 4 x 4 of them: the cards in the brass frames
    n = 1024; im = Image.new("RGB", (n, n), (92, 54, 28)); D = ImageDraw.Draw(im); r = random.Random(6); W = ["Aa - Ab", "Black", "Bells", "Children, lost", "Corn", "Dogs", "Doors", "Eyes", "Faces", "Fetches", "Ghosts, see Guests", "Lights", "Mirrors", "Names", "Teeth", "Woods"]
    for k in range(16):
        x, y = (k % 4) * 256, (k // 4) * 256; t = r.uniform(.86, 1.1); D.rectangle([x, y, x + 256, y + 256], fill=(int(226 * t), int(212 * t), int(172 * t))); s = 58
        while D.textlength(W[k], font=F(s)) > 236: s -= 3
        D.text((x + 128, y + 104), W[k], font=F(s), fill=(42, 30, 40), anchor="mm"); D.line([x + 30, y + 180, x + 226, y + 180], fill=(150, 60, 50), width=3)
    save("Labels", np.asarray(im.filter(ImageFilter.GaussianBlur(.6)), float) + fuzz(n, 1, 4) + fuzz(n, 30, 6))
def files():                        # 1 x .33 m: spines. Tiles along
    W, H = 2048, 682; im = Image.new("RGB", (W, H), (18, 14, 12)); D = ImageDraw.Draw(im); r = random.Random(12); x = 0; C = [(104, 84, 54), (132, 108, 72), (70, 40, 32), (52, 62, 50), (44, 48, 60), (150, 128, 92), (92, 88, 76), (118, 44, 34)]
    while x < W:
        w = min(r.choice((44, 58, 72, 96, 118)), W - x)
        if W - x - w < 40: w = W - x
        h = r.randint(0, 60); c = np.array(r.choice(C)) * r.uniform(.75, 1.1)
        for i in range(w): k = .55 + .5 * math.sin(math.pi * (i + .5) / w) ** .6; D.line([x + i, h, x + i, H], fill=tuple(int(v) for v in c * k))
        if w > 50:
            y = h + 60 + r.randint(0, 40); D.rectangle([x + 7, y, x + w - 7, y + 150], fill=(206, 194, 158)); t = Image.new("L", (150, w - 14), 0); d = ImageDraw.Draw(t); d.text((75, (w - 14) / 2), "%d / %d" % (r.randint(1, 100), r.randint(1, 60)), font=F(min(40, w * .55)), fill=255, anchor="mm"); t = t.rotate(90, expand=True); im.paste((46, 32, 30), (x + 7, y), t)
        x += w
    save("Files", np.asarray(im.filter(ImageFilter.GaussianBlur(.7)), float) + rng.standard_normal((H, W, 1)) * 4)
def night(sky, low, H, W): t = np.linspace(0, 1, H)[:, None, None]; return (np.array(sky, float) * (1 - t) + np.array(low, float) * t) * np.ones((H, W, 1))
def cloth(a, name):                 # it's canvas: you can see the weave, the seams, and where it's been wet
    H, W = a.shape[:2]; y, x = np.mgrid[0:H, 0:W]; a = a * (1 + .035 * (np.sin(x * 1.5) + np.sin(y * 1.5)))[..., None]; s = W // 4; a *= (1 - .26 * np.exp(-((x % s) / 2.4) ** 2))[..., None]; m = np.clip(blur2(H // 4, W // 4, 40), .8, 3) - .8; m = zoom(m, 4, order=1)[:H, :W]; a = a * (1 - .10 * m[..., None]) + np.array((44, 36, 22)) * .10 * m[..., None]; f = gaussian_filter(rng.standard_normal((H, W)), (70, 3)); f /= f.std(); a *= (1 + .06 * f)[..., None]; save(name, a)
def lane():                         # 20 x 6.6 m: fields at night, by somebody who'd been told about them
    W, H = 3072, 1024; a = night((9, 14, 32), (54, 66, 84), H, W); r = random.Random(2); c = blur2(H // 4, W // 4, 26) * .6 + blur2(H // 4, W // 4, 8) * .3; c = zoom(np.clip(c, 0, 3), 4, order=1)[:H, :W]; a += c[..., None] * np.array((16, 19, 24)) * np.linspace(1, .4, H)[:, None, None]; im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)); D = ImageDraw.Draw(im)
    for _ in range(420): x, y, s = r.uniform(0, W), r.uniform(0, H * .55), r.choice((1, 1, 1.6, 2.4)); D.ellipse([x - s, y - s, x + s, y + s], fill=(190, 194, 186))
    def hill(y0, amp, col, seed):
        q = random.Random(seed); ph = [(q.uniform(1, 3), q.uniform(0, 6.3), q.uniform(.4, 1)) for _ in range(4)]; P = [(x, y0 - amp * sum(math.sin(x / W * 6.283 * round(f) + p) * k for f, p, k in ph) / 2) for x in range(0, W + 8, 8)]; D.polygon(P + [(W, H), (0, H)], fill=col); return P
    P = hill(690, 46, (24, 32, 40), 1)
    x, y = P[96]; D.rectangle([x - 26, y - 92, x + 26, y + 8], fill=(15, 20, 26)); D.polygon([(x - 30, y - 92), (x, y - 126), (x + 30, y - 92)], fill=(15, 20, 26)); D.rectangle([x + 26, y - 46, x + 118, y + 8], fill=(15, 20, 26)); D.rectangle([x + 60, y - 30, x + 68, y - 14], fill=(226, 168, 70))             # a church, one window lit
    P = hill(770, 34, (17, 24, 28), 4)
    for k in range(60): x, y = P[r.randrange(len(P))]; s = r.uniform(10, 34); D.ellipse([x - s, y - s * 1.2, x + s, y + 8], fill=(12, 18, 20))
    x, y = P[250]; D.ellipse([x - 5, y - 40, x + 5, y - 30], fill=(214, 40, 26)); D.polygon([(x - 34, y + 4), (x - 30, y - 30), (x - 6, y - 46), (x + 12, y - 40), (x + 10, y - 24), (x + 34, y - 22), (x + 40, y + 4)], fill=(6, 8, 10)); D.ellipse([x + 1, y - 40, x + 8, y - 33], fill=(226, 44, 28))                     # and one of him. Whoever it was had seen him
    hill(880, 26, (12, 17, 16), 6); im = im.filter(ImageFilter.GaussianBlur(1.6)); a = np.asarray(im, float); D = None; cloth(a, "Cloth_Lane")
def wood():                         # 24 x 8 m: trunks behind trunks. It isn't clear what's holding still between them
    W, H = 3072, 1024; a = night((34, 44, 44), (66, 76, 70), H, W); r = random.Random(7)
    for layer in range(5):
        im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)); D = ImageDraw.Draw(im); t = layer / 4; c = np.array((58, 68, 64)) * (1 - t) + np.array((12, 15, 14)) * t
        for _ in range(26 - layer * 2):
            x, w, lean = r.uniform(0, W), (5 + 26 * t) * r.uniform(.6, 1.3), r.uniform(-30, 30); k = tuple(int(v * r.uniform(.85, 1.15)) for v in c); D.polygon([(x - w * .55 + lean, 0), (x + w * .55 + lean, 0), (x + w, H), (x - w, H)], fill=k)
            for _ in range(r.randint(3, 8)): y, L, s = r.uniform(0, H * .72), r.uniform(20, 60 + 130 * t), r.choice((-1, 1)); X = x + lean * (1 - y / H); D.line([X, y, X + s * L, y - L * r.uniform(-.15, .5)], fill=k, width=max(1, int(w * .16)))
        if layer == 2: x, y = 2010, 960; k = (30, 34, 33); D.polygon([(x - 20, y), (x - 26, y - 230), (x - 44, y - 330), (x + 40, y - 336), (x + 26, y - 230), (x + 18, y)], fill=k); D.ellipse([x - 26, y - 424, x + 22, y - 350], fill=k); D.polygon([(x + 4, y - 404), (x + 112, y - 446), (x + 116, y - 356), (x + 4, y - 374)], fill=k); D.line([x - 40, y - 320, x - 84, y - 120], fill=k, width=13); D.line([x + 36, y - 326, x + 76, y - 110], fill=k, width=13)                    # him: the head's a horn
        a = np.asarray(im.filter(ImageFilter.GaussianBlur(3.2 - .5 * layer)), float); a = a * (1 - .10 * (1 - t)) + np.array((60, 70, 66)) * .10 * (1 - t)
    cloth(a, "Cloth_Wood")
def window():                       # 1.1 x 1.4 m: what's outside the farmhouse: a yard, painted
    n = 640; H = 820; a = night((44, 56, 78), (150, 112, 74), H, n); im = Image.fromarray(a.astype(np.uint8)); D = ImageDraw.Draw(im); D.polygon([(0, 520), (n, 470), (n, H), (0, H)], fill=(66, 58, 34)); D.polygon([(330, 500), (330, 330), (430, 250), (560, 330), (560, 480)], fill=(58, 24, 20)); D.rectangle([400, 390, 480, 484], fill=(12, 8, 8)); D.line([120, 520, 120, 240], fill=(30, 24, 20), width=12); [D.line([120, 300 + k * 30, 120 + s * (90 - k * 16), 230 + k * 20], fill=(30, 24, 20), width=5) for k in range(4) for s in (-1, 1)]; save("Window", np.asarray(im.filter(ImageFilter.GaussianBlur(2)), float) + rng.standard_normal((H, n, 1)) * 5)
def digits():                       # 0-9 in a row, and a blank: the vaults' plates
    W, H = 2816, 384; im = Image.new("RGB", (W, H), (206, 200, 178)); D = ImageDraw.Draw(im)
    for k in range(10): D.text((k * 256 + 128, 176), str(k), font=F(380, "Bold"), fill=(34, 30, 28), anchor="mm")
    save("Digits", np.asarray(im.filter(ImageFilter.GaussianBlur(.8)), float) + rng.standard_normal((H, W, 1)) * 4)
SIGNS = [("ACCESSIONS", "SIGN FOR EVERYTHING"), ("THE REGISTER", "A LAMP FOR EVERY DOOR"), ("THE STACK", "VAULTS 0 - 120"), ("DISPATCH", "THREE HOME BEFORE YOU GO"), ("READING ROOM", "SILENCE"), ("CARD INDEX", "NINE THOUSAND DRAWERS"), ("FEEDING", "ONE AT A TIME"), ("WEIGHING ROOM", "ONE PERSON WEIGHS ONE"),
         ("READ THE CARD", "THEN READ WHO SIGNED IT"), ("GUARDROOM", "COUNT YOURSELVES"), ("DO NOT WHISTLE", "VAULT 17"), ("PUT YOUR LAMP OUT", "VAULT 9"), ("STAFF ONLY", "IRON DOORS: THEY DON'T LIKE THEM"), ("NO BLEEDING", "VAULT 31"), ("QUIET", "HE HAS A HUNDRED EARS"), ("DON'T STAND STILL", "VAULT 5")]
def signs():                        # an atlas, 2 x 8 plates, each 4:1
    W = H = 2048; im = Image.new("RGB", (W, H)); D = ImageDraw.Draw(im); w, h = W // 2, H // 8
    for k, (a, b) in enumerate(SIGNS):
        x, y = (k % 2) * w, (k // 2) * h; warn = k in (10, 11, 13, 14, 15); bg, fg = ((150, 40, 28), (232, 222, 196)) if warn else ((34, 58, 48), (222, 206, 158)); D.rectangle([x, y, x + w, y + h], fill=bg); D.rectangle([x + 10, y + 10, x + w - 10, y + h - 10], outline=fg, width=5); s = 122
        while D.textlength(a, font=F(s, "Bold")) > w - 90: s -= 4
        D.text((x + w / 2, y + h * .40), a, font=F(s, "Bold"), fill=fg, anchor="mm"); s = 50
        while D.textlength(b, font=F(s)) > w - 90: s -= 2
        D.text((x + w / 2, y + h * .78), b, font=F(s), fill=fg, anchor="mm")
    save("Signs", np.asarray(im.filter(ImageFilter.GaussianBlur(.7)), float) + rng.standard_normal((H, W, 1)) * 3)
def board():                        # the register: 120 numbers with a hole for a lamp by each. 15 x 8
    W, H = 2400, 1280; im = Image.new("RGB", (W, H), (30, 46, 40)); D = ImageDraw.Draw(im); w, h = W // 15, H // 8
    for k in range(120): x, y = (k % 15) * w, (k // 15) * h; D.rectangle([x + 3, y + 3, x + w - 3, y + h - 3], outline=(66, 84, 72), width=2); D.text((x + w / 2, y + h * .30), str(k + 1), font=F(58), fill=(216, 202, 160), anchor="mm"); D.ellipse([x + w / 2 - 20, y + h * .72 - 20, x + w / 2 + 20, y + h * .72 + 20], fill=(10, 12, 11), outline=(140, 120, 70), width=4)
    save("Board", np.asarray(im.filter(ImageFilter.GaussianBlur(.6)), float) + rng.standard_normal((H, W, 1)) * 3)
def dial():                         # the scale: nought to four people
    n = 1024; im = Image.new("RGB", (n, n), (226, 218, 194)); D = ImageDraw.Draw(im); c = n / 2; D.ellipse([12, 12, n - 12, n - 12], outline=(40, 34, 30), width=16)
    for k in range(41): t = math.radians(-225 + 270 * k / 40); a, b = 440, 390 if k % 10 else 340; D.line([c + math.cos(t) * a, c + math.sin(t) * a, c + math.cos(t) * b, c + math.sin(t) * b], fill=(40, 34, 30), width=10 if k % 10 == 0 else 4)
    for k in range(5): t = math.radians(-225 + 270 * k / 4); D.text((c + math.cos(t) * 270, c + math.sin(t) * 270), str(k), font=F(120, "Bold"), fill=(40, 34, 30), anchor="mm")
    D.text((c, c + 330), "PERSONS", font=F(74), fill=(140, 34, 26), anchor="mm"); save("Dial", np.asarray(im.filter(ImageFilter.GaussianBlur(.7)), float) + fuzz(n, 1, 3) + fuzz(n, 60, 5))
def cards():                        # cards that fall out of drawers, and the ones on the doors: 4 x 2 of typing
    W, H = 2048, 1024; im = Image.new("RGB", (W, H), (224, 214, 184)); D = ImageDraw.Draw(im); r = random.Random(3)
    for k in range(8):
        x, y = (k % 4) * 512, (k // 4) * 512; t = r.uniform(.9, 1.03); D.rectangle([x, y, x + 512, y + 512], fill=(int(224 * t), int(212 * t), int(178 * t))); D.line([x, y + 96, x + 512, y + 96], fill=(170, 60, 50), width=4); D.text((x + 36, y + 50), ["VAULT 9", "VAULT 31", "VAULT 17", "VAULT 5", "VAULT 40", "Not found", "See under YOU", "Withdrawn"][k], font=F(62, "Bold"), fill=(36, 30, 40), anchor="lm")
        for i in range(7): D.line([x + 36, y + 150 + i * 42, x + 36 + r.uniform(260, 440), y + 150 + i * 42], fill=(70, 62, 66), width=9)
        P = [(x + 300 + i * 9, y + 462 + r.uniform(-22, 18)) for i in range(18)]; D.line(P, fill=(40, 44, 110), width=5)
    save("Cards", np.asarray(im.filter(ImageFilter.GaussianBlur(.8)), float) + rng.standard_normal((H, W, 1)) * 4)
if __name__ == "__main__":
    import sys
    A = [shutter, terrazzo, tile, tread, bark, litter, road, verge, drawers, files, lane, wood, window, digits, signs, board, dial, cards]
    for f in A:
        if len(sys.argv) < 2 or f.__name__ in sys.argv[1:]: f()
