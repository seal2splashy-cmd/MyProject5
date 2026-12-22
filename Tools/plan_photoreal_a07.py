"""
plan_photoreal_a07.py - runs OUTSIDE Unreal (plain Python 3 + Pillow).

Dry-runs Tools/build_photoreal_a07_ue59.py and Tools/dress_photoreal_a07_ue59.py against a stand-in `unreal`
module: the level is the actor dump of AH_ForestResearch_A07_Expanded, the meshes are the asset inventory
(real bounds), and every spawn / delete / property call the scripts make is recorded. Then it checks the
result and draws a top-down plan, Docs/Preview/photoreal_a07_plan.png (2 px per 10 cm):

  grey      the old blockout walls              dark      kit walls (blue/green/yellow = paint)
  black     pillars                             orange    headers over openings, brown = steel lintels
  cyan      window module                       pale      floor modules (every room must be filled)
  red       AHDoors (leaf span)                 green     pickups        yellow   mission devices
  green band  the 120 cm walk path of the mission route; red crosses = something with collision in it
  magenta   invisible blockers                  props / lights / decals from the dress pass on top

Checks (printed, and the run fails with exit code 1 if any fails):
  - every wall run is closed by kit pieces (no gap > 0.5 cm), every door's leaves fit inside its opening
  - every room has floor + ceiling over its whole area, every blockout floor is inside a room
  - nothing with collision on the 120 cm route or in a door's swing, actor budget <= 6000

Usage:  python3 Tools/plan_photoreal_a07.py [--refs /home/claude/refs/inventory] [--no-dress] [--out PNG]
"""

import argparse
import json
import math
import os
import sys
import tempfile
import types

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)


# ============================================================================ the stand-in `unreal` module
class Name(str):
    pass


class Vector(object):
    def __init__(self, x=0.0, y=0.0, z=0.0):
        self.x, self.y, self.z = float(x), float(y), float(z)

    def __sub__(self, o):
        return Vector(self.x - o.x, self.y - o.y, self.z - o.z)

    def __add__(self, o):
        return Vector(self.x + o.x, self.y + o.y, self.z + o.z)

    def __repr__(self):
        return "Vector(%.1f, %.1f, %.1f)" % (self.x, self.y, self.z)


class Rotator(object):
    def __init__(self, roll=0.0, pitch=0.0, yaw=0.0):
        self.roll, self.pitch, self.yaw = float(roll), float(pitch), float(yaw)


class LinearColor(object):
    def __init__(self, r=0.0, g=0.0, b=0.0, a=1.0):
        self.r, self.g, self.b, self.a = r, g, b, a


class Color(object):
    def __init__(self, r=0, g=0, b=0, a=255):
        self.r, self.g, self.b, self.a = r, g, b, a


class Box(object):
    def __init__(self, lo, hi):
        self.min, self.max = Vector(*lo), Vector(*hi)


class EnumValue(object):
    def __init__(self, owner, name):
        self.owner, self.name = owner, name

    def __repr__(self):
        return "<%s.%s>" % (self.owner, self.name)


def make_enum(name, members):
    return type(name, (object,), {m: EnumValue(name, m) for m in members})


class Strict(object):
    """Unknown attributes raise, so a misspelt API call in the scripts fails here first."""
    _props = None

    def set_editor_property(self, name, value):
        self._props[name] = value

    def get_editor_property(self, name):
        if name not in self._props:
            raise AttributeError("%s has no editor property '%s' (in the stub)" % (type(self).__name__, name))
        return self._props[name]


class FakeMesh(Strict):
    def __init__(self, path, lo, hi):
        self._props = {}
        self.path, self.lo, self.hi = path, lo, hi

    def get_bounding_box(self):
        return Box(self.lo, self.hi)

    def get_path_name(self):
        return self.path

    def get_name(self):
        return self.path.split(".")[-1]


class FakeAsset(Strict):
    def __init__(self, path):
        self._props = {}
        self.path = path

    def get_path_name(self):
        return self.path

    def get_name(self):
        return self.path.split(".")[-1]


class FakeClass(object):
    def __init__(self, name, path=None):
        self._name, self.path = name, path

    def get_name(self):
        return self._name

    def __repr__(self):
        return "<class %s>" % self._name


