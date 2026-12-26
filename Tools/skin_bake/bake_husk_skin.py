"""bake_husk_skin.py - the husks' own skin (and the infected operators'): livid mottling, dark branching veins, settled blood,
a green belly, bruises, parchment patches and open sores, painted over the Operator MetaHuman's clean body (the husks were
assembled with MetaHuman's grey undershirt baked in; the bodies share their UVs).

  python bake_husk_skin.py [size]      needs what bake_skin.py needs, plus the husk's own T_Body_BC_VT.png for its tone
and head.npz: any MetaHuman face mesh's verts (m), triangles and UVs. Everything goes by the place on the body, so it runs on from the chest up over the scalp.
Writes T_Husk_{BC,N,SRMF}_AH.png and T_HuskHead_{BC,N}_AH.png. Then, in the editor: py "Tools/apply_husk_skin_ue59.py".
"""
import ctypes, os, subprocess, sys, time
import cv2, numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); R = int(sys.argv[1]) if len(sys.argv) > 1 else 4096; t0 = time.time()
EXP = '/mnt/user-data/uploads/MyProject5/Saved/Exports/'; HUSK = '/mnt/user-data/uploads/MyProject5/Saved/dev/skins/AH_Husk_T_Body_BC_VT.png'; HEAD = '/home/claude/husk/head.npz'; OUT = '/home/claude/husk/'
so = OUT + 'husk_skin.so'; subprocess.check_call(['gcc', '-O3', '-march=native', '-ffast-math', '-shared', '-fPIC', HERE + '/husk_skin.c', '-o', so, '-lm'])
load = lambda f, w=(1, 1): cv2.resize(cv2.imread(f), (R, R), interpolation=cv2.INTER_AREA)[..., ::-1]
lin = lambda x: np.where(x <= .04045, x / 12.92, ((x + .055) / 1.055) ** 2.4)
grey = lambda x: cv2.dilate((np.abs(x[..., 0] - x[..., 2]) < .02).astype(np.uint8), np.ones((R // 256 | 1,) * 2)) > 0
L = ctypes.CDLL(so); f = np.ctypeslib.ndpointer(np.float32, flags='C')
L.husk.argtypes = [ctypes.c_long, f, f, f, f, f, ctypes.c_int, f]
L.raster.argtypes = [ctypes.c_int, ctypes.c_int, f, f, f, f, f]
from concurrent.futures import ThreadPoolExecutor
rng = np.random.default_rng(19); S = []

def blend(img, m, sizes=(3, 9, 27, 81, 243)):        # fill what isn't in m from what's round it
    m = m.astype(np.float32); o = img.astype(np.float32).copy(); o[m <= 0] = 0; acc, w = o.copy(), m.copy()
    for s in sizes:
        a, b = cv2.blur(o, (s, s)), cv2.blur(m, (s, s)); k = (w <= 0) & (b > 1e-4); acc[k] = (a / np.maximum(b, 1e-6)[..., None] if o.ndim == 3 else a / np.maximum(b, 1e-6))[k]; w[k] = 1
    acc[w <= 0] = img[w <= 0]; return acc

def body():
    ras = np.load('/home/claude/bake/raster_%d.npz' % R); COV = ras['cov'] > 0; POS = ras['pos'].astype(np.float32); NRM = -ras['nrm'].astype(np.float32)      # (raster.py's point inwards)
    op, hu = [lin(load(x).astype(np.float32) / 255) for x in (EXP + 'T_Body_BC_VT.png', HUSK)]
    shirt = grey(op)            # what's left of the underwear: under the trousers
    near = COV & ~shirt & ~grey(hu) & (POS[..., 2] > 134) & (np.abs(POS[..., 0]) < 12)
    tone = np.median(hu[near], 0) / np.median(op[near], 0); print('husk / operator at the neck', tone, near.sum())
    op *= tone.astype(np.float32); op[shirt] = np.median(op[COV & ~shirt & (POS[..., 2] < 100) & (POS[..., 2] > 80)], 0)
    Q = load(EXP + 'T_Body_SRMF_VT.png').astype(np.float32) / 255
    return 'T_Husk_%s_AH', POS, NRM, COV, op, load(EXP + 'T_Body_N_VT.png').astype(np.float32), Q, dict(n=85, lo=97, hi=139, mean=-.75, room=3.2)

def head():
    h = np.load(HEAD); k = h['mi'] == 12; T = h['T'][k]; co = h['co'] * np.float32([100, -100, 100]); fn = np.cross(co[T[:, 1]] - co[T[:, 0]], co[T[:, 2]] - co[T[:, 0]])
    vn = np.zeros_like(co); [np.add.at(vn, T[:, i], fn) for i in range(3)]; vn /= np.linalg.norm(vn, axis=1, keepdims=True) + 1e-9; vn *= np.sign((vn * (co - co[T].mean((0, 1)))).sum(1).mean())
    uv = h['uv'][h['L'][k]].astype(np.float32); POS = np.zeros((R, R, 3), np.float32); NRM = POS.copy(); cov = np.zeros((R, R), np.float32)
    L.raster(R, len(T), np.ascontiguousarray(uv.reshape(-1, 2)), np.ascontiguousarray(co[T].reshape(-1, 3).astype(np.float32)), np.ascontiguousarray(vn[T].reshape(-1, 3).astype(np.float32)), POS, NRM); COV = np.abs(POS).sum(-1) > 0; print('head covered', COV.mean())
    hu = lin(load(HUSK.replace('Body', 'Head_LOD1')).astype(np.float32) / 255).astype(np.float32); N = load(HUSK.replace('Body_BC', 'Head_LOD1_N')).astype(np.float32)
    v = np.linspace(0, 1, R)[:, None]; x = np.linspace(0, 1, R)[None]; strap = cv2.dilate((grey(hu) & (v > .88)).astype(np.uint8), np.ones((R // 170 | 1,) * 2)) > 0
    hu = np.where(strap[..., None], blend(hu, ~strap, (R // 32 | 1, R // 12 | 1, R // 5 | 1)), hu); N = np.where(strap[..., None], blend(N, ~strap, (R // 32 | 1, R // 12 | 1, R // 5 | 1)), N)
    soft = cv2.GaussianBlur(strap.astype(np.float32), (0, 0), R / 400)[..., None]; hu = hu * (1 - soft) + cv2.GaussianBlur(hu, (0, 0), R / 200) * soft
    lips = np.clip((hu[..., 0] / (hu[..., 1] + .01) - 2.75) / 1.1, 0, 1) * (np.abs(x - .5) < .1) * (np.abs(v - .585) < .055); lips = cv2.GaussianBlur(lips.astype(np.float32), (0, 0), R / 900)[..., None]
    hu = hu * (1 - lips * .82) + (hu.mean(-1, keepdims=True) * np.float32([.92, .70, .74])) * lips * .82
    return 'T_HuskHead_%s_AH', POS, NRM, COV, hu.astype(np.float32), N, None, dict(n=13, lo=143, hi=172, mean=-1.25, room=2.0)

def paint(name, POS, NRM, COV, op, N, Q, how):
    i = np.nonzero(COV.ravel())[0]; pos = POS.reshape(-1, 3)[i].copy(); nrm = NRM.reshape(-1, 3)[i].copy(); nrm /= np.linalg.norm(nrm, axis=1, keepdims=True) + 1e-9
    col = op.reshape(-1, 3)[i].copy().astype(np.float32); H = np.zeros(len(i), np.float32); Rg = H.copy(); had = len(S)
    for k in rng.permutation(len(i))[:60000]:        # sores: spread evenly, not under the trousers, not in the eyes or the mouth
        p = pos[k]
        if not how['lo'] < p[2] < how['hi'] and not p[2] < 12: continue
        if p[2] > 143 and (np.linalg.norm(np.abs(p) - [3.17, 9.5, 160.9]) < 4.6 or np.linalg.norm(p - [0, 11.5, 154.]) < 5.5): continue
        rad = min(max(float(np.exp(rng.normal(how['mean'], .55))), .16), 1.5)
        if any(np.linalg.norm(p - s[:3]) < how['room'] + 2.6 * (rad + s[3]) for s in S): continue
        S.append([*p, rad, rng.uniform(0, 9), float(rad > .55)])
        if len(S) - had >= how['n']: break
    s = np.array(S, np.float32); n = len(i); print(len(S), 'sores')
    go = lambda a, b: L.husk(b - a, pos[a:b], nrm[a:b], col[a:b], H[a:b], Rg[a:b], len(s), s)
    list(ThreadPoolExecutor(2).map(lambda k: go(n * k // 16, n * (k + 1) // 16), range(16))); print('painted %.0fs' % (time.time() - t0))
    full = lambda v, base: (base.reshape(-1, *base.shape[2:]).__setitem__(i, v), base)[1]
    C = blend(full(col, op.copy()), COV); c = np.where(C <= .0031308, C * 12.92, 1.055 * np.clip(C, 0, None) ** (1 / 2.4) - .055)
    save = lambda k, a: cv2.imwrite(OUT + name % k + '.png', (np.clip(a, 0, 1) * 255 + .5).astype(np.uint8)[..., ::-1]); save('BC', c)
    dpx = np.linalg.norm(np.roll(POS, -1, 1) - POS, axis=-1) * 10; mm = np.where((dpx > .02) & (dpx < 3), dpx, 0); mm[mm == 0] = np.median(mm[mm > 0]); print('mm a texel', np.median(mm))
    HH = blend(full(H, np.zeros((R, R), np.float32)), COV) / cv2.blur(mm, (9, 9)); gx = np.clip(cv2.Sobel(HH, cv2.CV_32F, 1, 0) / 8, -2, 2); gy = np.clip(cv2.Sobel(HH, cv2.CV_32F, 0, 1) / 8, -2, 2)
    N = N / 127.5 - 1; N[..., 2] = np.sqrt(np.clip(1 - N[..., 0] ** 2 - N[..., 1] ** 2, 0, 1)); N -= np.dstack([gx, gy, 0 * gx]); N /= np.linalg.norm(N, axis=-1, keepdims=True); save('N', N * .5 + .5)
    if Q is not None:
        Q[..., 1] += blend(full(Rg, np.zeros((R, R), np.float32)), COV); save('SRMF', Q)
    np.savez(OUT + name[:-6] + '.npz', pos=POS[::2, ::2], nrm=NRM[::2, ::2], cov=COV[::2, ::2]); print(name, 'done %.0fs' % (time.time() - t0))

paint(*body())
paint(*head())
