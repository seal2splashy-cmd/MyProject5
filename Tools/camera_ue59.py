"""camera_ue59.py - the air, and how it's all seen: the same on every floor but for what's in LOOK. The builders hand it their fog and their post process volume.
The player's own camera (UBodycamLensComponent) does the lens: bloom, edges, blur. This is the film."""
import unreal
X = unreal
# floor: how thick the air is, how fast it thins out going up, how far off it's still worked out; the least and the most light the eye gets used to, and which side of right it stays; contrast, colour; the light that looks white (K); what the shadows and the lights lean to
LOOK = dict(
    hospital=dict(white=6100, fog=.026, fall=.12, far=3500., least=2.7, most=8., bias=-.42, contrast=1.10, colour=.90, dark=(.96, 1.02, 1.00), light=(1.02, 1.01, .97)),
    quarters=dict(white=4700, fog=.016, fall=.10, far=5000., least=2.8, most=26., bias=-.52, contrast=1.10, colour=.94, dark=(1.02, 1.00, .96), light=(1.02, 1.00, .96)),
    farm=dict(white=5600, fog=.018, fall=.06, far=5000., least=2.8, most=60., bias=-.52, contrast=1.10, colour=.92, dark=(.97, 1.02, 1.00), light=(1.01, 1.01, .98)),
    archive=dict(white=4700, fog=.020, fall=.05, far=6000., least=2.8, most=60., bias=-.45, contrast=1.10, colour=.90, dark=(.98, 1.00, 1.03), light=(1.02, 1.00, .97)),
    lockdown=dict(white=5200, fog=.024, fall=.05, far=6000., least=2.8, most=60., bias=-.45, contrast=1.12, colour=.90, dark=(.95, 1.03, .99), light=(1.02, 1.01, .96)))


def put(o, k, v):
    try:
        o.set_editor_property(k, v)
        return True
    except Exception:
        return False


def air(c, floor):
    k = LOOK[floor]
    put(c, "fog_density", k["fog"])
    put(c, "fog_height_falloff", k["fall"])
    put(c, "volumetric_fog_distance", k["far"])
    put(c, "volumetric_fog_scattering_distribution", .42)
    put(c, "volumetric_fog_extinction_scale", 1.)


def film(s, floor):
    k = LOOK[floor]
    V = lambda r, g, b, w: X.Vector4(r, g, b, w)
    for n, v in (("white_temp", float(k["white"])), ("auto_exposure_min_brightness", k["least"]), ("auto_exposure_max_brightness", k["most"]), ("auto_exposure_bias", k["bias"]), ("local_exposure_highlight_contrast_scale", .72), ("local_exposure_shadow_contrast_scale", .92),
                 ("color_contrast", V(1, 1, 1, k["contrast"])), ("color_contrast_shadows", V(1, 1, 1, .93)), ("color_saturation", V(1, 1, 1, k["colour"])), ("color_gain_shadows", V(*k["dark"], 1.)), ("color_gain_highlights", V(*k["light"], 1.)), ("film_toe", .57), ("film_slope", .90), ("film_shoulder", .28), ("vignette_intensity", .30), ("film_grain_intensity", .12)):
        if not (put(s, "override_" + n, True) and put(s, n, v)):
            X.log_error("[camera] " + n)
