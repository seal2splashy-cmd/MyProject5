"""build_teke_blender.py - the woman who was cut in half. Blender (bpy) 4.x/5.x:
    python Tools/build_teke_blender.py <husk body.fbx> <head.fbx> <out.fbx>      (both exported from Unreal: body_parts_ue59.py, torn_face_ue59.py)
Made out of MetaHumans, so what goes in and what comes out both stay out of the repo.

She's torn off at the waist: what's left is a starved chest, arms that have grown too long from being walked on, the lower spine dragging
behind like a tail, and two lengths of gut. The eyes have healed over. She has her own small skeleton (AHTeke.cpp moves every bone of it, there are no
animations): spine, arms and fingers, jaw, tail_01-07, gutA_01-08, gutB_01-06 and hair_00-13 with six bones each.
Vertex colours are the same as everywhere else: flesh R = blood, G = bone, B = depth; cloth R = blood, G = dirt, B = folds."""
import bpy, bmesh, sys, math, random, collections
from mathutils import Vector, Matrix, noise
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree
BODY, HEAD, OUT = sys.argv[1:4]; pi = math.pi
clamp = lambda x, a=0., b=1.: min(max(x, a), b)
smooth = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(clamp((x - a) / (b - a)))
nz = lambda p, s=0.: noise.noise(Vector(p) + Vector((0, 0, s)))
SLOTS = ["skin_body", "skin_head", "teeth", "saliva", "flesh", "gut", "cloth", "hair"]; IX = {n: i for i, n in enumerate(SLOTS)}

# ---- the bones that are kept, and where everything else goes
KEEP = ["spine_03", "spine_04", "spine_05", "neck_01", "neck_02", "head"] + [b + s for s in ("_l", "_r") for b in ["clavicle", "upperarm", "lowerarm", "hand"] + [f + "_0" + str(i) for f in ("thumb", "index", "middle", "ring", "pinky") for i in (1, 2, 3)]]
def load(path):
    bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.fbx(filepath=path)
    ob = next(o for o in bpy.data.objects if o.type == "MESH"); arm = next(o for o in bpy.data.objects if o.type == "ARMATURE"); W = ob.matrix_world.copy(); bones = arm.data.bones
    at = {b.name: arm.matrix_world @ b.head_local for b in bones}; to = {}
    for b in bones:
        q = b
        while q and q.name not in KEEP: q = q.parent
        to[b.name] = q.name if q else "spine_03"
    bm = bmesh.new(); bm.from_mesh(ob.data); bm.transform(W); D = bm.verts.layers.deform.active; names = [g.name for g in ob.vertex_groups]; w = []
    for v in bm.verts:
        d = collections.defaultdict(float)
        for g, q in v[D].items(): d[to.get(names[g], "spine_03")] += q
        w.append(dict(d))
    return bm, w, at, names, D
def weights_layer(bm, w):
    """weights as float layers, so that cutting edges shares them out by itself"""
    L = {k: bm.verts.layers.float.new("w_" + k) for k in KEEP}
    bm.verts.ensure_lookup_table()
    for v, d in zip(bm.verts, w):
        for k, q in d.items(): v[L[k]] = q
    return L

# ================================================================ the body
bm, w, at, _, _ = load(BODY); L = weights_layer(bm, w); del w
isarm = lambda n: n.split("_")[0] in ("upperarm", "lowerarm", "hand", "thumb", "index", "middle", "ring", "pinky")
bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.co.z < .93 and sum(v[L[k]] for k in KEEP if isarm(k)) < .2], context="VERTS")
seen, comps = set(), []                                                   # nothing of the legs
bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
trunk = lambda f: all(sum(v[L[k]] for k in KEEP if isarm(k)) < .6 and v.co.z < 1.40 for v in f.verts)
for size in (.0095, .0062): bmesh.ops.subdivide_edges(bm, edges=list({e for f in bm.faces if trunk(f) for e in f.edges if e.calc_length() > size}), cuts=1, use_grid_fill=True, smooth=0.); bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])

# ---- starved. A map of space, so the head's neck and the body's neck go to the same place
g = lambda p, c, r: math.exp(-sum(((a - b) / q) ** 2 for a, b, q in zip(p, c, r)))
def starve(p):
    x, y, z = p; s = 1 if x >= 0 else -1; ax = abs(x); neck = smooth(1.385, 1.45, z)
    nx = s * (ax * (1 - .17 * (1 - neck)) - .010 * smooth(.02, .06, ax) * neck); ny = y; cy = -.012
    deep_ = .12 * smooth(1.40, 1.30, z) + .16 * smooth(1.20, 1.10, z); ny = cy + (y - cy) * (1 - deep_)                     # the belly's gone
    ny -= .010 * smooth(.02, .06, y) * g((ax, 0, z), (.045, 0, 1.25), (.022, 1, .12)); return Vector((nx, ny, z))
def ribs(p, n):
    """how far out the skin goes for the bones under it"""
    ax = abs(p.x); a = math.atan2(ax, -(p.y + .012)); d = 0.                    # 0 in front, pi behind
    if 1.085 < p.z < 1.37:
        line = p.z + .050 * math.cos(a * .95) + .018 * math.sin(a * 2); ph = (line - 1.075) / .0275; r = .5 + .5 * math.cos(2 * pi * ph)
        d += (.0078 * r ** 1.6 - .0042) * smooth(1.085, 1.12, p.z) * smooth(1.365, 1.31, p.z) * smooth(.020, .050, ax) * (1 - .75 * smooth(2.35, 2.75, a))
    if n.y < .25 and .012 < ax < .17:                                         # the collarbones stand out, with a hollow above and below
        zc = 1.385 - .125 * ax; d += (.0065 * math.exp(-((p.z - zc) / .0085) ** 2) - .0085 * math.exp(-((p.z - zc - .021) / .011) ** 2) - .0040 * math.exp(-((p.z - zc + .024) / .014) ** 2)) * smooth(.012, .035, ax) * smooth(.17, .13, ax) * smooth(.25, -.1, n.y)
    if p.y > 0 and ax < .03: d += (.0095 * (.5 + .5 * math.cos(2 * pi * p.z / .031)) - .001) * math.exp(-(ax / .0095) ** 2) * smooth(1.44, 1.40, p.z)                 # the knobs of the spine
    return d
