"""two_arms.py - runs after lived_in.py. Nobody's left arm is his right arm turned over: this gives each its own scars, veins, tan and wear.
   python two_arms.py <folder with lived_in's T_Body_*_AH.png> <folder to write to>
Same rule as lived_in: what comes out is made from the MetaHuman's skin and stays out of the repo."""
import sys
import numpy as np
import cv2
from scipy import ndimage as nd

SRC, OUT = sys.argv[1] + '/', sys.argv[2] + '/'
R = 4096
z = np.load('/home/claude/bake/masks.npz'); ras = np.load('/home/claude/bake/raster_4096.npz')
IY, IX = z['IY'], z['IX']; P = ras['pos'][IY, IX].astype(np.float32); nail = z['nail'].astype(np.float32); veins = z['veins'].astype(np.float32)
cov = ras['cov'] > 0
sys.path.insert(0, '/home/claude/hs2')
try:
    _a = sys.argv; sys.argv = ['x', 'none']; import grip_sim; KN = {k: v for k, v in grip_sim.B.items()}; sys.argv = _a
except Exception as e: print('no bones', e); KN = {}
BC = cv2.imread(SRC + 'T_Body_BC_AH.png', -1); NM = cv2.imread(SRC + 'T_Body_N_AH.png', -1); SR = cv2.imread(SRC + 'T_Body_SRMF_AH.png', -1)
c = BC[IY, IX, 2::-1].astype(np.float32) / 255.; lin = np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4)
n = NM[..., 2::-1].astype(np.float32) / 127.5 - 1.
smooth = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))


def lumps(f, s):                                                             # soft noise, cheap: a small random box looked up in space
    g = np.random.default_rng(s).random((48, 48, 48)).astype(np.float32); q = (P * f).T % 47
    return nd.map_coordinates(g, q, order=1, mode='wrap')


def picture(v, blur=0.):                                                     # a value per texel, as a picture; blurred without bleeding in the empty part
    im = np.zeros((R, R), np.float32); im[IY, IX] = v
    if blur:
        m = np.zeros((R, R), np.float32); m[IY, IX] = 1; im = cv2.GaussianBlur(im, (0, 0), blur) / np.maximum(cv2.GaussianBlur(m, (0, 0), blur), 1e-3) * m
    return im


L = P[:, 0] > 0                                                              # his left is the +X side of the mesh
away = np.minimum(1, np.maximum(nd.distance_transform_edt(~(cov & ~(picture(np.ones(len(P))) > 0)))[IY, IX] / 90., 0)).astype(np.float32)
# lived_in's blotches read as mould in cold light: half of them go, the fine grain stays. Then the blood back in it, most where the skin's thin.
def wide(v, b):
    im = np.zeros((R, R, 3), np.float32); im[IY, IX] = v; m = np.zeros((R, R), np.float32); m[IY, IX] = 1
    return (cv2.GaussianBlur(im, (0, 0), b) / np.maximum(cv2.GaussianBlur(m, (0, 0), b), 1e-3)[..., None])[IY, IX]
near_, far_ = wide(lin, 7), wide(lin, 90)
lin = np.clip(lin / np.maximum(near_, 1e-3), 0, 3) * (far_ * (np.maximum(near_, 1e-3) / np.maximum(far_, 1e-3)) ** .45)
lin *= np.array([1.10, .985, .955])                                            # and a bit of colour in him: he's cold, he isn't dead
H = np.zeros(len(P), np.float32)                                             # what stands up (+) or goes in (-)

# the arm's own coordinates: how far down it, and how far round it
def along(side):
    m = L if side > 0 else ~L; p = P[m]; ax = np.abs(p[:, 0]); bins = np.linspace(18, 54, 37); mid = []
    for a, b in zip(bins[:-1], bins[1:]):
        k = (ax >= a) & (ax < b); mid.append((p[k].min(0) + p[k].max(0)) * .5 if k.sum() > 50 else [np.nan] * 3)
    mid = np.array(mid); mid[:, 0] = np.abs(mid[:, 0]); x = (bins[1:] + bins[:-1]) * .5
    cy, cz = np.interp(ax, x, mid[:, 1]), np.interp(ax, x, mid[:, 2]); dy, dz = p[:, 1] - cy, p[:, 2] - cz
    return m, ax, np.arctan2(dz, -dy), np.hypot(dy, dz)


scars = {                                                                    # (from, to: along cm / round rad), width cm, how raised, how pale, how it wanders
    1: [((31., .9), (38.5, .25), .16, .8, .62, .14), ((40.6, 1.7), (43.2, 1.3), .10, .5, .6, .15), ((24.5, .2), (27.5, .6), .20, -.5, .5, .3)],
    -1: [((36.5, 1.9), (41.5, 1.1), .12, .7, .7, .25), ((28., .5), (29.2, 1.5), .22, .9, .8, .2), ((29.4, .45), (30.5, 1.35), .13, .6, .7, .2), ((45.2, 1.5), (46.6, 1.75), .08, .5, .6, .1)]}
pale, pink = np.zeros(len(P), np.float32), np.zeros(len(P), np.float32)
wob = lumps(.9, 5) - .5; rag = lumps(3.1, 6)
for side, S in scars.items():
    m, ax, ang, rad = along(side)
    for (a0, t0), (a1, t1), w, up, white, wander in S:
        u, v = ax, ang * 3.6; A, B = np.array([a0, t0 * 3.6]), np.array([a1, t1 * 3.6]); D = B - A; q = np.stack([u, v + wob[m] * wander * 2], 1) - A
        t = np.clip(q @ D / (D @ D), 0, 1); d = np.linalg.norm(q - t[:, None] * D, axis=1); d += np.where(np.abs(ang) > 2.9, 9, 0)
        W = w * (.55 + .45 * np.sin(np.pi * np.clip(t, .05, .95))) * (.75 + .5 * rag[m]); k = smooth(W, W * .35, d); halo = smooth(W * 3.4, W, d) * (1 - k)
        pale[m] = np.maximum(pale[m], k * white); pink[m] = np.maximum(pink[m], halo * .5); H[m] += up * k * (.8 + .4 * rag[m])
