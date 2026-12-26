"""
gen_forest_terrain.py - runs OUTSIDE Unreal (python3 + numpy + scipy). Photoreal pass, "exterior".

Writes the ground the player walks on around the A-07 site, as a Nanite-friendly mesh:

  Assets/Exterior/SM_AH_ForestTerrain.glb          the terrain, 30 tiles (one glTF mesh each)
  Assets/Exterior/SM_AH_ForestTerrain_heights.bin  the same height grid, float32 cm (row-major, y rows)
  Assets/Exterior/forest_site.json                 the layout: grid axes, pad, path, road, clearing,
                                                   player start - Tools/build_photoreal_exterior_ue59.py
                                                   and Tools/plan_photoreal_exterior.py read it

Why glTF and not OBJ/FBX: UE 5.9's Interchange OBJ translator drops vertex colours
(InterchangeOBJTranslator.cpp: MeshNode->SetCustomHasVertexColor(false)) and the blend mask lives in them.
Interchange glTF keeps COLOR_0, converts metres -> cm and glTF (x, y, z) -> UE (x, z, y)
(GLTFCore ConversionUtilities.h ConvertVec3), so we write UE (X, Y, Z) cm as glTF (X, Z, Y) / 100.

The terrain (UE cm, +X east, +Y north, Z up):
  * 300 x 300 m, x -8100..21900, y -15000..15000, centred on the site
  * 50 cm vertex spacing over the whole play band (y -8200..9600: the path, building, road, clearing
    and 60 m round them), 1 m then 2 m further out. ~250k vertices, 30 tiles of <= 100 x 100 quads
  * fractal noise, +-1.5 m in the forest, quieter (+-0.5 m) near the play space
  * hills rising 15-32 m from ~45 m out, so the horizon is forest on a ridge, never the mesh edge
  * a FLAT pad at z -2 under the whole building footprint x -100..15400, y -2100..2100 + 6 m margin
    (-2, not 0: 2 cm under the kit floor top so nothing z-fights in the doorways)
  * a footpath sunk ~12 cm into the forest floor from the far west through the player start to the door
  * a crowned gravel road with ditches along the north side, round the east end to the exit clearing
  * a flat clearing outside the tunnel exit (15300, -900)
  * the ground under the PlayerStart (-1650, 0, 102) is at z ~ -2, so the start still lands right

Vertex colours = blend mask for MI_AH_ForestGround (R = mud: hollows, the path, ditches, the clearing;
G = gravel: the road, the apron round the building, the clearing; B = moss: forest-floor patches).
UVs are world scale, 1 UV = 1 m (u = (x - 6900) / 100, v = y / 100); the editor script turns on
full-precision UVs.

    python3 Tools/gen_forest_terrain.py            (deterministic: same seed, same file)
"""

import json
import math
import os
import struct
import sys

import numpy as np
from scipy import ndimage

SEED = 7031
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(ROOT, "Assets", "Exterior")
GLB = os.path.join(OUT_DIR, "SM_AH_ForestTerrain.glb")
HEIGHTS = os.path.join(OUT_DIR, "SM_AH_ForestTerrain_heights.bin")
SITE = os.path.join(OUT_DIR, "forest_site.json")

# ----------------------------------------------------------------------------- the site (UE cm)
X0, X1 = -8100.0, 21900.0
Y0, Y1 = -15000.0, 15000.0
UV_ORIGIN_X = 6900.0                       # keeps |u| <= 150
FINE_Y = (-8200.0, 9600.0)                 # 50 cm band (x is fine everywhere)
BUILDING = (-100.0, 15400.0, -2100.0, 2100.0)
PAD_MARGIN = 600.0
PAD_Z = -2.0
PLAYER_START = (-1650.0, 0.0, 102.0)
ENTRANCE = (0.0, 0.0)
TUNNEL_EXIT = (15300.0, -900.0)
CLEARING = (16750.0, -900.0, 1250.0)       # centre x, y, flat radius
PATH = [(-6400.0, -900.0), (-5000.0, -650.0), (-3700.0, -300.0), (-2600.0, -60.0), (-1650.0, 0.0),
        (-800.0, 0.0), (0.0, 0.0)]