S = {k: starve(p) for k, p in at.items()}
def bone(k): return S[k]
# ---- the arms: longer, thinner, and every joint too big
GROW = {"upperarm": 1.20, "lowerarm": 1.27, "hand": 1.17}; NEW = {}
def place(k):
    if k in NEW: return NEW[k]
    n, s = k.rsplit("_", 1)[0], k[-1]
    if n == "upperarm": r = S[k] + Vector((0, 0, -.006))
    elif n == "lowerarm": r = place("upperarm_" + s) + (at[k] - at["upperarm_" + s]) * GROW["upperarm"]
    elif n == "hand": r = place("lowerarm_" + s) + (at[k] - at["lowerarm_" + s]) * GROW["lowerarm"]
    else: r = place("hand_" + s) + (at[k] - at["hand_" + s]) * GROW["hand"]
    NEW[k] = r; return r
THIN = {"upperarm": .70, "lowerarm": .70}
def limb(k, p):
    """where a point goes that belongs to this bone alone"""
    n, s = k.rsplit("_", 1)[0], k[-1]
    if n in ("upperarm", "lowerarm"):
        q = {"upperarm": "lowerarm_", "lowerarm": "hand_"}[n] + s; a, b = at[k], at[q]; ax = (b - a).normalized(); u = p - a; t = u.dot(ax); o = u - ax * t; f = t / (b - a).length
        thin = THIN[n] * (1 - .06 * math.sin(pi * clamp(f))); joint = math.exp(-((f - 1) / .12) ** 2) + (math.exp(-(f / .12) ** 2) if n == "lowerarm" else 0); return place(k) + ax * t * GROW[n] + o * (thin + (.94 - thin) * clamp(joint))
    h = "hand_" + s; u = (p - at[h]); return place(h) + u * GROW["hand"]
def arm_part(k): return isarm(k)
moved = {}
bm.normal_update()
NR = bm.verts.layers.float_vector.new("smooth")                            # the same place without the ribs: cloth doesn't go in between them
def warp(v, L):
    p = v.co.copy(); A = [(k, v[L[k]]) for k in KEEP if v[L[k]] > 1e-4]; tot = sum(q for _, q in A) or 1; aw = sum(q for k, q in A if arm_part(k)) / tot; o = starve(p); q = o + v.normal * ribs(p, v.normal) * (1 - smooth(.05, .5, aw))
    if aw > 0: far = sum((limb(k, p) * (w_ / tot) for k, w_ in A if arm_part(k)), Vector()); q = q * (1 - aw) + far; o = o * (1 - aw) + far
    return q, o
for v in bm.verts:
    moved[v], v[NR] = warp(v, L)
for v, q in moved.items(): v.co = q
bm.normal_update()
# fingers: skin on bone, and the tendons across the back of the hand show
for k in KEEP:
    if k.startswith(("upperarm", "lowerarm", "hand", "thumb", "index", "middle", "ring", "pinky")): S[k] = place(k)

# ---- hospital gown: tied at the neck, open down the back, and it ends where she does
WAIST = 1.085; skin0 = BVHTree.FromBMesh(bm); bm.verts.index_update(); calm = BVHTree.FromPolygons([Vector(v[NR]) for v in bm.verts], [[v.index for v in f.verts] for f in bm.faces])
def hem(p): a = math.atan2(p.x, -p.y); return 1.012 + .050 * nz((math.cos(a) * 1.5, math.sin(a) * 1.5, 3)) + .035 * nz((math.cos(a) * 5, math.sin(a) * 5, 9)) + .012 * nz((a * 9, 0, 4)) + .05 * smooth(1.9, 2.6, abs(a))
def torn(C, rag, seed): return lambda p: C + rag * (nz(p * 14, seed) + .6 * nz(p * 38, seed + 4))
cloth = {}
def gown():
    armf = lambda v, s: (v.co - S["upperarm_" + s]).dot((S["lowerarm_" + s] - S["upperarm_" + s]).normalized()) / (S["lowerarm_" + s] - S["upperarm_" + s]).length
    def ok(v):
        p = v.co; s = "l" if p.x > 0 else "r"; aw = sum(v[L[k]] for k in KEEP if arm_part(k)); a = abs(math.atan2(p.x, -(p.y + .01)))
        if p.z < hem(p) and aw < .5: return False
        if aw > .02 and armf(v, s) > (.44 if s == "l" else .20) + .07 * nz(p * 20) + .04 * nz(p * 60): return False
        neck = 1.392 + .018 * smooth(.02, .10, abs(p.x)) - .030 * smooth(1.2, .0, a) + .01 * smooth(1.8, 2.8, a)
        if p.z > neck: return False
        gap = .010 + .085 * smooth(1.385, 1.18, p.z) + .010 * nz((0, p.z * 14, 7)); return not (a > 1.9 and abs(p.x) < gap)
    good = {v for v in bm.verts if ok(v)}; F = [f for f in bm.faces if all(v in good for v in f.verts)]
    D = bmesh.ops.duplicate(bm, geom=F + list({e for f in F for e in f.edges}) + list({v for f in F for v in f.verts}))["geom"]; fs = [q for q in D if isinstance(q, bmesh.types.BMFace)]; vs = {v for f in fs for v in f.verts}
    isl, seen = [], set()                                                 # only the big piece
    for v in vs:
        if v in seen: continue
        st, c = [v], []; seen.add(v)
        while st:
            a = st.pop(); c.append(a)
            for e in a.link_edges:
                b = e.other_vert(a)
                if b in vs and b not in seen: seen.add(b); st.append(b)
        isl.append(c)
    big = max(len(c) for c in isl); drop = [v for c in isl if len(c) < big * .2 for v in c]; bmesh.ops.delete(bm, geom=drop, context="VERTS"); vs = {v for v in vs if v.is_valid}; fs = [f for f in fs if f.is_valid]
    base = {v: Vector(v[NR]) for v in vs}; nn = {v: calm.find_nearest(base[v])[1] for v in vs}; P = {v: base[v] + nn[v] * .0165 for v in vs}; nb = {v: [e.other_vert(v) for e in v.link_edges] for v in vs}; edge = {v for v in vs if any(len(e.link_faces) == 1 for e in v.link_edges)}
    for it in range(70): P = {v: (p.lerp(sum((P[j] for j in nb[v]), Vector()) / len(nb[v]), .6) if v not in edge or it % 3 == 0 else p) for v, p in P.items()}
    for v, p in P.items():
        b, n = base[v], nn[v]; aw = sum(v[L[k]] for k in KEEP if arm_part(k)); a = math.atan2(b.x, -b.y); front = smooth(1.5, .6, abs(a)); low = smooth(1.36, 1.05, b.z); p = p + n * max(.0135 - .024 * smooth(1.45, 1.05, abs(a)) * smooth(1.12, 1.16, b.z) * smooth(1.345, 1.31, b.z) * (1 - min(aw * 4, 1)) - (p - b).dot(n), 0)
        ridge = lambda q: 1 - abs(noise.noise(q)) * 2.3
        h = .0095 * ridge(Vector((a * 2.4, b.z * 4.5, 1))) * (.4 + low) + .0030 * ridge(Vector((a * 6.5 + b.z * 3, b.z * 9, 5))) + .0035 * ridge(Vector((b.x * 28, b.z * 34, 3))) * aw + .0050 * ridge(Vector((b.x * 13 + b.z * 16, b.z * 5, 8))) * g((abs(b.x), 0, b.z), (.14, 0, 1.30), (.06, 1, .06))
        sag = (.030 * low * front + .012 * low) * (1 - aw); v.co = p + n * (h + .003) + Vector((n.x * .6, n.y, 0)) * sag
        soak = smooth(.115, .0, b.z - hem(b) - .02 + .05 * nz(b * 9, 3)); cloth[v] = (clamp(soak * 1.15 + .5 * smooth(.62, .72, .5 + .5 * nz(b * 7, 26))), clamp(.08 + .30 * nz(b * 6, 2) + .34 * front * low), clamp(.5 + h / .011), 1)
    UV = bm.loops.layers.uv.active
    for f in fs:
        f.material_index = IX["cloth"]; A = [math.atan2(base[l.vert].x, -base[l.vert].y) for l in f.loops]
        if max(A) - min(A) > pi: A = [a + 2 * pi if a < 0 else a for a in A]
        for l, a in zip(f.loops, A): l[UV].uv = (a * 1.45, base[l.vert].z / .10)
    # loose threads and a rim with some thickness
    rim = [e for f in fs for e in f.edges if len(e.link_faces) == 1]; R = bmesh.ops.extrude_edge_only(bm, edges=list(set(rim)))["geom"]
    for q in R:
        if isinstance(q, bmesh.types.BMVert):
            h, n, _, _ = skin0.find_nearest(q.co); near = min((e.other_vert(q) for e in q.link_edges if e.other_vert(q) in cloth), key=lambda o: (o.co - q.co).length, default=None); q.co = q.co - n * .004 + Vector((0, 0, -.004 * random.random())); cloth[q] = cloth.get(near, (1, .5, .4, 1))
        elif isinstance(q, bmesh.types.BMFace): q.material_index = IX["cloth"]
    print("gown", len(vs))
