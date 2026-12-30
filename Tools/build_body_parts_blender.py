"""build_body_parts_blender.py - one body that can come apart. Blender (bpy) 4.x/5.x:
    python Tools/build_body_parts_blender.py <body.fbx exported from Unreal> <out.fbx>
The player, the husk and the rogue operator are all the same MetaHuman body with different skin, so one mesh does for everybody. It is a
MetaHuman and stays out of the repo: export it with Tools/body_parts_ue59.py (export), run this, import with (import).

The skin is torn through along a ragged line in eight places (each upper arm, forearm, thigh and shin) without moving anything: whole, you
can't see it. Every piece is its own material slot, so the game can show and hide it, and so is what's inside each tear, twice: stump_* on
the body and end_* on the piece that comes off. Inside: the edge of the skin, fat, bundles of muscle, snapped bone with marrow in it, and
the bits that didn't let go. Vertex colour R = blood, G = bone (1) or marrow (.5), B = how deep (0 skin, .15 fat, .3 - 1 muscle)."""
import bpy, bmesh, sys, math, random, collections
from mathutils import Vector, noise
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree
SRC, OUT = sys.argv[1], sys.argv[2]; pi = math.pi
NM = 84             # how finely the inside of a tear is modelled, round
smooth = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(min(max((x - a) / (b - a), 0), 1))
bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.fbx(filepath=SRC)
ob = next(o for o in bpy.data.objects if o.type == "MESH"); arm = next(o for o in bpy.data.objects if o.type == "ARMATURE"); me = ob.data
[me.color_attributes.remove(a) for a in list(me.color_attributes)]
W = ob.matrix_world.copy(); Wi = W.inverted(); A_ = arm.matrix_world; B = {b.name: A_ @ b.head_local for b in arm.data.bones}
gn = {g.index: g.name for g in ob.vertex_groups}

# ---- the build. He's a soldier, and the body underneath is nobody in particular: flat broad chest, back like a door, no hips.
# (The arms stay as they are: the first person arms put their own muscle on, UAHArmsSkinComponent::SetGirth.)
def build():
    P = [W @ v.co for v in me.vertices]; n = len(P); nb = [set() for _ in range(n)]; cnt = collections.Counter()
    for p in me.polygons:
        for a, b in p.edge_keys: nb[a].add(b); nb[b].add(a); cnt[(a, b)] += 1
    rim = [P[i] for i in {i for e, c in cnt.items() if c == 1 for i in e}]; rt = KDTree(len(rim)); [rt.insert(p, i) for i, p in enumerate(rim)]; rt.balance()       # where the head's neck joins on: nothing moves there
    free = [smooth(.004, .055, rt.find(p)[2]) for p in P]; g = lambda p, c, r: math.exp(-sum(((a - b) / q) ** 2 for a, b, q in zip(p, c, r)))
    armw = [sum(w.weight for w in v.groups if gn[w.group].startswith(ARM)) for v in me.vertices]
    # iron out what's there...
    m = [free[i] * (1 - smooth(.05, .5, armw[i])) * max(smooth(1.08, 1.15, p.z) * smooth(1.40, 1.33, p.z) * smooth(.01, -.045, p.y) * smooth(.185, .15, abs(p.x)), .8 * smooth(.80, .86, p.z) * smooth(1.02, .95, p.z)) for i, p in enumerate(P)]
    for _ in range(110):
        Q = P[:]
        for i in range(n):
            if m[i] > .01 and len(nb[i]) > 2: Q[i] = P[i].lerp(sum((P[k] for k in nb[i]), Vector()) / len(nb[i]), .55 * m[i])
        P = Q
    nrm = [(W.to_3x3() @ q.vector).normalized() for q in me.vertex_normals]
    for i, p in enumerate(P):
        k = free[i] * (1 - smooth(.10, .75, armw[i])); x, z = abs(p.x), p.z; s = 1 if p.x >= 0 else -1; o = Vector((p.x, p.y - .0, 0)).normalized(); d = Vector((0, 0, 0)); front = smooth(.02, -.05, p.y); back = 1 - smooth(-.03, .03, p.y)
        low = 1.205 + 1.1 * max(x - .085, 0) ** 1.5 * .9 + .35 * max(.05 - x, 0) ** 1.2                                                             # the lower edge of the chest
        pec = smooth(.004, .034, x) * smooth(.180, .130, x) * smooth(low - .012, low + .016, z) * smooth(1.385, 1.300, z) * front
        d += Vector((s * .10, -1, .12)) * pec * (.0225 + .007 * g((x, 0, z), (.095, 0, 1.245), (.05, 1, .035)))
        d += o * .017 * g((x, p.y, z), (.165, .035, 1.215), (.06, .09, .085))                                                                          # lats
        d += Vector((s * .35, .25, 1)) * .013 * g((x, p.y, z), (.095, .035, 1.405), (.055, .06, .05))                                                  # traps
        d += Vector((0, 1, 0)) * .009 * back * g((x, 0, z), (.075, 0, 1.30), (.055, 1, .09)) - Vector((0, 1, 0)) * .006 * back * g((x, 0, z), (0, 0, 1.22), (.016, 1, .16))    # shoulder blades, spine
        d -= Vector((s, 0, 0)) * (.027 * g((x, 0, z), (.185, 0, .835), (.055, 1, .135)) + .004 * g((x, 0, z), (.135, 0, 1.04), (.05, 1, .05)))                                   # hips
        d -= Vector((0, 1, 0)) * back * .012 * g((x, 0, z), (.075, 0, .87), (.08, 1, .07))
        belly = front * smooth(.105, .070, x) * smooth(1.165, 1.13, z) * smooth(.935, .975, z)
        ab = (1 - math.exp(-(x / .009) ** 2)) * (1 - .8 * sum(math.exp(-((z - q) / .0085) ** 2) for q in (1.125, 1.075, 1.025))) * smooth(.080, .062, x)
        d += Vector((0, -1, 0)) * belly * (.0062 * ab + .002)
        d += (p - Vector((s * .105, -.015, z))).normalized() * .0085 * g((x, p.y, z), (.115, -.06, .64), (.09, .08, .15))                              # quads
        delt = Vector((s * .9, .06 * (p.y - .02) / .05, .45)) * .017 * free[i] * g((x, p.y, z), (.215, .015, 1.340), (.050, .085, .062))                                     # shoulders
        me.vertices[i].co = Wi @ (p + d * k + delt)
    me.update()
