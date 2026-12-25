"""generate_hospital_textures.py - the pictures in the hospital: X-ray films, the swab count board, the monitor, bare footprints.
All drawn here, nothing copied. Run: python3 Tools/generate_hospital_textures.py   (numpy, scipy, opencv, pillow) -> Assets/Textures/Hospital"""
import os, math
import numpy as np, cv2
from scipy import ndimage
from PIL import Image
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Assets", "Textures", "Hospital"); os.makedirs(OUT, exist_ok=True)

def noise(rng, h, w, s, k=1):
    """smooth noise, about -1..1"""
    q = max(1, int(s / 4)); n = cv2.resize(rng.standard_normal((h // q + 9, w // q + 9)).astype(np.float32), None, fx=q, fy=q, interpolation=cv2.INTER_CUBIC)[:h, :w]; n = cv2.GaussianBlur(n, (0, 0), max(s / 2, .6)); return n / (np.abs(n).max() + 1e-6)
def save(name, a): a = np.clip(a, 0, 1); Image.fromarray((a * 255 + .5).astype(np.uint8)).save(os.path.join(OUT, name + ".png")); print("  ", name, a.shape)

def text(h, w, t, p, z, th, font=cv2.FONT_HERSHEY_SIMPLEX): q = np.zeros((h, w), np.uint8); cv2.putText(q, t, p, font, z, 255, th, cv2.LINE_AA); return q.astype(np.float32) / 255

class Film:
    """What the beam lost on its way through, added up; then turned into a film: more in the way = brighter."""
    def __init__(s, w, h, seed): s.w, s.h, s.r = w, h, np.random.default_rng(seed); s.A = np.zeros((h, w), np.float32)
    def tube(s, P, R, k=1., hollow=.70, wob=.05):
        """a bone along P (px) with radii R: round, a hard shell round a spongy middle"""
        P = np.array(P, float); R = np.array(R, float); n = max(12, int(np.linalg.norm(np.diff(P, axis=0), axis=1).sum() / min(5, max(R) * .5))); u = np.linspace(0, 1, n); t0 = np.linspace(0, 1, len(P)); t1 = np.linspace(0, 1, len(R))
        from scipy.interpolate import PchipInterpolator as I
        X = np.stack([I(t0, P[:, 0])(u), I(t0, P[:, 1])(u)], 1); Q = I(t1, R)(u) * (1 + wob * ndimage.gaussian_filter1d(s.r.standard_normal(n), 3) * 1.8); m = Q.max() + 4
        x0, y0 = np.floor(np.maximum(X.min(0) - m, 0)).astype(int); x1, y1 = np.ceil(np.minimum(X.max(0) + m, (s.w, s.h))).astype(int)
        if x1 <= x0 or y1 <= y0: return
        yy, xx = np.mgrid[y0:y1, x0:x1].astype(np.float32); best = np.full(xx.shape, 1e9, np.float32); rad = np.ones(xx.shape, np.float32)
        for (a, b), q in zip(X, Q): d = (xx - a) ** 2 + (yy - b) ** 2 - q * q; k2 = d < best; best[k2] = d[k2]; rad[k2] = q
        path = 2 * np.sqrt(np.maximum(-best, 0)); inner = 2 * np.sqrt(np.maximum(hollow * hollow * rad * rad - (best + rad * rad), 0)); s.A[y0:y1, x0:x1] = np.maximum(s.A[y0:y1, x0:x1] * .0, s.A[y0:y1, x0:x1] + k * (path - .72 * inner))
    def blob(s, c, r, k, a=0, soft=.35):
        yy, xx = np.mgrid[0:s.h, 0:s.w].astype(np.float32); x, y = xx - c[0], yy - c[1]; u, v = (x * math.cos(a) + y * math.sin(a)) / r[0], (-x * math.sin(a) + y * math.cos(a)) / r[1]; s.A += k * np.clip((1 - u * u - v * v) / soft, 0, 1).astype(np.float32) ** .8
    def finish(s, mark, blur=1.1):
        r = s.r; A = cv2.GaussianBlur(s.A, (0, 0), blur); A *= 1 + .06 * noise(r, s.h, s.w, 7) + .05 * noise(r, s.h, s.w, 3); g = 1 - np.exp(-A / 62.); g += .012 * r.standard_normal(g.shape) + .02 * noise(r, s.h, s.w, 160); g = np.clip(g, 0, 1) ** 1.05
        yy, xx = np.mgrid[0:s.h, 0:s.w].astype(np.float32); g[(xx < 14) | (yy < 14) | (xx > s.w - 15) | (yy > s.h - 15)] *= .25                    # the unexposed... collimator edge
        for k, (t, p, z) in enumerate(mark): g = np.maximum(g, .86 * text(s.h, s.w, t, p, z, 2, cv2.FONT_HERSHEY_DUPLEX))
        for _ in range(26): p = r.uniform(0, 1, 2) * (s.w, s.h); a = r.uniform(0, 6.3); q = p + r.uniform(20, 160) * np.array((math.cos(a), math.sin(a))); l = np.zeros_like(g); cv2.line(l, tuple(int(v) for v in p), tuple(int(v) for v in q), 1., 1, cv2.LINE_AA); g += l * r.uniform(-.10, .07)
        return np.clip(g, 0, 1)

def chest(w, h):
    f = Film(w, h, 4); cx = w * .5; f.A += 13                               # flesh
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32); f.A += 22 * np.clip(np.abs((xx - cx) / (w * .5)) - .62, 0, 1) * 2.2 + 34 * np.clip((yy / h - .74) * 3, 0, 1)          # the sides, the belly
    for sg, k in ((-1, 1.), (1, 1.)): f.blob((cx + sg * w * .215, h * .42), (w * .165, h * .30), -9.5, sg * .10, .45)      # lungs are air
    f.blob((cx + w * .07, h * .57), (w * .17, h * .135), 21, .55, .5)                                                   # the heart
    f.blob((cx - w * .155, h * .43), (w * .105, h * .085), 19, -.5, .5)                                                 # and the other one
    for k in range(17): y = h * (.05 + .055 * k); q = 25 + 1.1 * k; f.blob((cx + 3 * math.sin(k), y), (q, h * .021), 13, 0, .3); f.blob((cx, y + h * .012), (6, 13), 9, 0, .5); f.tube([(cx - q - 11, y + 3), (cx - q + 5, y)], (6, 5), .7); f.tube([(cx + q - 5, y), (cx + q + 11, y + 3)], (5, 6), .7)
    for sg in (-1, 1):
        for k in range(15):                                                 # ribs: too many of them, and some have been broken and grown back thick
            y = h * (.085 + .046 * k); W = w * (.17 + .235 * min(1, (k + .8) / 6.5) ** .75); d = h * (.045 + .0105 * k); P = [(cx + sg * 30, y), (cx + sg * W * .55, y - h * .012), (cx + sg * W * .93, y + d * .55), (cx + sg * W, y + d * 1.15)]; f.tube(P, (7, 8.5, 8.5, 7.5), .92)
            f.tube([(cx + sg * W, y + d * 1.15), (cx + sg * W * .86, y + d * 2.0), (cx + sg * W * .52, y + d * 2.55)], (7.5, 8.5, 7.5), .62)
            if (k * 7 + (sg > 0) * 3) % 5 in (1, 3) and k > 1: t = .35 + .1 * (k % 4); c = (cx + sg * W * (.55 + .38 * t), y + d * .55 * t * 1.1 - 3); f.blob(c, (19, 14), 21, .4 * sg, .8)
            if k in (6, 9) and sg < 0: f.tube([P[1], (cx + sg * W * .72, y + h * .035), (cx + sg * W * .90, y + h * .068)], (6, 5, 5), .9)      # one has forked
        f.tube([(cx + sg * 34, h * .135), (cx + sg * w * .16, h * .085), (cx + sg * w * .30, h * .075), (cx + sg * w * .42, h * .055)], (13, 10, 11, 12), .9)     # collarbone
        f.tube([(cx + sg * w * .28, h * .08), (cx + sg * w * .40, h * .13), (cx + sg * w * .36, h * .33)], (8, 11, 7), .8); f.blob((cx + sg * w * .345, h * .20), (w * .06, h * .12), 6, sg * -.25, .3)            # shoulder blade
        f.blob((cx + sg * w * .465, h * .115), (42, 44), 33, 0, .5); f.tube([(cx + sg * w * .47, h * .13), (cx + sg * w * .49, h * .40)], (30, 21), .75)
    for k in range(6): y = h * (.20 + .062 * k); f.tube([(cx - 13, y - 5), (cx + 12, y + 5), (cx + 15, y - 7), (cx - 12, y + 7)], (1.8, 1.8), 26, 0, 0)                 # the breastbone, wired shut
    C = lambda x, y: (cx + w * .235 + 1.15 * (x * math.cos(-.62) - y * math.sin(-.62)), h * .655 + 1.15 * (x * math.sin(-.62) + y * math.cos(-.62)))      # clamp number eleven
    for sg in (-1, 1): f.tube([C(62, -sg * 1), C(24, -sg * 4), C(0, 0), C(-70, sg * 13), C(-92, sg * 17)], (2.2, 4.2, 5., 3.6, 3.4), 9, 0, 0); f.tube([C(-107 + 15 * math.cos(t), sg * 20 + 13 * math.sin(t)) for t in np.linspace(0, 2 * math.pi, 14)], (3.1, 3.1), 9, 0, 0)
    f.blob(C(0, 0), (7, 7), 30, 0, .2); f.tube([C(-74, -9), C(-74, 9)], (2.6, 2.6), 10, 0, 0)
    return f.finish([("L", (w - 86, 74), 1.5), ("19", (40, 74), 1.3)], 1.3)

def hand(w, h):
    """a left hand and wrist. A second, smaller one is coming out of the side of the first"""
    f = Film(w, h, 9); f.A += 2.5
    def one(o, z, a, k=1., grown=1., flesh=9.):
        M = lambda x, y: (o[0] + z * (x * math.cos(a) - y * math.sin(a)), o[1] + z * (x * math.sin(a) + y * math.cos(a)))     # y grows towards the elbow
        F = [((-92, -118), (-150, -205), (.80, .56, .0), 14), ((-46, -190), (-66, -330), (.60, .37, .25), 12.5), ((-4, -196), (-6, -350), (.66, .42, .26), 12.5), ((36, -184), (52, -326), (.60, .39, .26), 11.5), ((74, -164), (106, -280), (.47, .28, .23), 10.5)]
        G = Film(f.w, f.h, 3); G.tube([M(-8, 340), M(-6, 120), M(-6, -20), M(-6, -150)], [z * v for v in (112, 84, 106, 104)], 1, 0, .01)
        for b, e, L, r in F: d = np.array(e, float) - b; d /= np.linalg.norm(d); q = np.array(b) + d * 118 * (.10 + sum(L)) * 1.13; G.tube([M(*(np.array(b) * .6)), M(*b), M(*q)], [z * v for v in (30, 27, 19)], 1, 0, .01)
        f.A += k * flesh * np.clip(G.A / (90 * z), 0, 1) ** .55
        for x, y, u, v, t in ((-46, -28, 24, 20, .3), (-14, -36, 21, 19, 0), (16, -34, 20, 19, 0), (40, -26, 17, 16, 0), (-58, -58, 21, 17, .5), (-26, -72, 18, 17, 0), (4, -70, 19, 24, 0), (36, -62, 21, 20, 0)): f.blob(M(x, y), (z * u, z * v), k * 25 * z ** .5, a + t, .42)
        for (b, e, L, r) in F:                                                # palm bones, then the fingers
            b, e = np.array(b, float), np.array(e, float); c = b * (.52, .62) if r < 13 else np.array((-62., -72.)); d = (e - b) / np.linalg.norm(e - b); s0 = r * 1.12; f.tube([M(*c), M(*(c * .5 + b * .5)), M(*b)], [z * v for v in (s0 * 1.15, s0 * .74, s0 * .82, s0 * 1.3)], k, .66); p = b + d * 9
            for i, l in enumerate(L):
                if l == 0 or (grown < 1 and i == 2): continue
                q = p + d * 118 * l; j = r * (.98 - .13 * i); f.tube([M(*p), M(*(p * .5 + q * .5)), M(*q)], [z * v for v in (j * 1.28, j * .74, j * .72, j * (1.08 if i < 2 else .8))], k, .62); p = q + d * 8
        if grown >= 1:
            f.tube([M(-34, 8), M(-34, 40), M(-28, 120), M(-32, 360)], [z * v for v in (37, 32, 21, 20, 21)], k, .72); f.tube([M(38, 14), M(38, 44), M(36, 120), M(40, 360)], [z * v for v in (19, 19, 15, 17, 18)], k, .70)
        else: f.tube([M(0, -6), M(4, 60), M(-2, 150), M(6, 205)], [z * v for v in (30, 22, 24, 40)], k, .5)
        return M
    one((w * .43, h * .57), 1.22, .05); f.blob((w * .50, h * .775), (52, 40), 30, .5, .9); f.blob((w * .54, h * .752), (30, 26), 16, .2, .9)          # the lump of new bone it comes out of
    one((w * .745, h * .625), .60, .80, .72, .9, 11.)
    f.tube([(w * .30, h * .90), (w * .56, h * .915)], (4.5, 4.5), 9, 0, 0)                                              # a steel pin
    return f.finish([("L", (50, 82), 1.5), ("19", (w - 100, 82), 1.3), ("DAY 6", (w - 196, h - 44), 1.2)], 1.2)

def films():
    H, W = 1032, 1836; w = 840; a = np.zeros((H, W)); a[:, :w] = chest(w, H); a[:, W - w:] = hand(w, H); save("T_AH_XRayFilms", np.stack([a, a, a], -1))

def warp(a, r, amp, s): h, w = a.shape[:2]; yy, xx = np.mgrid[0:h, 0:w].astype(np.float32); return cv2.remap(a, xx + amp * noise(r, h, w, s), yy + amp * noise(r, h, w, s), cv2.INTER_LINEAR, borderMode=cv2.BORDER_REPLICATE)

# capitals as somebody in a hurry writes them: strokes on a box 4 wide and 6 high
ABC = {"A": "06 20 46,13 33", "B": "06 00 20 31 22 03,22 43 45 26 06", "C": "41 20 01 05 26 45", "D": "06 00 20 42 44 26 06", "E": "40 00 06 46,03 33", "F": "40 00 06,03 33", "G": "41 20 02 04 26 45 43 23", "H": "00 06,40 46,03 43", "I": "20 26", "J": "30 35 16 05", "K": "00 06,40 03 46", "L": "00 06 46", "M": "06 00 24 40 46", "N": "06 00 46 40", "O": "20 02 04 26 44 42 20",
       "P": "06 00 30 42 23 03", "R": "06 00 30 42 23 03,23 46", "S": "41 20 01 12 34 45 26 05", "T": "00 40,20 26", "U": "00 04 26 44 40", "V": "00 26 40", "W": "00 16 22 36 40", "Y": "00 23 40,23 26", "0": "20 02 04 26 44 42 20", "1": "11 20 26", "2": "01 20 41 06 46", "4": "30 04 44,30 36", "6": "30 03 05 26 45 33 04", "8": "22 01 20 41 22 04 26 44 22", "9": "42 22 01 20 41 36", "?": "01 20 41 23 24,26 26", ".": "16 16", ":": "12 12,15 15"}
def write(a, r, t, x, y, size, th):
    """y is the line it stands on; size its height"""
    lay = np.zeros(a.shape, np.uint8); u = size / 6; X = x
    for ch in t:
        if ch == " ": X += u * 4.2; continue
        sc, dy = r.uniform(.9, 1.12), r.uniform(-.5, .5)
        for S in ABC[ch].split(","):
            P = np.array([(int(q[0]) * .92, int(q[1]) - 6) for q in S.split()], float) + r.uniform(-.26, .26, (len(S.split()), 2)); P = np.stack([X + u * sc * (P[:, 0] - .17 * P[:, 1]), y + u * (sc * P[:, 1] + dy)], 1); n = max(8, 7 * len(P)); k = np.linspace(0, len(P) - 1, n); Q = np.stack([np.interp(k, np.arange(len(P)), P[:, i]) for i in (0, 1)], 1)
            if len(P) > 2: Q[1:-1] = ndimage.gaussian_filter1d(Q, 1.5, axis=0)[1:-1]
            cv2.polylines(lay, [np.round(Q * 16).astype(np.int32)], False, 255, th, cv2.LINE_AA, 4)
        X += u * (2.6 if ch in "I1.:" else 5.3)
    np.maximum(a, lay.astype(np.float32) / 255, out=a)

def board():
    r = np.random.default_rng(12); W, H = 1536, 1024; ink = {k: np.zeros((H, W), np.float32) for k in ("k", "r")}
    def put(t, x, y, z=1.5, c="k", th=5): write(ink[c], r, t, x + r.uniform(-5, 5), y + r.uniform(-6, 6), 31 * z * r.uniform(.95, 1.06), th)
    def tally(n, x, y, c="k"):
        for k in range(n):
            g, i = divmod(k, 5); X = x + g * 104 + i * 17; a, b = ((X, y - 46 + r.uniform(-6, 6)), (X + r.uniform(-7, 5), y + 6 + r.uniform(-6, 6))) if i < 4 else ((x + g * 104 - 15, y - 4), (x + g * 104 + 66, y - 36)); cv2.line(ink[c], tuple(int(v) for v in a), tuple(int(v) for v in b), 1., 5, cv2.LINE_AA)
    put("THEATRE 2", 70, 105, 1.9, th=6); put("SUBJECT 19", 880, 105, 1.9, "r", 6); cv2.line(ink["k"], (50, 145), (1480, 138), 1., 5, cv2.LINE_AA); put("IN", 520, 215, 1.4); put("OUT", 1010, 215, 1.4)
    for k, (t, a, b) in enumerate((("SWABS L", 15, 15), ("SWABS S", 20, 20), ("NEEDLES", 9, 9), ("BLADES", 4, 4), ("CLAMPS", 11, 10))): y = 320 + 112 * k; put(t, 70, y, 1.5); tally(a, 520, y); tally(b, 1010, y, "k")
    cv2.ellipse(ink["r"], (1130, 742), (215, 60), 2, 10, 385, 1., 6, cv2.LINE_AA); put("?", 1370, 768, 2.4, "r", 8); put("LEAVE IT.  IT CLOSES ON ITS OWN", 70, 930, 1.55, "r", 6)
    for t, x, y, z in (("SUBJECT 18", 890, 98, 1.9), ("DO NOT WAKE", 420, 990, 2.6), ("06:40", 640, 100, 1.7)): q = np.zeros((H, W), np.float32); write(q, r, t, x, y, 31 * z, 6); ink["k"] = np.maximum(ink["k"], .13 * cv2.GaussianBlur(q, (0, 0), 2.4))       # what was wiped off
    out = np.ones((H, W, 3), np.float32) * np.array((.74, .74, .68), np.float32)
    wipe = np.ones((H, W), np.float32)
    for (x0, y0, x1, y1, t) in ((980, 300, 1330, 250, 46), (60, 640, 420, 700, 40)): q = np.zeros((H, W), np.float32); cv2.line(q, (x0, y0), (x1, y1), 1., t * 2, cv2.LINE_AA); q = cv2.GaussianBlur(warp(q, r, 24, 60), (0, 0), 6); wipe *= 1 - .80 * q * np.clip(.75 + .5 * noise(r, H, W, 22), 0, 1)
    for c, rgb in (("k", (.035, .035, .05)), ("r", (.36, .03, .025))): m = cv2.GaussianBlur(warp(ink[c], r, 5, 40), (0, 0), .8) * wipe; sm = cv2.GaussianBlur(ink[c], (0, 0), 11) * (1 - wipe) * .6; m = np.clip(m * (.86 + .3 * noise(r, H, W, 6)) + sm, 0, 1)[..., None]; out = out * (1 - m) + np.array(rgb, np.float32) * m
    g = np.clip(.30 + .5 * noise(r, H, W, 200) + .25 * noise(r, H, W, 14), 0, 1)[..., None]; st = np.zeros((H, W), np.float32)
    for _ in range(16): x = r.uniform(0, W); L = r.uniform(.2, 1) * H; cv2.line(st, (int(x), 0), (int(x + r.uniform(-9, 9)), int(L)), 1., int(r.uniform(3, 16)))
    st = cv2.GaussianBlur(warp(st, r, 10, 50), (0, 0), 4)[..., None]; out = out * (1 - .55 * g) + np.array((.20, .16, .10), np.float32) * .55 * g; out = out * (1 - .38 * st) + np.array((.13, .09, .05), np.float32) * .38 * st; save("T_AH_SwabBoard", out)

def monitor():
    r = np.random.default_rng(3); H, W = 384, 512; g = np.zeros((H, W), np.float32); y = 205 + ndimage.gaussian_filter1d(r.standard_normal(W), 2) * 3
    for x in range(W - 1): cv2.line(g, (x, int(y[x])), (x + 1, int(y[x + 1])), float(np.clip(.25 + .75 * ((x - 150) % W) / W, 0, 1)), 2, cv2.LINE_AA)
    g = np.maximum(g, .30 * np.roll(g, 0)); g = np.maximum(g, .8 * text(H, W, "--", (392, 74), 1.5, 3)); g = np.clip(g + .55 * cv2.GaussianBlur(g, (0, 0), 7), 0, 1); g *= .80 + .2 * np.cos(np.arange(H) * math.pi)[:, None]; save("T_AH_Monitor", np.stack([g * .16, g, g * .50], -1) + .004)

def barefoot():
    """alpha = where the dust is gone or the wet has dried. The toes point along +x"""
    r = np.random.default_rng(8); W, H = 1024, 436; yy, xx = np.mgrid[0:H, 0:W].astype(np.float32); x, y = xx / W, (yy / H - .5)
    O = np.array([(.03, .0), (.06, -.17), (.16, -.235), (.28, -.20), (.42, -.085), (.54, -.10), (.64, -.27), (.75, -.345), (.835, -.25), (.835, -.06), (.79, .10), (.725, .235), (.62, .325), (.48, .315), (.34, .265), (.20, .225), (.08, .16)])      # sole: heel, arch on the inner side, ball
    k = np.arange(len(O)); t = np.linspace(0, len(O), 400, endpoint=False); from scipy.interpolate import CubicSpline; Q = CubicSpline(np.append(k, len(O)), np.vstack([O, O[:1]]), bc_type="periodic")(t); m = np.zeros((H, W), np.uint8); cv2.fillPoly(m, [np.stack([Q[:, 0] * W, (Q[:, 1] + .5) * H], 1).astype(np.int32)], 1)
    for cx, cy, a, b, tt in ((.925, -.265, 58, 37, 4), (.925, -.085, 35, 24, 0), (.900, .035, 32, 22, 6), (.865, .140, 30, 21, 12), (.812, .240, 31, 21, 22)): cv2.ellipse(m, (int(cx * W), int((cy + .5) * H)), (a, b), tt, 0, 360, 1, -1)
    f = (cv2.distanceTransform(m, cv2.DIST_L2, 5) - cv2.distanceTransform(1 - m, cv2.DIST_L2, 5)) / 60
    f = f + .20 * noise(r, H, W, 26) + .12 * noise(r, H, W, 8); a = np.clip(f * 5, 0, 1) * np.clip(.62 + .5 * noise(r, H, W, 40) + .30 * noise(r, H, W, 9), .10, 1); rim = np.exp(-((f - .10) / .11) ** 2) * .5; a = np.clip(a * .75 + rim * (f > -.1), 0, 1); a *= np.clip(np.minimum.reduce([xx, W - xx, yy, H - yy]) / 10, 0, 1)
    c = np.array((.20, .135, .10)) * (1 - .55 * rim[..., None]); im = np.concatenate([c, a[..., None]], -1); save("T_AH_BareFoot_L", im); save("T_AH_BareFoot_R", im[::-1])

def grime():
    """what the hospital material breaks its masks up with. Tiles. R clouds, G fine speckle, B runs down (v is up), A medium"""
    N = 2048; r = np.random.default_rng(5); f = np.fft.rfftfreq(N)[None, :] * N; g = np.fft.fftfreq(N)[:, None] * N
    def fbm(lo, hi, slope, sx=1., sy=1.): q = np.sqrt((f * sx) ** 2 + (g * sy) ** 2); a = np.where((q >= lo) & (q <= hi), 1 / np.maximum(q, 1) ** slope, 0); n = np.fft.irfft2(np.fft.rfft2(r.standard_normal((N, N))) * a, s=(N, N)); k = np.argsort(np.argsort(n.ravel()[::7])); s = np.sort(n.ravel()[::7]); return np.interp(n, s, np.linspace(0, 1, len(s))).astype(np.float32)          # flat histogram: a threshold covers what it says
    a = np.stack([fbm(2, 700, 1.75), fbm(24, 1000, 1.05), fbm(5, 900, 1.35, 1., 9.), fbm(8, 900, 1.45)], -1); save("T_AH_GrimeNoise", a)
    h = fbm(20, 1000, 1.2) * .7 + fbm(120, 1000, .8) * .3; h = np.clip(h, 0, 1); dx, dy = np.roll(h, -1, 1) - np.roll(h, 1, 1), np.roll(h, -1, 0) - np.roll(h, 1, 0); n = np.stack([-dx * 2.2, dy * -2.2, np.ones_like(h)], -1); n /= np.linalg.norm(n, axis=-1, keepdims=True); save("T_AH_Pitted_N", n[::2, ::2] * .5 + .5)

if __name__ == "__main__": films(); board(); monitor(); barefoot(); grime()
