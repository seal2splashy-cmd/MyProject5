"""
generate_blood_decals.py - RGBA blood decal textures for the facility's story beats (numpy, scipy, Pillow):

    python Tools/generate_blood_decals.py

Writes Assets/Textures/Blood/ (PNG with alpha = coverage; colour is sRGB):
  T_AH_Blood_Pool     1024 x 1024  pool with a darker thick middle, a dried "coffee ring" edge, satellite drops
  T_AH_Blood_Smear    2048 x 512   crawl / drag smear running along the image's width (U): finger and cloth
                                   striations, broken where the body lifted, ends fade so pieces overlap
  T_AH_Blood_Spatter  1024 x 1024  impact spatter: droplets flung outwards (elongated by speed), drips running
                                   down towards the bottom of the image
  T_AH_Blood_Boot(B)  1024 x 512   boot print, toe to the right, patchy tread transfer (B = the other foot)
  T_AH_Blood_Drops    512 x 512    a few round drops with crowns, from someone bleeding as they walk
Tools/place_story_ue58.py turns them into decal materials. Deterministic (fixed seeds).
"""
import os

import numpy as np
from PIL import Image
from scipy import ndimage

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "Assets", "Textures", "Blood")

THICK = np.array([0.075, 0.003, 0.004])     # linear albedo: pooled, nearly black-red
THIN = np.array([0.30, 0.025, 0.02])        # thin film / spray: brighter red
DRIED = np.array([0.11, 0.025, 0.012])      # dried edge: brown


def noise(rng, h, w, sigma):
    n = ndimage.gaussian_filter(rng.standard_normal((h, w)), sigma, mode="wrap")
    return (n - n.min()) / (n.max() - n.min() + 1e-9)


def srgb(c):
    return np.where(c <= 0.0031308, 12.92 * c, 1.055 * np.power(np.maximum(c, 0), 1 / 2.4) - 0.055)


def save(name, alpha, thickness, dried=None):
    """alpha: coverage 0..1; thickness 0..1 (thin -> thick colour); dried: 0..1 brown edge amount."""
    t = np.clip(thickness, 0, 1)[..., None]
    col = THIN * (1 - t) + THICK * t
    if dried is not None:
        d = np.clip(dried, 0, 1)[..., None]
        col = col * (1 - d) + DRIED * d
    rgba = np.concatenate([srgb(col), np.clip(alpha, 0, 1)[..., None]], -1)
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, name + ".png")
    Image.fromarray((rgba * 255 + 0.5).astype(np.uint8), "RGBA").save(path, optimize=True)
    print("  decal", os.path.relpath(path, ROOT))


def ellipse(h, w, cx, cy, rx, ry, angle=0.0):
    yy, xx = np.mgrid[0:h, 0:w].astype(float)
    u = (xx - cx) * np.cos(angle) + (yy - cy) * np.sin(angle)
    v = -(xx - cx) * np.sin(angle) + (yy - cy) * np.cos(angle)
    return 1 - (u / rx) ** 2 - (v / ry) ** 2           # > 0 inside


def edge(field, sharp):
    return np.clip(field * sharp, 0, 1)


def pool():
    rng = np.random.default_rng(66)
    n = 1024
    f = np.full((n, n), -10.0)
    for _ in range(7):
        f = np.maximum(f, ellipse(n, n, n / 2 + rng.normal(0, 70), n / 2 + rng.normal(0, 70),
                                  rng.uniform(110, 260), rng.uniform(90, 200), rng.uniform(0, np.pi)))
    f += 0.35 * (noise(rng, n, n, 18) - 0.5) + 0.12 * (noise(rng, n, n, 4) - 0.5)
    alpha = edge(f, 25)
    thick = np.clip(f * 2.2, 0, 1)
    ring = np.clip(1 - np.abs(f - 0.03) * 40, 0, 1) * alpha            # dried rim
    for _ in range(40):                                                 # satellite drops
        a = rng.uniform(0, 2 * np.pi)
        r = rng.uniform(300, 480)
        d = edge(ellipse(n, n, n / 2 + np.cos(a) * r, n / 2 + np.sin(a) * r, *(rng.uniform(4, 14, 2)), a), 6)
        alpha = np.maximum(alpha, d)
    save("T_AH_Blood_Pool", alpha * 0.97, thick, ring * 0.8)