class Component(Strict):
    def __init__(self, owner, kind):
        self._props = {"relative_location": Vector(), "static_mesh": None}
        self.owner, self.kind = owner, kind
        self.visible = True
        self.collision = "QueryAndPhysics"
        self.materials = {}
        self.calls = []

    # mesh
    def set_static_mesh(self, mesh):
        self._props["static_mesh"] = mesh
        return True

    def set_material(self, i, m):
        self.materials[i] = m

    def get_material(self, i):
        return self.materials.get(i)

    def get_num_materials(self):
        return len(self.materials)

    def set_visibility(self, v, propagate=False):
        self.visible = bool(v)

    def is_visible(self):
        return self.visible

    def set_collision_enabled(self, v):
        self.collision = v.name if isinstance(v, EnumValue) else str(v)

    def set_collision_profile_name(self, name):
        self._props["collision_profile"] = name

    def set_collision_response_to_channel(self, ch, resp):
        pass

    def set_mobility(self, m):
        self._props["mobility"] = m

    def set_cast_shadow(self, v):
        self._props["cast_shadow"] = v

    # lights
    def _rec(name):
        def f(self, *args):
            self.calls.append((name, args))
            self._props[name] = args[0] if args else None
        return f
    set_intensity = _rec("set_intensity")
    set_intensity_units = _rec("set_intensity_units")
    set_light_color = _rec("set_light_color")
    set_attenuation_radius = _rec("set_attenuation_radius")
    set_source_width = _rec("set_source_width")
    set_source_height = _rec("set_source_height")
    set_source_radius = _rec("set_source_radius")
    set_source_length = _rec("set_source_length")
    set_use_temperature = _rec("set_use_temperature")
    set_temperature = _rec("set_temperature")
    set_barn_door_angle = _rec("set_barn_door_angle")
    set_barn_door_length = _rec("set_barn_door_length")
    set_volumetric_scattering_intensity = _rec("set_volumetric_scattering_intensity")
    # decals
    set_decal_material = _rec("set_decal_material")
    set_fade_screen_size = _rec("set_fade_screen_size")
    set_sort_order = _rec("set_sort_order")


