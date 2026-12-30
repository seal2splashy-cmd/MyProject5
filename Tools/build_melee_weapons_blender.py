"""build_melee_weapons_blender.py - models and textures the four melee weapons (Blender 4.2+/5.x, headless).

    python Tools/build_melee_weapons_blender.py [Pipe Crowbar Machete FireAxe] [--size 2048] [--out Assets/Weapons] [--preview dir]
    (with the `bpy` module, or: blender -b -P Tools/build_melee_weapons_blender.py -- Pipe ...)

Everything is made here from measurements - no downloads, nothing licensed. Per weapon it writes
    SM_AH_<Name>.fbx           real size, pivot at the butt of the handle, handle along +X, edge/hook towards +Z
    T_AH_<Name>_{D,N,ORM}.png  colour (sRGB), normal (DirectX), occlusion/roughness/metallic
Tools/import_melee_weapons_ue59.py puts them into the project; AMelee* (MeleeWeaponTypes.cpp) picks them up by path.

Units below are centimetres.
"""
import math
import os
import sys

import bpy
import bmesh
import numpy as np
from mathutils import Vector

ARGS = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else sys.argv[1:]
HERE = os.path.dirname(os.path.abspath(__file__))


def opt(name, default):
    return ARGS[ARGS.index(name) + 1] if name in ARGS else default


SIZE = int(opt('--size', '2048'))
OUT = opt('--out', os.path.join(HERE, '..', 'Assets', 'Weapons'))
PREVIEW = opt('--preview', '')
ALL = ('Pipe', 'Crowbar', 'Machete', 'FireAxe')
WHICH = [a for a in ARGS if a in ALL] or list(ALL)
K = 36                                                   # points round a section
TH = np.linspace(0, 2 * math.pi, K, endpoint=False)


# ------------------------------------------------------------------ geometry
def circle(r):
    return np.stack([np.cos(TH) * r, np.sin(TH) * r], 1)


def ellipse(a, b, n=2.0):
    """a across (Y), b up (Z); n > 2 = squarer."""
    e = 2.0 / n
    c, s = np.cos(TH), np.sin(TH)
    return np.stack([a * np.sign(c) * np.abs(c) ** e, b * np.sign(s) * np.abs(s) ** e], 1)


def hexagon(flat, rnd=1.07):
    r = flat / np.cos((TH + math.pi / 6) % (math.pi / 3) - math.pi / 6)
    r = np.minimum(r, flat * rnd)
    return np.stack([np.cos(TH) * r, np.sin(TH) * r], 1)


def sweep(rings, close=True, cap=(True, True)):
    """rings: list of (centre, axis_y, axis_z, section[K,2]). Returns verts, faces."""
    V, F = [], []
    for c, u, v, s in rings:
        c, u, v = np.asarray(c, float), np.asarray(u, float), np.asarray(v, float)
        V.append(c + s[:, :1] * u + s[:, 1:] * v)
    n = len(rings)
    V = np.concatenate(V)
    for i in range(n - 1):
        for k in range(K):
            a, b = i * K + k, i * K + (k + 1) % K
            F.append((a, b, b + K, a + K))
    if cap[0]:
        F.append(tuple(reversed(range(K))))
    if cap[1]:
        F.append(tuple((n - 1) * K + k for k in range(K)))
    return V, F


def straight(stations):
    """stations: (x, section[, y, z]) along +X."""
    out = []
    for st in stations:
        x, s = st[0], st[1]
        y, z = (st[2], st[3]) if len(st) > 3 else (0.0, 0.0)
        out.append(((x, y, z), (0, 1, 0), (0, 0, 1), s))
    return out


def rounded(x0, x1, sec, bevel=0.12, steps=3, extra=()):
    """a straight piece with rounded ends; extra = x positions for more loops."""
    st = []
    for i in range(steps + 1):
        a = 0.5 * math.pi * i / steps
        st.append((x0 + bevel * (1 - math.sin(a)), sec, bevel * (1 - math.cos(a))))
    for x in extra:
        st.append((x, sec, 0.0))
    for i in range(steps, -1, -1):
        a = 0.5 * math.pi * i / steps
        st.append((x1 - bevel * (1 - math.sin(a)), sec, bevel * (1 - math.cos(a))))
    out = []
    for x, s, inset in st:
        r = np.linalg.norm(s, axis=1, keepdims=True)
        out.append((x, s * np.maximum(r - inset, 0.02) / r))
    return straight(sorted(out, key=lambda q: q[0]))


def smooth_stations(rows, n=4):
    """more stations through the same numbers (Catmull-Rom), so silhouettes don't look faceted."""
    R = np.asarray(rows, float)
    P = np.concatenate([2 * R[:1] - R[1:2], R, 2 * R[-1:] - R[-2:-1]])
    out = []
    for i in range(1, len(P) - 2):
        for t in np.linspace(0, 1, n, endpoint=False):
            a, b, c, d = P[i - 1], P[i], P[i + 1], P[i + 2]
            out.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    out.append(R[-1])
    q = np.array(out); q[:, 0] = np.maximum.accumulate(q[:, 0] + np.arange(len(q)) * 1e-5)
    return q


def obj(name, V, F, mat, sharp=32.0):
    me = bpy.data.meshes.new(name)
    me.from_pydata([tuple(p * 0.01) for p in np.asarray(V, float)], [], [tuple(f) for f in F])
    me.validate()
    o = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(o)
    bm = bmesh.new(); bm.from_mesh(me)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me); bm.free()
    me.materials.append(mat)
    for p in me.polygons:
        p.use_smooth = True
    me.set_sharp_from_angle(angle=math.radians(sharp))
    return o


def boolean(o, cutter):
    m = o.modifiers.new('cut', 'BOOLEAN'); m.object = cutter; m.operation = 'DIFFERENCE'; m.solver = 'EXACT'
    apply(o)
    bpy.data.objects.remove(cutter)
    for p in o.data.polygons:
        p.use_smooth = True
    o.data.set_sharp_from_angle(angle=math.radians(32))


def apply(o):
    bpy.context.view_layer.objects.active = o
    for x in bpy.context.selected_objects:
        x.select_set(False)
    o.select_set(True)
    for m in list(o.modifiers):
        bpy.ops.object.modifier_apply(modifier=m.name)


