"""build_torn_face_blender.py - rips the player's mouth open past the cheeks. Blender (bpy) 4.x/5.x:
    python Tools/build_torn_face_blender.py <face.fbx exported from Unreal> <out.fbx> [preview.png]
The head itself is a MetaHuman and stays out of the repo: export it with Tools/torn_face_ue59.py (export), run this, import with (import).

The skin isn't painted on: it's cut along a line from each corner of the mouth, pulled apart, given a raw edge (skin, fat, muscle,
the wet lining), the lining of the mouth is opened behind it and the rows of teeth are widened to fill the gap. Then it's sewn: the
back stitches still hold, the front ones have torn through. He was shaved for the operation, a week or so ago: brows, scalp and beard are
hairs, each one growing out of the skin. Vertex colour R = blood, G = raw and swollen, B on skin: up to .45 stubble, from .55
lips; in the wound: how deep. The hairs themselves have their UVs at (9, 9).
Two shapes for the game to push: Scream (the jaw drops, further than a jaw should) and Wider (the tear after it has torn again)."""
import bpy, bmesh, sys, math, random
import numpy as np
from mathutils import Vector, noise, Matrix
from mathutils.kdtree import KDTree
from mathutils.bvhtree import BVHTree
SRC, OUT = sys.argv[1], sys.argv[2]; pi = math.pi
PS0, PS1, PD = .13, 1.10, .020          # the pocket: from, to (along the tear), how deep
HAIRS = 26000
smooth = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(min(max((x - a) / (b - a), 0), 1))
bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.fbx(filepath=SRC)
ob = next(o for o in bpy.data.objects if o.type == "MESH"); [ob.data.color_attributes.remove(a) for a in list(ob.data.color_attributes)]; arm = next(o for o in bpy.data.objects if o.type == "ARMATURE"); me = ob.data
W = ob.matrix_world.copy(); Wi = W.inverted(); names = [m.name if m else "none" for m in me.materials]
SKIN = next(i for i, n in enumerate(names) if n.startswith("Fbx Default")); TEETH = next(i for i, n in enumerate(names) if n.startswith("teeth")); SALIVA = next(i for i, n in enumerate(names) if n.startswith("saliva"))
T0 = BVHTree.FromPolygons([W @ v.co for v in me.vertices], [tuple(p.vertices) for p in me.polygons if p.material_index == SKIN]); LASHES = []; LASH = next(i for i, n in enumerate(names) if n.startswith("eyelashes_shader"))
for i in {i for p in me.polygons if p.material_index == LASH for i in p.vertices}:                      # the strips of lashes that came with it look like mascara: only where they grew is kept
    p = W @ me.vertices[i].co; q = T0.find_nearest(p)[0]
    if .0025 < (p - q).length < .016: LASHES.append((q, p - q))
old_normals = [(W.to_3x3() @ n.vector).normalized() for n in me.vertex_normals]; old_pos = [W @ v.co for v in me.vertices]

# ---- where the tear runs: an angle round a vertical axis through the mouth, and a height
AX = -.030; A0, A1 = math.radians(17.5), math.radians(73); Z0, RISE = 1.5372, .021
def st(p, side):
    a = math.atan2(p.x * side, -(p.y - AX)); s = (a - A0) / (A1 - A0); q = max(s, 0); return s, p.z - (Z0 + RISE * q ** 1.7 - .0030 * math.sin(pi * min(q, 1)) + (.0011 * noise.noise(Vector((q * 9, side * 3, 1))) + .0006 * noise.noise(Vector((q * 31, side * 5, 7)))) * smooth(0, .12, q))
def half(s, side, up):
    """how far each edge has been pulled from the line"""
    if s <= 0 or s >= 1: return 0.
    return (.0016 + .0094 * smooth(0, .32, s)) * (1 - s) ** .62 * (1.12 if up else .95) * (1 + .22 * noise.noise(Vector((s * 13, side * 2 + up * 4, 3))) + .12 * noise.noise(Vector((s * 41, side * 2 + up * 4, 9))))

bm = bmesh.new(); bm.from_mesh(me); bm.transform(W); bm.verts.ensure_lookup_table()
col = bm.verts.layers.float_color.new("Col")
for v in bm.verts: v[col] = (0, 0, 0, 1)
radial = lambda p: Vector((p.x, p.y - AX, 0)).normalized()
outer = lambda f: f.material_index == SKIN and f.normal.dot(radial(f.calc_center_median())) > .12 and (f.calc_center_median() - Vector((0, AX, f.calc_center_median().z))).length > .045
def zone(p, side, pad=.013): s, t = st(p, side); return p.x * side > .012 and -.10 < s < 1.14 and abs(t) < pad and p.y < -.012

