#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BodycamLensComponent.generated.h"

class UCameraComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UTexture;
struct FPostProcessSettings;

/**
 * The player camera's own post-process. Two looks:
 *
 * REALISTIC (default; Settings > BODYCAM EFFECTS = OFF) - a clean, physically sensible camera / eye:
 *  - histogram auto exposure clamped to a narrow EV100 range made for dark interiors with practical lights:
 *    dark places stay dark (you need the torch), nothing is lifted to grey; centre-weighted metering so
 *    your own torch-lit hands and gun don't drive it; slow dark adaptation, quicker light adaptation
 *  - filmic tone curve (project default), subtle bloom, a natural lens falloff instead of a vignette,
 *    motion blur like a ~1/100 s shutter, no grain / fringing / distortion / glitches / REC overlay
 *  - a little depth of field while aiming down the sights (focus on what the sights point at)
 *  - the Gaunt's presence still shows, quietly: the exposure flickers and the audio crackles
 *  If the level has an unbound Post Process Volume that sets the exposure range (Tools/
 *  setup_realistic_lighting_ue59.py makes one), the level's exposure wins and only the Brightness
 *  setting / flicker is added on top, so each map can be tuned in the editor.
 *
 * BODYCAM (REDUCED / FULL) - the old body-worn camera footage look, unchanged:
 *  - fisheye-style barrel distortion (post-process material M_BodycamLens, made by
 *    Tools/build_bodycam_fx_ue58.py; skipped if it hasn't been built)
 *  - colour fringing towards the edges, sensor grain, vignette, flat slightly cold colour, blooming highlights
 *  - SetInterference / ReportInterference break the picture up: glitch bursts (lens warp, macroblocks, tearing,
 *    audio crackle) and dropped frames (the picture freezes, then jumps); rolling shutter on fast turns
 *
 * The gameplay API (SetInterference, ReportInterference, ForceGlitch, IsFrameHeld, GetSignalLoss, OnGunshot,
 * SetStress, SetCameraMotion) works in both looks; IsFrameHeld is only ever true in the bodycam look.
 */