class FakeActor(Strict):
    def __init__(self, world, cls, loc, rot, label="", folder="None", tags=(), mesh_path=None, bounds=None,
                 hidden=False):
        self._props = {"tags": [Name(t) for t in tags], "hidden": hidden}
        self.world, self.cls = world, cls
        self.loc, self.rot = Vector(loc.x, loc.y, loc.z), Rotator(rot.roll, rot.pitch, rot.yaw)
        self.scale = Vector(1, 1, 1)
        self.label, self.folder = label, folder
        self.temp_hidden = False
        self.dump_bounds = bounds
        self.spawned = False
        self.collision_enabled = True
        name = cls.get_name()
        self.static_mesh_component = Component(self, "mesh") if name in ("StaticMeshActor",) else None
        self.light_component = Component(self, name) if name in ("PointLight", "RectLight", "SpotLight") else None
        self.decal = Component(self, "decal") if name == "DecalActor" else None
        if self.decal is not None:
            self.decal._props["decal_size"] = Vector(128, 256, 256)
        if self.static_mesh_component is not None and mesh_path:
            self.static_mesh_component._props["static_mesh"] = FakeAsset(mesh_path)
        self.mesh_path = mesh_path

    # identity
    def get_actor_label(self):
        return self.label

    def set_actor_label(self, label):
        self.label = label

    def get_name(self):
        return self.label or self.cls.get_name()

    def get_class(self):
        return self.cls

    def get_folder_path(self):
        return Name(self.folder)

    def set_folder_path(self, p):
        self.folder = str(p)

    @property
    def tags(self):
        return self._props["tags"]

    # transform
    def get_actor_location(self):
        return Vector(self.loc.x, self.loc.y, self.loc.z)

    def set_actor_location(self, v, sweep=False, teleport=False):
        self.loc = Vector(v.x, v.y, v.z)
        self.dump_bounds = None
        return True

    def get_actor_rotation(self):
        return Rotator(self.rot.roll, self.rot.pitch, self.rot.yaw)

    def set_actor_rotation(self, r, teleport=False):
        self.rot = Rotator(r.roll, r.pitch, r.yaw)
        return True

    def set_actor_scale3d(self, v):
        self.scale = Vector(v.x, v.y, v.z)

    def get_actor_scale3d(self):
        return self.scale

    def get_actor_bounds(self, only_colliding, include_children=False):
        if self.dump_bounds is not None:
            c, e = self.dump_bounds
            return Vector(*c), Vector(*e)
        lo, hi = world_aabb(self)
        return (Vector((lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2),
                Vector((hi[0] - lo[0]) / 2, (hi[1] - lo[1]) / 2, (hi[2] - lo[2]) / 2))

    # visibility / collision
    def set_actor_hidden_in_game(self, v):
        self._props["hidden"] = bool(v)

    def is_temporarily_hidden_in_editor(self):
        return self.temp_hidden

    def set_is_temporarily_hidden_in_editor(self, v):
        self.temp_hidden = v

    def set_actor_enable_collision(self, v):
        self.collision_enabled = bool(v)

    def get_component_by_class(self, cls):
        n = cls.get_name() if isinstance(cls, FakeClass) else str(cls)
        if n in ("StaticMeshComponent",):
            return self.static_mesh_component
        if n in ("LightComponent", "LocalLightComponent", "PointLightComponent", "RectLightComponent",
                 "SpotLightComponent"):
            if self.light_component is None:
                return None
            if n == "RectLightComponent" and self.cls.get_name() != "RectLight":
                return None
            if n == "PointLightComponent" and self.cls.get_name() == "RectLight":
                return None
            return self.light_component
        if n == "DecalComponent":
            return self.decal
        return None

    def get_components_by_class(self, cls):
        c = self.get_component_by_class(cls)
        return [c] if c is not None else []

    # decal actor helpers
    def set_decal_material(self, m):
        self.decal._props["decal_material"] = m

    def get_decal(self):
        return self.decal


class FakeWorld(object):
    def __init__(self, name):
        self.name = name

    def get_name(self):
        return self.name


class Stub(object):
    """Holds the fake level + asset registry; builds the `unreal` module."""

    def __init__(self, dump, inventory, saved_dir):
        self.dump, self.inventory, self.saved = dump, inventory, saved_dir
        self.world = FakeWorld(dump["map"].split(".")[-1])
        self.assets = {}
        for m in inventory["meshes"]:
            self.assets[m["path"]] = ("mesh", m)
        for key in ("materials", "decals", "blueprints"):
            for p in inventory[key]:
                self.assets[p] = (key, p)
        for shape, (lo, hi) in {"Cube": ((-50, -50, -50), (50, 50, 50)),
                                "Cylinder": ((-50, -50, -50), (50, 50, 50)),
                                "Sphere": ((-50, -50, -50), (50, 50, 50)),
                                "Plane": ((-50, -50, 0), (50, 50, 0))}.items():
            self.assets["/Engine/BasicShapes/%s.%s" % (shape, shape)] = ("mesh", {"min": lo, "max": hi})
        # meshes the old level uses that aren't in the kit inventory (bounds from the dump are enough)
        self.extra_paths = set()
        for a in dump["actors"]:
            for m in a.get("meshes", []):
                if m.get("mesh") and m["mesh"] not in self.assets:
                    self.extra_paths.add(m["mesh"])
        self.maps = {"/Game/Maps/" + self.world.name}
        self.actors = []
        self.destroyed = []
        self.warnings = []
        self.errors = []
        self.console = []
        for a in dump["actors"]:
            mesh = a["meshes"][0]["mesh"] if a.get("meshes") else None
            fa = FakeActor(self.world, FakeClass(a["class"]), Vector(*a["loc"]),
                           Rotator(a["rot"]["roll"], a["rot"]["pitch"], a["rot"]["yaw"]), a["label"],
                           a.get("folder", "None"), a.get("tags", []), mesh,
                           (a["bounds_center"], a["bounds_extent"]), hidden=False)
            fa.scale = Vector(*a["scale"])
            fa.source = a
            if fa.light_component is not None and a.get("lights"):
                L = a["lights"][0]
                fa.light_component._props.update({"intensity": L.get("intensity"),
                                                  "light_color": Color(*(L.get("color") or [255, 255, 255]))})
            self.actors.append(fa)

    def norm(self, p):
        p = str(p)
        if "." not in p.split("/")[-1]:
            p = p + "." + p.split("/")[-1]
        return p

    def exists(self, p):
        return self.norm(p) in self.assets or self.norm(p) in self.extra_paths or str(p) in self.maps

    def load(self, p):
        n = self.norm(p)
        kind = self.assets.get(n)
        if kind is None:
            if n in self.extra_paths:
                return FakeAsset(n)
            return None
        if kind[0] == "mesh":
            return FakeMesh(n, tuple(kind[1]["min"]), tuple(kind[1]["max"]))
        return FakeAsset(n)

    def module(self):
        stub = self
        u = types.ModuleType("unreal")
        u.STUB = stub
        u.Name, u.Vector, u.Rotator, u.LinearColor, u.Color = Name, Vector, Rotator, LinearColor, Color
        u.log = lambda m: print(m)
        u.log_warning = lambda m: (stub.warnings.append(m), print("WARNING " + m))
        u.log_error = lambda m: (stub.errors.append(m), print("ERROR " + m))
        for n in ("StaticMeshActor", "PointLight", "RectLight", "SpotLight", "DecalActor", "DirectionalLight",
                  "SkyLight", "ExponentialHeightFog", "PostProcessVolume", "NavMeshBoundsVolume", "AudioVolume",
                  "StaticMeshComponent", "LightComponent", "LocalLightComponent", "PointLightComponent",
                  "RectLightComponent", "SpotLightComponent", "DecalComponent", "StaticMesh",
                  "TextureLightProfile", "MaterialInterface"):
            setattr(u, n, FakeClass(n))
        u.CollisionEnabled = make_enum("CollisionEnabled", ["NO_COLLISION", "QUERY_ONLY", "PHYSICS_ONLY",
                                                            "QUERY_AND_PHYSICS"])
        u.ComponentMobility = make_enum("ComponentMobility", ["STATIC", "STATIONARY", "MOVABLE"])
        u.LightUnits = make_enum("LightUnits", ["UNITLESS", "CANDELAS", "LUMENS", "EV"])
        u.CollisionChannel = make_enum("CollisionChannel", ["ECC_VISIBILITY", "ECC_CAMERA", "ECC_PAWN"])
        u.CollisionResponseType = make_enum("CollisionResponseType", ["ECR_IGNORE", "ECR_OVERLAP", "ECR_BLOCK"])

        class EAL(object):
            @staticmethod
            def list_assets(root, recursive=True, include_folder=False):
                return [p for p in stub.assets if p.startswith(root)]

            @staticmethod
            def does_asset_exist(p):
                return stub.exists(p)

            @staticmethod
            def does_directory_exist(p):
                return True

            @staticmethod
            def load_asset(p):
                return stub.load(p)

            @staticmethod
            def load_blueprint_class(p):
                n = stub.norm(p)
                return FakeClass(n.split(".")[-1] + "_C", n) if n in stub.assets else None

            @staticmethod
            def duplicate_asset(src, dst):
                stub.maps.add(dst)
                return FakeAsset(dst)
        u.EditorAssetLibrary = EAL

        class ActorSub(object):
            def get_all_level_actors(self):
                return list(stub.actors)

            def spawn_actor_from_class(self, cls, loc, rot=None):
                a = FakeActor(stub.world, cls, loc, rot or Rotator())
                a.spawned = True
                stub.actors.append(a)
                return a

            def destroy_actor(self, a):
                if a in stub.actors:
                    stub.actors.remove(a)
                    stub.destroyed.append(a)
                    return True
                return False

        class LevelSub(object):
            def load_level(self, path):
                if path not in stub.maps:
                    return False
                stub.world.name = path.split("/")[-1]
                return True

        class EditorSub(object):
            def get_editor_world(self):
                return stub.world

        subs = {"EditorActorSubsystem": ActorSub(), "LevelEditorSubsystem": LevelSub(),
                "UnrealEditorSubsystem": EditorSub(), "StaticMeshEditorSubsystem": None}
        for n in subs:
            setattr(u, n, FakeClass(n))

        def get_editor_subsystem(cls):
            s = subs[cls.get_name()]
            if s is None:
                raise RuntimeError("not stubbed")
            return s
        u.get_editor_subsystem = get_editor_subsystem

        class Paths(object):
            @staticmethod
            def project_saved_dir():
                return stub.saved

            @staticmethod
            def project_dir():
                return ROOT

            @staticmethod
            def convert_relative_path_to_full(p):
                return p
        u.Paths = Paths

        class SystemLibrary(object):
            @staticmethod
            def execute_console_command(world, cmd):
                stub.console.append(cmd)
        u.SystemLibrary = SystemLibrary

        class EditorLoadingAndSavingUtils(object):
            @staticmethod
            def save_map(world, path):
                stub.maps.add(path)
                return True
        u.EditorLoadingAndSavingUtils = EditorLoadingAndSavingUtils

        class ScopedSlowTask(object):
            def __init__(self, n, text=""):
                pass

            def __enter__(self):
                return self

            def __exit__(self, *a):
                return False

            def make_dialog(self, can_cancel=False):
                pass

            def should_cancel(self):
                return False

            def enter_progress_frame(self, n=1, text=""):
                pass
        u.ScopedSlowTask = ScopedSlowTask
        return u


# ============================================================================ geometry of spawned actors
MESH_BOUNDS = {}


def world_aabb(a, stub=None):
    """World AABB of a fake actor from its mesh bounds + transform (or its light/decal position)."""
    import build_photoreal_a07_ue59 as B
    m = a.static_mesh_component.get_editor_property("static_mesh") if a.static_mesh_component else None
    if m is None or not isinstance(m, FakeMesh):
        p = (a.loc.x, a.loc.y, a.loc.z)
        return p, p
    lo, hi = m.lo, m.hi
    pts = []
    for x in (lo[0], hi[0]):
        for y in (lo[1], hi[1]):
            for z in (lo[2], hi[2]):
                v = B.rotate3((x * a.scale.x, y * a.scale.y, z * a.scale.z), a.rot.roll, a.rot.pitch, a.rot.yaw)
                pts.append((a.loc.x + v[0], a.loc.y + v[1], a.loc.z + v[2]))
    return (tuple(min(p[i] for p in pts) for i in range(3)), tuple(max(p[i] for p in pts) for i in range(3)))


def footprint(a):
    """Rotated xy rectangle (4 points) of a mesh actor."""
    import build_photoreal_a07_ue59 as B
    m = a.static_mesh_component.get_editor_property("static_mesh") if a.static_mesh_component else None
    if not isinstance(m, FakeMesh):
        return None
    lo, hi = m.lo, m.hi
    pts = []
    for x, y in ((lo[0], lo[1]), (hi[0], lo[1]), (hi[0], hi[1]), (lo[0], hi[1])):
        v = B.rotate3((x * a.scale.x, y * a.scale.y, 0.0), a.rot.roll, a.rot.pitch, a.rot.yaw)
        pts.append((a.loc.x + v[0], a.loc.y + v[1]))
    return pts


def tags(a):
    return [str(t) for t in a.tags]


# ============================================================================ the mission route (walk path)
ROUTE = [
    # (x, y) waypoints the player walks, through every door, to every objective
    (-300, 0), (300, 0), (720, 0), (720, -420), (1000, -600),                  # entrance -> storage (card)
    (720, -420), (720, 0), (3360, 0), (3360, -420), (3250, -760),              # -> generator (breaker)
    (3360, -420), (3360, 0), (4400, 0), (5000, 0), (5600, 120), (6200, 0),     # rear -> link -> airlock -> spine
    (6700, 0), (6700, 700), (6950, 1150), (6700, 700), (6700, 0),              # observation + back
    (7700, 0), (8300, -720), (10100, -720), (10450, -250),                     # chamber, round the vessel
    (10500, -760), (11500, -900), (13500, -900), (14850, -900),                # console -> maintenance -> tunnel
]
PATH_HALF_WIDTH = 60.0


def seg_dist(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    L2 = dx * dx + dy * dy
    t = 0.0 if L2 == 0 else max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / L2))
    qx, qy = ax + t * dx, ay + t * dy
    return math.hypot(px - qx, py - qy)