PATH_HALF = 125.0                          # 2.5 m clear corridor
ROAD = [(-8400.0, 4700.0), (-5200.0, 3900.0), (-2600.0, 3400.0), (-600.0, 3300.0), (4000.0, 3300.0),
        (9000.0, 3350.0), (13500.0, 3300.0), (15600.0, 3050.0), (16900.0, 2200.0), (17500.0, 900.0),
        (17300.0, -350.0), (16900.0, -900.0)]
ROAD_SPUR = [(-450.0, 3300.0), (-600.0, 2200.0), (-480.0, 900.0)]    # road -> entrance forecourt
ROAD_HALF = 225.0                          # 4.5 m gravel
YARD = (-1100.0, 16300.0, -3000.0, 4400.0) # fenced compound (fence on the west + north sides)

# the A-07 expansion (Tools/a07_expansion_layout.py): the loading yard is flat, and the stairwell down to the
# sub-level is a hole in the terrain (the pad under the building would otherwise be a floor across it)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
try:
    import a07_expansion_layout as XL
    YARD_PAD = XL.YARD_PAD
    YARD_PAD_Z = -3.0
    HOLES = [(XL.STAIRWELL[0] - 10.0, XL.STAIRWELL[1] + 10.0, XL.STAIRWELL[2] - 10.0, XL.STAIRWELL[3] + 10.0)]
except ImportError:
    YARD_PAD, YARD_PAD_Z, HOLES = None, -3.0, []


def axis(lo, hi, fine_lo, fine_hi):
    """Vertex coordinates: 50 cm inside [fine_lo, fine_hi], 1 m for the next 20 m, then 2 m."""
    pts = set()
    v = fine_lo
    while v <= fine_hi + 1e-6:
        pts.add(round(v, 3))
        v += 50.0
    for side in (-1, 1):
        v = fine_lo if side < 0 else fine_hi
        step_edge = v + side * 2000.0
        while lo - 1e-6 <= v <= hi + 1e-6:
            pts.add(round(v, 3))
            v += side * (100.0 if (side < 0 and v > step_edge) or (side > 0 and v < step_edge) else 200.0)
        pts.add(lo if side < 0 else hi)
    return np.array(sorted(p for p in pts if lo - 1e-6 <= p <= hi + 1e-6), dtype=np.float64)


# ----------------------------------------------------------------------------- noise
class ValueNoise(object):
    def __init__(self, seed, size=512):
        rng = np.random.default_rng(seed)
        self.table = rng.random((size, size)).astype(np.float64) * 2.0 - 1.0
        self.size = size

    def __call__(self, x, y):
        s = self.size
        xi = np.floor(x).astype(np.int64)
        yi = np.floor(y).astype(np.int64)
        fx = x - xi
        fy = y - yi
        u = fx * fx * fx * (fx * (fx * 6 - 15) + 10)
        v = fy * fy * fy * (fy * (fy * 6 - 15) + 10)
        x0, x1 = xi % s, (xi + 1) % s
        y0, y1 = yi % s, (yi + 1) % s
        t = self.table
        a = t[y0, x0] + (t[y0, x1] - t[y0, x0]) * u
        b = t[y1, x0] + (t[y1, x1] - t[y1, x0]) * u
        return a + (b - a) * v


def fbm(noise, x, y, octaves):
    """octaves: [(wavelength cm, amplitude)]"""
    h = np.zeros_like(x)
    for i, (wl, amp) in enumerate(octaves):
        h += amp * noise(x / wl + 17.3 * i, y / wl - 9.1 * i)
    return h


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