for f in bm.faces: f.material_index = IX["skin_body"]
random.seed(4); gown()
# what's under the front of it is drawn in a little, so that it never comes through
bm.normal_update()
for v in [v for v in bm.verts if v not in cloth]:
    k = smooth(1.10, 1.15, v.co.z) * smooth(1.350, 1.315, v.co.z) * smooth(1.55, 1.25, abs(math.atan2(v.co.x, -v.co.y))) * smooth(.30, .05, sum(v[L[q]] for q in KEEP if arm_part(q)))
    if k > 0: c = Vector((v.co.x * .55, -.004, v.co.z)); v.co = v.co + (c - v.co).normalized() * .017 * k

# ---- torn through
def beyond(p): a = math.atan2(p.x, -p.y); u = Vector((math.cos(a), math.sin(a), 0)); return WAIST - p.z + .024 * nz(u * 1.4, 1) + .017 * nz(u * 3.6, 5) + .008 * nz(u * 9, 8) + .003 * nz(u * 26, 2)
T = {v: beyond(v.co) for v in bm.verts if v not in cloth and abs(v.co.x) < .2 and sum(v[L[k]] for k in KEEP if arm_part(k)) < .5}
for v in T:
    if abs(T[v]) < .0004: T[v] = .0004 if T[v] >= 0 else -.0004
new = set()
for e in [e for e in bm.edges if e.verts[0] in T and e.verts[1] in T and T[e.verts[0]] * T[e.verts[1]] < 0]: a, b = e.verts; _, v = bmesh.utils.edge_split(e, a, T[a] / (T[a] - T[b])); new.add(v)
for v in list(new):
    for f in list(v.link_faces):
        if f.is_valid:
            q = [x for x in f.verts if x in new]
            if len(q) == 2 and not bm.edges.get(q): bmesh.utils.face_split(f, q[0], q[1])
bmesh.ops.delete(bm, geom=[v for v, t in T.items() if t > 0], context="VERTS"); bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
new = {v for v in new if v.is_valid}; nx = collections.defaultdict(list)
for v in new:
    for e in v.link_edges:
        if len(e.link_faces) == 1 and e.other_vert(v) in new: nx[v].append(e.other_vert(v))
loop = [next(v for v in nx if len(nx[v]) == 2)]; prev = None
while True:
    q = [x for x in nx[loop[-1]] if x is not prev]; prev = loop[-1]
    if not q or q[0] is loop[0]: break
    loop.append(q[0])
print("waist", len(loop), "of", len(new))
if sum(a.co.x * b.co.y - b.co.x * a.co.y for a, b in zip(loop, loop[1:] + loop[:1])) > 0: loop.reverse()

