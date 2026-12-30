"""glaze.py - tiles and glazed bricks that look fired: every one a slightly different colour, the glaze thin at the edges and thick in the middle, iron spots, crazing, grout that isn't clean. For the generate_*_textures.py"""
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter


def fired(rng, n, across, down, colour, grout, shift=.5, vary=.085, warm=.045, joint=.0018, metres=1.2, craze=0.):
    """a square picture (n x n x 3, 0..255) of so many across and rows down, every other row moved along by shift"""
    def soft(s): x = gaussian_filter(rng.standard_normal((n, n)), s, mode="wrap"); return x / x.std()
    q = (np.arange(n) + .5) / n; y = (q * down)[:, None] * np.ones((1, n)); row = np.minimum(y.astype(int), down - 1); x = (q * across)[None] + shift * (row % 2); col = np.floor(x).astype(int) % across; fx, fy = x % 1., y % 1.
    pick = lambda lo=-1., hi=1.: rng.uniform(lo, hi, (down, across))[row, col]
    ex, ey = np.minimum(fx, 1 - fx) * metres / across, np.minimum(fy, 1 - fy) * metres / down; e = np.minimum(ex, ey); tall = min(metres / across, metres / down)
    tone = 1 + vary * pick() + .06 * (pick(0, 1) > .93) - .10 * (pick(0, 1) > .965); hue = 1 + pick()[..., None] * np.array((warm * .65, .004, -warm)); a = np.zeros((n, n, 3)) + np.array(colour, float); a = a * tone[..., None] * hue
    pool = np.clip(e / (tall * .22), 0, 1) ** .6; a = a * (.89 + .11 * pool + .022 * soft(n / 80) + .014 * soft(n / 400) + .010 * soft(.9) + .035 * (pick() * (fx - .5) + pick() * (fy - .5)))[..., None]
    if craze: c = np.abs(soft(n / 150) + .4 * soft(n / 420)); a = a * (1 - craze * np.exp(-(c / .035) ** 2) * (pick(0, 1) > .45))[..., None]
    spot = np.clip((soft(1.5) - 3.05) / .5, 0, 1)[..., None]; a = a * (1 - .5 * spot) + np.array((58, 36, 20)) * .5 * spot
    k = np.clip((e - joint * (.8 + .10 * soft(n / 290))) / (joint * .5), 0, 1)[..., None]; g = np.array(grout, float) * (1 + .10 * soft(3) + .07 * soft(.8))[..., None]; return g * (1 - k) + a * k


def sized(a):
    """a picture (0..255) as an image whose sides are powers of two: anything else gets no smaller copies in the engine, and swims about in the distance"""
    im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)); up = lambda v: v if v & (v - 1) == 0 else 1 << v.bit_length(); w, h = im.size; W, H = up(w), up(h)
    if (W, H) == (w, h): return im
    p = 16; q = Image.fromarray(np.pad(np.asarray(im), ((p, p), (p, p)) + ((0, 0),) * (np.ndim(a) - 2), mode="wrap")); im = q.resize((W, H), Image.LANCZOS, box=(p, p, p + w, p + h))
    n = np.random.default_rng(5).normal(0, 2.2, (H, W)); b = np.asarray(im, float); return Image.fromarray(np.clip(b + (n[..., None] if b.ndim == 3 else n), 0, 255).astype(np.uint8))