# ----------------------------------------------------------------------------- distances
def dist_polyline(X, Y, pts):
    d = np.full(X.shape, 1e12)
    t_along = np.zeros(X.shape)
    acc = 0.0
    for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
        dx, dy = bx - ax, by - ay
        L2 = dx * dx + dy * dy
        L = math.sqrt(L2)
        t = np.clip(((X - ax) * dx + (Y - ay) * dy) / L2, 0.0, 1.0)
        px, py = ax + t * dx, ay + t * dy
        dd = np.hypot(X - px, Y - py)
        closer = dd < d
        d = np.where(closer, dd, d)
        t_along = np.where(closer, acc + t * L, t_along)
        acc += L
    return d, t_along


def dist_rect(X, Y, rect, grow=0.0):
    x0, x1, y0, y1 = rect
    dx = np.maximum(np.maximum((x0 - grow) - X, X - (x1 + grow)), 0.0)
    dy = np.maximum(np.maximum((y0 - grow) - Y, Y - (y1 + grow)), 0.0)
    return np.hypot(dx, dy)


# ----------------------------------------------------------------------------- the height field
def build_field():
    xs = axis(X0, X1, X0, X1)
    ys = axis(Y0, Y1, FINE_Y[0], FINE_Y[1])
    X, Y = np.meshgrid(xs, ys)               # [row = y, col = x]
    n1, n2, n3, n4 = ValueNoise(SEED), ValueNoise(SEED + 1), ValueNoise(SEED + 2), ValueNoise(SEED + 3)

    d_pad = dist_rect(X, Y, BUILDING, PAD_MARGIN)
    d_path, t_path = dist_polyline(X, Y, PATH)
    d_road_main, _ = dist_polyline(X, Y, ROAD)
    d_spur, _ = dist_polyline(X, Y, ROAD_SPUR)
    d_road = np.minimum(d_road_main, d_spur)
    d_clear = np.hypot(X - CLEARING[0], Y - CLEARING[1])
    d_start = np.hypot(X - PLAYER_START[0], Y - PLAYER_START[1])
    d_core = np.minimum.reduce([d_pad, d_path, d_road, np.maximum(d_clear - CLEARING[2], 0.0)])

    # forest floor: gentle, quieter near the play space
    low = fbm(n1, X, Y, [(6000.0, 70.0), (2800.0, 40.0)])
    detail = fbm(n2, X, Y, [(1300.0, 22.0), (600.0, 9.0), (260.0, 3.5), (110.0, 1.2)])
    calm = 0.35 + 0.65 * smoothstep(0.0, 2500.0, d_core)
    H = (low + detail) * calm

    # hills to hide the horizon: rise from ~45 m out, ridged
    ridge = 1.0 - np.abs(fbm(n3, X, Y, [(9000.0, 1.0), (4200.0, 0.5)]))
    rise = smoothstep(4500.0, 13500.0, d_core) * (1500.0 + 1700.0 * ridge)
    H = H + rise + smoothstep(6000.0, 14000.0, d_core) * fbm(n4, X, Y, [(2500.0, 160.0), (900.0, 45.0)])

    # road: graded to a smoothed copy of the ground, crowned, with ditches
    w_road = 1.0 - smoothstep(330.0, 760.0, d_road)
    road_z = low * 0.5 * smoothstep(0.0, 3000.0, d_pad) - 3.0
    H = H + (road_z - H) * w_road
    crown = 4.0 * np.clip(1.0 - (d_road / ROAD_HALF) ** 2, 0.0, 1.0)
    ditch = -16.0 * np.exp(-((d_road - 330.0) / 45.0) ** 2) * (d_spur > 400.0)
    H = H + crown + ditch * w_road

    # path: follows a smoothed ground, pinned to the start and the door, then sunk ~12 cm
    pin = smoothstep(250.0, 1400.0, d_start) * smoothstep(300.0, 1200.0, np.hypot(X - ENTRANCE[0], Y))
    path_z = 10.0 + 0.3 * low * pin
    w_path = 1.0 - smoothstep(PATH_HALF + 20.0, 520.0, d_path)
    H = H + (path_z - H) * w_path

    # the exit clearing
    w_clear = 1.0 - smoothstep(CLEARING[2], CLEARING[2] + 900.0, d_clear)
    H = H + (-4.0 + 0.15 * detail - H) * w_clear

    # the loading yard (expansion): flat gravel for the vehicle bay, blending out over 7 m
    if YARD_PAD is not None:
        w_yard = 1.0 - smoothstep(0.0, 700.0, dist_rect(X, Y, YARD_PAD))
        H = H + (YARD_PAD_Z + 0.1 * detail - H) * w_yard

    # the building pad wins
    w_pad = 1.0 - smoothstep(0.0, 1000.0, d_pad)
    H = H + (PAD_Z - H) * w_pad

    # the path's groove (after the pad so the start / forecourt stay on the right height)
    groove = 12.0 * (1.0 - smoothstep(70.0, 230.0, d_path)) * (1.0 - w_pad)
    groove *= smoothstep(-6600.0, -6000.0, X)                 # fades in from the far end
    H = H - groove

    # puddle dips on the path, in the road ditches and on the clearing (the editor script floats water in them)
    rng = np.random.default_rng(SEED + 5)
    cands = []
    for poly, n_want, off in ((PATH, 16, 0.0), (ROAD, 14, 330.0)):
        pts = sample_poly(poly, 120.0)
        idx = rng.choice(len(pts), size=min(len(pts), n_want * 3), replace=False)
        for k in idx:
            x, y, tx, ty = pts[k]
            side = rng.choice((-1.0, 1.0))
            cands.append((x - ty * side * off * (1.0 if off else 0.0), y + tx * side * off * (1.0 if off else 0.0),
                          float(rng.uniform(55, 115)), float(rng.uniform(6, 10))))
    for _ in range(8):
        a, r = rng.uniform(0, 2 * math.pi), rng.uniform(0, CLEARING[2] * 0.9)
        cands.append((CLEARING[0] + math.cos(a) * r, CLEARING[1] + math.sin(a) * r, float(rng.uniform(90, 170)),
                      float(rng.uniform(5, 8))))
    dips = []
    for (x, y, rad, depth) in cands:
        if np.hypot(x - PLAYER_START[0], y - PLAYER_START[1]) < 500 or dist_rect(np.array([x]), np.array([y]), BUILDING, 200.0)[0] < 1:
            continue
        if any(np.hypot(x - a, y - b) < 600 for a, b, _, _ in dips):
            continue
        dips.append((x, y, rad, depth))
    for (x, y, rad, depth) in dips:
        H = H - depth * np.exp(-((X - x) ** 2 + (Y - y) ** 2) / (rad * rad))
    puddles = []
    for (x, y, rad, depth) in dips:
        zb = sample(xs, ys, H, x, y)
        wl = zb + depth * 0.45
        ring = [sample(xs, ys, H, x + math.cos(a) * rad * 1.25, y + math.sin(a) * rad * 1.25)
                for a in np.linspace(0, 2 * math.pi, 16, endpoint=False)]
        if min(ring) > wl + 0.5:
            puddles.append((round(x, 1), round(y, 1), round(rad, 1), round(depth, 2)))

    # ------------------------------------------------------------- blend mask
    blur = ndimage.gaussian_filter(H, sigma=6.0)
    hollow = np.clip((blur - H) / 14.0, 0.0, 1.0) * (1.0 - smoothstep(3000.0, 6000.0, d_core))
    patch = 0.5 + 0.5 * fbm(n2, X + 5e5, Y, [(700.0, 0.7), (240.0, 0.3)])
    patch2 = 0.5 + 0.5 * fbm(n3, X - 3e5, Y + 2e5, [(1500.0, 0.6), (400.0, 0.4)])
    forest = smoothstep(150.0, 700.0, d_core)
    on_path = 1.0 - smoothstep(PATH_HALF - 20.0, PATH_HALF + 110.0, d_path)
    mud = np.maximum.reduce([
        hollow * 0.9 * (0.4 + 0.6 * patch),
        on_path * smoothstep(0.35, 0.75, patch) * 0.85,
        np.exp(-((d_road - 330.0) / 60.0) ** 2) * 0.8 * (d_spur > 400.0),
        (1.0 - smoothstep(CLEARING[2] * 0.5, CLEARING[2] + 300.0, d_clear)) * smoothstep(0.45, 0.7, patch) * 0.7,
        on_path * 0.25,
        sum(np.exp(-((X - x) ** 2 + (Y - y) ** 2) / (r * r * 2.2)) for x, y, r, _ in dips) * 0.95,
    ])
    gravel = np.maximum.reduce([
        1.0 - smoothstep(ROAD_HALF - 40.0, ROAD_HALF + 60.0 + 50.0 * patch, d_road),
        (1.0 - smoothstep(PAD_MARGIN * 0.0, PAD_MARGIN * 0.6 + 120.0 * patch, d_pad)) * 0.9,
        (1.0 - smoothstep(CLEARING[2] * 0.6, CLEARING[2] + 200.0, d_clear)) * 0.65 * patch2,
    ])
    gravel = np.where(on_path > 0.5, gravel * 0.3, gravel)
    moss = forest * smoothstep(0.48, 0.68, patch2) * (1.0 - 0.7 * mud) * (1.0 - smoothstep(0.0, 0.3, gravel))
    mud = mud * (1.0 - 0.6 * gravel)
    rgba = np.stack([mud, gravel, moss, np.ones_like(mud)], axis=-1)
    rgba = np.clip(np.round(rgba * 255.0), 0, 255).astype(np.uint8)

    return xs, ys, H.astype(np.float64), rgba, puddles


