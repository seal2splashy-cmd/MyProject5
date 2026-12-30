"""build_guns_blender.py - models and textures the guns (Blender 4.2+/5.x, headless). Our own designs: no real make, no markings.

    python Tools/build_guns_blender.py [Pump Revolver SMG Sawn Carbine] [--size 4096] [--out Assets/Weapons/Guns] [--preview dir] [--look]
    (with the `bpy` module. --look = just shaded pictures, no bake)

Each gun comes out in the pieces that move, sharing one set of textures:
    SM_AH_<Gun>_<Part>.fbx     real size, each part's origin is what it turns or slides about
    T_AH_<Gun>_{D,N,ORM}.jpg   colour, normal (DirectX), occlusion/roughness/metal
    <Gun>.json                 where the parts, muzzle, sights and hands go (AHGunSpec.cpp has the same numbers)

Every gun is built round the same point: the firing hand's grip is centred on (-3, 0, -7), raked like the pistol's, and the
trigger's face is at (0.97, 0, -4.38). So one hand fits them all. Centimetres, +X out of the muzzle, +Z up. Blender's -Y is
the gun's right (it becomes Unreal's +Y).
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
_src = open(os.path.join(HERE, 'build_melee_weapons_blender.py'), encoding='utf-8').read()
exec(compile(_src[:_src.rindex('main()')], 'melee', 'exec'))          # the lofts, the shader helpers, the unwrap and the bake

GUNS = ('Pump', 'Revolver', 'SMG', 'Sawn', 'Carbine')
WHICH = [a for a in ARGS if a in GUNS + ('Shell', 'Case')] or list(GUNS)
SIZE = int(opt('--size', '4096'))
OUT = opt('--out', os.path.join(HERE, '..', 'Assets', 'Weapons', 'Guns'))
LOOK = '--look' in ARGS
GRIP = np.array((-3.0, 0.0, -7.0)); UP = np.array((0.37, 0.0, 0.929)); FWD = np.array((0.929, 0.0, -0.37))
FACE = (0.97, -4.38)
R_ = -1.0                                                              # Blender Y of the gun's right


def boolean(o, cutter):
    """cut, and the new faces are the same stuff as the rest of it"""
    m = o.modifiers.new('cut', 'BOOLEAN'); m.object = cutter; m.operation = 'DIFFERENCE'; m.solver = 'EXACT'; apply(o); bpy.data.objects.remove(cutter)
    for p in o.data.polygons: p.material_index = 0
    while len(o.data.materials) > 1: o.data.materials.pop(index=len(o.data.materials) - 1)
    smooth(o)


# ------------------------------------------------------------------ surfaces
def metal_finish(M, base, bright, rough, wear=0.5, grain=0.5, oil=0.5, matte=0.0):
    """steel with a finish on it: rubbed through on the corners, scratched along its length, handled."""
    e = M.corners(0.16, 0.10, 0.46)
    n = M.noise(1.3, 7, 0.66, 0.3); small = M.noise(5.5, 5, 0.7)
    rub = M.ramp(M.add(M.mul(e, 0.62), M.add(M.mul(M.sub(n, 0.5), 0.85), M.mul(M.sub(small, 0.5), 0.35))), 0.56 - 0.26 * wear, 0.80 - 0.26 * wear)
    scr = M.ramp(M.noise(2.6, 2, 0.4, 0.2, vec=M.vec(0.18, 5.5, 5.5)), 0.655, 0.70)
    scr2 = M.ramp(M.noise(2.2, 2, 0.4, 0.3, vec=M.vec(3.4, 0.5, 2.2)), 0.69, 0.72)
    sc = M.mul(M.maxi(scr, scr2), M.ramp(M.noise(0.3, 3, 0.5), 0.45, 0.65))
    blot = M.ramp(M.noise(0.45, 6, 0.62, 0.5), 0.3, 0.7)
    col = M.mix(blot, base, tuple(c * 0.86 for c in base))
    col = M.mix(M.mul(sc, 0.35), col, bright)
    col = M.mix(M.mul(rub, 0.80), col, bright)
    dirt = M.ramp(M.add(M.inv(M.ao(0.8)), M.mul(M.noise(1.4, 6, 0.65), 0.4)), 0.50, 0.95)
    col = M.mix(M.mul(dirt, 0.72), col, (0.020, 0.016, 0.012))
    fine = M.noise(26.0, 3, 0.6); g = M.noise(8.0, 4, 0.6, vec=M.vec(0.10, 2.2, 2.2))
    smear = M.ramp(M.noise(0.6, 5, 0.6, 1.2), 0.35, 0.7)
    r = M.add(M.add(rough, M.mul(M.sub(g, 0.5), 0.22 * grain)), M.mul(M.sub(smear, 0.5), 0.13 * oil))
    r = M.mixf(M.mul(rub, 0.7), r, 0.30); r = M.mixf(M.mul(dirt, 0.8), r, 0.78)
    h = M.add(M.mul(fine, 0.10 + 0.55 * matte), M.mul(M.sub(1.0, rub), 0.10)); h = M.sub(h, M.mul(sc, 0.22))
    M.finish(col, r, M.mixf(M.mul(dirt, 0.7), 1.0, 0.2), h, 0.008, 0.05)


def blued(M): metal_finish(M, (0.050, 0.054, 0.066), (0.40, 0.395, 0.385), 0.27, 0.42, 0.6, 0.9)
def parked(M): metal_finish(M, (0.085, 0.086, 0.084), (0.36, 0.355, 0.345), 0.52, 0.46, 0.4, 0.5, 0.6)
def anodised(M): metal_finish(M, (0.040, 0.040, 0.043), (0.48, 0.48, 0.49), 0.46, 0.38, 0.3, 0.5, 0.45)
def bright(M): metal_finish(M, (0.42, 0.415, 0.40), (0.56, 0.555, 0.54), 0.26, 0.4, 0.9, 0.8)


def brass(M):
    n = M.noise(1.6, 5, 0.6); c = M.mix(M.ramp(n, 0.3, 0.7), (0.62, 0.42, 0.16), (0.40, 0.245, 0.09))
    M.finish(c, M.add(0.24, M.mul(n, 0.16)), 1.0, M.noise(12, 3), 0.004, 0.03)


def polymer(M, stipple=True, tint=(0.017, 0.017, 0.018)):
    """glass-filled nylon: spark-eroded grain, shiny where hands go, grey where it's scraped."""
    e = M.corners(0.18, 0.12, 0.5); n = M.noise(1.2, 6, 0.65)
    rub = M.ramp(M.add(M.mul(e, 0.7), M.mul(M.sub(n, 0.5), 0.8)), 0.40, 0.75)
    grain = M.cells(17.0) if stipple else M.noise(30.0, 3, 0.6)
    fine = M.noise(38.0, 2, 0.5)
    sc = M.mul(M.ramp(M.noise(2.4, 2, 0.4, 0.3, vec=M.vec(0.4, 4.5, 4.5)), 0.67, 0.71), M.ramp(M.noise(0.4, 3), 0.45, 0.6))
    col = M.mix(M.ramp(M.noise(0.5, 5, 0.6), 0.3, 0.7), tint, tuple(c * 1.5 for c in tint))
    col = M.mix(M.mul(M.maxi(sc, M.mul(rub, 0.6)), 0.55), col, (0.085, 0.083, 0.08))
    dust = M.ramp(M.add(M.inv(M.ao(1.0)), M.mul(M.noise(1.0, 6, 0.65), 0.5)), 0.55, 1.0)
    col = M.mix(M.mul(dust, 0.32), col, (0.075, 0.063, 0.049))
    r = M.mixf(rub, M.add(0.60, M.mul(M.sub(n, 0.5), 0.18)), 0.40); r = M.mixf(M.mul(dust, 0.6), r, 0.85)
    h = M.add(M.mul(M.ramp(grain, 0.0, 0.75), 0.75), M.mul(fine, 0.2)); h = M.sub(h, M.mul(M.maxi(sc, M.mul(rub, 0.5)), 0.5))
    M.finish(col, r, 0.0, h, 0.012 if stipple else 0.005, 0.06)


def rubber(M):
    n = M.noise(0.9, 6, 0.65); col = M.mix(n, (0.022, 0.021, 0.020), (0.048, 0.044, 0.040))
    dust = M.ramp(M.noise(0.6, 7, 0.7), 0.5, 0.75); col = M.mix(M.mul(dust, 0.4), col, (0.12, 0.10, 0.08))
    M.finish(col, M.add(0.72, M.mul(n, 0.15)), 0.0, M.noise(22, 3), 0.010, 0.08)


