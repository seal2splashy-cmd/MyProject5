#include "BodycamLensComponent.h"
#include "Camera/CameraComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/PackageName.h"
#include "RealismUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "MyFPSPawn.h"
#include "AGun.h"

namespace
{
    // Loads a soft reference only if its package is really there (no load warnings for missing assets).
    template <typename T>
    T* LensLoadIfPresent(const TSoftObjectPtr<T>& Ref)
    {
        if (Ref.IsNull())
        {
            return nullptr;
        }
        if (T* Already = Ref.Get())
        {
            return Already;
        }
        const FString Package = Ref.ToSoftObjectPath().GetLongPackageName();
        if (Package.IsEmpty() || !FPackageName::DoesPackageExist(Package))
        {
            return nullptr;
        }
        return Ref.LoadSynchronous();
    }
}

UBodycamLensComponent::UBodycamLensComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    // Read the final camera state for the frame.
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;

    LensMaterial = TSoftObjectPtr<UMaterialInterface>(
        FSoftObjectPath(TEXT("/Game/Generated/PostProcess/M_BodycamLens.M_BodycamLens")));
    LensDirt = TSoftObjectPtr<UTexture>(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Surfaces/Textures/T_AH_LensDirt.T_AH_LensDirt")));
    MeterMask = TSoftObjectPtr<UTexture>(
        FSoftObjectPath(TEXT("/Game/Generated/Rendering/T_AH_MeterMask_CenterWeighted.T_AH_MeterMask_CenterWeighted")));
}

void UBodycamLensComponent::InitLens(UCameraComponent* InCamera)
{
    Camera = InCamera;
    if (!Camera)
    {
        return;
    }

    Camera->PostProcessBlendWeight = 1.f;

    if (UMaterialInterface* Mat = LensLoadIfPresent(LensMaterial))
    {
        LensMID = UMaterialInstanceDynamic::Create(Mat, this);
        if (LensMID)
        {
            // Weight 0 = no effect; SetLensMaterialWeight turns it on only for the bodycam look.
            Camera->PostProcessSettings.WeightedBlendables.Array.Add(FWeightedBlendable(0.f, LensMID));
        }
    }
    else
    {
        UE_LOG(LogTemp, Log, TEXT("BodycamLens: %s not built, the bodycam look has no barrel distortion (Tools/build_bodycam_fx_ue58.py)"),
            *LensMaterial.ToString());
    }

    LoadedMeterMask = LensLoadIfPresent(MeterMask);
    LoadedDirt = LensLoadIfPresent(LensDirt);
    FindLevelExposure();
    ApplySettings();
}

void UBodycamLensComponent::FindLevelExposure()
{
    bLevelOwnsExposure = false;
    LevelExposureBias = 0.f;
    UWorld* W = GetWorld();
    if (!W)
    {
        return;
    }
    // The strongest unbound volume that sets an exposure range is the map's own tuning.
    float BestPriority = -FLT_MAX;
    for (TActorIterator<APostProcessVolume> It(W); It; ++It)
    {
        const APostProcessVolume* Volume = *It;
        if (!Volume || !Volume->bEnabled || !Volume->bUnbound || Volume->BlendWeight <= 0.f)
        {
            continue;
        }
        const FPostProcessSettings& VS = Volume->Settings;
        if (!VS.bOverride_AutoExposureMinBrightness && !VS.bOverride_AutoExposureMaxBrightness)
        {
            continue;
        }
        if (Volume->Priority >= BestPriority)
        {
            BestPriority = Volume->Priority;
            bLevelOwnsExposure = true;
            LevelExposureBias = VS.bOverride_AutoExposureBias ? VS.AutoExposureBias : 0.f;
        }
    }
    if (bLevelOwnsExposure)
    {
        UE_LOG(LogTemp, Log, TEXT("BodycamLens: the level's post-process volume sets the exposure range; the camera adds only brightness/flicker"));
    }
}

void UBodycamLensComponent::SetBodycamLook(bool bOn)
{
    if (bBodycamLook == bOn)
    {
        return;
    }
    bBodycamLook = bOn;
    if (!bOn)
    {
        // nothing of the footage look may linger
        HoldTimeLeft = 0.f;
        Blocks = 0.f;
        Tear = 0.f;
        Flash = 0.f;
        TurnBlur = 0.f;
    }
}

void UBodycamLensComponent::SetInterference(float Amount01)
{
    InterferenceTarget = FMath::Clamp(Amount01, 0.f, 1.f);
}

