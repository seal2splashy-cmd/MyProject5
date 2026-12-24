"""bake_skin.py - adds combat-veteran detail to the Operator MetaHuman body textures (offline, numpy).

Inputs (exported from the editor): T_Body_BC_VT.png (4k), T_Body_N_VT.png (8k), T_Body_SRMF_VT.png (8k),
operator_body_mesh.json (bind-pose verts/tris/per-corner UVs/bones) -> raster_4096.npz (raster.py).
Everything is driven by 3D bind-pose position, so details are continuous across UV seams.
Adds: olive sun-weathered grade, forearm + dorsal hand veins (raised, bluish), solar lentigines + mottling on
sun-exposed (dorsal) skin, sparse forearm hair, healed scars (laceration w/ stitch marks, knuckle nicks,
shrapnel pits), dirt/grime in creases, knuckles, fingertips, nails and palms, smudges on forearms.
Per-texel work only runs on the arm/hand texels (sparse), so it takes seconds, not minutes.
Outputs 4096 BC / N / SRMF PNGs.
"""
import json, os, time
import numpy as np
from PIL import Image

Image.MAX_IMAGE_PIXELS = None
EXP = '/mnt/user-data/uploads/MyProject5/Saved/Exports/'
OUT = '/home/claude/bake/out/'
os.makedirs(OUT, exist_ok=True)
R = 4096
rng = np.random.default_rng(1983)
t0 = time.time()
def tick(msg): print('%-10s %.1fs' % (msg, time.time() - t0), flush=True)

ras = np.load('/home/claude/bake/raster_4096.npz')
POS = ras['pos'].astype(np.float32); NRM = ras['nrm'].astype(np.float32); COV = ras['cov'] > 0
d = json.load(open(EXP + 'operator_body_mesh.json'))
B = {k: np.array(v, np.float32) for k, v in d['bones'].items()}

def unit(v): return v / (np.linalg.norm(v, axis=-1, keepdims=True) + 1e-9)
def smooth(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1); return t * t * (3 - 2 * t)

# ---------------------------------------------------------------- 3D value noise (seam-free)
def _hash(ix, iy, iz, seed):
    h = (ix * 73856093) ^ (iy * 19349663) ^ (iz * 83492791) ^ (seed * 2654435761)
    h = (h ^ (h >> 13)) * 1274126177
    return ((h ^ (h >> 16)) & 0xffff).astype(np.float32) / 65535.0
def vnoise(p, freq, seed):
    q = p * freq; i = np.floor(q).astype(np.int64); f = q - i; f = f * f * (3 - 2 * f)
    out = 0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                w = (f[..., 0] if dx else 1 - f[..., 0]) * (f[..., 1] if dy else 1 - f[..., 1]) * (f[..., 2] if dz else 1 - f[..., 2])
                out = out + w * _hash(i[..., 0] + dx, i[..., 1] + dy, i[..., 2] + dz, seed)
    return out
def fbm(p, freq, octaves, seed, gain=0.5):
    s, a, n = 0, 1, 0
    for o in range(octaves):
        s = s + a * vnoise(p, freq * 2 ** o, seed + o); n += a; a *= gain
    return s / n

# ---------------------------------------------------------------- arm region (sparse)
region = np.zeros((R, R), bool)
for s in 'lr':
    E, W = B['lowerarm_' + s], B['hand_' + s]
    ax = unit(W - E); L = np.linalg.norm(W - E)
    rel = POS - E; along = rel @ ax
    rad = np.linalg.norm(rel - along[..., None] * ax, axis=-1)
    region |= COV & (((along / L > -0.12) & (along / L < 1.0) & (rad < 9.5)) | (np.linalg.norm(POS - W, axis=-1) < 24))
UPPER_FULL = np.zeros((R, R), bool)
for s in 'lr':
    Su, Eu = B['upperarm_' + s], B['lowerarm_' + s]
    ax = unit(Eu - Su); L = np.linalg.norm(Eu - Su)
    rel = POS - Su; along = rel @ ax
    rad = np.linalg.norm(rel - along[..., None] * ax, axis=-1)
    UPPER_FULL |= COV & (along / L > 0.05) & (along / L < 1.02) & (rad < 11.0)
region |= UPPER_FULL
IY, IX = np.nonzero(region)
pos = POS[IY, IX]; nrm = unit(NRM[IY, IX]); N = len(pos)
tick('region %d' % N)

# texel size in mm (for slope-correct normals), full image then gathered
dpx = np.linalg.norm(np.roll(POS, -1, 1) - POS, axis=-1)
mm_full = np.where((dpx > 0) & (dpx < 0.3), dpx, 0) * 10
mm_px = mm_full[IY, IX]; mm_px = np.where(mm_px > 0.02, mm_px, np.median(mm_px[mm_px > 0.02]))