# ---- finer mesh along the tear, so it can be ragged
jaw = lambda p: p.y < .0 and 1.462 < p.z < 1.55 and any(-.35 < st(p, k)[0] < 1.05 and st(p, k)[1] < .004 for k in (-1, 1))      # where the blood runs
for r, pad in ((0, .024), (1, .024), (2, .015), (3, .009)):
    E = {e for f in bm.faces if outer(f) and (any(zone(f.calc_center_median(), k, pad) for k in (-1, 1)) or r < 2 and jaw(f.calc_center_median())) for e in f.edges if e.calc_length() > .0009}
    bmesh.ops.subdivide_edges(bm, edges=list(E), cuts=1, use_grid_fill=True, smooth=.0); bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3]); bm.normal_update()
print("subdivided", len(bm.verts))
W1, W2 = len(names), len(names) + 1
rims = {}
for side in (-1, 1):
    # cut exactly along the line
    F = [f for f in bm.faces if outer(f) and zone(f.calc_center_median(), side, .02)]; T = {}
    for f in F:
        for v in f.verts: T[v] = st(v.co, side)
    for v, (s, t) in list(T.items()):                                     # a vertex almost on the line goes on it
        if abs(t) < .00016 and 0 < s < 1: v.co.z -= t; T[v] = (s, 0.)
    new = {v for v, (s, t) in T.items() if t == 0.}
    for e in {e for f in F for e in f.edges}:
        a, b = e.verts
        if a not in T or b not in T: continue
        (sa, ta), (sb, tb) = T[a], T[b]
        if ta * tb < 0:
            k = ta / (ta - tb); s = sa + (sb - sa) * k
            if 0 < s < 1: _, v = bmesh.utils.edge_split(e, a, k); new.add(v)
    cut = set()
    for v in list(new):
        for f in list(v.link_faces):
            if not f.is_valid: continue
            q = [w for w in f.verts if w in new]
            if len(q) == 2 and not bm.edges.get(q): bmesh.utils.face_split(f, q[0], q[1])
    for v in new:
        for e in v.link_edges:
            if e.other_vert(v) in new and all(outer(f) or True for f in e.link_faces): cut.add(e)
    cut = [e for e in cut if abs(st((e.verts[0].co + e.verts[1].co) / 2, side)[1]) < .0004 and len(e.link_faces) == 2]
    bmesh.ops.split_edges(bm, edges=cut); bm.normal_update()
    # open it
    reg = [v for v in bm.verts if v.link_faces and any(outer(f) for f in v.link_faces) and zone(v.co, side, .045)]; mv = {}
    for v in reg:
        s, t = st(v.co, side); up = (sum(st(f.calc_center_median(), side)[1] for f in v.link_faces) / len(v.link_faces) > 0) if abs(t) < .0004 else t > 0; h = half(s, side, up); a = abs(t)
        d = h * math.exp(-(a / .016) ** 1.15) * (1 if up else -1); n = radial(v.co); swell = smooth(-.02, .12, s) * (1 - smooth(.86, 1.06, s)); lump = 1 + .5 * noise.noise(v.co * 260)
        mv[v] = Vector((0, 0, d)) + n * swell * (.0020 * math.exp(-((a - .0022) / .0026) ** 2) * lump - .0006 * math.exp(-(a / .0009) ** 2)); raw = math.exp(-(a / .0042) ** 1.3) * swell; c = v[col]; v[col] = (max(c[0], raw), max(c[1], raw), 0, 1)
    for v, d in mv.items(): v.co += d
    bm.normal_update()
    # the lining of the mouth behind it is torn too, wider, so it doesn't close the hole
    kill = [f for f in bm.faces if f.material_index == SKIN and not outer(f) and (lambda p: p.x * side > .010 and p.y < -.02 and (lambda q: -.25 < q[0] < 1.25 and abs(q[1]) < .017)(st(p, side)))(f.calc_center_median()) and (f.calc_center_median() - Vector((0, AX, f.calc_center_median().z))).length < .092 and f.calc_center_median().z < 1.575]
    kill = [f for f in kill if f.normal.dot(radial(f.calc_center_median())) < -.08]; print("lining", side, len(kill)); bmesh.ops.delete(bm, geom=kill, context="FACES")
    # raw edge: rings going in from the rim
    rim = [e for e in bm.edges if len(e.link_faces) == 1 and outer(e.link_faces[0]) and all((lambda q: -.02 < q[0] < 1.02 and abs(q[1]) < .012)(st(v.co, side)) for v in e.verts)]; print("rim", side, len(rim)); rims[side] = [v.co.copy() for v in {v for e in rim for v in e.verts}]
    for ring, (inn, back, g, mat) in enumerate(((.0009, -.0004, 1., W1), (.0016, .0005, .9, W1), (.0026, .0003, .55, W1), (.0034, .0012, .8, W1), (.0040, .0042, 1., W2), (.0030, .0070, 1., W2))):
        R = bmesh.ops.extrude_edge_only(bm, edges=rim)["geom"]; vs = [g_ for g_ in R if isinstance(g_, bmesh.types.BMVert)]; fs = [g_ for g_ in R if isinstance(g_, bmesh.types.BMFace)]; rim = [g_ for g_ in R if isinstance(g_, bmesh.types.BMEdge) and all(v in set(vs) for v in g_.verts)]
        for v in vs:
            s, t = st(v.co, side); k = smooth(0, .10, s) * (1 - smooth(.88, 1., s)) * .85 + .15; v.co += -radial(v.co) * inn * k * (1 + .5 * noise.noise(v.co * 420)) + Vector((0, 0, (1 if t > 0 else -1) * back * k)) + noise.noise_vector(v.co * 700) * .0004; v[col] = (g, 1, ring / 6, 1)
        for f in fs: f.material_index = mat; f.smooth = True