void UBodycamLensComponent::ReportInterference(float Amount01)
{
    ReportedThisFrame = FMath::Max(ReportedThisFrame, FMath::Clamp(Amount01, 0.f, 1.f));
}

void UBodycamLensComponent::SetCameraMotion(float AngularSpeedDegPerSec)
{
    const float Target = FMath::Clamp(AngularSpeedDegPerSec / FMath::Max(FastTurnSpeed, 1.f), 0.f, 1.f);
    const UWorld* W = GetWorld();
    const float Dt = W ? W->GetDeltaSeconds() : 0.016f;
    TurnBlur = FMath::FInterpTo(TurnBlur, Target, Dt, Target > TurnBlur ? 14.f : 5.f);
}

void UBodycamLensComponent::OnGunshot()
{
    if (!IsBodycamLook())
    {
        return;     // realistic look: the gun's muzzle-flash light does this physically
    }
    Flash = 1.f;
    Glitch = FMath::Max(Glitch, 0.25f);   // a little sensor tearing from the shock
    GlitchPhase = FMath::FRandRange(0.f, 2.f * UE_PI);
}

void UBodycamLensComponent::ForceGlitch(float Strength01, bool bAllowFrameDrop)
{
    StartGlitch(FMath::Clamp(Strength01, 0.f, 1.f), bAllowFrameDrop);
}

void UBodycamLensComponent::StartGlitch(float Strength, bool bAllowFrameDrop)
{
    if (Strength <= 0.f)
    {
        return;
    }

    if (!IsBodycamLook())
    {
        // Realistic look: no picture break-up, just a dip in the light (ApplyExposure) and, for strong
        // ones, a quiet crackle - something is wrong with the air, not with a camera.
        Glitch = FMath::Max(Glitch, Strength * 0.6f);
        GlitchPhase = FMath::FRandRange(0.f, 2.f * UE_PI);
        if (Strength > 0.5f)
        {
            if (USoundBase* Crackle = AHRealism::RandomVariant(TEXT("SW_Bodycam_Crackle"), 3))
            {
                UGameplayStatics::PlaySound2D(this, Crackle, 0.12f + 0.25f * Strength, FMath::FRandRange(0.85f, 1.0f));
            }
        }
        return;
    }

    if (EffectsScale <= 0.01f)
    {
        return;
    }
    Glitch = FMath::Max(Glitch, Strength);
    GlitchPhase = FMath::FRandRange(0.f, 2.f * UE_PI);
    Seed = FMath::FRandRange(0.f, 1000.f);
    Blocks = FMath::Max(Blocks, Strength * FMath::FRandRange(0.04f, 0.22f));
    if (FMath::FRand() < 0.6f)
    {
        Tear = FMath::FRandRange(-0.05f, 0.05f) * Strength;
        TearY = FMath::FRand();
    }

    // the recorder chokes: drop a few frames
    if (bAllowFrameDrop && Camera && HoldTimeLeft <= 0.f && FMath::FRand() < FrameDropChance * Strength * EffectsScale)
    {
        HoldTimeLeft = FMath::FRandRange(FrameDropDuration.X, FrameDropDuration.Y);
        HeldTransform = Camera->GetComponentTransform();
        if (USoundBase* Drop = AHRealism::GeneratedSound(TEXT("SW_Bodycam_Dropout_01")))
        {
            UGameplayStatics::PlaySound2D(this, Drop, 0.6f * Strength);
        }
    }
    // the audio track crackles with it
    if (Strength > 0.35f)
    {
        if (USoundBase* Crackle = AHRealism::RandomVariant(TEXT("SW_Bodycam_Crackle"), 3))
        {
            UGameplayStatics::PlaySound2D(this, Crackle, 0.25f + 0.5f * Strength, FMath::FRandRange(0.9f, 1.1f));
        }
    }
}

void UBodycamLensComponent::UpdateRollingShutter(float DeltaTime)
{
    // Signed turn rates from the camera itself (the pawn has already placed it this frame)
    const FRotator Rot = Camera->GetComponentRotation();
    if (bHaveLastRot && DeltaTime > 0.f)
    {
        const float Yaw = static_cast<float>(FRotator::NormalizeAxis(Rot.Yaw - LastCameraRot.Yaw)) / DeltaTime;
        const float Pitch = static_cast<float>(FRotator::NormalizeAxis(Rot.Pitch - LastCameraRot.Pitch)) / DeltaTime;
        YawRate = FMath::FInterpTo(YawRate, Yaw, DeltaTime, 18.f);
        PitchRate = FMath::FInterpTo(PitchRate, Pitch, DeltaTime, 18.f);
    }
    LastCameraRot = Rot;
    bHaveLastRot = true;
}

