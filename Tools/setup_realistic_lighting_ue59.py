"""
setup_realistic_lighting_ue59.py - run INSIDE the Unreal Editor 5.9 (Tools > Execute Python Script...)
with the level to light open. Physically based night lighting rig for the photoreal maps.

What it does (all idempotent - re-running re-tunes, never duplicates, never deletes your actors):
  1. imports Assets/IES/IES_AH_TacticalTorch.ies -> /Game/Generated/Lighting/IES_AH_TacticalTorch
     (TextureLightProfile; the player's torch loads it by soft path)        ** this asset is SAVED **
  2. makes a centre-weighted exposure metering mask -> /Game/Generated/Rendering/T_AH_MeterMask_CenterWeighted
     (the camera meters on the middle/upper frame, not on your torch-lit hands)   ** this asset is SAVED **
  3. sky: Sky Atmosphere, Sky Light (real-time capture, Lumen-lit), a moonlit night Directional Light
     (0.8 lux, 0.52 deg disc, cool), Volumetric Cloud (low overcast storm deck)
  4. Exponential Height Fog with volumetric fog tuned for dark interiors + forest (torch beams, lamp haze)
  5. RENDER_PostProcess: an unbound Post Process Volume (priority 10) with the realistic exposure
     (histogram, EV100 -1..7.5, slow dark adaptation), filmic defaults, subtle bloom, natural lens falloff,
     no grain/fringing/flares, motion blur ~1/100 s, Lumen + MegaLights quality. The player camera
     sees it and lets it own the exposure range (BodycamLensComponent), so tune each map HERE.
  6. converts every Point/Spot/Rect Light actor in the level to physical units: lumens + colour
     temperature by fixture type (fluorescent 4300 K tube, sodium 2000 K, incandescent 2700 K,
     emergency red, LED), soft-shadow source size, MegaLights on, inverse-square falloff.
     Type comes from the label/tags (fluor/tube/ceiling, sodium/street, bulb/lamp/hanging,
     emerg/alarm, AH_EmergencyLight / AH_PoweredLight) or else from the old colour; it is stored as a
     RENDER_Class_<type> tag so re-runs keep it. Gameplay flicker (FacilityMissionDirector) still works:
     it reads each light's intensity at BeginPlay.

New actors are labelled RENDER_* in the Outliner folder AnomalyHunter/Rendering. Existing sky/fog/moon
actors are adopted (re-tuned, tagged RENDER_Adopted) instead of duplicated.

The LEVEL is not saved: look around (and PIE), then Ctrl+S. Ctrl+Z undoes the level changes.
Tune the numbers in the CONFIG block below; Docs/RENDERING_PHOTOREAL.md explains each one.
"""

import math
import os
import struct
import zlib

import unreal

TAG = "[RenderRig]"
FOLDER = "AnomalyHunter/Rendering"
LIGHTING_DST = "/Game/Generated/Lighting"
RENDERING_DST = "/Game/Generated/Rendering"
IES_NAME = "IES_AH_TacticalTorch"
MASK_NAME = "T_AH_MeterMask_CenterWeighted"

# ----------------------------------------------------------------------------- CONFIG
MOON_LUX = 0.8               # bright full moon is ~0.3 lux; a little more so the forest reads at all
MOON_TEMPERATURE = 7000.0    # physically ~4100 K, but the eye sees moonlight as cool (Purkinje shift)
MOON_PITCH, MOON_YAW = -38.0, 215.0
MOON_ANGLE_DEG = 0.52        # real angular diameter -> correct soft shadow penumbra
SKY_LIGHT_INTENSITY = 0.45   # dark: interiors get next to no sky bounce (bodycam look: pools of light)
ADD_CLOUDS = True            # overcast storm deck; ~1 ms on a 5080. False for pure interiors.

EXPOSURE_MIN_EV100 = 0.5     # the camera won't brighten a dark corridor past this: between the lamps it's
                             # black and the torch does the work (Bodycam reference: hard pools, real dark)
