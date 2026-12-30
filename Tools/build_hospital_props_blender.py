"""build_hospital_props_blender.py - the first floor's hospital furniture, modelled at real size.

    python build_hospital_props_blender.py <output folder> [prop ...]

Each prop is one mesh with material slots (steel, chrome, enamel, vinyl, cloth, rubber, glass, plastic, bulb, dark)
and vertex colours the game's material reads: R = grime in the corners, G = rust, B = dried blood.
Metres here, centimetres in Unreal. The origin is on the floor under the middle (ceiling things: at the ceiling).
"""
import bpy, bmesh, math, os, sys, random
import numpy as np
from mathutils import Vector, Matrix, noise
from mathutils.geometry import convex_hull_2d
from mathutils.bvhtree import BVHTree
pi = math.pi
def lin(a, b, n): return [a + (b - a) * k / (n - 1) for k in range(n)]      # plain floats: numpy ones turn a Vector into an array
SLOTS = ["steel", "chrome", "enamel", "vinyl", "cloth", "rubber", "glass", "plastic", "bulb", "dark", "tile", "grout", "plaster", "floor", "panel", "screen", "lit", "foam", "leather", "red", "yellow", "purple", "film", "board", "meat", "bagblood", "paper", "gauze", "brass", "tinplate", "silver"]

class Prop:
    def __init__(s, name, seed=0): s.name, s.bm, s.rng = name, bmesh.new(), random.Random(seed or name); s.blood = []; s.smooth_faces = set()
    def _take(s, bm, mat, M=None, smooth=True):
        if M: bmesh.ops.transform(bm, matrix=M, verts=bm.verts)
        m = bpy.data.meshes.new("t"); bm.to_mesh(m); bm.free(); n = len(s.bm.faces); s.bm.from_mesh(m); s.bm.faces.ensure_lookup_table(); bpy.data.meshes.remove(m)
        for f in s.bm.faces[n:]: f.material_index = SLOTS.index(mat); f.smooth = smooth
    def box(s, c, d, mat, bev=.004, M=None, seg=2, cuts=0):
        b = bmesh.new(); bmesh.ops.create_cube(b, size=1); bmesh.ops.scale(b, vec=d, verts=b.verts)
        if cuts: bmesh.ops.subdivide_edges(b, edges=b.edges[:], cuts=cuts, use_grid_fill=True)
        elif bev: bmesh.ops.bevel(b, geom=b.edges[:], offset=min(bev, min(d) * .45), segments=seg, affect="EDGES", profile=.5)
        T = Matrix.Translation(c); s._take(b, mat, T @ M if M else T, smooth=True)
    def cyl(s, a, b, r, mat, n=20, r2=None, bev=0, caps=True):
        a, b = Vector(a), Vector(b); L = (b - a).length; q = bmesh.new(); bmesh.ops.create_cone(q, cap_ends=caps, segments=n, radius1=r, radius2=r if r2 is None else r2, depth=L)
        if bev: bmesh.ops.bevel(q, geom=[e for e in q.edges if abs(e.verts[0].co.z - e.verts[1].co.z) < 1e-6 and len(e.link_faces) == 2 and any(len(f.verts) > 4 for f in e.link_faces)], offset=bev, segments=2, affect="EDGES")
        R = Vector((0, 0, 1)).rotation_difference((b - a).normalized()).to_matrix().to_4x4(); s._take(q, mat, Matrix.Translation((a + b) / 2) @ R)
    def tube(s, pts, r, mat, n=12, bend=.05, closed=False):
        """pipe along points, with rounded corners"""
        P = [Vector(p) for p in pts]; path = []; N = len(P)
        for i, p in enumerate(P):
            if (i in (0, N - 1) and not closed) or bend <= 0: path.append(p); continue
            a, b = P[(i - 1) % N], P[(i + 1) % N]; k = min(bend, (a - p).length * .48, (b - p).length * .48); u, v = p + (a - p).normalized() * k, p + (b - p).normalized() * k
            path += [(1 - t) ** 2 * u + 2 * t * (1 - t) * p + t * t * v for t in lin(0, 1, 7)]
        b = bmesh.new(); up = None; rings = []; M = len(path)
        for i, p in enumerate(path):
            t = ((path[(i + 1) % M] if closed or i < M - 1 else p) - (path[i - 1] if closed or i else p)).normalized()
            x = (up - t * up.dot(t)).normalized() if up else t.orthogonal().normalized(); up = x; y = t.cross(x); rings.append([b.verts.new(p + (x * math.cos(k * 2 * pi / n) + y * math.sin(k * 2 * pi / n)) * r) for k in range(n)])
        for i in range(M if closed else M - 1):
            A, B = rings[i], rings[(i + 1) % M]
            for k in range(n): b.faces.new((A[k], A[(k + 1) % n], B[(k + 1) % n], B[k]))
        if not closed: b.faces.new(rings[0][::-1]); b.faces.new(rings[-1])
        s._take(b, mat)
    def lathe(s, prof, mat, M=None, n=48):
        """profile [(r, z)] turned round z"""
        b = bmesh.new(); R = []
        for r, z in prof: R.append([b.verts.new((max(r, 1e-5) * math.cos(k * 2 * pi / n), max(r, 1e-5) * math.sin(k * 2 * pi / n), z)) for k in range(n)])
        for A, B in zip(R, R[1:]):
            for k in range(n): b.faces.new((A[k], A[(k + 1) % n], B[(k + 1) % n], B[k]))
        bmesh.ops.remove_doubles(b, verts=b.verts, dist=1e-4); s._take(b, mat, M)
    def cushion(s, c, d, mat="vinyl", sag=.012, seam=True, seed=1, M=None):
        """a worn pad: rounded, dented, wrinkled"""
        nx, ny = max(8, int(d[0] / .022)), max(8, int(d[1] / .022)); b = bmesh.new(); G = {}
        def pos(u, v, top):
            x, y = (u - .5) * d[0], (v - .5) * d[1]; ex, ey = min(u, 1 - u) * d[0], min(v, 1 - v) * d[1]; r = min(d[2] * .62, .045 if mat == 'cloth' or d[2] > .1 else .014); e = r - math.hypot(max(r - ex, 0), max(r - ey, 0)); k = 1 - (1 - min(max(e, 0) / r, 1)) ** 2; h = d[2] / 2 * (.35 + .65 * math.sqrt(max(k, 0)))
            if top: h += -sag * math.exp(-((u - .5) ** 2 + (v - .5) ** 2) * 9) + .004 * noise.fractal(Vector((x * 9 + seed, y * 9, 0)), 1, 2, 4) + .0022 * abs(noise.noise(Vector((x * 40, y * 14, seed))))
            return (x, y, h if top else -h)
        for t in (0, 1):
            for i in range(nx + 1):
                for j in range(ny + 1): G[t, i, j] = b.verts.new(pos(i / nx, j / ny, t))
            for i in range(nx):
                for j in range(ny): q = [G[t, i, j], G[t, i + 1, j], G[t, i + 1, j + 1], G[t, i, j + 1]]; b.faces.new(q if t else q[::-1])
        ring = [(i, 0) for i in range(nx)] + [(nx, j) for j in range(ny)] + [(i, ny) for i in range(nx, 0, -1)] + [(0, j) for j in range(ny, 0, -1)]
        for a, e in zip(ring, ring[1:] + ring[:1]): b.faces.new((G[0, *a], G[0, *e], G[1, *e], G[1, *a]))
        T = Matrix.Translation(c); T = T @ M if M else T
        s._take(b, mat, T)
        if seam: X, Y = d[0] / 2 - .002, d[1] / 2 - .002; s.tube([T @ Vector(p) for p in ((-X, -Y, 0), (X, -Y, 0), (X, Y, 0), (-X, Y, 0))], .0035, mat, 6, .02, True)
    def sheet(s, f, nu, nv, mat="cloth", thick=.0015):
        b = bmesh.new(); V = [[b.verts.new(f(i / nu, j / nv)) for j in range(nv + 1)] for i in range(nu + 1)]
        for i in range(nu):
            for j in range(nv): b.faces.new((V[i][j], V[i + 1][j], V[i + 1][j + 1], V[i][j + 1]))
        if thick: bmesh.ops.solidify(b, geom=b.faces[:], thickness=thick)          # 0: one skin, for what light comes through (surfaces_ue59.py's THIN)
        s._take(b, mat)
    def castor(s, p, yaw=0, r=.05):
        x, y, z = p; T = Matrix.Translation((x, y, 0)) @ Matrix.Rotation(yaw, 4, "Z"); q = lambda *a: tuple(T @ Vector(a))
        for o in (-.011, .011): s.cyl(q(-.028, o - .008, r), q(-.028, o + .008, r), r, "rubber", 24, bev=.004)
        s.cyl(q(-.028, -.021, r), q(-.028, .021, r), .009, "chrome", 10); s.box(q(-.014, 0, r + .042), (.06, .046, .016), "steel", .006, Matrix.Rotation(yaw, 4, "Z"))
        for o in (-.021, .021): s.box(q(-.022, o, r + .02), (.03, .0025, .055), "steel", .001, Matrix.Rotation(yaw, 4, "Z"))
        s.cyl((x, y, r + .045), (x, y, z), .011, "chrome", 12)
    def bolt(s, p, d, r=.006): p, d = Vector(p), Vector(d); s.cyl(p, p + d * .005, r, "steel", 6)
    def split(s, x, y, z, L, a=0., w=.012, seed=0):
        """the vinyl has gone along a line and the foam shows"""
        r = random.Random(seed); d, e = Vector((math.cos(a), math.sin(a), 0)), Vector((-math.sin(a), math.cos(a), 0)); c = Vector((x, y, z))
        j = [(r.uniform(-.2, .2), r.uniform(.6, 1.1)) for _ in range(20)]
        def f(u, v): k = min(int(u * 19), 18); o, ww = j[k]; g = math.sin(pi * u) ** .6; return c + d * ((u - .5) * L) + e * ((v - .5) * w * ww * g * 2 + o * w * .5 * g) + Vector((0, 0, .0006 + .0006 * math.sin(pi * v) * g + .0008 * noise.noise(Vector((u * 60, v * 9, seed)))))
        s.sheet(f, 60, 8, "foam", .001)
        for sd in (-1, 1): s.tube([c + d * ((u - .5) * L) + e * sd * (w * j[min(int(u * 19), 18)][1] * math.sin(pi * u) ** .6 + .001) + Vector((0, 0, .002)) for u in lin(.02, .98, 24)], .0022, "vinyl", 6, 0)
    def restraint(s, x, y, zrail, w=.05, state="hang", L=.42, zt=0., half=.25, seed=0):
        """looped round the side rail at y. hang: fallen off the side; cut: a short clean-ended stub; across: still done up over the pad"""
        r = random.Random(seed); sg = 1 if y > 0 else -1; loop = [Vector((x, y + sg * (.012 + .016 * math.cos(t)), zrail + .024 * math.sin(t))) for t in lin(-.3, 2 * pi - .3, 15)]
        band = lambda P: s.sheet(lambda u, v: (lambda t, i: P[i].lerp(P[min(i + 1, len(P) - 1)], t - i) + Vector(((v - .5) * w, 0, 0)))(u * (len(P) - 1), min(int(u * (len(P) - 1)), len(P) - 2)), 5 * len(P), 3, "leather", .0035); band(loop)
        if state == "across":
            P = [Vector((x, y + sg * .02, zrail + .02)), Vector((x, y + sg * .008, zt - .012)), Vector((x, y - sg * .02, zt + .004))] + [Vector((x, y * (1 - 2 * k), zt + .005 + .004 * math.sin(pi * k * 3))) for k in lin(.1, .9, 9)] + [Vector((x, -y + sg * .02, zt + .004)), Vector((x, -y - sg * .008, zt - .012)), Vector((x, -y - sg * .02, zrail + .02))]; band(P); c = Vector((x, y * .3, zt + .012))
            s.tube([c + Vector((a * w * .62, b, 0)) for a, b in ((-1, -.022), (1, -.022), (1, .022), (-1, .022))], .003, "chrome", 8, .006, True); s.cyl(c + Vector((0, -.022, 0)), c + Vector((0, .024, .003)), .0022, "chrome", 8); return
        n = 9; D = L if state == "hang" else L * .45; P = [Vector((x, y + sg * .026, zrail - .01))]; k1 = r.uniform(-.03, .03)
        for k in range(1, n): t = k / (n - 1); P.append(Vector((x + k1 * t * t, y + sg * (.027 + .018 * math.sin(t * 3 + seed) * t), zrail - .01 - D * t)))
        band(P)
        if state == "hang": e = P[-1]; s.tube([e + Vector((a * w * .62, 0, b)) for a, b in ((-1, .004), (1, .004), (1, -.040), (-1, -.040))], .003, "chrome", 8, .006, True)
    def straps(s, x, w=.06, L=.62, zt=.0, drop=.35, seed=0):
        """a restraint thrown over the edge and hanging, with a buckle"""
        r = random.Random(seed)
        for sd in (-1, 1):
            pts = [Vector((x, sd * (L / 2 - .10), zt + .006)), Vector((x + r.uniform(-.02, .02), sd * (L / 2 + .012), zt + .002)), Vector((x + r.uniform(-.03, .03), sd * (L / 2 + .022), zt - drop * r.uniform(.6, 1)))]
            def f(u, v, P=pts):
                t = u * 2; i = min(int(t), 1); k = t - i; p = P[i].lerp(P[i + 1], k); return p + Vector(((v - .5) * w, 0, .004 * math.sin(u * 9)))
            s.sheet(f, 24, 3, "leather", .004); e = pts[-1]; s.tube([e + Vector((a * w * .6, 0, b)) for a, b in ((-1, 0), (1, 0), (1, -.045), (-1, -.045))], .003, "chrome", 8, .008, True)
    def done(s, grime=1., rust=.35, bloods=(), clean=()):
        me = bpy.data.meshes.new(s.name); bmesh.ops.triangulate(s.bm, faces=[f for f in s.bm.faces if len(f.verts) > 4]); bmesh.ops.recalc_face_normals(s.bm, faces=s.bm.faces[:]); s.bm.to_mesh(me); s.bm.free()
        for m in SLOTS: me.materials.append(bpy.data.materials.get(m) or bpy.data.materials.new(m))
        ob = bpy.data.objects.new(s.name, me); bpy.context.collection.objects.link(ob); paint(ob, grime, rust, bloods, clean); uv(ob); auto_smooth(ob); return ob