# ================================================================ everything goes in here
V, N_, C_, WT, F_ = [], [], [], [], []                                     # where, which way it faces (None: work it out), colour, weights, faces (corners, slot, uvs)
def vert(p, c=(0, 0, 0, 1), wt=None, n=None): V.append(Vector(p)); N_.append(n); C_.append(c); WT.append(wt or {}); return len(V) - 1
def face(vs, slot, uv=None): F_.append((tuple(vs), IX[slot], uv or [(0, 0)] * len(vs)))
def tube(P, R, WS, c, slot, n=8, cap=True):
    """P points, R radii, WS weights at each, c a colour or a function of (i, k)"""
    N = None; rings = []
    for i, p in enumerate(P):
        d = (P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]).normalized(); N = (d.orthogonal() if N is None else N - d * N.dot(d)).normalized(); Q = d.cross(N)
        rings.append([vert(p + (N * math.cos(2 * pi * k / n) + Q * math.sin(2 * pi * k / n)) * (R[i] if not callable(R) else R(i, k)), c(i, k) if callable(c) else c, WS[i]) for k in range(n)])
    for a, b in zip(rings, rings[1:]):
        for k in range(n): face((a[k], a[(k + 1) % n], b[(k + 1) % n], b[k]), slot)
    if cap:
        for r_, flip in ((rings[0], True), (rings[-1], False)):
            m = vert(sum((V[i] for i in r_), Vector()) / n, C_[r_[0]], WT[r_[0]])
            for k in range(n): face((r_[(k + 1) % n], r_[k], m) if flip else (r_[k], r_[(k + 1) % n], m), slot)
    return rings
BONES = {}                                                                 # name -> (where, parent)
for k in KEEP: BONES[k] = (S[k], None)
PAR = {"spine_04": "spine_03", "spine_05": "spine_04", "neck_01": "spine_05", "neck_02": "neck_01", "head": "neck_02"}
for s in "lr":
    PAR.update({"clavicle_" + s: "spine_05", "upperarm_" + s: "clavicle_" + s, "lowerarm_" + s: "upperarm_" + s, "hand_" + s: "lowerarm_" + s})
    for f in ("thumb", "index", "middle", "ring", "pinky"): PAR.update({f + "_01_" + s: "hand_" + s, f + "_02_" + s: f + "_01_" + s, f + "_03_" + s: f + "_02_" + s})
UV = bm.loops.layers.uv.active; ids = {}
def take(bm, slot_of, L, colour, wt=None):
    ids = {}; UV = bm.loops.layers.uv.active
    for f in bm.faces:
        s = slot_of(f)
        if s is None: continue
        c = []
        for l in f.loops:
            v = l.vert
            if v not in ids:
                d = wt(v) if wt else {k: v[L[k]] for k in KEEP if v[L[k]] > .004}; t = sum(d.values()) or 1; ids[v] = vert(v.co, colour(v), {k: q / t for k, q in d.items()} or {"spine_03": 1})
            c.append(ids[v])
        face(c, s, [tuple(l[UV].uv) for l in f.loops])
    return ids
rim_ = {v: 0. for v in loop}; kd = KDTree(len(loop)); [kd.insert(v.co, i) for i, v in enumerate(loop)]; kd.balance()
ids = take(bm, lambda f: SLOTS[f.material_index], L, lambda v: cloth.get(v, (0, 0, 0, 1)))
rimv = [ids[v] for v in loop]; bm.free()

# ---- what's inside: the wall of the belly, and then nothing: a hollow up under the ribs
n = len(rimv); P = [V[i] for i in rimv]; c0 = sum(P, Vector()) / n; rad = [p - c0 for p in P]; NM = 120; K = [round(j * n / NM) % n for j in range(NM)]; r = random.Random(5); low = {"spine_03": .75, "spine_04": .25}
LAY = [(.985, -.0018, .04, .2), (.955, -.0002, .10, .2), (.930, .0016, .15, .1), (.895, .0045, .17, .1), (.870, .0010, .55, .5), (.835, -.0050, .75, .5), (.790, -.0075, .55, .6), (.745, -.0030, .85, .7), (.725, .0080, .45, .8), (.735, .030, .40, .9), (.755, .060, .35, 1), (.70, .092, .33, 1), (.52, .114, .32, 1), (.28, .122, .30, 1), (.08, .124, .30, 1)]
rings = []
for f, up, dep, bl in LAY:
    ring = []
    for i in K:
        u = rad[i]; flat = smooth(.90, .72, f); z = u.z * (1 - .75 * flat); p = c0 + Vector((u.x * f, u.y * f, z + up)); a = math.atan2(u.x, -u.y); wob = .0032 * nz(p * 120) + .0055 * nz(p * 45) if f < .93 else 0
        p += Vector((u.x, u.y, 0)).normalized() * wob + Vector((0, 0, wob * .8 * (f > .74))); ring.append(vert(p, (clamp(bl + .3 * nz(p * 60)), 0, dep, 1), low))
    if not rings:
        q = lambda i: int(round((i % n) * NM / n)) % NM
        for i in range(n):
            a, b = q(i), q(i + 1); face((rimv[i], rimv[(i + 1) % n], ring[a]), "flesh")
            if a != b: face((rimv[(i + 1) % n], ring[b], ring[a]), "flesh")
    else:
        for i in range(NM): face((rings[-1][i], rings[-1][(i + 1) % NM], ring[(i + 1) % NM], ring[i]), "flesh")
    rings.append(ring)
m = vert(c0 + Vector((0, 0, .125)), (1, 0, .3, 1), low)
for i in range(NM): face((rings[-1][i], rings[-1][(i + 1) % NM], m), "flesh")
# rags of skin and muscle still hanging off the edge
for k in range(26):
    i0 = r.randrange(n); wide = max(4, int(n * r.uniform(.012, .045))); ln = r.uniform(.02, .085); idx = [(i0 + j) % n for j in range(wide + 1)]; prev = [rimv[i] for i in idx]; skew = r.uniform(-.5, .5); M = sum((P[i] for i in idx), Vector()) / len(idx); tang = (P[idx[-1]] - P[idx[0]]) * .5
    for q in range(1, 7):
        t = q / 6; row = []
        for j, i in enumerate(idx):
            u = -1 + 2 * j / wide; narrow = (1 - t) ** .8 * (1 + .35 * nz((q * 1.7, k * 3, 2))) if q < 6 else .04; out = Vector((rad[i].x, rad[i].y, 0)).normalized()
            p = P[i].lerp(M + tang * u * narrow + tang * skew * t, smooth(0, .5, t)) + Vector((0, 0, -ln * t * (1 - .2 * u * u))) + out * ln * (.05 + .22 * t * t) * (1 if k % 3 else -.8) + noise.noise_vector(P[i] * 90 + Vector((q, k, 0))) * .003
            row.append(vert(p, (.45 + .5 * t, 0, .03 if k % 3 else .5, 1), low))
        for j in range(wide): face((prev[j], prev[j + 1], row[j + 1], row[j]), "flesh")
        prev = row