def walnut(M, along=(1, 0, 0), dark=1.0, oiled=0.55):
    """an oiled stock: growth rings cut at a slant, pores in short dashes along the grain, dents, black where hands have been."""
    stretch = (0.10, 1.0, 1.0) if along[0] else (1.0, 1.0, 0.10)
    v = M.vec(*stretch); warp = M.noise(0.35, 3, 0.5, vec=v)
    ring = M.noise(1.15, 5, 0.55, 1.4, vec=v); band = M.ramp(M.math('SINE', M.mul(M.add(M.add(M.mul(M.Z if along[0] else M.X, 1.9), M.mul(M.Y, 2.4)), M.mul(warp, 6.0)), 3.4)), -0.9, 0.9)
    f = M.add(M.mul(ring, 0.72), M.mul(band, 0.28))
    a, b, c = [tuple(x * dark for x in q) for q in ((0.150, 0.068, 0.030), (0.098, 0.043, 0.019), (0.052, 0.022, 0.011))]
    col = M.mix(M.ramp(f, 0.30, 0.55), a, b); col = M.mix(M.ramp(f, 0.60, 0.80), col, c)
    pore = M.ramp(M.noise(9.0, 2, 0.5, vec=M.vec(*(0.07 if s < 1 else 1.5 for s in stretch))), 0.62, 0.70)
    col = M.mix(M.mul(pore, 0.75), col, (0.018, 0.009, 0.005))
    e = M.corners(0.35, 0.10, 0.5); dent = M.ramp(M.noise(0.9, 4, 0.6), 0.66, 0.74)
    bare = M.ramp(M.add(M.mul(e, 0.7), M.mul(M.sub(M.noise(0.8, 7, 0.66), 0.5), 0.9)), 0.42, 0.72)
    col = M.mix(M.mul(bare, 0.42), col, tuple(min(1, x * 1.75) for x in a))
    grime = M.ramp(M.add(M.inv(M.ao(1.2)), M.mul(M.noise(0.5, 6, 0.65), 0.6)), 0.55, 1.0)
    col = M.mix(M.mul(grime, 0.6), col, (0.018, 0.012, 0.008))
    r = M.add(M.mixf(bare, 0.40 + 0.2 * (1 - oiled), 0.68), M.mul(M.sub(ring, 0.5), 0.12)); r = M.mixf(M.mul(grime, 0.5), r, 0.62)
    h = M.sub(M.sub(0.8, M.mul(pore, 0.45)), M.mul(dent, 0.5))
    M.finish(col, r, 0.0, h, 0.014, 0.10)


def black(M): M.finish((0.006, 0.006, 0.006), 0.9, 0.0, 0.5, 0.0, 0)
def dot(M): M.finish((0.62, 0.60, 0.50), 0.5, 0.0, 0.5, 0.0, 0)
def redhull(M):
    rib = M.math('SINE', M.mul(M.math('ARCTAN2', M.Y, M.Z), 34.0)); n = M.noise(1.4, 5)
    M.finish(M.mix(n, (0.42, 0.018, 0.012), (0.26, 0.010, 0.008)), M.add(0.36, M.mul(n, 0.15)), 0.0, M.ramp(rib, -1, 1), 0.010, 0.02)


def redhull_up(M):
    n = M.noise(1.4, 5); g = M.math('SINE', M.mul(M.X, 27.0))
    M.finish(M.mix(n, (0.40, 0.018, 0.012), (0.24, 0.010, 0.008)), M.add(0.36, M.mul(n, 0.15)), 0.0, M.ramp(g, -1, 1), 0.008, 0.02)


# ------------------------------------------------------------------ shapes
def bev(o, w=0.05, seg=2, ang=30):
    m = o.modifiers.new('b', 'BEVEL'); m.width = w * 0.01; m.segments = seg; m.limit_method = 'ANGLE'; m.angle_limit = math.radians(ang); m.harden_normals = False
    apply(o); smooth(o); return o


def smooth(o, a=34):
    for p in o.data.polygons: p.use_smooth = True
    o.data.set_sharp_from_angle(angle=math.radians(a))


def round_poly(P, r=0.0, seg=5):
    """an XZ outline with its corners rounded. P: (x, z) or (x, z, r)"""
    n = len(P); out = []
    for i in range(n):
        p = np.array(P[i][:2], float); rr = P[i][2] if len(P[i]) > 2 else r
        a = np.array(P[i - 1][:2], float) - p; b = np.array(P[(i + 1) % n][:2], float) - p; la, lb = np.linalg.norm(a), np.linalg.norm(b)
        if rr <= 0: out.append(p); continue
        a, b = a / la, b / lb; h = math.acos(max(-1, min(1, a @ b))) / 2; d = min(rr / math.tan(h), .48 * la, .48 * lb)
        for t in np.linspace(0, 1, seg + 1): out.append((1 - t) ** 2 * (p + a * d) + 2 * t * (1 - t) * p + t * t * (p + b * d))
    return [tuple(q) for q in out]


def plate(name, P, half, m, y=0.0, r=0.0, b=0.06, seg=2, holes=()):
    """a flat thing: an XZ outline, so wide."""
    P = round_poly(P, r); n = len(P)
    V = [(x, y - half, z) for x, z in P] + [(x, y + half, z) for x, z in P]
    F = [tuple(range(n)), tuple(reversed(range(n, 2 * n)))] + [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)]
    o = obj(name, V, F, m)
    for h in holes: boolean(o, wedge(round_poly(h[0], h[1] if len(h) > 1 else 0), half + 2) if not callable(h) else h())
    return bev(o, b, seg) if b else o


def box(name, a, b_, m, b=0.05, seg=2):
    (x0, y0, z0), (x1, y1, z1) = a, b_
    V = [(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]; F = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    o = obj(name, V, F, m); return bev(o, b, seg) if b else o


def cutbox(o, a, b_, b=0.0): boolean(o, box('cut', a, b_, cutm(), b)); return o
def cutm(): return bpy.data.materials.get('cut') or bpy.data.materials.new('cut')


def lathe(name, S, m, at=(0, 0, 0), axis='x', k=40, sharp=34):
    """S: (along, radius). Turned about an axis through `at`."""
    th = np.linspace(0, 2 * math.pi, k, endpoint=False); V, F = [], []
    for a, r in S:
        for t in th:
            q = (a, r * math.cos(t), r * math.sin(t)); q = q if axis == 'x' else ((q[1], q[0], q[2]) if axis == 'y' else (q[1], q[2], q[0])); V.append(np.add(q, at))
    for i in range(len(S) - 1):
        for j in range(k): F.append((i * k + j, i * k + (j + 1) % k, (i + 1) * k + (j + 1) % k, (i + 1) * k + j))
    F += [tuple(range(k)), tuple((len(S) - 1) * k + j for j in range(k))]
    return obj(name, V, F, m, sharp)


def barrel(name, x0, x1, r, bore, m, z=0.0, y=0.0, crown=0.12, deep=7.0, flare=()):
    """a real tube at the front: a rounded crown, then back down inside."""
    S = [(x0, r)] + list(flare) + [(x1 - crown, r), (x1 - crown * .3, r - crown * .3), (x1, r - crown), (x1, bore + .06), (x1 - .06, bore), (x1 - deep, bore), (x1 - deep - .01, .02)]
    return lathe(name, S, m, (0, y, z), k=48)


def loft(name, S, m, n=2.4, steps=5, sharp=60):
    """along X. S: (x, half width, half height, centre z[, n])"""
    q = smooth_stations([(s + (n,) if len(s) == 4 else s) for s in S], steps); R = []
    for x, a, b, z, e in q: R.append((x, ellipse(a, b, e), 0.0, z))
    x, s, _, z = R[0]; R.insert(0, (x - .05, s * .90, 0., z)); x, s, _, z = R[-1]; R.append((x + .05, s * .90, 0., z))
    V, F = sweep(straight(R)); return obj(name, V, F, m, sharp)


def grip(name, m, S=None, top=3.4, bottom=-6.3, n=3.0, screw=None):
    """the handle: sections across the grip's own axis, all of it round the one point the hand wants."""
    S = S or [(top, 1.42, 2.55, .15), (2.2, 1.40, 2.52, 0.), (.8, 1.36, 2.62, .05), (-.8, 1.38, 2.58, -.05), (-2.4, 1.42, 2.68, -.02), (-4.2, 1.48, 2.82, -.08), (bottom, 1.54, 3.0, -.1)]
    q = smooth_stations([(-s[0],) + tuple(s[1:]) for s in S], 5); rings = []
    q = [q[0]] + list(q) + [q[-1]]
    for i, (t, a, b, f) in enumerate(q):
        k = .92 if i in (0, len(q) - 1) else 1.; e = -.06 if i == 0 else (.06 if i == len(q) - 1 else 0)
        rings.append((GRIP - UP * (t + e) + FWD * f, (0, 1, 0), FWD, ellipse(a, b, n) * k))
    V, F = sweep(rings); return obj(name, V, F, m, 50)


def guard(name, m, x0=-1.2, x1=6.2, top=-3.0, low=-6.6, half=.52, t=.32):
    """the loop round the trigger"""
    A = [(x0, top, .1), (x0 + .25, low + .9, 1.0), (x0 + 1.3, low, 1.1), (x1 - 1.5, low, 1.5), (x1, low + 1.9, 1.2), (x1 + .15, top, .1)]
    B = [(x0 + t, top + 1, .1), (x0 + t + .25, low + 1.0, .8), (x0 + 1.4, low + t, .9), (x1 - 1.6, low + t, 1.3), (x1 - t, low + 2.0, 1.0), (x1 - t + .1, top + 1, .1)]
    return plate(name, A, half, m, holes=[(round_poly(B, 0),)], b=.09)


def trigger(name, m, pivot=(1.9, -2.7), half=.34, long=3.4, face=None):
    """a curved blade, its face where the finger pad goes"""
    fx, fz = face or FACE; px, pz = pivot; P = []
    for t in np.linspace(0, 1, 9): P.append((fx + .10 + 1.1 * (t - .55) ** 2 * (1. if t < .55 else 2.6) - 0.10, fz + (long / 2) * (1 - 2 * t)))
    front = P; back = [(x - .42 - .25 * (1 - i / 8), z) for i, (x, z) in enumerate(P)]
    out = [(px + .5, pz + .5), (px + .6, pz - .2)] + front + list(reversed(back)) + [(px - .9, pz + .3)]
    return plate(name, out, half, m, b=.10, seg=3)


def rail(name, x0, x1, z, m, half=1.06):
    """cross-slotted rail along the top"""
    o = plate(name, [(x0, z), (x1, z), (x1, z + .52), (x0, z + .52)], half, m, b=0)
    for v in o.data.vertices:
        if v.co.z < (z + .1) * .01: v.co.y *= .72
    n = int((x1 - x0 - .6) / 1.0)
    for i in range(n): cutbox(o, (x0 + .55 + i, -2, z + .22), (x0 + .55 + i + .53, 2, z + 1))
    return bev(o, .035, 1)


def pin(x, z, half, m, r=.24): return lathe('pin', [(-half - .05, r * .7), (-half - .03, r), (half + .03, r), (half + .05, r * .7)], m, (x, 0, z), 'y', 20)
def screw(x, y, z, m, r=.34):
    s = 1 if y > 0 else -1; o = lathe('screw', [(0, r), (s * .10, r), (s * .16, r * .75)], m, (x, y, z), 'y', 24)
    cutbox(o, (x - r - .1, min(y + s * .05, y + s * .3), z - .045), (x + r + .1, max(y + s * .05, y + s * .3), z + .045)); return o


# ------------------------------------------------------------------ the guns.   Each returns {part: (objects, pivot)} and what the code wants to know
def recv(name, S, m, b=0.0):
    """a receiver: flat sides, a rounded top, softened below. S: (x, half width, top, bottom, top radius, bottom radius)"""
    R = []
    for x, a, t, l, rt, rb in S:
        P = round_poly([(-a, l, rb), (a, l, rb), (a, t, rt), (-a, t, rt)], 0, 8); P = np.array(P + [P[0]]); d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))])
        u = np.linspace(0, d[-1], 96, endpoint=False); R.append((x, np.stack([np.interp(u, d, P[:, 0]), np.interp(u, d, P[:, 1])], 1)))
    n = len(R); V = np.concatenate([np.column_stack([np.full(96, x), q]) for x, q in R]); F = [(i * 96 + k, i * 96 + (k + 1) % 96, (i + 1) * 96 + (k + 1) % 96, (i + 1) * 96 + k) for i in range(n - 1) for k in range(96)]
    F += [tuple(reversed(range(96))), tuple((n - 1) * 96 + k for k in range(96))]; return obj(name, V, F, m, 40)


