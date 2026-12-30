"""
body_parts_ue59.py - the body that comes apart (AHLimbs.h), inside the Unreal Editor 5.9.
    py ".../body_parts_ue59.py" export     writes Saved/dev/body.fbx (the MetaHuman body; keep it out of the repo)
    (outside) python Tools/build_body_parts_blender.py Saved/dev/body.fbx Saved/dev/SKM_AH_BodyParts.fbx
    py ".../body_parts_ue59.py" import     -> /Game/AnomalyHunter/Characters/Parts: the mesh, wet flesh, trousers, blood
    py ".../body_parts_ue59.py" looks      only the materials
    py ".../body_parts_ue59.py" forms      what your left arm can grow back as (Assets/ArmForms, made by build_arm_forms.py and build_arm_forms_blender.py)
    py ".../body_parts_ue59.py" skins      everybody's skin learns to be cut away (a copy of MetaHuman's own skin material with a mask in it)
Every enemy and the mirror use it by themselves once it's there; whose skin it wears is set when they spawn.
"""
import importlib
import os
import sys

import unreal as u

sys.path.insert(0, os.path.join(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()), "Tools"))
import torn_face_ue59 as tf
importlib.reload(tf)

BODY = "/Game/AnomalyHunter/Characters/MetaHumans/Unpacked/AH_Operator/Body/SKM_MHC_AH_Operator_BodyMesh"
DST = "/Game/AnomalyHunter/Characters/Parts"
NAME = "SKM_AH_BodyParts"
tf.DST = DST
eal = u.EditorAssetLibrary


def log(m): u.log("[body parts] " + str(m))