EXPOSURE_MAX_EV100 = 7.5     # brightest: a well-lit fluorescent room ~EV 6-8
EXPOSURE_LOW_PERCENT = 70.0  # meter on the lit part of the frame (the dark stays dark)
EXPOSURE_HIGH_PERCENT = 95.0
EXPOSURE_SPEED_UP = 2.0      # dark -> bright (stops/s)
EXPOSURE_SPEED_DOWN = 0.45   # bright -> dark: slow, like a cheap sensor walking out of a lit room
EXPOSURE_BIAS = 0.0
LOCAL_HIGHLIGHT_CONTRAST = 0.7
LOCAL_SHADOW_CONTRAST = 1.0  # 1 = don't lift shadows

FOG_DENSITY = 0.02           # dusty air: every lamp hangs in its own haze
FOG_HEIGHT_FALLOFF = 0.2
FOG_INSCATTER = (0.0015, 0.0018, 0.0022)   # nits: night air barely glows on its own
VOLUMETRIC_FOG_DISTANCE = 6000.0
VOLUMETRIC_FOG_SCATTERING = 0.7            # forward scattering: beams and light cones look like beams

# fixture types: lumens, temperature K (None = keep a colour), colour, source radius, length (cm), radius cap
FIXTURES = {
    "fluorescent":  dict(lumens=3000.0, kelvin=4300.0, colour=None, radius=1.3, length=118.0, atten=950.0),
    "led_panel":    dict(lumens=3600.0, kelvin=5000.0, colour=None, radius=30.0, length=0.0, atten=1400.0),
    "incandescent": dict(lumens=900.0, kelvin=2700.0, colour=None, radius=3.0, length=0.0, atten=750.0),
    "sodium":       dict(lumens=6000.0, kelvin=2000.0, colour=None, radius=6.0, length=12.0, atten=3000.0),
    "emergency":    dict(lumens=180.0, kelvin=None, colour=(1.0, 0.06, 0.03), radius=4.0, length=0.0, atten=600.0),
    "moonfill":     dict(lumens=600.0, kelvin=6500.0, colour=None, radius=60.0, length=0.0, atten=2500.0),
}
KEYWORDS = [   # first match wins, checked against the label + tags (lower case)
    ("moonfill", ("moonlight", "moon_fill", "moonfill")),
    ("emergency", ("emerg", "alarm", "warning", "beacon", "exitsign", "exit_sign")),
    ("sodium", ("sodium", "street", "yard", "exterior", "flood", "security")),
    ("incandescent", ("bulb", "incand", "hanging", "pendant", "desk", "lamp_warm", "tungsten")),
    ("led_panel", ("led_", "_led", "ledpanel", "panel")),
    ("fluorescent", ("fluor", "tube", "ceiling", "strip", "office", "corridor", "poweredlight", "lab")),
]

# ----------------------------------------------------------------------------- helpers
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
editor_sub = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
eal = unreal.EditorAssetLibrary
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()


def log(msg):
    unreal.log("%s %s" % (TAG, msg))


def warn(msg):
    unreal.log_warning("%s %s" % (TAG, msg))


def try_set(obj, names, value, quiet=False):
    for name in ([names] if isinstance(names, str) else names):
        try:
            obj.set_editor_property(name, value)
            return True
        except Exception:
            continue
    if not quiet:
        warn("couldn't set %s on %s" % (names, obj.get_name() if hasattr(obj, "get_name") else obj))
    return False


def call(obj, method, *args):
    fn = getattr(obj, method, None)
    if fn is None:
        return False
    try:
        fn(*args)
        return True
    except Exception as exc:
        warn("%s(%s): %s" % (method, args, exc))
        return False


def enum_value(enum_name, *members):
    enum = getattr(unreal, enum_name, None)
    if enum is None:
        return None
    for m in members:
        if hasattr(enum, m):
            return getattr(enum, m)
    return None


def project_dir():
    try:
        return os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    except NameError:
        return unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())


def label_of(actor):
    try:
        return actor.get_actor_label()
    except Exception:
        return actor.get_name()


def tags_of(actor):
    try:
        return [str(t) for t in actor.get_editor_property("tags")]
    except Exception:
        return []


def add_tag(actor, tag):
    tags = list(actor.get_editor_property("tags"))
    if tag not in [str(t) for t in tags]:
        tags.append(unreal.Name(tag))
        actor.set_editor_property("tags", tags)