albedo_mul = np.ones((N, 3), np.float32)
mix_rgb = np.zeros((N, 3), np.float32); mix_a = np.zeros(N, np.float32)
height = np.zeros(N, np.float32)          # mm
rough_add = np.zeros(N, np.float32)
def mix_in(mask, col):
    a = np.clip(mask, 0, 1)
    mix_rgb[:] = mix_rgb * (1 - a[:, None]) + np.array(col, np.float32) * a[:, None]
    mix_a[:] = 1 - (1 - mix_a) * (1 - a)

sides = {}
for s in 'lr':
    E, W = B['lowerarm_' + s], B['hand_' + s]
    ax = W - E; L = float(np.linalg.norm(ax)); ax = ax / L
    rel = pos - E; along = rel @ ax; t = along / L
    radial = rel - along[:, None] * ax; rad = np.linalg.norm(radial, axis=-1)
    hand = (t >= 0.97) & (np.linalg.norm(pos - W, axis=-1) < 23)
    fore = (t > -0.05) & (t < 0.97) & (rad < 8.5)
    top = IY < 0.2 * R                                           # backs of the hands live at the top of the UVs
    dorsal_h = unit(nrm[hand & top].mean(0)); palmar_h = unit(nrm[hand & ~top].mean(0))
    dors = unit(dorsal_h - palmar_h)
    dref = unit(dors - (dors @ ax) * ax)
    thumbdir = B['thumb_01_' + s] - W
    thumbdir = unit(thumbdir - (thumbdir @ ax) * ax - (thumbdir @ dref) * dref)
    th = np.degrees(np.arctan2(radial @ thumbdir, radial @ dref))   # 0 dorsal, +90 radial, +-180 ventral
    sides[s] = dict(E=E, W=W, ax=ax, L=L, t=t, th=th, rad=rad, hand=hand, fore=fore, dors=dors, thumb=thumbdir)
    print(s, 'forearm %.1fcm' % L, 'hand', hand.sum(), 'forearm', fore.sum())
arm = sides['l']['fore'] | sides['r']['fore'] | sides['l']['hand'] | sides['r']['hand']
dorsal_amt = np.zeros(N, np.float32)
for S in sides.values():
    dorsal_amt = np.maximum(dorsal_amt, np.where(S['hand'], smooth(-0.2, 0.5, nrm @ S['dors']), 0))
    dorsal_amt = np.maximum(dorsal_amt, np.where(S['fore'], smooth(110, 40, np.abs(S['th'])), 0))
tick('frames')

# ---------------------------------------------------------------- veins
def vein_profile(dist_mm, width_mm):
    x = np.clip(dist_mm / (width_mm * 0.75), 0, 1); return (1 - x * x) ** 2   # soft rolled vein, no hard edge