def sample_poly(pts, step):
    out = []
    for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
        L = math.hypot(bx - ax, by - ay)
        tx, ty = (bx - ax) / L, (by - ay) / L
        d = 0.0
        while d < L:
            out.append((ax + tx * d, ay + ty * d, tx, ty))
            d += step
    return out


def normals_for(xs, ys, H):
    gx = np.gradient(H, xs, axis=1)
    gy = np.gradient(H, ys, axis=0)
    n = np.stack([-gx, -gy, np.ones_like(H)], axis=-1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n


# ----------------------------------------------------------------------------- glTF writer
def write_glb(path, xs, ys, H, N, RGBA, tile=100):
    nx, ny = len(xs), len(ys)
    bin_parts = []
    offset = [0]
    buffer_views, accessors, meshes, nodes = [], [], [], []

    def add_view(data, target=None):
        raw = data.tobytes()
        pad = (-len(raw)) % 4
        view = {"buffer": 0, "byteOffset": offset[0], "byteLength": len(raw)}
        if target:
            view["target"] = target
        bin_parts.append(raw + b"\x00" * pad)
        offset[0] += len(raw) + pad
        buffer_views.append(view)
        return len(buffer_views) - 1

    def add_accessor(view, ctype, count, atype, normalized=False, mn=None, mx=None):
        acc = {"bufferView": view, "componentType": ctype, "count": int(count), "type": atype}
        if normalized:
            acc["normalized"] = True
        if mn is not None:
            acc["min"] = [float(v) for v in mn]
            acc["max"] = [float(v) for v in mx]
        accessors.append(acc)
        return len(accessors) - 1

    tri_total = 0
    for j0 in range(0, ny - 1, tile):
        for i0 in range(0, nx - 1, tile):
            j1, i1 = min(j0 + tile, ny - 1), min(i0 + tile, nx - 1)
            sx, sy = xs[i0:i1 + 1], ys[j0:j1 + 1]
            X, Y = np.meshgrid(sx, sy)
            Z = H[j0:j1 + 1, i0:i1 + 1]
            n = N[j0:j1 + 1, i0:i1 + 1]
            c = RGBA[j0:j1 + 1, i0:i1 + 1]
            w, h = i1 - i0 + 1, j1 - j0 + 1
            # UE (X, Y, Z) cm -> glTF (X, Z, Y) m
            pos = np.stack([X / 100.0, Z / 100.0, Y / 100.0], axis=-1).reshape(-1, 3).astype(np.float32)
            nrm = np.stack([n[..., 0], n[..., 2], n[..., 1]], axis=-1).reshape(-1, 3).astype(np.float32)
            uv = np.stack([(X - UV_ORIGIN_X) / 100.0, Y / 100.0], axis=-1).reshape(-1, 2).astype(np.float32)
            col = c.reshape(-1, 4).astype(np.uint8)
            idx = []
            jj, ii = np.meshgrid(np.arange(h - 1), np.arange(w - 1), indexing="ij")
            a = (jj * w + ii).ravel()
            b = a + 1                     # +x
            d = a + w                     # +y
            e = d + 1
            # glTF front face = CCW in its right-handed space. With p(UE) = (x, y) and glTF (x, ., y), the
            # up-facing order is a -> (+y) -> (+x): cross((0,0,1),(1,0,0)) = (0,1,0) = glTF up.
            # alternate the diagonal so the triangulation has no directional bias
            flip = ((jj + ii) % 2 == 0).ravel()
            t1 = np.where(flip[:, None], np.stack([a, d, b], 1), np.stack([a, d, e], 1))
            t2 = np.where(flip[:, None], np.stack([b, d, e], 1), np.stack([a, e, b], 1))
            tris = np.concatenate([t1, t2], axis=0)
            if HOLES:                     # the stairwell: no ground there
                Xf, Yf = X.ravel(), Y.ravel()
                cx = (Xf[tris[:, 0]] + Xf[tris[:, 1]] + Xf[tris[:, 2]]) / 3.0
                cy = (Yf[tris[:, 0]] + Yf[tris[:, 1]] + Yf[tris[:, 2]]) / 3.0
                keep = np.ones(len(tris), bool)
                for (hx0, hx1, hy0, hy1) in HOLES:
                    keep &= ~((cx > hx0) & (cx < hx1) & (cy > hy0) & (cy < hy1))
                tris = tris[keep]
            idx = tris.astype(np.uint32).ravel()
            tri_total += len(idx) // 3

            v_pos = add_view(pos, 34962)
            v_nrm = add_view(nrm, 34962)
            v_uv = add_view(uv, 34962)
            v_col = add_view(col, 34962)
            v_idx = add_view(idx, 34963)
            a_pos = add_accessor(v_pos, 5126, len(pos), "VEC3", mn=pos.min(0), mx=pos.max(0))
            a_nrm = add_accessor(v_nrm, 5126, len(nrm), "VEC3")
            a_uv = add_accessor(v_uv, 5126, len(uv), "VEC2")
            a_col = add_accessor(v_col, 5121, len(col), "VEC4", normalized=True)
            a_idx = add_accessor(v_idx, 5125, len(idx), "SCALAR")
            name = "SM_AH_ForestTerrain_X%02d_Y%02d" % (i0 // tile, j0 // tile)
            meshes.append({"name": name, "primitives": [{
                "attributes": {"POSITION": a_pos, "NORMAL": a_nrm, "TEXCOORD_0": a_uv, "COLOR_0": a_col},
                "indices": a_idx, "material": 0, "mode": 4}]})
            nodes.append({"name": name, "mesh": len(meshes) - 1})

    gltf = {
        "asset": {"version": "2.0", "generator": "MyProject5 Tools/gen_forest_terrain.py"},
        "scene": 0,
        "scenes": [{"name": "AH_ForestTerrain", "nodes": list(range(len(nodes)))}],
        "nodes": nodes,
        "meshes": meshes,
        "materials": [{"name": "M_AH_ForestTerrain_Import",
                       "pbrMetallicRoughness": {"baseColorFactor": [0.12, 0.1, 0.07, 1.0],
                                                "metallicFactor": 0.0, "roughnessFactor": 0.95}}],
        "buffers": [{"byteLength": offset[0]}],
        "bufferViews": buffer_views,
        "accessors": accessors,
    }
    js = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    js += b" " * ((-len(js)) % 4)
    binary = b"".join(bin_parts)
    total = 12 + 8 + len(js) + 8 + len(binary)
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, total))
        f.write(struct.pack("<I4s", len(js), b"JSON"))
        f.write(js)
        f.write(struct.pack("<I4s", len(binary), b"BIN\x00"))
        f.write(binary)
    return len(meshes), tri_total, total


