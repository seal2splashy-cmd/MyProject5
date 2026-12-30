# Photoreal rendering (UE 5.9, RTX 5080 @ 1440p)

What the renderer, camera, torch and lighting rig do, and why. Written Dec 2026 for the photoreal pass.
Everything below was checked against the real 5.9 headers / renderer source (RendererSettings.h, Scene.h,
LightComponent.h, MegaLights.cpp, LumenWorldCache.cpp, LumenHardwareRayTracingCommon.cpp), and Epic's 5.9
MegaLights and Lumen docs. None of it has been run yet: the lead compiles, runs the script, sends screenshots.

## Setup order

1. Plugins (in the .uproject, done by the lead): ProceduralVegetationEditor, DynamicWind (Megaplants),
   PCG, MetaHumanCharacter. Restart the editor after the .ini change (several settings need a restart and a
   shader recompile - the first launch takes a while).
2. Build the C++ (editor closed).
3. Open each photoreal map and run **Tools/setup_realistic_lighting_ue59.py** (Tools > Execute Python Script).
   Then Ctrl+S. Re-run it any time; it re-tunes instead of duplicating.

## Project settings (Config/DefaultEngine.ini, [/Script/Engine.RendererSettings])

| Setting | Value | Why |
|---|---|---|
| r.DynamicGlobalIlluminationMethod / r.ReflectionMethod | 1 / 1 | Lumen GI and reflections, all dynamic (r.AllowStaticLighting False - nothing to bake, the mission switches lights) |
| r.RayTracing, r.Lumen.HardwareRayTracing | True | Hardware RT on the 5080: Lumen traces real triangles, MegaLights needs it. r.SkinCache.CompileShaders is required for RT |
| r.Lumen.HardwareRayTracing.LightingMode | 2 | "Hit Lighting for Reflections": wet concrete, metal, glass reflect real material + lights. 1 (hit lighting for GI too) is far too slow for 60 fps |
| r.Lumen.ScreenTracingSource | 1 | screen traces read the TSR output incl. translucency: less noise from small emissives (LEDs, indicators) |
| r.Lumen.TranslucencyReflections.FrontLayer.EnableForProject | True | proper reflections on glass/water (from the Derelict sample) |
| r.Lumen.WorldCache.Supported | True | 5.9's GPU-driven Lumen World Cache (hit-lit paths instead of the surface cache). Read-only cvar, so it lives here; per-level on/off is r.Lumen.WorldCache.Allowed (scalability) |
| r.RayTracing.RayTracingProxies.ProjectEnabled | True | Nanite meshes get dedicated RT proxies (Epic recommends it; Megascans/Megaplants are Nanite) |
| r.RayTracing.Shadows | False | legacy RT shadows, deprecated by MegaLights |
| r.MegaLights.EnableForProject | True | every local light gets cheap, correct shadowed area lighting: dozens of fluorescents, emergency lights and the torch at a fixed cost |
| r.MegaLights.FrontLayerTranslucency.EnableForProject | False | the extra glass pass can double lighting cost; the lighting volume is fine |
| r.Shadow.Virtual.Enable | 1 | Virtual Shadow Maps for the moon (Epic: directional lights stay on VSM) |
| r.Nanite.ProjectEnabled, r.Nanite.Foliage | True | Nanite + Nanite Foliage for Megaplants |
| r.VirtualTextures, r.VT.TileSize 512 + pool block | | the Derelict kit and Megascans are VT. Pools raised from 256 to 384 MB per format for 16 GB VRAM |
| r.Substrate | False | Megascans materials are the standard shading models |
| r.AntiAliasingMethod | 4 (TSR) | Epic's default for Lumen + Nanite. It resolves Lumen/MegaLights noise and upscales (the Derelict sample ships TAA at native res, which costs the frame rate we need for HWRT) |
| r.DefaultFeature.AutoExposure.ExtendDefaultLuminanceRange | True | exposure in EV100 (the kit is authored for it) |
| r.DefaultFeature.TonemappingMethod | 0 | Filmic tone curve |
| r.DefaultFeature.LensFlare | False | eyes don't flare; bloom stays, subtle |
| r.DefaultFeature.LightUnits | 2 | new lights are placed in lumens |
| r.SupportExpFogMatchesVolumetricFog, SkyAtmosphereAffectsHeightFog, LocalFogVolumes | True | fog and volumetric fog agree; sky tints fog |
| DX12 + SM6 only, HardwareTargeting Desktop/Maximum | | RT, MegaLights and Nanite foliage all need SM6 |