# a burn on the outside of the left forearm: the size of half a hand, shiny, puckered
m, ax, ang, rad = along(1); d = np.hypot((ax - 27.6) / 3.0, (ang - 1.75) * 3.8 / 2.1) + (lumps(.8, 9)[m] - .5) * .55; burn = np.zeros(len(P), np.float32); burn[m] = smooth(1., .62, d)
web = np.abs(lumps(2.4, 12) - .5) * 2; H += burn * (smooth(.0, .32, web) - .6) * .9
lin = lin * (1 - pale[:, None] * .55) + np.array([.46, .305, .235]) * pale[:, None] * .55
lin *= 1 - pink[:, None] * np.array([.02, .24, .20])
lin = lin * (1 - burn[:, None] * .5) + np.array([.42, .20, .155]) * burn[:, None] * .5 * (.8 + .4 * web[:, None])

# veins: softer everywhere, and the left arm's hardly show but for the back of the hand. A vein is a soft tube, not a cord laid on top.
hand = smooth(40.5, 43., np.abs(P[:, 0]))
less = np.where(L, .62 - .22 * hand, .34)
V = np.clip(picture(np.clip(veins * 2.2, 0, 1), 5), 0, 1)
low = cv2.GaussianBlur(n, (0, 0), 13); K = V * picture(less)
fine = n - cv2.GaussianBlur(n, (0, 0), 2.2)
n = n * (1 - K[..., None]) + (low + fine) * K[..., None]

# the tan: more on the right (it's the one out of the car window), and freckles on it
lin *= np.where(L[:, None], np.array([1.03, 1.055, 1.07]), np.array([.955, .925, .91]))
spot = smooth(.80, .90, lumps(4.2, 21)) * smooth(.45, .7, lumps(.5, 22)) * ~L * (1 - hand); lin *= 1 - spot[:, None] * np.array([.18, .28, .32])

# fingertips: the last pad of every finger is redder and darker than the finger, and polished with dirt. A pale tip looks like wax.
tip = np.zeros(len(P), np.float32)
for s in (1, -1):
    m = np.where((nail > .5) & (P[:, 0] * s > 0))[0]; lab = []
    q = P[m]; left = np.ones(len(q), bool)
    while left.sum() > 60:                                                   # one nail at a time
        o = q[np.where(left)[0][0]]; near = np.linalg.norm(q - o, axis=1) < 1.5; o = q[near & left].mean(0); near = np.linalg.norm(q - o, axis=1) < 1.3
        if (near & left).sum() > 60: lab.append(q[near & left].mean(0))
        left &= ~near
    print('nails', s, len(lab))
    for o in lab: tip = np.maximum(tip, smooth(1.75, .75, np.linalg.norm(P - o, axis=1)))
tip *= 1 - nail
# knuckles and the heel of the hand run pink too
kn = np.zeros(len(P), np.float32)
for s_ in (1, -1):
    for d_ in ('index', 'middle', 'ring', 'pinky'):
        for j_, w_ in ((1, 1.35), (2, .85), (3, .65)):
            q_ = KN.get('%s_0%d_%s' % (d_, j_, 'l' if s_ > 0 else 'r'))
            if q_ is not None: kn = np.maximum(kn, smooth(w_, w_ * .35, np.linalg.norm(P - np.asarray(q_), axis=1)) * .8)
lin *= 1 - kn[:, None] * np.array([.0, .17, .15])
lin *= 1 - tip[:, None] * np.array([.20, .37, .36]); wear = tip * smooth(.35, .75, rag); lin = lin * (1 - wear[:, None] * .34) + np.array([.060, .044, .034]) * wear[:, None] * .34
lin *= 1 - (nail * .10)[:, None] * np.array([.6, 1., 1.])                   # and the nails aren't white either

near = nd.distance_transform_edt(~cov, return_distances=False, return_indices=True); arm = picture(np.ones(len(P))) > 0; edge = nd.binary_dilation(arm, iterations=24) & ~cov
def past(im):
    im[edge] = im[near[0][edge], near[1][edge]]; return im
was = np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4); lin = was + (lin - was) * away[:, None]
o = np.where(lin <= .0031308, lin * 12.92, 1.055 * np.clip(lin, 0, None) ** (1 / 2.4) - .055)
BC[IY, IX, :3] = (np.clip(o, 0, 1) * 255 + .5).astype(np.uint8)[:, ::-1]; cv2.imwrite(OUT + 'T_Body_BC_AH.png', past(BC))
h = cv2.GaussianBlur(picture(H * away), (0, 0), 1.6) * 3.2; n[..., 0] -= (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * .5; n[..., 1] -= (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * .5
n /= np.linalg.norm(n, axis=-1, keepdims=True) + 1e-6
N2 = NM.copy(); N2[arm, :3] = (np.clip(n[arm] * .5 + .5, 0, 1) * 255 + .5).astype(np.uint8)[:, ::-1]; cv2.imwrite(OUT + 'T_Body_N_AH.png', past(N2))
g = SR[IY, IX].astype(np.float32); g[:, 1] = np.clip(g[:, 1] - 255 * (pale * .10 + burn * .13) + 255 * wear * .05, 0, 255); SR[IY, IX] = g.astype(SR.dtype); cv2.imwrite(OUT + 'T_Body_SRMF_AH.png', past(SR))
print('done')