def auto_smooth(ob):
    bpy.context.view_layer.objects.active = ob; ob.select_set(True); bpy.ops.object.shade_smooth_by_angle(angle=math.radians(46))
    # big flat faces keep their own direction and only the bevels bend the light: without this every tile looks like a pillow
    m = ob.modifiers.new("wn", "WEIGHTED_NORMAL"); m.keep_sharp = True; m.weight = 100; bpy.ops.object.modifier_apply(modifier="wn"); ob.select_set(False)
def uv(ob, scale=1.0):
    """box-projected, 1 UV = 1 m, so every texture has the same density on every prop"""
    me = ob.data; L = me.uv_layers.new(name="UVMap"); n = np.empty(len(me.polygons) * 3); me.polygons.foreach_get("normal", n); n = np.abs(n.reshape(-1, 3)).argmax(1); co = np.empty(len(me.vertices) * 3); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3)
    li = np.empty(len(me.loops), int); me.loops.foreach_get("vertex_index", li); tot = np.empty(len(me.polygons), int); me.polygons.foreach_get("loop_total", tot); ax = np.repeat(n, tot); p = co[li]; uvw = np.where((ax == 0)[:, None], p[:, [1, 2]], np.where((ax == 1)[:, None], p[:, [0, 2]], p[:, [0, 1]])) * scale; mi = np.empty(len(me.polygons), int); me.polygons.foreach_get("material_index", mi); ml = np.repeat(mi, tot)
    for slot in ("film", "board", "screen"):                             # these carry a picture: 0-1 across the lot (films: the two sheets side by side). Left of the picture is on your left
        k = ml == SLOTS.index(slot)
        if k.any(): q = p[k][:, [0, 2]]; a, b = q.min(0), q.max(0); uvw[k] = (q - a) / (b - a); uvw[k, 0] = 1 - uvw[k, 0]
    L.data.foreach_set("uv", uvw.astype(np.float32).ravel())
def paint(ob, grime, rust, bloods, clean=()):
    me = ob.data; n = len(me.vertices); co = np.empty(n * 3); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3); no = np.empty(n * 3); me.vertices.foreach_get("normal", no); no = no.reshape(-1, 3)
    bm = bmesh.new(); bm.from_mesh(me); T = BVHTree.FromBMesh(bm); bm.free(); r = np.random.RandomState(3); D = r.normal(size=(14, 3)); D /= np.linalg.norm(D, axis=1)[:, None]; C = np.zeros((n, 4)); C[:, 3] = 1
    for i in range(n):
        p, q = Vector(co[i]), Vector(no[i]); hit = 0.
        for d in D:
            d = Vector(d); d = d if d.dot(q) > 0 else -d; h = T.ray_cast(p + q * .003, d, .12); hit += 1 - h[3] / .12 if h[0] else 0
        ao = hit / len(D); f = noise.fractal(p * 7, 1, 2, 4); dust = max(q.z, 0) * .35; drip = max(0, noise.noise(Vector((p.x * 22, p.y * 22, p.z * 1.6))))
        g = grime * (1.5 * ao + dust + .35 * f + .30 * drip)
        for (a, b, rad) in clean:                                         # where somebody lay: hardly any dust
            a, b = Vector(a), Vector(b); t = max(0, min(1, (p - a).dot(b - a) / max((b - a).length_squared, 1e-6))); q2 = (p - a.lerp(b, t)).length / rad + .12 * noise.noise(p * 22); g *= min(max((q2 - .85) / .3, .12), 1)
        C[i, 0] = np.clip(g, 0, 1); low = max(0, 1 - p.z / .35) if p.z >= 0 else 0
        C[i, 1] = np.clip(rust * (1.3 * ao + .8 * low + .9 * noise.fractal(p * 11 + Vector((9, 2, 4)), 1, 2, 5)), 0, 1)
        b = 0.
        for (c, rad, amt) in bloods:
            c = Vector(c); d = p - c; run = max(0, -d.z) * .55 if noise.noise(Vector((p.x * 34, p.y * 34, 3))) > .12 else 0; e = math.sqrt(d.x ** 2 + d.y ** 2 + max(0, abs(d.z) - run) ** 2) / rad; b = max(b, amt * np.clip((1 - e) * 2.4 + .9 * noise.fractal(p * 16, 1, 2, 4), 0, 1) * (e < 1.25))
        C[i, 2] = b
    v = me.color_attributes.new("Col", "BYTE_COLOR", "POINT"); v.data.foreach_set("color", C.astype(np.float32).ravel()); me.color_attributes.active_color = v

# ------------------------------------------------------------------ the props
def operating_table():
    p = Prop("SM_AH_OperatingTable"); H = .80
    p.box((0, 0, .05), (1.12, .58, .045), "steel", .008, seg=3); p.box((0, 0, .083), (.70, .42, .022), "steel", .006); p.box((0, 0, .026), (1.13, .59, .010), "rubber", .003)
    for x in (-.47, .47): p.box((x, -.31, .075), (.09, .05, .014), "rubber", .004); p.box((x, -.285, .06), (.03, .05, .012), "steel", .002)          # floor-lock pedals
    for x in (-.48, .48):
        for y in (-.24, .24): p.cyl((x, y, 0), (x, y, .03), .035, "rubber", 20, bev=.006)
    for k, (z0, z1) in enumerate(((.09, .34), (.30, .50), (.47, .64))): w = .30 - .030 * k; p.box((0, 0, (z0 + z1) / 2), (w, w - .05, z1 - z0), "steel" if k < 2 else "chrome", .012, seg=3); p.box((0, 0, z1 - .006), (w + .006, w - .044, .010), "chrome", .002)     # steel sleeves, one inside the other
    p.box((0, 0, .665), (.36, .30, .07), "steel", .012)
    p.box((.17, .10, .60), (.05, .03, .05), "plastic", .006); p.cyl((.20, .10, .62), (.34, .14, .70), .008, "chrome"); p.cyl((.34, .14, .70), (.37, .15, .715), .016, "plastic", bev=.004)
    secs = [(-.80, .30, 0, .26), (-.32, .60, 0, .50), (.285, .55, 0, .50), (.895, .64, 0, .46)]     # head, back, seat, legs
    for k, (x, L, a, w) in enumerate(secs):
        p.box((x, 0, H - .055), (L - .012, w - .03, .018), "steel", .004)
        for y in (-1, 1):
            p.box((x, y * (w / 2 + .006), H - .057), (L - .03, .010, .025), "chrome", .002)                                             # the accessory rail
            for q in (-.38, .38): p.box((x + q * L, y * (w / 2 - .008), H - .057), (.03, .03, .022), "steel", .003); p.bolt((x + q * L, y * (w / 2 + .011), H - .057), (0, y, 0), .007)
        p.cushion((x, 0, H - .012), (L - .008, w, .055), sag=.004, seed=k * 7 + 1)
        if k: p.cyl((x - L / 2, -w / 2 + .02, H - .062), (x - L / 2, w / 2 - .02, H - .062), .012, "chrome", 14)
    for sd, ang in ((-1, .95), (1, 1.35)):                                                                                              # arm boards
        M = Matrix.Rotation(sd * ang, 4, "Z"); c = Vector((-.30, sd * .262, H - .02)); d = M @ Vector((1, 0, 0)); p.box(tuple(c + d * .03 + Vector((0, 0, -.03))), (.09, .06, .045), "chrome", .006, M)
        p.cushion(tuple(c + d * .33 + Vector((0, 0, .006))), (.56, .145, .045), sag=.006, seed=30 + sd, M=M); p.box(tuple(c + d * .33 + Vector((0, 0, -.022))), (.54, .11, .008), "steel", .002, M)
        for q in (.24, .47):
            e = c + d * q + Vector((0, 0, .03)); y = M @ Vector((0, 1, 0))
            p.sheet(lambda u, v, e=e, y=y, d=d: e + y * ((u - .5) * .15) + d * ((v - .5) * .05) + Vector((0, 0, .046 * math.sin(pi * min(max(u * 1.15 - .1, 0), 1)) if q < .3 else .012)), 20, 3, "leather", .004)   # wrist cuffs, one torn open
            p.tube([e + y * a + d * b + Vector((0, 0, .012)) for a, b in ((-.085, -.034), (-.06, -.034), (-.06, .034), (-.085, .034))], .003, "chrome", 8, .006, True)
    r = H - .057                                                        # chest: cut both sides; hips and ankles: hangs off one side, cut on the other
    for x, y, st, k in ((-.42, .262, "cut", 1), (-.42, -.262, "cut", 2), (.22, .262, "hang", 3), (.22, -.262, "cut", 4)): p.restraint(x, y, r, state=st, seed=k)
    for y, st, k in ((.242, "hang", 5), (-.242, "cut", 6)): p.restraint(.98, y, r, state=st, seed=k)
    p.split(.36, .13, H + .0155, .17, .25, seed=2); p.split(-.44, -.12, H + .0155, .11, 1.3, .009, 5)
    body = [((-.80, 0, H), (-.72, 0, H), .10), ((-.58, 0, H), (.05, 0, H), .20), ((-.55, .19, H), (-.25, .52, H), .06), ((-.55, -.19, H), (-.42, -.60, H), .06), ((.05, .09, H), (1.1, .12, H), .085), ((.05, -.09, H), (1.1, -.12, H), .085)]
    return p.done(1.25, .28, [((.12, -.10, H + .01), .20, 1), ((.16, -.25, H - .03), .11, 1), ((-.42, -.60, .82), .07, .8)], body)

