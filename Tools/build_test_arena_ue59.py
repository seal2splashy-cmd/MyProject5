"""
build_test_arena_ue59.py - run INSIDE the Unreal Editor:  py "C:/UE5Projects/MyProject5/Tools/build_test_arena_ue59.py"

Builds /Game/Maps/AH_TestArena (safe to re-run, it replaces its own actors): a bright, plain hall for testing the
player - even light so arms and hands can be seen properly, measured walls, a doorway, a corridor to brace in, steps,
a ramp, a crawl gap, physics crates, a 1 m floor grid, and harmless enemies that come back when they die.
The normal TestArena isn't touched. Docs/TEST_ARENA.md
"""
import os
import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
MAP = "/Game/Maps/AH_TestArena"
MATS = "/Game/Generated/TestArena"
eal = unreal.EditorAssetLibrary

# the helpers of the other level builder (spawn, block, try_set), without running it
g = {"MYPROJECT5_SETUP_AS_LIBRARY": True, "__name__": "setup_library", "__file__": os.path.join(PROJECT_DIR, "Tools", "ue_setup_project.py")}
exec(compile(open(g["__file__"]).read(), g["__file__"], "exec"), g)
g["CUBE"] = eal.load_asset("/Engine/BasicShapes/Cube")
g["CYL"] = eal.load_asset("/Engine/BasicShapes/Cylinder")
spawn, block, try_set = g["spawn"], g["block"], g["try_set"]
mel = unreal.MaterialEditingLibrary


def material(name, colour, rough=0.85, grid=None):
    """Flat colour; grid = (cm, line colour): world-aligned lines so distances can be read off the floor."""
    path = MATS + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, MATS, unreal.Material, unreal.MaterialFactoryNew())
    base = mel.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -500, 0)
    base.set_editor_property("constant", unreal.LinearColor(*colour, 1))
    out = base
    if grid:
        line = mel.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -500, 160)
        line.set_editor_property("constant", unreal.LinearColor(*grid[1], 1))
        code = mel.create_material_expression(m, unreal.MaterialExpressionCustom, -500, 320)
        code.set_editor_property("code", "float2 q = abs(frac(P.xy / %.1f + 0.5) - 0.5) * %.1f; return min(q.x, q.y) < 1.0 ? 1.0 : 0.0;" % (grid[0], grid[0]))
        code.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
        inp = unreal.CustomInput()
        inp.set_editor_property("input_name", "P")
        code.set_editor_property("inputs", [inp])
        wp = mel.create_material_expression(m, unreal.MaterialExpressionWorldPosition, -800, 320)
        mel.connect_material_expressions(wp, "", code, "P")
        out = mel.create_material_expression(m, unreal.MaterialExpressionLinearInterpolate, -200, 0)
        mel.connect_material_expressions(base, "", out, "A")
        mel.connect_material_expressions(line, "", out, "B")
        mel.connect_material_expressions(code, "", out, "Alpha")
    r = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -200, 300)
    r.set_editor_property("r", rough)
    mel.connect_material_property(out, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m)
    eal.save_asset(path)
    return m


def sign(loc, yaw, text, size=24):
    a = spawn(unreal.TextRenderActor, loc, (0, yaw, 0))
    c = a.text_render
    c.set_text(text)
    c.set_world_size(size)
    c.set_text_render_color(unreal.Color(b=30, g=30, r=30, a=255))
    c.set_horizontal_alignment(unreal.HorizTextAligment.EHTA_CENTER)
    a.set_actor_label("Sign_" + text.split("\n")[0].replace(" ", "_")[:24])


