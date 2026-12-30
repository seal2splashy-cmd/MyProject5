"""game_assets.py - the UI pieces the game draws, out of the same flesh as the concepts -> Assets/Textures/UI
  T_AH_UI_{Muscle,Nerve,Gut}_{Alive,Dead}.png   strips; the game mixes the two at the level (M_AH_UI_FleshBar)
  T_AH_UI_FleshWall.png                         behind the menus
Run with Blender's python (bpy, numpy, scipy, pillow):  python Tools/ui/game_assets.py [strips] [wall]"""
import os, sys; HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from flesh import *
OUT = os.path.join(HERE, "..", "..", "Assets", "Textures", "UI"); what = sys.argv[1:] or ["strips", "wall"]
def strips(dead, path):
    W, Hh = 12., 5.4; h, w = 720, 1600; X, Y = np.meshgrid(np.linspace(-6, 6, w), np.linspace(2.7, -2.7, h)); f = lambda s, o, sd: fbm(h, w, s, o, .5, sd)
    H = np.zeros((h, w)) - 1; col = np.zeros((h, w, 3)); mask = np.zeros((h, w), bool); rough = np.full((h, w), .25); wet = np.full((h, w), .6)
    for cy, r0, kind, sd in ((1.75, .62, 'muscle', 3), (0., .40, 'nerve', 23), (-1.75, .52, 'gut', 43)):
        x0, x1 = -5.7, 5.7; wob = .05 * f(200, 2, sd) + cy; u = (X - x0) / (x1 - x0); r = r0 * (1 + .10 * f(90, 3, sd + 1)[h // 2][None, :]) * np.clip(np.minimum(u, 1 - u) * 14, 0, 1) ** .45; off = Y - wob; d = np.abs(off); inside = (d < r) & (u > 0) & (u < 1); t = np.sqrt(np.clip(1 - (d / np.maximum(r, 1e-3)) ** 2, 0, 1))
        if kind == 'muscle':
            fib = np.sin(off / r0 * 15 + 1.5 * f(150, 2, sd + 3)); hh = .42 * t * (1 + .09 * fib); c = np.stack([.44 + .12 * fib, .035 + .02 * fib, .03 + .012 * fib], -1); te = np.clip(np.maximum(.05 - u, u - .95) / .03, 0, 1)[..., None]; c = c * (1 - te) + np.array([.6, .5, .4]) * te
        elif kind == 'nerve':
            b = np.abs(np.sin(u * 52)); hh = .30 * t * (.85 + .2 * b); c = np.array([.66, .50, .27]) * (.8 + .2 * b)[..., None]; c = np.where((b < .18)[..., None], np.array([.30, .10, .07]), c)
        else:
            b = np.abs(np.sin(u * 34 + .9 * f(80, 2, sd + 3))); hh = .34 * t * (.78 + .3 * b); c = np.array([.52, .22, .15]) * (.7 + .4 * b)[..., None]; v = ridges(h, w, 46, sd + 4, 14)[..., None]; c = c * (1 - .6 * v) + np.array([.26, .02, .05]) * .6 * v
        if dead: hh = hh * .38 + .05 * f(16, 3, sd + 6) * t; c = np.array([.060, .036, .032]) * (1 + .35 * f(20, 3, sd + 7))[..., None]
        H[inside] = hh[inside]; col[inside] = np.clip(c, 0, 1)[inside]; mask[inside] = True; rough[inside] = .7 if dead else .24; wet[inside] = .03 if dead else .6
    render(path, H, col, mask, W, Hh, (2048, 922), 56, None, rough, 1.15, wet)
if "strips" in what:
    from PIL import Image
    for dead in (0, 1): strips(dead, "/tmp/strip%d.png" % dead)
    A, B = (Image.open("/tmp/strip%d.png" % k).convert("RGBA") for k in (0, 1))
    for n, cy, hw in (("Muscle", 1.75, .80), ("Nerve", 0., .54), ("Gut", -1.75, .68)):
        y0, y1 = [int(922 * (2.7 - q) / 5.4) for q in (cy + hw, cy - hw)]
        for im, s in ((A, "Alive"), (B, "Dead")):
            q = np.asarray(im.crop((0, y0, 2048, y1)).resize((1024, 128), Image.LANCZOS)).copy(); a = q[..., 3:] > 2; q[..., :3] = np.where(a, q[..., :3], 0); Image.fromarray(q).save(os.path.join(OUT, "T_AH_UI_%s_%s.png" % (n, s)))
if "wall" in what:
    W, Hh = 16., 9.; h, w = 900, 1600; X, Y = np.meshgrid(np.linspace(-8, 8, w), np.linspace(4.5, -4.5, h)); f = lambda s, o, sd: fbm(h, w, s, o, .5, sd)
    H = .24 * f(290, 3, 2) + .02 * f(75, 3, 3); veins = ridges(h, w, 210, 4, 9) * .8 + ridges(h, w, 110, 5, 12) * .4; H += .07 * veins; n = f(150, 5, 6)
    col = np.stack([.17 + .045 * n, .030 + .013 * n, .027 + .01 * n], -1); col = col * (1 - .6 * veins[..., None]) + np.array([.12, .010, .03]) * .6 * veins[..., None]
    render(os.path.join(OUT, "T_AH_UI_FleshWall.png"), H, col, None, W, Hh, (1920, 1080), 20, None, np.full(H.shape, .42) + .07 * f(75, 3, 8), .8, np.full(H.shape, .30))
    from PIL import Image; p = os.path.join(OUT, "T_AH_UI_FleshWall.png"); Image.open(p).convert("RGB").save(p)