def surgical_lamp():
    """hangs from the ceiling: the origin is the ceiling plate, z down to about -1.5"""
    p = Prop("SM_AH_SurgicalLamp"); p.lathe([(0, 0), (.17, 0), (.17, -.02), (.15, -.05), (.07, -.09), (.045, -.10), (.045, -.42), (.06, -.43), (.06, -.50), (0, -.51)], "enamel")
    for k in range(6): p.bolt((.145 * math.cos(k * pi / 3), .145 * math.sin(k * pi / 3), -.018), (0, 0, -1), .008)
    def head(o, R, tilt, yaw, n, broken=(), lit=()):
        T = Matrix.Translation(o) @ Matrix.Rotation(yaw, 4, "Z") @ Matrix.Rotation(tilt, 4, "Y"); p.lathe([(0, .10), (.05, .10), (.10, .095), (R * .55, .075), (R * .85, .035), (R, .0), (R, -.02), (R - .012, -.028), (R - .02, -.02), (R - .02, -.006), (0, -.004)], "enamel", T, 64)
        cells = [(0, 0)] + [(R * .60, a * 2 * pi / (n - 1)) for a in range(n - 1)]
        for k, (r, a) in enumerate(cells):
            C = T @ Matrix.Translation((r * math.cos(a), r * math.sin(a), 0)); c = R * .235
            p.lathe([(c, -.022), (c, -.010), (c * .97, -.008), (c * .8, .012), (c * .4, .028), (0, .034)], "dark" if k in broken else "chrome", C, 32); p.lathe([(c * 1.05, -.012), (c * 1.05, -.026), (c * .98, -.026), (c * .98, -.012)], "chrome", C, 32)
            if k not in broken: p.lathe([(0, -.020), (c * .97, -.018)], "glass", C, 32)
            if k in lit: p.lathe([(0, -.017), (c * .90, -.015)], "lit", C, 28)                     # the bulb and its reflector, as one glowing disc behind the glass
            elif k not in broken: p.lathe([(0, -.006), (.018, -.004), (.022, .006), (.012, .02), (0, .022)], "bulb", C, 16)
        h = T @ Vector((0, 0, -.02)); d = (T.to_3x3() @ Vector((0, 0, -1))); p.cyl(h, h + d * .11, .014, "steel", 16, r2=.019, bev=.004)                 # the sterile handle
        return T
    for z, y1, L1, y2, o2, R, tl, n, br in ((-.45, .35, .78, -.5, .52, .33, .30, 7, (2, 5)), (-.49, -1.75, .62, -.52, .46, .22, -.55, 5, (0, 3))):
        d = Vector((math.cos(y1), math.sin(y1), 0)); a = Vector((0, 0, z)); b = a + d * L1; p.box(tuple((a + b) / 2), (L1, .055, .05), "enamel", .016, Matrix.Rotation(y1, 4, "Z"), 3); p.cyl(b + Vector((0, 0, .04)), b - Vector((0, 0, .20)), .036, "enamel", 24, bev=.006)
        e = b - Vector((0, 0, .17)); f = Vector((math.cos(y2), math.sin(y2), 0)); g = e + f * o2 - Vector((0, 0, .34)); p.cyl(e, g, .024, "enamel", 18); p.cyl(e + f * .06 - Vector((0, 0, .02)), g - f * .04 + Vector((0, 0, .04)), .029, "enamel", 18)
        T = Matrix.Translation(g - Vector((0, 0, .02))); p.cyl(g + Vector((0, 0, .03)), g - Vector((0, 0, .06)), .026, "steel", 18); o = g + f * (R + .12) - Vector((0, 0, .06))
        X = f.cross(Vector((0, 0, 1))); arc = [g - Vector((0, 0, .04))] + [o + X * math.cos(t) * (R + .035) - f * math.sin(t) * (R + .035) for t in (pi / 2, pi / 2 - .5, pi / 2 - 1, .15, 0)]; p.tube(arc, .011, "steel", 12, .03); p.tube([g - Vector((0, 0, .04))] + [o - X * math.cos(t) * (R + .035) - f * math.sin(t) * (R + .035) for t in (pi / 2, pi / 2 - .5, pi / 2 - 1, .15, 0)], .011, "steel", 12, .03)
        for sd in (1, -1): p.cyl(o + X * sd * (R + .045), o + X * sd * (R - .02), .016, "steel", 14)
        head(o, R, tl, math.atan2(X.y, X.x) + pi / 2, n, br, (0, 1, 3) if n == 7 else ())
        q = o + Vector((0, 0, .09))
        p.tube([e, e + f * o2 * .5 + Vector((0, 0, -.08)), g + Vector((0, 0, -.02)), q + Vector((0, 0, .06)), q], .005, "rubber", 8, .12)
    return p.done(.7, .2, [((.9, .1, -1.05), .12, .7)])

def instrument_trolley(full=True):
    p = Prop("SM_AH_InstrumentTrolley" if full else "SM_AH_InstrumentTrolley_Empty"); W, D, H = .72, .46, .88
    for x in (-1, 1):
        for y in (-1, 1): p.castor((x * (W / 2 - .02), y * (D / 2 - .02), .14), p.rng.uniform(0, 6)); p.cyl((x * (W / 2 - .02), y * (D / 2 - .02), .12), (x * (W / 2 - .02), y * (D / 2 - .02), H + .02), .011, "chrome", 14)
    for z in (.27, H):
        p.box((0, 0, z), (W, D, .012), "steel", .003)
        for y in (-1, 1): p.box((0, y * D / 2, z + .018), (W, .004, .036), "steel", .001)
        for x in (-1, 1): p.box((x * W / 2, 0, z + .018), (.004, D, .036), "steel", .001)
    p.tube([(-W / 2 - .02, -D / 2 + .02, H - .06), (-W / 2 - .09, -D / 2 + .05, H + .02), (-W / 2 - .09, D / 2 - .05, H + .02), (-W / 2 - .02, D / 2 - .02, H - .06)], .009, "chrome", 12, .06); z = H + .008; r = p.rng
    if not full: return p.done(1.2, .7)
    def sheetf(u, v): x, y = (u - .5) * .50 - .05, (v - .5) * .56 + .02; over = max(0, abs(y) - D / 2); return (x + .02 * math.sin(v * 7), max(min(y, D / 2 + .006), -D / 2 - .006), z + .003 + (.037 if abs(abs(y) - D / 2) < .012 else 0) - over * 1.0 + .003 * noise.noise(Vector((x * 25, y * 25, 0))))
    p.sheet(sheetf, 30, 44)
    def scissors(x, y, a, L=.17, op=.22):
        M = Matrix.Translation((x, y, z + .009)) @ Matrix.Rotation(a, 4, "Z")
        for sd in (1, -1):
            R = M @ Matrix.Rotation(sd * op / 2, 4, "Z"); q = lambda *k: tuple(R @ Vector(k)); p.cyl(q(0, 0, 0), q(L * .42, 0, 0), .004, "chrome", 8, r2=.0012); p.cyl(q(0, 0, 0), q(-L * .40, sd * -.004, 0), .003, "chrome", 8)
            p.tube([q(-L * .40 + .013 * math.cos(t) - .012, sd * -.012 + .012 * math.sin(t), 0) for t in lin(0, 2 * pi, 13)[:-1]], .0022, "chrome", 8, 0, True)
        p.cyl(tuple(M @ Vector((0, 0, -.003))), tuple(M @ Vector((0, 0, .005))), .004, "steel", 10)
    def scalpel(x, y, a): M = Matrix.Translation((x, y, z + .007)) @ Matrix.Rotation(a, 4, "Z"); p.box(tuple(M @ Vector((-.045, 0, 0))), (.12, .009, .0035), "steel", .0012, M.to_3x3().to_4x4()); p.box(tuple(M @ Vector((.035, 0, 0))), (.045, .007, .0009), "chrome", .0003, M.to_3x3().to_4x4() @ Matrix.Rotation(.10, 4, "Z"))
    for k in range(6): scissors(-.20 + .055 * k + r.uniform(-.01, .01), .06 + r.uniform(-.02, .02), pi / 2 + r.uniform(-.2, .2), op=r.uniform(.05, .4))
    for k in range(5): scalpel(-.18 + .045 * k, -.11 + r.uniform(-.012, .012), pi / 2 + r.uniform(-.15, .15))
    # a bone saw: it has been used
    M = Matrix.Translation((.16, -.05, z + .012)) @ Matrix.Rotation(1.25, 4, "Z"); R3 = M.to_3x3().to_4x4(); p.box(tuple(M @ Vector((.05, 0, 0))), (.24, .055, .0018), "chrome", .0005, R3); p.box(tuple(M @ Vector((.05, .028, 0))), (.24, .006, .006), "steel", .002, R3); p.box(tuple(M @ Vector((-.11, .004, 0))), (.10, .035, .022), "steel", .009, R3, 3)
    for k in range(40): p.box(tuple(M @ Vector((-.066 + .006 * k, -.029, 0))), (.0032, .0032, .0016), "chrome", 0, R3 @ Matrix.Rotation(pi / 4, 4, "Z"))
    p.lathe([(0, .004), (.075, .004), (.088, .012), (.10, .055), (.106, .058), (.106, .055), (.103, .052), (.092, .010), (.078, 0), (0, 0)], "steel", Matrix.Translation((.24, .10, z))); p.lathe([(0, 0), (.13, 0), (.15, .012), (.165, .075), (.172, .078), (.168, .070), (.153, .008), (.13, -.004), (0, -.004)], "enamel", Matrix.Translation((-.05, 0, .28)))
    return p.done(.8, .3, [((.16, -.05, H), .16, 1), ((-.1, .05, H), .14, .9), ((.24, .10, H + .03), .12, 1), ((0, -.23, .8), .15, .9)])

def iv_stand():
    p = Prop("SM_AH_IVStand")
    for k in range(5): a = k * 2 * pi / 5; e = (.29 * math.cos(a), .29 * math.sin(a), .075); p.tube([(0, 0, .13), (.12 * math.cos(a), .12 * math.sin(a), .10), e], .011, "chrome", 10, .05); p.castor((e[0], e[1], .085), a + 1, .028)
    p.cyl((0, 0, .10), (0, 0, 1.15), .0125, "chrome", 16); p.cyl((0, 0, 1.13), (0, 0, 1.18), .019, "plastic", 16, bev=.004); p.cyl((0, 0, 1.1), (0, 0, 2.02), .008, "chrome", 14); p.cyl((.03, 0, 1.155), (.06, 0, 1.155), .012, "plastic", 10)
    for k in range(4): a = k * pi / 2 + .3; c, s = math.cos(a), math.sin(a); p.tube([(0, 0, 2.0), (.05 * c, .05 * s, 2.045), (.105 * c, .105 * s, 2.02), (.115 * c, .115 * s, 1.985), (.135 * c, .135 * s, 2.0)], .0035, "chrome", 8, .02)
    def bag(a, fill):
        c, s = math.cos(a), math.sin(a); ctr = Vector((.115 * c, .115 * s, 1.80))
        def f(u, v): t = u * 2 * pi; w = .055 * (1 - .15 * v); th = .004 + (.022 * math.sin(pi * min(v * 1.3, 1)) ** .7 if v < fill else .005); return ctr + Vector((-s * w * math.cos(t) + c * th * math.sin(t), c * w * math.cos(t) + s * th * math.sin(t), -.10 + .20 * v))
        p.sheet(f, 28, 18, "glass", .0008); p.cyl(ctr + Vector((0, 0, .10)), ctr + Vector((0, 0, .175)), .002, "plastic", 6); p.cyl(ctr + Vector((0, 0, -.10)), ctr + Vector((0, 0, -.13)), .005, "plastic", 10); p.cyl(ctr + Vector((0, 0, -.14)), ctr + Vector((0, 0, -.20)), .009, "glass", 14); return ctr + Vector((0, 0, -.20))
    e = bag(.3, .8); p.tube([e, e + Vector((.01, .02, -.25)), Vector((.06, .10, 1.2)), Vector((.16, .02, .85)), Vector((.05, -.10, .55)), Vector((.17, -.16, .20)), Vector((.33, -.10, .012)), Vector((.48, .06, .008))], .0026, "glass", 7, .12); bag(.3 + pi, .15)
    return p.done(.7, .35)