def build():
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if eal.does_asset_exist(MAP):
        les.load_level(MAP)
        g["clear_previous"]()
    else:
        les.new_level(MAP)
    floor = material("M_Test_Floor", (0.30, 0.31, 0.32), 0.8, (100.0, (0.16, 0.17, 0.18)))
    wall = material("M_Test_Wall", (0.42, 0.42, 0.40))
    dark = material("M_Test_Trim", (0.10, 0.16, 0.22))
    warm = material("M_Test_Crate", (0.40, 0.24, 0.11))

    W, D, H = 2600, 2000, 380           # hall, cm
    block((0, 0, -10), (W, D, 20), floor, "Floor")
    block((0, 0, H + 10), (W, D, 20), wall, "Ceiling")
    for x, y, sx, sy, n in [(0, D / 2, W, 30, "R"), (0, -D / 2, W, 30, "L"), (W / 2, 0, 30, D, "Far"), (-W / 2, 0, 30, D, "Near")]:
        block((x, y, H / 2), (sx, sy, H), wall, "Wall_" + n)
        block((x, y, 6), (sx + 4, sy + 4, 12), dark, "Skirting_" + n)

    # left side: a 2 m corridor to creep down with a palm on the wall, then a doorway
    block((-500, -640, H / 2), (900, 20, H), wall, "CorridorWall")
    block((-50, -735, H / 2), (20, 30, H), dark, "Door_JambA")
    block((-50, -955, H / 2), (20, 60, H), dark, "Door_JambB")
    block((-50, -838, 300), (20, 180, 160), wall, "Door_Lintel")
    sign((-900, -652, 200), -90, "WALLS\nwalk slowly along them")

    # middle: something solid to slam into, open floor round it
    block((350, 0, H / 2), (60, 60, H), dark, "SlamPillar")
    block((700, 420, H / 2), (20, 420, H), wall, "SlamWall")
    block((-300, 420, 40), (160, 80, 80), warm, "SlamTable")

    # right side: steps, a ramp, a low gap to crouch through
    for i in range(5):
        top = 18 * (i + 1)
        block((-950 + i * 32, 800, top / 2.0), (32, 260, top), dark, "Step_%d" % i)
    block((-690, 800, 45), (210, 260, 90), dark, "Landing")
    block((-415, 800, 41), (354, 260, 10), dark, "Ramp", rot=(-14.7, 0, 0))
    block((150, 800, 250), (120, 380, 260), wall, "CrouchBeam")
    sign((-1050, 975, 220), -90, "STEPS / RAMP / CRAWL")

    for i, (x, y, z) in enumerate([(900, -700, 30), (965, -700, 30), (930, -700, 92), (900, -620, 30), (1040, -600, 30)]):
        block((x, y, z), (60, 60, 60), warm, "Crate_%d" % i, physics=True, rot=(0, (i * 41) % 24 - 12, 0))

    # light: like a bright workshop - rows of soft panels, no dark corners, no blown-out spots
    for i, x in enumerate((-950, -320, 320, 950)):
        for j, y in enumerate((-650, 0, 650)):
            a = spawn(unreal.RectLight, (x, y, H - 6), (-90, 0, 0))
            c = a.get_component_by_class(unreal.RectLightComponent)
            c.set_mobility(unreal.ComponentMobility.MOVABLE)
            try_set(c, "intensity_units", unreal.LightUnits.LUMENS)
            c.set_intensity(16000.0)
            try_set(c, "source_width", 240.0)
            try_set(c, "source_height", 60.0)
            try_set(c, "barn_door_length", 0.0)
            c.set_attenuation_radius(1500.0)
            try_set(c, "use_temperature", True)
            try_set(c, "temperature", 5000.0)
            try_set(c, "cast_shadows", (i + j) % 2 == 0)
            try_set(c, "lighting_channels", unreal.LightingChannels(channel0=True, channel1=True, channel2=False))
            a.set_actor_label("Panel_%d_%d" % (i, j))
    sky = spawn(unreal.SkyLight, (0, 0, 250))
    sc = sky.get_component_by_class(unreal.SkyLightComponent)
    sc.set_mobility(unreal.ComponentMobility.MOVABLE)
    try_set(sc, "intensity", 0.6)
    sky.set_actor_label("Fill")

    ppv = spawn(unreal.PostProcessVolume, (0, 0, 150))
    ppv.set_actor_label("TestExposure")
    try_set(ppv, "unbound", True)
    s = ppv.get_editor_property("settings")
    for k, v in {"override_auto_exposure_method": True, "auto_exposure_method": unreal.AutoExposureMethod.AEM_HISTOGRAM,
                 "override_auto_exposure_bias": True, "auto_exposure_bias": 0.0,
                 "override_auto_exposure_min_brightness": True, "auto_exposure_min_brightness": 6.0,
                 "override_auto_exposure_max_brightness": True, "auto_exposure_max_brightness": 10.0,
                 "override_vignette_intensity": True, "vignette_intensity": 0.2,
                 "override_motion_blur_amount": True, "motion_blur_amount": 0.25}.items():
        try_set(s, k, v)
    try_set(ppv, "settings", s)

    ps = spawn(unreal.PlayerStart, (-700, 0, 100), (0, 0, 0))
    ps.set_actor_label("PlayerStart")

    cls = unreal.load_class(None, "/Script/MyProject5.AHTestSpawner")
    if not cls:
        unreal.log_error("[TestArena] build the C++ first (AAHTestSpawner is missing)")
        return
    husk = unreal.load_class(None, "/Script/MyProject5.Enemy")
    rogue = unreal.load_class(None, "/Script/MyProject5.SmartEnemy")
    for loc, yaw, c, passive, text in [((-250, 0, 0), 180, husk, True, "DUMMY\ndoesn't fight back"),
                                       ((250, 330, 0), 180, husk, True, "DUMMY 2"),
                                       ((620, 560, 0), 180, rogue, True, "ROGUE DUMMY"),
                                       ((1100, 0, 0), 180, husk, False, "FIGHTS\n(no damage)")]:
        a = spawn(cls, loc, (0, yaw, 0))
        a.set_editor_property("enemy_class", c)
        a.set_editor_property("harmless", True)
        a.set_editor_property("passive", passive)
        a.set_editor_property("label", text)
        a.set_actor_label("Spawner_" + text.split("\n")[0].replace(" ", "_"))

    # far right corner: her den, behind a drop door. The button's a few steps off, round the corner
    dx, dy = 780, 780
    block((dx, 620, H / 2), (36, 120, H), wall, "Den_WallA")
    block((dx, 940, H / 2), (36, 120, H), wall, "Den_WallB")
    block((1040, 560, H / 2), (520, 20, H), wall, "Den_WallC")
    block((dx, dy, H - 28), (36, 200, 60), wall, "Den_OverDoor")
    door_class, panel_class = unreal.load_class(None, "/Script/MyProject5.AHBlastDoor"), unreal.load_class(None, "/Script/MyProject5.AHBlastPanel")
    teke = unreal.load_class(None, "/Script/MyProject5.AHTeke")
    if door_class and teke:
        door = spawn(door_class, (dx, dy, 0), (0, 90, 0))
        door.set_editor_property("start_up", False)
        door.set_actor_label("BlastDoor")
        panel = spawn(panel_class, (dx - 20, 610, 118), (0, -90, 0))
        panel.set_editor_property("door", door)
        panel.set_actor_label("BlastPanel")
        a = spawn(cls, (1090, 780, 0), (0, 180, 0))
        a.set_editor_property("enemy_class", teke)
        a.set_editor_property("harmless", True)
        a.set_editor_property("label", "SHE HEARS YOU")
        a.set_actor_label("Spawner_Teke")
        sign((dx - 20, 700, 250), 180, "BLAST DOOR\nthe only thing that stops her")
    left = unreal.load_class(None, "/Script/MyProject5.AHLeftover")
    if left:
        # three on the floor (they'll tie themselves together), and one that waits on the ceiling
        for i, (x, y) in enumerate(((-620, 540), (-720, 590), (-560, 610))):
            a = spawn(cls, (x, y, 0), (0, 40 * i, 0))
            a.set_editor_property("enemy_class", left)
            a.set_editor_property("harmless", True)
            a.set_editor_property("respawn_seconds", 25.0)
            a.set_editor_property("label", "LEFTOVERS\nstamp on them" if i == 0 else "")
            a.set_actor_label("Spawner_Leftover_%d" % i)

    # a door at the end of the corridor: put an arm through the handles and see how long it lasts
    swing = unreal.load_class(None, "/Script/MyProject5.AHDoor")
    if swing:
        a = spawn(swing, (-50, -837, 0), (0, 0, 0))
        for k, v in dict(width=173.0, height=217.0, show_frame=False).items():
            a.set_editor_property(k, v)
        a.set_actor_label("Door_Jam")
        sign((-64, -837, 250), 180, "carry an arm, let go of it here")
    # something to eat
    food = unreal.load_class(None, "/Script/MyProject5.AHPickup")
    if food and hasattr(unreal.AHPickupType, "ORGAN"):
        for i, (k, y) in enumerate((("BLOOD_BAG", 392), ("TIN", 420), ("ORGAN", 450))):
            a = spawn(food, (-345, y - 8 + 8 * i, 80), (0, 15 * i, 0))
            a.set_editor_property("type", getattr(unreal.AHPickupType, k))
            a.rerun_construction_scripts() if hasattr(a, "rerun_construction_scripts") else a.set_actor_location(a.get_actor_location() + unreal.Vector(0, 0, 0.01), False, False)
            a.set_actor_label("Food_" + k)

    nav = spawn(unreal.NavMeshBoundsVolume, (0, 0, H / 2))
    if nav:
        nav.set_actor_label("NavMeshBounds")
        nav.set_actor_scale3d(unreal.Vector(W / 200.0 + 1, D / 200.0 + 1, H / 200.0 + 1))
        unreal.SystemLibrary.execute_console_command(
            unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world(), "RebuildNavigation")
    les.save_current_level()
    unreal.log("[TestArena] built " + MAP)


build()