void UBodycamLensComponent::UpdateFrameHold(float DeltaTime)
{
    if (HoldTimeLeft <= 0.f)
    {
        return;
    }
    HoldTimeLeft -= DeltaTime;
    // Keep showing the old frame: the camera stays where it was (the pawn puts it back next tick)
    Camera->SetWorldTransform(HeldTransform);
}

void UBodycamLensComponent::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (!Camera)
    {
        return;
    }

    // Sources report in their own Tick, which runs before ours (we tick in PostUpdateWork).
    const float Target = FMath::Max(InterferenceTarget, ReportedThisFrame);
    ReportedThisFrame = 0.f;
    Interference = FMath::FInterpTo(Interference, Target, DeltaTime, InterferenceResponse);

    HurtNow = FMath::FInterpTo(HurtNow, HurtTo, DeltaTime, HurtTo > HurtNow ? 6.f : 0.9f);
    HeartTurn = FMath::Fmod(HeartTurn + DeltaTime * 1.1f * (1.f + 0.6f * Stress + 0.35f * HurtNow), 1000.f);
    UpdateRollingShutter(DeltaTime);

    const bool bBodycam = IsBodycamLook();
    // Random glitch bursts, more often the stronger the interference.
    const float Rate = bBodycam ? GlitchRate * EffectsScale : GlitchRate * 0.5f;
    if (Interference > 0.01f && FMath::FRand() < Interference * Rate * DeltaTime)
    {
        StartGlitch(FMath::FRandRange(0.6f, 1.f) * FMath::Max(Interference, 0.4f), Interference > 0.35f);
    }
    Glitch = FMath::FInterpTo(Glitch, 0.f, DeltaTime, 9.f);
    Blocks = FMath::FInterpTo(Blocks, 0.f, DeltaTime, 12.f);
    Tear = FMath::FInterpTo(Tear, 0.f, DeltaTime, 10.f);
    UpdateFrameHold(DeltaTime);
    GlitchPhase += DeltaTime * 45.f;
    FlickerTime += DeltaTime;
    Flash = FMath::FInterpTo(Flash, 0.f, DeltaTime, 18.f);

    ApplySettings();
    if (bEnableLens)
    {
        ApplyAimDepthOfField(Camera->PostProcessSettings, DeltaTime);
    }
    if (LastFocus > 0.f)
    {
        FPostProcessSettings& S = Camera->PostProcessSettings;
        S.bOverride_DepthOfFieldEnabled = true;
        S.DepthOfFieldEnabled = true;
        S.bOverride_DepthOfFieldFocalDistance = true;
        S.DepthOfFieldFocalDistance = LastFocus;
        S.bOverride_DepthOfFieldFstop = true;
        S.DepthOfFieldFstop = 1.2f;
        S.bOverride_DepthOfFieldSensorWidth = true;
        S.DepthOfFieldSensorWidth = 62.f;
        if (!S.bOverride_ColorSaturation) S.ColorSaturation = FVector4(1., 1., 1., 1.);
        S.bOverride_ColorSaturation = true;
        S.ColorSaturation.W = LastColour;
    }
}

// ------------------------------------------------------------------ post-process

void UBodycamLensComponent::SetLensMaterialWeight(float Weight)
{
    if (!LensMID || !Camera)
    {
        return;
    }
    for (FWeightedBlendable& B : Camera->PostProcessSettings.WeightedBlendables.Array)
    {
        if (B.Object == LensMID)
        {
            B.Weight = Weight;
        }
    }
}