def hospital_bed(name="SM_AH_HospitalBed", mess=0):
    p = Prop(name, 5 + mess); L, W, H = 2.02, .90, .50
    for x in (-1, 1):
        for y in (-1, 1): p.castor((x * (L / 2 - .22), y * (W / 2 - .07), .17), p.rng.uniform(0, 6), .06)
    for y in (-1, 1):
        p.box((0, y * (W / 2 - .04), H - .07), (L - .06, .03, .055), "enamel", .006); p.tube([(-L / 2 + .22, y * (W / 2 - .07), .16), (L / 2 - .22, y * (W / 2 - .07), .16)], .016, "enamel")
        for x in (-.62, .62): p.cyl((x, y * (W / 2 - .07), .16), (x * .62, y * (W / 2 - .07), H - .09), .014, "enamel", 12); p.cyl((x * .62, y * (W / 2 - .07), .16), (x, y * (W / 2 - .07), H - .09), .014, "enamel", 12)
    for k in range(13): p.box((-.90 + .15 * k, 0, H - .045), (.045, W - .09, .008), "steel", .002)
    for x, h in ((-L / 2, 1.02), (L / 2, .82)):                         # head and foot: bent tube with bars, chipped enamel
        p.tube([(x, -W / 2 + .03, .20), (x, -W / 2 + .03, h), (x, W / 2 - .03, h), (x, W / 2 - .03, .20)], .017, "enamel", 16, .11); p.tube([(x, -W / 2 + .03, H - .02), (x, W / 2 - .03, H - .02)], .013, "enamel")
        for k in range(1, 7): y = -W / 2 + .03 + k * (W - .06) / 7; p.cyl((x, y, H - .02), (x, y, h - .002), .0075, "enamel", 10)
    side = 1 if mess != 2 else -1                                        # one side rail up, one down
    for sd, dz in ((side, .0), (-side, -.30)):
        y = sd * (W / 2 + .012)
        for z in (.10, .19, .28): p.tube([(-.55, y, H + z + dz), (.45, y, H + z + dz)], .009, "chrome", 10)
        for x in (-.55, -.05, .45): p.cyl((x, y, H - .06 + dz * .4), (x, y, H + .29 + dz), .009, "chrome", 10)
    p.cushion((0, 0, H + .05), (L - .10, W - .10, .125), "vinyl", .03, seed=mess + 4)
    sd = 9 * mess
    if mess != 2: p.cushion((-.72, .03, H + .155), (.34, .56, .11), "cloth", .035, False, 11 + mess, Matrix.Rotation(.12 if mess else -.05, 4, "Z"))
    if mess != 2:
        def f(u, v):                                                     # a sheet pulled half off
            x = -.42 + 1.36 * u; t = (v - .5) * 2; y = t * (.62 + .10 * math.sin(u * 4 + sd)) + (.10 if mess else .22) * (1 - u); e = W / 2 - .045; over = max(0, abs(y) - e); w = .011 * noise.fractal(Vector((x * 5 + sd, y * 7, 1)), 1, 2, 4) + .012 * abs(math.sin(x * 13 + y * 9 + sd)) * (1 - u) ; k = min(over, .02)
            return (x + .03 * noise.noise(Vector((y * 5, x * 3, sd))), math.copysign(min(abs(y), e + .012 + .3 * abs(w)) if over else abs(y), y), H + .118 + w - max(0, over - .01) * .97)
        p.sheet(f, 70, 70)
    p.straps(-.25, L=W - .06, zt=H + .13, drop=.3, seed=mess); 
    if mess: p.straps(.55, L=W - .06, zt=H + .13, drop=.4, seed=mess + 3)
    B = [((-.55, .05, H + .16), .30, .95), ((.1, -.1, H + .13), .34, 1), ((.05, -.45, H - .05), .28, .9)] if mess else [((-.2, .15, H + .13), .20, .8)]
    return p.done(1, .55, B)

def bedside_cabinet():
    p = Prop("SM_AH_BedsideCabinet"); W, D, H = .46, .42, .80
    for x in (-1, 1):
        for y in (-1, 1): p.castor((x * .18, y * .16, .10), p.rng.uniform(0, 6), .03)
    p.box((0, 0, .10 + (H - .12) / 2), (W, D, H - .12), "enamel", .006); p.box((0, 0, H), (W + .03, D + .03, .022), "plastic", .008)
    M = Matrix.Translation((W / 2, D / 2 + .001, 0)) @ Matrix.Rotation(-.9, 4, "Z"); p.box((0, D / 2 + .003, .67), (W - .03, .010, .13), "enamel", .004); p.tube([(-.05, D / 2 + .008, .67), (-.05, D / 2 + .03, .67), (.05, D / 2 + .03, .67), (.05, D / 2 + .008, .67)], .005, "chrome", 8, .012)
    p.box((0, D / 2 + .0005, .35), (W - .04, .004, .44), "dark", 0); p.box(tuple(M @ Vector((-W / 2 + .015, 0, .35))), (W - .03, .012, .44), "enamel", .004, M.to_3x3().to_4x4())
    p.lathe([(0, .006), (.10, .006), (.14, .02), (.15, .05), (.156, .05), (.146, .016), (.10, 0), (0, 0)], "steel", Matrix.Translation((.02, 0, H + .012)) @ Matrix.Scale(1.25, 4, (1, 0, 0)))
    for x, y, r, h in ((-.16, .10, .022, .07), (-.13, .15, .017, .055), (-.18, -.13, .03, .10)): p.lathe([(0, 0), (r, 0), (r, h * .7), (r * .55, h * .82), (r * .55, h)], "glass", Matrix.Translation((x, y, H + .012)), 20); p.cyl((x, y, H + .012 + h * .92), (x, y, H + .012 + h * 1.12), r * .62, "plastic", 16)
    return p.done(1, .5, [((.02, .02, H + .04), .12, .8)])

def privacy_curtain(name="SM_AH_PrivacyCurtain", W=2.2, torn=False):
    """rail at 2.1 m, cloth almost to the floor"""
    p = Prop(name); H = 2.10
    p.tube([(-W / 2 - .05, 0, H), (W / 2 + .05, 0, H)], .011, "chrome", 12)
    for x in (-W / 2, W / 2): p.cyl((x, 0, 0.03), (x, 0, H), .012, "chrome", 12); p.tube([(x, -.28, .03), (x, .28, .03)], .012, "chrome"); p.castor((x, -.27, .03), 1, .022); p.castor((x, .27, .03), 2, .022)
    n = 15; x0, x1 = (-W / 2 + .03, W / 2 - .03) if not torn else (-W / 2 + .03, W / 2 - .55)
    for k in range(n): x = x0 + (x1 - x0) * k / (n - 1); p.tube([(x, .016 * math.cos(t), H + .016 * math.sin(t) - .006) for t in lin(0, 2 * pi, 10)[:-1]], .0022, "chrome", 6, 0, True)
    def f(u, v):
        fold = (n - 1) * 2 * pi * u; hook = 1 - math.exp(-(1 - v) * 6); amp = .018 + .040 * hook; x = x0 + (x1 - x0) * u; z = H - .03 - (1 - v) * (H - .20); droop = .022 * abs(math.sin(fold / 2)) * math.exp(-(1 - v) * 14)
        low = .10 * noise.noise(Vector((u * 5, 0, 2))) * (1 - v)
        if torn and u > .72: z += (1 - v) * .55 * (u - .72) / .28 + .05 * noise.noise(Vector((u * 60, v * 3, 0))) * (1 - v) - .30 * (v > .8) * (u - .72)
        return (x + .012 * math.sin(fold * 2 + v * 3), amp * math.sin(fold + .8 * noise.noise(Vector((u * 9, v * 2, 5)))) + low, z - droop)
    p.sheet(f, 330, 46, "cloth", 0); return p.done(.9, .5, [((-.35, 0, .85), .30, 1), ((.25, 0, .55), .24, .95), ((-.1, 0, 1.15), .15, .9)])

def scrub_sink():
    """against a wall at y = 0, facing +y"""
    p = Prop("SM_AH_ScrubSink"); W = 1.60
    for a, b, c, d in ((0, .02, W, .04),): p.box((0, .015, .98), (W, .03, .42), "steel", .004)
    def basin(u, v): x = (u - .5) * W; y = .03 + .52 * v; e = min(u, 1 - u) * W; k = min(e / .05, 1) * min((1 - v) * .52 / .05, 1) * min(v * .52 / .03, 1); return (x, y, .80 + .05 * (1 - v) - .22 * math.sqrt(max(0, 1 - (1 - k) ** 2)) * (1 if True else 0) + (.02 if v > .97 else 0))
    p.sheet(basin, 80, 34, "steel", .003); p.box((0, .555, .72), (W, .012, .20), "steel", .004)
    for x in (-1, 1): p.box((x * W / 2, .29, .72), (.012, .54, .22), "steel", .004); p.box((x * (W / 2 - .12), .20, .32), (.05, .05, .62), "steel", .004); p.box((x * (W / 2 - .12), .26, .60), (.05, .42, .04), "steel", .004)
    for x in (-.42, .42):
        p.cyl((x, .03, 1.04), (x, .06, 1.04), .035, "chrome", 24, bev=.005); p.tube([(x, .05, 1.04), (x, .10, 1.04), (x, .10, 1.24), (x, .27, 1.24), (x, .27, 1.16)], .012, "chrome", 14, .06); p.cyl((x, .27, 1.165), (x, .27, 1.13), .012, "chrome", 16, r2=.022)
        for s in (-1, 1): p.cyl((x + s * .10, .03, .96), (x + s * .10, .07, .96), .017, "chrome", 18, bev=.003); p.tube([(x + s * .10, .07, .96), (x + s * .13, .20, .985)], .008, "chrome", 10); p.cyl((x + s * .13, .20, .985), (x + s * .135, .225, .99), .014, "chrome", 12, bev=.003)       # long elbow levers
        p.cyl((x, .30, .640), (x, .30, .632), .03, "dark", 20); p.tube([(x, .30, .62), (x, .30, .40), (x, .12, .40), (x, .12, .30), (x, .02, .30)], .018, "chrome", 12, .05)
    p.box((.0, .075, 1.12), (.11, .09, .19), "plastic", .012); p.cyl((0, .12, 1.045), (0, .12, 1.02), .008, "dark", 10)
    return p.done(1.1, .45, [((-.42, .30, .66), .24, 1), ((-.40, .54, .80), .18, 1), ((.1, .4, .7), .14, .8)])

def wall_mirror():
    """frame and backing only: the glass is made in the game. Centre of the glass is the origin, facing +y. 120 x 80 cm"""
    p = Prop("SM_AH_MirrorFrame"); W, H = 1.20, .80
    for z in (-1, 1): p.box((0, 0, z * (H / 2 + .012)), (W + .05, .028, .026), "steel", .004)
    for x in (-1, 1): p.box((x * (W / 2 + .012), 0, 0), (.026, .028, H + .05), "steel", .004)
    for x in (-1, 1):
        for z in (-1, 1): p.bolt((x * (W / 2 + .012), .014, z * (H / 2 + .012)), (0, 1, 0), .006)
    p.box((0, -.012, 0), (W + .02, .006, H + .02), "dark", 0); p.box((0, .06, -H / 2 - .06), (W * .9, .12, .008), "glass", .002)
    for x in (-.4, .4): p.box((x, .05, -H / 2 - .072), (.02, .10, .016), "chrome", .003)
    return p.done(1.2, .7)