for k in range(46):                                                       # sinew and vessels
    i = r.randrange(n); f = r.uniform(.70, .95); p = c0 + rad[i] * f; p.z = c0.z + rad[i].z * .5 + .004; ln = r.uniform(.015, .10); sd = Vector((r.uniform(-1, 1), r.uniform(-1, 1), 0)) * .35; big = r.random() < .25; rr = r.uniform(.0018, .0030) if big else r.uniform(.0005, .0013)
    tube([p + (Vector((0, 0, -1)) + sd * t) * ln * t + noise.noise_vector(Vector((k * 3.1, t * 2.4, 5))) * ln * .25 * t for t in [q / 9 for q in range(10)]], [rr * (1 - .6 * (q / 9)) for q in range(10)], [low] * 10, (.7, 0, r.choice((.17, .5, .8)), 1), "flesh", n=5)

# ---- the spine goes on without her
SP = Vector((0, c0.y + .040, 0)); PITCH = .0345; TOP = 1.150; NV = 7
def curve(z): return Vector((.004 * math.sin(z * 30), SP.y - .010 * smooth(1.15, .95, z), z))
def tailw(z):
    f = (WAIST + .005 - z) / PITCH; i = int(math.floor(f))
    return low if f < 0 else {"tail_%02d" % min(i + 1, NV): 1.}
for i in range(NV): BONES["tail_%02d" % (i + 1)] = (curve(WAIST + .005 - PITCH * i), None); PAR["tail_%02d" % (i + 1)] = "tail_%02d" % i if i else "spine_03"
def vertebra(z, seed, last):
    rv = random.Random(seed); o = curve(z); wv = tailw(z); X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)); big = 1.0 - .02 * seed; blood = lambda p: clamp(.35 + .9 * nz(p * 70, seed) + .25)
    col = lambda p: (blood(p), 1 if nz(p * 110, 3) > -.25 else .93, .3, 1)
    def blob(prof, axis, side, up, orig, m=18, end=True):
        rs = []
        for t, a, b, ox in prof: rs.append([vert(q, col(q), wv) for q in [orig + axis * t + side * (a * math.cos(2 * pi * k / m) + ox) + up * b * math.sin(2 * pi * k / m) + noise.noise_vector((orig + axis * t) * 90 + Vector((k, 0, 0))) * .0007 for k in range(m)]])
        for a, b in zip(rs, rs[1:]):
            for k in range(m): face((a[k], a[(k + 1) % m], b[(k + 1) % m], b[k]), "flesh")
        for q, flip in ((rs[0], 1), (rs[-1], 0)):
            c = vert(sum((V[i] for i in q), Vector()) / m, C_[q[0]], wv)
            for k in range(m): face((q[(k + 1) % m], q[k], c) if flip else (q[k], q[(k + 1) % m], c), "flesh")
    h = PITCH * .39; s = .0205 * big
    blob([(-h, s * .86, s * .66, 0), (-h * .86, s, s * .78, 0), (-h * .4, s * .84, s * .66, 0), (0, s * .78, s * .62, 0), (h * .4, s * .84, s * .66, 0), (h * .86, s, s * .78, 0), (h, s * .86, s * .66, 0)], Z, X, Y, o - Y * .006, 22)
    blob([(0, .0058, .0095, 0), (.012, .0046, .0085, 0), (.024, .0036, .0088, 0), (.031 if not last else .018, .0042, .0100, 0), (.034 if not last else .020, .0018, .0060, 0)], (Y - Z * .30).normalized(), X, Z, o + Y * .012, 12)                      # the spine of the spine
    for sg in (-1, 1): ln = rv.uniform(.026, .034) if rv.random() > .2 else .015; blob([(0, .0060, .0050, 0), (ln * .4, .0044, .0036, 0), (ln * .8, .0036, .0042, 0), (ln, .0012, .0018, 0)], (X * sg + Y * .28 - Z * rv.uniform(-.1, .25)).normalized(), Y, Z, o + X * sg * .012 + Y * .006, 10)
    for sg in (-1, 1): blob([(-.012, .0042, .0036, 0), (0, .0058, .0050, 0), (.012, .0040, .0036, 0)], Z, X, Y, o + X * sg * .0125 + Y * .012, 9)
zs = [TOP - PITCH * i for i in range(int((TOP - (WAIST - PITCH * (NV - .6))) / PITCH) + 1)]
for i, z in enumerate(zs):
    vertebra(z, i, i == len(zs) - 1)
    if i < len(zs) - 1:                                                   # discs, and the meat that's left along both sides
        zz = z - PITCH / 2; tube([curve(zz + d) - Vector((0, .006, 0)) for d in (.0055, .002, -.002, -.0055)], [.0165, .0185, .0185, .0165], [tailw(zz + PITCH * .3)] * 4, (.8, 0, .75, 1), "flesh", n=16)
for sg in (-1, 1):
    for q in range(3):
        a = [TOP - .02 - (TOP - WAIST + PITCH * r.uniform(3.0, 5.6)) * t / 22 for t in range(23)]; tube([curve(z) + Vector((sg * (.016 + .004 * q + .003 * nz((z * 60, q, 1))), .006 + .007 * (q - 1) + .003 * nz((z * 50, q, 4)), 0)) for z in a], [(.0066 - .0008 * q) * (1 - (t / 22) ** 2.4) * (1 + .35 * nz((t * .7, q, sg))) + .0006 for t in range(23)], [tailw(z) for z in a], lambda i, k: (.55 + .4 * nz((i * .4, k, 2)), 0, .5 + .4 * nz((i * 2, k * 1.3, 7)), 1), "flesh", n=8)
tube([curve(zs[-1] + .02 - .012 * t) - Vector((0, -.008, 0)) + noise.noise_vector(Vector((t * .5, 1, 1))) * .010 * t / 9 for t in range(12)], [.0042 * (1 - t / 13) for t in range(12)], [{"tail_%02d" % NV: 1}] * 12, (.35, 0, .12, 1), "flesh", n=7)          # the cord