def level_actors():
    return list(actors_sub.get_all_level_actors())


def find_rig_actor(cls, label):
    """Ours by label, else adopt the first existing one of that class, else None."""
    same = [a for a in level_actors() if isinstance(a, cls)]
    for a in same:
        if label_of(a) == label:
            return a, False
    if same:
        a = same[0]
        add_tag(a, "RENDER_Adopted")
        log("adopting the existing %s '%s' (re-tuned, not renamed)" % (cls.__name__, label_of(a)))
        return a, False
    return None, True


def spawn_rig_actor(cls, label, location=(0.0, 0.0, 0.0), rotation=None):
    a, missing = find_rig_actor(cls, label)
    if a is not None:
        return a
    rot = rotation or unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0)
    a = actors_sub.spawn_actor_from_class(cls, unreal.Vector(*location), rot)
    if a is None:
        warn("couldn't spawn %s" % cls.__name__)
        return None
    a.set_actor_label(label)
    a.set_folder_path(unreal.Name(FOLDER))
    log("spawned %s" % label)
    return a


def comp_of(actor, cls):
    try:
        return actor.get_component_by_class(cls)
    except Exception:
        return None


# ----------------------------------------------------------------------------- 1. IES profile
def import_torch_ies():
    src = os.path.join(project_dir(), "Assets", "IES", IES_NAME + ".ies")
    if not os.path.isfile(src):
        warn("missing %s - git pull (the torch falls back to a plain cone)" % src)
        return None
    if not eal.does_directory_exist(LIGHTING_DST):
        eal.make_directory(LIGHTING_DST)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", src)
    task.set_editor_property("destination_path", LIGHTING_DST)
    task.set_editor_property("destination_name", IES_NAME)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    asset_tools.import_asset_tasks([task])
    path = "%s/%s" % (LIGHTING_DST, IES_NAME)
    asset = eal.load_asset(path)
    if asset is None:
        warn("IES import failed (%s)" % src)
        return None
    if not isinstance(asset, unreal.TextureLightProfile):
        warn("%s imported as %s, not a TextureLightProfile" % (path, type(asset).__name__))
    eal.save_asset(path, only_if_is_dirty=False)
    log("torch beam profile: %s" % path)
    return asset


# ----------------------------------------------------------------------------- 2. metering mask
def _png_gray(path, width, height, pixel):
    rows = bytearray()
    for y in range(height):
        rows.append(0)                       # filter: none
        for x in range(width):
            rows.append(max(0, min(255, int(round(pixel(x, y) * 255.0)))))
    def chunk(kind, data):
        c = struct.pack(">I", len(data)) + kind + data
        return c + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(rows), 9))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def meter_weight(x, y, w, h):
    """Centre-weighted, a bit above centre (where you look); the lower-right corner where the
    torch-lit gun and hands sit counts little, so they don't pull the exposure down."""
    u = (x + 0.5) / w
    v = (y + 0.5) / h
    centre = math.exp(-(((u - 0.5) / 0.30) ** 2 + ((v - 0.45) / 0.27) ** 2) * 0.5)
    hands = math.exp(-(((u - 0.68) / 0.22) ** 2 + ((v - 0.92) / 0.20) ** 2) * 0.5)
    return max(0.06, min(1.0, centre * (1.0 - 0.8 * hands)))


def make_meter_mask():
    folder = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "AH_Render")
    if not os.path.isdir(folder):
        os.makedirs(folder)
    png = os.path.join(folder, MASK_NAME + ".png")
    size = 128
    _png_gray(png, size, size, lambda x, y: meter_weight(x, y, size, size))
    if not eal.does_directory_exist(RENDERING_DST):
        eal.make_directory(RENDERING_DST)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", png)
    task.set_editor_property("destination_path", RENDERING_DST)
    task.set_editor_property("destination_name", MASK_NAME)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    asset_tools.import_asset_tasks([task])
    path = "%s/%s" % (RENDERING_DST, MASK_NAME)
    tex = eal.load_asset(path)
    if tex is None:
        warn("metering mask import failed")
        return None
    try_set(tex, "srgb", False)
    grey = enum_value("TextureCompressionSettings", "TC_GRAYSCALE", "TC_DEFAULT")
    if grey is not None:
        try_set(tex, "compression_settings", grey)
    no_mips = enum_value("TextureMipGenSettings", "TMGS_NO_MIPMAPS")
    if no_mips is not None:
        try_set(tex, "mip_gen_settings", no_mips, quiet=True)
    try_set(tex, "never_stream", True, quiet=True)
    eal.save_asset(path, only_if_is_dirty=False)
    log("metering mask: %s" % path)
    return tex