ARM = ("upperarm", "lowerarm", "hand", "wrist", "thumb", "index_", "middle_", "ring_", "pinky"); LEG = ("thigh", "calf", "foot", "ball", "ankle", "toe", "bigtoe", "indextoe", "middletoe", "ringtoe", "littletoe")
R_ = W.to_3x3(); before = [(R_ @ n.vector).normalized() for n in me.vertex_normals]; was = [v.co.copy() for v in me.vertices]; build()
after = [(R_ @ n.vector).normalized() for n in me.vertex_normals]; fix = [b if (a.co - q).length < 1e-6 * 100 else c for a, q, b, c in zip(me.vertices, was, before, after)]
P0 = [W @ v.co for v in me.vertices]; N0 = fix; N0_ = [(W.to_3x3() @ n.vector).normalized() for n in me.vertex_normals]; F0 = [tuple(p.vertices) for p in me.polygons]; T0 = BVHTree.FromPolygons(P0, F0)
def normal_at(p):
    h, _, i, _ = T0.find_nearest(p); f = F0[i]; best = min(f, key=lambda k: (P0[k] - p).length)
    if (P0[best] - p).length < 2e-5: return N0[best]
    w = [1e-9] * len(f)                                                   # where in the triangle it is
    a, b, c = (P0[k] for k in f[:3]); n = (b - a).cross(c - a); d = n.length_squared
    if d > 1e-20: w = [max((c - b).cross(h - b).dot(n) / d, 0), max((a - c).cross(h - c).dot(n) / d, 0), max((b - a).cross(h - a).dot(n) / d, 0)] + [0] * (len(f) - 3)
    return sum((N0[k] * q for k, q in zip(f, w)), Vector()).normalized()

# name, from bone, to bone, how far along, how ragged (m), bones inside: (sideways, forwards, radius)
KIND = (("uarm", "upperarm", "lowerarm", .40, .011, ((.0, .0, .0115),)), ("farm", "lowerarm", "hand", .30, .009, ((-.011, .0, .0068), (.011, .002, .0076))),
        ("thigh", "thigh", "calf", .46, .017, ((.0, .0, .0155),)), ("shin", "calf", "foot", .24, .012, ((-.004, -.013, .0135), (.021, .012, .0065))))