veins = np.zeros(N, np.float32)
meander = {sd: fbm(pos, 0.12, 2, 11 + i) for i, sd in enumerate(range(6))}
vis = fbm(pos, 0.6, 2, 77)
for si, (s, S) in enumerate(sides.items()):
    t, th, rad = S['t'], S['th'], S['rad']
    circ_mm = rad * 10
    def fv(th_of_t, width, depth, ta, tb, k):
        tt = np.clip(t, 0, 1)
        th_c = th_of_t(tt) + 18 * (meander[(k + si) % 6] - 0.5)
        dth = (th - th_c + 180) % 360 - 180
        m = vein_profile(np.abs(np.radians(dth)) * circ_mm, width) * S['fore']
        return m * smooth(ta, ta + 0.08, t) * smooth(tb, tb - 0.08, t) * (0.7 + 0.6 * vis) * depth
    v = np.zeros(N, np.float32)
    v = np.maximum(v, fv(lambda x: 78 - 25 * x, 3.6, 1.0, 0.02, 0.98, 0))           # cephalic (radial)
    v = np.maximum(v, fv(lambda x: -105 + 15 * x, 3.2, 0.8, 0.15, 0.96, 1))         # basilic (ulnar)
    v = np.maximum(v, fv(lambda x: 175 - 30 * x, 2.6, 0.55, 0.05, 0.7, 2))          # median antebrachial
    v = np.maximum(v, fv(lambda x: 20 + 50 * x, 2.4, 0.6, 0.35, 0.95, 3))           # dorsal branch
    v = np.maximum(v, fv(lambda x: 140 - 160 * np.clip(x, 0, 0.25), 3.0, 0.7, -0.05, 0.25, 4))  # median cubital
    # dorsal hand venous network (hand-local 2D, mm)
    W = S['W']; hx = unit(B['middle_01_' + s] - W); hy = unit(np.cross(S['dors'], hx))
    def to2(p): q = p - W; return np.stack([q @ hx, q @ hy], -1) * 10
    hm = S['hand'] & (nrm @ S['dors'] > 0.0)
    P2 = to2(pos[hm])
    k = {n: to2(B['%s_01_%s' % (n, s)]) for n in ('index', 'middle', 'ring', 'pinky')}
    wr = to2(W); rad_side = to2(W + S['thumb'] * 2.5); uln_side = to2(W - S['thumb'] * 2.8)
    mids = [(k['index'] + k['middle']) / 2, (k['middle'] + k['ring']) / 2, (k['ring'] + k['pinky']) / 2]
    web = to2((B['index_01_' + s] + B['thumb_02_' + s]) * 0.5)          # thumb web
    vrng = np.random.default_rng(7 + (s == 'r'))
    def vcurve(p0, p1, amp, n=36):
        """smooth random-walk curve from p0 to p1 (mm), endpoints pinned"""
        t = np.linspace(0, 1, n)[:, None]
        base = p0 + (p1 - p0) * t
        d = p1 - p0; nrm2 = np.array([-d[1], d[0]]) / (np.linalg.norm(d) + 1e-6)
        walk = np.cumsum(vrng.normal(0, 1, n)); walk -= np.linspace(walk[0], walk[-1], n)
        walk = np.convolve(walk, np.ones(7) / 7, mode='same'); walk /= (np.abs(walk).max() + 1e-6)
        return base + nrm2 * (walk * amp * np.sin(np.pi * t[:, 0]))[:, None]
    trunk_r = rad_side * 0.9 + wr * 0.1                                 # cephalic origin (thumb side of wrist)
    trunk_u = uln_side * 0.9 + wr * 0.1                                 # basilic origin (little-finger side)
    join_r = mids[0] * 0.45 + trunk_r * 0.35
    join_u = mids[2] * 0.45 + trunk_u * 0.35
    curves = [  # (polyline, width at start mm, width at end mm)
        (vcurve(mids[0] * 0.86, join_r, 3.0), 1.6, 2.6),
        (vcurve(mids[1] * 0.86, (join_r + join_u) * 0.5 + (wr - (join_r + join_u) * 0.5) * 0.15, 3.5), 1.5, 2.4),
        (vcurve(mids[2] * 0.86, join_u, 3.0), 1.5, 2.5),
        (vcurve(join_r, trunk_r, 2.5), 2.6, 3.3),
        (vcurve(join_u, trunk_u, 2.5), 2.5, 3.1),
        (vcurve(web * 0.8 + mids[0] * 0.2, join_r * 0.6 + trunk_r * 0.4, 2.0), 1.3, 2.4),
        (vcurve(join_r * 0.8 + mids[1] * 0.2, join_u * 0.8 + mids[1] * 0.2, 2.5), 1.6, 1.9),   # cross arch
    ]
    jit = (fbm(pos[hm], 0.3, 3, 61) - 0.5) * 1.5
    hv = np.zeros(len(P2), np.float32)
    for poly, w0, w1 in curves:
        nseg = len(poly) - 1
        for i in range(nseg):
            a2, b2 = poly[i], poly[i + 1]
            ab = b2 - a2; tt = np.clip(((P2 - a2) @ ab) / (ab @ ab + 1e-6), 0, 1)
            dist = np.linalg.norm(P2 - (a2 + tt[:, None] * ab), axis=-1) + jit
            wdt = w0 + (w1 - w0) * (i + tt) / nseg
            hv = np.maximum(hv, vein_profile(np.abs(dist), wdt * 1.25))
    fade = smooth(0.30, 0.62, fbm(pos[hm], 0.45, 3, 91))                 # veins dip in and out of view
    hv *= 0.35 + 0.65 * fade
    hv *= (0.75 + 0.5 * fbm(pos[hm], 0.8, 2, 71)) * smooth(0.1, 0.55, nrm[hm] @ S['dors'])
    v[hm] = np.maximum(v[hm], hv)
    veins = np.maximum(veins, v)
height += veins * 0.75
albedo_mul *= 1 - np.clip(veins, 0, 1)[:, None] * np.array([0.10, 0.06, 0.015], np.float32)
tick('veins')

# ---------------------------------------------------------------- sun damage: mottling + weathering + lentigines
mott = fbm(pos, 0.25, 4, 101)
albedo_mul *= 1 + ((mott - 0.5) * 0.14 * dorsal_amt)[:, None] * np.array([0.8, 1.0, 1.1], np.float32)
albedo_mul *= 1 - 0.07 * dorsal_amt[:, None] * np.array([0.0, 0.25, 0.55], np.float32)
upper = UPPER_FULL[IY, IX] & ~arm
albedo_mul *= np.where(upper, 1 + (fbm(pos, 0.2, 4, 131) - 0.5) * 0.10, 1.0)[:, None]
# lentigines: sparse spot field = cellular noise on the surface (distance to random 3D points)
spots = np.zeros(N, np.float32)
cand = np.nonzero(arm & (dorsal_amt > 0.5))[0]
centres = pos[rng.choice(cand, size=min(len(cand), 240), replace=False)]
radii = rng.lognormal(np.log(1.1), 0.45, len(centres)).clip(0.4, 3.2); shades = rng.uniform(0.18, 0.7, len(centres))
cell = 0.6  # cm grid for neighbour search
keys = np.floor(centres / cell).astype(np.int64)
from collections import defaultdict
grid = defaultdict(list)
for i, kk in enumerate(map(tuple, keys)): grid[kk].append(i)
pk = np.floor(pos / cell).astype(np.int64)
irr = 0.55 + 0.9 * fbm(pos, 5.0, 2, 5)                                 # ragged, irregular edges
for kk, idxs in grid.items():
    near = np.all(np.abs(pk - np.array(kk)) <= 1, axis=1)
    if not near.any(): continue
    sub = pos[near]
    for i in idxs:
        dd = np.linalg.norm(sub - centres[i], axis=-1) * 10
        r_ = radii[i] * irr[near]
        spots[near] = np.maximum(spots[near], smooth(r_, r_ * 0.55, dd) * shades[i])