# ----------------------------------------------------------------------------- 3. sky
def setup_sky():
    sky = spawn_rig_actor(unreal.SkyAtmosphere, "RENDER_SkyAtmosphere")

    moon = spawn_rig_actor(unreal.DirectionalLight, "RENDER_Moon", (0.0, 0.0, 1000.0),
                           unreal.Rotator(roll=0.0, pitch=MOON_PITCH, yaw=MOON_YAW))
    if moon is not None:
        moon.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=MOON_PITCH, yaw=MOON_YAW), False)
        c = comp_of(moon, unreal.DirectionalLightComponent)
        if c is not None:
            movable = enum_value("ComponentMobility", "MOVABLE")
            if movable is not None:
                call(c, "set_mobility", movable)
            call(c, "set_intensity", MOON_LUX)               # directional lights are in lux
            call(c, "set_use_temperature", True)
            call(c, "set_temperature", MOON_TEMPERATURE)
            call(c, "set_light_color", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
            try_set(c, "light_source_angle", MOON_ANGLE_DEG)
            try_set(c, "cast_shadows", True)
            try_set(c, "atmosphere_sun_light", True)
            try_set(c, "atmosphere_sun_light_index", 0, quiet=True)
            try_set(c, "cast_cloud_shadows", True, quiet=True)
            try_set(c, "cast_shadows_on_clouds", True, quiet=True)
            try_set(c, "volumetric_scattering_intensity", 1.0, quiet=True)
            try_set(c, "specular_scale", 1.0, quiet=True)

    skylight = spawn_rig_actor(unreal.SkyLight, "RENDER_SkyLight", (0.0, 0.0, 600.0))
    if skylight is not None:
        c = comp_of(skylight, unreal.SkyLightComponent)
        if c is not None:
            movable = enum_value("ComponentMobility", "MOVABLE")
            if movable is not None:
                call(c, "set_mobility", movable)
            try_set(c, "real_time_capture", True)
            captured = enum_value("SkyLightSourceType", "SLS_CAPTURED_SCENE")
            if captured is not None:
                try_set(c, "source_type", captured, quiet=True)
            call(c, "set_intensity", SKY_LIGHT_INTENSITY)
            try_set(c, "lower_hemisphere_is_black", True, quiet=True)
            try_set(c, "cast_shadows", True, quiet=True)
            try_set(c, "cast_volumetric_shadow", True, quiet=True)
            call(c, "recapture_sky")

    if ADD_CLOUDS:
        cloud = spawn_rig_actor(unreal.VolumetricCloud, "RENDER_StormClouds")
        if cloud is not None:
            c = comp_of(cloud, unreal.VolumetricCloudComponent)
            if c is not None:
                try_set(c, "layer_bottom_altitude", 1.2, quiet=True)   # km: a low storm deck
                try_set(c, "layer_height", 5.0, quiet=True)
                try_set(c, "view_sample_count_scale", 1.0, quiet=True)
    return sky


# ----------------------------------------------------------------------------- 4. fog
def setup_fog():
    fog = spawn_rig_actor(unreal.ExponentialHeightFog, "RENDER_HeightFog", (0.0, 0.0, 0.0))
    if fog is None:
        return None
    c = comp_of(fog, unreal.ExponentialHeightFogComponent)
    if c is None:
        return fog
    try_set(c, "fog_density", FOG_DENSITY)
    try_set(c, "fog_height_falloff", FOG_HEIGHT_FALLOFF)
    try_set(c, ["fog_inscattering_luminance", "fog_inscattering_color"], unreal.LinearColor(*FOG_INSCATTER, 1.0))
    try_set(c, ["directional_inscattering_luminance", "directional_inscattering_color"],
            unreal.LinearColor(0.0, 0.0, 0.0, 1.0), quiet=True)
    try_set(c, "start_distance", 0.0, quiet=True)
    try_set(c, "fog_max_opacity", 1.0, quiet=True)
    try_set(c, ["volumetric_fog", "enable_volumetric_fog"], True)
    try_set(c, "volumetric_fog_scattering_distribution", VOLUMETRIC_FOG_SCATTERING, quiet=True)
    try_set(c, "volumetric_fog_albedo", unreal.Color(r=230, g=230, b=228, a=255), quiet=True)
    try_set(c, "volumetric_fog_extinction_scale", 1.0, quiet=True)
    try_set(c, "volumetric_fog_distance", VOLUMETRIC_FOG_DISTANCE, quiet=True)
    try_set(c, "volumetric_fog_start_distance", 0.0, quiet=True)
    return fog


# ----------------------------------------------------------------------------- 5. post process
def setup_post_process(mask):
    ppv = None
    for a in level_actors():
        if isinstance(a, unreal.PostProcessVolume) and label_of(a) == "RENDER_PostProcess":
            ppv = a
            break
    if ppv is None:
        ppv = actors_sub.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0.0, 0.0, 0.0))
        if ppv is None:
            warn("couldn't spawn the post process volume")
            return None
        ppv.set_actor_label("RENDER_PostProcess")
        ppv.set_folder_path(unreal.Name(FOLDER))
        log("spawned RENDER_PostProcess")
    try_set(ppv, ["unbound", "b_unbound"], True)
    try_set(ppv, ["enabled", "b_enabled"], True)
    try_set(ppv, "priority", 10.0)
    try_set(ppv, "blend_weight", 1.0)

    s = ppv.get_editor_property("settings")

    def pp(name, value, override=None):
        ov = override or ("override_" + name)
        ok = try_set(s, ov, True, quiet=True)
        ok = try_set(s, name, value, quiet=True) and ok
        if not ok:
            warn("post process: couldn't set %s" % name)

    histogram = enum_value("AutoExposureMethod", "AEM_HISTOGRAM")
    if histogram is not None:
        pp("auto_exposure_method", histogram)
    pp("auto_exposure_min_brightness", EXPOSURE_MIN_EV100)
    pp("auto_exposure_max_brightness", EXPOSURE_MAX_EV100)
    pp("auto_exposure_low_percent", EXPOSURE_LOW_PERCENT)
    pp("auto_exposure_high_percent", EXPOSURE_HIGH_PERCENT)
    pp("auto_exposure_speed_up", EXPOSURE_SPEED_UP)
    pp("auto_exposure_speed_down", EXPOSURE_SPEED_DOWN)
    pp("auto_exposure_bias", EXPOSURE_BIAS)
    if mask is not None:
        pp("auto_exposure_meter_mask", mask)
    pp("local_exposure_highlight_contrast_scale", LOCAL_HIGHLIGHT_CONTRAST)
    pp("local_exposure_shadow_contrast_scale", LOCAL_SHADOW_CONTRAST)

    pp("bloom_intensity", 0.2)
    pp("lens_flare_intensity", 0.0)
    pp("vignette_intensity", 0.22)
    pp("film_grain_intensity", 0.0)
    pp("scene_fringe_intensity", 0.0)
    pp("motion_blur_amount", 0.6)
    pp("motion_blur_max", 3.0)
    pp("motion_blur_target_fps", 60)

    # Lumen: a notch above default where it shows in dark interiors, no sky leaking indoors
    pp("lumen_final_gather_quality", 1.5)
    pp("lumen_reflection_quality", 1.0)
    pp("lumen_scene_lighting_quality", 1.0)
    pp("lumen_scene_detail", 1.5)
    pp("lumen_skylight_leaking", 0.0)
    pp("lumen_max_trace_distance", 20000.0)
    pp("lumen_max_roughness_to_trace_reflections", 0.6)
    # MegaLights on for this level whatever the project default (bOverride_bMegaLights / bMegaLights)
    if not (try_set(s, ["override_mega_lights", "override_b_mega_lights"], True, quiet=True)
            and try_set(s, ["mega_lights", "b_mega_lights"], True, quiet=True)):
        warn("post process: couldn't force MegaLights on (the project setting still applies)")

    ppv.set_editor_property("settings", s)
    return ppv