def deep(e, code, scale):
    """the grime noise, spread so that a cut across an arm and a cut across a leg both get all of it"""
    uv = code("return float3((P.x + P.z * .37) * %f, (P.y + P.z * .53) * %f, 0);" % (scale, scale), dict(P=e.modelled()))
    k = e("ComponentMask", r=True, g=True, b=False, a=False)
    t = e("TextureSample", texture=eal.load_asset("/Game/AnomalyHunter/Hospital/Textures/T_AH_GrimeNoise"), sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    u.MaterialEditingLibrary.connect_material_expressions(uv, "", k, "")
    u.MaterialEditingLibrary.connect_material_expressions(k, "", t, "UVs")
    return (t, "RGBA")


def brink(e, code, P, F):
    """0 - 1: how near the end of something this is, for the blood round it"""
    ins = dict(P=P, F=F)
    for n in ["Cut%d" % i for i in range(5)] + ["From"]:
        ins[n] = (e("VectorParameter", parameter_name=n, default_value=u.LinearColor(0, 0, 0, 0)), "RGBA")
    return code("""float s = abs(P.x), b = 0.; float4 K = 0.; if (s > clamp(9.5 + (136. - P.z) * .764, 15.5, 36.) && P.z > 70.) K = P.x > 0. ? Cut0 : Cut1; else if (P.z < 93.) K = P.x > 0. ? Cut2 : Cut3; else if (P.z > 136.) K = Cut4;
float ragged = (F.a - .5) * 3.4 + (F.g - .5) * 2. + sin(P.x * 2.3 + P.y * 1.7) * .5;
float kl = length(K.xyz), fl = length(From.xyz);
if (kl > .5) b = max(b, smoothstep(2.6 * kl, .4, K.w - dot(P, K.xyz) / kl + ragged));
if (fl > .5) b = max(b, smoothstep(2.2 * fl, .3, dot(P, From.xyz) / fl - From.w + ragged)); return b;""", ins, 1)


def cutaway(e, code, P):
    """1 where there still is something, 0 where a blade has taken it: the other half of AHFlesh.h.
    Cut<0-4> (arm l, arm r, leg l, leg r, 4 the neck): nothing past this plane. Only, From: this is just the bit that came off, past that plane.
    Gash<0-7>: A middle, half its length; B across, half its width; C along, how deep."""
    ins = dict(P=P, Only=e("ScalarParameter", parameter_name="Only", default_value=-1.))
    for n in ["Cut%d" % i for i in range(5)] + ["From"] + ["Gash%d%s" % (i, c) for i in range(8) for c in "ABC"]:
        ins[n] = (e("VectorParameter", parameter_name=n, default_value=u.LinearColor(0, 0, 0, 0)), "RGBA")
    t = """float s = abs(P.x); float reg = 4.; if (s > clamp(9.5 + (136. - P.z) * .764, 15.5, 36.) && P.z > 70.) reg = P.x > 0. ? 0. : 1.; else if (P.z < 93.) reg = P.x > 0. ? 2. : 3.;
if (reg > 3.5 && P.z > 136.) reg = 4.; else if (reg > 3.5) reg = 5.;        // the neck and the head
float r = (sin(P.x * 5.1 + P.z * 3.3) + sin(P.y * 6.7 - P.z * 4.1) + sin(dot(P, float3(11.3, -9.1, 12.7))) * .8) * .075;      // skin tears a little, however sharp it was
float4 K = reg < .5 ? Cut0 : reg < 1.5 ? Cut1 : reg < 2.5 ? Cut2 : reg < 3.5 ? Cut3 : Cut4; float keep = 1.;
float3 J = P; { float jl = length(K.xyz); float4 E = jl > .5 ? K : From; jl = max(length(E.xyz), .001); J -= E.xyz / jl * (dot(P, E.xyz) / jl - E.w); }       // (looked up in the plane of the tear: an edge, not islands)
float jag = (sin(J.x * 1.9 + J.z * 1.1) + sin(J.y * 2.3 - J.z * 1.4 + 1.) + sin(dot(J, float3(4.1, -3.7, 3.3))) * .7 + sin(dot(J, float3(-6.3, 7.9, 5.2))) * .45) * .42;       // (how torn it is: how much longer than 1 the normal is)
float kl = length(K.xyz), fl = length(From.xyz); K.xyz /= max(kl, .001); float3 fn = From.xyz / max(fl, .001);
if (reg < 4.5 && kl > .5 && dot(P, K.xyz) - K.w > -.20 + r + jag * max(kl - 1., 0.)) keep = 0.;
if (Only > -.5 && (abs(reg - Only) > .1 || (fl > .5 && dot(P, fn) - From.w < .20 + r + jag * max(fl - 1., 0.)))) keep = 0.;
"""
    for i in range(8):
        t += """[branch] if (Gash#A.w > 0.) { float3 d = P - Gash#A.xyz; float x = dot(d, Gash#C.xyz) / Gash#A.w, y = dot(d, Gash#B.xyz) + r * .45, z = dot(d, cross(Gash#C.xyz, Gash#B.xyz));
  if (abs(x) < 1. && z > -3.5 && z < Gash#C.w + 1.2 + 4.5 * x * x && abs(y) < Gash#B.w * pow(1. - x * x, .6)) keep = 0.; }
""".replace("#", str(i))
    return code(t + "return keep;", ins, 1)


# Vertex colour (Tools/build_body_parts_blender.py): R blood, G bone 1 / marrow .5, B how deep: 0 skin, .15 fat, .3 - 1 muscle
def flesh(e, code, noise, out):
    v = dict(VC=e("VertexColor"), A=deep(e, code, .23), B=deep(e, code, .061))
    out(code("""float d = VC.b; float strand = smoothstep(.25, .8, A.a);
float3 muscle = lerp(float3(.070, .0050, .0040), float3(.215, .0175, .0125), strand) * lerp(.35, 1., smoothstep(.30, .62, d));
float3 fat = lerp(float3(.33, .185, .085), float3(.165, .032, .017), smoothstep(.30, .72, A.g * .6 + VC.r * .55));
float3 skin = lerp(float3(.185, .088, .052), float3(.115, .040, .026), A.r);
float3 c = lerp(skin, fat, smoothstep(.05, .10, d)); c = lerp(c, muscle, smoothstep(.18, .30, d));
float3 bone = lerp(float3(.52, .43, .28), float3(.30, .125, .065), smoothstep(.45, .9, B.a)); bone = lerp(float3(.085, .0055, .0042), bone, smoothstep(.70, .95, VC.g));
c = lerp(c, bone, smoothstep(.2, .45, VC.g));
float wet = smoothstep(.95, 1.30, VC.r + A.g * .55); return lerp(c, float3(.032, .0017, .0013), wet * .88);""", v), "BASE_COLOR")
    out(code("return lerp(.13, .40, saturate(A.g * A.a * 1.7)) + .12 * step(.8, VC.g) * (1. - VC.r);", dict(A=v["A"], VC=v["VC"]), 1), "ROUGHNESS")
    out(code("return lerp(float3(.26, .022, .013), float3(.20, .11, .06), smoothstep(.6, .9, VC.g)) * (1. - .8 * VC.r);", dict(VC=v["VC"])), "SUBSURFACE_COLOR")
    out(code("return .8;", dict(VC=v["VC"]), 1), "OPACITY")


MEAT = """struct Meat { uint H(int x, int y, uint s) { uint h = asuint(x) * 374761393u + asuint(y) * 668265263u + s * 1274126177u; h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16); }
float3 cells(float2 q, uint s) { int2 i = int2(floor(q)); float a = 9., b = 9.; uint w = 0u;     // how far to the edge of this one, a number of its own, how far to its middle
  for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { uint h = H(i.x + x, i.y + y, s); float2 c = float2(i) + float2(x, y) + .15 + .7 * float2(h & 0xffffu, h >> 16) / 65535.; float d = distance(q, c); if (d < a) { b = a; a = d; w = h; } else if (d < b) b = d; }
  return float3((b - a) * .5, float((w >> 5) & 0xffu) / 255., a); }
float n(float2 p) { int2 i = int2(floor(p)); float2 f = frac(p); f = f * f * (3. - 2. * f); return lerp(lerp(float(H(i.x, i.y, 1u) & 0xffffu), float(H(i.x + 1, i.y, 1u) & 0xffffu), f.x), lerp(float(H(i.x, i.y + 1, 1u) & 0xffffu), float(H(i.x + 1, i.y + 1, 1u) & 0xffffu), f.x), f.y) / 65535.; } }; Meat m;
float2 q = A.xy; float al = B.x, kind = B.y; uint seed = (uint)round(S.x); float px = max(length(fwidth(q)), abs(fwidth(al)));
float2 w = q + .22 * float2(sin(q.y * 1.7 + .6), sin(q.x * 1.9 + 2.1)), wl = w + .10 * float2(sin(al * .9 + q.y), sin(al * .8 + q.x * 1.3)), cr = q + al * float2(.71, .53);
float3 be = m.cells(w / 2.35, seed); float edge = be.x * 2.35; float3 fa = m.cells(wl / .27, seed + 3u); float fe = fa.x * .27, near_ = saturate(1.35 - px / .10); float d = VC.b;
float run = m.n(float2(al * 1.3, fa.y * 60.)), big = m.n(cr * .9 + 3.), mid = m.n(cr * 2.7), fine = m.n(cr * 9.);
"""


def cutflesh(e, code, noise, out):
    """What's made to measure while you play (AHMeat.cpp): muscle in its bellies, the bundles in them, fat, bone, tendons, vessels, gut and lung.
    Everything is worked out from where a point lies across the fibres (UV0) and along them (UV1.x), so an end shows bundles and a side shows strands."""
    v = dict(VC=e("VertexColor"), A=e("TextureCoordinate", coordinate_index=0), B=e("TextureCoordinate", coordinate_index=1), S=e("TextureCoordinate", coordinate_index=2))
    tone = """float3 mus = lerp(float3(.080, .0052, .0042), float3(.205, .0195, .0140), saturate(be.y * .50 + fa.y * .50)) * (.72 + .50 * run);
mus = lerp(mus, float3(.225, .062, .046), (1. - smoothstep(.0, .055, fe)) * (.10 + .42 * smoothstep(.35, .75, m.n(wl * 1.3 + 40.))) * near_);
float sh = (1. - smoothstep(.010 + px * .4, .050 + px * .5, edge)) * smoothstep(.38, .62, m.n(q * 1.1 + 7. + al * .2)); mus *= lerp(1., .50, 1. - smoothstep(.04, .22, edge)); mus = lerp(mus, float3(.36, .215, .160), sh * .70);
float3 lo = m.cells(cr / .34, seed + 9u); float3 fat = lerp(float3(.44, .290, .115), float3(.33, .185, .072), lo.y) * lerp(.62, 1., smoothstep(.0, .09, lo.x * .34));
float3 rind = lerp(float3(.36, .225, .170), float3(.235, .120, .085), mid);
float3 c = lerp(rind, fat, smoothstep(.05, .10, d)); c = lerp(c, mus, smoothstep(.18, .30, d));
float3 sp = m.cells(cr / .13, seed + 5u); float3 bone = lerp(float3(.43, .325, .205), float3(.30, .165, .100), mid); bone = lerp(lerp(float3(.15, .018, .012), float3(.40, .225, .125), smoothstep(.02, .20, sp.x) * .75), bone, smoothstep(.70, .95, VC.g));
c = lerp(c, bone, smoothstep(.2, .45, VC.g)); float ro = lerp(.36, .30, smoothstep(.18, .3, d)), ht = lerp(lo.x * .10, min(fe, .07) * .55 * near_ + min(edge, .12) * .15, smoothstep(.18, .30, d)); ht = lerp(ht, 0., smoothstep(.2, .45, VC.g)); ro = lerp(ro, .46, smoothstep(.2, .45, VC.g));
float st = m.n(float2(q.x * 21. + q.y * 17., al * .7));
if (kind > .5 && kind < 1.5) { c = lerp(float3(.47, .385, .285), float3(.30, .205, .145), st * .8); ro = .24; ht = st * .02; }
else if (kind > 1.5 && kind < 2.5) { c = lerp(float3(.300, .092, .068), float3(.215, .045, .034), mid); ro = .22; ht = 0.; }
else if (kind > 2.5 && kind < 3.5) { c = lerp(float3(.365, .255, .190), float3(.235, .110, .085), st * .7); ro = .26; ht = st * .01; }
else if (kind > 3.5 && kind < 4.5) { float vein = 1. - smoothstep(.012, .050, abs(m.n(cr * 1.15 + 20.) - .5)); c = lerp(float3(.400, .215, .165), float3(.290, .125, .100), big); c = lerp(c, float3(.115, .014, .016), vein * .65); c = lerp(c, float3(.36, .25, .12), smoothstep(.62, .85, mid) * .35); ro = .15; ht = mid * .03; }
else if (kind > 4.5) { float3 lu = m.cells(cr / .55, seed + 2u); c = lerp(float3(.330, .135, .125), float3(.165, .050, .055), lu.y); c = lerp(c, float3(.055, .020, .028), (1. - smoothstep(0., .05, lu.x * .55)) * .8); ro = .20; ht = lu.x * .06; }
float b = VC.r + .10 + ((big - .5) * .85 + (mid - .5) * .45 + (fine - .5) * .20) * (kind > 3.5 ? .55 : 1.); float film = smoothstep(.12, .55, b), wet = smoothstep(.50, .88, b);
c = lerp(c, c * float3(.60, .165, .135) + float3(.012, .0, .0), film * .85); c = lerp(c, float3(.038, .0021, .0016), wet * .90); ro = lerp(ro, lerp(.16, .065, wet), max(film * .6, wet)); ht *= 1. - .8 * wet; ht += wet * .012;
"""
    al = code(MEAT + tone + "return float4(c, ro);", v, 4)
    for prop, ch in (("BASE_COLOR", "rgb"), ("ROUGHNESS", "a")):
        q = e("ComponentMask", **{c: c in ch for c in "rgba"})
        u.MaterialEditingLibrary.connect_material_expressions(al, "", q, "")
        out(q, prop)
    # the bumps, from how high it is on the screen's own grid: there are no tangents on a mesh made while you play
    out(code(MEAT + tone + """float3 n = normalize(N), dx = ddx(WP), dy = ddy(WP); float hx = ddx(ht), hy = ddy(ht); float3 r1 = cross(dy, n), r2 = cross(n, dx); float det = dot(dx, r1);
float3 g = sign(det) * (hx * r1 + hy * r2); return normalize(abs(det) * n - g * saturate(1.3 - px / .075) * 1.15);""", dict(v, WP=e("WorldPosition"), N=e("VertexNormalWS"))), "NORMAL")
    out(code("float bone = smoothstep(.2, .45, VC.g); float3 c = lerp(float3(.30, .030, .018), float3(.24, .14, .08), bone); if (B.y > 3.5) c = float3(.24, .06, .045); return c * (1. - .75 * VC.r);", dict(VC=v["VC"], B=v["B"])), "SUBSURFACE_COLOR")
    out(code("return .78;", dict(VC=v["VC"]), 1), "OPACITY")
    out(code("return lerp(1., .62, smoothstep(.55, .95, VC.b));", dict(VC=v["VC"]), 1), "AMBIENT_OCCLUSION")


# ...and on the trousers: R blood, G dirt, B the folds (0 in one, 1 on top of one)
def cloth(e, code, noise, out):
    v = dict(VC=e("VertexColor"), A=noise((.05, .05)), F=noise((.21, .21), (.3, .6)))
    out(code("""float3 c = lerp(float3(.082, .100, .102), float3(.120, .140, .138), A.a * .6 + F.g * .4); c *= lerp(.42, 1.12, smoothstep(.15, .8, VC.b));
c = lerp(c, float3(.030, .023, .016), saturate(VC.g * (.45 + .8 * F.a) + smoothstep(.72, .95, A.r) * .18));
float s = VC.r * (.62 + .30 * A.g) + (F.a - .5) * .42 * saturate(VC.r * 4.); c = lerp(c, c * float3(.62, .36, .30), smoothstep(.16, .50, s));     // soaked through at the edges, thick in the middle
return lerp(c, lerp(float3(.052, .0078, .0052), float3(.018, .0021, .0015), smoothstep(.45, .85, s)), smoothstep(.34, .66, s) * .92);""", v), "BASE_COLOR")
    out(code("return lerp(.93, .60, smoothstep(.40, .75, VC.r * (.55 + .7 * F.a)));", dict(VC=v["VC"], F=v["F"]), 1), "ROUGHNESS")
    out(code("return .25;", dict(VC=v["VC"]), 1), "SPECULAR")
    out(code("return smoothstep(-.1, .55, VC.b);", dict(VC=v["VC"]), 1), "AMBIENT_OCCLUSION")
    # woven, close up; it fades out before the threads get smaller than a pixel
    out(code("float2 q = UV * 74.; float f = saturate(1.4 - 1.6 * max(fwidth(q.x), fwidth(q.y))); return normalize(float3(cos(q.x * 6.2832) * .30 * f, cos(q.y * 6.2832) * .30 * f, 1.));", dict(UV=e("TextureCoordinate"))), "NORMAL")
    out(cutaway(e, code, e.modelled()), "OPACITY_MASK")


def raw(e, code, noise, out):
    """laid over a limb that's growing. Raw 1: no skin at all; it closes in patches as Raw goes to 0"""
    r = e("ScalarParameter", parameter_name="Raw", default_value=1.)
    # strands of muscle run along the limb, whichever way that lay when it was modelled: arms hang out at an angle, legs straight down
    uv = code("""float s = abs(P.x); float arm = smoothstep(16., 22., s) * smoothstep(88., 96., P.z); float along = lerp(-P.z, s * .62 - P.z * .78, arm), across = lerp(P.x, s * .78 + P.z * .62, arm) + P.y * .85;
return float3(across * .27 + .35 * sin(along * .11), along * .021, 0);""", dict(P=e.modelled()))
    k = e("ComponentMask", r=True, g=True, b=False, a=False)
    u.MaterialEditingLibrary.connect_material_expressions(uv, "", k, "")
    t = e("TextureSample", texture=eal.load_asset("/Game/AnomalyHunter/Hospital/Textures/T_AH_GrimeNoise"), sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    u.MaterialEditingLibrary.connect_material_expressions(k, "", t, "UVs")
    v = dict(A=(t, "RGBA"), B=noise((.085, .085)), R=r)
    out(code("float3 m = lerp(float3(.050, .0036, .0030), float3(.20, .018, .013), smoothstep(.30, .72, A.a)); return lerp(m, float3(.34, .185, .12), smoothstep(.58, .80, A.g) * smoothstep(.40, .75, B.g) * .75);", v), "BASE_COLOR")
    out(code("return smoothstep(0., .16, R * 1.18 - (B.a * .6 + A.g * .4)) * .97 * step(.001, R) * Keep;", dict(v, Keep=cutaway(e, code, e.modelled())), 1), "OPACITY")
    out(code("return lerp(.11, .34, A.g);", v, 1), "ROUGHNESS")


def wrapped(e, code, P, su, sv, u0, v0):
    """the grime noise read round the trunk and along the arms, so that it doesn't smear down the flanks"""
    uv = code("float s = abs(P.x), arm = smoothstep(17., 21., s) * smoothstep(80., 88., P.z); return float3((lerp(atan2(P.x, P.y + 2.) * 12., P.x + (P.y - P.z) * .45, arm)) * %f + %f, (-P.z + P.y * .5 * arm) * %f + %f, 0);" % (su, u0, sv, v0), dict(P=P))
    k = e("ComponentMask", r=True, g=True, b=False, a=False)
    t = e("TextureSample", texture=eal.load_asset("/Game/AnomalyHunter/Hospital/Textures/T_AH_GrimeNoise"), sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    u.MaterialEditingLibrary.connect_material_expressions(uv, "", k, "")
    u.MaterialEditingLibrary.connect_material_expressions(k, "", t, "UVs")
    return (t, "RGBA")


def filth(e, code, noise, out):
    """Over a husk's skin and clothes: the colour of something that hasn't seen daylight, dirt, and what it's been eating - down the chin and the
    front, and up to the elbows. (Replaces the old M_AH_BloodGrime, whose noise read a position only the vertex shader has: that was the grain.)"""
    P, amount = e.modelled(), e("ScalarParameter", parameter_name="Amount", default_value=1.)
    A, B, F, R = [wrapped(e, code, P, *k) for k in ((.021, .021, 0., 0.), (.0075, .0075, .4, .2), (.17, .17, 0., 0.), (.093, .0060, .2, .3))]
    m = code("""float fine = lerp(F.a, F.g, .4) - .5; float ax = abs(P.x);
float mouth = exp(-(ax * ax) / 30. - pow((P.z - 153.) / 5.5, 2.)) * smoothstep(4., 9., P.y);
float mid = exp(-pow(ax / lerp(10., 6., saturate((150. - P.z) / 45.)), 2.)); float run = smoothstep(.72, .82, R.b * .62 + .40 * mid + fine * .10) * smoothstep(.04, .3, mid) * smoothstep(153., 147., P.z) * smoothstep(88., 126., P.z + (R.g - .5) * 40.) * smoothstep(0., 5., P.y);
float hands = smoothstep(30., 46., ax) * smoothstep(120., 104., P.z) * smoothstep(80., 88., P.z) * Sleeves;
float soaked = smoothstep(.48, .66, max(mouth * 1.12, hands * .80) * .62 + A.a * .38 + fine * .24);
float old = smoothstep(.76, .92, B.a + fine * .3) * .6;
return float3(max(max(run, soaked), old), F.a, A.a);""", dict(P=P, A=A, B=B, F=F, R=R, Sleeves=e("ScalarParameter", parameter_name="Sleeves", default_value=1.)))
    d = code("return float3(saturate(smoothstep(.25, 1.05, A.a * .65 + F.g * .4) * .42), .30 + .16 * A.r, 0);", dict(A=A, F=F))        # dirt, pallor
    w = wounds(e, code, P, F)
    v = dict(M=m, D=d, W=w, F=F, Amount=amount, Brink=brink(e, code, P, F))
    k = """float b = M.x * lerp(.70, .96, M.x), un = 1. - (1. - D.x) * (1. - D.y * .35); float4 o; o.a = (1. - (1. - b) * (1. - un)) * Amount;
float3 u = lerp(float3(.105, .112, .092), float3(.026, .021, .016), saturate(D.x / max(un, .01)));
float3 bl = lerp(float3(.088, .0135, .0085), float3(.026, .0026, .0017), smoothstep(.4, 1., M.x * (.6 + .6 * M.y))); o.rgb = lerp(u, bl, saturate(b / max(1. - (1. - b) * (1. - un), .001)));
float raw = saturate(W.x), deep = saturate(W.x - 1.);
#define OVER(col, al) { float al_ = saturate(al); float t_ = al_ + o.a * (1. - al_); o.rgb = (col * al_ + o.rgb * o.a * (1. - al_)) / max(t_, .001); o.a = t_; }
OVER(lerp(float3(.060, .030, .050), float3(.030, .0085, .020), W.w), W.w * .9)
OVER(float3(.115, .012, .010), W.y * .62)
OVER(lerp(float3(.120, .0062, .0045), float3(.040, .0024, .0018), smoothstep(.55, 1., W.z)), smoothstep(.0, .35, W.z) * .94)
OVER(lerp(float3(.115, .0060, .0043), float3(.034, .0020, .0015), F.g), Brink * .95)
float3 meat = lerp(float3(.215, .020, .014), float3(.105, .0065, .0050), F.g); meat = lerp(float3(.27, .075, .036), meat, smoothstep(.30, .62, raw)); meat = lerp(meat, float3(.016, .0011, .0009), deep);
OVER(meat, smoothstep(.02, .30, raw))
"""
    all_ = code(k + "return o;", v, 4)
    for prop, ch in (("BASE_COLOR", "rgb"), ("OPACITY", "a")):
        q = e("ComponentMask", **{c: c in ch for c in "rgba"})
        u.MaterialEditingLibrary.connect_material_expressions(all_, "", q, "")
        out(code("return A * Keep;", dict(A=q, Keep=cutaway(e, code, P)), 1) if ch == "a" else q, prop)
    out(code("""float r = lerp(.66, lerp(.68, .24, smoothstep(.55, 1., M.x * (.5 + .75 * M.z))), M.x);
r = lerp(r, .27, smoothstep(0., .3, W.z)); r = lerp(r, .20 + .25 * F.g * F.a, smoothstep(.02, .3, W.x)); return r;""", dict(M=m, W=w, F=F), 1), "ROUGHNESS")
    # on your own arms the light you carry is a hand's breadth away: less shine
    out(code("return lerp(.5, Shine, saturate(max(W.x, W.z) * 4.));", dict(W=w, Shine=e("ScalarParameter", parameter_name="WoundShine", default_value=.5)), 1), "SPECULAR")


def wounds(e, code, P, F):
    """AHWounds.h: raw (0-1, then 1-2 how deep), what's red round it, blood that has run, bruises"""
    ins = dict(P=P, F=F)
    for i in range(8):
        for c in "ABCD":
            q = e("VectorParameter", parameter_name="Wound%d%s" % (i, c), default_value=u.LinearColor(0, 0, 0, 0))
            ins["%s%d" % (c, i)] = (q, "RGBA")
    # smooth noise to shape things with (the texture's is too fine for something a millimetre wide), F only for the tone
    t = """struct Smooth { float h(float2 p) { return frac(sin(dot(p, float2(12.9898, 78.233))) * 43758.5453); }
float n(float2 p) { float2 i = floor(p), f = p - i; f = f * f * (3. - 2. * f); return lerp(lerp(h(i), h(i + float2(1., 0.)), f.x), lerp(h(i + float2(0., 1.)), h(i + float2(1., 1.)), f.x), f.y) - .5; } } S;
float raw = 0., deep = 0., rim = 0., run = 0., br = 0.; float n2 = F.g;
"""
    for i in range(8):
        t += """[branch] if (B#.w != 0.) { float3 d = P - A#.xyz; float z = dot(d, C#.xyz); float H = abs(A#.w), tol = 3. + H * .4;
[branch] if (dot(d, d) < (H + D#.x + 4.) * (H + D#.x + 4.)) {
float x = dot(d, B#.xyz), y0 = dot(d, cross(C#.xyz, B#.xyz)), sd0 = D#.z * 17.; float nr = smoothstep(tol + 1., tol - .5, abs(z)), W = abs(B#.w), wet = D#.y;
float slow = S.n(float2(x * .8 + sd0, y0 * .8)), fast = S.n(float2(x * 3.1, y0 * 3.1 + sd0)) + .5 * S.n(float2(x * 7.3, y0 * 7.3 + sd0));
if (A#.w > 0.) { float k = x / H, y = y0 + slow * D#.w * min(H * .35, 1.1) + fast * W * .45 * D#.w, e = saturate(1. - k * k), o = W * .5 * sqrt(e) * (1. + 1.1 * S.n(float2(x * 1.7 + sd0, 3.))) + .012, s = abs(y) / o, in_ = step(abs(k), 1.);
  raw = max(raw, nr * smoothstep(1.12, .78, s + fast * .25) * in_); deep = max(deep, nr * smoothstep(.62, .12, s + fast * .5) * in_ * saturate(W * 2.6));
  rim = max(rim, nr * smoothstep(o + .18 + W * .8, o * .8, abs(y) + slow * .25) * smoothstep(1.10, .85, abs(k)) * (.55 + .5 * n2)); }
else { float q = length(float2(x, y0)) / H * (1. + slow * .5) + fast * .30;
  if (B#.w > 0.) { raw = max(raw, nr * smoothstep(1.12, .85, q)); deep = max(deep, nr * smoothstep(.80, .40, q)); rim = max(rim, nr * smoothstep(2.5, 1.0, q) * (.55 + .5 * n2)); }
  else br = max(br, nr * W * smoothstep(1.15, .15, length(float2(x, y0)) / H + slow * .9 + S.n(float2(x * .35 + sd0, y0 * .35)) * .8) * (.75 + .5 * n2)); }
if (D#.x > .05) { float gx = cos(C#.w), gy = sin(C#.w), dn = x * gx + y0 * gy, sd = y0 * gx - x * gy, L = max(A#.w, 0.), g = abs(gy) < .12 ? (gy < 0. ? -.12 : .12) : gy;
  float from = clamp(-sd / g, -L, L) * gx, span = L * abs(gy) + max(-A#.w, W * .5) * .8, u_ = dn - from, near_ = smoothstep(tol + 3. + .3 * u_, tol, abs(z)) * smoothstep(-.12, .05, u_);
  for (int q_ = 0; q_ < 2; q_++) { float col = q_ == 0 ? 1.35 : .8; float s2 = sd + (S.n(float2(sd * .3 + sd0, u_ * .28 + q_ * 9.)) * 1.1 + S.n(float2(sd0, u_ * 1.1)) * .22) * saturate(u_ * .35);
    float c0 = floor(s2 / col + sd0 + q_ * 5.), h = S.h(float2(c0, sd0 + q_)), h2 = S.h(float2(c0 + 31., sd0 + q_)), mid = abs((c0 + .5 - sd0 - q_ * 5.) * col), len = D#.x * (q_ == 0 ? .25 + .8 * h : .06 + .28 * h * h) + .3, k = u_ / len;
    float w = (q_ == 0 ? .085 + .10 * h2 : .05 + .05 * h2) * (1. - .55 * smoothstep(.0, .8, k)) * (1. + .5 * S.n(float2(c0, u_ * .9))); float rb = min(.055 + .06 * h2, len * .09), e_ = u_ - (len - rb); w = max(e_ > 0. ? 0. : w, sqrt(max(rb * rb - e_ * e_, 0.)));
    float r_ = abs((frac(s2 / col + sd0 + q_ * 5.) - .5) * col + (h2 - .5) * (col - .5)), a_ = smoothstep(w + .03, w - .03, r_) * step(.012, w) * step(q_ == 0 ? .34 : .45, h2) * step(k, 1.) * step(mid, span + .35);
    run = max(run, a_ * near_ * (.45 + .30 * saturate(1. - r_ / max(w, .02)) + .25 * wet)); }
  run = max(run, near_ * step(u_, 1.) * smoothstep(.30 + .25 * slow, .0, u_) * step(abs(sd), span) * .8); } } }
""".replace("#", str(i))
    return code(t + "return float4(raw + deep * step(.6, raw), rim, run, br);", ins, 4)


def drop(e, code, noise, out):
    v = dict(A=noise((.05, .05)))
    out(code("return float3(.115, .0042, .0030) * (.9 + .2 * A.r);", v), "BASE_COLOR")
    out(code("return .07;", v, 1), "ROUGHNESS")
    out(code("return .6;", v, 1), "SPECULAR")


def looks():
    if not eal.does_directory_exist(DST):
        eal.make_directory(DST)
    L = dict(flesh=tf.material("M_AH_LimbFlesh", flesh, two_sided=True, shading_model=u.MaterialShadingModel.MSM_SUBSURFACE),
             cloth=tf.material("M_AH_Trousers", cloth, two_sided=True, blend_mode=u.BlendMode.BLEND_MASKED))
    tf.material("M_AH_CutFlesh", cutflesh, two_sided=True, shading_model=u.MaterialShadingModel.MSM_SUBSURFACE, tangent_space_normal=False)
    tf.material("M_AH_RawFlesh", raw, blend_mode=u.BlendMode.BLEND_TRANSLUCENT, translucency_lighting_mode=u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    tf.material("M_AH_BloodDrop", drop, two_sided=True)
    tf.DST = "/Game/AnomalyHunter/Characters/Materials"
    grime = tf.material("M_AH_BloodGrime", filth, blend_mode=u.BlendMode.BLEND_TRANSLUCENT, translucency_lighting_mode=u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    tf.instance("MI_AH_BloodGrime", grime)
    tf.instance("MI_AH_PlayerWounds", grime, Amount=0, WoundShine=.35)          # nothing on it until something's been at you
    tf.DST = DST
    return L


MASTER, SKIN = "/MetaHumanCharacter/Lookdev_UHM/Skin/Materials/M_skin_unified_baked", "/Game/AnomalyHunter/Characters/Materials/M_AH_SkinCut"


def skins(fresh=True):
    """MetaHuman's skin, with the mask. The bodies' own instances keep every value they have: only their parent changes."""
    mel, MP = u.MaterialEditingLibrary, u.MaterialProperty
    if fresh or not eal.does_asset_exist(SKIN):
        if eal.does_asset_exist(SKIN):         # (whatever hangs from it goes back to theirs for a moment)
            for c in [eal.load_asset(p) for p in eal.list_assets("/Game/AnomalyHunter/Characters", recursive=True) if "MI_" in p]:
                if isinstance(c, u.MaterialInstanceConstant) and c.get_editor_property("parent") == eal.load_asset(SKIN):
                    mel.set_material_instance_parent(c, u.load_asset(MASTER))
            eal.delete_asset(SKIN)
        m = eal.duplicate_asset(MASTER, SKIN)
        e, code, noise, out = tf.kit(m, "M_AH_SkinCut")
        attributes = m.get_editor_property("use_material_attributes")
        log("skin: attributes %s, blend %s, two sided %s" % (attributes, m.get_editor_property("blend_mode"), m.get_editor_property("two_sided")))
        keep = cutaway(e, code, e.modelled())
        if attributes:
            node, pin = mel.get_material_property_input_node(m, MP.MP_MATERIAL_ATTRIBUTES), mel.get_material_property_input_node_output_name(m, MP.MP_MATERIAL_ATTRIBUTES)
            s = e("SetMaterialAttributes")
            g = u.Guid()
            g.import_text("679FFB172BB5422CAD520483166E0C75")          # that's what the engine calls the opacity mask
            s.set_editor_property("attribute_set_types", [g])
            names = [str(x) for x in mel.get_material_expression_input_names(s)]
            if names[-1] != "Opacity Mask":
                raise RuntimeError("that isn't the mask: %s" % names)
            log("skin: %s %s" % (mel.connect_material_expressions(node, pin, s, names[0]), mel.connect_material_expressions(keep, "", s, names[-1])))
            mel.connect_material_property(s, "", MP.MP_MATERIAL_ATTRIBUTES)
        else:
            out(keep, "OPACITY_MASK")
        m.set_editor_property("blend_mode", u.BlendMode.BLEND_MASKED)
        mel.recompile_material(m)
        eal.save_loaded_asset(m)
    here = SKIN.rsplit("/", 1)[0]

    def ours(p):
        """the same parent, but one that ends in our skin instead of theirs (their own in-between instances are copied; None: it isn't skin)"""
        path = p.get_path_name().split(".")[0] if p else ""
        if path == MASTER:
            return eal.load_asset(SKIN)
        if not isinstance(p, u.MaterialInstanceConstant):
            return None
        up = ours(p.get_editor_property("parent"))
        if not up:
            return None
        if path.startswith("/Game/"):
            if p.get_editor_property("parent") != up:          # one of our own copies, still where making the skin anew left it
                mel.set_material_instance_parent(p, up)
                mel.update_material_instance(p)
                eal.save_loaded_asset(p)
                log("skin: %s back under %s" % (p.get_name(), up.get_name()))
            return p
        copy = "%s/%s_Cut" % (here, p.get_name())
        c = eal.load_asset(copy) if eal.does_asset_exist(copy) else eal.duplicate_asset(path, copy)
        if c.get_editor_property("parent") != up:
            mel.set_material_instance_parent(c, up)
            mel.update_material_instance(c)
            eal.save_loaded_asset(c)
            log("skin: %s now under %s" % (c.get_name(), up.get_name()))
        return c
    for i in bodies():
        p = i.get_editor_property("parent")
        n = ours(p)
        if n and n != p:
            mel.set_material_instance_parent(i, n)
            mel.update_material_instance(i)
            eal.save_loaded_asset(i)
            log("skin: %s: %s -> %s" % (i.get_path_name().split(".")[0], p.get_name(), n.get_name()))


def bodies():
    """everybody's skin: bodies and heads"""
    root = "/Game/AnomalyHunter/Characters"
    return [i for i in (eal.load_asset(p) for p in eal.list_assets(root, recursive=True) if ("/Body/" in p or "/Face/" in p) and "MI_" in p) if isinstance(i, u.MaterialInstanceConstant)]


def export():
    o = u.FbxExportOption()
    for k, v in (("ascii", False), ("level_of_detail", False), ("collision", False), ("export_morph_targets", False), ("vertex_color", True)):
        tf.put(o, k, v)
    t = u.AssetExportTask()
    for k, v in (("object", u.load_asset(BODY)), ("filename", os.path.join(tf.DEV, "body.fbx")), ("automated", True), ("replace_identical", True), ("prompt", False), ("options", o), ("exporter", u.SkeletalMeshExporterFBX())):
        t.set_editor_property(k, v)
    log("exported: %s" % u.Exporter.run_asset_export_task(t))


def bring_in():
    src, L = u.load_asset(BODY), looks()
    o = u.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", True), ("mesh_type_to_import", u.FBXImportType.FBXIT_SKELETAL_MESH), ("import_materials", False), ("import_textures", False), ("import_animations", False),
                 ("create_physics_asset", False), ("skeleton", src.get_editor_property("skeleton"))):
        tf.put(o, k, v)
    d = o.get_editor_property("skeletal_mesh_import_data")
    for k, v in (("import_morph_targets", False), ("update_skeleton_reference_pose", False), ("use_t0_as_ref_pose", False), ("normal_import_method", u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS), ("vertex_color_import_option", u.VertexColorImportOption.REPLACE)):
        tf.put(d, k, v)
    t = u.AssetImportTask()
    for k, v in (("filename", os.path.join(tf.DEV, NAME + ".fbx")), ("destination_path", DST), ("destination_name", NAME), ("automated", True), ("replace_existing", True), ("save", True), ("options", o)):
        t.set_editor_property(k, v)
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    m = eal.load_asset(DST + "/" + NAME)
    if not isinstance(m, u.SkeletalMesh):
        u.log_error("[body parts] it didn't import: %s" % m)
        return
    skin, S = src.get_editor_property("materials")[0].get_editor_property("material_interface"), []
    for s in m.get_editor_property("materials"):
        n = str(s.get_editor_property("material_slot_name"))
        s.set_editor_property("material_interface", skin if n.startswith("skin") else L["cloth"] if n.startswith("cloth") else L["flesh"])
        S.append(s)
    m.set_editor_property("materials", S)
    for k in ("physics_asset", "post_process_anim_blueprint"):
        tf.put(m, k, src.get_editor_property(k))
    eal.save_loaded_asset(m)
    b = m.get_bounds()
    log("%d slots: %s" % (len(S), ", ".join(str(s.get_editor_property("material_slot_name")) for s in S)))
    log("bounds %s %s, skeleton %s" % (b.origin, b.box_extent, m.get_editor_property("skeleton").get_name()))


def forms():
    src = os.path.join(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()), "Assets", "ArmForms")
    wet = eal.load_asset(DST + "/M_AH_CutFlesh")
    for f in sorted(os.listdir(src)):
        if not f.endswith(".fbx"):
            continue
        n = f[:-4]
        o = u.FbxImportUI()
        for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("mesh_type_to_import", u.FBXImportType.FBXIT_STATIC_MESH), ("import_materials", False), ("import_textures", False)):
            tf.put(o, k, v)
        d = o.get_editor_property("static_mesh_import_data")
        for k, v in (("combine_meshes", True), ("generate_lightmap_u_vs", False), ("auto_generate_collision", True), ("normal_import_method", u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS), ("vertex_color_import_option", u.VertexColorImportOption.REPLACE)):
            tf.put(d, k, v)
        t = u.AssetImportTask()
        for k, v in (("filename", os.path.join(src, f)), ("destination_path", DST), ("destination_name", n), ("automated", True), ("replace_existing", True), ("save", True), ("options", o)):
            t.set_editor_property(k, v)
        u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
        m = eal.load_asset(DST + "/" + n)
        if not isinstance(m, u.StaticMesh):
            u.log_error("[body parts] %s didn't import" % n)
            continue
        m.set_material(0, wet)
        s = m.get_editor_property("nanite_settings")          # it's drawn in first person
        tf.put(s, "enabled", False)
        m.set_editor_property("nanite_settings", s)
        sub = u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
        b = sub.get_lod_build_settings(m, 0)                   # the UVs are centimetres, not 0-1: half floats would show
        tf.put(b, "use_full_precision_u_vs", True)
        tf.put(b, "recompute_normals", False)
        sub.set_lod_build_settings(m, 0, b)
        eal.save_loaded_asset(m)
        q = m.get_bounding_box()
        log("%s: x %.1f..%.1f  y %.1f..%.1f  z %.1f..%.1f cm, %d UV sets" % (n, q.min.x, q.max.x, q.min.y, q.max.y, q.min.z, q.max.z, sub.get_num_uv_channels(m, 0)))


if __name__ == "__main__":
    {"forms": forms, "export": export, "import": bring_in, "looks": looks, "skins": skins}[sys.argv[1] if len(sys.argv) > 1 else "import"]()