def knurl(o, x0, x1, r, z, n=28, w=.075):
    for i in range(n):
        a = 2 * math.pi * i / n; boolean(o, lathe('k', [(x0, w), (x1, w)], cutm(), (0, r * math.cos(a), z + r * math.sin(a)), k=8))


def ghost(name, m, x, z, zs, half=.95, r=.34):
    """a back sight with a hole to look through, and a wing each side of it"""
    o = plate(name, [(x - 1.1, z), (x + 1.3, z), (x + 1.1, z + .5, .15), (x + .25, zs + .75, .35), (x - .25, zs + .75, .35), (x - .9, z + .5, .15)], half, m, b=0)
    cutbox(o, (x - 3, -half * .58, z + .55), (x + 3, -.62, zs + 2)); cutbox(o, (x - 3, .62, z + .55), (x + 3, half * .58, zs + 2)) if half * .58 > .66 else None
    boolean(o, lathe('h', [(x - 3, r), (x + 3, r)], cutm(), (0, 0, zs), k=32)); return bev(o, .06)


def post(name, m, x, z, zs, half=.95):
    b = plate(name + 'b', [(x - 1.7, z), (x + 1.7, z), (x + 1.3, z + .55, .12), (x - 1.3, z + .55, .12)], half, m, b=.08)
    e = [plate(name + 'e', [(x - 1.0, z + .3), (x + 1.0, z + .3), (x + .55, zs + .35, .4), (x - .35, zs + .35, .4)], .11, m, y=k * (half - .13), b=.06) for k in (-1, 1)]
    p = plate(name + 'p', [(x - .55, z + .3), (x + .5, z + .3), (x + .16, zs, .04), (x - .12, zs, .04)], .10, m, b=.03)
    return [b, p, lathe('dot', [(x - .19, .02), (x - .18, .075), (x - .10, .075)], mat('dot', dot) if 'dot' not in MATS else MATS['dot'].m, (0, 0, zs - .14), k=14)] + e