def streaks(rng, h, w, across, along):
    """noise pulled out along the picture: across, along = size of a blob in pixels"""
    import cv2
    small = rng.random((int(h / across) + 5, int(w / along) + 5)).astype(np.float32)
    big = cv2.resize(small, (int(small.shape[1] * along), int(small.shape[0] * across)), interpolation=cv2.INTER_CUBIC)
    y, x = rng.integers(0, big.shape[0] - h + 1), rng.integers(0, big.shape[1] - w + 1)
    return np.clip(big[y:y + h, x:x + w], 0, 1)


def smear():
    """something wet dragged along: a film that tears into fine streaks, runs dry and picks up again. Nothing in it starts or stops square"""
    import cv2
    rng = np.random.default_rng(67)
    h, w = 512, 2048
    yy, xx = np.arange(h)[:, None].astype(float), np.arange(w)[None, :].astype(float)
    side = 46 * (streaks(rng, 8, w, 40, 420)[:1] - 0.5) + 22 * (streaks(rng, 8, w, 40, 120)[:1] - 0.5)      # the edges wander
    q = (yy - h / 2 - side) / (h * 0.36)
    band = np.clip(1.15 - np.abs(q) ** 2.6 - 0.30 * (streaks(rng, h, w, 18, 260) - 0.4), 0, 1)
    wet = 0.50 * streaks(rng, h, w, 150, 520) + 0.32 * streaks(rng, h, w, 46, 700) + 0.18 * streaks(rng, h, w, 14, 900)     # how much of it there is
    supply = 0.55 + 0.45 * np.clip((streaks(rng, 8, w, 40, 330)[:1] - 0.18) * 1.9, 0, 1)
    comb = 0.42 * streaks(rng, h, w, 7, 620) + 0.33 * streaks(rng, h, w, 3.2, 420) + 0.25 * streaks(rng, h, w, 1.8, 260)     # cloth, hair, tiles
    f = wet * supply * 1.32 + (comb - 0.5) * 0.95 - 0.34
    alpha = np.clip(f * 3.6, 0, 1) * band
    film = np.clip((wet * supply - 0.30) * 1.6, 0, 1) * band * 0.34                                         # a thin pink wash between the streaks
    alpha = np.maximum(alpha * (0.80 + 0.20 * noise(rng, h, w, 3)), film)
    for _ in range(60):                                                                                      # single lines out at the sides
        c = h / 2 + rng.normal(0, h * 0.25)
        x0, ln = rng.uniform(0, w), rng.uniform(150, 900)
        t = np.clip((xx - x0) / ln, 0, 1)
        line = np.exp(-((yy - c - side - 5 * np.sin(xx / 210 + c)) / rng.uniform(0.8, 2.6)) ** 2) * np.sin(np.pi * t) ** 0.7
        alpha = np.maximum(alpha, line * rng.uniform(0.25, 0.8))
    ends = np.clip(np.minimum(xx - 300 * streaks(rng, h, w, 9, 300), w - xx - 200 * streaks(rng, h, w, 7, 300)) / (w * 0.15), 0, 1) ** 1.3
    alpha = np.clip(alpha * ends, 0, 1)
    thick = np.clip((f - 0.12) * 2.2, 0, 1) * band * ends
    dy = (26 * (streaks(rng, 8, w, 40, 520)[:1] - 0.5) + 9 * (streaks(rng, 8, w, 40, 150)[:1] - 0.5)).repeat(h, 0)      # nobody's dragged in a straight line
    bend = lambda a: cv2.remap(a.astype(np.float32), np.float32(xx.repeat(h, 0)), np.float32(yy.repeat(w, 1) + dy), cv2.INTER_LINEAR, borderValue=0)
    alpha, thick = bend(alpha), bend(thick)
    save("T_AH_Blood_Smear", alpha, thick, np.clip(1 - supply * 1.1, 0, 1).repeat(h, 0) * 0.6)