bm.normal_update()

# ---- the rows of teeth follow the tear round
for v in {v for f in bm.faces if f.material_index in (TEETH, SALIVA) for v in f.verts}:
    k = smooth(-.112, -.050, v.co.y); v.co.x *= 1 + .74 * k; v.co.z += .0062 * k; v.co.y -= .0015 * k; v[col] = (.25 + .5 * smooth(-.105, -.06, v.co.y), 0, 0, 1)

# ---- blood down the chin and jaw: out of the lower edge, in runs
runs = {k: [(.0 + .062 * i + random.Random(i * 7 + k).uniform(-.03, .03), .014 + .085 * random.Random(i * 13 + k).random() ** 1.7, random.Random(i * 5 + k).uniform(.0008, .0030)) for i in range(16)] for k in (-1, 1)}
for v in bm.verts:
    p = v.co
    if not v.link_faces or v.link_faces[0].material_index != SKIN or p.y > .0: continue
    for side in (-1, 1):
        s, t = st(p, side)
        if p.x * side < -.002 or t > .004: continue
        b = 0.
        for rs, L, w in runs[side]:
            d = -t - half(rs, side, False); x = (s - rs) * .083 + .0032 * noise.noise(Vector((rs * 40, d * 45, side))) - .10 * d * (rs - .3); b = max(b, math.exp(-(x / (w * (1 - .35 * smooth(.004, .03, d) + .5 * smooth(L * .8, L * .97, d)))) ** 2) * (1 - smooth(L * .7, L, d)) * smooth(-.003, .001, d))
        c = v[col]; v[col] = (max(c[0], .92 * b), c[1], c[2], 1)

# ---- stitches
skin_faces = [f for f in bm.faces if f.material_index == SKIN]; bm.verts.ensure_lookup_table(); tree = BVHTree.FromPolygons([v.co for v in bm.verts], [[v.index for v in f.verts] for f in skin_faces]) if not bm.verts.index_update() else None
def surf(side, s, dt):
    """the skin at s along the tear, dt beyond its edge (sign: up or down)"""
    up = dt > 0; a = A0 + s * (A1 - A0); z = Z0 + RISE * s ** 1.7 - .0030 * math.sin(pi * s) + (half(s, side, up) if up else -half(s, side, up)) + dt; d = Vector((math.sin(a) * side, -math.cos(a), 0)); h = tree.ray_cast(Vector((0, AX, z)) + d * .16, -d); return (h[0], h[1]) if h[0] else (Vector((0, AX, z)) + d * .075, d)