# ----------------------------------------------------------------------------- 6. lights
def classify(actor, comp):
    tags = tags_of(actor)
    for t in tags:
        if t.startswith("RENDER_Class_"):
            name = t[len("RENDER_Class_"):]
            if name in FIXTURES:
                return name
    text = (label_of(actor) + " " + " ".join(tags)).lower()
    if "ah_emergencylight" in text:
        return "emergency"
    for name, words in KEYWORDS:
        if any(w in text for w in words):
            return name
    # by the old colour
    try:
        col = comp.get_editor_property("light_color")
        r, g, b = col.r / 255.0, col.g / 255.0, col.b / 255.0
    except Exception:
        r, g, b = 1.0, 1.0, 1.0
    if r > 0.8 and g < 0.35 and b < 0.35:
        return "emergency"
    if r > 0.85 and 0.35 <= g < 0.72 and b < 0.4:
        return "sodium"
    if r >= g >= b and b < 0.75 * r:
        return "incandescent"
    return "fluorescent"


def convert_lights():
    counts = {}
    lumens_units = enum_value("LightUnits", "LUMENS")
    default_ml = enum_value("MegaLightsShadowMethod", "DEFAULT")
    for a in level_actors():
        if not isinstance(a, (unreal.PointLight, unreal.SpotLight, unreal.RectLight)):
            continue
        comp = comp_of(a, unreal.LocalLightComponent)
        if comp is None:
            continue
        kind = classify(a, comp)
        f = FIXTURES[kind]
        add_tag(a, "RENDER_Class_" + kind)
        add_tag(a, "RENDER_PhysicalLight")

        if lumens_units is not None:
            call(comp, "set_intensity_units", lumens_units)
        lumens = f["lumens"]
        if isinstance(comp, unreal.RectLightComponent):
            lumens *= 0.5   # a rect light only emits into its front hemisphere
        call(comp, "set_intensity", lumens)
        if f["kelvin"] is not None:
            call(comp, "set_use_temperature", True)
            call(comp, "set_temperature", f["kelvin"])
            call(comp, "set_light_color", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
        else:
            call(comp, "set_use_temperature", False)
            call(comp, "set_light_color", unreal.LinearColor(*f["colour"], 1.0))

        try_set(comp, "use_inverse_squared_falloff", True, quiet=True)
        try_set(comp, "cast_shadows", True, quiet=True)
        try_set(comp, "allow_mega_lights", True, quiet=True)
        if default_ml is not None:
            try_set(comp, "mega_lights_shadow_method", default_ml, quiet=True)
        try_set(comp, "volumetric_scattering_intensity", 1.0, quiet=True)
        try_set(comp, "specular_scale", 1.0, quiet=True)
        call(comp, "set_attenuation_radius", f["atten"])

        if isinstance(comp, unreal.RectLightComponent):
            if kind == "fluorescent":
                call(comp, "set_source_width", 120.0)
                call(comp, "set_source_height", 12.0)
        elif isinstance(comp, unreal.PointLightComponent):   # spot lights are point lights too
            call(comp, "set_source_radius", f["radius"])
            call(comp, "set_soft_source_radius", 0.0)
            # a tube lies along the light's X axis (horizontal for an unrotated point light)
            length = f["length"] if not isinstance(comp, unreal.SpotLightComponent) else 0.0
            call(comp, "set_source_length", length)
        counts[kind] = counts.get(kind, 0) + 1
    return counts


# ----------------------------------------------------------------------------- main
def main():
    world = editor_sub.get_editor_world()
    if world is None:
        unreal.log_error("%s no level open" % TAG)
        return
    import_torch_ies()
    mask = make_meter_mask()
    setup_sky()
    setup_fog()
    setup_post_process(mask)
    counts = convert_lights()
    summary = ", ".join("%d %s" % (n, k) for k, n in sorted(counts.items())) or "no local lights"
    log("%s: rig ready; lights converted to physical units: %s. Look around / PIE, then Ctrl+S."
        % (world.get_name(), summary))
    log("check: 'r.MegaLights.Visualize 1', 'show VisualizeHDR', 'stat gpu'. Docs/RENDERING_PHOTOREAL.md")


main()
