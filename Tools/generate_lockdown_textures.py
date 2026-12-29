"""generate_lockdown_textures.py - what the first floor's made of -> Assets/Textures/Lockdown. Clean patterns that tile; the game's material puts the dirt on. Same tools as generate_archive_textures.py."""
import math, os, random, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy.ndimage import gaussian_filter, zoom
import generate_archive_textures as G
import lockdown_plan as P
HERE = os.path.dirname(os.path.abspath(__file__)); G.OUT = os.path.join(HERE, "..", "Assets", "Textures", "Lockdown"); os.makedirs(G.OUT, exist_ok=True); G.rng = np.random.default_rng(71)
F, blur, blur2, fuzz, save, base = G.F, G.blur, G.blur2, G.fuzz, G.save, G.base
soft = lambda im, s=.7: np.asarray(im.filter(ImageFilter.GaussianBlur(s)), float)

def slab():                         # 4 m: floated concrete in 2 m bays, cracked, driven on
    n = 1800; h = n // 2; y, x = np.mgrid[0:n, 0:n]; r = G.rng.uniform(-1, 1, (2, 2)); a = base(n, (128, 125, 117)); a += (r[y // h, x // h] * 6 + blur(n, 60) * 6 + blur(n, 9) * 3.2 + blur(n, 1) * 2.6)[..., None]; e = np.minimum(np.minimum(x % h, h - x % h), np.minimum(y % h, h - y % h)); a -= (np.exp(-(e / 4.) ** 2) * 80)[..., None]; a -= (np.exp(-(e / 26.) ** 2) * 10)[..., None]
    im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)); D = ImageDraw.Draw(im); q = random.Random(4)
    for _ in range(9):
        X, Y, t = q.uniform(60, n - 60), q.uniform(60, n - 60), q.uniform(0, 6.3)
        for _ in range(q.randint(20, 60)):
            t += q.gauss(0, .35); u, v = X + math.cos(t) * 13, Y + math.sin(t) * 13
            if not (6 < u < n - 6 and 6 < v < n - 6): break
            D.line([X, Y, u, v], fill=(62, 60, 55), width=q.choice((1, 2, 2, 3))); X, Y = u, v
    a = soft(im, .6); s = np.zeros((n, n))
    for _ in range(26): cx, cy, w = q.uniform(0, n), q.uniform(0, n), q.uniform(8, 60); s += np.exp(-(np.hypot((x - cx + h) % n - h, (y - cy + h) % n - h) / w) ** 2) * q.uniform(.2, .6)
    save("Slab", a * (1 - .45 * np.clip(s, 0, 1))[..., None])
def block():                        # 1.2 m: blockwork, 40 x 20 cm, painted over more than once
    n = 1440; w, h = n // 3, n // 6; y, x = np.mgrid[0:n, 0:n]; row = y // h; xx = (x + (row % 2) * w // 2) % n; a = base(n, (178, 176, 164)); r = G.rng.uniform(-1, 1, (6, 3)); a += (r[row, xx // w] * 5 + blur(n, 40) * 3)[..., None]; ex = np.minimum(xx % w, w - xx % w); ey = np.minimum(y % h, h - y % h); e = np.minimum(ex, ey); a -= (np.exp(-(e / 7.) ** 2) * 34)[..., None]; a += (np.exp(-((e - 11) / 3.) ** 2) * 9)[..., None]
    p = blur(n, 2.2); a -= (np.clip(p, 1.5, 4) - 1.5)[..., None] * 26; save("Block", a + fuzz(n, 1, 2.6))
def slat():                         # .6 m: a roller shutter's slats, 6 of them, each a shallow curve
    n = 960; h = n // 6; y, x = np.mgrid[0:n, 0:n]; t = (y % h) / h; k = .60 + .42 * np.sin(np.pi * np.clip(t * 1.10, 0, 1)) ** .7; k = np.where(t > .93, .22, k); k = np.where((t > .86) & (t <= .93), .95, k); a = base(n, (150, 152, 150)) * k[..., None]; save("Slat", a + fuzz(n, 1, 2.) + (gaussian_filter(G.rng.standard_normal((n, n)), (.6, 30), mode="wrap") * 30)[..., None])