SUT = len(names) + 2; made = []; hang = bm.verts.layers.float.new("hang")          # which edge a thread belongs to: 1 = lower, 0 = upper, between = stretched across
def tube(P, r, closed=False, n=7, low=None, mat=None, thin=1.):
    P = [Vector(p) for p in P]; first = len(made); rings = []; N = None
    for i, p in enumerate(P):
        d = ((P[(i + 1) % len(P)] if closed or i < len(P) - 1 else p) - (P[i - 1] if closed or i else p)).normalized(); N = (d.orthogonal() if N is None else (N - d * N.dot(d))).normalized(); B = d.cross(N); q = r * (1 if closed or 0 < i < len(P) - 1 else .6) * (1 - (1 - thin) * math.sin(pi * i / max(len(P) - 1, 1))); rings.append([bm.verts.new(p + (N * math.cos(2 * pi * k / n) + B * math.sin(2 * pi * k / n)) * q) for k in range(n)])
    for i in range(len(P) - (0 if closed else 1)):
        A, B_ = rings[i], rings[(i + 1) % len(P)]
        for k in range(n): f = bm.faces.new((A[k], A[(k + 1) % n], B_[(k + 1) % n], B_[k])); f.material_index = SUT if mat is None else mat; f.smooth = True
    for i, R in enumerate(rings):
        made.extend(R)
        for v in R: v[hang] = (low[0] + (low[1] - low[0]) * i / (len(rings) - 1)) if low else 0.
def bez(a, b, c, d, n): return [((1 - t) ** 3) * a + 3 * (1 - t) ** 2 * t * b + 3 * (1 - t) * t * t * c + t ** 3 * d for t in [i / (n - 1) for i in range(n)]]
for side in (-1, 1):
    r = random.Random(40 + side); S = [.13, .24, .35, .46, .57, .67, .76, .84, .915]
    for i, s in enumerate(S):
        s += r.uniform(-.015, .015); (a, na), (b, nb) = surf(side, s + r.uniform(-.012, .012), .0042 + r.uniform(0, .0012)), surf(side, s + r.uniform(-.012, .012), -.0042 - r.uniform(0, .0012)); R_ = .00036
        holds = i >= 5 or i == 3
        if holds:
            m = (na + nb).normalized() * (.0012 + .0008 * (i < 5)); tube(bez(a - na * .001, a + m * 1.5 + (b - a) * .15, b + m * 1.5 + (a - b) * .15, b - nb * .001, 14), R_, low=(0, 1)); k = a + na * .0009 + (b - a) * .12
            for j in range(3): tube([k + (noise.noise_vector(Vector((j, q, s * 50 + side))) * .0010) for q in range(6)], R_ * 1.1)
            for g in (-1, 1): e = Vector((side * r.uniform(-.2, 1), r.uniform(-.3, .1), g * .6 + r.uniform(-.5, .2))).normalized() * r.uniform(.004, .008); tube(bez(k, k + na * .002, k + e * .6 + na * .002, k + e, 8), R_)
        else:                                                             # torn through: both ends still in the skin, hanging
            for j_, (q, n_) in enumerate(((a, na), (b, nb))):
                L = r.uniform(.006, .019); e = q + n_ * r.uniform(.001, .003) + Vector((r.uniform(-.002, .002), 0, -L)); tube(bez(q - n_ * .001, q + n_ * .003, e + n_ * .003 + Vector((0, 0, L * .4)), e, 12), R_, low=(j_, j_))
        for q, n_ in ((a, na), (b, nb)):                                  # the holes are sore
            for v in bm.verts:
                if v.link_faces and v.link_faces[0].material_index == SKIN and (v.co - q).length < .0035: c = v[col]; g_ = math.exp(-((v.co - q).length / .0013) ** 2); v[col] = (max(c[0], .8 * g_), max(c[1], g_), c[2], 1)
# ---- a pocket of wet flesh behind each tear, or you'd see straight through his head (nothing draws the inside of the skin)
pocket = []
for side in (-1, 1):
    NS, NU = 22, 11; G = []
    for i in range(NS):
        s = PS0 + (PS1 - PS0) * i / (NS - 1); a = A0 + s * (A1 - A0); d = Vector((math.sin(a) * side, -math.cos(a), 0)); row = []
        for j in range(NU):
            u = -1 + 2 * j / (NU - 1); z = Z0 + RISE * max(s, 0) ** 1.7 - .0030 * math.sin(pi * min(max(s, 0), 1)) + u * .021; h = T0.ray_cast(Vector((0, AX, z)) + d * .16, -d)[0] or Vector((0, AX, z)) + d * .075
            v = bm.verts.new(h - d * (.0035 + PD * math.sqrt(max(1 - u * u, 0)) * (1 - smooth(.50, 1.02, s)) + .0012 * noise.noise(h * 190))); v[hang] = (1 - smooth(-.9, .9, u)) * (1 - smooth(.90, 1.42, s)); v[col] = (.3, 1, .9, 1); row.append(v)
        G.append(row)
    for i in range(NS - 1):
        for j in range(NU - 1):
            q = (G[i][j], G[i + 1][j], G[i + 1][j + 1], G[i][j + 1]); f = bm.faces.new(q if side > 0 else q[::-1]); f.material_index = W2; f.smooth = True
    pocket += [v for r_ in G for v in r_]