CUTS = []
for side in ("l", "r"):
    for nm, a, b, t, rag, bones in KIND: a, b = B[a + "_" + side], B[b + "_" + side]; CUTS.append(dict(name=nm + "_" + side, c=a.lerp(b, t), d=(b - a).normalized(), rag=rag, bones=bones, side=side, kind=nm, seed=len(CUTS)))
def frame(d):
    x = Vector((1, 0, 0)) if abs(d.x) < .7 else Vector((0, 0, 1)); y = d.cross(x).normalized(); return y.cross(d).normalized(), y
for C in CUTS: C["x"], C["y"] = frame(C["d"])
def off(C, p):
    """how far beyond the tear a point of the skin is"""
    q = p - C["c"]; u = Vector((q.dot(C["x"]), q.dot(C["y"]), 0)); a = u.normalized() if u.length > 1e-6 else Vector((1, 0, 0)); s = C["seed"] * 5.7
    n = noise.noise(Vector((a.x * 1.3, a.y * 1.3, s))) * 1.1 + noise.noise(Vector((a.x * 3.4, a.y * 3.4, s + 3))) * .8 + noise.noise(Vector((a.x * 9, a.y * 9, s + 7))) * .38 + noise.noise(Vector((a.x * 24, a.y * 24, s + 9))) * .16
    return q.dot(C["d"]) + C["rag"] * n

bm = bmesh.new(); bm.from_mesh(me); bm.transform(W); DL = bm.verts.layers.deform.active; col = bm.verts.layers.float_color.new("Col"); KIN = bm.verts.layers.int.new("kin"); DL = bm.verts.layers.deform.active      # 1 the body itself, 2 cloth, 0 what's inside
for v in bm.verts: v[col] = (0, 0, 0, 1)
def own(C, v):
    keys = ARM if C["kind"] in ("uarm", "farm") else LEG; return sum(w for g, w in v[DL].items() if gn[g].endswith("_" + C["side"]) and gn[g].startswith(keys)) > .5
bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
for C in CUTS:
    near = lambda f, w: all((v.co - C["c"]).length < .17 for v in f.verts) and all(own(C, v) for v in f.verts) and any(abs(off(C, v.co)) < w for v in f.verts)
    for w in (.020, .009):
        E = {e for f in bm.faces if near(f, w) for e in f.edges if e.calc_length() > .0062}
        bmesh.ops.subdivide_edges(bm, edges=list(E), cuts=1, use_grid_fill=True, smooth=0.); bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
    F = [f for f in bm.faces if near(f, .03)]; T = {v: off(C, v.co) for f in F for v in f.verts}
    for v in T:                                                           # nothing is ever exactly on the line: every triangle it crosses, it crosses once
        if abs(T[v]) < .0004: T[v] = .0004 if T[v] >= 0 else -.0004
    new = set()
    for e in {e for f in F for e in f.edges}:
        a, b = e.verts
        if a in T and b in T and T[a] * T[b] < 0: _, v = bmesh.utils.edge_split(e, a, T[a] / (T[a] - T[b])); new.add(v)
    for v in list(new):
        for f in list(v.link_faces):
            if f.is_valid:
                q = [w for w in f.verts if w in new]
                if len(q) == 2 and not bm.edges.get(q): bmesh.utils.face_split(f, q[0], q[1])
    cut = [e for e in {e for v in new for e in v.link_edges} if e.other_vert(e.verts[0]) in new and e.verts[0] in new and len(e.link_faces) == 2]
    def sideof(f): return sum(off(C, v.co) for v in f.verts if v not in new)
    cut = [e for e in cut if sideof(e.link_faces[0]) * sideof(e.link_faces[1]) < 0]; bmesh.ops.split_edges(bm, edges=cut); C["n"] = len(cut)
bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])

# ---- the pieces
bm.verts.index_update(); seen, comps = set(), []
for v in bm.verts:
    if v in seen: continue
    st, comp = [v], []; seen.add(v)
    while st:
        a = st.pop(); comp.append(a)
        for e in a.link_edges:
            b = e.other_vert(a)
            if b not in seen: seen.add(b); st.append(b)
    comps.append(comp)