def build_pump():
    P, B, S, W, RB, BR, K = mat('parked', parked), mat('blued', blued), mat('polymer', polymer), mat('grain', lambda M: polymer(M, False)), mat('rubber', rubber), mat('bright', bright), mat('black', black)
    z = 1.35; Y = 1.66; tz = z - 2.95
    rec = recv('rec', [(-8.6, 1.42, z + .55, z - 3.0, .9, .4), (-8.3, 1.56, z + .95, z - 3.3, 1.0, .4), (-6.6, Y, z + 1.75, z - 3.95, 1.25, .35), (-4.4, Y, z + 2.02, z - 4.35, 1.3, .3), (13.6, Y, z + 2.02, z - 4.35, 1.3, .3), (14.0, Y - .1, z + 1.92, z - 4.25, 1.25, .3)], P)
    cutbox(rec, (2.2, R_ * 3, z - 1.0), (10.2, R_ * .7, z + 1.30), .25); cutbox(rec, (1.0, -1.2, z - 6), (10.4, 1.2, z - 3.4), .2)
    for k in (-1, 1): cutbox(rec, (-3.4, k * (Y - .045), z - 3.15), (12.9, k * 3, z - 3.05))                                   # the line where the bottom plate meets it
    bev(rec, .05, 2)
    well = box('well', (1.4, -1.25, z - 3.9), (10.0, 1.25, z - 2.4), K, 0); lift = plate('lifter', [(1.2, z - 4.05), (9.6, z - 3.75), (9.6, z - 3.55), (1.2, z - 3.85)], .85, BR, b=.05)
    br = barrel('barrel', 12.0, 61.0, 1.13, .925, B, z, flare=[(14.0, 1.44), (15.3, 1.44), (15.9, 1.24), (18.5, 1.16)]); tube = lathe('tube', [(13.6, 1.24), (50.2, 1.24)], B, (0, 0, tz))
    cap = lathe('cap', [(50.0, 1.24), (50.1, 1.42), (52.4, 1.42), (52.7, 1.30), (53.4, 1.22), (53.6, 1.05), (53.62, .3)], P, (0, 0, tz), k=48); knurl(cap, 50.35, 52.2, 1.45, tz)
    clamp = plate('clamp', [(47.4, tz - .6, .1), (49.2, tz - .6, .1), (49.2, z + .6, .1), (47.4, z + .6, .1)], .62, P, b=.10); rings = [lathe('r', [(47.4, r - .1), (47.5, r), (49.1, r), (49.2, r - .1)], P, (0, 0, q), k=48) for r, q in ((1.36, z), (1.46, tz))]
    lug = [screw(48.3, k * .60, z - 1.48, B, .30) for k in (-1, 1)]
    rl = rail('rail', -3.6, 12.4, z + 1.86, P, .98); zs = z + 4.0; rear = ghost('rear', P, -2.0, z + 2.36, zs); front = post('front', P, 58.2, z + .95, zs, .92)
    st = loft('stock', [(-37.5, 1.72, 6.2, -3.9, 3.0), (-34, 1.84, 6.05, -3.6, 3.0), (-28, 1.90, 4.9, -2.5, 2.8), (-20, 1.84, 3.45, -1.25, 2.6), (-13.5, 1.70, 2.55, -.6, 2.6), (-9.4, 1.62, 2.25, -.35, 3.0), (-8.2, 1.60, 2.2, -.35, 3.2)], S)
    neck = loft('neck', [(-6.4, 1.38, 1.2, -2.6, 3.4), (-5.6, 1.44, 1.5, -2.6, 3.4), (-4.2, 1.46, 1.6, -2.5, 3.4), (-1.9, 1.44, 1.2, -2.9, 3.4)], S, steps=4)
    gp = grip('grip', S, [(5.0, 1.52, 2.7, -.5), (3.6, 1.44, 2.62, -.1), (2.0, 1.40, 2.55, 0.), (.6, 1.36, 2.64, .06), (-.9, 1.38, 2.56, -.04), (-2.5, 1.42, 2.66, 0.), (-4.3, 1.50, 2.8, -.05), (-6.0, 1.58, 2.95, -.1)])
    capg = grip('gcap', W, [(-5.9, 1.62, 3.02, -.1), (-6.35, 1.56, 2.95, -.1)])
    pad = loft('pad', [(-40.0, 1.60, 6.05, -4.1, 3.0), (-39.6, 1.78, 6.28, -4.05, 3.0), (-38.4, 1.82, 6.32, -4.0, 3.0), (-37.4, 1.76, 6.24, -3.92, 3.0)], RB, steps=2)
    for q in (-39.3, -38.8, -38.3): cutbox(pad, (q - .07, -3, -12), (q + .07, 3, 4))
    sling = lathe('sling', [(-.35, .55), (.35, .55)], B, (-31.5, 0, -8.6), 'y', 24)
    gd = guard('guard', W, -1.4, 6.4, z - 4.2, -6.75, .60, .34); tg = trigger('trigger', B, half=.36)
    saf = lathe('safety', [(-Y - .22, .28), (-Y - .16, .34), (Y + .16, .34), (Y + .22, .28)], B, (-2.6, 0, -2.45), 'y', 24); red = lathe('red', [(-Y - .10, .345), (-Y - .05, .345)], mat('redring', lambda M: M.finish((.5, .02, .015), .5, 0., .5, 0., 0)), (-2.6, 0, -2.45), 'y', 24)
    pins = [pin(-4.6, z - 3.3, Y, B), pin(5.2, z - 3.7, Y, B, .22), pin(-1.0, z + .2, Y, B, .16)]
    # what he keeps on the side of it
    sad = plate('saddle', [(-2.4, z - 2.6, .3), (12.0, z - 2.6, .3), (12.0, z + .9, .3), (-2.4, z + .9, .3)], .16, W, y=Y + .16, b=.06); loops = []; shells = []
    H, BS = mat('hull', redhull_up), mat('brass', brass)
    for i in range(6):
        x = -.9 + 2.32 * i; loops.append(lathe('loop', [(z - 2.2, 1.20), (z - .1, 1.20)], W, (x, Y + 1.32, 0), 'z', 28)); boolean(loops[-1], lathe('lc', [(z - 9, 1.06), (z + 9, 1.06)], cutm(), (x, Y + 1.32, 0), 'z', 28))
        q = z - 1.1 + .22 * math.sin(i * 2.4); shells += [lathe('sh', [(q - 3.3, .9), (q - 3.2, 1.0), (q + 1.6, 1.0)], H, (x, Y + 1.32, 0), 'z', 32), lathe('sb', [(q + 1.55, 1.015), (q + 2.95, 1.02), (q + 2.98, 1.10), (q + 3.14, 1.10), (q + 3.18, 1.05), (q + 3.18, .3), (q + 3.12, .28), (q + 3.12, .02)], BS, (x, Y + 1.32, 0), 'z', 32)]
    # the part you work
    fo = loft('fore', [(20.0, 1.85, 1.75, tz, 2.5), (20.7, 2.16, 2.06, tz - .02, 2.5), (24, 2.26, 2.18, tz - .05, 2.5), (30, 2.26, 2.18, tz - .05, 2.5), (35.3, 2.20, 2.10, tz - .02, 2.5), (36.4, 1.88, 1.78, tz, 2.5)], S, steps=4)
    for i in range(13): boolean(fo, lathe('g', [(0, .20), (.01, .20)] if 0 else [(-4, .20), (4, .20)], cutm(), (22.0 + i, 0, tz - 2.28), 'y', 12))
    for k in (-1, 1):
        for i in range(13): boolean(fo, lathe('g', [(tz - 2.2, .17), (tz + .8, .17)], cutm(), (22.0 + i, k * 2.33, 0), 'z', 12))
    ch = lambda: lathe('ch', [(0, 1.42), (60, 1.42)], cutm(), (0, 0, z), k=40); boolean(fo, ch()); bev(fo, .04, 1, 40)
    bars = [plate('bar', [(9.0, tz + .1), (21.5, tz + .1), (21.5, tz + .75), (9.0, tz + .75)], .11, BR, y=k * 1.40, b=.04) for k in (-1, 1)]
    bolt = lathe('bolt', [(2.4, .6), (2.5, 1.2), (9.9, 1.2), (10.1, 1.05)], BR, (0, 0, z + .1), k=40); cutbox(bolt, (7.2, R_ * 3, z - .15), (9.6, R_ * .92, z + .55)); ext = plate('extr', [(6.0, z - .1), (10.0, z - .1), (10.0, z + .45), (6.0, z + .45)], .10, B, y=R_ * 1.12, b=.03)
    return dict(Body=([rec, well, lift, br, tube, cap, clamp, rl, rear, st, neck, gp, capg, pad, sling, gd, saf, red] + front + rings + pins + lug, (0, 0, 0)), Pump=([fo] + bars, (0, 0, 0)), Bolt=([bolt, ext], (0, 0, 0)), Trigger=([tg], (1.9, 0, -2.7)), Saddle=([sad] + loops + shells, (0, 0, 0))), \
        dict(muzzle=(61.0, 0, z), sight_z=zs, port=(6.2, 1.9, z + .2), support=(28.0, 0, tz - .05), support_half=(2.24, 2.16), travel=8.2, load=(5.6, 0, z - 4.6))


def shell():
    B, H = mat('brass', brass), mat('hull', redhull)
    a = lathe('rim', [(-3.5, .9), (-3.46, 1.10), (-3.30, 1.10), (-3.26, 1.02), (-1.9, 1.02), (-1.88, 1.0)], B, k=40); h = lathe('hull', [(-1.95, 1.005), (3.1, 1.005), (3.35, .93), (3.42, .75), (3.25, .25), (3.2, .02)], H, k=40)
    return dict(Shell=([a, h], (0, 0, 0))), dict(muzzle=(0, 0, 0))


def round_(name, x, y, z, r, case, bul, m, axis='x', tip=None, back=1):
    """a cartridge, base at x: brass case, primer, bullet"""
    BS = MATS['brass'].m if 'brass' in MATS else mat('brass', brass); C = mat('copper', copper) if 'copper' not in MATS else MATS['copper'].m
    a = lathe(name + 'c', [(0, .3 * r), (.02, .42 * r), (.0, .46 * r), (0, r * 1.08), (.12, r * 1.12), (.16, r * .98), (.26, r), (case, r)], BS, (x, y, z), axis, 28)
    b = lathe(name + 'b', [(case - .1, r * .93), (case + bul * .45, r * .90), (case + bul * .75, r * .70), (case + bul * .94, r * .36), (case + bul, .02)], C, (x, y, z), axis, 24); return [a, b]


def copper(M):
    n = M.noise(1.8, 5, 0.6); M.finish(M.mix(n, (0.50, 0.235, 0.12), (0.30, 0.125, 0.06)), M.add(0.28, M.mul(n, 0.2)), 1.0, M.noise(12, 3), 0.003, 0.02)