void UBodycamLensComponent::ApplySettings()
{
    FPostProcessSettings& S = Camera->PostProcessSettings;

    if (!bEnableLens)
    {
        // Hand every setting back to the map's post-process volume / project defaults.
        S.bOverride_SceneFringeIntensity = false;
        S.bOverride_ChromaticAberrationStartOffset = false;
        S.bOverride_FilmGrainIntensity = false;
        S.bOverride_VignetteIntensity = false;
        S.bOverride_ColorSaturation = false;
        S.bOverride_ColorContrast = false;
        S.bOverride_SceneColorTint = false;
        S.bOverride_BloomIntensity = false;
        S.bOverride_MotionBlurAmount = false;
        S.bOverride_MotionBlurTargetFPS = false;
        S.bOverride_MotionBlurMax = false;
        S.bOverride_AutoExposureSpeedUp = false;
        S.bOverride_AutoExposureSpeedDown = false;
        S.bOverride_ColorGain = false;
        S.bOverride_Sharpen = false;
        S.bOverride_AutoExposureBias = false;
        S.bOverride_AutoExposureMethod = false;
        S.bOverride_AutoExposureMinBrightness = false;
        S.bOverride_AutoExposureMaxBrightness = false;
        S.bOverride_AutoExposureLowPercent = false;
        S.bOverride_AutoExposureHighPercent = false;
        S.bOverride_AutoExposureMeterMask = false;
        S.bOverride_LocalExposureHighlightContrastScale = false;
        S.bOverride_LocalExposureShadowContrastScale = false;
        S.bOverride_LensFlareIntensity = false;
        Glass(S, false);
        S.bOverride_DepthOfFieldEnabled = false;
        S.bOverride_DepthOfFieldFstop = false;
        S.bOverride_DepthOfFieldFocalDistance = false;
        CurrentDistortion = 0.f;
        SetLensMaterialWeight(0.f);
        return;
    }

    const bool bBodycam = IsBodycamLook();
    ApplyExposure(S, bBodycam);
    if (bBodycam)
    {
        ApplyBodycamLens(S);
    }
    else
    {
        ApplyRealisticLens(S);
    }
}

void UBodycamLensComponent::ApplyExposure(FPostProcessSettings& S, bool bBodycam)
{
    // Range / metering / adaptation: ours unless the level's volume owns them.
    const bool bOurs = bApplyRealisticExposure && !bLevelOwnsExposure;
    S.bOverride_AutoExposureMethod = bOurs;
    S.bOverride_AutoExposureMinBrightness = bOurs;
    S.bOverride_AutoExposureMaxBrightness = bOurs;
    S.bOverride_AutoExposureLowPercent = bOurs;
    S.bOverride_AutoExposureHighPercent = bOurs;
    S.bOverride_LocalExposureHighlightContrastScale = bOurs;
    S.bOverride_LocalExposureShadowContrastScale = bOurs;
    if (bOurs)
    {
        S.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
        S.AutoExposureMinBrightness = FMath::Min(MinEV100, MaxEV100);
        S.AutoExposureMaxBrightness = FMath::Max(MinEV100, MaxEV100);
        S.AutoExposureLowPercent = FMath::Min(MeterLowPercent, MeterHighPercent);
        S.AutoExposureHighPercent = FMath::Max(MeterLowPercent, MeterHighPercent);
        S.LocalExposureHighlightContrastScale = LocalHighlightContrast;
        S.LocalExposureShadowContrastScale = LocalShadowContrast;
        if (LoadedMeterMask)
        {
            S.bOverride_AutoExposureMeterMask = true;
            S.AutoExposureMeterMask = LoadedMeterMask;
        }
    }
    else
    {
        S.bOverride_AutoExposureMeterMask = false;
    }

    // Adaptation speed: the bodycam's slow sensor, or the eye. Always ours (it's part of the look).
    S.bOverride_AutoExposureSpeedUp = bBodycam || bOurs;
    S.bOverride_AutoExposureSpeedDown = bBodycam || bOurs;
    S.AutoExposureSpeedUp = bBodycam ? ExposureSpeedUp : AdaptSpeedUp;
    S.AutoExposureSpeedDown = bBodycam ? ExposureSpeedDown : AdaptSpeedDown;

    // Compensation: the map's bias + the Brightness setting (+ the Gaunt's flicker in the realistic look).
    float Bias = LevelExposureBias + BrightnessEV + NightEV;
    if (!bBodycam)
    {
        // Slow wavering plus sharp dips with each "glitch", like failing power - never a brightening.
        const float Waver = 0.5f + 0.5f * FMath::PerlinNoise1D(FlickerTime * 11.f);
        Bias -= InterferenceFlickerEV * (Interference * Waver + 0.8f * Glitch * FMath::Abs(FMath::Sin(GlitchPhase)));
    }
    S.bOverride_AutoExposureBias = true;
    S.AutoExposureBias = Bias;
}