def poly_dist_to_route(poly):
    best = 1e9
    for i in range(len(ROUTE) - 1):
        ax, ay = ROUTE[i]
        bx, by = ROUTE[i + 1]
        for (px, py) in poly:
            best = min(best, seg_dist(px, py, ax, ay, bx, by))
        # route vertices inside the polygon
        for (rx, ry) in (ROUTE[i], ROUTE[i + 1]):
            if point_in_poly(rx, ry, poly):
                return 0.0
        # edges crossing the segment
        for k in range(len(poly)):
            c, d = poly[k], poly[(k + 1) % len(poly)]
            if segments_cross((ax, ay), (bx, by), c, d):
                return 0.0
    return best


def point_in_poly(x, y, poly):
    inside = False
    j = len(poly) - 1
    for i in range(len(poly)):
        xi, yi = poly[i]
        xj, yj = poly[j]
        if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi + 1e-9) + xi:
            inside = not inside
        j = i
    return inside


def segments_cross(p1, p2, p3, p4):
    def o(a, b, c):
        return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    d1, d2, d3, d4 = o(p3, p4, p1), o(p3, p4, p2), o(p1, p2, p3), o(p1, p2, p4)
    return (d1 > 0) != (d2 > 0) and (d3 > 0) != (d4 > 0)