## Scalability (Config/DefaultScalability.ini)

Only these keys change; everything else is Epic's BaseScalability. Default on a 5080 is **Epic**.

| Level | Change |
|---|---|
| High | no hit lighting (`r.Lumen.HardwareRayTracing.HitLighting.Allowed 0`), no world cache, MegaLights 2 samples |
| Epic | hit lighting + world cache on, MegaLights engine defaults (half-res, 4 samples), finer volumetric fog froxels (8 px x 128) |
| Cinematic | MegaLights checkerboard (`DownsampleMode 1`), 4 px fog froxels - screenshots |

## Player camera (UBodycamLensComponent)

Settings > **BODYCAM EFFECTS** = OFF (the default; old saves are migrated once, see `UAHSettingsSave::SettingsVersion`):
a clean camera. REDUCED / FULL bring back the old bodycam footage look exactly as it was (fisheye, fringing,
grain, glitches, rolling shutter, dropped frames, REC overlay). The camera motion (tilt, lean, sway, bob,
landing dip, breathing) is in AMyFPSPawn and is untouched.

Realistic look:
- **Exposure**: histogram, clamped to **EV100 -1 .. 7.5**. Scenes darker than EV -1 render darker than mid-grey,
  so an unlit room is black and needs the torch; a moonlit yard (~EV -2.5) is dim but readable; a fluorescent-lit
  room (~EV 6-8) is normal. Meters on the brightest 40 % (Low 60 / High 95 %) through a **centre-weighted mask**
  that ignores the lower-right corner (your torch-lit gun and hands), so they don't pull the world dark.
  Adapts to light at 2 stops/s, to dark at 0.6 stops/s (step out of a lit room: the corridor is black for a moment).
  Local exposure: highlights 0.7 (blown tubes/torch spot compressed), shadows 1.0 (never lifted).
  The **Brightness** setting adds ± EV on top.