comps.sort(key=len, reverse=True); print("pieces", [len(c) for c in comps])
SLOTS = ["skin_body"] + ["skin_" + C["name"] for C in CUTS] + ["stump_" + C["name"] for C in CUTS] + ["end_" + C["name"] for C in CUTS] + ["cloth_body"] + ["cloth_" + C["name"] for C in CUTS if C["kind"] in ("thigh", "shin")]; IX = {n: i for i, n in enumerate(SLOTS)}
piece = {}
for comp in comps:
    m = sum((v.co for v in comp), Vector()) / len(comp); s = "l" if m.x > 0 else "r"
    def beyond(kind): C = next(C for C in CUTS if C["name"] == kind + "_" + s); return C, (m - C["c"]).dot(C["d"])
    leg = m.z < .75 and abs(m.x) < .30; nm = "skin_body"
    for k in (("shin", "thigh") if leg else ("farm", "uarm")):
        C, d = beyond(k)
        if d > 0 and (leg or abs(m.x) > .24): nm = "skin_" + C["name"]; break
    print("  ", len(comp), [round(q, 2) for q in m], nm)
    for v in comp: piece[v] = IX[nm]
for f in bm.faces: f.material_index = piece[f.verts[0]]; f.smooth = True
for v in bm.verts: v[KIN] = 1
del piece

