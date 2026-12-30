"""build_arm_hair_blender.py - the hair on his forearms and the backs of his hands. Every one's a strand rooted in the skin, and moves with it.
    python build_arm_hair_blender.py <op_body.fbx> <out dir>       -> SKM_AH_ArmHair_L.fbx, SKM_AH_ArmHair_R.fbx
The body's a MetaHuman and so is anything made from it: neither goes in the repo. arm_hair_ue59.py brings them in; UOperatorArmsComponent wears them.
Colour: R a number for each hair, G how far along it (0 the root)."""
import math
import os
import random
import sys

import bpy
import bmesh
from mathutils import Vector, noise

SRC, OUT = sys.argv[-2], sys.argv[-1]
THICK = dict(arm=17., hand=6.5, finger=9.)                                 # hairs to a square cm where it's thickest. A real arm has more, but thinner
S = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(min(max((x - a) / (b - a), 0.), 1.))


def make(side):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=SRC)
    body = next(o for o in bpy.data.objects if o.type == "MESH")
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    me, R = body.data, random.Random("hair " + side)
    at = lambda n: arm.data.bones[n + "_" + side].head_local.copy()
    M = arm.matrix_world.inverted() @ body.matrix_world                    # the body, in the skeleton's own space
    P, N3 = [M @ v.co for v in me.vertices], M.to_3x3()
    names = [g.name for g in body.vertex_groups]
    W = [[(g.group, g.weight) for g in v.groups if g.weight > 1e-4] for v in me.vertices]
    elbow, wrist, knuckle, tip = at("lowerarm"), at("hand"), at("middle_01"), at("middle_03")
    along = (wrist - elbow).normalized()
    hand = (knuckle - wrist).normalized()
    curl = tip - knuckle
    palm = (curl - hand * curl.dot(hand)).normalized()                     # fingers at rest hang towards the palm
    back, thumb = -palm, at("thumb_02") - wrist
    thumb = (thumb - hand * thumb.dot(hand)).normalized()
    long_ = (wrist - elbow).length
    unit = long_ / 26.                                                      # what a centimetre is here: his forearm's 26 of them
    part = {}
    for i, g in enumerate(names):
        if g.endswith("_" + side):
            b = g[:-2]
            part[i] = "arm" if b.startswith(("lowerarm", "wrist")) else "finger" if b.split("_")[0] in ("index", "middle", "ring", "pinky") and "_01" in b else "hand" if b == "hand" or "metacarpal" in b else None
    bm, col, made, norm = bmesh.new(), None, [], []
    col = bm.loops.layers.color.new("Col")
    n = 0
    for f in me.polygons:
        V = list(f.vertices)
        sums = {}
        for v in V:
            for g, w in W[v]:
                k = part.get(g)
                sums[k] = sums.get(k, 0.) + w / len(V)
        k = max(sums, key=sums.get)
        if not k or sums[k] < .5:
            continue
        no = (N3 @ f.normal).normalized()
        for a in range(1, len(V) - 1):
            T = (V[0], V[a], V[a + 1])
            A, B, C = (P[v] for v in T)
            area = (B - A).cross(C - A).length / 2 / unit / unit
            c = (A + B + C) / 3
            d = no.dot(back)
            if k == "arm":
                t = (c - elbow).dot(along) / long_
                if t < -.02:
                    continue
                few = (.10 + .90 * S(-.55, .35, d + .35 * no.dot(thumb))) * S(-.02, .16, t) * (1. - .45 * S(.80, 1., t))
            elif k == "hand":
                few = S(.35, .85, d) * (.45 + .9 * S(.1, -.5, no.dot(thumb)))         # the little finger's side has more
            else:
                few = S(.45, .85, d)
            few *= .55 + .9 * (.5 + .5 * noise.noise(c * (.45 / unit)))
            x = area * THICK[k] * few
            for _ in range(int(x) + (R.random() < x % 1.)):
                u, v = R.random(), R.random()
                if u + v > 1:
                    u, v = 1 - u, 1 - v
                p = A + (B - A) * u + (C - A) * v
                # down the arm, and round it from the thumb's side to the little finger's
                way = (along if k == "arm" else hand) * .80 - thumb * (.62 if k == "arm" else .5) + Vector((R.gauss(0, .15), R.gauss(0, .15), R.gauss(0, .15)))
                way = (way - no * way.dot(no)).normalized()
                L = unit * dict(arm=1.75, hand=.85, finger=.7)[k] * R.uniform(.35, 1.15) * (.8 + .4 * noise.noise(c * (.9 / unit) + Vector((9, 0, 0))))
                up, flat = math.radians(R.uniform(12, 38)), math.radians(R.uniform(-3, 9))
                wide = way.cross(no) * math.cos(r := R.uniform(-1.5, 1.5)) + no * math.sin(r)
                q, pts = p - no * .02 * unit, []
                for s in range(5):
                    pts.append(q)
                    g = up + (flat - up) * (s / 4) ** .7
                    q = q + (way * math.cos(g) + no * math.sin(g)) * (L / 4)
                    way = (way + Vector((R.gauss(0, .05), R.gauss(0, .05), R.gauss(0, .05)))).normalized()
                w0, wt = unit * R.uniform(.0045, .0085), {}
                for q_, bary in zip(T, (1 - u - v, u, v)):
                    for g, w in W[q_]:
                        wt[g] = wt.get(g, 0.) + w * bary
                tone, last = R.random(), None
                for s, q in enumerate(pts):
                    w = w0 * (1. - .85 * (s / 4) ** 1.6)
                    row = [bm.verts.new(q - wide * w), bm.verts.new(q + wide * w)] if s < 4 else [bm.verts.new(q)]
                    for _v in row:
                        made.append(wt)
                        norm.append((no * .8 + wide.cross(way) * .35).normalized())
                    if last:
                        fc = bm.faces.new((last[0], last[1], row[1], row[0]) if s < 4 else (last[0], last[1], row[0]))
                        for i, lp in enumerate(fc.loops):
                            lp[col] = (tone, (s - 1 + (i > 1)) / 4, 0, 1)
                    last = row
                n += 1
    m = bpy.data.meshes.new("SKM_AH_ArmHair_" + side.upper())
    bm.to_mesh(m)
    bm.free()
    ob = bpy.data.objects.new(m.name, m)
    bpy.context.scene.collection.objects.link(ob)
    ob.matrix_world = arm.matrix_world
    m.materials.append(bpy.data.materials.new("hair"))
    used = {}
    for i, wt in enumerate(made):
        for g, w in sorted(wt.items(), key=lambda e: -e[1])[:8]:
            used.setdefault(g, []).append((i, w))
    for g, L in used.items():
        vg = ob.vertex_groups.new(name=names[g])
        for i, w in L:
            vg.add([i], w, "REPLACE")
    m.normals_split_custom_set_from_vertices(norm)
    ob.parent = arm
    ob.matrix_parent_inverse.identity()
    ob.matrix_local.identity()
    ob.modifiers.new("Armature", "ARMATURE").object = arm
    bpy.data.objects.remove(body)
    bpy.ops.object.select_all(action="DESELECT")
    e = arm
    while e:
        e.select_set(True)
        e = e.parent
    ob.select_set(True)
    out = os.path.join(OUT, m.name + ".fbx")
    bpy.ops.export_scene.fbx(filepath=out, use_selection=True, object_types={"ARMATURE", "MESH", "EMPTY"}, add_leaf_bones=False, bake_anim=False, mesh_smooth_type="FACE", colors_type="LINEAR", axis_forward="-Z", axis_up="Y", use_armature_deform_only=False,
                             apply_unit_scale=True)
    print("%s: %d hairs, %d triangles, size %s" % (m.name, n, sum(len(f.vertices) - 2 for f in m.polygons), tuple(round(v, 2) for v in ob.dimensions)))
    return out


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for s in "lr":
        make(s)
    if "--keep" in sys.argv:
        bpy.ops.wm.save_as_mainfile(filepath="/tmp/hair.blend")