def wheelchair():
    p = Prop("SM_AH_Wheelchair")
    for y in (-1, 1):
        Y = y * .29; p.tube([(0 + .30 * math.cos(t), Y, .305 + .30 * math.sin(t)) for t in lin(0, 2 * pi, 49)[:-1]], .013, "rubber", 10, 0, True); p.tube([(.255 * math.cos(t), Y + y * .03, .305 + .255 * math.sin(t)) for t in lin(0, 2 * pi, 49)[:-1]], .008, "chrome", 8, 0, True); p.tube([(.283 * math.cos(t), Y, .305 + .283 * math.sin(t)) for t in lin(0, 2 * pi, 49)[:-1]], .007, "chrome", 8, 0, True)
        for k in range(20): t = k * 2 * pi / 20; p.cyl((.02 * math.cos(t + .6), Y, .305 + .02 * math.sin(t + .6)), (.28 * math.cos(t), Y, .305 + .28 * math.sin(t)), .0013, "chrome", 5)
        p.cyl((0, Y - .03, .305), (0, Y + .03, .305), .026, "steel", 18, bev=.004); y2 = y * .235
        p.tube([(-.16, y2, .955), (-.05, y2, .94), (-.02, y2, .49), (0, y2, .24), (.42, y2, .24)], .0115, "chrome", 12, .05); p.tube([(-.02, y2, .49), (.42, y2, .50), (.47, y2, .30), (.56, y2, .12)], .0115, "chrome", 12, .06); p.tube([(-.03, y2, .72), (.30, y2, .72), (.34, y2, .50)], .0105, "chrome", 12, .06)
        p.box((.15, y2, .735), (.27, .05, .022), "rubber", .009); p.cyl((-.16, y2, .955), (-.25, y2, .957), .016, "rubber", 14, bev=.003); p.castor((.40, y2, .25), y * .7, .075); p.box((.59, y * .125, .115), (.15, .17, .008), "steel", .003, Matrix.Rotation(-.28 if y > 0 else 1.2, 4, "Y")); p.box((.17, y2 + y * .012, .61), (.30, .003, .19), "enamel", .001)
    p.sheet(lambda u, v: (-.01 + .43 * u, (v - .5) * .47, .50 - .035 * math.sin(pi * v) + .004 * noise.noise(Vector((u * 12, v * 12, 0)))), 24, 24, "rubber", .004); p.sheet(lambda u, v: (-.025 - .05 * u * 1 - .03 * math.sin(pi * v), (v - .5) * .47, .54 + .37 * u), 20, 24, "rubber", .004)
    for a, b in (((.02, -.235, .26), (.38, .235, .48)), ((.02, .235, .26), (.38, -.235, .48))): p.cyl(a, b, .010, "chrome", 12)
    p.sheet(lambda u, v: (.06 + .05 * v + .02 * math.sin(u * 5), (u - .5) * .60, .535 + .10 * math.sin(pi * u) * (.4 + .6 * u)), 30, 4, "rubber", .004)
    return p.done(1, .6, [((.2, 0, .49), .20, 1), ((-.05, 0, .72), .16, .9)])

def syringe():
    """a finger-long injector with a glass barrel, for the skill tree drugs. Lies along x."""
    p = Prop("SM_AH_Syringe"); X = Matrix.Rotation(pi / 2, 4, "Y"); p.lathe([(.0075, 0), (.0075, .075), (.0068, .075), (.0068, .002), (0, .002)], "glass", X, 28); p.lathe([(0, .004), (.0064, .004), (.0064, .050), (0, .050)], "bulb", X, 24); p.lathe([(0, .050), (.0066, .050), (.0066, .058), (0, .058)], "rubber", X, 24); p.cyl((.058, 0, 0), (.105, 0, 0), .0028, "chrome", 10); p.lathe([(0, .105), (.0085, .105), (.0085, .109), (0, .109)], "chrome", X, 24)
    p.lathe([(.0085, -.004), (.0085, .010), (.0078, .010)], "chrome", X, 24); p.lathe([(.0165, .073), (.0165, .077), (.0075, .077), (.0075, .073), (.0165, .073)], "chrome", X, 24); p.lathe([(0, -.004), (.0085, -.004), (.003, -.014), (.0016, -.018), (0, -.018)], "chrome", X, 20); p.cyl((-.018, 0, 0), (-.058, 0, 0), .0006, "chrome", 8, r2=.0003)
    for k in range(7): p.box((.012 + k * .008, 0, .0076), (.0006, .004 if k % 2 else .007, .0003), "dark", 0)
    return p.done(.25, .1)

def anaesthesia_machine():
    """faces +y"""
    p = Prop("SM_AH_AnaesthesiaMachine"); W, D = .72, .70
    for x in (-1, 1):
        for y in (-1, 1): p.castor((x * .32, y * .30, .12), p.rng.uniform(0, 6), .045)
    p.box((0, 0, .14), (W, D, .05), "enamel", .012); p.box((0, -.12, .52), (W - .04, .26, .72), "enamel", .012)
    for k, z in enumerate((.26, .42, .58)): p.box((0, .02 + (.09 if k == 1 else 0), z), (W - .10, .05 + (.18 if k == 1 else 0), .145), "enamel", .006); p.box((0, .05 + (.18 if k == 1 else 0), z + .035), (.18, .012, .018), "chrome", .004)
    p.box((0, .02, .885), (W + .05, D - .02, .024), "steel", .006); p.box((0, -.17, 1.20), (W - .02, .18, .60), "enamel", .014)
    for k, (x, c) in enumerate(((-.20, 0), (-.06, 1), (.08, 0))):                                                                           # vaporisers
        p.cyl((x, -.02, .93), (x, -.02, 1.09), .052, "chrome", 28, bev=.006); p.cyl((x, -.02, 1.09), (x, -.02, 1.135), .058, "plastic", 28, bev=.006); p.box((x, -.02, 1.01), (.096, .10, .15), "steel", .006); p.box((x, .032, 1.055), (.092, .006, .036), ("red", "purple", "yellow")[k], .002); p.box((x, .033, .985), (.014, .006, .07), "glass", .002); p.cyl((x, -.02, 1.135), (x, -.02, 1.15), .030, "dark", 20)
    p.box((-.165, -.074, 1.365), (.27, .010, .235), "plaster", .003)                                                                              # flow meter tubes and gauges
    for k in range(4): p.cyl((-.25 + .055 * k, -.062, 1.275), (-.25 + .055 * k, -.062, 1.455), .009, "glass", 14); p.cyl((-.25 + .055 * k, -.07, 1.225), (-.25 + .055 * k, -.030, 1.225), .017, ("dark", "purple", "yellow", "plastic")[k], 14, bev=.003); p.cyl((-.25 + .055 * k, -.062, 1.30 + .03 * k), (-.25 + .055 * k, -.062, 1.308 + .03 * k), .006, "red", 10); [p.box((-.232 + .055 * k, -.0685, 1.285 + .014 * j), (.010 if j % 5 else .017, .001, .0014), "dark", 0) for j in range(12)]
    for k in range(3): M = Matrix.Translation((.10 + .085 * k, -.078, 1.43)) @ Matrix.Rotation(-pi / 2, 4, "X"); p.lathe([(0, .004), (.034, .004), (.036, .014), (.039, .014), (.039, -.01), (0, -.01)], "chrome", M, 32); p.box((.10 + .085 * k, -.066, 1.43), (.003, .002, .045), "dark", 0, Matrix.Rotation(.9 * k - .7, 4, "Y"))
    # the bellows in its glass jar, and the absorber
    p.cyl((.24, .08, .90), (.24, .08, 1.16), .075, "glass", 36); p.cyl((.24, .08, 1.16), (.24, .08, 1.18), .08, "plastic", 32, bev=.004); p.lathe([(0, 0)] + [(.060 if k % 2 else .048, .011 * k) for k in range(15)] + [(0, .16)], "rubber", Matrix.Translation((.24, .08, .905)), 28)
    p.cyl((-.42, .16, .62), (-.42, .16, .90), .072, "glass", 32); p.lathe([(0, 0), (.066, 0), (.066, .20), (0, .205)], "cloth", Matrix.Translation((-.42, .16, .63)), 24); p.cyl((-.42, .16, .90), (-.42, .16, .95), .08, "steel", 32, bev=.006); p.cyl((-.42, .16, .59), (-.42, .16, .62), .08, "steel", 32, bev=.006); p.box((-.36, .09, .92), (.10, .14, .03), "steel", .006)
    def hose(P, r=.0125, mat="rubber"):                                                                                                       # corrugated
        p.tube(P, r, mat, 10, .12); Q = [Vector(q) for q in P]
        for a, b in zip(Q, Q[1:]):
            n = max(1, int((b - a).length / .016)); d = (b - a).normalized()
            for k in range(n): c = a.lerp(b, (k + .5) / n); p.cyl(c - d * .0032, c + d * .0032, r * 1.28, mat, 10)
    for s in (0, 1): hose([(-.42 + .06 * s, .23, .92), (-.40 + .08 * s, .34, .96), (-.40 + .12 * s, .46, .70), (-.36 + .14 * s, .50, .30), (-.18 + .10 * s, .60, .03), (.10 + .03 * s, .72 + .03 * s, .02), (.36, .80, .02)])
    p.lathe([(.036, 0), (.040, .008), (.034, .030), (.016, .050), (.012, .075)], "rubber", Matrix.Translation((.42, .80, .035)) @ Matrix.Rotation(1.5, 4, "Y") @ Matrix.Scale(1.25, 4, (1, 0, 0)), 28)                                  # the mask, on the floor
    M = Matrix.Translation((.03, -.10, 1.66)) @ Matrix.Rotation(-.12, 4, "X"); R = M.to_3x3().to_4x4(); q = lambda *a: tuple(M @ Vector(a))                          # the monitor: an old tube
    p.box((.03, -.12, 1.51), (.20, .20, .03), "plastic", .006); p.box(q(0, -.03, 0), (.38, .30, .29), "plastic", .018, R, 3); p.box(q(-.035, .121, .01), (.27, .006, .21), "dark", .012, R); p.sheet(lambda u, v: q(-.035 + (u - .5) * .235, .122 + .010 * math.sin(pi * u) * math.sin(pi * v), .01 + (v - .5) * .175), 14, 12, "screen", .001)
    for k in range(4): p.cyl(q(.145, .118, .09 - .05 * k), q(.145, .136, .09 - .05 * k), .013, "dark", 16, bev=.003)
    for k in range(3): x = -.10 + .02 * k; p.tube([q(.12 - .06 * k, .125, -.125), q(.13 - .05 * k, .20, -.22), (.18 + .03 * k, .27, 1.0), (.32 + .02 * k, .30, .75), (.36 + .05 * k, .36, .40 + .07 * k)], .0022, "rubber", 6, .10)
    p.cyl((.10, -.33, .12), (.10, -.33, .82), .065, "steel", 28, bev=.02); p.cyl((-.10, -.33, .12), (-.10, -.33, .82), .065, "enamel", 28, bev=.02)
    return p.done(1, .4, [((.0, .24, .90), .20, .9), ((-.1, .13, .5), .16, .8)])

def light_box(on=True):
    """an x-ray viewer, on the wall at y = 0, facing +y. Centre is the origin"""
    p = Prop("SM_AH_XRayLightBox" if on else "SM_AH_XRayLightBox_Dead"); p.box((0, .035, 0), (.96, .07, .52), "enamel", .006); p.box((0, .071, .005), (.90, .004, .45), "panel" if on else "plastic", .001)
    if on:                                                                # films are 35 x 43 cm, clipped at the top. UV of each film is 0-1 over the sheet (see film_uv)
        for k, x in enumerate((-.21, .205)): p.box((x, .0745 + .0006 * k, .012), (.35, .0006, .43), "film", 0); p.box((0, .076, .235), (.92, .014, .022), "steel", .003); p.box((0, .073, .005), (.006, .006, .45), "steel", .001)
    p.box((.42, .073, -.245), (.03, .006, .018), "dark", .002); return p.done(.5, .5)

def ceiling_light():
    """a fluorescent fitting in the ceiling grid, 120 x 60, z = 0 is the ceiling face"""
    p = Prop("SM_AH_CeilingLight"); W, D = 1.19, .59
    for x in (-1, 1): p.box((x * (W / 2 - .012), 0, .02), (.024, D, .06), "enamel", .002)
    for y in (-1, 1): p.box((0, y * (D / 2 - .012), .02), (W, .024, .06), "enamel", .002)
    p.box((0, 0, .052), (W, D, .004), "enamel", 0)
    for y in (-.14, .14): p.cyl((-.54, y, .012), (.54, y, .012), .013, "bulb", 16); [p.box((s * .555, y, .014), (.028, .032, .036), "plastic", .003) for s in (-1, 1)]
    for k in range(1, 12): p.box((-W / 2 + k * W / 12, 0, -.004), (.0015, D - .05, .022), "chrome", 0)
    return p.done(.8, .4)