def sample(xs, ys, H, x, y):
    i = int(np.clip(np.searchsorted(xs, x) - 1, 0, len(xs) - 2))
    j = int(np.clip(np.searchsorted(ys, y) - 1, 0, len(ys) - 2))
    tx = (x - xs[i]) / (xs[i + 1] - xs[i])
    ty = (y - ys[j]) / (ys[j + 1] - ys[j])
    a = H[j, i] + (H[j, i + 1] - H[j, i]) * tx
    b = H[j + 1, i] + (H[j + 1, i + 1] - H[j + 1, i]) * tx
    return a + (b - a) * ty


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    xs, ys, H, RGBA, puddles = build_field()
    N = normals_for(xs, ys, H)
    tiles, tris, size = write_glb(GLB, xs, ys, H, N, RGBA)
    H.astype("<f4").tofile(HEIGHTS)
    site = {
        "version": 1,
        "units": "UE cm, +X east, +Y north, Z up",
        "glb": "Assets/Exterior/SM_AH_ForestTerrain.glb",
        "heights": "Assets/Exterior/SM_AH_ForestTerrain_heights.bin",
        "heights_format": "float32 little-endian, len(ys) rows of len(xs) columns, cm",
        "xs": [round(float(v), 3) for v in xs],
        "ys": [round(float(v), 3) for v in ys],
        "building": BUILDING, "pad_margin": PAD_MARGIN, "pad_z": PAD_Z,
        "player_start": PLAYER_START, "entrance": ENTRANCE, "tunnel_exit": TUNNEL_EXIT,
        "clearing": CLEARING, "path": PATH, "path_half": PATH_HALF,
        "road": ROAD, "road_spur": ROAD_SPUR, "road_half": ROAD_HALF, "yard": YARD,
        "yard_pad": YARD_PAD, "holes": HOLES,
        "uv": "u = (x - %.0f) / 100, v = y / 100 (1 UV = 1 m)" % UV_ORIGIN_X,
        "vertex_colour": "R = mud, G = gravel, B = moss, A = 1",
        "puddles": puddles,
        "puddles_format": "x, y, radius, depth (cm): a gaussian dip; water at bottom + 0.45 depth stays inside 1.25 radius",
        "seed": SEED,
    }
    with open(SITE, "w") as f:
        json.dump(site, f, indent=1)
    zs = sample(xs, ys, H, PLAYER_START[0], PLAYER_START[1])
    print("terrain: %d x %d vertices (%d), %d tiles, %d triangles, %.1f MB -> %s"
          % (len(xs), len(ys), len(xs) * len(ys), tiles, tris, size / 1e6, os.path.relpath(GLB, ROOT)))
    print("%d puddles" % len(puddles))
    print("height range %.0f .. %.0f cm; ground under the PlayerStart z = %.1f cm; at the door z = %.1f cm"
          % (H.min(), H.max(), zs, sample(xs, ys, H, -30.0, 0.0)))
    if size > 50e6:
        sys.exit("GLB over 50 MB - raise the tile spacing")


if __name__ == "__main__":
    main()