albedo_mul *= 1 - spots[:, None] * np.array([0.20, 0.27, 0.32], np.float32)
tick('sun')

# ---------------------------------------------------------------- scars
def nearest(S, tt, thd):
    sc = np.where(S['fore'], (S['t'] - tt) ** 2 * 400 + ((((S['th'] - thd + 180) % 360) - 180) / 10.0) ** 2, 1e9)
    i = int(np.argmin(sc)); return pos[i], nrm[i]
scar_a = np.zeros(N, np.float32); scar_h = np.zeros(N, np.float32)
wig = (vnoise(pos, 1.2, 5) - 0.5) * 1.2
def line_scar(p0, p1, width_mm, raised_mm):
    global scar_a, scar_h
    ab = p1 - p0; tt = np.clip(((pos - p0) @ ab) / (ab @ ab), 0, 1)
    foot = p0 + tt[:, None] * ab; dcm = np.linalg.norm(pos - foot, axis=-1)
    taper = np.clip(np.sin(np.pi * tt), 0, 1) ** 0.5
    core = smooth(width_mm * 0.5 * taper + 0.2, 0.15, dcm * 10 + wig) * (dcm < 2)
    scar_a = np.maximum(scar_a, core * 0.85); scar_h += core * raised_mm
# 1) left forearm, dorsal-ulnar: 7 cm healed laceration with stitch marks, laid out in surface coords
S = sides['l']; Lmm = S['L'] * 10; rmm = S['rad'] * 10
ta, tb, tha, thb = 0.30, 0.58, -62.0, -38.0
seg_t = np.linspace(0, 1, 40); bow = np.sin(np.pi * seg_t) * 6.0        # slight curve
ct = ta + (tb - ta) * seg_t; cth = tha + (thb - tha) * seg_t + bow
fm = S['fore']
dt_mm = (S['t'][fm, None] - ct[None]) * Lmm
dth_mm = np.radians(((S['th'][fm, None] - cth[None] + 180) % 360) - 180) * rmm[fm, None]
dd = np.sqrt(dt_mm ** 2 + dth_mm ** 2); k = dd.argmin(1); dmin = dd[np.arange(len(k)), k] + wig[fm]
taper = np.clip(np.sin(np.pi * seg_t[k]), 0, 1) ** 0.5
dn = dmin / np.maximum(taper, 0.08)
core = smooth(1.9, 0.2, dn)
widen = smooth(5.0, 1.0, dn) * 0.3                      # flat, spread healed margin
sa_ = np.maximum(core * 0.85, widen); scar_a[fm] = np.maximum(scar_a[fm], sa_); scar_h[fm] += core * 0.35
# stitch marks: pairs of dots across the line
for kk in np.linspace(3, 36, 9).astype(int):
    for off in (-3.2, 3.2):
        nt = ct[kk]; nth = cth[kk]
        ddx = (S['t'][fm] - nt) * Lmm
        ddy = np.radians(((S['th'][fm] - nth + 180) % 360) - 180) * rmm[fm] - off
        dot = smooth(0.9, 0.3, np.sqrt(ddx ** 2 + ddy ** 2))
        scar_a[fm] = np.maximum(scar_a[fm], dot * 0.6); scar_h[fm] += dot * 0.12
# 2) right hand: knuckle nicks + a longer one across the 4th metacarpal
for name, ln in (('index_01_r', 0.9), ('middle_01_r', 0.6), ('ring_metacarpal_r', 1.8)):
    c = B[name] + sides['r']['dors'] * 0.9
    dv = unit(np.cross(sides['r']['dors'], B['middle_01_r'] - B['hand_r'])) * ln * 0.5
    line_scar(c - dv, c + dv, 1.6, 0.2)
# 3) right forearm radial: shrapnel pits
for i in range(6):
    p, _ = nearest(sides['r'], 0.45 + rng.uniform(-0.12, 0.12), 60 + rng.uniform(-25, 25))
    r_mm = rng.uniform(1.5, 4.0)
    dd = np.linalg.norm(pos - p, axis=-1) * 10 * (0.8 + 0.4 * vnoise(pos, 3.0, 300 + i))
    core = smooth(r_mm, r_mm * 0.4, dd); rim = np.clip(smooth(r_mm * 1.6, r_mm, dd) - core, 0, 1)
    scar_a = np.maximum(scar_a, core * 0.8); scar_h -= core * 0.25
    albedo_mul *= 1 - (rim * 0.12)[:, None]