def lawn():                         # 1 m: plastic grass, close up: every blade the same green, and the backing where it's worn
    n = 1400; im = Image.new("RGB", (n, n), (20, 34, 14)); D = ImageDraw.Draw(im); r = random.Random(3); C = [(58, 106, 36), (72, 122, 44), (46, 88, 30), (92, 134, 58), (64, 112, 40)]
    for k in range(26000):
        x, y, t, L = r.uniform(0, n), r.uniform(0, n), r.uniform(0, 6.3), r.uniform(14, 34); c = tuple(int(v * (.42 + .62 * k / 26000)) for v in r.choice(C))
        for i in (-n, 0, n):
            for j in (-n, 0, n):
                if -40 < x + i < n + 40 and -40 < y + j < n + 40: D.line([x + i, y + j, x + i + math.cos(t) * L, y + j + math.sin(t) * L], fill=c, width=r.choice((2, 3, 4)))
    save("Lawn", soft(im, .5) + fuzz(n, 40, 5))
def foamwall():                     # .5 m: what they line a room with so it can't answer back
    n = 800; y, x = np.mgrid[0:n, 0:n]; k = 5; s = n // k; u, v = (x % s) / s * 2 - 1, (y % s) / s * 2 - 1; alt = ((x // s + y // s) % 2) == 0; t = np.where(alt, u, v); a = base(n, (58, 56, 58)) * (.45 + .75 * (1 - np.abs(((t * 1.5 + 1.5) % 1) * 2 - 1)))[..., None]; save("Foam", a + fuzz(n, 1, 3))