made += pocket

# ---- the two shapes
HINGE = Vector((0, -.010, 1.578)); DROP = math.radians(27); mset = set(made); scream, wider = {}, {}
DL = bm.verts.layers.deform.active; lower_g = {g.index for g in ob.vertex_groups if "TeethLower" in g.name or "_Tongue" in g.name}          # which jaw a tooth is in: its bones know
low_of = lambda v: sum(w for g, w in v[DL].items() if g in lower_g)
lipL = {g.index for g in ob.vertex_groups if any(k in g.name for k in ("LipLower", "InteriorLower", "Chin", "C_Jaw"))}; lipU = {g.index for g in ob.vertex_groups if any(k in g.name for k in ("LipUpper", "InteriorUpper", "Philtrum", "Nose"))}
def jaw_weight(v):
    p = v.co
    if v in mset: return v[hang]
    if v.link_faces and v.link_faces[0].material_index in (TEETH, SALIVA): return min(low_of(v), 1.)
    side = 1 if p.x >= 0 else -1; s, t = st(p, side); seam = Z0 if s < 0 else None
    d = p.z - 1.5348 if s < 0 else t; w = 1. if d < 0 else 0.
    if s < .03 and abs(p.z - 1.535) < .018:                                # between the corners of the mouth it opens where the lips meet
        lo, up = sum(q for g, q in v[DL].items() if g in lipL), sum(q for g, q in v[DL].items() if g in lipU)
        if lo + up > .25: w = smooth(.30, .70, lo / (lo + up))
    if s > .90: w = (1 - smooth(-.016, .004, t)) * (1 - smooth(.90, 1.42, s)) if s > 1 else max(w * (1 - smooth(.90, 1.42, s)), 0)
    if p.y > -.012: w *= 1 - smooth(-.012, .012, p.y)
    return w * smooth(1.446, 1.484, p.z - .55 * (p.y + .075))
# the corners of the mouth have gone right through: only strings of it are left
JW = {v: jaw_weight(v) for v in bm.verts if abs(v.co.z - 1.535) < .03 and v.co.y < -.06}
gone = [f for f in bm.faces if f.material_index in (SKIN, W1, W2) and all(v in JW for v in f.verts) and max(JW[v] for v in f.verts) - min(JW[v] for v in f.verts) > .4 and any(v not in mset for v in f.verts)]; print("corners", len(gone))
ends = {k: ([], []) for k in (-1, 1)}
for f in gone:
    for v in f.verts:
        if abs(v.co.x) > .021: ends[1 if v.co.x > 0 else -1][JW[v] > .5].append(v.co.copy())
bmesh.ops.delete(bm, geom=gone, context="FACES_ONLY")
for k, (U_, L_) in ends.items():
    r = random.Random(90 + k)
    for i in range(7):
        a, b = r.choice(U_), r.choice(L_); inn = -radial(a) * r.uniform(.0005, .004); a, b = a + inn, b + inn * r.uniform(.4, 1.3); m = (a + b) / 2 + noise.noise_vector(a * 900) * .0016
        n0 = len(made); tube(bez(a, m, m, b, 13), r.uniform(.00045, .00125), low=(0, 1), mat=W1, thin=r.uniform(.22, .5), n=6)
        for v in made[n0:]: v[hang] = smooth(0, 1, v[hang]) if i % 2 else v[hang]
