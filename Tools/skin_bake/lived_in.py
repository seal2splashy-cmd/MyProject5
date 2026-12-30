"""lived_in.py - the operator's arms after four floors of this place. Runs on what bake_skin.py made (v5) and leaves those files alone.
   python lived_in.py <folder with T_Body_*_AH.png> <folder to write to>
What a clean skin map hasn't got: the lines between the cells (you see them on the back of any hand held up to a lamp), colour that changes every
few millimetres, dust that sits high and dirt that sits low, smears that go the way the arm was dragged, grazes, and other people's blood gone brown.
The results are made from the MetaHuman's own skin, so they stay out of the repo: Saved/dev/skin on the PC, where apply_operator_skin_ue59.py looks first."""
import sys
import numpy as np
import cv2

SRC, OUT = sys.argv[1] + '/', sys.argv[2] + '/'
R = 4096
z = np.load('/home/claude/bake/masks.npz'); ras = np.load('/home/claude/bake/raster_4096.npz')
IY, IX = z['IY'], z['IX']
pos, nrm = ras['pos'][IY, IX].astype(np.float32), ras['nrm'][IY, IX].astype(np.float32)
nail, veins = z['nail'], z['veins'].astype(np.float32)
unit = lambda v: v / (np.linalg.norm(v, axis=-1, keepdims=True) + 1e-9)
nrm = unit(nrm)


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)


def cell(i, s):
    h = (i[..., 0] * 73856093) ^ (i[..., 1] * 19349663) ^ (i[..., 2] * 83492791) ^ (s * 2654435761)
    h = (h ^ (h >> 13)) * 1274126177
    return ((h ^ (h >> 16)) & 0xffff).astype(np.float32) / 65535.


def noise(p, f, s):
    q = p * f; i = np.floor(q).astype(np.int64); t = (q - i).astype(np.float32); t = t * t * (3 - 2 * t); o = 0
    for k in range(8):
        d = np.array([k & 1, k >> 1 & 1, k >> 2])
        o = o + np.prod(np.where(d, t, 1 - t), -1) * cell(i + d, s)
    return o


def fbm(p, f, n, s, g=.5):
    turn = np.array([[.80, .36, -.48], [-.60, .48, -.64], [0., .80, .60]], np.float32)         # each octave on its own grid, or you see the grid
    o = 0
    for k in range(n):
        o = o + noise(p, f * 2.03 ** k, s + k) * g ** k; p = p @ turn
    return o / sum(g ** k for k in range(n))


def drops(p, f, s, keep):
    """distance (cm) to the nearest of some scattered points, and how big each is"""
    q = p * f; i = np.floor(q).astype(np.int64); best = np.full(len(p), 9., np.float32); size = np.zeros(len(p), np.float32)
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dz in (-1, 0, 1):
                j = i + np.array([dx, dy, dz])
                c = j + np.stack([cell(j, s + 1), cell(j, s + 2), cell(j, s + 3)], -1)
                d = np.linalg.norm(q - c, axis=-1) / f; d = np.where(cell(j, s) < keep, d, 9.)
                size = np.where(d < best, cell(j, s + 4), size); best = np.minimum(best, d)
    return best, size


BC = cv2.imread(SRC + 'T_Body_BC_AH.png', -1); NM = cv2.imread(SRC + 'T_Body_N_AH.png', -1); SR = cv2.imread(SRC + 'T_Body_SRMF_AH.png', -1)
c = BC[IY, IX, 2::-1].astype(np.float32) / 255.
lin = np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4)
n = NM[..., 2::-1].astype(np.float32) / 127.5 - 1.
# where the skin goes in and where it stands up, fine and coarse
bend = (np.roll(n[..., 0], -1, 1) - np.roll(n[..., 0], 1, 1)) + (np.roll(n[..., 1], -1, 0) - np.roll(n[..., 1], 1, 0))
fine, wide = cv2.GaussianBlur(bend, (0, 0), 1.1)[IY, IX], cv2.GaussianBlur(bend, (0, 0), 5)[IY, IX]
fine /= np.percentile(np.abs(fine), 90); wide /= np.percentile(np.abs(wide), 90)
way = 1. if np.corrcoef(wide, veins)[0, 1] < 0 else -1.                     # a vein stands up: whichever sign that is, the other one's a hollow
into, deep = np.clip(way * fine, 0, 1.6) * (1 - np.clip(veins * 3, 0, 1)), np.clip(way * wide, 0, 2.) * (1 - np.clip(veins * 3, 0, 1))
print('creases', into.mean(), deep.mean())
from scipy import ndimage as nd
A = np.zeros((R, R), bool); A[IY, IX] = True; cov = ras['cov'] > 0
blend = smooth(0, 90, nd.distance_transform_edt(~(cov & ~A))[IY, IX].astype(np.float32))[:, None]      # nothing to see where the arm stops and the rest of him starts
was = lin.copy()