# ---- hospital trousers, a long time worn. They come apart where the legs do
key = lambda p: (round(p.x * 2e4), round(p.y * 2e4), round(p.z * 2e4)); cloth = set(); UVL = bm.loops.layers.uv.active
def trousers():
    def waist(p): return .992 + .010 * math.cos(math.atan2(p.x, -p.y)) + .004 * noise.noise(p * 30)
    def hem(p):
        s = 1 if p.x > 0 else -1; a = math.atan2(p.y, p.x - s * .15); q = Vector((math.cos(a) * 1.6, math.sin(a) * 1.6, s * 4.)); r = noise.noise(q) * .6 + noise.noise(q * 3.1) * .35 + noise.noise(q * 8) * .2
        return (.115 if s > 0 else .275) + (.030 if s > 0 else .075) * r        # one leg's been torn off below the knee
    ok = {SLOTS[i] for i in range(len(SLOTS)) if SLOTS[i].startswith(("skin_body", "skin_thigh", "skin_shin"))}
    armv = lambda v: sum(w for g, w in v[DL].items() if gn[g].startswith(ARM)) > .1
    F = [f for f in bm.faces if SLOTS[f.material_index] in ok and all(v.co.z < waist(v.co) and v.co.z > hem(v.co) and abs(v.co.x) < .30 and not armv(v) for v in f.verts)]
    D = bmesh.ops.duplicate(bm, geom=F + list({e for f in F for e in f.edges}) + list({v for f in F for v in f.verts}))["geom"]
    G = [g for g in D if isinstance(g, bmesh.types.BMFace)]; bmesh.ops.subdivide_edges(bm, edges=[g for g in D if isinstance(g, bmesh.types.BMEdge) and g.calc_length() > .009], cuts=1, use_grid_fill=True); st = list(G); seen_ = set(v for f in G if f.is_valid for v in f.verts); q = list(seen_)
    while q:
        v = q.pop()
        for e in v.link_edges:
            o = e.other_vert(v)
            if o not in seen_: seen_.add(o); q.append(o)
    cloth.update(seen_); fs = {f for v in cloth for f in v.link_faces}
    bmesh.ops.triangulate(bm, faces=[f for f in fs if len(f.verts) > 3]); fs = {f for v in cloth for f in v.link_faces}
    K = collections.defaultdict(list)
    for v in cloth: K[key(v.co)].append(v)
    KV = {v: k for k, L in K.items() for v in L}; nb = {k: {KV[e.other_vert(v)] for v in L for e in v.link_edges} - {k} for k, L in K.items()}
    base = {k: T0.find_nearest(L[0].co)[0] for k, L in K.items()}; nn = {k: normal_at(p) for k, p in base.items()}; P = {k: base[k] + nn[k] * .0105 for k in K}
    cnt = collections.Counter()
    for f in fs:
        ks = [KV[v] for v in f.verts]
        for a, b in zip(ks, ks[1:] + ks[:1]): cnt[tuple(sorted((a, b)))] += 1
    edge = {k for e, c in cnt.items() if c == 1 for k in e}
    for it in range(26):                                                  # cloth goes straight across what skin goes into
        P = {k: (p.lerp(sum((P[j] for j in nb[k]), Vector()) / len(nb[k]), .5) if k not in edge else p) for k, p in P.items()}
    fold = {}
    for k, p in P.items():
        b, n = base[k], nn[k]; s = 1 if p.x > 0 else -1; leg = smooth(.86, .74, b.z); ax = Vector((s * (.095 + .037 * smooth(.88, .10, b.z)), -.018 + .02 * smooth(.5, .1, b.z), b.z)); o = (b - ax); o.z = 0; o = o.normalized().lerp(n, 1 - leg).normalized()
        gap = max(.0065 - (p - b).dot(n), 0); p = p + n * gap; a = math.atan2(o.y, o.x); loose = .004 + .013 * leg * smooth(.62, .30, b.z) + .006 * leg * max(o.y, 0) * smooth(.75, .45, b.z)
        # folds: round behind the knee, out from the crotch, heaped at the ankle, hanging everywhere else
        knee = math.exp(-((b.z - .47) / .085) ** 2) * (.5 + .5 * max(o.y, 0)); ankle = smooth(.30, .13, b.z) if s > 0 else 0.; crotch = math.exp(-((b.z - .82) / .09) ** 2) * smooth(.0, -.06, b.y) * smooth(.16, .04, abs(b.x))
        ridge = lambda q: 1 - abs(noise.noise(q)) * 2.2
        h = .0062 * knee * ridge(Vector((a * 1.1, b.z * 34 + math.sin(a) * 1.5, s * 3))) + .0080 * ankle * ridge(Vector((a * .9, b.z * 46 + math.sin(a + 1) * 1.2, s * 5))) + .0055 * crotch * ridge(Vector((b.x * 30 + b.z * 22 * s, b.z * 9, s))) + .0040 * ridge(Vector((a * 2.6, b.z * 5.5, s * 7 + 1))) * leg + .0026 * ridge(Vector((a * 5, b.z * 14, 2 + s)))
        band = smooth(waist(b) - .038, waist(b) - .030, b.z); h = h * (1 - band) + band * (.0035 + .0016 * math.sin(math.atan2(b.y, b.x) * 74)) + .0025 * math.exp(-((b.z - waist(b) + .034) / .004) ** 2) * -1
        P[k] = p + o * (loose * (1 - band) + h); fold[k] = h
    for k, L in K.items():
        for v in L:
            v.co = P[k]; v[KIN] = 2; b = base[k]; dirt = smooth(.42, .10, b.z) + .8 * math.exp(-((b.z - .47) / .06) ** 2) * smooth(0, -.05, b.y); v[col] = (smooth(.60, .72, .5 + .5 * noise.noise(b * 7 + Vector((3, 1, 0)))) * smooth(.60, .95, b.z), min(dirt, 1), min(max(.5 + fold[k] / .012, 0), 1), 1)
    for f in fs:
        m = f.calc_center_median(); s = 1 if m.x > 0 else -1; f.material_index = IX["cloth_" + SLOTS[f.material_index][5:]]; f.smooth = True; A = []
        for l in f.loops: p = l.vert.co; A.append(math.atan2(p.y + .015, p.x - (s * .115 if m.z < .84 else 0)))
        if max(A) - min(A) > pi: A = [a + 2 * pi if a < 0 else a for a in A]
        for l, a in zip(f.loops, A): l[UVL].uv = (a * (.095 if m.z < .84 else .17) / .10, l.vert.co.z / .10)
    # the edge of the cloth has a thickness
    rim = [e for e in {e for f in fs for e in f.edges} if len(e.link_faces) == 1 and all(KV.get(v) in edge for v in e.verts)]
    R = bmesh.ops.extrude_edge_only(bm, edges=rim)["geom"]
    for g in R:
        if isinstance(g, bmesh.types.BMVert): b, _, _, _ = T0.find_nearest(g.co); g.co = g.co.lerp(b, .45) + Vector((0, 0, -.006 if g.co.z > .9 else .004)); g[KIN] = 2
        elif isinstance(g, bmesh.types.BMFace): g.smooth = True
    print("trousers", len(cloth), "verts")
trousers()