def build_revolver():
    B, BR, W, K = mat('blued', blued), mat('bright', bright), mat('walnut', lambda M: walnut(M, (0, 0, 1))), mat('black', black)
    z = 1.95; ax = z - 1.08; Y = .86; C0, C1 = 1.9, 6.0
    fr = plate('frame', [(-4.1, -4.0, 1.2), (-3.5, -1.9, 1.6), (-2.2, -.6, 1.6), (-1.75, 1.5, 1.6), (-.6, z + 1.62, 1.8), (8.0, z + 1.62, .5), (8.6, z + 1.2, .4), (8.6, -.6, 1.4), (7.6, -2.0, 1.6), (6.0, -2.3, .8), (2.2, -2.45, 1.0), (.5, -3.1, 1.6), (-1.1, -6.0, .8), (-2.8, -9.4, .5), (-4.6, -10.4, .4), (-6.0, -9.7, .5), (-4.7, -6.0, 1.0)], Y * .82, B, b=0)
    cutbox(fr, (C0, -3, ax - 2.08), (C1 + .12, 3, ax + 1.98), .1); cutbox(fr, (-2.6, -.24, -.4), (.5, .24, z + 3))                      # the cylinder's window, the hammer's slot
    bev(fr, .27, 5)
    shield = [plate('sh', [(.75, ax - 1.75, .9), (1.88, ax - 1.9, .1), (1.88, ax + 1.75, .1), (.95, ax + 1.6, .9)], .55, B, y=k * 1.08, b=.18, seg=3) for k in (-1, 1)]
    L = 18.6; br = barrel('barrel', 7.6, L, .98, .455, B, z, crown=.18); lug = plate('lug', [(7.8, -1.55, .3), (15.6, -.95, .6), (17.9, .2, .7), (17.9, z - .5), (7.8, z - .5)], .60, B, b=.20, seg=3)
    rib = plate('rib', [(8.0, z + .7), (18.0, z + .7), (17.7, z + 1.35, .1), (8.0, z + 1.35)], .42, B, b=.05); zs = z + 2.15
    for i in range(14): cutbox(rib, (8.6 + i * .5, -.36, z + 1.29), (8.72 + i * .5, .36, z + 2))
    fs = plate('fs', [(15.2, z + 1.3), (17.6, z + 1.3), (17.4, zs, .06), (17.1, zs, .06)], .16, B, b=.03); ins = plate('ins', [(16.15, zs - .62), (17.42, zs - .62), (17.41, zs - .03), (17.12, zs - .03)], .165, mat('orange', lambda M: M.finish((.55, .075, .012), .5, 0., .5, 0., 0)), b=0)
    rs = plate('rs', [(-1.0, z + 1.45), (2.2, z + 1.45), (2.2, z + 1.85, .1), (-.2, z + 1.95), (-.35, zs + .03, .05), (-.95, zs + .03, .05)], .62, B, b=.04); cutbox(rs, (-2, -.17, zs - .30), (1, .17, zs + 1))
    gp = grip('grip', W, [(3.9, .72, 1.0, -1.25), (3.0, 1.02, 1.55, -.95), (1.7, 1.34, 2.0, -.50), (.4, 1.46, 2.25, -.22), (-1.0, 1.44, 2.30, -.08), (-2.4, 1.46, 2.38, -.02), (-4.0, 1.58, 2.62, .02), (-5.6, 1.74, 2.85, .0)], n=2.5)
    med = [lathe('med', [(k * 1.50, .42), (k * 1.58, .40), (k * 1.60, .2)], BR, tuple(GRIP - UP * .3), 'y', 24) for k in (-1, 1)]
    gd = guard('guard', B, -.2, 6.5, -2.1, -6.2, .46, .30); tg = trigger('trigger', BR, (2.9, -2.0), .36, 3.1, (2.05, -4.25))
    hm = plate('hammer', [(.9, -.5, .3), (1.0, .9, .3), (.95, z + .25, .1), (.25, z + .45, .3), (-.5, z + 1.0, .2), (-1.75, z + 1.75, .25), (-2.05, z + 1.35, .15), (-1.0, z + .3, .5), (-.6, .6, .5), (-.3, -.6, .3)], .22, BR, b=.05)
    for i in range(5): cutbox(hm, (-2.1 + i * .22, -1, z + 1.40 + i * .02), (-2.02 + i * .22, 1, z + 2.2))
    latch = plate('latch', [(-1.5, .5, .2), (.3, .5, .2), (.3, 1.3, .2), (-1.5, 1.2, .3)], .12, B, y=Y * .82 + .10, b=.06)
    scr = [screw(6.9, R_ * Y * .82, -1.45, B, .24), screw(-1.1, R_ * Y * .82, -1.0, B, .24), screw(1.4, R_ * Y * .82, -2.1, B, .20)]
    cy = lathe('cyl', [(C0 + .03, 1.55), (C0 + .1, 1.93), (C1 - .35, 1.93), (C1 - .08, 1.72), (C1 - .06, .5)], B, (0, 0, ax), k=72, sharp=30); rounds = []
    for i in range(6):
        a = math.pi / 3 * i; y, q = 1.08 * math.sin(a), ax + 1.08 * math.cos(a); boolean(cy, lathe('c', [(-2, .50), (20, .50)], cutm(), (0, y, q), k=28)); rounds += round_('r%d' % i, C0 + .02, y, q, .478, 3.2, .75, BR)
        a += math.pi / 6; boolean(cy, lathe('f', [(C0 + 1.55, .02), (C0 + 1.75, .42), (C0 + 2.2, .58), (20, .58)], cutm(), (0, 2.28 * math.sin(a), ax + 2.28 * math.cos(a)), k=24))
        a -= .22; boolean(cy, lathe('n', [(C0 + .8, .14), (C0 + 1.25, .14)], cutm(), (0, 2.0 * math.sin(a), ax + 2.0 * math.cos(a)), k=10))
    bev(cy, .03, 1, 30); star = lathe('star', [(C0 - .12, .3), (C0 - .1, .55), (C0 + .1, .55)], BR, (0, 0, ax), k=6, sharp=20)
    rod = lathe('rod', [(C1 - .2, .30), (C1 + 5.8, .30), (C1 + 5.9, .36), (C1 + 6.9, .36), (C1 + 7.0, .28)], BR, (0, 0, ax), k=24); hz = -1.25; crane = plate('crane', [(C1 + .14, hz - .55, .5), (C1 + 1.1, hz - .55, .5), (C1 + 1.1, ax + .55, .5), (C1 + .14, ax + .55, .5)], .46, B, b=.10)
    return dict(Body=([fr, br, lug, rib, fs, ins, rs, gp, gd, latch] + shield + med + scr, (0, 0, 0)), Cylinder=([cy, star], (0, 0, ax)), Rounds=(rounds, (0, 0, ax)), Crane=([crane, rod], (0, .45, hz)), Hammer=([hm], (.3, 0, -.2)), Trigger=([tg], (2.9, 0, -2.0))), \
        dict(muzzle=(L, 0, z), trigger=(2.05, 0, -4.25), sight_z=zs, axis_z=ax, hinge=(0, .45, hz), port=(3.8, -3, ax), support=None)