void UBodycamLensComponent::Glass(FPostProcessSettings& S, bool bOurs)
{
    S.bOverride_FilmGrainIntensityShadows = S.bOverride_FilmGrainIntensityMidtones = S.bOverride_FilmGrainIntensityHighlights = bOurs;
    S.bOverride_LensFlareThreshold = S.bOverride_LensFlareBokehSize = bOurs;
    S.bOverride_Bloom3Tint = S.bOverride_Bloom4Tint = S.bOverride_Bloom5Tint = bOurs;
    S.bOverride_BloomDirtMask = S.bOverride_BloomDirtMaskIntensity = bOurs && LoadedDirt;
    if (!bOurs)
    {
        return;
    }
    S.FilmGrainIntensityShadows = 1.f;
    S.FilmGrainIntensityMidtones = 0.55f;
    S.FilmGrainIntensityHighlights = 0.12f;
    S.LensFlareThreshold = 14.f;
    S.LensFlareBokehSize = 2.2f;
    // the engine's own six rings of glow, with the middle ones gone warm
    const FLinearColor Warm = FMath::Lerp(FLinearColor::White, FLinearColor(1.55f, 0.82f, 0.55f), Halation);
    S.Bloom3Tint = FLinearColor(0.1176f, 0.1176f, 0.1176f) * Warm;
    S.Bloom4Tint = FLinearColor(0.066f, 0.066f, 0.066f) * Warm * Warm;
    S.Bloom5Tint = FLinearColor(0.066f, 0.066f, 0.066f) * Warm;
    if (LoadedDirt)
    {
        S.BloomDirtMask = LoadedDirt;
        S.BloomDirtMaskIntensity = LensDirtAmount;
    }
}

void UBodycamLensComponent::ApplyRealisticLens(FPostProcessSettings& S)
{
    // Only what a real lens/eye does; colour grading is left to the level's post-process volume.
    S.bOverride_SceneFringeIntensity = true;
    S.SceneFringeIntensity = NaturalFringe * (1.f + Stress);
    S.bOverride_ChromaticAberrationStartOffset = true;
    S.ChromaticAberrationStartOffset = 0.45f;
    S.bOverride_FilmGrainIntensity = true;
    S.FilmGrainIntensity = FMath::Clamp(NaturalGrain * (1.f + 0.5f * Stress), 0.f, 1.f);
    Glass(S, true);
    S.bOverride_VignetteIntensity = true;
    S.VignetteIntensity = FMath::Clamp(NaturalVignette + StressVignette * Stress, 0.f, 1.f);
    S.bOverride_LensFlareIntensity = true;
    S.LensFlareIntensity = NaturalFlare;
    S.bOverride_BloomIntensity = true;
    S.BloomIntensity = NaturalBloom;

    S.bOverride_ColorSaturation = false;
    S.bOverride_ColorContrast = false;
    S.bOverride_SceneColorTint = false;
    S.bOverride_ColorGain = false;
    S.bOverride_Sharpen = false;

    S.bOverride_MotionBlurAmount = true;
    S.MotionBlurAmount = bMotionBlurOn ? NaturalMotionBlur : 0.f;
    S.bOverride_MotionBlurTargetFPS = true;
    S.MotionBlurTargetFPS = MotionBlurTargetFPS;
    S.bOverride_MotionBlurMax = true;
    S.MotionBlurMax = MotionBlurMaxPercent;

    CurrentDistortion = 0.f;
    SetLensMaterialWeight(0.f);
}