def tile_wall(name, W=2.0, H=2.1, holes=(), loose=.02, seed=1, bloods=()):
    """real tiles with grout behind and plaster where they've come off. Wall face at y = 0, facing +y; from x = 0 to W"""
    p = Prop(name, seed); t = .15; nx, nz = int(round(W / t)), int(round(H / t)); tx, tz = W / nx, H / nz; r = p.rng; p.box((W / 2, -.012, H / 2), (W, .012, H), "grout", 0, cuts=26)
    # what they were stuck on with: a bed of mortar for each, with the trowel's ridges in it. Some of it came away with its tile
    def bed(x, z):
        a, s, whole = r.choice((0, pi / 2)) + r.gauss(0, .16), r.uniform(0, 9), r.uniform(-.22, .30)
        def f(u, v):
            X, Z = x + (u - .5) * (tx - .001), z + (v - .5) * (tz - .001); q = noise.fractal(Vector((X * 13, Z * 13, seed + s)), .8, 2, 6) + whole; e = min(u, v, 1 - u, 1 - v)
            up = min(max((q + .06) / .07, 0), 1) * min(1, .35 + e / .06); ridge = .5 + .5 * math.sin((X * math.cos(a) + Z * math.sin(a)) * 2 * pi / .0125 + .6 * noise.noise(Vector((X * 9, Z * 9, s))))
            return (X, -.0072 + up * (.0032 + .0022 * ridge + .0008 * noise.noise(Vector((X * 160, Z * 160, s)))), Z)
        p.sheet(f, 40, 40, "plaster", .0004)
    b = bmesh.new()
    for i in range(nx):
        for j in range(nz):
            x, z = (i + .5) * tx, (j + .5) * tz; d = min([math.hypot((x - a) * 1.0, (z - c)) / rr + .22 * noise.noise(Vector((x * 6, z * 6, seed))) for a, c, rr in holes] or [9])
            if d < .85 or r.random() < loose * .4: bed(x, z); continue
            q = bmesh.new(); bmesh.ops.create_cube(q, size=1); bmesh.ops.scale(q, vec=(tx - .003, .008, tz - .003), verts=q.verts); bmesh.ops.bevel(q, geom=[e for e in q.edges if all(v.co.y > 0 for v in e.verts)], offset=.0016, segments=2, affect="EDGES", profile=.6)
            broke = d < 1.12 or r.random() < loose
            if broke: bed(x, z); n = Vector((r.uniform(-1, 1), 0, r.uniform(-1, 1))).normalized(); bmesh.ops.bisect_plane(q, geom=q.verts[:] + q.edges[:] + q.faces[:], plane_co=n * r.uniform(-.02, .05), plane_no=n + Vector((0, .25, 0)), clear_outer=True); bmesh.ops.holes_fill(q, edges=q.edges[:])
            M = Matrix.Translation((x, .000 + r.uniform(-.0006, .0006) + (.003 if broke else 0), z)) @ Matrix.Rotation(r.gauss(0, .004), 4, "X") @ Matrix.Rotation(r.gauss(0, .004), 4, "Z") @ Matrix.Rotation(r.gauss(0, .05 if broke else .002), 4, "Y"); bmesh.ops.transform(q, matrix=M, verts=q.verts); m = bpy.data.meshes.new("t"); q.to_mesh(m); q.free(); b.from_mesh(m); bpy.data.meshes.remove(m)
    p._take(b, "tile"); return p.done(.75, 0, bloods)

def plaster_wall(name, W=2.0, H=1.1, seed=1):
    """above the tiles: painted plaster that's coming away in sheets. Same placing as tile_wall"""
    p = Prop(name, seed); nx, nz = 90, 50
    def peel(x, z): return noise.fractal(Vector((x * 1.7 + seed * 5, z * 2.1, seed)), .9, 2, 6) + .10
    def f(u, v): x, z = u * W, v * H; h = peel(x, z); k = min(max((h - .16) / .03, 0), 1); return (x, .004 - .006 * k + .0012 * noise.noise(Vector((x * 30, z * 30, seed))) + (.010 * math.exp(-((h - .15) / .012) ** 2) if h < .17 else 0), z)
    p.sheet(f, nx, nz, "plaster", .002); return p.done(.7, 0)

def tile_floor(name, W=2.0, seed=1, drain=False, gone=(), bloods=()):
    """square quarry tiles, z = 0 is the top; from (0, 0) to (W, W)"""
    p = Prop(name, seed); n = 10; t = W / n; r = p.rng; p.box((W / 2, W / 2, -.012), (W, W, .012), "grout", 0, cuts=30); b = bmesh.new()
    for i in range(n):
        for j in range(n):
            x, y = (i + .5) * t, (j + .5) * t; d = min([math.hypot(x - a, y - c) / rr + .2 * noise.noise(Vector((x * 5, y * 5, seed))) for a, c, rr in gone] or [9])
            if d < .8 or (drain and math.hypot(x - W / 2 - .001, y - W / 2 - .001) < .17): continue
            q = bmesh.new(); bmesh.ops.create_cube(q, size=1); bmesh.ops.scale(q, vec=(t - .005, t - .005, .010), verts=q.verts); bmesh.ops.bevel(q, geom=[e for e in q.edges if all(v.co.z > 0 for v in e.verts)], offset=.002, segments=2, affect="EDGES"); 
            if d < 1.05 or r.random() < .05:
                a = r.uniform(0, 6); nn = Vector((math.cos(a), math.sin(a), 0)); geo = q.verts[:] + q.edges[:] + q.faces[:]; bmesh.ops.bisect_plane(q, geom=geo, plane_co=nn * r.uniform(-.03, .05), plane_no=nn, clear_outer=True); bmesh.ops.holes_fill(q, edges=q.edges[:])
            bmesh.ops.transform(q, matrix=Matrix.Translation((x, y, -.005 + r.uniform(-.0008, .0008))) @ Matrix.Rotation(r.gauss(0, .003), 4, "X") @ Matrix.Rotation(r.gauss(0, .003), 4, "Y"), verts=q.verts); m = bpy.data.meshes.new("t"); q.to_mesh(m); q.free(); b.from_mesh(m); bpy.data.meshes.remove(m)
    p._take(b, "floor")
    if drain:
        c = W / 2; p.box((c, c, -.022), (.40, .40, .02), "dark", 0); p.box((c, c + .17, -.004), (.40, .06, .012), "grout", 0); p.box((c, c - .17, -.004), (.40, .06, .012), "grout", 0); p.box((c + .17, c, -.004), (.06, .28, .012), "grout", 0); p.box((c - .17, c, -.004), (.06, .28, .012), "grout", 0)
        for k in range(12): p.box((c - .132 + .024 * k, c, -.003), (.010, .28, .010), "steel", .002)
        p.box((c, c + .137, -.002), (.29, .012, .012), "steel", .002); p.box((c, c - .137, -.002), (.29, .012, .012), "steel", .002)
    return p.done(.8, .6 if drain else 0, bloods)

def ceiling(name, W, D, lights, out, sag, cables, seed, duct=.225):
    """a whole room's ceiling of about 60 cm panels, with what's above it. z = 0 is the face, from (0, 0) to (W, D). lights/out/sag: panels (i, j)"""
    p = Prop(name, seed); r = p.rng; n, m = round(W / .6), round(D / .6); c, e = W / n, D / m; out = set(out) | set(lights)
    for k in range(m + 1): p.box((W / 2, k * e, .004), (W, .024, .004), "enamel"); p.box((W / 2, k * e, .022), (W, .003, .032), "enamel")
    for k in range(n + 1): p.box((k * c, D / 2, .0045), (.024, D, .004), "enamel"); p.box((k * c, D / 2, .022), (.003, D, .032), "enamel")
    for i in range(0, n + 1, 2):
        for j in range(0, m + 1, 2): p.cyl((i * c, j * e, .03), (i * c + r.uniform(-.02, .02), j * e, .62), .0016, "steel", 5)                    # hanger wires
    for i in range(n):
        for j in range(m):
            if (i, j) in out: continue
            x, y = (i + .5) * c, (j + .5) * e; s = (i, j) in sag; ph = r.uniform(0, 9); a = r.uniform(.95, 1.3); near = min(math.hypot(i - q, j - w) for q, w in out | {(99, 99)})
            M = Matrix.Translation((x, y, .008)) if not s else Matrix.Translation((x - c / 2 + .01, y, .008)) @ Matrix.Rotation(a, 4, "Y") @ Matrix.Translation((c / 2, 0, 0)); d = .004 + (.030 if near < 1.5 else .008) * r.random()
            p.sheet(lambda u, v: M @ Vector(((u - .5) * (c - .012), (v - .5) * (e - .012), -(d if not s else .05) * math.sin(pi * u) * math.sin(pi * v) + .001 * noise.noise(Vector((u * 40, v * 40, ph))))), 12, 12, "plaster", .012)
    X = W * duct; p.box((W / 2, D / 2, .68), (W, D, .10), "grout", 0, cuts=12); p.box((X, D / 2, .40), (.42, D, .30), "steel", .004); [p.box((X, .6 + 1.2 * k, .40), (.45, .03, .33), "steel", .003) for k in range(int(D / 1.2))]          # slab, duct
    p.cyl((W * .517, 0, .46), (W * .517, D, .46), .055, "steel", 18); p.cyl((W * .517 + .25, 0, .50), (W * .517 + .25, D, .50), .028, "enamel", 14); T = W * .867; p.box((T, D / 2, .30), (.20, D, .008), "steel", .002)
    def cable(a, b, droop, rr=.006, mat="rubber"): a, b = Vector(a), Vector(b); p.tube([a.lerp(b, t) - Vector((0, 0, droop * 4 * t * (1 - t))) + Vector((.03 * math.sin(t * 9), .03 * math.sin(t * 7 + 1), 0)) for t in lin(0, 1, 22)], rr, mat, 7, 0)
    for k in range(5): cable((T - .07 + .03 * k, 0, .315), (T - .07 + .03 * k, D, .315), .05 + .02 * k, .005)
    for a, b, d in cables: cable(a, b, d, .0065); cable((a[0] + .04, a[1], a[2]), (b[0], b[1] - .06, b[2]), d * .8, .004, "yellow")
    return p.done(1., .75)

def ceiling_theatre(): return ceiling("SM_AH_Ceiling_Theatre", 6, 6, {(2, 7), (3, 7), (6, 2), (7, 2)}, {(0, 2), (1, 2), (1, 3), (4, 8), (5, 8), (5, 9), (8, 5), (9, 5), (9, 6), (0, 6), (4, 0), (8, 1)}, {(1, 4), (6, 8), (8, 4)}, (((5.2, 3.0, .32), (4.4, 5.1, .35), .62), ((3.35, 5.0, .48), (2.4, 5.4, .30), .55), ((1.2, 1.2, .26), (.4, 2.1, .30), .50), ((5.2, 3.1, .32), (5.6, 3.9, .34), .70)), 9)
def ceiling_scrub(): return ceiling("SM_AH_Ceiling_Scrub", 4, 4, {(2, 3), (3, 3)}, {(5, 5), (5, 6), (0, 1)}, {(4, 5)}, (((3.4, 2.6, .32), (3.1, 3.7, .34), .60), ((.3, .3, .30), (.5, 1.4, .30), .5)), 21)
def ceiling_ward(): return ceiling("SM_AH_Ceiling_Ward", 10, 8, {(3, 6), (4, 6), (12, 6), (13, 6), (8, 2), (9, 2), (8, 10), (9, 10)}, {(1, 1), (2, 1), (2, 2), (5, 5), (6, 5), (5, 4), (6, 4), (7, 5), (6, 6), (10, 11), (11, 11), (11, 12), (15, 3), (15, 4), (14, 3), (0, 9), (12, 0), (7, 12)}, {(3, 2), (7, 4), (4, 5), (10, 12), (14, 4), (1, 9)}, (((3.4, 2.9, .32), (4.2, 3.4, .30), .95), ((3.2, 3.2, .3), (3.9, 2.6, .3), .75), ((8.7, 2.0, .32), (9.4, 2.4, .30), .60), ((1.3, .7, .3), (1.6, 1.6, .3), .55), ((6.6, 6.9, .32), (7.1, 7.6, .3), .62)), 33, .30)

