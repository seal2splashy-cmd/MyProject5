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
    arch = [mids[0] * 0.55, mids[1] * 0.5, mids[2] * 0.55]
    segs = [(m * 0.88, a) for m, a in zip(mids, arch)]
    segs += [(arch[0], arch[1]), (arch[1], arch[2]), (arch[0], rad_side), (arch[2], uln_side), (arch[1], wr * 0.3 + rad_side * 0.7)]
    jit = (fbm(pos[hm], 0.22, 3, 61) - 0.5) * 7.0
    hv = np.zeros(len(P2), np.float32)
    for a, b in segs:
        ab = b - a; tt = np.clip(((P2 - a) @ ab) / (ab @ ab + 1e-6), 0, 1)
        dist = np.linalg.norm(P2 - (a + tt[:, None] * ab), axis=-1) + jit
        hv = np.maximum(hv, vein_profile(np.abs(dist), 3.0))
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
# lentigines: sparse spot field = cellular noise on the surface (distance to random 3D points)
spots = np.zeros(N, np.float32)
cand = np.nonzero(arm & (dorsal_amt > 0.5))[0]
centres = pos[rng.choice(cand, size=min(len(cand), 650), replace=False)]
radii = rng.uniform(0.6, 2.4, len(centres)); shades = rng.uniform(0.35, 1.0, len(centres))
cell = 0.6  # cm grid for neighbour search
keys = np.floor(centres / cell).astype(np.int64)
from collections import defaultdict
grid = defaultdict(list)
for i, kk in enumerate(map(tuple, keys)): grid[kk].append(i)
pk = np.floor(pos / cell).astype(np.int64)
irr = 0.75 + 0.5 * vnoise(pos, 6.0, 5)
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
mix_in(dirt * 0.5, [0.055, 0.042, 0.030])
rough_add += dirt * 0.16
tick('dirt')

# ---------------------------------------------------------------- full-image layers: forearm hair strokes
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
SR[IY, IX, 0] = np.clip(SR[IY, IX, 0] * (1 - dirt * 0.35), 0, 255)
Image.fromarray(SR.astype(np.uint8)).save(OUT + 'T_Body_SRMF_AH.png')
tick('SRMF')
np.savez_compressed('/home/claude/bake/masks.npz', IY=IY, IX=IX, veins=veins, dirt=dirt, scar=scar_a, spots=spots, hair=hair)