void UBodycamLensComponent::ApplyBodycamLens(FPostProcessSettings& S)
{
    const float I = Interference * EffectsScale;
    const float G = Glitch * EffectsScale;

    S.bOverride_SceneFringeIntensity = true;
    S.bOverride_ChromaticAberrationStartOffset = true;
    S.bOverride_FilmGrainIntensity = true;
    S.bOverride_VignetteIntensity = true;
    S.bOverride_ColorSaturation = true;
    S.bOverride_ColorContrast = true;
    S.bOverride_SceneColorTint = true;
    S.bOverride_BloomIntensity = true;
    S.bOverride_MotionBlurAmount = true;
    S.bOverride_MotionBlurTargetFPS = false;
    S.bOverride_MotionBlurMax = false;
    S.bOverride_ColorGain = true;
    S.bOverride_Sharpen = true;
    S.Sharpen = Sharpening;
    S.bOverride_LensFlareIntensity = false;
    Glass(S, false);

    S.SceneFringeIntensity = ChromaticAberration * (1.f + 2.f * I) + 4.f * G;
    S.ChromaticAberrationStartOffset = FMath::Lerp(ChromaticAberrationStart, 0.f, FMath::Max(I, G));
    S.FilmGrainIntensity = FMath::Clamp(FilmGrain + 0.45f * I + 0.5f * G + 0.12f * Stress, 0.f, 1.f);
    S.VignetteIntensity = Vignette + 0.25f * I + 0.4f * Stress;   // fear narrows the view

    const float Sat = Saturation * (1.f - 0.55f * I) * (1.f - 0.4f * G) * (1.f - 0.25f * Stress);
    S.ColorSaturation = FVector4(Sat, Sat, Sat, 1.f);
    S.ColorContrast = FVector4(Contrast, Contrast, Contrast, 1.f);
    S.SceneColorTint = Tint;
    S.BloomIntensity = Bloom * (1.f + 2.f * Flash);
    S.MotionBlurAmount = bMotionBlurOn ? FMath::Clamp(MotionBlur + TurnMotionBlur * TurnBlur, 0.f, 1.f) : 0.f;
    // gunshot: the cheap sensor whites out for a couple of frames
    const float Gain = 1.f + GunshotFlash * Flash;
    S.ColorGain = FVector4(Gain, Gain * 0.97f, Gain * 0.9f, 1.f);

    if (LensMID)
    {
        SetLensMaterialWeight(1.f);
        // During a glitch the lens "breathes": distortion wobbles quickly about its normal value.
        CurrentDistortion = FMath::Max(BarrelDistortion + 0.12f * G * FMath::Sin(GlitchPhase) + 0.04f * I, 0.f);
        LensMID->SetScalarParameterValue(TEXT("Distortion"), CurrentDistortion);
        const float Glassy = FMath::Lerp(0.6f, 1.f, EffectsScale);
        LensMID->SetScalarParameterValue(TEXT("Fringe"), EdgeFringe * Glassy * (1.f + 1.5f * G + I));
        LensMID->SetScalarParameterValue(TEXT("Soft"), EdgeSoft * Glassy);
        LensMID->SetScalarParameterValue(TEXT("Corners"), Corners);
        LensMID->SetScalarParameterValue(TEXT("BlowOut"), BlowOut);

        // Rolling shutter: pan right -> the bottom rows were read later, further right
        const float Fast = FMath::Max(FastTurnSpeed, 1.f);
        LensMID->SetScalarParameterValue(TEXT("Skew"),
            FMath::Clamp(YawRate / Fast, -1.5f, 1.5f) * RollingShutter * EffectsScale);
        LensMID->SetScalarParameterValue(TEXT("Squash"),
            FMath::Clamp(-PitchRate / Fast, -1.5f, 1.5f) * RollingShutterSquash * EffectsScale);
        LensMID->SetScalarParameterValue(TEXT("Blocks"), Blocks * EffectsScale);
        LensMID->SetScalarParameterValue(TEXT("Seed"), Seed);
        LensMID->SetScalarParameterValue(TEXT("Tear"), Tear * EffectsScale);
        LensMID->SetScalarParameterValue(TEXT("TearY"), TearY);
        LensMID->SetScalarParameterValue(TEXT("Grow"), 0.085f * HurtNow + 0.022f * Stress - 0.012f * (1.f - HurtNow));
        LensMID->SetScalarParameterValue(TEXT("Splat"), Splat);
        // it soaks along: slow enough that you never catch it at it, unless you're bleeding
        if (Creep < 0.f) Creep = FMath::FRandRange(0.f, 60.f);
        Creep = FMath::Fmod(Creep + GetWorld()->GetDeltaSeconds() * (0.010f + 0.07f * HurtNow + 0.02f * Stress), 200.f);
        LensMID->SetScalarParameterValue(TEXT("Creep"), Creep);
        const float Thump = FMath::Exp(-7.f * FMath::Frac(HeartTurn)) + 0.6f * FMath::Exp(-9.f * FMath::Frac(HeartTurn + 0.72f));
        LensMID->SetScalarParameterValue(TEXT("Beat"), Thump * (0.35f + 0.9f * FMath::Max(Stress, HurtNow)));
    }
    else
    {
        CurrentDistortion = 0.f;
    }
}

// ------------------------------------------------------------------ aim depth of field

