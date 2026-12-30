"""build_pickups_blender.py - the small things you can pick up (AAHPickup), modelled at real size.

    python build_pickups_blender.py <output folder> [thing ...]          (the repo: Assets/Hospital)

The same materials and vertex colours as the hospital's furniture (build_hospital_props_blender.py). Metres here, the origin is
what it stands on. Import and materials: build_hospital_ue59.py looks, then build_hospital_ue59.py meshes SM_AH_PU_...
"""
import os, sys, math, random
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_hospital_props_blender as H
from build_hospital_props_blender import Prop, lin, pi, bpy, bmesh, Vector, Matrix, noise


def pouch(s, L, W, T, mat, seed, M, power=2.6, edge=.0012, slump=(0, 0), nx=64, ny=44):
    """two sheets welded round the edge with something in between: flat at the weld, fat in the middle, creased where it's pulled"""
    b = bmesh.new()
    G = {}
    for t in (1, -1):
        for i in range(nx + 1):
            for j in range(ny + 1):
                u, v = i / nx * 2 - 1, j / ny * 2 - 1
                k = max(0., 1 - abs(u) ** power) ** .55 * max(0., 1 - abs(v) ** power) ** .55
                # creases run in from the weld and die out
                c = (1 - k) * .0011 * math.sin((u if abs(v) > abs(u) else v) * 34 + 4 * noise.noise(Vector((u * 3, v * 3, seed)))) * min(1, k * 9)
                h = T * k * (1 + slump[0] * u + slump[1] * v) + c + .0006 * noise.noise(Vector((u * 5, v * 5, seed + 3)))
                pinch = 1 - .045 * k
                p = Vector((u * L / 2 * (1 - .03 * abs(v) ** 2 * k) * pinch, v * W / 2 * pinch, (h if t > 0 else -h * .32) + edge * .5 * t))
                G[t, i, j] = b.verts.new(p)
        for i in range(nx):
            for j in range(ny):
                q = [G[t, i, j], G[t, i + 1, j], G[t, i + 1, j + 1], G[t, i, j + 1]]
                b.faces.new(q if t > 0 else q[::-1])
    ring = [(i, 0) for i in range(nx)] + [(nx, j) for j in range(ny)] + [(i, ny) for i in range(nx, 0, -1)] + [(0, j) for j in range(ny, 0, -1)]
    for a, e in zip(ring, ring[1:] + ring[:1]):
        b.faces.new((G[-1, *a], G[-1, *e], G[1, *e], G[1, *a]))
    s._take(b, mat, M)


def blood_bag():
    p = Prop("SM_AH_PU_BloodBag", 4)
    L, W, T = .150, .118, .026
    lie = Matrix.Translation((0, 0, .0105))
    pouch(p, L, W, T, "bagblood", 5, lie, slump=(-.22, .06))
    # the clear weld round it, wider at the top where the ports go in and at the bottom where it hangs
    fr = lambda x0, x1, y0, y1, t=.0014: p.box(((x0 + x1) / 2, (y0 + y1) / 2, .0105), (x1 - x0, y1 - y0, t), "plastic", .0004)
    fr(-L / 2 - .007, L / 2 + .020, -W / 2 - .006, -W / 2 + .003); fr(-L / 2 - .007, L / 2 + .020, W / 2 - .003, W / 2 + .006)
    fr(-L / 2 - .016, -L / 2 + .003, -W / 2 - .0055, W / 2 + .0055, .0018); fr(L / 2 - .003, L / 2 + .0195, -W / 2 - .0055, W / 2 + .0055, .0018)
    # three ports and what's left of the line, cut off short and knotted
    for y, r in ((-.026, .0036), (0, .0042), (.026, .0036)):
        p.cyl((L / 2 + .004, y, .0115), (L / 2 + .044, y, .0095), r, "plastic", 16, bev=.0006)
        p.cyl((L / 2 + .044, y, .0095), (L / 2 + .049, y, .0092), r * 1.35, "bagblood" if y == 0 else "yellow", 16, bev=.0006)
    p.tube([(L / 2 + .046, .026, .0092), (L / 2 + .075, .030, .0050), (L / 2 + .088, .010, .0036), (L / 2 + .070, -.018, .0034), (L / 2 + .030, -.080, .0034), (-.02, -.088, .0034), (-.05, -.079, .0034)], .0025, "bagblood", 10, .018)
    # the label: stuck on over the bulge, and coming up at one corner
    def lab(u, v):
        x, y = (u - .47) * .094, (v - .5) * .078
        uu, vv = x / (L / 2), y / (W / 2)
        k = max(0., 1 - abs(uu) ** 2.6) ** .55 * max(0., 1 - abs(vv) ** 2.6) ** .55
        lift = max(0., (u - .72) + (v - .70)) ** 1.6 * .09
        return Vector((x - lift * .25, y - lift * .25, .0105 + T * k * (1 - .22 * uu + .06 * vv) * 1.0 + .0014 + lift))
    p.sheet(lab, 34, 28, "paper", .0003)
    for k, (x0, x1, y0, y1, m) in enumerate(((.10, .16, .10, .90, "dark"), (.24, .27, .10, .62, "dark"), (.32, .35, .10, .50, "dark"), (.44, .66, .10, .36, "red"), (.74, .77, .12, .55, "dark"), (.82, .85, .12, .44, "dark"))):
        p.sheet(lambda u, v, a=(x0, x1, y0, y1): lab(a[0] + (a[1] - a[0]) * u, a[2] + (a[3] - a[2]) * v) + Vector((0, 0, .00035)), 8, 8, m, .0002)
    return p.done(.55, 0, [((-.05, .05, .02), .025, .45)])