# small cuts: thin healed nicks all over the hands and forearms, a few recent (pink, scabbed)
cut_healed = np.zeros(N, np.float32); cut_recent = np.zeros(N, np.float32); cut_scab = np.zeros(N, np.float32)
crng = np.random.default_rng(4242)
wts = np.zeros(N, np.float32)
for S in sides.values():
    wts += np.where(S['hand'], 1.0 + 1.5 * smooth(0.0, 0.6, nrm @ S['dors']), 0) + np.where(S['fore'], 0.35 + 0.5 * dorsal_amt, 0)
wts = wts / wts.sum()
NCUT = 46
picks = crng.choice(N, size=NCUT, replace=False, p=wts)
for ci, j in enumerate(picks):
    c = pos[j]; n_ = nrm[j]
    t1 = crng.normal(size=3); t1 -= n_ * (t1 @ n_); t1 /= np.linalg.norm(t1) + 1e-9; t2 = np.cross(n_, t1)
    Lmm = float(np.clip(crng.lognormal(np.log(7.0), 0.55), 2.5, 28.0))
    wmm = float(np.clip(0.28 + Lmm * 0.025 + crng.normal(0, 0.06), 0.22, 1.1))
    bow = crng.normal(0, 0.07) * Lmm
    recent = ci % 9 == 0
    near = (np.linalg.norm(pos - c, axis=-1) * 10 < Lmm * 0.5 + 3.0) & (nrm @ n_ > 0.35)
    q = (pos[near] - c) * 10; q -= np.outer(q @ n_, n_)                # tangent-plane mm coords
    u = q @ t1; v = q @ t2
    x = np.clip(2 * u / Lmm, -1, 1)
    centre = bow * (1 - x * x)
    taper = np.sqrt(np.clip(1 - x * x, 0, 1))
    endfade = smooth(1.0, 0.85, np.abs(2 * u / Lmm))
    half = np.maximum(wmm * 0.5 * taper, 0.06)
    d = np.abs(v - centre)
    m = smooth(half + 0.15, half * 0.5, d) * endfade
    if recent:
        cut_recent[near] = np.maximum(cut_recent[near], m)
        cut_scab[near] = np.maximum(cut_scab[near], smooth(half * 0.55 + 0.05, half * 0.2, d) * endfade)
    else:
        cut_healed[near] = np.maximum(cut_healed[near], m * crng.uniform(0.55, 1.0))
cut_healed *= arm; cut_recent *= arm; cut_scab *= arm
height += cut_healed * 0.05 + cut_recent * 0.08 + cut_scab * 0.1
rough_add += -cut_healed * 0.08 + cut_scab * 0.15
print('small cuts', NCUT, 'texels', int((cut_healed > 0.3).sum()), int((cut_recent > 0.3).sum()))
scar_a *= arm; scar_h *= arm
height += scar_h
rough_add -= scar_a * 0.14
tick('scars')

# ---------------------------------------------------------------- dirt & grime
src_n = Image.open(EXP + 'T_Body_N_VT.png').convert('RGB')
NS = np.asarray(src_n.resize((R, R), Image.BOX), np.float32) / 127.5 - 1.0
tick('normal in')
div = (np.roll(NS[..., 0], -1, 1) - np.roll(NS[..., 0], 1, 1)) + (np.roll(NS[..., 1], -1, 0) - np.roll(NS[..., 1], 1, 0))
import cv2
divb = cv2.GaussianBlur(div.astype(np.float32), (0, 0), 7)
crease = smooth(0.006, 0.03, -divb[IY, IX])
dirt = np.zeros(N, np.float32)
blot_all = fbm(pos, 0.55, 4, 400)
fore_n = fbm(pos, 0.3, 4, 500)
for s, S in sides.items():
    tips = np.zeros(N, np.float32); knuck = np.zeros(N, np.float32)
    for f in ('index', 'middle', 'ring', 'pinky', 'thumb'):
        b2, b3 = B['%s_02_%s' % (f, s)], B['%s_03_%s' % (f, s)]
        tip = b3 + (b3 - b2) * 0.85
        tips = np.maximum(tips, smooth(1.5, 0.3, np.linalg.norm(pos - tip, axis=-1)))
        tips = np.maximum(tips, 0.3 * smooth(1.0, 0.3, np.linalg.norm(pos - b3, axis=-1)))
    for f in ('index', 'middle', 'ring', 'pinky'):
        knuck = np.maximum(knuck, smooth(1.4, 0.3, np.linalg.norm(pos - B['%s_01_%s' % (f, s)], axis=-1)))
    palm = S['hand'] * smooth(0.0, -0.6, nrm @ S['dors'])
    blot = smooth(0.48, 0.72, blot_all)
    hand_d = S['hand'] * np.clip(tips * 0.75 + knuck * 0.4 * blot + palm * 0.3 * blot + crease * 0.35, 0, 1)
    fore_d = S['fore'] * smooth(0.55, 0.8, fore_n) * (0.25 + 0.35 * S['t'])
    dirt = np.maximum(dirt, np.maximum(hand_d, fore_d))