- If the level has an unbound Post Process Volume that sets Min/Max Brightness (the rig's RENDER_PostProcess),
  **the level owns the exposure range** and the camera only adds Brightness + flicker. Tune each map there.
- Filmic tone curve, bloom 0.2, no lens flare/grain/fringing, natural falloff vignette 0.22 (+ a little tunnel
  vision from fear), motion blur 0.6 at target 60 fps ≈ 1/100 s shutter, max 3 % of the screen.
- **Aim depth of field**: while aiming down the sights the camera focuses where the sights point (traced, focus
  pulls in log space) at f/8 - the target is sharp, the gun softens slightly. `bAimDepthOfField`, `AimFstop` on
  the component (select the pawn in PIE). Off in the bodycam look.
- **The Gaunt / glitches** at OFF: no picture break-up; the exposure wavers and dips (power-failure feel, up to
  -0.6 EV), strong glitches crackle quietly. `IsFrameHeld()` is never true at OFF.
- Settings also has **CROSSHAIR** (off by default: aim with the sights), **GRAPHICS QUALITY**
  (Low..Cinematic, saved by the engine in GameUserSettings.ini) and **RENDER SCALE** (AUTO = engine default
  for the display, about 75 % at 1440p; or 50-100 %, TSR upscales).

Switch the bodycam filter back on: Esc > Settings > BODYCAM EFFECTS > REDUCED or FULL.

## Torch (UBodycamTorchComponent)

A real ~1000 lm tactical LED light (SureFire X300U / Streamlight TLR-1 HL class: 1000 lm, 10-13 kcd):
- 12,000 cd peak (candelas, inverse square), 6000 K, 1.2 cm emitter (slightly soft shadows), 40 m range.
- Beam shape from **Assets/IES/IES_AH_TacticalTorch.ies** (LM-63-2002, type C, rotationally symmetric):
  9° hot spot, reflector rim, 565 cd spill to 13° fading out by 31°, and a very faint 32 cd straight off the LED that ends by 54° - ~760 lm out of the front. `BeamHalfAngle` (32°) is what counts as lit by it in the game.
  The script imports it to /Game/Generated/Lighting/IES_AH_TacticalTorch; without it the torch uses a plain
  cone scaled to about the same lumens.
- Shadowed by MegaLights (ray traced), lights volumetric fog (VolumetricScatteringIntensity 1 - the beam).
- Cone still ends at 32° (the AI's "torch is on me" test uses it). Battery logic unchanged.

## Lighting rig (Tools/setup_realistic_lighting_ue59.py)

| Actor | Settings |
|---|---|
| RENDER_SkyAtmosphere | default Earth atmosphere, lit by the moon |
| RENDER_Moon (Directional) | 0.8 lux (a bright full moon is ~0.3; a bit more so the forest reads), 7000 K (moonlight is ~4100 K physically but looks cool), 0.52° source angle (true disc - correct penumbra), atmosphere sun light, cloud shadows, VSM |
| RENDER_SkyLight | real-time capture, movable, lower hemisphere black, Lumen-traced |
| RENDER_StormClouds | Volumetric Cloud, low deck 1.2 km, 5 km thick (`ADD_CLOUDS = False` for pure interiors, saves ~1 ms) |
| RENDER_HeightFog | density 0.015, falloff 0.2, near-black in-scatter (night air doesn't glow), volumetric fog to 60 m, forward scattering 0.6 (beams) |
| RENDER_PostProcess | unbound, priority 10: the exposure above, the lens values above, Lumen final gather 1.5, scene detail 1.5, no skylight leaking, reflections traced to roughness 0.6, MegaLights forced on |

Existing sky/fog/moon actors are adopted (tagged RENDER_Adopted), never deleted or duplicated.

Level lights become physical (tag `RENDER_Class_<type>` remembers the type; rename/retag a light and re-run
to change it):

| Type (label/tag words) | Lumens | Colour | Source |
|---|---|---|---|
| fluorescent (fluor, tube, ceiling, strip, corridor, lab, AH_PoweredLight) | 3000 | 4300 K | 118 cm tube, 1.3 cm radius |
| led_panel (led_, panel) | 3600 | 5000 K | 30 cm |
| incandescent (bulb, hanging, pendant, desk) | 800 | 2700 K | 3 cm |
| sodium (sodium, street, yard, exterior, flood) | 6000 | 2000 K | 6 cm |
| emergency (emerg, alarm, warning, beacon, AH_EmergencyLight) | 250 | red | 4 cm |
| moonfill (moonlight) | 600 | 6500 K | 60 cm |

Otherwise the type is guessed from the old colour. All: inverse-square, shadows on, MegaLights on (default
ray-traced shadow method), attenuation radius per type (tight radii keep MegaLights cheap). Tubes lie along the
light's X axis. Rect lights get half the lumens (they only emit forwards).

## Performance knobs (stat gpu, stat unit)

- RENDER SCALE in the menu (or `r.ScreenPercentage 67`), GRAPHICS QUALITY High (drops hit lighting).
- `r.Lumen.HardwareRayTracing.HitLighting.Allowed 0` (biggest single saving), `r.Lumen.WorldCache.Allowed 0`
  (compare quality/cost of the 5.9 world cache).
- `r.MegaLights.NumSamplesPerPixel 2`, `r.MegaLights.DownsampleMode 2`; keep attenuation radii tight.
- `ADD_CLOUDS = False`; volumetric fog: `r.VolumetricFog.GridPixelSize 16`.
- Debug: `r.MegaLights.Visualize 1`, `r.MegaLights.Visualize.LightComplexity 1`, `show VisualizeHDR` (exposure
  histogram), the Lumen Scene view mode in the editor viewport.

## Known limits / to check in the screenshots

- The torch really does light your gun and gloves at 40 cm (several thousand lux): they glow like in real
  footage. The metering mask stops them darkening the world; if they still look too hot, the arms/gun owners can
  put those meshes on lighting channel 1 with a weak fill (not done here).
- Emissive materials on light fittings are still unitless; if tubes look grey or nuclear, set their emissive to
  match (a 3000 lm tube is ~10-20 kcd/m²).
- `FacilityInteractionPoint` status lights are C++ components (60-300 cd, i.e. far too bright for LEDs) - the
  script doesn't touch them.

## His own arms

- They're on lighting channel 1 with two lights of their own (`UBodycamTorchComponent`): a weak copy of the torch, and `TorchFirstPersonDark`
  over his left shoulder. Never light them from the eye: that's a flash photograph, and it was why they looked like plastic.
- `r.FirstPerson.SelfShadow` doesn't work on MegaLights lights, so the shoulder light has MegaLights off.
- Light functions don't work on MegaLights lights either (the ripples).
- Pictures through his eyes: `tour:<floor>.eye.<view>` in Saved/dev/run.py. The other tours use a film camera, which can't see his arms.
