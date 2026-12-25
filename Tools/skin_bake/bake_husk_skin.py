"""bake_husk_skin.py - the husks' own skin (and the infected operators'): livid mottling, dark branching veins, settled blood,
a green belly, bruises, parchment patches and open sores, painted over the Operator MetaHuman's clean body (the husks were
assembled with MetaHuman's grey undershirt baked in; the bodies share their UVs).

  python bake_husk_skin.py [size]      needs what bake_skin.py needs, plus the husk's own T_Body_BC_VT.png for its tone
Writes T_Husk_{BC,N,SRMF}_AH.png. Then, in the editor: py "Tools/apply_husk_skin_ue59.py".
"""
import ctypes, os, subprocess, sys, time
import cv2, numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); R = int(sys.argv[1]) if len(sys.argv) > 1 else 4096; t0 = time.time()
EXP = '/mnt/user-data/uploads/MyProject5/Saved/Exports/'; HUSK = '/mnt/user-data/uploads/MyProject5/Saved/dev/skins/AH_Husk_T_Body_BC_VT.png'; OUT = '/home/claude/husk/'
so = OUT + 'husk_skin.so'; subprocess.check_call(['gcc', '-O3', '-march=native', '-ffast-math', '-shared', '-fPIC', HERE + '/husk_skin.c', '-o', so, '-lm'])
ras = np.load('/home/claude/bake/raster_%d.npz' % R); COV = ras['cov'] > 0; POS = ras['pos'].astype(np.float32); NRM = ras['nrm'].astype(np.float32)
load = lambda f: cv2.resize(cv2.imread(f), (R, R), interpolation=cv2.INTER_AREA)[..., ::-1]
lin = lambda x: np.where(x <= .04045, x / 12.92, ((x + .055) / 1.055) ** 2.4)
op, hu = [lin(load(f).astype(np.float32) / 255) for f in (EXP + 'T_Body_BC_VT.png', HUSK)]
grey = lambda x: cv2.dilate((np.abs(x[..., 0] - x[..., 2]) < .02).astype(np.uint8), np.ones((R // 256 | 1,) * 2)) > 0
shirt = grey(op)            # what's left of the underwear: under the trousers
near = COV & ~shirt & ~grey(hu) & (POS[..., 2] > 134) & (np.abs(POS[..., 0]) < 12)
tone = np.median(hu[near], 0) / np.median(op[near], 0); print('husk / operator at the neck', tone, near.sum())
op *= tone.astype(np.float32); op[shirt] = np.median(op[COV & ~shirt & (POS[..., 2] < 100) & (POS[..., 2] > 80)], 0)
i = np.nonzero(COV.ravel())[0]; pos = POS.reshape(-1, 3)[i].copy(); nrm = NRM.reshape(-1, 3)[i].copy(); nrm /= -(np.linalg.norm(nrm, axis=1, keepdims=True) + 1e-9)      # (raster.py's point inwards)
col = op.reshape(-1, 3)[i].copy().astype(np.float32); H = np.zeros(len(i), np.float32); Rg = H.copy()
# sores: spread evenly, none at the neck or under the trousers, thicker on the shoulders and forearms
rng = np.random.default_rng(19); S = []
for k in rng.permutation(len(i))[:60000]:
    p = pos[k]
    if not 97 < p[2] < 134 and not p[2] < 12: continue
    rad = float(np.exp(rng.normal(-.75, .55))); rad = min(max(rad, .16), 1.5)
    if any(np.linalg.norm(p - s[:3]) < 3.2 + 2.6 * (rad + s[3]) for s in S): continue
    S.append([*p, rad, rng.uniform(0, 9), float(rad > .55)])
    if len(S) >= 85: break
S = np.array(S, np.float32); print(len(S), 'sores')
L = ctypes.CDLL(so); f = np.ctypeslib.ndpointer(np.float32, flags='C')
L.husk.argtypes = [ctypes.c_long, f, f, f, f, f, ctypes.c_int, f]
from concurrent.futures import ThreadPoolExecutor
def go(a, b): L.husk(b - a, pos[a:b], nrm[a:b], col[a:b], H[a:b], Rg[a:b], len(S), S)
n = len(i); list(ThreadPoolExecutor(2).map(lambda k: go(n * k // 16, n * (k + 1) // 16), range(16))); print('painted %.0fs' % (time.time() - t0))
full = lambda v, base: (base.reshape(-1, *base.shape[2:]).__setitem__(i, v), base)[1]
C = full(col, op.astype(np.float32).copy()); hole = (~COV).astype(np.uint8)
def spread(img):            # past the edges of the UV islands, so nothing bleeds in at a distance
    m = COV.astype(np.float32); o = img.astype(np.float32).copy(); o[~COV] = 0; acc, w = o.copy(), m.copy()
    for s in (3, 9, 27, 81, 243):
        a, b = cv2.blur(o, (s, s)), cv2.blur(m, (s, s)); k = (w <= 0) & (b > 1e-4); acc[k] = (a / np.maximum(b, 1e-6)[..., None] if o.ndim == 3 else a / np.maximum(b, 1e-6))[k]; w[k] = 1
    acc[w <= 0] = img[w <= 0]; return acc
C = spread(C); s = np.where(C <= .0031308, C * 12.92, 1.055 * np.clip(C, 0, None) ** (1 / 2.4) - .055)
save = lambda name, a: cv2.imwrite(OUT + name + '.png', (np.clip(a, 0, 1) * 255 + .5).astype(np.uint8)[..., ::-1]); save('T_Husk_BC_AH', s)
dpx = np.linalg.norm(np.roll(POS, -1, 1) - POS, axis=-1) * 10; mm = np.where((dpx > .02) & (dpx < 3), dpx, 0); mm[mm == 0] = np.median(mm[mm > 0]); print('mm a texel', np.median(mm))
HH = spread(full(H, np.zeros((R, R), np.float32))) / cv2.blur(mm, (9, 9)); gx = np.clip(cv2.Sobel(HH, cv2.CV_32F, 1, 0) / 8, -2, 2); gy = np.clip(cv2.Sobel(HH, cv2.CV_32F, 0, 1) / 8, -2, 2)
N = load(EXP + 'T_Body_N_VT.png').astype(np.float32) / 127.5 - 1; N[..., 2] = np.sqrt(np.clip(1 - N[..., 0] ** 2 - N[..., 1] ** 2, 0, 1)); N -= np.dstack([gx, gy, 0 * gx]); N /= np.linalg.norm(N, axis=-1, keepdims=True); save('T_Husk_N_AH', N * .5 + .5)
Q = load(EXP + 'T_Body_SRMF_VT.png').astype(np.float32) / 255; Q[..., 1] += spread(full(Rg, np.zeros((R, R), np.float32))); save('T_Husk_SRMF_AH', Q)
np.savez(OUT + 'preview.npz', pos=POS[::2, ::2], cov=COV[::2, ::2]); print('done %.0fs' % (time.time() - t0))