dirt *= 0.55 + 0.45 * fbm(pos, 1.6, 3, 900)
dirt = np.clip(dirt, 0, 1) * arm
mix_in(dirt * 0.6, [0.050, 0.038, 0.027])
rough_add += dirt * 0.16
tick('dirt')

# ---------------------------------------------------------------- v3: nails (grime under the free edge, in the folds)
spec_add = np.zeros(N, np.float32)
_bc0 = np.asarray(Image.open(EXP + 'T_Body_BC_VT.png').convert('RGB').resize((R, R), Image.BOX), np.float32) / 255
lum0 = (_bc0[IY, IX] ** 2.2) @ np.array([0.2126, 0.7152, 0.0722], np.float32)
del _bc0
nail = np.zeros(N, np.float32); nail_edge = np.zeros(N, np.float32); nail_fold = np.zeros(N, np.float32)
for s, S in sides.items():
    for f in ('index', 'middle', 'ring', 'pinky', 'thumb'):
        b2, b3 = B['%s_02_%s' % (f, s)], B['%s_03_%s' % (f, s)]
        dd = unit(b3 - b2); Ld = float(np.linalg.norm(b3 - b2)) * 0.8
        rel = pos - b3; al = rel @ dd; t = al / Ld
        rad = np.linalg.norm(rel - al[:, None] * dd, axis=-1)
        near = (t > -0.15) & (t < 1.2) & (rad < 1.3)
        if near.sum() < 50:
            continue
        # the nail plate is the palest part of the fingertip: its mean normal is where the nail faces
        pale = near & (lum0 >= np.percentile(lum0[near], 72))
        ndir = unit(nrm[pale].mean(0)); ndir = unit(ndir - (ndir @ dd) * dd)
        face = nrm @ ndir
        plate = near * smooth(0.45, 0.7, face) * smooth(0.05, 0.22, t) * smooth(1.12, 0.95, t)
        nail = np.maximum(nail, plate)
        # under the free edge: a dark crescent where the nail overhangs the tip
        nail_edge = np.maximum(nail_edge, near * smooth(0.35, 0.6, face) * smooth(0.82, 0.95, t) * smooth(1.18, 1.03, t))
        # side folds and cuticle: grime caught round the plate
        fold = near * (smooth(0.25, 0.45, face) * smooth(0.7, 0.5, face)) * smooth(0.05, 0.25, t) * smooth(1.1, 0.9, t)
        cut = near * smooth(0.4, 0.6, face) * smooth(0.02, 0.1, t) * smooth(0.24, 0.12, t)
        nail_fold = np.maximum(nail_fold, np.maximum(fold, cut * 0.8))
def _soften(v, sigma):
    # the fingertips are low-poly: blur nail masks in texture space so they don't draw boxy outlines
    F = np.zeros((R, R), np.float32); F[IY, IX] = v
    W = np.zeros((R, R), np.float32); W[IY, IX] = 1
    Fb = cv2.GaussianBlur(F, (0, 0), sigma); Wb = cv2.GaussianBlur(W, (0, 0), sigma)
    return (Fb / np.maximum(Wb, 1e-4))[IY, IX]
nail = _soften(nail, 2.5); nail_edge = _soften(nail_edge, 3.0); nail_fold = _soften(nail_fold, 3.5)
grime_n = 0.6 + 0.4 * fbm(pos, 6.0, 2, 1300)
mix_in(nail_edge * 0.6 * grime_n, [0.034, 0.024, 0.016])
mix_in(nail_fold * 0.22 * grime_n, [0.05, 0.037, 0.026])
rough_add += -0.22 * nail * (1 - nail_edge) + 0.12 * (nail_edge + nail_fold)
spec_add += 0.25 * nail * (1 - nail_edge)
tick('nails %.0f' % (nail > 0.5).sum())

# ---------------------------------------------------------------- v3: sweat (patchy sheen + beads on the backs of the arms)
sweaty = arm.astype(np.float32) * (0.35 + 0.65 * dorsal_amt)
upper = UPPER_FULL[IY, IX].astype(np.float32)
sweaty = np.maximum(sweaty, upper * 0.8)
sheen = smooth(0.42, 0.68, fbm(pos, 0.9, 4, 1200)) * sweaty
rough_add -= 0.09 * sheen * (1 - dirt)   # v4: a faint oily sheen, not a wet coat
spec_add += 0.06 * sheen
from scipy.spatial import cKDTree
cand = np.nonzero((sweaty > 0.5) & (dirt < 0.3) & (nail < 0.1))[0]
brng = np.random.default_rng(5150)
centres = brng.choice(cand, size=min(len(cand), 350), replace=False)   # v4: a few, not a rash of blisters
tree = cKDTree(pos)
bead = np.zeros(N, np.float32)
for j in centres:
    r_cm = brng.uniform(0.03, 0.07)
    idx = tree.query_ball_point(pos[j], r_cm)
    if not idx:
        continue
    idx = np.asarray(idx)
    q = np.linalg.norm(pos[idx] - pos[j], axis=-1) / r_cm
    dome = np.sqrt(np.clip(1 - q * q, 0, 1))
    height[idx] += dome * r_cm * 10 * 0.12          # mm: v4 flatter beads (they read as plastic blisters)
    bead[idx] = np.maximum(bead[idx], dome)
