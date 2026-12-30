"""Offline grip viewer: the MetaHuman Operator's hands posed by the same maths as
UOperatorArmsComponent::SolveArm (hand placement on the grip, finger wrap, thumb aim) around the
real Glock 21 parts, rendered from the player's eye with Cycles.

Everything is in the GUN's frame in Unreal units (cm, X forward/muzzle, Y right, Z up); at the hip the
gun isn't rotated relative to the camera, so camera space == gun space here.
"""
import json
import math
import os
import sys

import numpy as np

ROOT = os.environ.get('AH_PROJECT', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
MESH_JSON = os.path.join(ROOT, 'Saved', 'Exports', 'operator_body_mesh.json')   # exported from the editor, not in git
GUN_DIR = os.environ.get('AH_GLOCK', '')
_D = json.load(open(MESH_JSON))
B = {k: np.array(v, float) for k, v in _D['bones'].items()}
V = np.array(_D['verts'], float)
T = np.array(_D['tris'], int)
DIG = ('index', 'middle', 'ring', 'pinky', 'thumb')


def unit(v):
    n = np.linalg.norm(v)
    return v / n if n > 1e-9 else v


def rot(axis, ang):
    a = unit(np.asarray(axis, float)); c, s = math.cos(ang), math.sin(ang); x, y, z = a
    return np.array([[c + x*x*(1-c), x*y*(1-c) - z*s, x*z*(1-c) + y*s],
                     [y*x*(1-c) + z*s, c + y*y*(1-c), y*z*(1-c) - x*s],
                     [z*x*(1-c) - y*s, z*y*(1-c) + x*s, c + z*z*(1-c)]])


def find_between(a, b):
    a, b = unit(a), unit(b)
    ax = np.cross(a, b); s = np.linalg.norm(ax); c = float(np.clip(a @ b, -1, 1))
    if s < 1e-9:
        return np.eye(3)
    return rot(ax / s, math.atan2(s, c))


def angle_of(Rm):
    return math.acos(float(np.clip((np.trace(Rm) - 1) / 2, -1, 1)))


def clamp_rot(Rm, max_rad):
    ang = angle_of(Rm)
    if ang <= max_rad or ang < 1e-6:
        return Rm
    w, U = np.linalg.eig(Rm)
    axis = np.real(U[:, np.argmin(np.abs(w - 1))])
    # sign: make rot(axis, ang) == Rm
    if np.linalg.norm(rot(axis, ang) - Rm) > np.linalg.norm(rot(-axis, ang) - Rm):
        axis = -axis
    return rot(axis, max_rad)


def make_from_xy(x, y):
    """FRotationMatrix::MakeFromXY: X exact, Y orthogonalised, Z = X x Y (columns)."""
    X = unit(x); Z = unit(np.cross(X, y)); Y = np.cross(Z, X)
    return np.stack([X, Y, Z], 1)


# ------------------------------------------------------------------ rig (mirrors CalibrateRig)
class Rig:
    def __init__(self, s):
        self.s = s
        g = lambda n: B['%s_%s' % (n, s)]
        self.H0 = g('hand'); self.Mid1 = g('middle_01')
        kd = unit(self.Mid1 - self.H0); pd = unit(g('pinky_01') - g('index_01'))
        chiral = unit(np.cross(kd, pd))
        self.palmar = -chiral if s == 'r' else chiral
        self.basis_rest = make_from_xy(self.Mid1 - self.H0, pd)
        self.palm_len = np.linalg.norm(self.Mid1 - self.H0)
        self.head = {d: [g('%s_0%d' % (d, j)) for j in (1, 2, 3)] for d in DIG}
        self.axis = {}; self.len = {}; self.rest = {}
        for d in DIG:
            h = self.head[d]
            self.axis[d] = unit(np.cross(unit(h[1] - h[0]), self.palmar))
            s0, s1 = h[1] - h[0], h[2] - h[1]
            self.len[d] = [np.linalg.norm(s0), np.linalg.norm(s1), 0.8 * np.linalg.norm(s1)]
            if d == 'thumb':
                self.rest[d] = [0, 0, 0]
            else:
                base = g('%s_metacarpal' % d)
                sb = lambda F, Tt: math.atan2(np.cross(unit(F), unit(Tt)) @ self.axis[d], unit(F) @ unit(Tt))
                r1 = sb(s0, s1)
                self.rest[d] = [sb(h[0] - base, s0), r1, 0.6 * r1]
        th = self.head['thumb']; tdir = unit(th[1] - th[0])
        toc = (self.H0 + 0.6 * (self.Mid1 - self.H0)) - th[0]; toc -= tdir * (toc @ tdir)
        self.opp_axis = unit(np.cross(tdir, toc))
        self.thumb_rest_dir = unit(th[2] - th[1])
        self.lowerarm = g('lowerarm')
        self._skin()

    def _skin(self):
        """Rigid-ish skinning of the hand's vertices to the nearest finger / palm bones."""
        fore = unit(self.H0 - self.lowerarm)
        near = np.linalg.norm(V - self.H0, axis=1) < 22
        along = (V - self.H0) @ fore
        near = np.linalg.norm(V - self.H0, axis=1) < 30
        rad = np.linalg.norm((V - self.H0) - np.outer(along, fore), axis=1)
        sel = np.nonzero(near & (along > -18.0) & ((along > -3.0) | (rad < 6.5)))[0]
        segs = []   # (bone key, a, b)
        for d in DIG:
            h = self.head[d]
            tip = h[2] + 0.8 * (h[2] - h[1])
            pts = [h[0], h[1], h[2], tip]
            for j in range(3):
                segs.append(((d, j), pts[j], pts[j + 1]))
            if d != 'thumb':
                segs.append((('hand', 0), self.H0, h[0]))
        segs.append((('hand', 0), self.H0, self.head['thumb'][0]))
        segs.append((('fore', 0), self.H0 - fore * 20.0, self.H0 - fore * 1.5))
        P = V[sel]
        dist = np.empty((len(sel), len(segs)))
        for i, (_, a, b) in enumerate(segs):
            ab = b - a; t = np.clip(((P - a) @ ab) / (ab @ ab), 0, 1)
            dist[:, i] = np.linalg.norm(P - (a + t[:, None] * ab), axis=1)
        order = np.argsort(dist, axis=1)[:, :2]
        d0 = dist[np.arange(len(sel)), order[:, 0]]; d1 = dist[np.arange(len(sel)), order[:, 1]]
        w0 = 1.0 / np.maximum(d0, 0.05) ** 4; w1 = 1.0 / np.maximum(d1, 0.05) ** 4
        self.sel = sel
        self.vbones = [(segs[order[k, 0]][0], segs[order[k, 1]][0]) for k in range(len(sel))]
        self.vw = np.stack([w0 / (w0 + w1), w1 / (w0 + w1)], 1)
        s = set(sel.tolist())
        self.tris = [t for t in T if t[0] in s and t[1] in s and t[2] in s]
        remap = {v: i for i, v in enumerate(sel)}
        self.tris = np.array([[remap[a] for a in t] for t in self.tris])


# ------------------------------------------------------------------ pose (mirrors SolveArm hand part)
DEF = dict(palm_pad=1.2, finger_pad=0.9, grip_along=0.92, joint_curl=(55, 70, 45), anat=(86, 104, 78),
           gains=(1, 1, .95, .9), limits=(.85, .95, .9, .85, .8), relax=0.075, thumb_aim_max=55,
           thumb_curl_scale=0.45, thumb_opp=35)


def wrap_oval(A, Bd, L):
    P = lambda t: np.array([A * math.cos(t), Bd * math.sin(t)])
    th = math.pi; at = P(th); prev = np.array([0, 1.0]); out = []
    for l in L:
        t = th; best = at; found = False; bestd = 0
        for _ in range(600):
            nx = t - 0.01; q = P(nx); d = np.linalg.norm(q - at)
            if d >= l:
                d0 = np.linalg.norm(P(t) - at); al = (l - d0) / (d - d0) if d - d0 > 1e-6 else 1
                t = t - 0.01 * min(max(al, 0), 1); best = P(t); found = True; break
            if d > bestd: bestd = d; best = q
            t = nx
        dr = unit(best - at); cr = prev[0] * dr[1] - prev[1] * dr[0]
        b = max(0.0, -math.atan2(cr, prev @ dr))
        if not found: b = max(b, math.pi / 2)
        out.append(b); at = best; th = t if found else th - math.pi; prev = dr
    return out


def solve_hand(rig, tgt, P=DEF, shoulder=None):
    """tgt: grip, axis, radius, depth, curl, index_curl, hint (or None), thumb_curl, thumb_opp, thumb_aim, fist"""
    axis = unit(tgt['axis'])
    hint = unit(tgt['hint']) if tgt.get('hint') is not None else unit(tgt['grip'] - shoulder)
    fwd = unit(hint - axis * (hint @ axis))
    Qh = make_from_xy(fwd, -axis) @ rig.basis_rest.T
    R = tgt['radius']; Dp = max(tgt.get('depth', 0), R)
    along = tgt.get('grip_along', P['grip_along'])
    grip_rest = rig.H0 + along * (rig.Mid1 - rig.H0) + rig.palmar * (P['palm_pad'] + R)
    W = tgt['grip'] - Qh @ (grip_rest - rig.H0)
    bones = {('hand', 0): (rig.H0, Qh, W)}
    # forearm: from the wrist back towards the elbow (below and outside the shoulder), no twist solve
    elbow = shoulder + np.array([8.0, 6.0 if rig.s == 'r' else -6.0, -18.0]) if shoulder is not None else W - 25 * fwd
    rest_fore = unit(rig.H0 - rig.lowerarm)
    Qf = find_between(rest_fore, unit(W - elbow))
    # keep the forearm's roll close to the hand's (twist share ~0.6)
    bones[('fore', 0)] = (rig.H0, Qf, W)
    wr, wd = R + P['finger_pad'], Dp + P['finger_pad']
    for di, d in enumerate(DIG):
        curl = tgt['index_curl'] if d == 'index' else tgt['curl']
        if tgt['curl'] > 0.5: curl *= 1 - P['relax']
        if di < 4:
            curl = min(max(curl * P['gains'][di], 0), 1 if tgt.get('fist') else P['limits'][di])
        Lb = rig.len[d]
        if d != 'thumb':
            wrap = wrap_oval(wr, wd, Lb) if wd > wr + 0.05 else None
            if wrap is None:
                arc = [2 * math.asin(min(l / (2 * wr), 1)) for l in Lb]
                wrap = [arc[0] / 2, (arc[0] + arc[1]) / 2, (arc[1] + arc[2]) / 2]
            bend = []
            for j in range(3):
                anat = math.radians(P['anat'][j])
                mx = anat if tgt.get('fist') else min(math.radians(P['joint_curl'][j] + 20), anat)
                tg = min(wrap[j], mx) * curl
                rb = rig.rest[d][j]
                bend.append(min(max(tg - rb, -abs(rb)), mx))
        else:
            if tgt.get('fist'):
                bend = [math.radians(a) * curl for a in tgt.get('fist_thumb', (10, 40, 75))]
            else:
                sc = tgt.get('thumb_curl', P['thumb_curl_scale'])
                bend = [math.radians(P['joint_curl'][j]) * curl * sc for j in range(3)]
        cum = 0; Qs = []
        for j in range(3):
            cum += bend[j]; Q = rot(rig.axis[d], cum)
            if d == 'thumb':
                opp = tgt.get('thumb_opp', P['thumb_opp'])
                Q = rot(rig.opp_axis, math.radians(opp) * curl) @ Q
            Qs.append(Qh @ Q)
        swing = np.eye(3)
        if d == 'thumb' and tgt.get('thumb_aim') is not None:
            cur = Qs[1] @ rig.thumb_rest_dir
            swing = clamp_rot(find_between(cur, tgt['thumb_aim']), math.radians(P['thumb_aim_max']))
        Qs = [swing @ q for q in Qs]
        h = rig.head[d]
        p0 = W + Qh @ (h[0] - rig.H0)
        p1 = p0 + Qs[0] @ (h[1] - h[0])
        p2 = p1 + Qs[1] @ (h[2] - h[1])
        for j, (rest_p, posed_p) in enumerate(((h[0], p0), (h[1], p1), (h[2], p2))):
            bones[(d, j)] = (rest_p, Qs[j], posed_p)
    return bones


def skin_pose(rig, bones):
    P = V[rig.sel]; out = np.zeros_like(P)
    for k in range(len(P)):
        acc = np.zeros(3)
        for slot in range(2):
            rp, Rm, pp = bones[rig.vbones[k][slot]]
            acc += rig.vw[k, slot] * (pp + Rm @ (P[k] - rp))
        out[k] = acc
    return out


# ------------------------------------------------------------------ targets (mirror AGun + GatherTargets)
GUN = dict(grip=np.array([-3.0, 0, -7]), axis=np.array([0.37, 0, 0.929]), radius=1.38, depth=2.71,
           support_offset=np.array([1.0, -0.6, -1.5]), support_radius=2.3, support_depth=4.2, support_tilt=15,
           support_hint=np.array([1, 0.15, -0.35]), thumb_aim=np.array([1, 0, -0.08]))
PIVOT_CAM = np.array([38.0, 9.0, -11.0])           # gun pivot in camera space (hip)
SHOULDER_CAM = {'r': np.array([-7.0, 18.0, -21.0]), 'l': np.array([-7.0, -18.0, -21.0])}


def default_targets(g=GUN):
    ax = unit(g['axis'])
    sup_ax = unit(ax + np.array([1.0, 0, 0]) * math.tan(math.radians(g['support_tilt'])))
    fire = dict(grip=g['grip'], axis=ax, radius=g['radius'], depth=g['depth'], curl=1.0, index_curl=0.45,
                hint=g.get('fire_hint'), thumb_curl=0.12, thumb_opp=12, thumb_aim=g['thumb_aim'],
                grip_along=g.get('fire_along', DEF['grip_along']))
    sup = dict(grip=g['grip'] + g['support_offset'], axis=sup_ax, radius=g['support_radius'],
               depth=g['support_depth'], curl=1.0, index_curl=1.0, hint=g['support_hint'], thumb_curl=0.08,
               thumb_opp=8, thumb_aim=g['thumb_aim'], grip_along=g.get('support_along', DEF['grip_along']))
    return fire, sup


# ------------------------------------------------------------------ render
def render(posed, path, cam=None, look=None, lens=40, res=(1100, 760), extra=None, handle=None):
    import bpy
    from mathutils import Vector
    bpy.ops.wm.read_factory_settings(use_empty=True)
    tp = None if handle is not None else json.load(open(os.path.join(GUN_DIR, 'g21_report.json')))['trigger_pivot']
    if handle is not None:
        bpy.ops.mesh.primitive_cylinder_add(radius=handle / 100, depth=0.5, location=(0, 0, 0.05), vertices=48)
        m = bpy.data.materials.new('h'); m.use_nodes = True
        m.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (0.08, 0.08, 0.09, 1)
        bpy.context.active_object.data.materials.append(m)
    for part, col in ([] if handle is not None else (('Frame', (0.03, 0.03, 0.03, 1)), ('Slide', (0.12, 0.12, 0.13, 1)),
                      ('Trigger', (0.05, 0.05, 0.05, 1)), ('Mag', (0.05, 0.05, 0.06, 1)))):
        bpy.ops.import_scene.fbx(filepath=os.path.join(GUN_DIR, 'SM_AH_G21_%s.fbx' % part))
        o = bpy.context.selected_objects[0]
        if part == 'Trigger':
            o.location = Vector((tp[0] / 100, -tp[1] / 100, tp[2] / 100))
        m = bpy.data.materials.new(part); m.use_nodes = True
        bs = m.node_tree.nodes['Principled BSDF']; bs.inputs['Base Color'].default_value = col
        bs.inputs['Roughness'].default_value = 0.45
        o.data.materials.clear(); o.data.materials.append(m)
    skin = bpy.data.materials.new('skin'); skin.use_nodes = True
    bs = skin.node_tree.nodes['Principled BSDF']; bs.inputs['Base Color'].default_value = (0.55, 0.33, 0.22, 1)
    bs.inputs['Roughness'].default_value = 0.5
    for name, (pts, tris) in posed.items():
        me = bpy.data.meshes.new(name)
        me.from_pydata([(p[0] / 100, -p[1] / 100, p[2] / 100) for p in pts], [], [tuple(t) for t in tris])
        me.update(); me.polygons.foreach_set('use_smooth', [True] * len(me.polygons))
        o = bpy.data.objects.new(name, me); bpy.context.collection.objects.link(o); o.data.materials.append(skin)
    camo = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); bpy.context.collection.objects.link(camo)
    c = -PIVOT_CAM if cam is None else np.asarray(cam, float)
    lk = np.array([0, 0, -6.0]) if look is None else np.asarray(look, float)
    camo.location = Vector((c[0] / 100, -c[1] / 100, c[2] / 100))
    d = Vector(((lk - c)[0], -(lk - c)[1], (lk - c)[2]))
    camo.rotation_mode = 'QUATERNION'; camo.rotation_quaternion = d.to_track_quat('-Z', 'Y')
    camo.data.lens = lens; camo.data.clip_start = 0.01
    bpy.context.scene.camera = camo
    w = bpy.data.worlds.new('w'); bpy.context.scene.world = w; w.use_nodes = True
    w.node_tree.nodes['Background'].inputs[0].default_value = (0.55, 0.52, 0.48, 1)
    w.node_tree.nodes['Background'].inputs[1].default_value = 0.9
    sun = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN')); sun.data.energy = 3.0
    sun.rotation_euler = (0.9, 0.2, 2.6); bpy.context.collection.objects.link(sun)
    sc = bpy.context.scene; sc.render.engine = 'CYCLES'; sc.cycles.samples = 16; sc.cycles.device = 'CPU'
    sc.render.resolution_x, sc.render.resolution_y = res; sc.render.filepath = path
    bpy.ops.render.render(write_still=True)


def run(g=GUN, out='view.png', views=('eye',), P=DEF):
    rigs = {s: Rig(s) for s in 'rl'}
    fire, sup = default_targets(g)
    sh = {s: SHOULDER_CAM[s] - PIVOT_CAM for s in 'rl'}
    posed = {}
    bones_r = solve_hand(rigs['r'], fire, P, sh['r'])
    bones_l = solve_hand(rigs['l'], sup, P, sh['l'])
    posed['hand_r'] = (skin_pose(rigs['r'], bones_r), rigs['r'].tris)
    posed['hand_l'] = (skin_pose(rigs['l'], bones_l), rigs['l'].tris)
    return rigs, posed