def build_smg():
    P, S, A, BR, K, B = mat('parked', parked), mat('polymer', polymer), mat('anodised', anodised), mat('bright', bright), mat('black', black), mat('blued', blued)
    z = 1.15; Y = 1.45
    up = recv('upper', [(-10.0, 1.30, z + 1.45, z - 1.55, .8, .2), (-9.6, Y, z + 1.72, z - 1.65, 1.0, .2), (15.6, Y, z + 1.72, z - 1.65, 1.0, .2), (16.0, Y - .1, z + 1.6, z - 1.55, .95, .2)], P)
    cutbox(up, (5.4, R_ * 3, z - .55), (10.0, R_ * .7, z + .95), .15); cutbox(up, (1.0, .9, z + .62), (15.0, 3, z + 1.0))                              # where they come out; the handle's slot
    for i in range(5): cutbox(up, (-8.6 + i * .75, -3, z - .9), (-8.3 + i * .75, 3, z + .5))
    bev(up, .05, 2)
    lo = plate('lower', [(-10.0, z - 1.6, .3), (15.0, z - 1.6, .2), (15.0, z - 3.2, .5), (13.5, z - 4.3, .4), (13.2, -8.2, .3), (8.3, -8.2, .3), (8.1, -4.4, .5), (6.6, -3.2, .3), (-1.0, -3.2, .3), (-5.8, -2.2, 1.2), (-10.0, z - 3.0, .6)], 1.38, S, b=.16, seg=3)
    cutbox(lo, (8.75, -.98, -12), (12.75, .98, 0)); [cutbox(lo, (8.9 + i * .72, k * 1.33, -7.7), (9.25 + i * .72, k * 3, -4.8)) for i in range(5) for k in (-1, 1)]
    gp = grip('grip', S, [(4.6, 1.34, 2.5, -.3), (3.0, 1.40, 2.54, 0.), (1.6, 1.38, 2.5, .02), (.5, 1.35, 2.62, .06), (-1.0, 1.37, 2.55, -.03), (-2.6, 1.42, 2.66, 0.), (-4.3, 1.48, 2.78, -.03), (-6.0, 1.54, 2.9, -.1)]); cap = grip('gcap', K, [(-5.9, 1.50, 2.84, -.1), (-6.15, 1.46, 2.8, -.1)])
    gd = guard('guard', S, -1.2, 7.0, -2.7, -6.7, .58, .36); tg = trigger('trigger', B, (1.9, -2.7), .34)
    hg = recv('hand', [(15.4, 1.5, z + 1.5, z - 2.6, .8, .6), (15.8, 1.75, z + 1.62, z - 2.9, .9, .7), (26.6, 1.72, z + 1.6, z - 2.8, .9, .7), (27.0, 1.45, z + 1.4, z - 2.5, .8, .6)], S)
    for i in range(5):
        for k in (-1, 1): cutbox(hg, (17.2 + i * 1.8, k * 1.45, z - .45), (18.4 + i * 1.8, k * 3, z + .65), .12)
    fgx = 21.6; fg = loft('fg', [(-11.4, 1.45, 1.62, 0, 2.6), (-11.0, 1.62, 1.80, 0, 2.6), (-8.4, 1.50, 1.68, 0, 2.6), (-5.6, 1.52, 1.72, 0, 2.6), (-3.2, 1.60, 2.0, 0, 2.6), (-1.6, 1.62, 2.5, 0, 2.8)], S, steps=4)
    for v in fg.data.vertices: x, y, q = v.co; v.co = (fgx * .01 + q - (x + .07) * .10, y, x)
    for i in range(6): cutbox(fg, (fgx - 3, -3, -10.3 + i * .95), (fgx - 1.45 + i * .095, 3, -10.1 + i * .95)) if 0 else None
    br = barrel('barrel', 26.0, 31.2, .80, .45, B, z, crown=.1); fh = barrel('fh', 29.4, 34.0, 1.08, .55, B, z, crown=.2, deep=3.0, flare=[(29.6, 1.15), (30.6, 1.15), (30.8, 1.05)])
    for i in range(6): a = math.pi / 3 * i + .5; boolean(fh, lathe('s', [(31.3, .17), (33.2, .17)], cutm(), (0, 1.1 * math.cos(a), z + 1.1 * math.sin(a)), k=12))
    rl = rail('rail', -9.0, 14.8, z + 1.60, A, .98); zs = z + 4.1; rear = ghost('rear', A, -6.4, z + 2.1, zs, .95, .30); fr = post('front', A, 24.2, z + 1.5, zs, .90)
    rods = [lathe('rod', [(-30.0, .42), (-9.4, .42)], P, (0, k * 1.02, z - .1), k=20) for k in (-1, 1)]; blk = plate('blk', [(-11.6, z - 1.7, .3), (-9.7, z - 1.7, .1), (-9.7, z + 1.1, .1), (-11.6, z + 1.1, .3)], 1.62, P, b=.14)
    butt = plate('butt', [(-31.4, z - 9.6, .8), (-29.8, z - 9.6, .3), (-29.4, z - 1.6, .6), (-29.0, z + 1.0, .5), (-30.6, z + 1.4, .4), (-31.2, z - 1.0, .8)], 1.55, S, b=.22, seg=3); [cutbox(butt, (-31.6, -3, z - 9.2 + i * .8), (-31.05, 3, z - 9.0 + i * .8)) for i in range(11)]
    sel = [plate('sel', [(-4.6, -1.75, .25), (-2.6, -1.95, .25), (-2.6, -1.55, .2), (-4.6, -1.2, .25)], .14, B, y=k * 1.50, b=.05) for k in (-1, 1)]; pins = [pin(-6.8, -.9, 1.38, B, .2), pin(6.2, -1.2, 1.38, B, .2), pin(14.0, -1.2, 1.38, B, .22)]
    bolt = box('bolt', (4.8, R_ * 1.32, z - .5), (10.6, .6, z + .9), BR, .1); cutbox(bolt, (8.6, R_ * 3, z - .1), (10.0, R_ * 1.18, z + .5))
    ch = lathe('ch', [(0, .30), (1.0, .30), (1.05, .46), (2.3, .46), (2.4, .36)], B, (13.4, 1.0, z + .81), 'y', 24); knurl_y = None
    mg = plate('mag', [(8.95, -.6), (12.55, -.6), (12.55, -7.0), (13.0, -13.0), (14.0, -20.6), (10.3, -21.1), (9.35, -13.4), (8.95, -7.2)], .86, P, b=.14, seg=3); floor = plate('mfl', [(10.05, -21.0, .1), (14.2, -20.45, .1), (14.3, -21.1, .2), (10.05, -21.7, .2)], 1.02, S, b=.08)
    for i in range(9): boolean(mg, lathe('w', [(-3, .16), (3, .16)], cutm(), (12.15 + max(0, i - 2) * .17, 0, -8.9 - i * 1.25), 'y', 12))
    rd = round_('mr', 9.3, 0, -.25, .47, 1.9, .95, BR)
    return dict(Body=([up, lo, gp, cap, gd, hg, fg, br, fh, rl, rear, blk, butt] + fr + rods + sel + pins, (0, 0, 0)), Bolt=([bolt, ch], (0, 0, 0)), Mag=([mg, floor] + rd, (0, 0, 0)), Trigger=([tg], (1.9, 0, -2.7))), \
        dict(muzzle=(34.0, 0, z), sight_z=zs, port=(7.7, 1.7, z + .2), support=(fgx + .75, 0, -7.0), support_half=(1.52, 1.72), travel=5.0)


def build_sawn():
    B, BR, W, WX, BS = mat('blued', blued), mat('bright', bright), mat('walnut', lambda M: walnut(M, (0, 0, 1), .9)), mat('walnutx', lambda M: walnut(M, (1, 0, 0), .9)), mat('brass', brass)
    z = 1.3; sp = 1.21; H = (4.4, -1.75)
    fr = plate('frame', [(-3.7, -3.3, .5), (-3.0, -.6, 1.6), (-2.8, z + .75, .5), (-1.9, z + 1.35, .5), (-.2, z + 1.35, .1), (-.2, z - 1.45, .1), (5.0, z - 1.5, .5), (5.7, -1.7, .7), (4.8, -2.75, 1.0), (1.6, -2.95, .8), (-.6, -3.3, .8), (-2.0, -4.3, .5)], 1.80, BR, b=.42, seg=6); cutbox(fr, (-.15, -1.42, z - 1.5), (9, 1.42, 0 - 1.1)) if 0 else None
    fences = [lathe('fence', [(-2.4, .5), (-1.8, 1.0), (-.9, 1.32), (-.22, 1.36)], BR, (0, k * sp, z), k=40) for k in (-1, 1)]
    tang = plate('tang', [(-4.35, -2.1, .1), (-3.75, -.3, .8), (-3.2, z + .35, .8), (-2.4, z + .95, .2), (-2.4, z + 1.25, .2), (-3.6, z + .72, .8), (-4.32, -.2, .8), (-4.85, -2.1, .1)], .46, BR, b=.06); lever = plate('lever', [(-4.7, z + .55, .2), (-3.1, z + 1.12, .3), (-1.0, z + 1.32, .1), (-1.0, z + 1.60, .2), (-3.0, z + 1.60, .5), (-4.5, z + 1.10, .3), (-5.1, z + .75, .2)], .40, BR, b=.12, seg=3)
    gp = grip('grip', W, [(8.6, .85, .9, -3.0), (7.9, 1.25, 1.35, -2.65), (6.8, 1.50, 1.75, -2.0), (5.4, 1.58, 2.1, -1.15), (4.0, 1.54, 2.35, -.62), (2.4, 1.48, 2.45, -.25), (.8, 1.46, 2.56, -.05), (-.8, 1.42, 2.52, 0.), (-2.6, 1.46, 2.62, -.05), (-4.6, 1.62, 2.95, -.35), (-6.4, 1.74, 3.25, -.75), (-7.0, 1.55, 2.95, -.85)], n=2.3)
    gd = guard('guard', B, -1.4, 7.4, -2.8, -6.7, .50, .30); tg = trigger('trigger', BR, (1.9, -2.7), .30, 3.2); tg2 = trigger('trigger2', BR, (4.3, -2.7), .30, 3.0)
    for v in tg2.data.vertices: v.co.x += .0255 if 0 else .027
    ham = []
    for k in (-1, 1): ham.append(plate('ham', [(-3.35, z - 1.55, .6), (-2.35, z - 1.55, .6), (-2.05, z - .5, .6), (-1.95, z + .25, .5), (-1.2, z + .35, .15), (-1.15, z + .85, .15), (-1.9, z + 1.05, .6), (-2.5, z + 1.7, .7), (-3.7, z + 2.35, .2), (-3.95, z + 2.05, .15), (-3.05, z + 1.35, .7), (-2.75, z + .5, .9), (-3.05, z - .5, .8)], .25, BR, y=k * 1.92, b=.09, seg=3))
    pinh = lathe('hinge', [(-2.02, .3), (-1.98, .42), (1.98, .42), (2.02, .3)], BR, (H[0], 0, H[1]), 'y', 28); scr = [screw(-1.4, k * 1.80, -2.2, BR, .3) for k in (-1, 1)] + [screw(1.8, R_ * 1.80, -1.7, BR, .26)]
    L = 33.5; brs = []
    for k in (-1, 1): brs.append(barrel('b%d' % k, -.18, L, 1.12, .925, B, z, k * sp, crown=.05, deep=33.0 if 0 else 9.0, flare=[(.0, 1.36), (5.5, 1.36), (10.0, 1.18)])); boolean(brs[-1], lathe('chm', [(-3, 1.03), (6.9, 1.03), (7.2, .95), (30, .93)], cutm(), (0, k * sp, z), k=40))
    rib = plate('rib', [(-.1, z + .75), (L - .1, z + .75), (L - .1, z + 1.28), (-.1, z + 1.46)], .34, B, b=.04); und = plate('und', [(0, z - 1.5, .2), (6.0, z - 1.5, .2), (7.5, z - 1.0, .3), (L - .2, z - .8), (L - .2, z - .3), (0, z - .3)], .42, B, b=.06); lump = plate('lump', [(.1, -2.55, .4), (3.6, -2.55, .3), (5.2, -2.3, .6), (5.4, z - .9), (.1, z - .9)], .62, BR, b=.08)
    zs = z + 1.85; bead = lathe('bead', [(L - 1.2, .02), (L - 1.12, .16), (L - .95, .22), (L - .78, .16), (L - .7, .02)], BS, (0, 0, zs - .1), k=20); stem = box('stem', (L - 1.05, -.07, z + 1.2), (L - .85, .07, zs - .2), BS, 0)
    fo = loft('fore', [(5.9, 1.9, 1.05, z - 1.75, 2.8), (6.5, 2.35, 1.42, z - 1.62, 2.6), (10, 2.5, 1.62, z - 1.5, 2.5), (16, 2.42, 1.52, z - 1.42, 2.5), (20, 2.2, 1.25, z - 1.3, 2.5), (22.4, 1.7, .8, z - 1.15, 2.4)], WX, steps=5)
    for k in (-1, 1): boolean(fo, lathe('ch', [(0, 1.20), (60, 1.17)], cutm(), (0, k * sp, z), k=40))
    cutbox(fo, (0, -1.3, z - .55), (40, 1.3, z + 3)); esc = lathe('esc', [(0, .5), (.12, .48)], BS, (14, 0, z - 3.08), 'z', 24)
    rnds = []
    for k in (-1, 1): rnds += [lathe('sb', [(-.16, .3), (-.1, .34), (-.16, .38), (-.16, 1.05), (-.10, 1.10), (.05, 1.10), (.10, 1.01), (1.5, 1.01)], BS, (0, k * sp, z), k=36), lathe('sh', [(1.45, 1.0), (6.3, 1.0), (6.5, .7)], mat('hull', redhull) if 'hull' not in MATS else MATS['hull'].m, (0, k * sp, z), k=36)]
    piv = (H[0], 0, H[1])
    return dict(Body=([fr, tang, lever, gp, gd, pinh] + fences + scr, (0, 0, 0)), Barrels=(brs + [rib, und, lump, bead, stem, fo, esc], piv), Rounds=(rnds, piv), HammerL=([ham[1]], (-2.9, 0, z - 1.0)), HammerR=([ham[0]], (-2.9, 0, z - 1.0)), Trigger=([tg, tg2], (1.9, 0, -2.7))), \
        dict(muzzle=(L, 0, z), barrels=sp, sight_z=zs, port=(-1, 0, z), hinge=piv, support=(14.0, 0, z - 1.6), support_half=(2.42, 1.55))