rough_add -= 0.15 * smooth(0.0, 0.5, bead)
spec_add += 0.08 * smooth(0.0, 0.5, bead)
tick('sweat beads %d' % len(centres))

# ---------------------------------------------------------------- full-image layers: forearm hair strokes
# ---------------------------------------------------------------- tone: break up the flat peach (v5)
# Real skin isn't one colour: hands run redder than forearms, knuckles/finger joints/fingertips flush,
# palms and inner forearms are paler, elbows are darker and drier, and there's broad blotchiness everywhere.
hand_any = sides['l']['hand'] | sides['r']['hand']
flush = np.zeros(N, np.float32)
for s_ in 'lr':
    for k, v in B.items():
        if not k.endswith('_' + s_):
            continue
        r_cm = 1.0 if '_mcp_' in k else (0.7 if ('_pip_' in k or '_dip_' in k) else 0.0)
        if k in ['%s_03_%s' % (f, s_) for f in ('thumb', 'index', 'middle', 'ring', 'pinky')]:
            r_cm = 0.9                                   # last phalanx bones: fingertips flush too
        if r_cm <= 0:
            continue
        dd = np.linalg.norm(pos - v, axis=-1)
        flush = np.maximum(flush, smooth(r_cm * 1.8, r_cm * 0.4, dd))
flush *= 0.6 + 0.8 * fbm(pos, 0.9, 3, 201)
tint = np.where(hand_any, 1.0, 0.0)
# hands: overall warmer/redder than the forearm, fading up the wrist
for S in sides.values():
    tint = np.maximum(tint, np.where(S['fore'], smooth(0.75, 0.97, S['t']), 0.0))
albedo_mul *= 1 + tint[:, None] * np.array([0.05, -0.02, -0.04], np.float32)
albedo_mul *= 1 + np.clip(flush, 0, 1)[:, None] * np.array([0.10, -0.06, -0.06], np.float32)
# palms + inner forearm: paler, a touch pink; backs/outer forearm: the tan stays
ventral = np.clip(1 - dorsal_amt, 0, 1) * (arm.astype(np.float32))
albedo_mul *= 1 + ventral[:, None] * np.array([0.07, 0.06, 0.07], np.float32)
# elbows: darker, browner, rougher skin over the olecranon
elb = np.zeros(N, np.float32)
for s_ in 'lr':
    E = B['lowerarm_' + s_]; U = unit(B['upperarm_' + s_] - E); F = unit(B['hand_' + s_] - E)
    back = unit(-(U + F))                                   # outside of the bend
    tip = E + back * 3.0
    elb = np.maximum(elb, smooth(6.0, 1.5, np.linalg.norm(pos - tip, axis=-1)))
elb *= 0.55 + 0.9 * fbm(pos, 0.7, 4, 211)
albedo_mul *= 1 - np.clip(elb, 0, 1)[:, None] * np.array([0.12, 0.16, 0.18], np.float32)
rough_add += np.clip(elb, 0, 1) * 0.08
# broad blotches everywhere: low-frequency red/yellow hue drift and value drift
b1 = fbm(pos, 0.08, 3, 221) - 0.5; b2 = fbm(pos, 0.15, 3, 223) - 0.5
albedo_mul *= 1 + (b1 * 0.16)[:, None] * np.array([1.0, 0.75, 0.6], np.float32)
albedo_mul *= 1 + (b2 * 0.10)[:, None] * np.array([0.6, -0.2, -0.6], np.float32)
tick('tone')

HAIR = np.zeros((R, R), np.float32)
T_FULL = np.full((R, R), -1.0, np.float32)
for s, S in sides.items():
    m = S['fore'] & (np.abs(S['th']) < 120) & (S['t'] > 0.1)
    T_FULL[IY[m], IX[m]] = S['t'][m]
    sel = np.nonzero(m)[0]
    pick = rng.choice(sel, size=min(len(sel), 11000), replace=False)
    for j in pick:
        y, x = IY[j], IX[j]
        gy = T_FULL[min(y + 2, R - 1), x] - T_FULL[max(y - 2, 0), x]; gx = T_FULL[y, min(x + 2, R - 1)] - T_FULL[y, max(x - 2, 0)]
        nn = np.hypot(gx, gy)
        if nn < 1e-6 or T_FULL[min(y + 2, R - 1), x] < 0 or T_FULL[y, min(x + 2, R - 1)] < 0: continue
        dx, dy = gx / nn, gy / nn
        a_ = rng.normal(0.0, 0.35); ca, sa = np.cos(a_), np.sin(a_); dx, dy = dx * ca - dy * sa, dx * sa + dy * ca
        Lp = int(rng.uniform(5, 13)); strength = 0.32 * (0.2 + 1.0 * dorsal_amt[j])
        for i in range(Lp):
            yy, xx = int(y + dy * i), int(x + dx * i)
            if 0 <= yy < R and 0 <= xx < R and T_FULL[yy, xx] >= 0:
                HAIR[yy, xx] = max(HAIR[yy, xx], min(strength, 0.4) * (1 - i / Lp * 0.6))