def wedge(points, y):
    """prism from an XZ polygon, +-y thick (a boolean cutter)."""
    n = len(points)
    V = [(x, -y, z) for x, z in points] + [(x, y, z) for x, z in points]
    F = [tuple(range(n)), tuple(reversed(range(n, 2 * n)))] + [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)]
    return obj('cut', V, F, bpy.data.materials.get('cut') or bpy.data.materials.new('cut'))


# ------------------------------------------------------------------ shader helpers (all in object space, cm)
class Mat:
    """Builds colour / roughness / metallic / height, and can switch between shading and baking them."""

    def __init__(self, name):
        self.m = bpy.data.materials.new(name)
        self.m.use_nodes = True
        self.t = self.m.node_tree
        self.t.nodes.clear()
        tc = self.n('ShaderNodeTexCoord')
        sc = self.n('ShaderNodeVectorMath', operation='SCALE'); sc.inputs['Scale'].default_value = 100.0
        self.t.links.new(tc.outputs['Object'], sc.inputs[0])
        self.P = sc.outputs[0]
        self.xyz = self.n('ShaderNodeSeparateXYZ'); self.t.links.new(self.P, self.xyz.inputs[0])
        self.X, self.Y, self.Z = self.xyz.outputs
        self.geo = self.n('ShaderNodeNewGeometry')

    def n(self, kind, **kw):
        nd = self.t.nodes.new(kind)
        for k, v in kw.items():
            setattr(nd, k, v)
        return nd

    def put(self, sock, v):
        if isinstance(v, bpy.types.NodeSocket):
            self.t.links.new(v, sock)
        elif sock.type == 'RGBA' and not hasattr(v, '__len__'):
            sock.default_value = (v, v, v, 1)
        elif sock.type == 'RGBA':
            sock.default_value = tuple(v) + (1,) * (4 - len(v))
        else:
            sock.default_value = v

    def math(self, op, a, b=0.0, c=0.0, clamp=False):
        nd = self.n('ShaderNodeMath', operation=op, use_clamp=clamp)
        for s, v in zip(nd.inputs, (a, b, c)):
            self.put(s, v)
        return nd.outputs[0]

    def add(self, a, b): return self.math('ADD', a, b)
    def sub(self, a, b): return self.math('SUBTRACT', a, b)
    def mul(self, a, b): return self.math('MULTIPLY', a, b)
    def maxi(self, a, b): return self.math('MAXIMUM', a, b)
    def mini(self, a, b): return self.math('MINIMUM', a, b)
    def inv(self, a): return self.math('SUBTRACT', 1.0, a)

    def ramp(self, v, lo, hi, a=0.0, b=1.0, smooth=True):
        nd = self.n('ShaderNodeMapRange', interpolation_type='SMOOTHSTEP' if smooth else 'LINEAR', clamp=True)
        for s, x in zip(('Value', 'From Min', 'From Max', 'To Min', 'To Max'), (v, lo, hi, a, b)):
            self.put(nd.inputs[s], x)
        return nd.outputs[0]

    def vec(self, sx=1.0, sy=1.0, sz=1.0, src=None):
        nd = self.n('ShaderNodeVectorMath', operation='MULTIPLY'); self.put(nd.inputs[0], src or self.P)
        nd.inputs[1].default_value = (sx, sy, sz)
        return nd.outputs[0]

    def noise(self, scale, detail=4.0, rough=0.55, dist=0.0, vec=None):
        """scale = features per cm, about 0.5 average."""
        nd = self.n('ShaderNodeTexNoise')
        self.put(nd.inputs['Vector'], vec or self.P)
        for s, v in (('Scale', scale), ('Detail', detail), ('Roughness', rough), ('Distortion', dist)):
            nd.inputs[s].default_value = v
        return nd.outputs[0]

    def cells(self, scale, vec=None, feature='F1'):
        nd = self.n('ShaderNodeTexVoronoi', feature=feature)
        self.put(nd.inputs['Vector'], vec or self.P); nd.inputs['Scale'].default_value = scale
        return nd.outputs['Distance']

    def mix(self, f, a, b):
        nd = self.n('ShaderNodeMix', data_type='RGBA', clamp_factor=True)
        self.put(nd.inputs[0], f); self.put(nd.inputs[6], a); self.put(nd.inputs[7], b)
        return nd.outputs[2]

    def mixf(self, f, a, b):
        nd = self.n('ShaderNodeMix', data_type='FLOAT', clamp_factor=True)
        self.put(nd.inputs[0], f); self.put(nd.inputs[2], a); self.put(nd.inputs[3], b)
        return nd.outputs[0]

    def edges(self, radius=0.12, lo=0.004, hi=0.12):
        """1 on convex and concave edges."""
        bv = self.n('ShaderNodeBevel', samples=8); bv.inputs['Radius'].default_value = radius * 0.01
        d = self.n('ShaderNodeVectorMath', operation='DOT_PRODUCT')
        self.t.links.new(bv.outputs[0], d.inputs[0]); self.t.links.new(self.geo.outputs['Normal'], d.inputs[1])
        return self.ramp(self.inv(d.outputs['Value']), lo, hi)

    def corners(self, dist=0.35, lo=0.10, hi=0.42):
        """1 on outward corners only: rays sent into the metal come out again close to them."""
        nd = self.n('ShaderNodeAmbientOcclusion', samples=12, inside=True); nd.inputs['Distance'].default_value = dist * 0.01
        return self.ramp(self.inv(nd.outputs['AO']), lo, hi)

    def ao(self, dist=2.0, samples=12, local=False):
        nd = self.n('ShaderNodeAmbientOcclusion', samples=samples, only_local=local); nd.inputs['Distance'].default_value = dist * 0.01
        return nd.outputs['AO']

    def finish(self, col, rough, metal, height, bump_cm=0.03, bevel=0.06):
        """height is 0..1, bump_cm tall at 1."""
        self.col, self.rough, self.metal = col, rough, metal
        bs = self.n('ShaderNodeBsdfPrincipled')
        self.put(bs.inputs['Base Color'], col); self.put(bs.inputs['Roughness'], rough); self.put(bs.inputs['Metallic'], metal)
        bp = self.n('ShaderNodeBump'); bp.inputs['Strength'].default_value = 1.0
        bp.inputs['Distance'].default_value = bump_cm * 0.01
        self.put(bp.inputs['Height'], height)
        if bevel > 0:
            bv = self.n('ShaderNodeBevel', samples=8); bv.inputs['Radius'].default_value = bevel * 0.01
            self.t.links.new(bv.outputs[0], bp.inputs['Normal'])
        self.t.links.new(bp.outputs[0], bs.inputs['Normal'])
        self.bsdf = bs
        self.out = self.n('ShaderNodeOutputMaterial')
        self.t.links.new(bs.outputs[0], self.out.inputs[0])
        occ = self.ao(1.5, 16)
        self.orm = self.n('ShaderNodeCombineColor')
        self.put(self.orm.inputs[0], occ); self.put(self.orm.inputs[1], rough); self.put(self.orm.inputs[2], metal)
        self.em = self.n('ShaderNodeEmission')
        return self.m

    def mode(self, what):
        if what == 'shade':
            self.t.links.new(self.bsdf.outputs[0], self.out.inputs[0]); return
        for l in list(self.em.inputs[0].links):
            self.t.links.remove(l)
        self.put(self.em.inputs[0], self.col if what == 'D' else self.orm.outputs[0])
        self.t.links.new(self.em.outputs[0], self.out.inputs[0])