mset = set(made)
R0 = lambda a: Matrix.Rotation(a, 3, "X")
for v in bm.verts:
    p = v.co; w = jaw_weight(v); q = HINGE + R0(DROP * w) @ (p - HINGE); side = 1 if p.x >= 0 else -1; s, t = st(p, side); d = Vector((0, 0, 0))
    if p.y < -.02 and not (v.link_faces and v.link_faces[0].material_index in (TEETH, SALIVA)):
        k = (1 - w) * math.exp(-max(t if s > 0 else p.z - Z0, 0) / .014) * (1 - smooth(.80, 1.1, s)); d += Vector((0, 0, .0042 * k)) + radial(p) * .0012 * k * smooth(0, .2, s)                    # the upper lip and cheek go up, baring the teeth
    q += d; q += (Vector((-side * .0045, .0, 0)) * w * math.sin(pi * min(max(s, 0), 1)) if 0 < s < 1 else Vector((0, 0, 0)))                    # stretched cheeks are drawn in
    if (q - p).length > 1e-6: scream[v] = q
    if v not in mset and not (v.link_faces and v.link_faces[0].material_index in (TEETH, SALIVA)) and p.y < 0 and -.02 < s < 1 and abs(t) < .05: wider[v] = p + Vector((0, 0, .42 * half(s, side, t > 0) * math.exp(-(max(abs(t) - half(s, side, t > 0), 0) / .013) ** 1.2) * (1 if t > 0 else -1)))
    elif v in mset and 0 < s < 1: wider[v] = p + Vector((0, 0, .42 * half(s, side, False) * (1 - 2 * v[hang])))
# ---- hair. Where: how thick it grows at a point of the skin (scalp, beard)
gname = {g.index: g.name for g in ob.vertex_groups}; part = lambda v, *keys: sum(w for g, w in v[DL].items() if any(k in gname[g] for k in keys))
def ramp(x, *P):
    for (a, p), (b, q) in zip(P, P[1:]):
        if x <= b: return p + (q - p) * smooth(a, b, x)
    return P[-1][1]
def scalp(p):
    a = math.degrees(math.atan2(abs(p.x), -(p.y - .0))); line = ramp(a, (0, 1.6700), (22, 1.6690), (38, 1.6640), (55, 1.6450), (72, 1.6330), (84, 1.6060), (100, 1.6020), (125, 1.5800), (180, 1.5420)) + .0022 * noise.noise(p * 130)
    return smooth(-.004, .007, p.z - line)
def beard(p):
    x = abs(p.x); top = ramp(x, (0, 1.5555), (.012, 1.5560), (.026, 1.5520), (.045, 1.5520), (.060, 1.5590), (.071, 1.5800), (.077, 1.6060)) + .0025 * noise.noise(p * 110); k = smooth(-.004, .005, top - p.z) * smooth(.012, -.012, p.y) * smooth(1.462, 1.490, p.z)
    k *= 1 - .75 * smooth(.028, .040, x) * smooth(1.5380, 1.5500, p.z) * (1 - smooth(.060, .070, x))                                                       # thin on the cheek itself
    return k * (1 if p.z > 1.535 else .55 + .45 * smooth(.030, .012, abs(p.z - 1.505)))
skinv = {v for f in bm.faces if f.material_index == SKIN for v in f.verts}; grow = {}
for v in skinv:
    lips = min(part(v, "LipLower", "LipUpper", "LipCorner"), 1.); red = smooth(.35, .75, lips) * smooth(.011, .007, abs(v.co.z - 1.5355)); c = v[col]
    k = max(scalp(v.co), beard(v.co) * (1 - smooth(.25, .7, lips) * smooth(.0125, .0095, abs(v.co.z - 1.5355)))) * (1 - min(part(v, "_Ear") * 1.6, 1.)) * (1 - smooth(.15, .5, c[1])); grow[v] = k; v[col] = (c[0], c[1], .55 + .45 * red if red > .12 else .45 * k, 1)
rnd = random.Random(19); hairs = []; UVL = bm.loops.layers.uv.active
def hair(f, bary, d, L, r, bend=Vector((0, 0, 0)), seg=1):
    """one hair out of face f. It's carried by the three corners it grows between"""
    co = sum((v.co * b for v, b in zip(f.verts, bary)), Vector()); n = sum((v.normal * b for v, b in zip(f.verts, bary)), Vector()).normalized(); d = d.normalized(); X = d.orthogonal().normalized(); Y = d.cross(X); V = []; prev = None
    for i in range(seg + 1):
        t = i / seg; p = co - n * .0002 + d * L * t + bend * L * t * t; q = [bm.verts.new(p)] if i == seg else [bm.verts.new(p + (X * math.cos(2.0944 * k) + Y * math.sin(2.0944 * k)) * r * (1 - .55 * t)) for k in range(3)]
        if prev:
            for k in range(3): g = bm.faces.new((prev[k], prev[(k + 1) % 3], q[0]) if len(q) == 1 else (prev[k], prev[(k + 1) % 3], q[(k + 1) % 3], q[k])); g.material_index = SUT + 1; g.smooth = True
        V += q; prev = q
    red = sum(v[col][0] * b for v, b in zip(f.verts, bary))
    for v in V: v[col] = (red, 0, 0, 1)
    for g in {g for v in V for g in v.link_faces}:
        for l in g.loops: l[UVL].uv = (9, 9)
    for D in (scream, wider):
        m = sum(((D.get(v, v.co) - v.co) * b for v, b in zip(f.verts, bary)), Vector())
        if m.length > 1e-6:
            for v in V: D[v] = v.co + m
    hairs.append((V, max(zip(bary, f.verts), key=lambda q: q[0])[1], n))