UCLASS(ClassGroup = (Camera), meta = (BlueprintSpawnableComponent))
class MYPROJECT5_API UBodycamLensComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UBodycamLensComponent();

    /** Call once from the owner's BeginPlay with the camera to treat. */
    void InitLens(UCameraComponent* InCamera);

    /** 0 = clean, 1 = heavy interference. Smoothed internally. */
    UFUNCTION(BlueprintCallable, Category = "Bodycam")
    void SetInterference(float Amount01);

    /**
     * For things that cause interference every frame (e.g. each nearby anomaly): call it in Tick.
     * The strongest report this frame wins, so several sources don't fight; when they stop
     * reporting the picture clears up again on its own.
     */
    void ReportInterference(float Amount01);

    float GetInterference() const { return Interference; }

    /** How fast the camera is turning (degrees/s). Fast turns smear like a real low-shutter bodycam. */
    void SetCameraMotion(float AngularSpeedDegPerSec);

    /** A shot was fired: (bodycam look) the sensor whites out for a moment and flares, then recovers. */
    void OnGunshot();

    /** 0..1 fear from the pawn: the view narrows a little (tunnel vision); the bodycam look also drains/grains. */
    void SetStress(float Stress01) { Stress = FMath::Clamp(Stress01, 0.f, 1.f); }
    /** The blood round the edge of the picture closes in as he's hurt, and swells with his heart. */
    void SetHurt(float Hurt01)
    {
        if (Hurt01 > HurtTo + 0.02f) Splat = FMath::Fmod(Splat + FMath::FRandRange(1.1f, 2.7f), 40.f);      // fresh blood lands somewhere else
        HurtTo = FMath::Clamp(Hurt01, 0.f, 1.f);
    }

    /** A glitch burst right now (a hit, a grab, a scream). Strong ones can drop frames (bodycam look only). */
    void ForceGlitch(float Strength01, bool bAllowFrameDrop = true);
    /** The last things you see: sharp this far off (cm), with this much colour left in them (AHDying.h). */
    void SetLast(float FocusCm, float Colour01) { LastFocus = FocusCm; LastColour = Colour01; }

    /** The recorder is dropping frames: the picture is frozen (the HUD freezes its timestamp too). */
    bool IsFrameHeld() const { return HoldTimeLeft > 0.f; }

    /** 0..1 how badly the signal is breaking up right now (the HUD shows NO SIGNAL near 1). */
    float GetSignalLoss() const { return FMath::Clamp(FMath::Max(Glitch * 0.9f, Interference * 0.75f) + (IsFrameHeld() ? 0.3f : 0.f), 0.f, 1.f); }

    // ---- Settings (AAHPlayerController applies the saved ones)
    /** Off = realistic camera (default). On = the body-worn camera footage look. */
    void SetBodycamLook(bool bOn);
    /** True while the bodycam footage look is showing (the HUD draws REC / timestamp only then). */
    bool IsBodycamLook() const { return bEnableLens && bBodycamLook; }
    /** Strength of the bodycam look's glitches / rolling shutter / fringing boost: 0.45 reduced, 1 full. */
    void SetEffectsScale(float Scale01) { EffectsScale = FMath::Clamp(Scale01, 0.f, 1.f); }
    /** How much wider the lens is than the player's own setting (deg). */
    float GetExtraFOV() const { return WideFOV * FMath::Lerp(0.55f, 1.f, EffectsScale); }
    void SetMotionBlurEnabled(bool bOn) { bMotionBlurOn = bOn; }
    /** Exposure compensation in stops (EV), from the brightness setting. */
    void SetBrightness(float EV) { BrightnessEV = FMath::Clamp(EV, -3.f, 3.f); }

    /**
     * Where a point from ProjectWorldLocationToScreen actually shows up once the lens has
     * warped the picture. Use it for anything the HUD draws over the world (the crosshair).
     * Returns the point unchanged in the realistic look (no distortion).
     */
    FVector2D DistortScreenPoint(const FVector2D& ScreenPos, const FVector2D& ViewportSize) const;

    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
        FActorComponentTickFunction* ThisTickFunction) override;

    /** Master switch: off hands every setting back to the map's post-process volume / project defaults. */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens")
    bool bEnableLens = true;

    // ---- Realistic camera. Tweak live in PIE (select the pawn, BodycamLens component).

    /**
     * Set the exposure range / metering / adaptation on the camera. Skipped automatically when the level has
     * an unbound Post Process Volume that sets Min/Max Brightness (then that volume is the per-map tuning).
     */
    UPROPERTY(EditAnywhere, Category = "Camera|Exposure")
    bool bApplyRealisticExposure = true;

    /**
     * Darkest scene the eye/camera adapts to, EV100 (project uses ExtendDefaultLuminanceRange). Anything darker
     * renders darker than mid-grey: an unlit room is black, a moonlit yard (about EV -2.5) is dim but readable.
     */
    UPROPERTY(EditAnywhere, Category = "Camera|Exposure", meta = (ClampMin = "-10", ClampMax = "20"))
    float MinEV100 = -1.f;

    /** Brightest scene it adapts to, EV100. A fluorescent-lit room is about EV 6-8; a torch hot spot up close blooms. */
    UPROPERTY(EditAnywhere, Category = "Camera|Exposure", meta = (ClampMin = "-10", ClampMax = "20"))
    float MaxEV100 = 7.5f;

    /** Histogram window (percent). A high Low Percent meters on the lit part of the frame, so the dark stays dark. */
    UPROPERTY(EditAnywhere, Category = "Camera|Exposure", meta = (ClampMin = "0", ClampMax = "100"))
    float MeterLowPercent = 60.f;

    UPROPERTY(EditAnywhere, Category = "Camera|Exposure", meta = (ClampMin = "0", ClampMax = "100"))
    float MeterHighPercent = 95.f;

    /** Dark -> bright adaptation (stops/s). Eyes recover from glare fairly quickly. */
    UPROPERTY(EditAnywhere, Category = "Camera|Exposure", meta = (ClampMin = "0.02", ClampMax = "20"))
    float AdaptSpeedUp = 2.f;

    /** Bright -> dark adaptation (stops/s). Slow: step out of a lit room and the corridor is black for a moment. */
    UPROPERTY(EditAnywhere, Category = "Camera|Exposure", meta = (ClampMin = "0.02", ClampMax = "20"))
    float AdaptSpeedDown = 0.6f;

    /** Local exposure: <1 compresses blown practical lights (tubes, the torch hot spot). */
    UPROPERTY(EditAnywhere, Category = "Camera|Exposure", meta = (ClampMin = "0", ClampMax = "2"))
    float LocalHighlightContrast = 0.7f;

    /** Local exposure in shadows: 1 = leave shadows as dark as they are (no lifting). */
    UPROPERTY(EditAnywhere, Category = "Camera|Exposure", meta = (ClampMin = "0", ClampMax = "2"))
    float LocalShadowContrast = 1.f;

    /** Centre-weighted metering mask (made by Tools/setup_realistic_lighting_ue59.py). Missing = average metering. */
    UPROPERTY(EditAnywhere, Category = "Camera|Exposure")
    TSoftObjectPtr<UTexture> MeterMask;

    UPROPERTY(EditAnywhere, Category = "Camera|Lens", meta = (ClampMin = "0", ClampMax = "8"))
    float NaturalBloom = 0.8f;

    /** Natural lens falloff (cos^4) - not a stylised vignette. */
    UPROPERTY(EditAnywhere, Category = "Camera|Lens", meta = (ClampMin = "0", ClampMax = "1"))
    float NaturalVignette = 0.22f;

    /** Fear adds a little tunnel vision on top. */
    UPROPERTY(EditAnywhere, Category = "Camera|Lens", meta = (ClampMin = "0", ClampMax = "1"))
    float StressVignette = 0.25f;

    /** Grain in the dark parts, as a sensor has when there isn't enough light. Next to none where it's bright. */
    UPROPERTY(EditAnywhere, Category = "Camera|Lens", meta = (ClampMin = "0", ClampMax = "1"))
    float NaturalGrain = 0.24f;

    /** Colour coming apart towards the corners. */
    UPROPERTY(EditAnywhere, Category = "Camera|Lens", meta = (ClampMin = "0", ClampMax = "2"))
    float NaturalFringe = 0.16f;

    /** Halation: the wide part of the glow round a bright light goes warm, where it's come back off the back of the film. 0 = the same colour as the light. */
    UPROPERTY(EditAnywhere, Category = "Camera|Lens", meta = (ClampMin = "0", ClampMax = "2"))
    float Halation = 0.8f;

    /** Reflections between the pieces of glass when a light's looking straight down it. */
    UPROPERTY(EditAnywhere, Category = "Camera|Lens", meta = (ClampMin = "0", ClampMax = "4"))
    float NaturalFlare = 0.14f;

    /** Dust and finger marks on the glass: only where something bright lights them up. */
    UPROPERTY(EditAnywhere, Category = "Camera|Lens")
    TSoftObjectPtr<UTexture> LensDirt;

    UPROPERTY(EditAnywhere, Category = "Camera|Lens", meta = (ClampMin = "0", ClampMax = "20"))
    float LensDirtAmount = 1.6f;

    /** Motion blur amount: 0.5 = 180 degree shutter. With MotionBlurTargetFPS 60, 0.6 is about 1/100 s. */
    UPROPERTY(EditAnywhere, Category = "Camera|Lens", meta = (ClampMin = "0", ClampMax = "1"))
    float NaturalMotionBlur = 0.6f;

    /** Makes motion blur independent of the real frame rate (0 = depend on it). */
    UPROPERTY(EditAnywhere, Category = "Camera|Lens", meta = (ClampMin = "0", ClampMax = "120"))
    int32 MotionBlurTargetFPS = 60;

    /** Cap on motion blur length, percent of screen width. */
    UPROPERTY(EditAnywhere, Category = "Camera|Lens", meta = (ClampMin = "0", ClampMax = "100"))
    float MotionBlurMaxPercent = 3.f;

    /** Slight depth of field while aiming down the sights, focused where the sights point. */
    UPROPERTY(EditAnywhere, Category = "Camera|Depth of Field")
    bool bAimDepthOfField = true;

    /** Aperture at full ADS. Higher = less blur (f/8 softens the gun a little, keeps the target sharp). */
    UPROPERTY(EditAnywhere, Category = "Camera|Depth of Field", meta = (ClampMin = "1", ClampMax = "32"))
    float AimFstop = 8.f;

    /** How fast the focus pulls to a new distance (per second). */
    UPROPERTY(EditAnywhere, Category = "Camera|Depth of Field", meta = (ClampMin = "0.5"))
    float FocusSpeed = 8.f;

    /** Exposure flicker (stops) at full interference in the realistic look - the Gaunt's presence. */
    UPROPERTY(EditAnywhere, Category = "Camera|Interference", meta = (ClampMin = "0", ClampMax = "3"))
    float InterferenceFlickerEV = 0.6f;

    // ---- Bodycam look. Tweak live in PIE (select the pawn, BodycamLens component).

    /** Fisheye bulge. 0 = flat, 0.15-0.25 = typical bodycam, 0.4+ = peephole. */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "0", ClampMax = "0.6"))
    float BarrelDistortion = 0.34f;

    /** The glass is this much wider than the FIELD OF VIEW setting (deg). The bulge puts the middle back about where it was. */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "0", ClampMax = "40"))
    float WideFOV = 15.f;

    /** What cheap glass does towards the edge: how far red and blue come apart, how soft it goes, how much of the corners the barrel hides. */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "0", ClampMax = "0.1"))
    float EdgeFringe = 0.020f;
    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "0", ClampMax = "0.05"))
    float EdgeSoft = 0.0075f;
    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "0", ClampMax = "1"))
    float Corners = 1.f;
    /** How early the sensor gives up and goes white. */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "0", ClampMax = "1"))
    float BlowOut = 0.55f;
    /** The camera's own over-keen sharpening. */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "0", ClampMax = "5"))
    float Sharpening = 0.7f;

    /** Colour fringing (UE "Chromatic Aberration" intensity). */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "0", ClampMax = "5"))
    float ChromaticAberration = 0.15f;

    /** How far from the centre fringing starts (0 = everywhere, 1 = only the corners). */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "0", ClampMax = "1"))
    float ChromaticAberrationStart = 0.55f;

    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "0", ClampMax = "1"))
    float FilmGrain = 0.22f;

    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "0", ClampMax = "1"))
    float Vignette = 0.38f;

    /** 1 = normal colour. Bodycams are a bit washed out. */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "0", ClampMax = "2"))
    float Saturation = 0.62f;

    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "0", ClampMax = "2"))
    float Contrast = 1.17f;

    /** Slight cold/green cast of a cheap sensor. White = none. */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens")
    FLinearColor Tint = FLinearColor(0.88f, 0.97f, 1.07f);

    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "0", ClampMax = "8"))
    float Bloom = 0.9f;

    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "0", ClampMax = "1"))
    float MotionBlur = 0.35f;

    /** Extra motion blur at a fast whip-turn (FastTurnSpeed degrees/s or more). */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "0", ClampMax = "1"))
    float TurnMotionBlur = 0.45f;

    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "30"))
    float FastTurnSpeed = 360.f;

    /** How bright the picture flashes on a gunshot (extra colour gain at the peak). */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "0", ClampMax = "4"))
    float GunshotFlash = 0.8f;

    /** Exposure adaptation speed, dark -> bright. Lower = longer white-out. (UE default 3) */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "0.02", ClampMax = "20"))
    float ExposureSpeedUp = 0.6f;

    /** Everything's this many stops darker than the maps were lit for. */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "-3", ClampMax = "1"))
    float NightEV = -0.50f;

    /** Exposure adaptation speed, bright -> dark. Lower = eyes take longer in the dark. (UE default 1) */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens", meta = (ClampMin = "0.02", ClampMax = "20"))
    float ExposureSpeedDown = 0.8f;

    /** Post-process material doing the barrel distortion. Scalar parameter "Distortion". */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Lens")
    TSoftObjectPtr<UMaterialInterface> LensMaterial;

    // ---- Interference

    /** How fast the picture follows SetInterference (per second). */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Interference", meta = (ClampMin = "0.1"))
    float InterferenceResponse = 4.f;

    /** Glitch bursts per second at full interference. */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Interference", meta = (ClampMin = "0"))
    float GlitchRate = 3.f;

    /** Chance a glitch burst also drops frames (scaled by how strong it is). */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Interference", meta = (ClampMin = "0", ClampMax = "1"))
    float FrameDropChance = 0.35f;

    /** How long a dropped-frame freeze lasts (seconds, random in this range). */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Interference")
    FVector2D FrameDropDuration = FVector2D(0.08f, 0.26f);

    /** Shear across the picture at a FastTurnSpeed pan (fraction of the screen width). 0 = off. */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Rolling Shutter", meta = (ClampMin = "0", ClampMax = "0.3"))
    float RollingShutter = 0.07f;

    /** Vertical squash/stretch at a FastTurnSpeed tilt. */
    UPROPERTY(EditAnywhere, Category = "Bodycam|Rolling Shutter", meta = (ClampMin = "0", ClampMax = "0.3"))
    float RollingShutterSquash = 0.05f;