MATS = {}


def mat(name, build):
    M = Mat(name); build(M); MATS[name] = M
    return M.m


# ---- surfaces
def bare_steel(M, base=(0.30, 0.295, 0.285), rust=0.45, rust_bias=0.0, scale=1.0):
    """worked steel: scratches along the length, fingerprints, rust in the hollows. Returns colour, rough, metal, height."""
    grain = M.noise(5.0, 6, 0.6, vec=M.vec(0.12, 1.6, 1.6))
    blot = M.noise(0.35 * scale, 5, 0.6, 0.4)
    fine = M.noise(9.0, 3, 0.5)
    scr = M.ramp(M.noise(3.0, 2, 0.4, 0.2, vec=M.vec(0.25, 5.0, 5.0)), 0.62, 0.68)
    col = M.mix(M.ramp(blot, 0.3, 0.7), base, tuple(c * 0.62 for c in base))
    col = M.mix(M.mul(scr, 0.55), col, (0.48, 0.475, 0.46))
    rough = M.add(M.ramp(grain, 0.2, 0.8, 0.27, 0.48), M.mul(blot, 0.1))
    r = M.ramp(M.add(M.add(M.noise(0.5 * scale, 8, 0.68, 0.6), M.mul(M.inv(M.ao(1.0)), 0.30)), rust_bias), 0.60 - 0.12 * rust, 0.74 - 0.12 * rust)
    pit = M.ramp(M.noise(4.0, 6, 0.7), 0.35, 0.7)
    rc = M.mix(pit, (0.095, 0.036, 0.014), (0.235, 0.085, 0.026))
    rc = M.mix(M.ramp(fine, 0.55, 0.75), rc, (0.33, 0.145, 0.05))
    col = M.mix(r, col, rc)
    rough = M.mixf(r, rough, 0.86)
    metal = M.mixf(r, 1.0, 0.12)
    h = M.add(M.mul(grain, 0.12), M.mul(r, M.add(0.25, M.mul(pit, 0.55))))
    h = M.sub(h, M.mul(scr, 0.12))
    return col, rough, metal, h


def painted(M, paint, under, chip=0.5, dirt=0.5, edge_r=0.16):
    """enamel over steel: worn through on the edges and in chips with a lip, dirt in the corners."""
    ucol, urough, umetal, uh = under
    e = M.corners(edge_r * 2.4)
    n = M.noise(1.1, 7, 0.66, 0.3)
    big = M.noise(0.16, 4, 0.6)
    small = M.noise(3.6, 5, 0.7)
    wear = M.add(M.add(M.mul(e, 0.30), M.mul(M.sub(n, 0.5), 1.25)), M.add(M.mul(M.sub(big, 0.5), 1.0), M.mul(M.sub(small, 0.5), 0.55)))
    t = 0.34 - 0.22 * chip
    chipm = M.ramp(wear, t, t + 0.035)
    rim = M.mul(M.ramp(wear, t - 0.07, t), M.inv(chipm))
    var = M.ramp(M.noise(0.22, 5, 0.6), 0.3, 0.7)
    pc = M.mix(var, paint, tuple(c * 0.68 for c in paint))
    pc = M.mix(M.mul(rim, 0.6), pc, tuple(min(1.0, c * 0.45 + 0.05) for c in paint))
    d = M.ramp(M.add(M.inv(M.ao(2.2)), M.mul(M.noise(0.8, 6, 0.65), 0.55)), 0.42, 0.85)
    pc = M.mix(M.mul(d, dirt), pc, (0.055, 0.042, 0.030))
    pr = M.add(M.ramp(M.noise(2.2, 5, 0.6), 0.25, 0.75, 0.30, 0.50), M.mul(d, 0.28 * dirt))
    orange = M.noise(7.0, 2, 0.4)
    col = M.mix(chipm, pc, ucol)
    rough = M.mixf(chipm, pr, urough)
    metal = M.mixf(chipm, 0.0, umetal)
    h = M.mixf(chipm, M.add(0.86, M.mul(orange, 0.10)), M.mul(uh, 0.55))
    return col, rough, metal, h


def tape(M, colour=(0.022, 0.021, 0.021), pitch=1.7, fuzz=0.6):
    """friction / hockey tape wound up the handle: overlapping turns, weave, dirt on the ridges, a frayed edge."""
    ang = M.math('DIVIDE', M.math('ARCTAN2', M.Y, M.Z), 2 * math.pi)
    wob = M.mul(M.sub(M.noise(0.45, 3), 0.5), 0.35)
    turn = M.math('FRACT', M.add(M.add(M.math('DIVIDE', M.X, pitch), ang), wob))
    ridge = M.ramp(turn, 0.0, 0.085)
    lap = M.mul(ridge, M.ramp(turn, 0.0, 1.0, 1.0, 0.55, smooth=False))
    weave = M.mul(M.add(0.5, M.mul(0.5, M.math('SINE', M.mul(M.X, 62.0)))),
                  M.add(0.5, M.mul(0.5, M.math('SINE', M.mul(ang, 2 * math.pi * 70)))))
    crease = M.ramp(M.noise(1.6, 5, 0.6, 0.6, vec=M.vec(1.0, 1.0, 1.0)), 0.60, 0.70)
    polish = M.ramp(M.noise(0.30, 4, 0.55), 0.42, 0.68)
    lint = M.ramp(M.noise(11.0, 3, 0.7), 0.60, 0.80)
    filth = M.ramp(M.noise(0.42, 6, 0.66, 0.4), 0.46, 0.66)
    col = M.mix(polish, colour, tuple(c * 1.0 + 0.030 for c in colour))
    col = M.mix(M.mul(lint, 0.35 * fuzz), col, (0.17, 0.155, 0.135))
    col = M.mix(M.mul(M.inv(ridge), 0.8), col, (0.10, 0.085, 0.065))
    col = M.mix(M.mul(filth, 0.55), col, (0.075, 0.052, 0.034))
    rough = M.sub(M.ramp(M.noise(2.0, 4), 0.2, 0.8, 0.80, 0.93), M.mul(polish, 0.24))
    h = M.add(M.mul(lap, 0.62), M.add(M.mul(weave, 0.10), M.mul(crease, 0.22)))
    return col, rough, 0.0, h