def ceiling_corridor(): return ceiling("SM_AH_Ceiling_Corridor", 2, 12, {(1, 15), (1, 4)}, {(0, 2), (0, 3), (2, 8), (1, 8), (2, 9), (0, 12), (2, 16), (2, 17), (1, 18)}, {(2, 6), (0, 13), (0, 17)}, (((1.6, 5.2, .32), (.5, 5.6, .30), .85), ((.4, 7.4, .3), (1.5, 8.0, .3), .55), ((1.6, 1.6, .3), (1.1, 2.4, .3), .65)), 47, .30)

def wall_strip():
    """a small fluorescent over a mirror. Wall at y = 0, facing +y; the tube is the origin's height"""
    p = Prop("SM_AH_WallStrip"); p.box((0, .022, 0), (.66, .044, .07), "enamel", .006); p.cyl((-.28, .062, 0), (.28, .062, 0), .013, "bulb", 18)
    for s in (-1, 1): p.box((s * .295, .058, 0), (.03, .05, .036), "plastic", .004)
    p.tube([(.30, .02, .035), (.30, .02, .30), (.31, .012, .62)], .006, "plastic", 8, .02); return p.done(1., .6)

def debris(name, seed):
    """what came down with the ceiling: broken 15 mm panel, a bent T-bar, crumbs, curls of paint, dust. About 1.3 m across"""
    p = Prop(name, seed); r = p.rng
    def shard(cx, cy, z, size, tilt):
        n = r.randint(5, 7); A = sorted(r.uniform(0, 2 * pi) for _ in range(n)); P = [(size * r.uniform(.6, 1) * math.cos(a), size * r.uniform(.6, 1) * math.sin(a)) for a in A]; J = [(r.uniform(-.004, .004), r.uniform(-.004, .004)) for _ in P]; O = range(n) if max(b - a for a, b in zip(A, A[1:] + [A[0] + 2 * pi])) < pi else convex_hull_2d(P); n = len(O)  # (all to one side, it would cross itself)
        b = bmesh.new(); lo = [b.verts.new((*P[i], 0)) for i in O]; hi = [b.verts.new((P[i][0] + J[i][0], P[i][1] + J[i][1], .015)) for i in O]; b.faces.new(hi); b.faces.new(lo[::-1])
        for k in range(n): b.faces.new((lo[k], lo[(k + 1) % n], hi[(k + 1) % n], hi[k]))
        bmesh.ops.recalc_face_normals(b, faces=b.faces[:]); bmesh.ops.bevel(b, geom=b.edges[:], offset=.0018, segments=1, affect="EDGES"); p._take(b, "plaster", Matrix.Translation((cx, cy, z)) @ Matrix.Rotation(r.uniform(0, 6), 4, "Z") @ Matrix.Rotation(tilt, 4, "X"))
    h = lambda x, y: .075 * math.exp(-(x * x + y * y) / .09)
    def dust(u, v):                                                       # it goes down through the floor where it runs out, so its edge is wherever that happens to be
        x, y = (u - .5) * 1.7, (v - .5) * 1.7; q = math.hypot(x, y) / (.50 + .20 * noise.noise(Vector((x * 1.6, y * 1.6, seed)))); n = noise.fractal(Vector((x * 5, y * 5, seed + 3)), .75, 2.1, 7)
        return (x, y, max(-.004, h(x, y) * .8 + .0125 * (1 - q) + .0065 * n + .0012 * noise.noise(Vector((x * 90, y * 90, seed)))))
    p.sheet(dust, 150, 150, "plaster", .0004)
    for k in range(9): q, a = r.uniform(0, .42), r.uniform(0, 6.28); x, y = q * math.cos(a), q * math.sin(a); shard(x, y, h(x, y) + .004 + .010 * r.random(), r.uniform(.10, .26), r.gauss(0, .16))
    for k in range(150):
        q, a, s = abs(r.gauss(0, .34)), r.uniform(0, 6.28), .004 + .022 * r.random() ** 2.4; x, y = q * math.cos(a), q * math.sin(a); b = bmesh.new(); bmesh.ops.create_icosphere(b, subdivisions=1, radius=s)
        for v in b.verts: v.co *= r.uniform(.65, 1.15); v.co.z *= .6
        p._take(b, "plaster", Matrix.Translation((x, y, h(x, y) + s * .35)), smooth=False)
    for k in range(46):                                                   # paint, curled as it dried
        q, a, L, w, cu = abs(r.gauss(0, .5)), r.uniform(0, 6.28), r.uniform(.02, .07), r.uniform(.012, .035), r.uniform(.6, 2.2); x, y = q * math.cos(a), q * math.sin(a); T = Matrix.Translation((x, y, h(x, y) + .003)) @ Matrix.Rotation(r.uniform(0, 6), 4, "Z"); R = L / cu
        p.sheet(lambda u, v: T @ Vector((R * math.sin((u - .5) * cu), (v - .5) * w, R * (1 - math.cos((u - .5) * cu)))), 8, 2, "enamel", .0006)
    if seed != 3: a = r.uniform(0, 3); d = Vector((math.cos(a), math.sin(a), 0)); p.tube([-d * .55 + Vector((0, 0, .02)), Vector((0, 0, .10)), d * .30 + Vector((.05, .03, .05)), d * .62 + Vector((0, .05, .012))], .009, "enamel", 4, .10)
    return p.done(.55, .3)

def whiteboard():
    """the swab count, on the wall at y = 0, facing +y. 90 x 60, centre is the origin. The writing is a texture on "board" (UV 0-1)"""
    p = Prop("SM_AH_SwabBoard"); W, H = .90, .60; p.box((0, .010, 0), (W, .012, H), "board", 0)
    for z in (-1, 1): p.box((0, .012, z * H / 2), (W + .03, .022, .018), "steel", .003)
    for x in (-1, 1): p.box((x * W / 2, .012, 0), (.018, .022, H + .02), "steel", .003)
    p.box((0, .045, -H / 2 - .008), (W * .55, .055, .006), "steel", .002); p.cyl((-.12, .05, -H / 2 + .003), (.01, .046, -H / 2 + .003), .007, "dark", 12); p.cyl((.10, .055, -H / 2 + .003), (.22, .05, -H / 2 + .003), .007, "red", 12); return p.done(.6, .5)

def services_panel():
    """gases and sockets, with the clock over it. Wall at y = 0, facing +y; centre of the panel is the origin"""
    p = Prop("SM_AH_WallServices"); p.box((0, .02, 0), (.62, .04, .30), "enamel", .005)
    for k, (x, m) in enumerate(((-.23, "plaster"), (-.11, "dark"), (.01, "yellow"))): p.cyl((x, .04, .05), (x, .056, .05), .038, m, 28, bev=.003); p.cyl((x, .05, .05), (x, .082, .05), .017, "chrome", 20, bev=.003); p.box((x, .0405, -.02), (.07, .002, .018), "plastic", 0)
    for x in (.13, .235):
        for z in (.06, -.06): p.box((x, .043, z), (.088, .010, .088), "plastic", .004); [p.box((x + a, .0485, z + b), (.0065 if b < 0 else .004, .002, .004 if b < 0 else .009), "dark", 0) for a, b in ((0, .018), (-.012, -.010), (.012, -.010))]; p.box((x + .028, .0495, z + .026), (.012, .006, .018), "plastic", .002)
    p.tube([(-.11, .085, .05), (-.11, .16, .03), (-.10, .20, -.20), (-.02, .24, -.75), (.10, .42, -1.32), (.45, .60, -1.385), (.80, .62, -1.385)], .009, "rubber", 10, .14)
    C = Matrix.Translation((.05, .03, .85)) @ Matrix.Rotation(-pi / 2, 4, "X"); p.lathe([(0, .012), (.135, .012), (.142, .022), (.152, .022), (.155, -.004), (.150, -.03), (0, -.03)], "enamel", C, 56); q = lambda r_, a, z=.0135: C @ Vector((r_ * math.sin(a), r_ * math.cos(a) * -1, z))
    for k in range(12): a = k * pi / 6; p.cyl(q(.112 if k % 3 else .104, a), q(.126, a), .0022 if k % 3 else .0032, "dark", 6)
    for L, a, w in ((.066, 3.85, .0035), (.100, 2.35, .0024)): p.cyl(q(-.015, a, .016), q(L, a, .016), w, "dark", 6)
    return p.done(1., .5)

def skirting():
    """2 m of coved skirting and the capping strip over the tiles. Placed like tile_wall"""
    p = Prop("SM_AH_CovedSkirting"); R = .025; prof = [(0.0045, .10), (.0125, .097), (.0125, R + .003)] + [(.0125 + R - R * math.cos(t), R + .003 - R * math.sin(t)) for t in lin(0, pi / 2, 8)] + [(.0125 + R + .012, .001)]
    for k in range(14): x0, x1 = k * 2 / 14 + .001, (k + 1) * 2 / 14 - .001; p.sheet(lambda u, v: (x0 + (x1 - x0) * u, *(lambda t, i: (prof[i][0] + (prof[min(i + 1, len(prof) - 1)][0] - prof[i][0]) * (t - i), prof[i][1] + (prof[min(i + 1, len(prof) - 1)][1] - prof[i][1]) * (t - i)))(v * (len(prof) - 1), min(int(v * (len(prof) - 1)), len(prof) - 2))), 1, 22, "tile", .002)
    p.box((1, .006, 2.103), (2.0, .016, .018), "tile", .005); return p.done(.35, 0)

def strap_on_floor():
    p = Prop("SM_AH_CutStrap"); w = .05
    def f(u, v): t = u * 5.2; x, y = .20 * math.cos(t * .8) * (1 - u * .3) + .1 * u, .14 * math.sin(t); d = Vector((-math.sin(t), math.cos(t), 0)); return Vector((x, y, .004 + .020 * abs(math.sin(t * 1.3)) + (v - .5) * w * .5 * math.sin(t * 1.7 + .4))) + Vector((-d.y, d.x, 0)) * (v - .5) * w
    p.sheet(f, 60, 3, "leather", .0035); e = Vector(f(0, .5)); p.tube([e + Vector((a, b, .006)) for a, b in ((-.03, -.022), (.03, -.022), (.03, .022), (-.03, .022))], .003, "chrome", 8, .006, True); return p.done(.3, .1)

def swing_door():
    """one leaf of a theatre door, 0.85 x 2.10. Hinge edge at x = 0, bottom at z = 0, 4.5 cm thick round y = 0"""
    p = Prop("SM_AH_SwingDoor"); W, H, T = .85, 2.10, .045; wx, wz, ww, wh = .50, 1.50, .26, .56
    for c, d in (((W / 2, 0, (wz - wh / 2) / 2), (W, T, wz - wh / 2)), ((W / 2, 0, (H + wz + wh / 2) / 2), (W, T, H - wz - wh / 2)), (((wx - ww / 2) / 2, 0, wz), (wx - ww / 2, T, wh)), (((W + wx + ww / 2) / 2, 0, wz), (W - wx - ww / 2, T, wh))): p.box(c, d, "enamel", 0, cuts=7)
    for y in (-1, 1):
        for a, b in (((wx - ww / 2, wz), (.018, wh + .036)), ((wx + ww / 2, wz), (.018, wh + .036)), ((wx, wz - wh / 2), (ww + .036, .018)), ((wx, wz + wh / 2), (ww + .036, .018))): p.box((a[0], y * (T / 2 + .003), a[1]), (b[0], .008, b[1]), "steel", .002)
        p.box((W / 2, y * (T / 2 + .001), .17), (W - .03, .002, .30), "steel", 0, cuts=6); p.box((W - .10, y * (T / 2 + .001), 1.08), (.11, .002, .40), "steel", 0, cuts=4)
        p.box((W / 2 + .02, y * (T / 2 + .001), .80), (W - .08, .003, .12), "rubber", .001)
    p.box((wx, 0, wz), (ww, .006, wh), "glass", 0)
    return p.done(.9, .5, [((.72, .03, 1.12), .20, 1), ((.72, .03, .75), .14, .9), ((.55, .03, 1.45), .13, .8)])