def spatter():
    rng = np.random.default_rng(68)
    n = 1024
    alpha = edge(ellipse(n, n, n / 2, n * 0.42, 70, 60) + 0.3 * (noise(rng, n, n, 10) - 0.5), 12)
    thick = alpha * 0.6
    for _ in range(260):                                                # droplets flung outwards
        a = rng.uniform(0, 2 * np.pi)
        r = rng.gamma(2.0, 90) + 60
        size = max(2.0, 26 * np.exp(-r / 220) * rng.uniform(0.5, 1.2))
        cx, cy = n / 2 + np.cos(a) * r, n * 0.42 + np.sin(a) * r
        if not (0 < cx < n and 0 < cy < n):
            continue
        d = edge(ellipse(n, n, cx, cy, size * (1 + r / 250), size, a), 5)   # stretched along its flight
        alpha = np.maximum(alpha, d)
        thick = np.maximum(thick, d * 0.4)
    yy = np.arange(n)[:, None].astype(float)
    xx = np.arange(n)[None, :].astype(float)
    for _ in range(7):                                                  # drips running down
        x0 = n / 2 + rng.normal(0, 55)
        y0 = n * 0.42 + rng.uniform(-10, 40)
        length = rng.uniform(120, 420)
        width = rng.uniform(4, 9)
        run = np.exp(-((xx - x0) / width) ** 2) * (yy > y0) * (yy < y0 + length)
        bead = edge(ellipse(n, n, x0, y0 + length, width * 1.6, width * 2.0), 4)
        alpha = np.maximum(alpha, np.clip(run * 1.5, 0, 1))
        alpha = np.maximum(alpha, bead)
        thick = np.maximum(thick, bead * 0.9)
    save("T_AH_Blood_Spatter", alpha, thick)


def boot():
    rng = np.random.default_rng(69)
    h, w = 512, 1024
    toe = ellipse(h, w, w * 0.68, h * 0.5, w * 0.24, h * 0.36)
    heel = ellipse(h, w, w * 0.22, h * 0.52, w * 0.13, h * 0.3)
    waist = ellipse(h, w, w * 0.45, h * 0.55, w * 0.2, h * 0.22)           # arch on one side
    sole = edge(np.maximum(np.maximum(toe, heel), waist), 30)
    yy, xx = np.mgrid[0:h, 0:w].astype(float)
    # tread: ~1 cm rubber lugs (the print is ~30 cm long = 34 px/cm), chevrons under the forefoot,
    # a block grid under the heel, a smooth arch
    u = xx + 0.7 * np.abs(yy - h / 2)
    fore = ((u % 38) < 26) & ((yy % 30) < 22)
    rear = ((xx % 32) < 22) & (((yy + 8 * ((xx // 32) % 2)) % 28) < 19)
    lugs = np.where(xx > w * 0.45, fore, np.where(xx < w * 0.34, rear, 0)).astype(float)
    lugs = ndimage.gaussian_filter(lugs, 1.6)
    patchy = np.clip((noise(rng, h, w, 14) - 0.3) * 2.5, 0, 1)            # blood didn't transfer evenly
    alpha = sole * lugs * patchy
    alpha = ndimage.gaussian_filter(alpha, 0.8)
    save("T_AH_Blood_Boot", alpha * 0.9, alpha * 0.3, np.full((h, w), 0.35))
    save("T_AH_Blood_BootB", alpha[::-1] * 0.9, alpha[::-1] * 0.3, np.full((h, w), 0.35))   # the other foot (mirrored)


def drops():
    rng = np.random.default_rng(70)
    n = 512
    alpha = np.zeros((n, n))
    thick = np.zeros((n, n))
    for _ in range(7):
        cx, cy, r = rng.uniform(60, n - 60), rng.uniform(60, n - 60), rng.uniform(8, 26)
        d = edge(ellipse(n, n, cx, cy, r, r) + 0.25 * (noise(rng, n, n, 3) - 0.5), 6)
        for k in range(int(rng.integers(5, 12))):                       # crown spikes
            a = rng.uniform(0, 2 * np.pi)
            d = np.maximum(d, edge(ellipse(n, n, cx + np.cos(a) * r * 1.3, cy + np.sin(a) * r * 1.3,
                                           r * 0.45, r * 0.12, a), 5))
        alpha = np.maximum(alpha, d)
        thick = np.maximum(thick, d * 0.7)
    save("T_AH_Blood_Drops", alpha, thick)


if __name__ == "__main__":
    print("Generating blood decals...")
    pool()
    smear()
    spatter()
    boot()
    drops()
    print("Done.")