def wood(M, a=(0.255, 0.130, 0.056), b=(0.130, 0.060, 0.025), grip=(8.0, 40.0)):
    """oiled hickory: growth rings running down the handle, pores, dents, hand grime where it's held."""
    g = M.vec(0.045, 1.0, 1.0)
    warp = M.noise(0.9, 3, 0.5, vec=g)
    rings = M.math('FRACT', M.add(M.mul(M.add(M.mul(M.Y, 1.9), M.mul(M.Z, 0.55)), 1.6), M.mul(warp, 3.4)))
    line = M.mul(M.ramp(rings, 0.0, 0.72), M.ramp(rings, 1.0, 0.86))
    pores = M.ramp(M.noise(7.5, 3, 0.6, vec=M.vec(0.10, 2.2, 2.2)), 0.58, 0.72)
    tone = M.noise(0.12, 4, 0.55)
    col = M.mix(M.mul(line, 0.72), a, b)
    col = M.mix(M.ramp(tone, 0.35, 0.7), col, M.mix(line, tuple(c * 0.72 for c in a), tuple(c * 0.7 for c in b)))
    col = M.mix(M.mul(pores, 0.5), col, (0.055, 0.026, 0.012))
    held = M.mul(M.ramp(M.X, grip[0] - 7, grip[0] + 3), M.ramp(M.X, grip[1] + 9, grip[1] - 4))
    grime = M.mul(held, M.ramp(M.noise(0.55, 6, 0.65), 0.28, 0.72))
    col = M.mix(M.mul(grime, 0.62), col, (0.050, 0.030, 0.018))
    dent = M.ramp(M.noise(0.75, 5, 0.6, 0.4), 0.655, 0.72)
    scr = M.ramp(M.noise(1.7, 2, 0.5, 1.2, vec=M.vec(0.7, 1.7, 1.7)), 0.675, 0.70)
    col = M.mix(M.mul(M.maxi(dent, scr), 0.55), col, (0.47, 0.315, 0.175))
    col = M.mix(M.mul(M.edges(0.25, 0.01, 0.16), 0.35), col, (0.43, 0.27, 0.14))
    rough = M.sub(M.add(M.ramp(M.noise(1.4, 5), 0.25, 0.75, 0.46, 0.66), M.mul(M.maxi(dent, scr), 0.2)), M.mul(grime, 0.14))
    h = M.sub(M.sub(M.add(0.7, M.mul(line, 0.07)), M.mul(pores, 0.14)), M.mul(M.maxi(dent, scr), 0.42))
    return col, rough, 0.0, h


# ------------------------------------------------------------------ the weapons
def build_pipe():
    """90 cm of 3/4 inch steel water pipe (26.9 mm) torn off a wall, a malleable elbow still on it, taped at one end."""
    steel = mat('PipeSteel', lambda M: M.finish(*bare_steel(M, (0.33, 0.33, 0.325), rust=1.0, rust_bias=0.03), bump_cm=0.045))
    iron = mat('PipeIron', lambda M: M.finish(*bare_steel(M, (0.12, 0.115, 0.11), rust=1.35, rust_bias=0.06), bump_cm=0.07))
    tp = mat('PipeTape', lambda M: M.finish(*tape(M, (0.024, 0.022, 0.020)), bump_cm=0.12, bevel=0.0))
    R = 1.345
    parts = [obj('tube', *sweep(rounded(0.0, 84.5, circle(R), 0.14, 3, np.linspace(2, 82, 28)), cap=(False, False)), steel)]
    # the bore, so the open end is a hole
    bore = [((x, 0, 0), (0, 1, 0), (0, 0, 1), circle(r)) for x, r in ((0.13, R - 0.13), (0.05, R - 0.22), (0.1, R - 0.27), (6.0, R - 0.27))]
    parts.append(obj('bore', *sweep(bore, cap=(False, True)), steel))
    # threads showing below the elbow
    th = []
    for i in range(0, 41):
        x = 79.3 + i * 0.0905
        th.append((x, circle(R + (0.07 if i % 2 else -0.045))))
    parts.append(obj('thread', *sweep(straight(th), cap=(False, False)), steel))
    # 90 degree elbow towards +Z: a bead, the bend, a bead
    el, r0, bend = [], 1.78, 3.1
    for x, r in ((82.6, 1.5), (82.62, 2.02), (82.75, 2.12), (83.9, 2.12), (84.05, 2.02), (84.2, r0)):
        el.append(((x, 0, 0), (0, 1, 0), (0, 0, 1), circle(r)))
    for i in range(1, 15):
        a = 0.5 * math.pi * i / 14
        c = (84.4 + bend * math.sin(a), 0, bend * (1 - math.cos(a)))
        el.append((c, (0, 1, 0), (-math.sin(a), 0, math.cos(a)), circle(r0 + 0.05 * math.sin(2 * a))))
    zt = bend
    for dz, r in ((0.25, r0), (0.38, 2.02), (0.5, 2.12), (1.75, 2.12), (1.9, 2.02), (1.92, 1.5), (1.7, 1.32), (0.2, 1.28)):
        el.append(((84.4 + bend, 0, zt + dz), (0, 1, 0), (-1, 0, 0), circle(r)))
    parts.append(obj('elbow', *sweep(el, cap=(True, True)), iron, 40))
    parts.append(obj('tape', *sweep([(c, u, v, s * (1 + 0.012 * np.sin(3 * TH + c[0]))[:, None]) for c, u, v, s in
                                    rounded(2.0, 33.0, circle(R + 0.20), 0.18, 3, np.linspace(3, 32, 40))], cap=(False, False)), tp, 60))
    return parts, dict(main=25.0, second=12.5)