hand = np.zeros(len(pos), np.float32); hand[(IY < .24 * R) | ((IY > .21 * R) & (IY < .37 * R) & ((IX < .15 * R) | (IX > .86 * R)))] = 1.
into = into * (.62 + .38 * hand); deep = deep * (.55 + .45 * hand)
# colour every few millimetres: blood nearer the top here, further down there
m1, m2, m3 = fbm(pos, 2.6, 3, 11) - .5, fbm(pos, .8, 3, 21) - .5, fbm(pos, 7., 2, 31) - .5
lin *= 1 + m1[:, None] * np.array([.26, .46, .50]) + m2[:, None] * np.array([.22, .40, .34]) + m3[:, None] * np.array([.30, .36, .34])
lin *= 1 - into[:, None] * np.array([.12, .17, .18]) - np.clip(deep, 0, 1.5)[:, None] * np.array([.05, .09, .10])
v = np.zeros((R, R), np.float32); v[IY, IX] = veins; v = cv2.GaussianBlur(v, (0, 0), 5)[IY, IX]                    # blue under the skin, not a line on it
lin *= 1 - np.clip(v, 0, 1)[:, None] * np.array([.20, .07, .0])

# dirt: rubbed in everywhere a little, in the lines a lot, and smeared along the arm where he's crawled on it
smear = fbm(pos * np.array([.28, 1.5, 1.5]) if np.ptp(pos[:, 0]) > np.ptp(pos[:, 2]) else pos * np.array([1.5, 1.5, .28]), 1.0, 4, 51)
patch = smooth(.47, .66, fbm(pos, .30, 4, 61)); rag = smooth(.30, .74, fbm(pos + (fbm(pos, 2., 2, 75) - .5)[:, None] * .8, 2.2, 5, 71, .68))
film = .05 + .13 * smooth(.40, .66, smear)
grime = np.clip(film * (.55 + .8 * rag) + patch * (.05 + .30 * rag) + into * (.10 + .20 * patch) + deep * .12 * (.4 + patch) + hand * .05, 0, .62) * (1 - .5 * nail)
lin = lin * (1 - grime[:, None]) + np.array([.062, .050, .038]) * grime[:, None] + lin * grime[:, None] * .12

# grazes: rows of short scratches, red under, and skin gone white along the edges
d, s = drops(pos * np.array([1., 1., 1.]), .16, 81, .55)
raw = smooth(1.5, .3, d) * smooth(.54, .70, fbm(pos * np.array([1.2, 5., 5.]), 2.2, 2, 91))
lin = lin * (1 - .62 * raw[:, None]) + np.array([.24, .050, .036]) * .62 * raw[:, None]
# blood that isn't his: flecks, a few drops, all of it brown by now
d, s = drops(pos, 1.1, 101, .10); fleck = smooth(.02 + .13 * s ** 3, .0, d - .02)
d, s = drops(pos + (fbm(pos, 1.6, 2, 111) - .5)[:, None] * .5, .20, 121, .30); drop = smooth(.10 + .42 * s, .02 + .30 * s, d)
gore = np.clip(fleck + drop * (.72 + .28 * rag), 0, 1) * .88
lin = lin * (1 - gore[:, None]) + np.array([.070, .0115, .0075]) * gore[:, None]

lin *= np.array([1.0, 1.30, 1.46])                                       # tanned, not orange: red to blue is about three to one on a man like him, and it was five
lin = was + (lin - was) * blend; grime, gore, raw = grime * blend[:, 0], gore * blend[:, 0], raw * blend[:, 0]
near = nd.distance_transform_edt(~cov, return_distances=False, return_indices=True)                         # and the picture carries on past the seams
edge = nd.binary_dilation(A, iterations=24) & ~cov


def past(im):
    im[edge] = im[near[0][edge], near[1][edge]]; return im


o = np.where(lin <= .0031308, lin * 12.92, 1.055 * np.clip(lin, 0, None) ** (1 / 2.4) - .055)
B2 = BC.copy(); B2[IY, IX, :3] = (np.clip(o, 0, 1) * 255 + .5).astype(np.uint8)[:, ::-1]; cv2.imwrite(OUT + 'T_Body_BC_AH.png', past(B2))
# relief: what's there, harder; the drops and the dirt stand on top
H = np.zeros((R, R), np.float32); H[IY, IX] = gore * .55 + grime * .5 * rag - raw * .5
gx, gy = (np.roll(H, -1, 1) - np.roll(H, 1, 1)) * .5, (np.roll(H, -1, 0) - np.roll(H, 1, 0)) * .5
A = np.zeros((R, R), np.float32); A[IY, IX] = blend[:, 0]
low = cv2.GaussianBlur(n, (0, 0), 24); k = n.copy(); k[..., :2] += (n - low)[..., :2] * .75 * A[..., None]; k[..., 0] -= gx; k[..., 1] -= gy
k[..., 2] = np.sqrt(np.clip(1 - k[..., 0] ** 2 - k[..., 1] ** 2, .05, 1)); k = unit(k)
N2 = NM.copy(); N2[..., :3] = np.where(A[..., None] > 0, (np.clip(k * .5 + .5, 0, 1) * 255 + .5), NM[..., 2::-1]).astype(np.uint8)[..., ::-1]; cv2.imwrite(OUT + 'T_Body_N_AH.png', past(N2))
S2 = SR.copy().astype(np.float32); g = S2[IY, IX, 1]                                             # G: rough. R (index 2): how much it shines
S2[IY, IX, 1] = np.clip(g + 255 * (grime * .12 + into * .04 + m3 * .16 + m1 * .10) - 255 * gore * .10, 0, 255)
S2[IY, IX, 2] = np.clip(S2[IY, IX, 2] * (1 - grime * .45), 0, 255); cv2.imwrite(OUT + 'T_Body_SRMF_AH.png', past(S2.astype(np.uint8)))
print('done')