hair = HAIR[IY, IX]
albedo_mul *= 1 - hair[:, None] * np.array([0.55, 0.58, 0.6], np.float32)
tick('hair')

# ---------------------------------------------------------------- composite base colour (full image)
bc_img = Image.open(EXP + 'T_Body_BC_VT.png')
BC = np.asarray(bc_img.convert('RGB'), np.float32) / 255
ALPHA = np.asarray(bc_img)[..., 3] if bc_img.mode == 'RGBA' else None
LIN = np.where(BC <= 0.04045, BC / 12.92, ((BC + 0.055) / 1.055) ** 2.4)
lw = np.array([0.2126, 0.7152, 0.0722], np.float32)
skin = np.abs(LIN[..., 0] - LIN[..., 2]) > 0.02             # skin vs the grey underwear
LUM = LIN @ lw
G = LIN * np.array([0.86, 1.0, 0.94], np.float32)            # pull the ruddy tone towards olive
G *= (LUM / (G @ lw + 1e-6) * 1.04)[..., None]
LIN = np.where(skin[..., None], G, LIN)
lin = LIN[IY, IX] * albedo_mul
lin = lin * (1 - mix_a[:, None]) + mix_rgb * mix_a[:, None]
lum = lin @ lw
lin = lin * (1 - scar_a[:, None] * 0.35) + (lum[:, None] * np.array([1.35, 1.15, 1.08]) * 1.25) * scar_a[:, None] * 0.35
lum = lin @ lw
healed_col = lum[:, None] * np.array([1.36, 1.12, 0.96]) * 1.3            # pale, slightly pink, desaturated
lin = lin * (1 - cut_healed[:, None] * 0.55) + healed_col * cut_healed[:, None] * 0.55
lin = lin * (1 - cut_recent[:, None] * 0.6) + np.array([0.30, 0.085, 0.07]) * cut_recent[:, None] * 0.6
lin = lin * (1 - cut_scab[:, None] * 0.85) + np.array([0.07, 0.022, 0.016]) * cut_scab[:, None] * 0.85
LIN[IY, IX] = np.nan_to_num(lin, nan=0.2)
SRGB = np.where(LIN <= 0.0031308, LIN * 12.92, 1.055 * np.clip(LIN, 0, None) ** (1 / 2.4) - 0.055)
OUTC = (np.clip(SRGB, 0, 1) * 255 + 0.5).astype(np.uint8)
if ALPHA is not None: OUTC = np.dstack([OUTC, ALPHA])
Image.fromarray(OUTC).save(OUT + 'T_Body_BC_AH.png')
tick('BC')

# ---------------------------------------------------------------- normal: height bumps (mm -> slope)
HH = np.zeros((R, R), np.float32); HH[IY, IX] = height / mm_px
gx = np.clip((np.roll(HH, -1, 1) - np.roll(HH, 1, 1)) * 0.5, -2, 2)
gy = np.clip((np.roll(HH, -1, 0) - np.roll(HH, 1, 0)) * 0.5, -2, 2)
Nn = NS.copy(); Nn[..., 2] = np.sqrt(np.clip(1 - Nn[..., 0] ** 2 - Nn[..., 1] ** 2, 0, 1))
Nn = unit(Nn + np.dstack([-gx, -gy, np.zeros_like(gx)]))     # UE/DirectX: +y runs down the image
Image.fromarray((np.clip(Nn * 0.5 + 0.5, 0, 1) * 255 + 0.5).astype(np.uint8)).save(OUT + 'T_Body_N_AH.png')
tick('N')

# ---------------------------------------------------------------- SRMF: roughness (G), specular (R)
SR = np.asarray(Image.open(EXP + 'T_Body_SRMF_VT.png').resize((R, R), Image.BOX), np.float32).copy()
SR[IY, IX, 1] = np.clip(SR[IY, IX, 1] + rough_add * 255, 0, 255)
SR[IY, IX, 0] = np.clip(SR[IY, IX, 0] * (1 - dirt * 0.35) * (1 + spec_add), 0, 255)
Image.fromarray(SR.astype(np.uint8)).save(OUT + 'T_Body_SRMF_AH.png')
tick('SRMF')
np.savez_compressed('/home/claude/bake/masks.npz', IY=IY, IX=IX, nail=nail, nail_edge=nail_edge, nail_fold=nail_fold, sheen=sheen, bead=bead, cuts=cut_healed + cut_recent, veins=veins, dirt=dirt, scar=scar_a, spots=spots, hair=hair)