# ---- and what fell out
def gut(name, count, ln, x, y, rr, seed):
    top = Vector((x, c0.y + y, WAIST + .075)); step = ln / count; pts = []
    for i in range(count): b = Vector((x, c0.y + y, WAIST + .010 - step * i)); BONES["%s_%02d" % (name, i + 1)] = (b, None); PAR["%s_%02d" % (name, i + 1)] = "%s_%02d" % (name, i) if i else "spine_03"
    M = 150; W_, P_, R_ = [], [], []
    for i in range(M + 1):
        t = i / M; z = top.z - (top.z - WAIST - .010 + ln) * t; f = (WAIST + .010 - z) / step - .5; j = int(math.floor(f)); u = smooth(0, 1, f - j); W_.append(low if f < -.5 else mixw(name, count, j, u)); side = .026 * nz((t * 5.2, seed, 1)) + .013 * nz((t * 13, seed, 2))
        P_.append(Vector((x + side, c0.y + y + .026 * nz((t * 5.5, seed, 7)) + .010 * nz((t * 14, seed, 8)), z))); hz = abs(math.sin(i * .36 + 1.2 * nz((i * .05, seed, 1)))); R_.append(rr * (.80 + .26 * hz ** .5) * (1 + .10 * nz((i * .07, seed, 5))) * (1 if t < .965 else max(1 - (t - .965) / .035, .15)))
    tube(P_, lambda i, k: R_[i] * (1 + .05 * nz((i * .5, k * .9, seed))), W_, lambda i, k: (clamp(.18 + .75 * nz((i * .09, k * .6, seed)) + .5 * smooth(.86, 1, i / M)), 0, clamp(.5 + .5 * nz((i * .3, k * .8, seed + 3))), 1), "gut", n=14)
def mixw(name, count, j, u):
    a, b = max(j, 0), min(j + 1, count - 1); d = collections.defaultdict(float); d["%s_%02d" % (name, min(a, count - 1) + 1)] += 1 - u; d["%s_%02d" % (name, b + 1)] += u; return dict(d)
gut("gutA", 8, .62, .034, -.030, .0145, 1); gut("gutB", 6, .36, -.040, -.022, .0135, 4)
for k in range(7):                                                        # loops that haven't come all the way
    a0 = r.uniform(0, 2 * pi); R1 = r.uniform(.020, .034); o = c0 + Vector((r.uniform(-.050, .050), r.uniform(-.045, .006), r.uniform(.010, .045))); ax = Vector((r.uniform(-1, 1), r.uniform(-1, 1), r.uniform(-.4, .4))).normalized(); X = ax.orthogonal().normalized(); Y = ax.cross(X)
    pts = [o + (X * math.cos(a0 + t) + Y * math.sin(a0 + t)) * R1 + ax * .004 * t for t in [q * 2 * pi * 1.15 / 40 for q in range(41)]]; tube(pts, [.0125 * (.82 + .24 * abs(math.sin(q * .55))) for q in range(41)], [low] * 41, lambda i, q: (clamp(.45 + .6 * nz((i * .2, q, k))), 0, clamp(.5 + .5 * nz((i * .4, q, k + 9))), 1), "gut", n=12)

# ================================================================ the head
bm, w, hat, names, D = load(HEAD); HL = weights_layer(bm, w); D = bm.verts.layers.deform.active; del w
grp = lambda *keys: {i for i, q in enumerate(names) if any(k in q for k in keys)}
lowT, lipL, lipU = grp("TeethLower", "_Tongue"), grp("LipLower", "InteriorLower", "Chin", "C_Jaw"), grp("LipUpper", "InteriorUpper", "Philtrum", "Nose"); share = lambda v, G: sum(q for k, q in v[D].items() if k in G)
mats = [m.name for m in next(o for o in bpy.data.objects if o.type == "MESH").data.materials]; cnt = collections.Counter(f.material_index for f in bm.faces); SKIN = max(cnt, key=cnt.get); kind = {i: ("teeth" if q.startswith("teeth") else "saliva" if q.startswith("saliva") else None) for i, q in enumerate(mats)}; kind[SKIN] = "skin_head"
bmesh.ops.delete(bm, geom=[f for f in bm.faces if kind.get(f.material_index) is None], context="FACES"); bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
def st0(p): return p.z - 1.5348
def jaw(v):
    p = v.co
    if v.link_faces and kind[v.link_faces[0].material_index] != "skin_head": return min(share(v, lowT), 1.)
    x = abs(p.x); soft = .002 + .022 * smooth(.020, .055, x); k = smooth(soft, -soft, st0(p) - .012 * smooth(.02, .06, x))
    if x < .032 and abs(st0(p)) < .018:
        lo, up = share(v, lipL), share(v, lipU)
        if lo + up > .25: k = smooth(.30, .70, lo / (lo + up))
    return k * (1 - smooth(-.030, .020, p.y)) * smooth(1.440, 1.490, p.z - .55 * (p.y + .075))
JW = {v: jaw(v) for v in bm.verts}
# ---- the eyes have closed over: the lids have grown into one sheet, puckered where they met
skinf = [f for f in bm.faces if kind[f.material_index] == "skin_head"]
for sd in (-1, 1):
    c = Vector((sd * .0325, -.105, 1.6085)); inside = lambda p: ((p.x - c.x) / .0215) ** 2 + ((p.z - c.z) / .0125) ** 2 < 1 and p.y < -.055
    # behind the lids the skin goes on, all the way round the back of the ball: a bag. All of it belongs to the sheet
    ball = Vector((sd * .032, -.095, 1.6095)); ok = {v for v in bm.verts if v.link_faces and kind[v.link_faces[0].material_index] == "skin_head" and (inside(v.co) or ((v.co - ball).length < .019 and v.co.y > -.094))}
    st = [min(ok, key=lambda v: (v.co - c).length)]; reach = set(st)
    while st:
        a = st.pop()
        for e in a.link_edges:
            b = e.other_vert(a)
            if b in ok and b not in reach: reach.add(b); st.append(b)
    Z = list(reach); nbz = {v: [e.other_vert(v) for e in v.link_edges] for v in Z}; pos = {v: v.co.copy() for v in Z}; fix = {o: o.co.copy() for v in Z for o in nbz[v] if o not in reach}
    for v in Z: pos[v] = Vector((c.x + (pos[v].x - c.x) * .6, -.098, c.z + (pos[v].z - c.z) * .6))
    for _ in range(900):
        for v in Z:
            s_ = Vector()
            for o in nbz[v]: s_ += pos[o] if o in pos else fix[o]
            pos[v] = pos[v].lerp(s_ / len(nbz[v]), 1.) 
    for v in Z:
        p = pos[v]; u = Vector(((p.x - c.x) / .0225, (p.z - c.z) / .0135, 0)); rr = min(u.length, 1.); k = (1 - rr * rr) ** 2; p.y += .0105 * (1 - rr ** 3) - .0048 * math.exp(-(rr / .60) ** 2)                                       # sunk in, with the ball still under it
        th = math.atan2(u.y, u.x); seam = math.exp(-((p.z - c.z + .0010 - .0012 * math.sin((p.x - c.x) * 260)) / .0011) ** 2) * smooth(1., .55, rr); p.y += .0016 * seam + .0009 * k * noise.noise(Vector((th * 3.4, rr * 2, sd))) + .0007 * smooth(.9, .4, rr) * math.sin((p.x - c.x) * 2100 + 3 * noise.noise(p * 300)) * math.exp(-((p.z - c.z) / .0045) ** 2); v.co = p
        v.normal_update()
    print("eye", len(fix), "ring,", len(Z), "let go")