def build_crowbar():
    """75 cm wrecking bar: 19 mm hexagonal bar, goose-neck with a slotted claw, a bent chisel at the butt."""
    def enamel(M):
        under = bare_steel(M, (0.29, 0.285, 0.275), rust=0.7)
        return M.finish(*painted(M, (0.016, 0.036, 0.068), under, chip=0.75, dirt=0.8), bump_cm=0.05)
    bar = mat('BarPaint', enamel)
    tp = mat('BarTape', lambda M: M.finish(*tape(M, (0.019, 0.019, 0.020), 1.9), bump_cm=0.11, bevel=0.0))
    hx = hexagon(0.98)

    def flat(w, t, n=5.0):
        return ellipse(w, t, n)

    def lerp(a, b, f):
        return a * (1 - f) + b * f
    rings = []
    # butt: chisel, bent 22 degrees down and flared
    ch = [(-9.0, 1.75, 0.10), (-8.6, 1.78, 0.16), (-7.0, 1.70, 0.34), (-5.0, 1.45, 0.62), (-3.0, 1.18, 0.86)]
    a0 = math.radians(22)
    for s, w, t in ch:
        d = -s - 1.0
        c = (-1.0 - d * math.cos(a0), 0, -d * math.sin(a0) + 0.0)
        rings.append((c, (0, 1, 0), (-math.sin(a0) * 1.0, 0, math.cos(a0)), flat(w, t)))
    for i, f in enumerate((0.0, 0.35, 0.7, 1.0)):
        a = a0 * (1 - f)
        rings.append(((-1.0 + 2.6 * f, 0, 0), (0, 1, 0), (-math.sin(a), 0, math.cos(a)), lerp(flat(1.06, 0.95, 3.0), hx, f)))
    for x in np.linspace(4, 60, 16):
        rings.append(((x, 0, 0), (0, 1, 0), (0, 0, 1), hx))
    # goose-neck: rises a little, then curls right over towards +Z
    c0, R1 = np.array([61.0, 0.0, 4.6]), 4.6
    N = 26
    for i in range(N + 1):
        f = i / N
        a = math.radians(178) * f
        c = c0 + R1 * np.array([math.sin(a), 0, -math.cos(a)])
        up = np.array([-math.sin(a), 0, math.cos(a)])
        g = min(max((f - 0.42) / 0.58, 0), 1)
        g = g * g * (3 - 2 * g)
        rings.append((c, (0, 1, 0), up, lerp(hx, flat(1.72, 0.60, 4.5), g)))
    a = math.radians(178)
    d = np.array([math.cos(a), 0, math.sin(a)]); up = np.array([-math.sin(a), 0, math.cos(a)])
    end = c0 + R1 * np.array([math.sin(a), 0, -math.cos(a)])
    for s, w, t, dip in ((1.2, 1.85, 0.50, 0.0), (2.6, 1.98, 0.37, 0.05), (4.0, 2.05, 0.24, 0.16), (5.2, 2.05, 0.12, 0.32), (5.6, 2.0, 0.05, 0.4)):
        rings.append((end + d * s + up * dip, (0, 1, 0), up, flat(w, t)))
    body = obj('bar', *sweep(rings), bar, 28)
    # nail slot in the claw (V, from the tip) and the small one in the chisel
    tip = end + d * 6.2
    base = end + d * 0.3
    slot = np.array([[tip[0], 0.62], [tip[0], -0.62], [base[0], -0.10], [base[0] + 0.12, 0.0], [base[0], 0.10]])
    V = [(x, y, z) for z in (end[2] - 1.6, end[2] + 1.6) for x, y in slot]
    n = len(slot)
    F = [tuple(range(n)), tuple(reversed(range(n, 2 * n)))] + [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)]
    boolean(body, obj('cut', V, F, bar))
    tp_o = obj('tape', *sweep([(c, u, v, s * (1 + 0.012 * np.sin(3 * TH + c[0]))[:, None]) for c, u, v, s in
                              rounded(3.5, 32.0, 0.5 * (hexagon(1.14, 1.12) + circle(1.2)), 0.16, 3, np.linspace(4.5, 31, 38))], cap=(False, False)), tp, 60)
    return [body, tp_o], dict(main=25.0, second=12.5)