def tin():
    p = Prop("SM_AH_PU_Tin", 9)
    R, Hh = .0365, .108
    prof = [(0, .0022), (R - .006, .0022), (R - .0042, .0008), (R - .0018, 0), (R + .0010, .0006), (R + .0012, .0028), (R, .0040)]
    for k in range(11):                                                            # the beads pressed into the wall
        z = .026 + k * .0056
        prof += [(R, z), (R - .0009, z + .0014), (R - .0009, z + .0028), (R, z + .0042)]
    prof += [(R, Hh - .0040), (R + .0012, Hh - .0028), (R + .0010, Hh - .0006), (R - .0018, Hh), (R - .0040, Hh - .0010), (R - .0048, Hh - .0034), (R - .013, Hh - .0032), (R - .0142, Hh - .0024), (R - .0155, Hh - .0032), (0, Hh - .0030)]
    p.lathe(prof, "tinplate", n=72)
    # somebody dropped it: a dent, pushed in from one side and the rim with it
    d, c = Vector((math.cos(2.2), math.sin(2.2), 0)), None
    for v in p.bm.verts:
        a = v.co.x * d.x + v.co.y * d.y
        if a > 0:
            g = math.exp(-((v.co.z - .076) / .017) ** 2) * math.exp(-((math.atan2(v.co.y, v.co.x) - 2.2) / .42) ** 2)
            v.co -= d * .0068 * g
    # the paper, gone damp: torn off over half of the way round, with a flap hanging
    edge = lambda z, s: .13 * noise.noise(Vector((z * 90, s, 0))) + .07 * noise.noise(Vector((z * 260, s, 4)))
    def wrap(u, v):
        z = .0085 + v * (Hh - .017)
        a0, a1 = -2.35 + edge(z, 1.3) - .35 * v, 1.25 + edge(z, 7.1) + .55 * max(0, .55 - v)
        a = a0 + (a1 - a0) * u
        off = .00045 + max(0, u - .86) ** 1.4 * .16 * (1.15 - v) + max(0, .06 - u) * .05
        r = R + off + .00025 * noise.noise(Vector((a * 9, z * 190, 2)))
        return Vector((r * math.cos(a), r * math.sin(a), z))
    p.sheet(wrap, 90, 40, "paper", .00018)
    # what's printed on it: a band, a round of something brown, and lines too small to read
    on = lambda u, v, a, k=.0004: (lambda q: q + Vector((q.x, q.y, 0)).normalized() * k)(wrap(a[0] + (a[1] - a[0]) * u, a[2] + (a[3] - a[2]) * v))
    for a, m in (((.05, .84, .74, .93), "red"), ((.05, .84, .05, .12), "red")):
        p.sheet(lambda u, v, a=a: on(u, v, a), 60, 6, m, .0001)
    def disc(u, v):
        t, r = u * 2 * pi, v
        return on(.40 + .12 * r * math.cos(t), .42 + .235 * r * math.sin(t), (0, 1, 0, 1), .0005)
    p.sheet(disc, 40, 6, "leather", .0001)
    for k in range(6):
        p.sheet(lambda u, v, a=(.60, .60 + .19 * (1 - .13 * ((k * 5) % 4)), .60 - k * .072, .617 - k * .072): on(u, v, a), 12, 2, "dark", .0001)
    return p.done(.7, .55)