# ---- the rest of the face is what's left of one
def gaunt(p):
    x, y, z = p; s = 1 if x >= 0 else -1; ax = abs(x); f = smooth(.02, -.03, y); d = Vector()
    d += Vector((-s * .0105, .0060, 0)) * g((ax, y, z), (.052, -.070, 1.545), (.022, .035, .024)) + Vector((-s * .0070, .003, 0)) * g((ax, y, z), (.066, -.045, 1.628), (.018, .035, .022))      # cheeks, temples
    d += Vector((s * .0030, -.0035, .0010)) * g((ax, y, z), (.053, -.083, 1.585), (.018, .02, .009)) + Vector((-s * .0085 * smooth(.02, .05, ax), 0, 0)) * smooth(1.545, 1.495, z) * f * smooth(1.44, 1.48, z)                                                  # cheekbones, and a narrower jaw
    d += Vector((0, .0050, 0)) * g((ax, y, z), (.0325, -.100, 1.606), (.020, .03, .013)); return d
bm.normal_update(); W_ = {}
for v in bm.verts:
    p = v.co
    if kind[v.link_faces[0].material_index] == "skin_head": q = warp(v, HL)[0] + gaunt(p)
    else: q = starve(p) + Vector((0, .001, 0))
    v.co = q
HINGE = Vector((0, -.012, 1.578)); BONES["jaw"] = (HINGE, None); PAR["jaw"] = "head"
def hw(v):
    d = {k: v[HL[k]] for k in KEEP if v[HL[k]] > .004}; t = sum(d.values()) or 1; j = JW.get(v, 0.); d = {k: q / t * (1 - j) for k, q in d.items()}
    if j > .004: d["jaw"] = j
    return d
bm.normal_update(); head_tree = BVHTree.FromPolygons([v.co.copy() for v in bm.verts], [[v.index for v in f.verts] for f in bm.faces]) if not bm.verts.index_update() else None
headids = take(bm, lambda f: kind[f.material_index], HL, lambda v: (0, 0, 0, 1), hw)

# ---- hair: long, wet, in ropes
def ramp(x, *P):
    for (a, p), (b, q) in zip(P, P[1:]):
        if x <= b: return p + (q - p) * smooth(a, b, x)
    return P[-1][1]
def scalp(p): a = math.degrees(math.atan2(abs(p.x), -p.y)); return p.z > ramp(a, (0, 1.672), (22, 1.671), (38, 1.666), (55, 1.648), (72, 1.636), (84, 1.610), (100, 1.602), (125, 1.580), (180, 1.542)) + .004 * nz(p * 90)
rnd = random.Random(8); SC = [f for f in bm.faces if kind[f.material_index] == "skin_head" and scalp(f.calc_center_median())]; area = [f.calc_area() for f in SC]; O = Vector((0, -.004, 1.622)); E3 = Vector((.0790, .1010, .1010))
def push(p, out=1.):
    q = p - O; k = Vector((q.x / E3.x, q.y / E3.y, q.z / E3.z)) / out
    if k.length < 1: p = O + q / max(k.length, 1e-4)
    nose = Vector((0, -.128, 1.575)); d = p - nose
    if d.length < .021: p = nose + d.normalized() * .021
    return p
LEN = .56; SEG = 14
def comb(p, n, over, ln):
    """one hair: over the skull, and once it's past the widest part of it, straight down"""
    P = [p - n * .001]; flat = Vector(((p.x + .022 * (1 if p.x > 0 else -1)) * (1.4 if not over else .75), (p.y - .02) * (1. if not over else 1.5), 0)); d = (n * .35 + flat.normalized() * .8).normalized()
    for i in range(SEG):
        d = (d * (1. if P[-1].z > O.z - .01 else .35) + Vector((0, 0, -.95))).normalized(); q = P[-1] + d * ln / SEG
        if q.z < 1.52 and i > 3: q = q.lerp(Vector((q.x * .86, q.y * (.90 if q.y > 0 else 1.), q.z)), .30)          # wet: it hangs in to the neck
        q = push(q, 1.02 + .02 * (i > 1)); d = (q - P[-1]).normalized(); P.append(q)
    return P
def root():
    f = rnd.choices(SC, area)[0]; a, b = sorted((rnd.random(), rnd.random())); return sum((v.co * q for v, q in zip(f.verts, (a, b - a, 1 - b))), Vector()), f.normal.copy()
angles = [(-168 + 24 * i) for i in range(15)]; NL = 14; guides = []
for k in range(NL):
    a = math.radians(-180 + (k + .5) * 360 / NL); d = Vector((math.sin(a), -math.cos(a), .62)).normalized(); h, nn, _, _ = head_tree.ray_cast(O + d * .4, -d); over = abs(a) < 1.0; G = comb(h, nn, over, LEN * (.84 + .3 * rnd.random())); guides.append(G)
    leave = next((i for i, q in enumerate(G) if q.z < 1.612), 3); leave = max(leave, 1); first = G[leave]
    def on(s, G=G, leave=leave): f = leave + s * (SEG - leave); i = min(int(f), SEG - 1); return G[i].lerp(G[i + 1], f - i)
    for b in range(6): BONES["hair_%02d_%02d" % (k, b + 1)] = (on(b / 6), None); PAR["hair_%02d_%02d" % (k, b + 1)] = "hair_%02d_%02d" % (k, b) if b else "head"
    guides[-1] = (G, leave, Vector((math.sin(a), -math.cos(a), 0)))