float UBodycamLensComponent::GetAimAlphaFromOwner() const
{
    const AMyFPSPawn* Pawn = Cast<AMyFPSPawn>(GetOwner());
    if (!Pawn || Pawn->IsDead() || Pawn->IsMeleeEquipped())
    {
        return 0.f;
    }
    const AGun* Gun = Pawn->GetCurrentGun();
    return Gun ? FMath::Clamp(Gun->GetAimAlpha(), 0.f, 1.f) : 0.f;
}

float UBodycamLensComponent::TraceFocusDistance() const
{
    const UWorld* W = GetWorld();
    if (!W || !Camera)
    {
        return FocusDistance;
    }
    const FVector From = Camera->GetComponentLocation();
    const FVector To = From + Camera->GetForwardVector() * 20000.f;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(LensFocus), false, GetOwner());
    if (const AMyFPSPawn* Pawn = Cast<AMyFPSPawn>(GetOwner()))
    {
        if (AGun* Gun = Pawn->GetCurrentGun())
        {
            Params.AddIgnoredActor(Gun);
        }
    }
    FHitResult Hit;
    if (W->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params))
    {
        return FMath::Clamp(static_cast<float>(Hit.Distance), 60.f, 20000.f);
    }
    return 20000.f;
}

void UBodycamLensComponent::ApplyAimDepthOfField(FPostProcessSettings& S, float DeltaTime)
{
    const float Aim = (bAimDepthOfField && !IsBodycamLook()) ? GetAimAlphaFromOwner() : 0.f;
    DofAlpha = FMath::FInterpTo(DofAlpha, Aim, DeltaTime, 6.f);

    if (DofAlpha <= 0.02f)
    {
        S.bOverride_DepthOfFieldEnabled = true;
        S.DepthOfFieldEnabled = false;
        S.bOverride_DepthOfFieldFstop = false;
        S.bOverride_DepthOfFieldFocalDistance = false;
        return;
    }

    // a few focus checks per second are plenty; the pull itself is smoothed
    FocusTraceTimer -= DeltaTime;
    if (FocusTraceTimer <= 0.f)
    {
        FocusTraceTimer = 0.08f;
        TracedFocus = TraceFocusDistance();
    }
    // focus pulls in log space (a jump from 2 m to 40 m takes as long as 1 m to 20 m)
    const float LogNow = FMath::Loge(FMath::Max(FocusDistance, 1.f));
    const float LogTarget = FMath::Loge(FMath::Max(TracedFocus, 1.f));
    FocusDistance = FMath::Exp(FMath::FInterpTo(LogNow, LogTarget, DeltaTime, FocusSpeed));

    S.bOverride_DepthOfFieldEnabled = true;
    S.DepthOfFieldEnabled = true;
    S.bOverride_DepthOfFieldFocalDistance = true;
    S.DepthOfFieldFocalDistance = FocusDistance;
    // f/22 at the start of the raise (no visible blur) down to AimFstop at full ADS
    S.bOverride_DepthOfFieldFstop = true;
    S.DepthOfFieldFstop = FMath::Lerp(22.f, FMath::Clamp(AimFstop, 1.f, 32.f), DofAlpha);
}

FVector2D UBodycamLensComponent::DistortScreenPoint(const FVector2D& ScreenPos, const FVector2D& ViewportSize) const
{
    const double K = CurrentDistortion;
    if (K <= 0.0 || ViewportSize.X < 1.0 || ViewportSize.Y < 1.0)
    {
        return ScreenPos;
    }

    // The material maps output UV p to source UV s = 0.5 + (p - 0.5) * (1 + K r2(p)) / (1 + K) / (1 + Fringe)
    // (see Tools/build_bodycam_fx_ue58.py). Here we have s and want p: a few fixed-point
    // steps converge for any sane K.
    const double Aspect = ViewportSize.X / ViewportSize.Y;
    const double Norm = 0.25 * (Aspect * Aspect + 1.0);
    const FVector2D S = (ScreenPos / ViewportSize - FVector2D(0.5, 0.5)) * (1.0 + EdgeFringe * FMath::Lerp(0.6f, 1.f, EffectsScale));

    FVector2D P = S;
    for (int32 Step = 0; Step < 6; ++Step)
    {
        const double R2 = (FMath::Square(P.X * Aspect) + FMath::Square(P.Y)) / Norm;
        P = S * ((1.0 + K) / (1.0 + K * R2));
    }
    return (P + FVector2D(0.5, 0.5)) * ViewportSize;
}