def organ_dish():
    p = Prop("SM_AH_PU_Organ", 3)
    # the dish: a kidney's outline, pressed steel with a rolled rim
    def rim(t, k):
        x, y = .128 * math.cos(t), .062 * math.sin(t)
        y += .030 * math.exp(-(x / .060) ** 2) * (1 if y < 0 else .55) - .012
        c = Vector((0, .012, 0))
        q = Vector((x, y, 0))
        return c + (q - c) * k
    n, b, R = 88, bmesh.new(), []
    for k, z in ((0, .0012), (.55, .0012), (.80, .0014), (.86, .0032), (.93, .024), (.965, .0365), (.985, .0390), (1.0, .0392), (1.012, .0380), (1.012, .0366), (1.000, .0360), (.985, .0364), (.950, .0225), (.885, .0012), (.82, 0), (0, 0)):
        R.append([b.verts.new(rim(i / n * 2 * pi, max(k, .001)) + Vector((0, 0, z))) for i in range(n)])
    for A, B in zip(R, R[1:]):
        for i in range(n):
            b.faces.new((A[i], A[(i + 1) % n], B[(i + 1) % n], B[i]))
    p._take(b, "steel")
    # and a kidney: a bean with a hilum, a skin on it, fat where it's been cut away, and the pipes that came out with it
    b = bmesh.new()
    bmesh.ops.create_icosphere(b, subdivisions=5, radius=1)
    for v in b.verts:
        q = v.co.copy()
        x, y, z = q.x * .056, q.y * .030, q.z * .021
        g = math.exp(-(x / .021) ** 2)
        y += .0155 * g * (1 if q.y < 0 else .30) - .0045 * (x / .056) ** 2 * 1.6            # the dent, and it curls round it
        if q.y < -.35:
            z *= 1 - .42 * g * min(1, (-q.y - .35) * 2)
        lob = noise.noise(Vector((q.x * 2.6, q.y * 2.4, q.z * 2.4 + 5)))
        w = 1 + .050 * lob + .012 * noise.noise(q * 11)
        v.co = Vector((x * w, y * w, z * w))
    sit = Matrix.Translation((.004, .008, .0205)) @ Matrix.Rotation(.20, 4, "Z") @ Matrix.Rotation(-.16, 4, "X")
    p._take(b, "meat", sit)
    at = lambda *q: tuple(sit @ Vector(q))
    for a, c, r, m, hollow in (((.004, -.012, .002), (.012, -.036, .006), .0050, "bagblood", 1), ((-.006, -.012, .003), (-.012, -.032, .001), .0036, "meat", 1), ((-.001, -.013, -.004), (.030, -.036, -.011), .0028, "paper", 1)):
        mid = [(a[k] + c[k]) / 2 + (.003 if k == 2 else 0) for k in range(3)]
        p.tube([at(*a), at(*mid), at(*c)], r, m, 14, .012)
        d = (Vector(at(*c)) - Vector(at(*mid))).normalized()
        e = Vector(at(*c))
        p.cyl(e - d * .0004, e + d * .0007, r * .62, "dark", 12)
    r = random.Random(5)
    for k in range(26):                                                            # fat, left round the hilum in lobes
        t = r.uniform(-1, 1)
        c = (t * .023, -.0105 + r.uniform(-.004, .002) - .003 * (1 - t * t), r.uniform(-.010, .010))
        b = bmesh.new()
        bmesh.ops.create_icosphere(b, subdivisions=2, radius=r.uniform(.0022, .0046))
        for v in b.verts:
            v.co *= 1 + .25 * noise.noise(v.co * 420 + Vector((k, 0, 0)))
        p._take(b, "foam", Matrix.Translation(at(*c)) @ Matrix.Diagonal((1.3, 1, .8, 1)))
    # what's run out of it, and dried round the edge
    def pool(u, v):
        t = u * 2 * pi
        q = rim(t, .80 * v * (1 + .10 * noise.noise(Vector((math.cos(t) * 2, math.sin(t) * 2, 1))) - .12)) if v > 0 else rim(t, .001)
        return Vector((q.x * .92 + .006, q.y * .86, .0017 + .0009 * (1 - v ** 6)))
    p.sheet(pool, 80, 8, "bagblood", .0003)
    return p.done(.7, .25, [((.02, -.03, .02), .05, .7), ((-.07, .02, .02), .03, .5)])