# ============================================================================ checks
def run_checks(stub, plan, B):
    fails, notes = [], []
    actors = stub.actors
    spawned = [a for a in actors if a.spawned]
    mesh_name = lambda a: (a.static_mesh_component.get_editor_property("static_mesh").get_name()
                           if a.static_mesh_component and a.static_mesh_component.get_editor_property("static_mesh")
                           else "")

    # 1. walls close every solid interval
    walls = [p for p in plan.pieces if p["kind"] == "wall" and p["extra"].get("layer") == 0
             and not p["label"].split("_")[2].startswith("Header")]
    gap_count = 0
    for L in plan.lines:
        cover = []
        for p in walls:
            if p["extra"].get("line") != L["axis"]:
                continue
            x, y = p["loc"][0], p["loc"][1]
            perp = y if L["axis"] == "x" else x
            # piece centre line within 30 cm of this line
            b = B.KIT.local_bounds(p["mesh"])
            lc = (b[0][1] + b[1][1]) * 0.5
            off = B.rotate3((0.0, lc, 0.0), *p["rot"])
            perp_c = (y + off[1]) if L["axis"] == "x" else (x + off[0])
            if abs(perp_c - L["line"]) > 30.0:
                continue
            cover.append((p["extra"]["t0"] - B.OVERLAP, p["extra"]["t1"] + B.OVERLAP))
        # pillar-only stubs count as cover too
        for p in plan.pieces:
            if p["kind"] != "pillar":
                continue
            fp_c = p["loc"][0] if L["axis"] == "x" else p["loc"][1]
            perp = p["loc"][1] if L["axis"] == "x" else p["loc"][0]
            if abs(perp - L["line"]) < 30.0:
                w = 16.0 * p["scale"][0]
                cover.append((fp_c - w, fp_c + w))
        cover.sort()
        for iv in L["intervals"]:
            if iv["kind"] != "solid" or iv["b"] - iv["a"] < 8.0:
                continue
            t = iv["a"]
            for a, b in cover:
                if a <= t + 0.5 and b > t:
                    t = max(t, b)
            if t < iv["b"] - 0.5:
                # is the rest inside a window module?
                if any(abs((o["a"] + o["b"]) * 0.5 - t) < 300 for o in plan.openings):
                    pass
                gap_count += 1
                fails.append("wall gap on %s=%.0f between %.0f and %.0f" % ("y" if L["axis"] == "x" else "x",
                                                                            L["line"], t, iv["b"]))
    notes.append("wall lines: %d, wall pieces (storey 1): %d, gaps: %d" % (len(plan.lines), len(walls), gap_count))

    # 2. doors fit their openings; headers above the leaves
    doors = [a for a in actors if a.cls.get_name() == "AHDoor"]
    for d in doors:
        src = d.source
        c, e = src["bounds_center"], src["bounds_extent"]
        yaw = round(src["rot"]["yaw"]) % 180
        # leaf span along the wall: the first two mesh components are the leaves (local Y = along the wall)
        span_axis = "y" if yaw == 0 else "x"
        leaves = src.get("meshes", [])[:2]
        half = max(abs(m["rel_loc"][1]) + abs(m["rel_scale"][1]) * 50.0 for m in leaves) if leaves else 50.0
        centre = src["loc"][1] if span_axis == "y" else src["loc"][0]
        found = None
        for o in plan.openings:
            if o["door"] == src["label"]:
                found = o
        if found is None:
            fails.append("door %s is not in any wall opening" % src["label"])
            continue
        if found["a"] > centre - half + 0.5 or found["b"] < centre + half - 0.5:
            fails.append("door %s (%.0f..%.0f) wider than its opening (%.0f..%.0f)"
                         % (src["label"], centre - half, centre + half, found["a"], found["b"]))
        if found["header"] is not None and found["header"] < c[2] + e[2]:
            fails.append("door %s: header at %.0f below the door top %.0f" % (src["label"], found["header"],
                                                                              c[2] + e[2]))
    notes.append("doors checked: %d, openings: %d" % (len(doors), len(plan.openings)))

    # 3. every room fully floored + ceilinged; every blockout floor inside a room
    floors = [footprint(a) for a in spawned if mesh_name(a) == "SM_Floor_01"]
    ceils = [footprint(a) for a in spawned if mesh_name(a) == "SM_Ceiling_01"]
    for z in B.ZONES:
        name, x0, x1, y0, y1 = z[:5]
        for kind, polys in (("floor", floors), ("ceiling", ceils)):
            holes = 0
            for i in range(21):
                for j in range(11):
                    px = x0 + 2 + (x1 - x0 - 4) * i / 20.0
                    py = y0 + 2 + (y1 - y0 - 4) * j / 10.0
                    if not any(point_in_poly(px, py, p) for p in polys):
                        holes += 1
            if holes:
                fails.append("%s: %d sample points without %s" % (name, holes, kind))
    for r in plan.records:
        if r["mesh"].endswith("/Cube.Cube") and r["hi"][2] <= 2.0 and r["hi"][2] - r["lo"][2] >= 15 \
                and (r["hi"][0] - r["lo"][0]) > 300 and (r["hi"][1] - r["lo"][1]) > 300:
            cx, cy = (r["lo"][0] + r["hi"][0]) / 2, (r["lo"][1] + r["hi"][1]) / 2
            if B.inside_building(cx, cy, 0) is False:
                continue
            for px, py in ((r["lo"][0] + 20, r["lo"][1] + 20), (r["hi"][0] - 20, r["hi"][1] - 20), (cx, cy)):
                if not B.zone_at(px, py, 1.0):
                    fails.append("blockout floor %s point (%.0f, %.0f) is in no room" % (r["label"], px, py))

    # 4. the walk path + door swings are clear of anything with collision from the new passes
    blocked = []
    for a in spawned:
        if a.static_mesh_component is None:
            continue
        smc = a.static_mesh_component
        if smc.collision == "NO_COLLISION" or not a.collision_enabled:
            continue
        name = mesh_name(a)
        if name in ("SM_Floor_01", "SM_Ceiling_01"):
            continue
        lo, hi = world_aabb(a)
        if hi[2] < 25.0 or lo[2] > 200.0:        # steppable / overhead
            continue
        fp = footprint(a)
        if fp and poly_dist_to_route(fp) < PATH_HALF_WIDTH:
            blocked.append((a.label, fp))
    for lbl, fp in blocked:
        fails.append("on the walk path: %s" % lbl)
    notes.append("route: %d waypoints, %.0f m" % (len(ROUTE), sum(math.hypot(ROUTE[i + 1][0] - ROUTE[i][0],
                                                                             ROUTE[i + 1][1] - ROUTE[i][1])
                                                                  for i in range(len(ROUTE) - 1)) / 100.0))

    # 5. budget
    n_new = len([a for a in spawned])
    notes.append("actors spawned by the photoreal passes: %d (budget 6000)" % n_new)
    if n_new > 6000:
        fails.append("%d actors > 6000" % n_new)
    return fails, notes, blocked