def build_machete():
    """Latin-pattern machete: 46 cm of 2.6 mm carbon steel, full tang, moulded scales with three rivets."""
    def blade_surface(M):
        col, rough, metal, h = bare_steel(M, (0.105, 0.105, 0.108), rust=0.55, rust_bias=-0.02)
        # the ground edge: bright steel, ragged where it has been sharpened by hand
        near = M.n('ShaderNodeAttribute', attribute_name='edged').outputs['Fac']
        lvl = M.add(near, M.mul(M.sub(M.noise(0.9, 4), 0.5), 0.34))
        g = M.mul(M.ramp(lvl, 0.62, 0.50), M.ramp(M.X, 15.2, 16.4))
        streak = M.noise(6.0, 3, 0.5, vec=M.vec(3.0, 1.0, 0.16))
        bright = M.mix(M.ramp(streak, 0.3, 0.7), (0.52, 0.515, 0.50), (0.34, 0.335, 0.33))
        rub = M.ramp(M.add(M.noise(0.16, 5, 0.62, 0.5), M.mul(M.edges(0.10, 0.01, 0.12), 0.25)), 0.52, 0.72)
        col = M.mix(M.mul(rub, 0.55), col, (0.27, 0.268, 0.262))
        col = M.mix(M.mul(g, 0.92), col, bright)
        rough = M.mixf(g, M.sub(rough, M.mul(rub, 0.05)), M.ramp(streak, 0.2, 0.8, 0.20, 0.36))
        metal = M.maxi(metal, M.mul(g, 0.97))
        blood = M.mul(M.ramp(M.add(M.noise(0.33, 7, 0.68, 0.5), M.ramp(M.X, 34, 60, 0.0, 0.10)), 0.625, 0.665), 1.0)
        col = M.mix(M.mul(blood, 0.85), col, (0.040, 0.0065, 0.004))
        rough = M.mixf(blood, rough, 0.42)
        metal = M.mixf(blood, metal, 0.0)
        return M.finish(col, rough, metal, M.add(M.mul(h, 0.7), M.mul(streak, 0.05)), bump_cm=0.03, bevel=0.03)

    def polymer(M):
        n = M.noise(6.0, 4, 0.6)
        stip = M.ramp(M.cells(7.5), 0.02, 0.11)
        side = M.ramp(M.math('ABSOLUTE', M.Y), 0.7, 1.15)
        zone = M.mul(side, M.mul(M.ramp(M.X, 1.8, 2.4), M.ramp(M.X, 12.2, 11.6)))
        worn = M.ramp(M.add(M.noise(0.6, 5), M.mul(M.edges(0.22, 0.01, 0.15), 0.3)), 0.52, 0.78)
        col = M.mix(worn, (0.020, 0.020, 0.021), (0.062, 0.060, 0.058))
        dust = M.mul(M.inv(stip), zone)
        col = M.mix(M.mul(dust, 0.5), col, (0.115, 0.095, 0.070))
        rough = M.sub(M.ramp(n, 0.2, 0.8, 0.58, 0.74), M.mul(worn, 0.12))
        return M.finish(col, rough, 0.0, M.add(M.mul(n, 0.12), M.mul(M.mul(stip, zone), 0.6)), bump_cm=0.05, bevel=0.08)

    def brass(M):
        col, rough, _, h = bare_steel(M, (0.42, 0.30, 0.12), rust=0.2)
        col = M.mix(M.ramp(M.noise(1.8, 5), 0.45, 0.7), (0.46, 0.33, 0.14), (0.16, 0.11, 0.05))
        return M.finish(col, rough, 1.0, h, bump_cm=0.02)
    steel, poly, rivet = mat('BladeSteel', blade_surface), mat('Scales', polymer), mat('Rivet', brass)

    # blade: stations along X, each a spine-to-edge strip on both sides: flat, then ground down over the last 9.5 mm.
    # Loops sit at fixed distances from the edge, so the grind line is one clean fold.
    L0, L1 = 13.9, 64.0

    def spine(x): return -2.15 - 0.20 * math.sin(math.pi * min(max((x - 14) / 50, 0), 1))

    def edge(x):
        f = min(max((x - 15.5) / 32.0, 0), 1); f = f * f * (3 - 2 * f)
        z = 1.95 + 1.75 * f
        t = max(0.0, (x - 49.0) / (L1 - 49.0))
        return -2.05 + (z + 2.05) * math.sqrt(max(0.0, 1.0 - t ** 2.5))
    grind = 0.95
    t = 1.0 - np.linspace(0, 1, 26) ** 2                                   # stations crowd towards the point
    xs = list(np.linspace(0.4, 13.3, 8)) + [13.85, 13.95, 14.3] + list(np.linspace(15, 49, 28)) + sorted(49.0 + (L1 - 49.0) * t)[1:]
    V, F, ED = [], [], []
    for x in xs:
        tang = x < L0
        zs, ze = (-1.0, 1.0) if tang else (spine(x), edge(x))
        ze = max(ze, zs + 0.03)
        span = ze - zs
        g = min(grind, span * 0.92)
        ds = [span, span - min(0.05, span * 0.02), g + (span - g) * 0.66, g + (span - g) * 0.33, g * 1.04, g, g * 0.6, g * 0.25, 0.0]
        taper = 1.0 - 0.42 * max(0.0, (x - 20) / 44)
        for side in (1, -1):
            for i, d in enumerate(ds):
                half = 0.135 * taper * (0.80 if i == 0 else 1.0)
                if not tang and x > 15.0:
                    half = max(half * min(1.0, d / grind), 0.0035)
                V.append((x, side * half, ze - d))
                ED.append(9.0 if tang else d)
    m = len(ds); stride = 2 * m
    for i in range(len(xs) - 1):
        for sd in range(2):
            for j in range(m - 1):
                a = i * stride + sd * m + j
                q = (a, a + 1, a + 1 + stride, a + stride)
                F.append(q if sd == 0 else q[::-1])
        a, b = i * stride, i * stride + m
        F.append((a, a + stride, b + stride, b))                          # spine
        a, b = i * stride + m - 1, i * stride + 2 * m - 1
        F.append((a, b, b + stride, a + stride))                          # edge
    for i in (0, len(xs) - 1):
        o0 = i * stride
        loop = [o0 + j for j in range(m)] + [o0 + m + j for j in reversed(range(m))]
        F.append(tuple(loop if i else loop[::-1]))
    blade = obj('blade', V, F, steel, 24)
    at = blade.data.attributes.new('edged', 'FLOAT', 'POINT')
    at.data.foreach_set('value', np.asarray(ED, np.float32))

    # scales: one moulded handle with a palm swell, finger groove and a beak at the butt
    st = []
    for x, a, b, zc in smooth_stations(((-0.62, 0.55, 0.95, 0.28), (-0.5, 0.86, 1.40, 0.30), (-0.2, 1.04, 1.66, 0.32), (0.5, 1.16, 1.84, 0.34), (1.6, 1.20, 1.80, 0.26),
                        (3.0, 1.18, 1.62, 0.08), (4.8, 1.24, 1.62, -0.04), (6.6, 1.28, 1.68, -0.06), (8.4, 1.25, 1.64, -0.02), (10.0, 1.18, 1.56, 0.02),
                        (11.4, 1.14, 1.62, 0.10), (12.5, 1.16, 1.86, 0.22), (13.2, 1.12, 2.00, 0.28), (13.55, 0.98, 1.92, 0.28), (13.7, 0.72, 1.70, 0.28)), 3):
        st.append((x, ellipse(a, b, 2.7), 0.0, zc))
    grip = obj('scales', *sweep(straight(st)), poly, 40)
    parts = [blade, grip]
    for x in (2.6, 7.0, 11.0):
        r = [((x, y, 0.02), (1, 0, 0), (0, 0, 1), circle(q)) for y, q in ((-1.31, 0.05), (-1.30, 0.30), (-1.22, 0.37), (1.22, 0.37), (1.30, 0.30), (1.31, 0.05))]
        parts.append(obj('rivet', *sweep(r), rivet, 40))
    return parts, dict(main=7.0, second=7.0)


