"""Rasterise the Operator body mesh into UV space: per-texel bind-pose position, normal and triangle id."""
import json, numpy as np, sys, time
R = int(sys.argv[1]) if len(sys.argv) > 1 else 2048
d = json.load(open('/mnt/user-data/uploads/MyProject5/Saved/Exports/operator_body_mesh.json'))
P = np.array(d['verts'], np.float32); T = np.array(d['tris'], np.int64)
UV = np.array(d['uvs'], np.float32).reshape(-1, 3, 2)
UV[..., 0] -= 1.0                        # UDIM tile 1001 -> 0..1
pos = np.zeros((R, R, 3), np.float32); nrm = np.zeros((R, R, 3), np.float32)
cov = np.zeros((R, R), np.uint8)
tri_n = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
tri_n /= np.linalg.norm(tri_n, axis=1, keepdims=True) + 1e-9
# vertex normals (area-weighted) for smooth interpolation
vn = np.zeros_like(P)
for k in range(3):
    np.add.at(vn, T[:, k], tri_n)
vn /= np.linalg.norm(vn, axis=1, keepdims=True) + 1e-9
t0 = time.time()
px = UV * R - 0.5
for i in range(len(T)):
    a, b, c = px[i]
    x0 = int(max(np.floor(min(a[0], b[0], c[0])), 0)); x1 = int(min(np.ceil(max(a[0], b[0], c[0])), R - 1))
    y0 = int(max(np.floor(min(a[1], b[1], c[1])), 0)); y1 = int(min(np.ceil(max(a[1], b[1], c[1])), R - 1))
    if x1 < x0 or y1 < y0:
        continue
    xs, ys = np.meshgrid(np.arange(x0, x1 + 1, dtype=np.float32), np.arange(y0, y1 + 1, dtype=np.float32))
    v0 = b - a; v1 = c - a
    den = v0[0] * v1[1] - v1[0] * v0[1]
    if abs(den) < 1e-12:
        continue
    wx = xs - a[0]; wy = ys - a[1]
    l1 = (wx * v1[1] - v1[0] * wy) / den
    l2 = (v0[0] * wy - wx * v0[1]) / den
    l0 = 1 - l1 - l2
    m = (l0 >= -0.02) & (l1 >= -0.02) & (l2 >= -0.02)
    if not m.any():
        continue
    yy = ys[m].astype(int); xx = xs[m].astype(int)
    ia, ib, ic = T[i]
    pos[yy, xx] = l0[m, None] * P[ia] + l1[m, None] * P[ib] + l2[m, None] * P[ic]
    nrm[yy, xx] = l0[m, None] * vn[ia] + l1[m, None] * vn[ib] + l2[m, None] * vn[ic]
    cov[yy, xx] = 1
print('raster', R, 'coverage %.3f' % cov.mean(), '%.1fs' % (time.time() - t0))
np.savez_compressed('/home/claude/bake/raster_%d.npz' % R, pos=pos, nrm=nrm, cov=cov)