HN = 0
for _ in range(3000):
    p, n = root()
    if p.z < 1.665 and rnd.random() < .42: continue                             # thickest from the crown
    if nz(p * 26, 4) > .40: continue                                        # it's come out in patches
    a = Vector((p.x, p.y - .02, 0)).normalized(); over = a.y < -.45 and rnd.random() < .50; k = max(range(NL), key=lambda i: guides[i][2].dot(a) + .12 * rnd.random()); G, leave, _ = guides[k]; ln = LEN * rnd.uniform(.55, 1.12); S_ = comb(p, n, over, ln); of = Vector((rnd.gauss(0, .0052), rnd.gauss(0, .0052), rnd.uniform(-.01, .01))); clump = rnd.uniform(.45, .97)
    P = []; W_ = []; lv = next((i for i, q in enumerate(S_) if q.z < 1.612), 3)
    for i, q in enumerate(S_):
        t = i / SEG; c = smooth(lv - 1, lv + 5, i) * clump; tgt = G[min(i, SEG)] + of * (1 - .5 * t); q = push(q.lerp(tgt, c), 1.03) + noise.noise_vector(q * 22 + Vector((k, 0, 0))) * .006 * smooth(lv, SEG, i); P.append(q)
        f = clamp((i - lv) / max(SEG - leave, 1)) * 6; j = min(int(f), 5); u = f - j; hang = smooth(lv - 1, lv + 1.2, i); d = collections.defaultdict(float); d["head"] += 1 - hang; d["hair_%02d_%02d" % (k, j + 1)] += hang * (1 - u * .5 if j < 5 else 1); 
        if j < 5: d["hair_%02d_%02d" % (k, j + 2)] += hang * u * .5
        W_.append(dict(d))
    if any(-.034 < q.x < .010 and q.y < -.075 and 1.47 < q.z < 1.622 for q in P) and rnd.random() < .86: continue        # it's parted, just enough
    rr = rnd.uniform(.0006, .0011) * (1.7 if rnd.random() < .14 else 1); shade = rnd.random(); tube(P, [rr * (1 - .75 * (i / SEG) ** 2) for i in range(SEG + 1)], W_, (shade, 0, 0, 1), "hair", n=3, cap=False); HN += 1
print("hairs", HN); bm.free()

# ================================================================ one mesh, one skeleton, in centimetres
bpy.ops.wm.read_factory_settings(use_empty=True); sc = bpy.context.scene; sc.unit_settings.system = "METRIC"; sc.unit_settings.scale_length = .01
me = bpy.data.meshes.new("Teke"); me.from_pydata([p * 100 for p in V], [], [f[0] for f in F_])
for s in SLOTS: me.materials.append(bpy.data.materials.new(s))
me.polygons.foreach_set("material_index", [f[1] for f in F_]); me.polygons.foreach_set("use_smooth", [True] * len(F_)); uv = me.uv_layers.new(name="DiffuseUV"); uv.data.foreach_set("uv", [c for f in F_ for q in f[2] for c in q]); col = me.color_attributes.new("Col", "FLOAT_COLOR", "POINT"); col.data.foreach_set("color", [c for q in C_ for c in q]); me.color_attributes.active_color = col; me.update()
# where the head sits on the neck they're lit as one
nrm = [v.vector.copy() for v in me.vertex_normals]; ec = collections.Counter(tuple(sorted((a, b))) for f in F_ if f[1] in (0, 1) for a, b in zip(f[0], f[0][1:] + f[0][:1])); hd = set(headids.values()); rimh = {i for e, c in ec.items() if c == 1 for i in e if i in hd}; rimb = {i for e, c in ec.items() if c == 1 for i in e if i not in hd and V[i].z > 1.30 and abs(V[i].x) < .2}
kb = KDTree(len(rimb)); [kb.insert(V[i], i) for i in rimb]; kb.balance(); far = [kb.find(V[i])[2] for i in rimh]; print("neck", len(rimh), len(rimb), "gap mm max %.2f mean %.2f" % (max(far) * 1000, 1000 * sum(far) / len(far)))
near = {i: kb.find(V[i])[1] for i in rimh}
for i, j in near.items(): m = (nrm[i] + nrm[j]).normalized(); nrm[i] = m; nrm[j] = m
me.normals_split_custom_set_from_vertices(nrm)
ob = bpy.data.objects.new("SKM_AH_Teke", me); sc.collection.objects.link(ob); ad = bpy.data.armatures.new("root"); ar = bpy.data.objects.new("root", ad); sc.collection.objects.link(ar); bpy.context.view_layer.objects.active = ar; bpy.ops.object.mode_set(mode="EDIT"); order = []
def add(k):
    if k in order: return
    if PAR.get(k): add(PAR[k])
    order.append(k)
for k in BONES: add(k)
for k in order: b = ad.edit_bones.new(k); b.head = BONES[k][0] * 100; b.tail = b.head + Vector((0, 0, 2.)); b.parent = ad.edit_bones.get(PAR[k]) if PAR.get(k) else None
bpy.ops.object.mode_set(mode="OBJECT"); G = {k: ob.vertex_groups.new(name=k) for k in order}
for i, d in enumerate(WT):
    d = sorted(d.items(), key=lambda q: -q[1])[:8]; t = sum(q for _, q in d) or 1
    for k, q in d: G[k].add([i], q / t, "REPLACE")
ob.parent = ar; md = ob.modifiers.new("Armature", "ARMATURE"); md.object = ar
c = collections.Counter(SLOTS[f[1]] for f in F_); print("verts", len(V), "faces", len(F_), dict(c), "bones", len(order))
bpy.ops.object.select_all(action="SELECT")
if OUT != "-": bpy.ops.export_scene.fbx(filepath=OUT, use_selection=True, object_types={"ARMATURE", "MESH"}, add_leaf_bones=False, bake_anim=False, mesh_smooth_type="FACE", colors_type="LINEAR", axis_forward="-Z", axis_up="Y", use_armature_deform_only=False, apply_unit_scale=True)
bpy.ops.wm.save_as_mainfile(filepath="/tmp/teke.blend")