def anywhere(): a, b = rnd.random(), rnd.random(); a, b = (1 - a, 1 - b) if a + b > 1 else (a, b); return (1 - a - b, a, b)
F = [f for f in bm.faces if f.material_index == SKIN and len(f.verts) == 3 and max(grow[v] for v in f.verts) > .04]; crown = Vector((0, .030, 1.715))
heavy = [f.calc_area() * sum(grow[v] for v in f.verts) * (2.3 if f.calc_center_median().z < 1.60 and f.calc_center_median().y < .0 else 1.) for f in F]
for f in rnd.choices(F, heavy, k=HAIRS):
    b = anywhere(); p = f.calc_center_median(); n = f.normal; k = sum(grow[v] * q for v, q in zip(f.verts, b)); top = p.z > 1.60 or p.y > .0
    flow = (p - crown) if top else Vector((p.x * .5, .25 * (p.z < 1.50) * .1, -.06)); flow = (flow - n * flow.dot(n)).normalized(); j = noise.noise_vector(p * 60) * .5 + Vector([rnd.uniform(-.35, .35) for _ in range(3)])
    hair(f, b, n * (.55 if top else .62) + flow * .75 + j * .6, rnd.uniform(.0011, .0020) * (.6 + .4 * k) * (1 if top else 1.6), rnd.uniform(.00009, .00013) * (1 if top else 1.15))
# brows: they start upright by the nose, lie over sideways, and the lower and upper hairs meet in the middle of it
bm.faces.ensure_lookup_table(); bf = [f for f in bm.faces if f.material_index == SKIN and len(f.verts) == 3 and 1.60 < f.calc_center_median().z < 1.65 and f.calc_center_median().y < -.06]; bt = BVHTree.FromPolygons([v.co for v in bm.verts], [[v.index for v in f.verts] for f in bf]) if not bm.verts.index_update() else None
brow = lambda s: (.0098 + .0478 * s, 1.6212 + .0066 * math.sin(pi * min(s, 1) ** .95 * .72) - .0030 * smooth(.62, 1., s), .0062 * smooth(-.06, .14, s) * (1 - .80 * smooth(.45, 1.02, s)))       # x, height, half thickness
for side in (-1, 1):
    for _ in range(980):
        s = rnd.random() ** .92; x, z, w = brow(s); u = max(-1.5, min(1.5, rnd.gauss(0, .56))); w *= 1 + .22 * noise.noise(Vector((s * 14, side * 3, 0)))
        if side > 0 and .60 < s < .655 and rnd.random() < .93: continue                                  # an old scar through this one
        o = Vector(((x + .045 * s) * side, -.30, z + u * w)); h = bt.ray_cast(o, Vector((-side * .25 * s, 1, 0)))
        if h[0] is None: continue
        f = bf[h[2]]; A_, B_, C_ = (v.co for v in f.verts); m = Matrix((A_ - C_, B_ - C_, (A_ - C_).cross(B_ - C_).normalized())).transposed().inverted() @ (h[0] - C_); b = [max(q, 0) for q in (m.x, m.y, 1 - m.x - m.y)]; b = [q / sum(b) for q in b]; n = h[1]
        up = 1.25 * (1 - smooth(.0, .30, s)) + .22 - .62 * smooth(.45, 1., s) - .42 * u; d = Vector((side * (.35 + .75 * smooth(0, .3, s)), .30 * s, up)); d = (d - n * d.dot(n)).normalized() + n * rnd.uniform(.16, .38) + Vector([rnd.uniform(-.13, .13) for _ in range(3)])
        hair(f, b, d, rnd.uniform(.0048, .0082) * (1 - .35 * smooth(.7, 1., s)) * (1 - .3 * (1 - smooth(0, .12, s))), rnd.uniform(.00009, .00014), bend=Vector((side * .12, .10 * s, -.18)) - n * .26, seg=3)