def build_fireaxe():
    """Pick-head fire axe: 2.7 kg head, 86 cm hickory haft with a swell at the butt."""
    haft = mat('Haft', lambda M: M.finish(*wood(M, grip=(10.0, 38.0)), bump_cm=0.045, bevel=0.0))

    def head_paint(M):
        under = bare_steel(M, (0.33, 0.325, 0.315), rust=0.55)
        col, rough, metal, h = painted(M, (0.27, 0.012, 0.009), under, chip=0.66, dirt=0.75, edge_r=0.22)
        # ground bare towards the cutting edge and the point of the pick
        lim = M.add(M.mul(M.math('POWER', M.math('ABSOLUTE', M.sub(M.X, 80.4)), 2.0), -0.030), 14.7)
        wob = M.mul(M.sub(M.noise(0.8, 5), 0.5), 0.9)
        g = M.maxi(M.ramp(M.sub(M.Z, M.add(lim, wob)), 0.0, 0.12), M.ramp(M.add(M.Z, wob), -11.4, -11.7))
        streak = M.noise(5.0, 3, 0.5, vec=M.vec(2.6, 1.0, 0.2))
        bright = M.mix(M.ramp(streak, 0.3, 0.7), (0.50, 0.49, 0.475), (0.30, 0.295, 0.285))
        spot = M.ramp(M.noise(0.9, 7, 0.68), 0.60, 0.70)
        bright = M.mix(M.mul(spot, 0.7), bright, (0.20, 0.080, 0.030))
        col = M.mix(g, col, bright)
        rough = M.mixf(g, rough, M.add(M.ramp(streak, 0.2, 0.8, 0.22, 0.38), M.mul(spot, 0.4)))
        metal = M.mixf(g, metal, M.sub(1.0, M.mul(spot, 0.7)))
        h = M.mixf(g, h, M.add(0.25, M.mul(streak, 0.05)))
        return M.finish(col, rough, metal, h, bump_cm=0.06, bevel=0.07)
    steel = mat('HeadPaint', head_paint)

    def curve(x):                                                          # the haft's gentle S
        return 0.75 * math.sin((x - 6) / 80 * 2 * math.pi) * min(1.0, max(0.0, (76 - x) / 20)) * 0.8
    st = []
    for x, a, b in ((-0.05, 0.75, 1.35), (0.06, 1.05, 1.85), (0.35, 1.28, 2.18), (1.2, 1.42, 2.38), (3.0, 1.42, 2.30), (5.5, 1.32, 2.00), (8.0, 1.24, 1.78)):
        st.append((x, ellipse(a, b, 2.3), 0, curve(x) - 0.45 * max(0, (6 - x) / 6)))
    for x in np.linspace(11, 72, 30):
        f = (x - 11) / 61
        st.append((x, ellipse(1.22 + 0.10 * f, 1.74 + 0.36 * f, 2.3), 0, curve(x)))
    for x, a, b in ((75, 1.30, 2.35), (78, 1.22, 2.45), (83.2, 1.18, 2.4), (84.6, 1.16, 2.38), (84.8, 1.05, 2.25)):
        st.append((x, ellipse(a, b, 2.6), 0, 0))
    wood_o = obj('haft', *sweep(straight(st)), haft, 45)

    # head: sections up the Z axis, long side along X; the eye is round the haft at x = 80.4
    def bar(cx, lx, ly, n=4.0):
        return cx, ellipse(ly, lx, n)
    rings = []
    XC = 80.4
    for z, cx, lx, ly, n in ((-14.6, 0.9, 0.10, 0.10, 2), (-14.3, 0.88, 0.22, 0.20, 2.2), (-13.0, 0.75, 0.55, 0.42, 2.8), (-10.5, 0.5, 1.05, 0.72, 3.2), (-7.5, 0.25, 1.60, 1.02, 3.6),
                             (-5.0, 0.1, 2.15, 1.30, 4), (-3.7, 0.0, 2.75, 1.58, 4.5), (-3.2, 0.0, 3.05, 1.84, 5), (-2.4, 0, 3.15, 1.98, 5), (0, 0, 3.15, 2.02, 5), (2.4, 0, 3.15, 1.96, 5),
                             (3.2, 0.0, 3.05, 1.80, 5), (3.8, 0.0, 2.85, 1.52, 4.5), (5.5, 0.0, 2.95, 1.20, 4.2), (8.0, 0.0, 3.55, 0.95, 4.2), (11.0, 0.0, 4.55, 0.70, 4.5), (13.6, 0.0, 5.55, 0.46, 5), (15.4, 0.0, 6.15, 0.27, 6), (16.6, 0, 6.4, 0.04, 6)):
        rings.append(((XC + cx, 0, z), (0, 1, 0), (1, 0, 0), ellipse(ly, lx, n)))
    V, F = sweep(rings)
    V = np.asarray(V)
    # bow the cutting edge: the middle stands out further than the corners
    f = np.clip((V[:, 2] - 8.0) / 8.6, 0, 1)
    V[:, 2] += f * (0.55 - 0.040 * (V[:, 0] - XC) ** 2)
    head = obj('head', V, F, steel, 30)
    # collar lip under the head, and the steel wedge showing in the top of the haft
    wedge_o = obj('wedge', *sweep([((84.7, 0, 0), (0, 1, 0), (0, 0, 1), ellipse(0.16, 1.7, 5)), ((84.98, 0, 0), (0, 1, 0), (0, 0, 1), ellipse(0.13, 1.65, 5))]), steel, 40)
    return [wood_o, head, wedge_o], dict(main=33.0, second=12.0)


BUILD = dict(Pipe=build_pipe, Crowbar=build_crowbar, Machete=build_machete, FireAxe=build_fireaxe)


# ------------------------------------------------------------------ unwrap, bake, export
def join(parts, name):
    for o in bpy.context.selected_objects:
        o.select_set(False)
    for o in parts:
        o.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    o = bpy.context.view_layer.objects.active
    o.name = o.data.name = name
    m = o.modifiers.new('tri', 'TRIANGULATE'); m.min_vertices = 4
    try:
        m.keep_custom_normals = True
    except AttributeError:
        pass
    apply(o)
    return o