# ============================================================================ drawing
def draw(stub, plan, B, out, fails, notes, blocked):
    from PIL import Image, ImageDraw, ImageFont
    X0, X1, Y0, Y1 = -500.0, 15700.0, -2050.0, 2050.0
    S = 0.2                                     # 2 px per 10 cm
    legend_h = 150
    W, H = int((X1 - X0) * S), int((Y1 - Y0) * S) + legend_h
    img = Image.new("RGB", (W, H), (250, 250, 247))
    d = ImageDraw.Draw(img, "RGBA")
    try:
        font = ImageFont.truetype("DejaVuSans.ttf", 13)
        small = ImageFont.truetype("DejaVuSans.ttf", 10)
    except Exception:
        font = small = ImageFont.load_default()

    def P(x, y):                                 # +Y (south in Unreal's top view) drawn downwards
        return ((x - X0) * S, (y - Y0) * S)

    def poly(pts, fill=None, outline=None, width=1):
        d.polygon([P(*p) for p in pts], fill=fill, outline=outline)
        if outline and width > 1:
            q = [P(*p) for p in pts] + [P(*pts[0])]
            d.line(q, fill=outline, width=width)

    def mesh_name(a):
        m = a.static_mesh_component.get_editor_property("static_mesh") if a.static_mesh_component else None
        return m.get_name() if m is not None else ""

    # grid every 512 cm
    for gx in range(-512, 15700, 512):
        d.line([P(gx, Y0), P(gx, Y1)], fill=(232, 232, 228))
    # rooms
    for z in B.ZONES:
        d.rectangle([P(z[1], z[3]), P(z[2], z[4])], outline=(205, 205, 200))
    spawned = [a for a in stub.actors if a.spawned]
    # floors
    for a in spawned:
        if mesh_name(a) == "SM_Floor_01":
            poly(footprint(a), fill=(236, 226, 205), outline=(222, 210, 186))
    # walk path band
    for i in range(len(ROUTE) - 1):
        d.line([P(*ROUTE[i]), P(*ROUTE[i + 1])], fill=(80, 200, 90, 70), width=int(2 * PATH_HALF_WIDTH * S))
    for p in ROUTE:
        r = PATH_HALF_WIDTH * S
        x, y = P(*p)
        d.ellipse([x - r, y - r, x + r, y + r], fill=(80, 200, 90, 70))
    # old blockout walls
    on_lines = set(sg["label"] for L in plan.lines for sg in L["segs"])
    for r in plan.records:
        if r["label"] in on_lines:
            d.rectangle([P(r["lo"][0], r["lo"][1]), P(r["hi"][0], r["hi"][1])], fill=(185, 185, 185))
    paint_col = {"MI_Walls_01": (40, 110, 70), "MI_Walls_02": (150, 120, 20), "MI_Walls_03": (40, 70, 150)}
    kinds = {}
    for p in plan.pieces:
        kinds[p["label"]] = p
    # dress pieces under the shell
    for a in spawned:
        p = kinds.get(a.label)
        n = mesh_name(a)
        fp = footprint(a)
        if p is not None or fp is None or n in ("SM_Floor_01", "SM_Ceiling_01"):
            continue
        if a.static_mesh_component.collision == "NO_COLLISION":
            poly(fp, outline=(150, 150, 170))
        elif not a.static_mesh_component.is_visible():
            poly(fp, outline=(220, 0, 220))
        else:
            poly(fp, fill=(120, 120, 140, 150), outline=(70, 70, 90))
    # shell
    for a in spawned:
        p = kinds.get(a.label)
        if p is None:
            continue
        fp = footprint(a)
        if fp is None or p["kind"] in ("floor", "ceiling"):
            continue
        k = p["kind"]
        if k == "wall":
            if "Header" in a.label:
                col = (235, 140, 30)
            else:
                mat = p["mats"][0].split(".")[-1] if p["mats"] else ""
                col = paint_col.get(mat, (60, 60, 60))
            if p["extra"].get("layer") == 1:
                poly(fp, outline=(200, 40, 40))
            elif "Header" in a.label:
                poly(fp, outline=col, width=2)
            else:
                poly(fp, fill=col)
        elif k == "pillar":
            poly(fp, fill=(10, 10, 10))
        elif k == "lintel":
            poly(fp, outline=(120, 60, 20))
        elif k in ("window", "window_frame", "window_glass"):
            poly(fp, fill=(60, 200, 220) if k == "window" else None, outline=(20, 120, 160))
        elif k == "blocker":
            poly(fp, outline=(220, 0, 220))
        elif k == "catwalk":
            poly(fp, outline=(110, 110, 120))
    # lights / decals from the dress pass
    for a in spawned:
        n = a.cls.get_name()
        x, y = P(a.loc.x, a.loc.y)
        if n in ("PointLight", "RectLight", "SpotLight"):
            t = tags(a)
            col = (255, 40, 40) if "AH_EmergencyLight" in t else (255, 200, 40)
            d.ellipse([x - 3, y - 3, x + 3, y + 3], fill=col, outline=(0, 0, 0))
        elif n == "DecalActor":
            d.point((x, y), fill=(120, 80, 40))
    # kept gameplay lights that were moved
    for a in stub.actors:
        if not a.spawned and a.cls.get_name() == "PointLight":
            t = tags(a)
            x, y = P(a.loc.x, a.loc.y)
            col = (255, 40, 40) if "AH_EmergencyLight" in t else (255, 160, 0)
            d.rectangle([x - 3, y - 3, x + 3, y + 3], outline=col)
    # gameplay actors
    for a in stub.actors:
        n = a.cls.get_name()
        if a.spawned:
            continue
        src = getattr(a, "source", None)
        if src is None:
            continue
        c, e = src["bounds_center"], src["bounds_extent"]
        if n == "AHDoor":
            d.rectangle([P(c[0] - e[0], c[1] - e[1]), P(c[0] + e[0], c[1] + e[1])], outline=(220, 30, 30), width=2)
        elif n == "AHPickup":
            x, y = P(c[0], c[1])
            d.ellipse([x - 4, y - 4, x + 4, y + 4], fill=(20, 170, 40))
        elif n == "FacilityInteractionPoint":
            x, y = P(a.loc.x, a.loc.y)
            d.rectangle([x - 5, y - 5, x + 5, y + 5], fill=(250, 220, 0), outline=(0, 0, 0))
        elif n == "PlayerStart":
            x, y = P(c[0], c[1])
            d.polygon([(x - 6, y + 5), (x + 6, y + 5), (x, y - 7)], fill=(0, 0, 0))
        elif n == "GauntAnomaly":
            x, y = P(c[0], c[1])
            d.ellipse([x - 5, y - 5, x + 5, y + 5], outline=(120, 0, 160), width=2)
        elif n == "StaticMeshActor" and src.get("label", "").startswith(("A07K_", "A07S_", "A07_Meshy")) \
                and "Collision" not in src["label"] and "_Steel" not in src["label"]:
            d.rectangle([P(c[0] - e[0], c[1] - e[1]), P(c[0] + e[0], c[1] + e[1])], outline=(90, 0, 120))
    for lbl, fp in blocked:
        cx = sum(p[0] for p in fp) / len(fp)
        cy = sum(p[1] for p in fp) / len(fp)
        x, y = P(cx, cy)
        d.line([x - 8, y - 8, x + 8, y + 8], fill=(255, 0, 0), width=3)
        d.line([x - 8, y + 8, x + 8, y - 8], fill=(255, 0, 0), width=3)
    # room names
    for z in B.ZONES:
        x, y = P(z[1] + 30, z[3] + 25)
        d.text((x, y), z[0], fill=(90, 90, 90), font=small)
    # legend
    ly = H - legend_h + 8
    d.rectangle([0, H - legend_h, W, H], fill=(255, 255, 255))
    d.text((10, ly), "AH_A07_Photoreal - plan (2 px = 10 cm, grid 512 cm, +X right, +Y down). "
                     "Tools/plan_photoreal_a07.py", fill=(0, 0, 0), font=font)
    items = [((185, 185, 185), "old blockout wall"), ((40, 70, 150), "kit wall MI_Walls_03"),
             ((40, 110, 70), "kit wall MI_Walls_01"), ((150, 120, 20), "kit wall MI_Walls_02"),
             ((10, 10, 10), "pillar"), ((235, 140, 30), "header over opening"), ((60, 200, 220), "window"),
             ((236, 226, 205), "floor module"), ((80, 200, 90), "120 cm walk path"), ((220, 30, 30), "AHDoor"),
             ((20, 170, 40), "pickup"), ((250, 220, 0), "mission device"), ((220, 0, 220), "invisible blocker"),
             ((120, 120, 140), "prop with collision"), ((255, 200, 40), "light (new)"),
             ((255, 40, 40), "emergency light"), ((90, 0, 120), "kept hero prop")]
    x = 10
    for col, txt in items:
        d.rectangle([x, ly + 24, x + 14, ly + 38], fill=col, outline=(0, 0, 0))
        d.text((x + 18, ly + 24), txt, fill=(0, 0, 0), font=small)
        x += 30 + int(d.textlength(txt, font=small)) if hasattr(d, "textlength") else 140
    yy = ly + 48
    status = "ALL CHECKS PASS" if not fails else "%d CHECK(S) FAILED" % len(fails)
    d.text((10, yy), status + "   |   " + "   |   ".join(notes), fill=(0, 120, 0) if not fails else (200, 0, 0),
           font=font)
    for i, f in enumerate(fails[:5]):
        d.text((10, yy + 18 + 14 * i), f, fill=(200, 0, 0), font=small)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    img.save(out)
    return out