def build_carbine():
    A, S, B, BR, K, P = mat('anodised', anodised), mat('polymer', polymer), mat('blued', blued), mat('bright', bright), mat('black', black), mat('parked', parked)
    z = 2.05; Y = 1.42
    up = recv('upper', [(-9.6, 1.25, z + 1.35, z - 1.95, .7, .2), (-9.2, Y, z + 1.55, z - 2.05, .9, .2), (10.4, Y, z + 1.55, z - 2.05, .9, .2), (10.8, Y - .1, z + 1.45, z - 1.95, .85, .2)], A)
    cutbox(up, (1.4, R_ * 3, z - .95), (8.4, R_ * .7, z + .65), .15); bev(up, .05, 2); defl = plate('defl', [(-.8, z - .9, .2), (1.2, z - .9, .1), (1.2, z + .9, .1), (.2, z + .9, .4)], .28, A, y=R_ * 1.62, b=.12, seg=3)
    lo = plate('lower', [(-9.6, z - 2.05, .2), (10.4, z - 2.05, .15), (10.8, z - 3.0, .3), (10.9, -8.3, .5), (10.5, -9.0, .3), (4.1, -9.0, .3), (3.9, -5.2, .6), (5.2, -3.5, .4), (4.6, -3.2, .2), (-.8, -3.2, .3), (-5.8, -2.4, 1.0), (-9.6, z - 3.6, .8)], 1.24, A, b=.16, seg=3)
    cutbox(lo, (4.9, -.95, -12), (10.0, .95, -.2)); [cutbox(lo, (5.0, k * 1.19, -8.3 + i * .7), (9.9, k * 3, -8.05 + i * .7)) for i in range(4) for k in (-1, 1)]
    gp = grip('grip', S, [(4.4, 1.25, 2.3, -.5), (3.0, 1.38, 2.48, -.05), (1.6, 1.38, 2.5, .02), (.5, 1.35, 2.62, .06), (-1.0, 1.37, 2.54, -.03), (-2.6, 1.42, 2.66, 0.), (-4.3, 1.50, 2.82, -.05), (-6.2, 1.58, 3.0, -.15)]); gd = guard('guard', A, -1.2, 4.9, -2.7, -6.6, .52, .30); tg = trigger('trigger', B, (1.9, -2.7), .33)
    oc = lambda a, h, c: [(-a, -h + c), (-a + c, -h), (a - c, -h), (a, -h + c), (a, h - c), (a - c, h), (-a + c, h), (-a, h - c)]
    hg = recv('hand', [(10.7, 1.75, z + 1.75, z - 1.95, .9, .9), (11.2, 1.95, z + 1.95, z - 2.15, .95, 1.0), (32.6, 1.92, z + 1.95, z - 2.1, .95, 1.0), (33.0, 1.75, z + 1.8, z - 1.95, .9, .9)], A); boolean(hg, lathe('in', [(5, 1.5), (60, 1.5)], cutm(), (0, 0, z), k=40))
    for i in range(6):
        for k in (-1, 1): cutbox(hg, (12.6 + i * 3.3, k * 1.6, z - .55), (14.7 + i * 3.3, k * 3, z + .55), .25); cutbox(hg, (12.6 + i * 3.3, k * 1.0 - .28, z - 4), (14.7 + i * 3.3, k * 1.0 + .28, z - 1.6), .15) if i > 3 else None
    cover = recv('cover', [(12.4, 2.08, z - .75, z - 2.32, .2, 1.05), (12.7, 2.16, z - .70, z - 2.40, .2, 1.1), (30.6, 2.16, z - .70, z - 2.40, .2, 1.1), (30.9, 2.08, z - .75, z - 2.32, .2, 1.05)], S)
    for i in range(18): boolean(cover, lathe('g', [(-4, .13), (4, .13)], cutm(), (13.4 + i, 0, z - 2.46), 'y', 10))
    br = barrel('barrel', 11.0, 47.0, .92, .29, B, z, crown=.1); gb = plate('gas', [(33.6, z - 1.1, .3), (37.0, z - 1.1, .3), (36.6, z + 1.9, .3), (34.0, z + 1.9, .3)], .95, B, b=.18); gt = lathe('gt', [(11, .26), (35, .26)], BR, (0, 0, z + 1.3), k=14)
    fh = barrel('fh', 45.2, 50.2, 1.10, .55, B, z, crown=.15, deep=3.6, flare=[(45.4, 1.13), (46.4, 1.13), (46.6, 1.08)])
    for i in range(5): a = 2 * math.pi / 5 * i + math.pi / 2; boolean(fh, lathe('s', [(47.2, .19), (49.6, .19)], cutm(), (0, 1.1 * math.cos(a), z + 1.1 * math.sin(a)), k=12))
    rl = rail('rail', -8.8, 10.6, z + 1.42, A, 1.0); rl2 = rail('rail2', 11.4, 32.4, z + 1.82, A, 1.0); zs = z + 5.0; rear = ghost('rear', P, -5.0, z + 1.95, zs, 1.0, .28); fr = post('front', P, 30.2, z + 2.3, zs, .98)
    tube = lathe('buf', [(-30.5, 1.46), (-9.4, 1.46)], A, (0, 0, z - .6), k=40); nut = lathe('nut', [(-11.0, 1.62), (-10.9, 1.78), (-9.9, 1.78), (-9.6, 1.6)], P, (0, 0, z - .6), k=40)
    st = plate('stock', [(-34.6, z - 12.4, 1.0), (-33.0, z - 12.6, .5), (-31.4, z - 9.6, 1.0), (-26.5, z - 3.6, 1.6), (-16.0, z - 2.9, .6), (-15.8, z + 1.0, .7), (-22.0, z + 1.75, .8), (-33.6, z + 1.6, .8), (-34.0, z - 3.0, .5)], 1.95, S, b=.42, seg=4, holes=[(round_poly([(-32.4, z - 8.2), (-31.3, z - 8.0), (-28.0, z - 4.0), (-32.4, z - 3.6)], .6),)])
    pad = plate('pad', [(-35.6, z - 12.3, .7), (-34.4, z - 12.6, .2), (-33.8, z - 3.0, .3), (-33.4, z + 1.55, .2), (-34.6, z + 1.7, .6), (-35.0, z - 3.0, .5)], 1.80, mat('rubber', rubber), b=.25, seg=3); [cutbox(pad, (-36, -3, z - 11.8 + i * .9), (-35.0 if i < 9 else -34.6, 3, z - 11.55 + i * .9)) for i in range(14)]
    ch = plate('charge', [(-11.2, z + .95, .2), (-9.4, z + .95), (-9.4, z + 1.5), (-11.0, z + 1.5, .2)], 1.55, A, b=.10)
    bolt = lathe('bolt', [(.6, .6), (.7, 1.12), (8.6, 1.12), (8.8, 1.0)], BR, (0, 0, z - .15), k=40); cutbox(bolt, (6.0, R_ * 3, z - .5), (8.0, R_ * .85, z + .3)); dc = plate('dust', [(1.5, z - 2.35), (8.3, z - 2.35), (8.3, z - 1.05), (1.5, z - 1.05)], .06, A, y=R_ * 1.55, b=.03)
    sel = [plate('sel', [(-5.2, -1.5, .3), (-3.2, -1.6, .25), (-3.2, -1.15, .2), (-5.2, -.7, .3)], .13, B, y=k * 1.36, b=.05) for k in (-1, 1)]; rel = plate('rel', [(4.2, -2.6, .2), (5.3, -2.6, .2), (5.3, -1.4, .2), (4.2, -1.4, .2)], .14, B, y=R_ * 1.36, b=.05); catch = plate('catch', [(1.8, -1.6, .2), (3.4, -1.6, .2), (3.2, .4, .3), (2.0, .4, .3)], .13, B, y=1.36, b=.05); pins = [pin(-7.8, z - 2.75, 1.24, B, .3), pin(9.6, z - 2.65, 1.24, B, .3), pin(-1.4, -1.0, 1.24, B, .18), pin(2.9, -2.4, 1.24, B, .16)]
    mg = plate('mag', [(4.95, -.4), (9.85, -.4), (9.9, -9.0), (10.6, -14.0), (12.3, -19.6), (7.2, -21.3), (5.7, -15.0), (5.0, -9.2)], .88, S, b=.18, seg=3); fl = plate('mfl', [(6.9, -21.2, .1), (12.5, -19.45, .1), (12.8, -20.2, .2), (7.0, -22.0, .2)], 1.12, S, b=.12)
    for k in (-1, 1):
        for i in range(8): cutbox(mg, (5.6 + max(0, i - 1) * .13, k * .82, -11.2 - i * .95), (10.3 + max(0, i - 1) * .24, k * 3, -10.8 - i * .95))
    rd = round_('mr', 5.1, 0, -.1, .47, 3.7, 1.0, BR)
    return dict(Body=([up, defl, lo, gp, gd, hg, cover, br, gb, gt, fh, rl, rl2, rear, tube, nut, st, pad, dc, rel, catch] + fr + sel + pins, (0, 0, 0)), Bolt=([bolt], (0, 0, 0)), Charge=([ch], (0, 0, 0)), Mag=([mg, fl] + rd, (0, 0, 0)), Trigger=([tg], (1.9, 0, -2.7))), \
        dict(muzzle=(50.2, 0, z), sight_z=zs, port=(5.0, 1.7, z), support=(22.0, 0, z - .35), support_half=(2.12, 2.05), travel=6.5)