lt = [f for f in bm.faces if f.material_index == SKIN and len(f.verts) == 3 and 1.585 < f.calc_center_median().z < 1.632 and f.calc_center_median().y < -.06]; bm.verts.index_update(); lb = BVHTree.FromPolygons([v.co for v in bm.verts], [[v.index for v in f.verts] for f in lt])
for low, count, long_ in ((False, 260, .62), (True, 90, .42)):
    for q, d in rnd.choices([(q, d) for q, d in LASHES if (d.z < 0) == low], k=count):
        q = q + Vector((rnd.uniform(-.0008, .0008), 0, 0)); h = lb.find_nearest(q); f = lt[h[2]]; A_, B_, C_ = (v.co for v in f.verts); b = [1 / max((h[0] - v).length, 1e-6) for v in (A_, B_, C_)]; b = [w / sum(b) for w in b]
        hair(f, b, d.normalized() + Vector([rnd.uniform(-.12, .12) for _ in range(3)]), min(d.length, .0085) * rnd.uniform(.6, 1.) * long_, .00006, bend=Vector((0, 0, .25 if not low else -.12)), seg=2)
print("hairs", len(hairs)); hair_n = {}; bm.verts.index_update()
HR = [([v.index for v in V], root.index) for V, root, _ in hairs]; hair_n = {v.index: n for V, _, n in hairs for v in V}
shapes = [(nm, {v.index: q for v, q in D.items()}) for nm, D in (("Scream", scream), ("Wider", wider))]
bm.transform(Wi); bm.verts.index_update(); made_i = [v.index for v in made]
for v in set(made) - set(pocket): v[col] = (.35, 1, .5, 1)
bm.to_mesh(me); bm.free()
for n in ("wound", "lining", "suture", "hair"): me.materials.append(bpy.data.materials.new(n))
me.materials[SKIN] = bpy.data.materials.new("head_skin")

# threads hang on whatever skin is nearest; then no more than 8 bones a vertex
kd = KDTree(len(old_pos)); [kd.insert(p, i) for i, p in enumerate(old_pos)]; kd.balance(); src = {}
skin_v = {v for p in me.polygons if p.material_index == SKIN for v in p.vertices}; k2 = KDTree(len(skin_v)); [k2.insert(W @ me.vertices[i].co, i) for i in skin_v]; k2.balance()
for i in made_i:
    _, j, _ = k2.find(W @ me.vertices[i].co)
    for g in me.vertices[j].groups: ob.vertex_groups[g.group].add([i], g.weight, "REPLACE")
VG = list(ob.vertex_groups)
for V, root in HR:
    for g in me.vertices[root].groups: VG[g.group].add(V, g.weight, "REPLACE")
# the neck has to shade like the body it meets: keep the old normals wherever nothing moved
me.polygons.foreach_set("use_smooth", [True] * len(me.polygons)); me.update(); N = []; R3 = Wi.to_3x3()
for v in me.vertices:
    if v.index in hair_n: N.append((R3 @ hair_n[v.index]).normalized()); continue                          # a hair is lit like the skin it's on
    p = W @ v.co; q, j, d = kd.find(p); far = max(0, 1 - 0) if d < 1e-5 and not any(abs(st(p, k)[1]) < .03 and -.2 < st(p, k)[0] < 1.3 for k in (-1, 1)) else 0; N.append((R3 @ old_normals[j]).normalized() if far else v.normal.copy())
me.normals_split_custom_set_from_vertices(N)
ob.shape_key_add(name="Basis", from_mix=False)
for nm, D in shapes:
    K = ob.shape_key_add(name=nm, from_mix=False)
    for i, q in D.items(): K.data[i].co = Wi @ q
    K.value = 0
me.color_attributes.active_color = me.color_attributes["Col"]
print("verts", len(me.vertices), "tris", len(me.polygons))
bpy.ops.object.select_all(action="DESELECT"); ob.select_set(True); arm.select_set(True)
e = ob.parent
if OUT != "-": bpy.ops.export_scene.fbx(filepath=OUT, use_selection=True, object_types={"ARMATURE", "MESH", "EMPTY"}, add_leaf_bones=False, bake_anim=False, mesh_smooth_type="FACE", colors_type="LINEAR", axis_forward="-Z", axis_up="Y", use_armature_deform_only=False)
print("shapes", [k.name for k in me.shape_keys.key_blocks]) if me.shape_keys else print("NO SHAPES")
bpy.ops.wm.save_as_mainfile(filepath="/tmp/torn.blend")