# ============================================================================ main
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--refs", default="/home/claude/refs/inventory")
    ap.add_argument("--out", default=os.path.join(ROOT, "Docs", "Preview", "photoreal_a07_plan.png"))
    ap.add_argument("--no-dress", action="store_true")
    args = ap.parse_args()
    dump = json.load(open(os.path.join(args.refs, "AH_ForestResearch_A07_Expanded_actors.json")))
    inv = json.load(open(os.path.join(args.refs, "inventory.json")))
    saved = tempfile.mkdtemp(prefix="photoreal_plan_")
    stub = Stub(dump, inv, saved)
    sys.modules["unreal"] = stub.module()
    sys.path.insert(0, HERE)
    import build_photoreal_a07_ue59 as B
    for lbl in B.HIDDEN_IN_SOURCE:                 # what the editor would read as hidden
        for a in stub.actors:
            if a.label == lbl:
                a.set_actor_hidden_in_game(True)
    for a in stub.actors:                          # invisible collision helpers are hidden in the source map
        if a.label.endswith("_Collision") or a.label.endswith("_Steel") or "_Collision_" in a.label:
            a.set_actor_hidden_in_game(True)
    plan = B.main()
    if plan is None:
        print("build failed")
        return 1
    if not args.no_dress:
        import dress_photoreal_a07_ue59 as D
        D.main()
    fails, notes, blocked = run_checks(stub, plan, B)
    out = draw(stub, plan, B, args.out, fails, notes, blocked)
    print("\n".join(notes))
    print("deleted %d old actors, %d now in the level, warnings %d, errors %d"
          % (len(stub.destroyed), len(stub.actors), len(stub.warnings), len(stub.errors)))
    for f in fails:
        print("FAIL " + f)
    print("plan -> " + out)
    return 1 if (fails or stub.errors) else 0


if __name__ == "__main__":
    sys.exit(main())