def case():
    """what comes out of the pistol: rim, groove, a wall you can see the thickness of, black inside"""
    B, K = mat('brass', brass), mat('black', black)
    o = lathe('case', [(-1.14, .02), (-1.14, .26), (-1.12, .28), (-1.12, .52), (-1.10, .60), (-1.02, .60), (-.99, .515), (-.93, .515), (-.88, .60), (1.10, .598), (1.14, .585), (1.14, .555), (1.08, .545), (.95, .54)], B, (0, 0, 0), 'z', 40)
    i = lathe('in', [(.97, .543), (-.80, .53), (-.84, .02)], K, (0, 0, 0), 'z', 40)
    return dict(Case=([o, i], (0, 0, 0))), dict(muzzle=(0, 0, 0))


BUILDS = dict(Shell=shell, Case=case, Pump=build_pump, Revolver=build_revolver, SMG=build_smg, Sawn=build_sawn, Carbine=build_carbine)



# ------------------------------------------------------------------ out
def tag(parts):
    """each part's faces remember which part they were"""
    for i, (n, (objs, piv)) in enumerate(parts.items()):
        for o in objs:
            apply(o); at = o.data.attributes.new('part', 'INT', 'FACE'); at.data.foreach_set('value', [i] * len(o.data.polygons))


def split(o, parts, name):
    out = {}
    for i, (n, (_, piv)) in enumerate(parts.items()):
        q = o.copy(); q.data = o.data.copy(); q.name = q.data.name = 'SM_AH_%s_%s' % (name, n); bpy.context.collection.objects.link(q)
        v = np.zeros(len(q.data.polygons), int); q.data.attributes['part'].data.foreach_get('value', v)
        bm = bmesh.new(); bm.from_mesh(q.data); bm.faces.ensure_lookup_table(); bmesh.ops.delete(bm, geom=[bm.faces[k] for k in np.nonzero(v != i)[0]], context='FACES')
        bmesh.ops.translate(bm, verts=bm.verts, vec=[-c * .01 for c in piv]); bm.to_mesh(q.data); bm.free(); q.data.attributes.remove(q.data.attributes['part']); out[n] = q
    return out


def stage(objs, name, folder, views):
    sc = bpy.context.scene; w = bpy.data.worlds.new('w'); sc.world = w; w.use_nodes = True
    w.node_tree.nodes['Background'].inputs[0].default_value = (.30, .32, .36, 1); w.node_tree.nodes['Background'].inputs[1].default_value = .5
    for loc, e, size, col in (((.25, -1.1, 1.2), 30, .5, (1, .95, .88)), ((1.1, .8, .7), 16, .25, (.8, .88, 1.)), ((-.7, -.5, 1.0), 10, .3, (1, 1, 1)), ((.2, -.9, -.6), 5, .5, (1, .9, .8))):
        l = bpy.data.objects.new('l', bpy.data.lights.new('l', 'AREA')); l.data.energy = e; l.data.size = size; l.data.color = col; l.location = loc
        l.rotation_mode = 'QUATERNION'; l.rotation_quaternion = (Vector((.1, 0, 0)) - l.location).to_track_quat('-Z', 'Y'); bpy.context.collection.objects.link(l)
    cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); bpy.context.collection.objects.link(cam); sc.camera = cam; cam.data.clip_start = .01
    sc.render.engine = 'CYCLES'; sc.cycles.samples = 14; sc.cycles.use_denoising = True; sc.view_settings.view_transform = 'AgX'
    for t, c, look, lens, res in views:
        cam.location = c; cam.rotation_mode = 'QUATERNION'; cam.data.lens = lens; cam.rotation_quaternion = (Vector(look) - Vector(c)).to_track_quat('-Z', 'Y')
        sc.render.resolution_x, sc.render.resolution_y = res; sc.render.filepath = os.path.join(folder, '%s_%s.png' % (name, t)); bpy.ops.render.render(write_still=True)


def main():
    os.makedirs(OUT, exist_ok=True)
    for name in WHICH:
        bpy.ops.wm.read_factory_settings(use_empty=True); MATS.clear()
        parts, info = BUILDS[name](); tag(parts); every = [o for p in parts.values() for o in p[0]]
        x0 = min(v.co.x for o in every for v in o.data.vertices); x1 = max(v.co.x for o in every for v in o.data.vertices); mid = (x0 + x1) / 2; L = x1 - x0
        views = (('side', (mid, -1.25 * L, .12), (mid, 0, -.02), 36, (1500, 520)), ('back', (-.36 * L - .12, -.34, .26), (.10, 0, 0), 40, (900, 620)), ('mid', (.10, -.42, .10), (.06, 0, -.02), 40, (900, 620)), ('front', (x1 + .16, -.30, .14), (x1 - .14, 0, 0), 45, (900, 620)))
        if LOOK:
            os.makedirs(PREVIEW, exist_ok=True); stage(every, name, PREVIEW, views); print(name, sum(len(o.data.polygons) for o in every), 'faces'); continue
        o = join(every, name); unwrap(o); print(name, len(o.data.polygons), 'triangles', flush=True); files = bake(o, name, OUT); m = baked_material(name, files)
        o.data.materials.clear(); o.data.materials.append(m)
        for p in o.data.polygons: p.material_index = 0
        got = split(o, parts, name); bpy.data.objects.remove(o)
        for n, q in got.items():
            for x in bpy.context.selected_objects: x.select_set(False)
            q.select_set(True)
            bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, q.name + '.fbx'), use_selection=True, object_types={'MESH'}, axis_forward='-Z', axis_up='Y', mesh_smooth_type='FACE', add_leaf_bones=False, bake_anim=False, path_mode='STRIP')
        json.dump(dict(info, parts={n: dict(pivot=p[1]) for n, p in parts.items()}), open(os.path.join(OUT, name + '.json'), 'w'), indent=1)
        if PREVIEW:
            os.makedirs(PREVIEW, exist_ok=True)
            for n, q in got.items(): q.location = [c * .01 for c in parts[n][1]]
            stage(got.values(), name, PREVIEW, views)


main()