def door_frame():
    """a double doorway in a 2 m stretch of wall, 3.2 m high: opening 1.72 x 2.12. Placed like tile_wall"""
    p = Prop("SM_AH_DoorFrameDouble"); T = .16
    for x in (.07, 1.93): p.box((x, -T / 2 + .012, 1.06), (.14, T, 2.12), "enamel", .004, cuts=5)
    p.box((1, -T / 2 + .012, 2.16), (2.0, T, .08), "enamel", .004); p.box((1, -T / 2, 2.70), (2.0, T - .02, 1.0), "plaster", 0, cuts=8)
    p.box((1, .016, 2.16), (2.0, .012, .10), "steel", .003); p.box((1, -T / 2, .003), (1.72, T + .02, .006), "steel", .002); return p.done(1, .6)

def blast_door():
    """the leaf of a drop door, 1.84 x 2.30 and 14 cm thick. Steel on steel, and it comes down on an edge. Origin: middle of the bottom edge"""
    p = Prop("SM_AH_BlastDoor"); W, H, T = 1.84, 2.30, .14
    p.box((0, 0, H / 2 + .05), (W, T * .52, H - .10), "enamel", 0, cuts=9)
    for y in (-1, 1):
        for z, h in ((.29, .10), (.86, .085), (1.43, .085), (2.0, .085), (2.26, .08)): p.box((0, y * T * .37, z), (W - .02, T * .26, h), "steel", .008, cuts=0)
        for x in (-W / 2 + .06, -W / 6, W / 6, W / 2 - .06): p.box((x, y * T * .34, H / 2 + .12), (.085, T * .20, H - .28), "enamel", .006)
        for z in (.29, .86, 1.43, 2.0):
            for k in range(9): p.bolt((-W / 2 + .08 + k * (W - .16) / 8, y * T * .50, z), (0, y, 0), .013)
        # stripes, chipped by everything that's gone under it
        n = 13; w = W / n
        for k in range(n): p.sheet(lambda u, v, k=k: Vector((-W / 2 + .012 + (k + u) * (W - .024) / n + (v - .5) * .085, y * (T * .268), .115 + .115 * v)), 4, 4, "yellow" if k % 2 else "dark", .0016)
        p.box((0, y * T * .275, .105), (W - .01, .008, .018), "steel", .002)
    # the edge: a wedge, not a flat
    b = bmesh.new(); M = 40; A = []
    for k in range(M + 1):
        x = -W / 2 + W * k / M; d = .010 * abs(noise.noise(Vector((x * 9, 1, 0)))) + .004 * noise.noise(Vector((x * 40, 2, 0))); A.append([b.verts.new(q) for q in ((x, -T * .40, .11), (x, -T * .40, .072), (x, -.012, .004 + d), (x, .012, .004 + d), (x, T * .40, .072), (x, T * .40, .11))])
    for a, c in zip(A, A[1:]):
        for k in range(6): b.faces.new((a[k], a[(k + 1) % 6], c[(k + 1) % 6], c[k]))
    b.faces.new(A[0][::-1]); b.faces.new(A[-1]); p._take(b, "steel")
    p.box((0, 0, 1.72), (.44, T * .56, .20), "dark", .01); p.box((0, 0, 1.72), (.36, T * .60, .12), "glass", 0)
    for x in (-1, 1): p.box((x * (W / 2 + .02), 0, H / 2 + .06), (.05, .05, H - .16), "steel", .006)
    return p.done(1.1, 1.0, [((.30, .06, .06), .34, 1), ((-.25, -.06, .10), .26, 1), ((.05, .07, .30), .22, .8)])

def blast_frame():
    """what it runs in: 2 m of wall, 3.2 m high, opening 1.72 x 2.15. Origin on the floor in the middle of the doorway, both faces alike"""
    p = Prop("SM_AH_BlastDoorFrame"); D = .36
    for x in (-1, 1):
        p.box((x * .93, 0, 1.075), (.14, D, 2.15), "enamel", .006, cuts=6)
        for y in (-1, 1): p.box((x * .905, y * .115, 1.075), (.12, .05, 2.15), "steel", .008); p.box((x * .93, y * (D / 2 + .006), 1.075), (.17, .014, 2.15), "steel", .003)
        for y in (-1, 1):
            for k in range(8): p.bolt((x * .93, y * (D / 2 + .012), .16 + k * .27), (0, y, 0), .012)
            p.tube([(x * .72, y * (D / 2 + .05), 2.62), (x * .72, y * (D / 2 + .05), 2.30), (x * .95, y * (D / 2 + .05), 2.18), (x * .95, y * (D / 2 + .05), 1.50)], .012, "dark", 10, .07)
    for y in (-1, 1):
        p.box((0, y * (D / 2 - .05), 2.675), (2.0, .10, 1.05), "enamel", .006, cuts=8); p.box((0, y * (D / 2 + .008), 2.20), (2.0, .018, .13), "steel", .004); n = 15
        for k in range(n): p.sheet(lambda u, v, k=k: Vector((-.98 + (k + u) * 1.96 / n + (v - .5) * .07, y * (D / 2 + .0195), 2.15 + .10 * v)), 3, 3, "yellow" if k % 2 else "dark", .0015)
        p.box((0, y * (D / 2 + .07), 2.72), (1.10, .13, .42), "steel", .012)                                  # motor housing, with slots
        for k in range(9): p.box((-.36 + k * .06, y * (D / 2 + .136), 2.72), (.022, .006, .26), "dark", .001)
        p.cyl((.36, y * (D / 2 + .10), 2.72), (.36, y * (D / 2 + .19), 2.72), .10, "steel", 28, bev=.006); p.cyl((.36, y * (D / 2 + .19), 2.72), (.36, y * (D / 2 + .215), 2.72), .035, "chrome", 16, bev=.003)
        for k in range(10): p.tube([(-.62 + .012 * math.cos(t) * (1 if k % 2 else .35), y * (D / 2 + .05) + .012 * math.cos(t) * (.35 if k % 2 else 1), 2.92 - k * .052 + .034 * math.sin(t)) for t in lin(0, 2 * pi, 13)[:-1]], .0045, "steel", 6, 0, True)
        p.cyl((0, y * (D / 2 + .02), 2.42), (0, y * (D / 2 + .075), 2.42), .055, "dark", 20, bev=.004)
    for z in (.003,): p.box((0, 0, z), (1.72, D + .06, .006), "steel", .002)
    for y in (-.07, .07): p.box((0, y, .008), (1.70, .02, .008), "dark", 0)
    return p.done(1.1, .9, [((.35, .10, .02), .30, .9)])

def blast_panel():
    """the box on the wall that drops it. Wall at y = 0, facing +y; the button is the origin"""
    p = Prop("SM_AH_BlastPanel"); p.box((0, .045, 0), (.24, .09, .34), "yellow", .010); p.box((0, .0915, .115), (.18, .003, .05), "dark", .001)
    p.cyl((0, .09, 0), (0, .100, 0), .072, "dark", 30, bev=.003); p.cyl((0, .10, 0), (0, .128, 0), .026, "steel", 20); p.lathe([(0, .042), (.030, .040), (.046, .030), (.050, .018), (.047, .010), (0, .010)], "red", Matrix.Translation((0, .115, 0)) @ Matrix.Rotation(-pi / 2, 4, "X"), 40)
    for a in range(4): t = pi / 4 + a * pi / 2; p.tube([(.085 * math.cos(t), .09, .085 * math.sin(t)), (.085 * math.cos(t), .15, .085 * math.sin(t)), (.055 * math.cos(t), .185, .055 * math.sin(t))], .005, "steel", 8, .02)
    p.tube([(.060 * math.cos(t), .185, .060 * math.sin(t)) for t in lin(0, 2 * pi, 25)[:-1]], .005, "steel", 8, 0, True)
    for x in (-.09, .09):
        for z in (-.145, .145): p.bolt((x, .09, z), (0, 1, 0), .008)
    p.cyl((0, .045, .16), (0, .045, .215), .02, "dark", 14); p.tube([(0, .045, .20), (0, .045, 1.05)], .016, "steel", 12)
    for z in (.42, .82): p.box((0, .03, z), (.075, .06, .028), "steel", .003)
    return p.done(1., .8, [((.02, .11, -.06), .10, .9)])

ALL = dict(ceiling_corridor=ceiling_corridor, blastdoor=blast_door, blastframe=blast_frame, blastpanel=blast_panel, table=operating_table, lamp=surgical_lamp, trolley=instrument_trolley, iv=iv_stand, bed=hospital_bed, bed_bloody=lambda: hospital_bed("SM_AH_HospitalBed_Bloody", 1), bed_bare=lambda: hospital_bed("SM_AH_HospitalBed_Bare", 2), cabinet=bedside_cabinet, curtain=privacy_curtain, curtain_torn=lambda: privacy_curtain("SM_AH_PrivacyCurtain_Torn", 2.2, True), sink=scrub_sink, mirror=wall_mirror, wheelchair=wheelchair, syringe=syringe, anaesthesia=anaesthesia_machine, lightbox=light_box, lightbox_dead=lambda: light_box(False), board=whiteboard, services=services_panel, skirting=skirting, strip=wall_strip, debris_a=lambda: debris('SM_AH_CeilingDebris_A', 1), debris_b=lambda: debris('SM_AH_CeilingDebris_B', 2), debris_c=lambda: debris('SM_AH_CeilingDebris_C', 3), trolley_empty=lambda: instrument_trolley(False), ceiling_theatre=ceiling_theatre, ceiling_scrub=ceiling_scrub, ceiling_ward=ceiling_ward, strap_floor=strap_on_floor, ceilinglight=ceiling_light, door=swing_door, doorframe=door_frame,
    tiles_a=lambda: tile_wall("SM_AH_TileWall_A", holes=((.5, .25, .22),), seed=1), tiles_b=lambda: tile_wall("SM_AH_TileWall_B", holes=((1.35, 1.35, .42), (1.7, .2, .25)), loose=.04, seed=2), tiles_c=lambda: tile_wall("SM_AH_TileWall_C", loose=.012, seed=3), tiles_blood=lambda: tile_wall("SM_AH_TileWall_Blood", holes=((1.9, 1.9, .2),), seed=4), tiles_1m=lambda: tile_wall("SM_AH_TileWall_1m", W=1.0, holes=((.8, 1.8, .2),), seed=5),
    plaster_a=lambda: plaster_wall("SM_AH_PlasterWall_A", seed=1), plaster_b=lambda: plaster_wall("SM_AH_PlasterWall_B", seed=2), plaster_1m=lambda: plaster_wall("SM_AH_PlasterWall_1m", W=1.0, seed=3),
    floor_a=lambda: tile_floor("SM_AH_TileFloor_A", seed=1), floor_b=lambda: tile_floor("SM_AH_TileFloor_B", seed=2, gone=((.4, 1.5, .35),)), floor_drain=lambda: tile_floor("SM_AH_TileFloor_Drain", seed=3, drain=True))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hospital_props_two as TWO
ALL.update(TWO.make(sys.modules[__name__]))
def build(names=None):
    bpy.ops.wm.read_factory_settings(use_empty=True); return {k: ALL[k]() for k in (names or ALL)}
if __name__ == "__main__":
    out = sys.argv[1]; os.makedirs(out, exist_ok=True)
    for k, ob in build(sys.argv[2:]).items():
        tris = sum(len(p.vertices) - 2 for p in ob.data.polygons); d = ob.dimensions; print("%-28s %7d tris  %.2f x %.2f x %.2f m" % (ob.name, tris, *d), flush=True)
        used = {p.material_index for p in ob.data.polygons}
        bpy.ops.object.select_all(action="DESELECT"); ob.select_set(True); bpy.context.view_layer.objects.active = ob; bpy.ops.object.material_slot_remove_unused()
        bpy.ops.export_scene.fbx(filepath=os.path.join(out, ob.name + ".fbx"), use_selection=True, object_types={"MESH"}, apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE", axis_forward="-Z", axis_up="Y", mesh_smooth_type="FACE", colors_type="LINEAR", bake_anim=False, add_leaf_bones=False)