def sky():                          # 54 x 8.4 m, and round again: a fine day, by somebody who hadn't had one for a while
    W, H = 6144, 956; y, x = np.mgrid[0:H, 0:W]; t = (y / H)[..., None]; a = np.array((58, 122, 196.)) * (1 - t) + np.array((164, 202, 218.)) * t; c = sum(blur2(H // 4, W // 4, s) * k for s, k in ((44, .60), (20, .34), (9, .2), (4, .1))); c = zoom(np.roll(c, 0, 1), 4, order=1)[:H, :W]
    c = np.clip((c - .55 + .25 * (1 - y / H)) * 2.2, 0, 1); c = np.round(c * 4) / 4 * .7 + c * .3; under = np.clip(np.roll(c, -26, 0) - c, 0, 1); a = a * (1 - c[..., None]) + np.array((240, 236, 222.)) * c[..., None]; a -= under[..., None] * np.array((52, 44, 26.))
    im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)); D = ImageDraw.Draw(im); q = random.Random(9)
    def hill(y0, amp, col, seed):
        r = random.Random(seed); ph = [(r.randint(2, 7), r.uniform(0, 6.3), r.uniform(.4, 1)) for _ in range(5)]; L = [(X, y0 - amp * sum(math.sin(X / W * 6.2832 * f + p) * k for f, p, k in ph) / 2.4) for X in range(0, W + 8, 8)]; D.polygon(L + [(W, H), (0, H)], fill=col); return L
    def tree(X, Y, s, col): D.rectangle([X - s * .06, Y - s * .3, X + s * .06, Y + 3], fill=(74, 58, 40)); [D.ellipse([X + math.cos(u) * s * .28 - s * k, Y - s * .55 + math.sin(u) * s * .20 - s * k, X + math.cos(u) * s * .28 + s * k, Y - s * .55 + math.sin(u) * s * .2 + s * k], fill=tuple(int(v * m) for v in col)) for u, k, m in ((2.4, .30, .74), (.8, .30, .74), (4., .28, 1.), (5.4, .26, 1.1), (4.8, .2, 1.2))]
    hill(650, 40, (130, 164, 158), 1); L = hill(700, 40, (112, 154, 112), 2)
    for _ in range(46): X, Y = L[q.randrange(len(L))]; tree(X, Y, q.uniform(18, 34), (74, 116, 78))
    L = hill(770, 36, (98, 146, 74), 3)
    for X0 in range(300, W, 730): D.line([(X0 + 60 * math.sin(k / 9.), 700 + k * 6) for k in range(44)], fill=(84, 124, 62), width=4)              # hedges
    for _ in range(26): X, Y = L[q.randrange(len(L))]; tree(X, Y + q.uniform(0, 26), q.uniform(44, 84), (66, 112, 56))
    X, Y = L[96]; D.polygon([(X - 74, Y + 16), (X - 74, Y - 48), (X, Y - 92), (X + 74, Y - 48), (X + 74, Y + 16)], fill=(214, 196, 164)); D.polygon([(X - 90, Y - 44), (X, Y - 104), (X + 90, Y - 44)], fill=(150, 84, 60)); [D.rectangle([X + u, Y - 34, X + u + 26, Y - 8], fill=(70, 92, 104)) for u in (-52, 24)]; D.rectangle([X - 12, Y - 22, X + 12, Y + 16], fill=(92, 60, 40)); D.rectangle([X + 40, Y - 116, X + 56, Y - 66], fill=(170, 110, 84))     # home
    X, Y = L[470]; D.rectangle([X - 26, Y - 96, X + 26, Y + 14], fill=(196, 190, 176)); D.polygon([(X - 32, Y - 94), (X, Y - 168), (X + 32, Y - 94)], fill=(110, 112, 120)); D.rectangle([X + 26, Y - 44, X + 120, Y + 14], fill=(204, 198, 182)); D.polygon([(X + 26, Y - 44), (X + 74, Y - 72), (X + 124, Y - 44)], fill=(120, 116, 118))
    for _ in range(60): X, Y = L[q.randrange(len(L))]; Y += q.uniform(14, 60); D.ellipse([X - 9, Y - 6, X + 9, Y + 5], fill=(226, 222, 206)); D.ellipse([X + 6, Y - 7, X + 13, Y], fill=(60, 54, 50))                                                                                                                                                   # sheep. One of them's looking
    hill(850, 26, (84, 138, 58), 5); im = im.filter(ImageFilter.GaussianBlur(1.1)); a = np.asarray(im, float); st = gaussian_filter(G.rng.standard_normal((H, W)), (2.2, 9)); a *= (1 + .035 * st / st.std())[..., None]                          # brush strokes
    m = zoom(np.clip(blur2(H // 4, W // 4, 16) + .5 * blur2(H // 4, W // 4, 5), 0, 4), 4, order=1)[:H, :W]; e = m > 2.05; edge = np.clip((m - 1.95) / .1, 0, 1); board = np.array((158, 138, 104.)) + (gaussian_filter(G.rng.standard_normal((H, W)), (1, 40)) * 160)[..., None] * .5
    a = a * (1 - edge[..., None]) + board * edge[..., None]; a -= (np.clip(np.roll(edge, 3, 0) - edge, 0, 1) * 70)[..., None]; s = W / 27.; a *= (1 - .55 * np.exp(-((((x + s / 2) % s) - s / 2) / 2.6) ** 2))[..., None]; save("Sky", a)                       # it's come off in places; a seam every 2 m
def man():                          # 4 across: a man in a field, further off or nearer. Painted. The rest's cut away by its own mesh
    n = 512; im = Image.new("RGB", (n * 4, n * 2), (98, 146, 74)); D = ImageDraw.Draw(im); r = random.Random(2)
    for k in range(4):
        X = n * k + n / 2; c = (30, 32, 34); D.polygon([(X - 74, 1000), (X - 80, 640), (X - 104, 420), (X - 86, 270), (X - 40, 236), (X + 40, 236), (X + 86, 270), (X + 104, 420), (X + 80, 640), (X + 74, 1000), (X + 12, 1000), (X, 660), (X - 12, 1000)], fill=c); D.ellipse([X - 50, 90, X + 50, 226], fill=(196, 168, 146)); [D.line([X + s * 84, 290, X + s * 112, 470, X + s * (104 - 6 * k), 650], fill=c, width=40) for s in (-1, 1)]; D.rectangle([X - 20, 210, X + 20, 246], fill=(186, 158, 136))
        if k: [D.ellipse([X + s * 20 - 5 - k * 2, 142 - k * 2, X + s * 20 + 5 + k * 2, 152 + k * 2], fill=(20, 16, 16)) for s in (-1, 1)]
        if k > 1: D.ellipse([X - 10 - 5 * k, 172 - 2 * k, X + 10 + 5 * k, 188 + 9 * k], fill=(24, 12, 12))
    a = soft(im, 2.4); s = gaussian_filter(G.rng.standard_normal((n * 2, n * 4)), (3, 8)); save("Man", a * (1 + .05 * s / s.std())[..., None])

SIGNS = [("LOCKDOWN", "NOBODY OUT"), ("GARDEN", "TEN MINUTES EACH"), ("MAIN ROAD", "KEEP LEFT"), ("EXCHANGE", "LET IT RING"), ("CONTROL", "TWO KEYS, TWO PEOPLE"), ("QUARANTINE", "DON'T TOUCH HIM"), ("TANNOY", "HE'S LISTENING"), ("BARRACKS", "VISORS DOWN"), ("NUMBERS", "IF IT'S YOURS, RUN"), ("ARMOURY", "SIGN FOR EVERY ROUND"), ("STORES", "WOOD, WIRE, NAILS"), ("TURBINES", "LOOK UP"), ("THE LOCK", "FOUR MINUTES"), ("GALLERY", "DON'T STAND WHERE THEY'RE LOOKING"), ("PORCH", "DON'T ANSWER THE DOOR"), ("STAFF ONLY", "BEHIND THE SKY")]
def signs():
    W = H = 2048; im = Image.new("RGB", (W, H)); D = ImageDraw.Draw(im); w, h = W // 2, H // 8
    for k, (a, b) in enumerate(SIGNS):
        x, y = (k % 2) * w, (k // 2) * h; bg, fg = ((150, 40, 28), (236, 226, 200)) if k in (0, 5, 8, 11, 13, 14) else ((198, 158, 46), (26, 24, 20)); D.rectangle([x, y, x + w, y + h], fill=bg); D.rectangle([x + 10, y + 10, x + w - 10, y + h - 10], outline=fg, width=6); s = 128
        while D.textlength(a, font=F(s, "Bold")) > w - 90: s -= 4
        D.text((x + w / 2, y + h * .40), a, font=F(s, "Bold"), fill=fg, anchor="mm"); s = 52
        while D.textlength(b, font=F(s)) > w - 90: s -= 2
        D.text((x + w / 2, y + h * .78), b, font=F(s), fill=fg, anchor="mm")
    save("Signs", soft(im) + G.rng.standard_normal((H, W, 1)) * 3)
def plan():                         # 6 x 4 m: the floor, on Control's wall. Lit from behind
    S = 20; W, H = 104 * S, 60 * S; im = Image.new("RGB", (W, H), (8, 22, 20)); D = ImageDraw.Draw(im); X, Y = (lambda x: (x + 2) * S), (lambda y: (65 - y) * S); g = (110, 214, 176); [D.line([k, 0, k, H], fill=(12, 34, 30)) for k in range(0, W, S * 2)]; [D.line([0, k, W, k], fill=(12, 34, 30)) for k in range(0, H, S * 2)]
    for r, (x, y, w, d, h, l, n) in P.ROOMS.items():
        D.rectangle([X(x), Y(y + d), X(x + w), Y(y)], outline=g, width=5, fill=(16, 52, 46) if r != "lock" else (74, 26, 16))
        if l: D.text((X(x + w / 2), Y(y + d / 2)), l.upper().replace("THE ", ""), font=F(26 if w > 9 else 20, "Bold"), fill=(196, 240, 220), anchor="mm")
    for d in P.DOORS: a, b, c, e = P.hole(d); D.line([X(a), Y(b), X(c), Y(e)], fill=(240, 196, 90), width=9)
    D.line([X(100), Y(30), X(100), Y(38)], fill=(255, 70, 40), width=14); D.text((X(97), Y(34)), "OUT", font=F(30, "Bold"), fill=(255, 110, 80), anchor="mm"); D.text((X(1), Y(8.5)), "FLOOR 1   LOCKDOWN", font=F(54, "Bold"), fill=g, anchor="lm"); save("Plan", soft(im, .8))
def screens():                      # 4 x 2: what the cameras see
    w, h = 512, 384; im = np.zeros((h * 2, w * 4, 3)); q = random.Random(5)
    for k in range(8):
        t = Image.new("L", (w, h), 26); D = ImageDraw.Draw(t); vx, vy = w / 2 + q.uniform(-60, 60), h * .42; b = [(vx - 70, vy - 46), (vx + 70, vy - 46), (vx + 70, vy + 50), (vx - 70, vy + 50)]; D.polygon([(0, 0), (w, 0), b[1], b[0]], fill=34); D.polygon([(0, h), (w, h), b[2], b[3]], fill=92); D.polygon([(0, 0), b[0], b[3], (0, h)], fill=58); D.polygon([(w, 0), b[1], b[2], (w, h)], fill=70); D.polygon(b, fill=16 if k % 2 else 44)
        for m in range(4): u = (m + .5) / 4; D.ellipse([vx + (w / 2 - vx) * u * .4 - 30 * u - 4, 8 + (vy - 60) * (1 - u), vx + 30 * u + 4, 18 + (vy - 60) * (1 - u) + 8 * u], fill=230)
        if k in (1, 4, 6): s = (1.0, .5, 1.7)[(1, 4, 6).index(k)]; X, Y = vx + (20, -46, 90)[(1, 4, 6).index(k)], vy + 50 + 90 * s; D.polygon([(X - 16 * s, Y), (X - 22 * s, Y - 92 * s), (X + 22 * s, Y - 92 * s), (X + 16 * s, Y)], fill=8); D.ellipse([X - 11 * s, Y - 122 * s, X + 11 * s, Y - 92 * s], fill=8 if k != 6 else 200)
        a = soft(t.convert("RGB"), 1.6); a = a * (.75 + .25 * (np.arange(h) % 4 < 2))[:, None, None] + G.rng.standard_normal((h, w, 1)) * (13 if k != 3 else 70); r = np.hypot((np.arange(w) - w / 2) / w, ((np.arange(h) - h / 2) / h)[:, None]); a *= np.clip(1.25 - 1.3 * r, 0, 1)[..., None] * np.array((.62, 1., .84))
        t = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)); ImageDraw.Draw(t).text((22, h - 46), ["GARDEN", "ROAD W", "TURBINE", "NO SIGNAL", "GALLERY", "EXCHANGE", "PORCH", "THE LOCK"][k], font=F(34, "Bold"), fill=(170, 255, 214)); im[(k // 4) * h:(k // 4 + 1) * h, (k % 4) * w:(k % 4 + 1) * w] = np.asarray(t)
    save("Screens", im)
def chalk():                        # 3 x 1.6 m: the Wardens have been taking notes
    W, H = 2048, 1092; im = Image.new("RGB", (W, H), (26, 36, 32)); D = ImageDraw.Draw(im); c = (206, 210, 200); r = random.Random(8); D.text((W / 2, 80), "WHAT IT DOES", font=F(104, "Bold"), fill=c, anchor="mm"); D.line([560, 142, 1490, 136], fill=c, width=6)
    for k, (s, n) in enumerate((("goes for the head", 14), ("runs left", 9), ("hides, then comes back", 6), ("takes an arm to hit with", 11), ("eats", 5), ("looks at the wrong door first", 7))):
        y = 230 + k * 118; D.text((90, y), s, font=F(72), fill=c, anchor="lm")
        for m in range(n):
            x = 1010 + m * 26 + (m // 5) * 40
            if m % 5 == 4: D.line([x - 112, y + 26, x + 6, y - 26], fill=c, width=6)
            else: D.line([x + r.uniform(-3, 3), y - 30, x + r.uniform(-3, 3), y + 30], fill=c, width=6)
    D.ellipse([1690, 330, 1790, 450], outline=c, width=6); D.line([1740, 450, 1740, 700], fill=c, width=6); D.line([1740, 520, 1650, 610], fill=c, width=6); D.line([1740, 700, 1680, 860], fill=c, width=6); D.line([1740, 700, 1800, 860], fill=c, width=6); [D.line([1740 + s * 60, 520 - s * 50, 1740 + s * 110 + 40, 520 + s * 50], fill=(196, 70, 52), width=9) for s in (-1, 1)]; D.text((1740, 940), "no arm", font=F(60), fill=(196, 70, 52), anchor="mm")
    a = soft(im, 1.4); d = np.clip(blur2(H, W, 30), 0, 3)[..., None]; g = G.rng.standard_normal((H, W)); a = np.where((a.max(2) > 90)[..., None], a * np.clip(.86 + .22 * g, .3, 1.1)[..., None], a) + d * 7; save("Chalk", a)
def orders():                       # 4 across: papers. Who's who, the code's page, the order, and a drawing
    w, h = 512, 724; im = Image.new("RGB", (w * 4, h), (214, 204, 176)); D = ImageDraw.Draw(im); r = random.Random(3); T = [("STANDING ORDERS", ["1  Nobody out.", "2  Nobody in.", "3  If it asks nicely,", "    it isn't one of us.", "4  See 1."]), ("THE LOCK", ["Power.", "A code: ask Numbers.", "An order: two keys.", "", "Four minutes.", "It hears all of it."]), ("CALLS", ["If it's you on the line,", "do what you didn't.", "", "If it's Mother,", "hang up."]), ("ROTA", ["Mon  Hale, Ince", "Tue  Hale, Ince", "Wed  Hale", "Thu  Hale, someone", "Fri  someone"])]
    for k, (t, L) in enumerate(T): x = k * w; D.text((x + w / 2, 70), t, font=F(50, "Bold"), fill=(120, 34, 26), anchor="mm"); D.line([x + 50, 108, x + w - 50, 108], fill=(120, 34, 26), width=4); [D.text((x + 46, 170 + 62 * i), s, font=F(43), fill=(44, 38, 40), anchor="lm") for i, s in enumerate(L)]
    save("Orders", soft(im, .6) + fuzz(2048, 30, 6)[:h] + fuzz(2048, 1, 3)[:h])
def frost():                        # 2 across, 1.6 x 1.4 m each: the windows by the front door. Obscured glass, night behind it, and whoever's been leaning on it from outside. Linear light
    n = 1024; v, u = (np.mgrid[0:n, 0:n] + .5) / n; q = random.Random(12); rng = G.rng; out = np.zeros((n, 2 * n, 3))
    def ink(draw, s): im = Image.new("L", (n, n), 0); draw(ImageDraw.Draw(im)); return gaussian_filter(np.asarray(im, float) / 255, s)
    def hand(D, cx, cy, s, t, m):   # what of a hand touches: the heel, the pads. The fingers are longer than they ought to be
        def at(x, y): x *= m; return cx * n + s * (x * math.cos(t) - y * math.sin(t)), cy * n + s * (x * math.sin(t) + y * math.cos(t))
        def pad(x, y, a, b, w):     # an oval at x, y, a wide and b long, turned w
            P = [at(x + a * math.cos(k * .26) * math.cos(w) - b * math.sin(k * .26) * math.sin(w), y + a * math.cos(k * .26) * math.sin(w) + b * math.sin(k * .26) * math.cos(w)) for k in range(25)]; D.polygon(P, fill=255)
        pad(-19, 25, 18, 29, .30); pad(19, 23, 17, 31, -.12); pad(2, 44, 24, 11, 0); pad(-23, -14, 14, 12, 0); pad(-5, -20, 14, 12, 0); pad(13, -17, 13, 12, 0); pad(28, -8, 11, 12, .3)
        for x, a, L in ((-26, -.14, 1.), (-7, -.03, 1.14), (13, .08, 1.08), (31, .22, .86)):
            for d, b, w in ((28, 17, 9.4), (60, 15, 8.8), (90, 13, 9.2)): d *= L; pad(x + math.sin(a) * d, -20 - math.cos(a) * d, w, b * L, a)
        for d, b in ((14, 12), (38, 13)): pad(-37 - d * .72, 12 - d * .70, 10, b + 2, -.80)
    for k in (0, 1):
        sky = .34 + .50 * (1 - v) + .22 * np.exp(-(((u - (.2 if k else .85)) / .35) ** 2 + ((v - .55) / .30) ** 2)); r = random.Random(5 + k)
        hedge = ink(lambda D: (D.rectangle([0, n * .76, n, n], fill=235), [D.ellipse([x - 70, n * r.uniform(.68, .76), x + 70, n], fill=235) for x in range(0, n + 60, 60)], [D.rectangle([n * x, n * .60, n * (x + .035), n], fill=255) for x in ((.30, .62) if k == 0 else (.10,))]), 26)
        L = sky * (1 - .66 * hedge); g = gaussian_filter(rng.standard_normal((n, n)), 3.2); g /= g.std(); f = gaussian_filter(rng.standard_normal((n, n)), .9); f /= f.std(); L *= 1 + .085 * g + .035 * f                   # the glass is all little lumps
        wet = np.clip(.55 + .9 * (v - .25), 0, 1) * (1 + .25 * gaussian_filter(rng.standard_normal((n, n)), 60) / .0045 * .3); L *= 1 + .16 * wet                                                                        # breathed on, more so lower down
        def drips(D):
            for _ in range(34):
                x, y, w = r.uniform(0, n), r.uniform(-.1, .75) * n, r.choice((2, 3, 3, 4)); e = y + r.uniform(60, 420)
                while y < e: x2 = x + r.gauss(0, 1.5); D.line([x, y, x2, y + 9], fill=210, width=w); x, y = x2, y + 9
                D.ellipse([x - w - 1, y - w - 1, x + w + 1, y + w + 3], fill=255)
        L *= 1 - .38 * ink(drips, 1.1)
        if k == 0: marks = lambda D: (hand(D, .70, .30, 1.45, .10, 1), hand(D, .27, .66, 1.30, -.32, -1)); drag = lambda D: [D.line([n * (.66 + .030 * j), n * .22, n * (.655 + .032 * j), n * (.74 + .03 * math.sin(j * 2))], fill=150, width=17) for j in range(4)]
        else:                       # both hands, and a face between them
            marks = lambda D: (hand(D, .20, .47, 1.42, -.10, -1), hand(D, .73, .45, 1.42, .12, 1), D.ellipse([n * .395, n * .215, n * .535, n * .295], fill=255), D.ellipse([n * .455, n * .28, n * .475, n * .36], fill=235), D.ellipse([n * .443, n * .335, n * .487, n * .395], fill=255), D.ellipse([n * .405, n * .335, n * .437, n * .40], fill=215), D.ellipse([n * .493, n * .335, n * .525, n * .40], fill=215), D.ellipse([n * .422, n * .437, n * .508, n * .463], fill=255), D.ellipse([n * .428, n * .466, n * .502, n * .497], fill=255), D.ellipse([n * .433, n * .52, n * .497, n * .565], fill=235)); drag = lambda D: D.ellipse([n * .36, n * .44, n * .57, n * .64], fill=120)
        t = np.clip((ink(marks, 4) + .10 * g - .40) / .22, 0, 1); m = t * t * (3 - 2 * t) * np.clip(.78 + .16 * g, .3, 1); L = L * (1 - .58 * m) * (1 - .34 * ink(drag, 6)) + (.10 * ink(drag, 20) if k else 0); out[:, k * n:(k + 1) * n] = np.clip(L, 0, 1.2)[..., None] * np.array((.44, .58, .82))
    out = np.clip(out, 0, 1); save("Frost", np.where(out < .0031308, out * 12.92, 1.055 * np.maximum(out, 1e-9) ** (1 / 2.4) - .055) * 255)

if __name__ == "__main__":
    A = [slab, block, slat, lawn, foamwall, sky, man, signs, plan, screens, chalk, orders, frost]
    for f in A:
        if len(sys.argv) < 2 or f.__name__ in sys.argv[1:]: f()