def unwrap(o):
    bpy.context.view_layer.objects.active = o
    o.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=math.radians(58), island_margin=0.003, area_weight=0.6, correct_aspect=True, scale_to_bounds=False)
    bpy.ops.uv.select_all(action='SELECT')
    bpy.ops.uv.pack_islands(rotate=True, margin=0.004)
    bpy.ops.object.mode_set(mode='OBJECT')


def bake(o, name, out):
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'; sc.cycles.device = 'CPU'
    sc.cycles.use_denoising = False
    sc.render.bake.margin = 12
    sc.render.bake.normal_g = 'NEG_Y'                    # DirectX, which is what Unreal reads
    files = {}
    for key, kind, spp in (('D', 'EMIT', 4), ('ORM', 'EMIT', 6), ('N', 'NORMAL', 8)):
        if key not in os.environ.get('BAKE_ONLY', 'D,ORM,N').split(','):
            files[key] = bpy.data.images.new('none', 4, 4); continue
        img = bpy.data.images.new('T_AH_%s_%s' % (name, key), SIZE, SIZE, alpha=False, float_buffer=False)
        img.colorspace_settings.name = 'sRGB' if key == 'D' else 'Non-Color'
        for slot in o.material_slots:
            if not slot.material or slot.material.name not in MATS:
                continue
            M = MATS[slot.material.name]
            M.mode('shade' if key == 'N' else key)
            nd = M.t.nodes.get('BAKE') or M.n('ShaderNodeTexImage'); nd.name = 'BAKE'
            nd.image = img; M.t.nodes.active = nd
        sc.cycles.samples = spp
        bpy.ops.object.bake(type=kind, use_clear=True)
        img.filepath_raw = os.path.join(out, img.name + '.png'); img.file_format = 'PNG'; img.save()
        files[key] = img
        print('baked', img.name, flush=True)
    return files


def baked_material(name, files):
    m = bpy.data.materials.new('M_AH_' + name); m.use_nodes = True
    t = m.node_tree; bs = t.nodes['Principled BSDF']

    def tex(key):
        n = t.nodes.new('ShaderNodeTexImage'); n.image = files[key]; return n
    t.links.new(tex('D').outputs[0], bs.inputs['Base Color'])
    s = t.nodes.new('ShaderNodeSeparateColor'); t.links.new(tex('ORM').outputs[0], s.inputs[0])
    t.links.new(s.outputs[1], bs.inputs['Roughness']); t.links.new(s.outputs[2], bs.inputs['Metallic'])
    # DirectX -> OpenGL for Blender's own preview
    sn = t.nodes.new('ShaderNodeSeparateColor'); t.links.new(tex('N').outputs[0], sn.inputs[0])
    iv = t.nodes.new('ShaderNodeMath'); iv.operation = 'SUBTRACT'; iv.inputs[0].default_value = 1.0; t.links.new(sn.outputs[1], iv.inputs[1])
    c = t.nodes.new('ShaderNodeCombineColor'); t.links.new(sn.outputs[0], c.inputs[0]); t.links.new(iv.outputs[0], c.inputs[1]); t.links.new(sn.outputs[2], c.inputs[2])
    nm = t.nodes.new('ShaderNodeNormalMap'); t.links.new(c.outputs[0], nm.inputs[1]); t.links.new(nm.outputs[0], bs.inputs['Normal'])
    return m


def preview(o, name, folder):
    sc = bpy.context.scene
    w = bpy.data.worlds.new('w'); sc.world = w; w.use_nodes = True
    w.node_tree.nodes['Background'].inputs[0].default_value = (0.32, 0.33, 0.36, 1); w.node_tree.nodes['Background'].inputs[1].default_value = 0.55
    lamps = []
    for loc, e, size, col in (((0.2, -1.2, 1.3), 34, 0.6, (1, 0.95, 0.88)), ((1.2, 0.9, 0.6), 16, 0.25, (0.8, 0.88, 1.0)), ((-0.6, 0.6, 1.2), 9, 0.4, (1, 1, 1))):
        l = bpy.data.objects.new('l', bpy.data.lights.new('l', 'AREA')); l.data.energy = e; l.data.size = size; l.data.color = col
        l.location = loc; l.rotation_mode = 'QUATERNION'; l.rotation_quaternion = (Vector((0.42, 0, 0)) - l.location).to_track_quat('-Z', 'Y')
        bpy.context.collection.objects.link(l); lamps.append(l)
    cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); bpy.context.collection.objects.link(cam); sc.camera = cam
    cam.data.clip_start = 0.01
    sc.cycles.samples = 48; sc.cycles.use_denoising = True
    sc.view_settings.view_transform = 'AgX'
    L = max(v.co.x for v in o.data.vertices)
    for tag, c, look, lens, res in (('full', (L / 2, -1.25, 0.35), (L / 2, 0, 0.02), 42, (1600, 520)),
                                    ('head', (L - 0.02, -0.42, 0.20), (L - 0.08, 0, 0.03), 50, (1000, 760)),
                                    ('grip', (0.02, -0.42, 0.16), (0.15, 0, 0.0), 50, (1000, 760))):
        cam.location = c; cam.rotation_mode = 'QUATERNION'; cam.data.lens = lens
        cam.rotation_quaternion = (Vector(look) - Vector(c)).to_track_quat('-Z', 'Y')
        sc.render.resolution_x, sc.render.resolution_y = res
        sc.render.filepath = os.path.join(folder, '%s_%s.png' % (name, tag))
        bpy.ops.render.render(write_still=True)


def main():
    os.makedirs(OUT, exist_ok=True)
    for name in WHICH:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        MATS.clear()
        parts, info = BUILD[name]()
        o = join(parts, 'SM_AH_' + name)
        unwrap(o)
        print(name, len(o.data.polygons), 'triangles; hands', info, flush=True)
        files = bake(o, name, OUT)
        m = baked_material(name, files)
        o.data.materials.clear(); o.data.materials.append(m)
        for p in o.data.polygons:
            p.material_index = 0
        for x in bpy.context.selected_objects:
            x.select_set(False)
        o.select_set(True)
        bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, 'SM_AH_%s.fbx' % name), use_selection=True, object_types={'MESH'},
                                 axis_forward='-Z', axis_up='Y', mesh_smooth_type='FACE', add_leaf_bones=False,
                                 bake_anim=False, path_mode='STRIP')
        if PREVIEW:
            os.makedirs(PREVIEW, exist_ok=True)
            preview(o, name, PREVIEW)


main()
