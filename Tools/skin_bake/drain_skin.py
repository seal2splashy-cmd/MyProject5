"""drain_skin.py - the husks' skin with the blood gone out of it, for the woman who was cut in half (Tools/build_teke_blender.py).
    python Tools/skin_bake/drain_skin.py <folder with bake_husk_skin.py's output> <out folder>
Same marks, veins and sores; paler, and nearly no colour in it. She walks on her hands: they're dark, split, and red to the elbow.
Made from MetaHuman maps, so none of it goes in the repo."""
import cv2, sys, numpy as np
from scipy.ndimage import map_coordinates
S, D = sys.argv[1:3]
lin = lambda a: np.where(a < .04045, a / 12.92, ((a + .055) / 1.055) ** 2.4)
srgb = lambda c: np.where(c < .0031308, c * 12.92, 1.055 * np.maximum(c, 0) ** (1 / 2.4) - .055)
step = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))
vol = np.random.RandomState(7).rand(96, 96, 96).astype(np.float32)
def noise(p, scale, seed=0.):
    """smooth 3D noise, blobs of `scale` cm: it goes round an arm without a seam and without stretching"""
    return map_coordinates(vol, ((p / scale + seed + 500.) % 96).T, order=1, mode="grid-wrap")
def fbm(p, scale, seed=0.): return (noise(p, scale, seed) * .5 + noise(p, scale * .47, seed + 9.3) * .28 + noise(p, scale * .21, seed + 4.1) * .15 + noise(p, scale * .1, seed + 2.7) * .07 - .5) * 2.1
for n, o in (("T_Husk_BC_AH", "T_Teke_BC_AH"), ("T_HuskHead_BC_AH", "T_TekeHead_BC_AH")):
    l = lin(cv2.imread(S + "/" + n + ".png").astype(np.float32) / 255); y = (l @ np.float32([.0722, .7152, .2126]))[..., None]
    c = y ** .72 * .62 * np.float32([1.10, 1.02, .93]) * (l / np.maximum(y, 1e-4)) ** .42                    # BGR
    if "Head" not in n:
        z = np.load(S + "/T_Husk.npz"); big = lambda a: cv2.resize(a, (c.shape[1], c.shape[0]), interpolation=cv2.INTER_LINEAR); pos = big(z["pos"]); pos = pos * (100 if np.nanmax(np.abs(pos)) < 5 else 1)
        cov = cv2.dilate(z["cov"].astype(np.uint8), np.ones((9, 9), np.uint8)); cov = cv2.resize(cov, (c.shape[1], c.shape[0]), interpolation=cv2.INTER_NEAREST) > 0
        ax = np.abs(pos[..., 0]); arm = cov & (ax > 26) & (pos[..., 2] > 70); p = pos[arm]; x, h = np.abs(p[:, 0]), p[:, 2]
        t = np.clip(((x - 34.) * 13.1 + (np.abs(p[:, 1]) - 1.4) * 13.2 + (114.5 - h) * 15.7) / (13.1 ** 2 + 13.2 ** 2 + 15.7 ** 2), -.6, 2.2)      # 0 elbow, 1 wrist, past 1.7 the fingertips
        coarse, mid_, fine = fbm(p, 9.), fbm(p, 2.6, 3.), fbm(p, .8, 7.)
        dark = step(.75, 1.75, t + .25 * coarse) * .62 + step(1.45, 1.9, t + .12 * mid_) * .30                                          # no feeling left in them
        w = step(.02, .20, (t - .42) * .46 + coarse * .60 + mid_ * .36 + fine * .18); thick = step(-.10, .55, coarse * .7 + mid_ * .55 + fine * .2 + (t - 1.2) * .2)
        run = step(.10, .24, noise(np.stack([(x - .8 * (114.5 - h)) * 1., p[:, 1], (h * .8 + x) * .12], 1), 1.1, 5.) - .62 + .10 * (t + .1)) * step(-.35, .3, t)      # and what ran up when she lay on her back
        a = c[arm]; a = a * (1 - dark[:, None]) + a * np.float32([.42, .36, .40]) * dark[:, None]
        red = np.float32([.0075, .0095, .100]) * (1 - thick[:, None]) + np.float32([.0028, .0032, .026]) * thick[:, None]; k = np.clip(np.maximum(w, run * .7) * (.80 + .20 * fine), 0, .96)[:, None]; c[arm] = a * (1 - k) + red * k
    cv2.imwrite(D + "/" + o + ".png", (srgb(np.clip(c, 0, 1)) * 255 + .5).astype(np.uint8)); print(o)