def magazine():
    p = Prop("SM_AH_PU_Magazine", 2)
    # lying on its side: 13 rounds of .45 in a double stack, the lips at +x
    W, D, L = .0235, .034, .118
    z = W / 2
    p.box((-.004, 0, z), (L, D, W), "dark", .0035, seg=3)
    p.box((-L / 2 - .008, .0008, z), (.010, D + .006, W + .003), "dark", .0022, seg=3)                                  # the floor plate
    for y in (-.010, .010):
        p.box((-.004, y, W + .0001), (L * .84, .0011, .0008), "steel", .0002)                                           # the seam of the liner
    for k in range(6):
        p.cyl((.036 - k * .0145, .0105, W - .0003), (.036 - k * .0145, .0105, W + .0005), .0019, "brass", 12)          # witness holes
    for sz in (-1, 1):                                                                                                   # the lips, bent in over it
        p.box((L / 2 - .0005, .002, z + sz * W * .40), (.011, .026, .0016), "steel", .0006)
        p.box((L / 2 + .0048, .003, z + sz * W * .33), (.0016, .022, .0042), "steel", .0006)
    # the round on top, nose up a little
    a = Matrix.Translation((L / 2 - .0008, .0148, z)) @ Matrix.Rotation(-.10, 4, "Z") @ Matrix.Rotation(pi / 2, 4, "X")
    p.lathe([(0, 0), (.0056, 0), (.0060, .0004), (.0060, .0013), (.0050, .0018), (.0050, .0024), (.00602, .0030), (.0060, .0225)], "brass", a, 32)
    p.lathe([(.00574, .0222), (.0057, .0250), (.0052, .0275), (.0042, .0298), (.0026, .0315), (0, .0322)], "leather", a, 32)
    return p.done(.6, .15)


def bandage():
    p = Prop("SM_AH_PU_Bandage", 6)
    # a crepe roll on its side, the end come loose; the pin still in it
    turns, r0, r1, w = 9, .0055, .034, .076
    def roll(u, v):
        t = u * turns * 2 * pi
        r = r0 + (r1 - r0) * u + .0004 * math.sin(t * 7)
        return Vector((r * math.cos(t), (v - .5) * w * (1 + .012 * math.sin(t * 3.3)) + .0007 * math.sin(t * 40), r1 + .001 + r * math.sin(t)))
    p.sheet(roll, turns * 44, 14, "gauze", .0011)
    e = roll(1, .5)
    def tail(u, v):
        s = u * .115
        x = e.x + s * .9 + .006
        zz = max(.0014, (e.z - .001) * max(0, 1 - s / .030) ** 2 + .0016 + .0035 * abs(math.sin(s * 46)) * math.exp(-s * 9))
        return Vector((x * 1.0, (v - .5) * w * (1 - .05 * u) + .010 * u * u, zz if s > .002 else e.z))
    p.sheet(tail, 60, 14, "gauze", .0011)
    P = [Vector((-.012, .004, 2 * r1 + .0038)), Vector((.018, .004, 2 * r1 - .0016 + .0038)), Vector((.018, .011, 2 * r1 - .0012 + .0038)), Vector((-.012, .009, 2 * r1 + .0042))]
    p.tube(P, .0006, "chrome", 8, .003, True)
    p.box(tuple(P[0] + Vector((-.001, .003, 0))), (.007, .009, .0030), "chrome", .0010)
    return p.done(.8, 0, [((.05, .02, .004), .022, .6)])