# ---- what's inside
made = {}                                                                 # vertex -> (its weights)
def mix(L):
    D = collections.defaultdict(float)
    for w, src in L:
        for g, q in src.items(): D[g] += q * w
    D = dict(sorted(D.items(), key=lambda q: -q[1])[:8]); s = sum(D.values()) or 1; return {g: q / s for g, q in D.items()}
def vert(p, c, w): v = bm.verts.new(p); v[KIN] = 0; v[col] = c; made[v] = w; return v
def face(vs, slot):
    try: f = bm.faces.new(vs); f.material_index = slot; f.smooth = True
    except ValueError: pass
def tube(P, R, w, c, slot, n=6, closed_end=True):
    N = None; rings = []
    for i, p in enumerate(P):
        d = (P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]).normalized(); N = (d.orthogonal() if N is None else N - d * N.dot(d)).normalized(); Q = d.cross(N); rings.append([vert(p + (N * math.cos(2 * pi * k / n) + Q * math.sin(2 * pi * k / n)) * R[i], c, w) for k in range(n)])
    for a, b in zip(rings, rings[1:]):
        for k in range(n): face((a[k], a[(k + 1) % n], b[(k + 1) % n], b[k]), slot)
    if closed_end: face(rings[-1], slot)
for C in CUTS:
    d, X, Y, r = C["d"], C["x"], C["y"], random.Random(C["seed"] * 7 + 1)
    edge = [e for e in bm.edges if len(e.link_faces) == 1 and all((v.co - C["c"]).length < .17 and v[KIN] == 1 and (v.co.x > 0) == (C["side"] == "l") and abs(off(C, v.co)) < .025 for v in e.verts)]
    me_slot = IX["skin_" + C["name"]]
    for end in (0, 1):                                                    # 0 = the stump on the body, looking away from it; 1 = the end of what came off
        mine = [e for e in edge if (e.link_faces[0].material_index == me_slot) == bool(end)]; L = collections.defaultdict(list)
        for e in mine: a, b = e.verts; L[a].append(b); L[b].append(a)
        assert mine and all(len(q) == 2 for q in L.values()), (C["name"], end, len(mine), collections.Counter(len(q) for q in L.values()))
        loop = [next(iter(L))]; prev = None
        while True:
            nx = [q for q in L[loop[-1]] if q is not prev]; prev = loop[-1]; nx = nx[0]
            if nx is loop[0]: break
            loop.append(nx)
        assert len(loop) == len(L), (len(loop), len(L)); s = -1. if end else 1.; o = d * s
        ang = lambda v: math.atan2((v.co - C["c"]).dot(Y), (v.co - C["c"]).dot(X))
        turn = sum(((ang(b) - ang(a) + pi) % (2 * pi)) - pi for a, b in zip(loop, loop[1:] + loop[:1]))
        if turn * s < 0: loop.reverse()
        slot = IX[("end_" if end else "stump_") + C["name"]]; n = len(loop); WR = [dict(v[DL]) for v in loop]; WM = mix([(1 / n, w) for w in WR])
        rad = [(v.co - C["c"]) - d * (v.co - C["c"]).dot(d) for v in loop]; hgt = [(v.co - C["c"]).dot(o) for v in loop]; R = sum(q.length for q in rad) / n; mid = sum(rad, Vector()) / n * .5; hm = sum(hgt) / n
        seeds = [Vector((0, 0, 0))] + [Vector((math.cos(a), math.sin(a), 0)) * q for a, q in [(2 * pi * (k + r.uniform(-.25, .25)) / 7, r.uniform(.52, .74)) for k in range(7)]]; tall = [r.uniform(-1, 1) for _ in seeds]
        bonexy = [X * bx * (1 if C["side"] == "l" else -1) + Y * by for bx, by, _ in C["bones"]]
        def inside(f, i, hr):
            """a point f of the way out, in line with the edge i: position and depth"""
            u = rad[i] * f; q = Vector((u.dot(X), u.dot(Y), 0)) / R; D = sorted(((q - s_).length, k) for k, s_ in enumerate(seeds)); gap = D[1][0] - D[0][0]
            h = hm + (hgt[i] - hm) * f ** 5 + .0072 * tall[D[0][1]] * smooth(0, .22, gap) - .0042 * (1 - smooth(0, .10, gap)) + .0022 * noise.noise(u * 260 + d * C["seed"]) + .0011 * noise.noise(u * 700)
            for bxy in bonexy: h -= .0035 * math.exp(-(((u - bxy).length - .010) / .006) ** 2)
            return C["c"] + u + o * (h * 1. + hr), .42 + .40 * (1 - smooth(0, .12, gap)) + .12 * tall[D[0][1]]
        K = [round(j * n / NM) % n for j in range(NM)]; rings = []; LAY = [(.985, .0016, .02), (.965, .0004, .08), (.945, -.0012, .15), (.915, -.0034, .18), (.890, -.0078, .60), (.868, -.0050, None), (.840, .0010, None)] + [(f, .0024, None) for f in (.79, .73, .66, .58, .50, .42, .33, .24, .15, .07)]
        for f, h, lay in LAY:
            ring = []
            for i in K:
                p, dp = inside(f, i, h); ring.append(vert(p, (smooth(.25, .75, .5 + .5 * noise.noise(p * 90)), 0, dp if lay is None else lay, 1), mix([(f, WR[i]), (1 - f, WM)])))
            if not rings:                                                 # the torn edge itself is much finer than what's inside it
                at = lambda i: int(round((i % n) * NM / n)) % NM
                for i in range(n):
                    a, b = at(i), at(i + 1); face((loop[i], loop[(i + 1) % n], ring[a]), slot)
                    if a != b: face((loop[(i + 1) % n], ring[b], ring[a]), slot)
            else:
                for i in range(NM): face((rings[-1][i], rings[-1][(i + 1) % NM], ring[(i + 1) % NM], ring[i]), slot)
            rings.append(ring)
        c0 = vert(sum((v.co for v in rings[-1]), Vector()) / NM, (.6, 0, .5, 1), WM)
        for i in range(NM): face((rings[-1][i], rings[-1][(i + 1) % NM], c0), slot)
        # bone: snapped, not sawn
        for (bx, by, br), bxy in zip(C["bones"], bonexy):
            m = 18; base = C["c"] + bxy + o * (hm - .022); long_ = r.uniform(.024, .038) * (br / .011) ** .5 if not end else r.uniform(.006, .012); tilt = r.uniform(0, 2 * pi); steep = br * r.uniform(1.0, 1.9)
            top = [long_ + steep * math.cos(2 * pi * k / m - tilt) + br * .55 * noise.noise(Vector((k * 1.7, C["seed"], bx * 90))) + br * .30 * noise.noise(Vector((k * 5.1, C["seed"], 4))) for k in range(m)]
            def bring(rr, hs, c, wob=0.): return [vert(base + (X * math.cos(2 * pi * k / m) + Y * math.sin(2 * pi * k / m)) * rr * br * (1 + wob * noise.noise(Vector((k * .9, rr * 9, bx * 50 + C["seed"])))) + o * (hs[k] if isinstance(hs, list) else hs), c(k), WM) for k in range(m)]
            wet = lambda a: (lambda k: (a, 1, .2, 1)); RB = [bring(1.06, 0., wet(.9), .1), bring(1.02, [.022 + .3 * (q) for q in top], wet(.65), .10), bring(1., [.022 + .75 * q for q in top], wet(.35), .08), bring(.985, [.022 + q for q in top], wet(.25), .05), bring(.80, [.022 + q - .0006 for q in top], wet(.45)), bring(.62, [.022 + q - .0022 for q in top], lambda k: (.7, .75, .6, 1)), bring(.52, [.022 + q * .8 - .006 for q in top], lambda k: (.8, .5, .8, 1), .1)]
            for a, b in zip(RB, RB[1:]):
                for k in range(m): face((a[k], a[(k + 1) % m], b[(k + 1) % m], b[k]) if s > 0 else (a[k], b[k], b[(k + 1) % m], a[(k + 1) % m]), slot)
            q = vert(sum((v.co for v in RB[-1]), Vector()) / m - o * .001, (.9, .5, .9, 1), WM)
            for k in range(m): face((RB[-1][k], RB[-1][(k + 1) % m], q) if s > 0 else (RB[-1][(k + 1) % m], RB[-1][k], q), slot)
        # what didn't let go: sinew and vessels out of the muscle, rags of skin from the edge
        for k in range(r.randint(11, 15)):
            i, f = r.randrange(n), r.uniform(.25, .88); p, _ = inside(f, i, -.002); ln = r.uniform(.010, .046) * (R / .045) ** .5; side_ = rad[i].normalized() * r.uniform(-.1, .75) + (X * r.uniform(-1, 1) + Y * r.uniform(-1, 1)) * .4; big = r.random() < .22; rr = r.uniform(.0014, .0021) if big else r.uniform(.0004, .0011)
            pts = [p + o * ln * t + side_ * ln * t * t * .8 + noise.noise_vector(Vector((k * 3.1, t * 2.2, C["seed"] + end * 9))) * ln * .22 * t for t in [q / 7 for q in range(8)]]; tube(pts, [rr * (1 - .62 * (q / 7) ** 1.5) for q in range(8)], WM, (.75, 0, r.choice((.17, .5, .5, .8)), 1), slot, n=6 if big else 5)
        for k in range(r.randint(4, 6)):
            i0 = r.randrange(n); wide = max(4, int(n * r.uniform(.045, .10))); ln = r.uniform(.012, .034) * (R / .045) ** .5; idx = [(i0 + j) % n for j in range(wide + 1)]; prev = [loop[i] for i in idx]; skew = r.uniform(-.4, .4)
            tang = (loop[idx[-1]].co - loop[idx[0]].co) * .5; M = sum((loop[i].co for i in idx), Vector()) / len(idx)
            for q in range(1, 5):
                t = q / 4; row = []
                for j, i in enumerate(idx):
                    u = -1 + 2 * j / wide; narrow = (1 - t) ** .75 * (1 + .25 * noise.noise(Vector((q * 2.1, k * 3, C["seed"] + end)))) if q < 4 else .06; out = rad[i].normalized()
                    p = loop[i].co.lerp(M + tang * u * narrow + tang * skew * t, smooth(0, .5, t)) + o * ln * t * (1 - .2 * u * u) + out * ln * (.10 + .55 * t * t) * (1 if (k + end) % 2 else -.35) + noise.noise_vector(loop[i].co * 120 + d * q) * .0014
                    row.append(vert(p, (.35 + .5 * t, 0, .03, 1), WR[i]))
                for j in range(wide): face((prev[j], prev[j + 1], row[j + 1], row[j]), slot)
                prev = row
        print("  ", SLOTS[slot], "edge", n, "radius %.3f" % R)