private:
    void ApplySettings();
    void ApplyExposure(FPostProcessSettings& S, bool bBodycam);
    void ApplyRealisticLens(FPostProcessSettings& S);
    /** Grain by brightness, flares, halation and what's on the glass: ours, or handed back. */
    void Glass(FPostProcessSettings& S, bool bOurs);
    void ApplyBodycamLens(FPostProcessSettings& S);
    void ApplyAimDepthOfField(FPostProcessSettings& S, float DeltaTime);
    void SetLensMaterialWeight(float Weight);
    void FindLevelExposure();
    void StartGlitch(float Strength, bool bAllowFrameDrop);
    void UpdateRollingShutter(float DeltaTime);
    void UpdateFrameHold(float DeltaTime);
    float GetAimAlphaFromOwner() const;
    float TraceFocusDistance() const;

    UPROPERTY(Transient)
    TObjectPtr<UCameraComponent> Camera;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> LensMID;

    UPROPERTY(Transient)
    TObjectPtr<UTexture> LoadedMeterMask;

    UPROPERTY(Transient)
    TObjectPtr<UTexture> LoadedDirt;

    float Interference = 0.f;
    float InterferenceTarget = 0.f;
    float ReportedThisFrame = 0.f;   // max of ReportInterference calls since the last tick
    float Glitch = 0.f;          // 1 at the start of a burst, decays fast
    float GlitchPhase = 0.f;
    float CurrentDistortion = 0.f;   // what the material is using this frame
    float TurnBlur = 0.f;            // 0..1, smoothed
    float Flash = 0.f;               // 1 at a gunshot, decays in ~0.15 s
    float HurtTo = 0.f, HurtNow = 0.f, HeartTurn = 0.f, Splat = 0.f, Creep = -1.f;
    float Stress = 0.f;              // fear, set by the pawn
    float FlickerTime = 0.f;
    float LastFocus = 0.f, LastColour = 1.f;

    // rolling shutter (signed, smoothed turn rates in deg/s)
    FRotator LastCameraRot = FRotator::ZeroRotator;
    bool bHaveLastRot = false;
    float YawRate = 0.f;
    float PitchRate = 0.f;

    // glitch details
    float Blocks = 0.f;
    float Tear = 0.f;
    float TearY = 0.5f;
    float Seed = 0.f;

    // dropped frames: the camera is held where it was
    float HoldTimeLeft = 0.f;
    FTransform HeldTransform;

    // aim depth of field
    float FocusDistance = 1000.f;
    float DofAlpha = 0.f;
    float FocusTraceTimer = 0.f;
    float TracedFocus = 1000.f;

    // the level's unbound post-process volume owns the exposure range (found in InitLens)
    bool bLevelOwnsExposure = false;
    float LevelExposureBias = 0.f;

    // settings
    bool bBodycamLook = false;
    float EffectsScale = 0.f;
    bool bMotionBlurOn = true;
    float BrightnessEV = 0.f;
};