def battery():
    p = Prop("SM_AH_PU_Battery", 8)
    # a 6 V lantern battery: the square one, with the springs on top; it's leaked
    s, h = .066, .098
    p.box((0, 0, h / 2), (s, s, h), "yellow", .005, seg=3)
    p.box((0, 0, h - .0035), (s + .0012, s + .0012, .0095), "dark", .003)
    p.box((0, 0, .0030), (s + .0010, s + .0010, .006), "dark", .002)
    for sx, sy, H0 in ((0, 0, .022), (.022, .022, .026)):                                       # one spring in the middle, one in the corner
        pts = [Vector((sx + (.0105 - .0062 * k / 60) * math.cos(k * .55), sy + (.0105 - .0062 * k / 60) * math.sin(k * .55), h + .0014 + H0 * k / 60 * .62)) for k in range(61)]
        p.tube(pts, .0008, "chrome", 7, 0)
    for z0, z1, m in ((.030, .058, "dark"),):
        p.box((0, 0, (z0 + z1) / 2), (s + .0006, s + .0006, z1 - z0), m, .005, seg=3)
    r = random.Random(3)
    for k in range(34):                                                                          # white crust from under the terminal
        b = bmesh.new()
        bmesh.ops.create_icosphere(b, subdivisions=1, radius=r.uniform(.0012, .0036))
        a = r.gauss(.022, .009), r.gauss(.022, .009)
        p._take(b, "gauze", Matrix.Translation((min(a[0], s / 2 - .001), min(a[1], s / 2 - .001), h + .0010)) @ Matrix.Diagonal((1.3, 1.1, .55, 1)))
    return p.done(.8, .4)


def old_torch():
    p = Prop("SM_AH_PU_Torch", 5)
    # an angle-free old aluminium one on its side, the head at +x: ribbed barrel, a switch, a dented bezel
    M = Matrix.Translation((-.088, 0, .0215)) @ Matrix.Rotation(pi / 2, 4, "Y")
    prof = [(0, 0), (.0135, 0), (.0155, .0015), (.0158, .010), (.0150, .012), (.0150, .016)]
    for k in range(20):
        z = .020 + k * .0036
        prof += [(.0156, z), (.0156, z + .0018), (.0148, z + .0022), (.0148, z + .0032)]
    prof += [(.0154, .096), (.0154, .112), (.0170, .118), (.0205, .131), (.0212, .134), (.0212, .152), (.0206, .1535), (.0190, .1535), (.0185, .150), (.0150, .144), (.0045, .1365), (0, .1360)]
    p.lathe(prof, "tinplate", M, 64)
    p.lathe([(0, .1480), (.0184, .1478)], "glass", M, 48)
    p.lathe([(0, .1395), (.0018, .1400), (.0022, .1420), (.0010, .1440), (0, .1442)], "bulb", M, 16)
    p.box((.014, 0, .0215 + .0158), (.024, .009, .004), "dark", .0015)
    p.box((.017, 0, .0215 + .0180), (.010, .006, .003), "red", .0010)
    return p.done(.9, .45)


ALL = dict(bloodbag=blood_bag, tin=tin, organ=organ_dish, magazine=magazine, bandage=bandage, battery=battery, torch=old_torch)

if __name__ == "__main__":
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for k in (sys.argv[2:] or ALL):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        ob = ALL[k]()
        tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
        print("%-24s %7d tris  %.3f x %.3f x %.3f m" % (ob.name, tris, *ob.dimensions), flush=True)
        if os.environ.get("KEEP"):
            bpy.ops.wm.save_as_mainfile(filepath=os.path.join(os.environ["KEEP"], k + ".blend"))
        bpy.ops.object.select_all(action="DESELECT")
        ob.select_set(True)
        bpy.context.view_layer.objects.active = ob
        bpy.ops.object.material_slot_remove_unused()
        bpy.ops.export_scene.fbx(filepath=os.path.join(out, ob.name + ".fbx"), use_selection=True, object_types={"MESH"}, apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE", axis_forward="-Z", axis_up="Y",
                                 mesh_smooth_type="FACE", colors_type="LINEAR", bake_anim=False, add_leaf_bones=False)