for v, w in made.items():
    D = v[DL]
    for g, q in w.items(): D[g] = q
for v in bm.verts:                                                        # no more than 8 bones a vertex
    if len(v[DL]) > 8 or v not in made:
        L = sorted(v[DL].items(), key=lambda q: -q[1])[:8]; s = sum(w for _, w in L); v[DL].clear()
        for g, w in L: v[DL][g] = w / s
bm.normal_update(); bm.verts.index_update(); inner = {v.index for v in bm.verts if v[KIN] == 0}; cl = {v.index: key(v.co) for v in bm.verts if v[KIN] == 2}; bm.transform(Wi)
bm.to_mesh(me); bm.free(); which = [p.material_index for p in me.polygons]; me.materials.clear()
for n in SLOTS: me.materials.append(bpy.data.materials.new(n))
me.polygons.foreach_set("material_index", which)
me.polygons.foreach_set("use_smooth", [True] * len(me.polygons)); me.update(); R3 = Wi.to_3x3(); vn = [v.vector.copy() for v in me.vertex_normals]; both = collections.defaultdict(Vector)
for i, k in cl.items(): both[k] += vn[i]
for i, k in cl.items(): vn[i] = both[k].normalized()
# whole, the tears mustn't show: every bit of skin is lit exactly as it was
me.normals_split_custom_set_from_vertices([vn[v.index] if v.index in inner or v.index in cl else (R3 @ normal_at(W @ v.co)).normalized() for v in me.vertices])
me.color_attributes.active_color = me.color_attributes["Col"]
print("verts", len(me.vertices), "tris", len(me.polygons), "inside", len(inner))
bpy.ops.object.select_all(action="DESELECT"); ob.select_set(True); arm.select_set(True)
if OUT != "-": bpy.ops.export_scene.fbx(filepath=OUT, use_selection=True, object_types={"ARMATURE", "MESH", "EMPTY"}, add_leaf_bones=False, bake_anim=False, mesh_smooth_type="FACE", colors_type="LINEAR", axis_forward="-Z", axis_up="Y", use_armature_deform_only=False)
bpy.ops.wm.save_as_mainfile(filepath="/tmp/parts.blend")
