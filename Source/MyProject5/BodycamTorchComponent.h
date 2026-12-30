#pragma once

#include "CoreMinimal.h"
#include "Components/SpotLightComponent.h"
#include "BodycamTorchComponent.generated.h"

class USoundBase;
class UTextureLightProfile;

/**
 * Chest-mounted tactical LED torch, photometrically like a real 1000 lm weapon/chest light
 * (SureFire X300U / Streamlight TLR-1 HL class: ~1000 lm, 10-13 kcd peak):
 *  - 12,000 cd peak (OnIntensity, candelas), 6000 K, a 1.2 cm emitter for slightly soft shadows
 *  - the beam shape comes from a real IES (LM-63) reflector profile, Assets/IES/IES_AH_TacticalTorch.ies,
 *    imported by Tools/setup_realistic_lighting_ue59.py: hot spot (~9 deg), reflector rim, dim spill to ~30 deg, a faint edge to ~54.
 *    Without it the component falls back to a plain cone at a matching brightness.
 *  - shadowed through MegaLights (or VSM / shadow maps when MegaLights is off), lights volumetric fog (beam)
 * Attach it to the camera: it rides with the camera's position but turns with a little lag, aims where
 * you're looking (converging at AimDistance), shimmers slightly, and runs on a battery that drains while on
 * and recharges while off. Below LowBatteryLevel it dims and starts to stutter; at empty it cuts out.
 */
UCLASS(ClassGroup = (Lights), meta = (BlueprintSpawnableComponent))
class MYPROJECT5_API UBodycamTorchComponent : public USpotLightComponent
{
    GENERATED_BODY()

public:
    UBodycamTorchComponent();

    void Toggle();
    void SetTorchOn(bool bOn, bool bPlayClick = true);

    bool  IsTorchOn() const   { return bTorchOn; }
    /** How much of the torch gets to there (lux), if there's nothing in the way. The same sum the dust does. */
    float LuxAt(const FVector& Where) const;
    float GetBattery01() const { return Battery; }
    bool  IsBatteryLow() const { return Battery < LowBatteryLevel; }
    bool  CanAddBattery() const { return bUseBattery && Battery < 0.97f; }
    /** Swap in a found battery (adds Amount of a full charge). False if it's already full. */
    bool  AddBattery(float Amount);
    void  SetBattery(float Level) { Battery = FMath::Clamp(Level, 0.f, 1.f); }

    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
        FActorComponentTickFunction* ThisTickFunction) override;

    // ---- Tweak live in PIE (select the pawn, Torch component). Cone angles, colour,
    //      attenuation and shadows are the normal spot light settings.

    UPROPERTY(EditAnywhere, Category = "Torch")
    bool bStartOn = true;

    /** Peak beam intensity when fully on (candelas, at the centre of the hot spot). */
    UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "0"))
    float OnIntensity = 12000.f;

    /** How far off its middle it really lights something up (degrees). What's lit by the torch goes by this, not by the faint light round it. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Torch", meta = (ClampMin = "1", ClampMax = "80"))
    float BeamHalfAngle = 32.f;

    /** Real reflector beam profile (TextureLightProfile imported from Assets/IES). Missing = plain cone. */
    UPROPERTY(EditAnywhere, Category = "Torch|Beam")
    TSoftObjectPtr<UTextureLightProfile> BeamProfile;

    /**
     * Without the IES profile the cone is lit evenly out to the inner angle, so the same peak would put out
     * several times the light: this scales it back to about the same lumens (~700 lm out of the front).
     */
    UPROPERTY(EditAnywhere, Category = "Torch|Beam", meta = (ClampMin = "0", ClampMax = "1"))
    float NoProfileIntensityScale = 0.15f;

    /** LED colour temperature (K). Cool-white tactical LEDs are 5700-6500 K. */
    UPROPERTY(EditAnywhere, Category = "Torch|Beam", meta = (ClampMin = "1700", ClampMax = "12000"))
    float BeamTemperature = 6000.f;

    /** Where the torch sits relative to the camera (X forward, Y right, Z up, cm). */
    UPROPERTY(EditAnywhere, Category = "Torch")
    FVector MountOffset = FVector(14.f, -22.f, -2.f);

    /** The beam aims at the point this far along the view, so it lines up with what you look at. */
    UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "50"))
    float AimDistance = 900.f;

    /** How quickly the beam catches up when you turn. Lower = heavier, more lag. */
    UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "1"))
    float FollowSpeed = 11.f;

    /** Slight constant brightness shimmer (fraction). */
    UPROPERTY(EditAnywhere, Category = "Torch", meta = (ClampMin = "0", ClampMax = "0.5"))
    float Shimmer = 0.03f;

    UPROPERTY(EditAnywhere, Category = "Torch|Battery")
    bool bUseBattery = true;

    /** Seconds of light from full. */
    UPROPERTY(EditAnywhere, Category = "Torch|Battery", meta = (ClampMin = "1"))
    float BatteryLifeSeconds = 420.f;

    /** Seconds to recharge from empty while switched off. */
    UPROPERTY(EditAnywhere, Category = "Torch|Battery", meta = (ClampMin = "1"))
    float RechargeSeconds = 150.f;

    /** Below this the beam dims and stutters. */
    UPROPERTY(EditAnywhere, Category = "Torch|Battery", meta = (ClampMin = "0", ClampMax = "1"))
    float LowBatteryLevel = 0.2f;

    /** Can't switch back on until it has recharged to this. */
    UPROPERTY(EditAnywhere, Category = "Torch|Battery", meta = (ClampMin = "0", ClampMax = "1"))
    float MinBatteryToSwitchOn = 0.05f;

    UPROPERTY(EditAnywhere, Category = "Torch|Audio")
    TSoftObjectPtr<USoundBase> ClickSound;

    UPROPERTY(EditAnywhere, Category = "Torch|Audio", meta = (ClampMin = "0"))
    float ClickVolume = 0.7f;

    /**
     * First-person arms and gun are drawn at FirstPersonScale (0.5) of their distance, so the chest torch would
     * hit them with 1/0.5^2 = 4x the light it should (blown-out orange hands). They sit on lighting channel 1
     * instead, and this matched copy of the beam - channel 1 only, scaled by FirstPersonScale^2 - lights them.
     */
    UPROPERTY(EditAnywhere, Category = "Torch|First Person", meta = (ClampMin = "0", ClampMax = "1"))
    float FirstPersonSpillScale = 0.204f;

    UPROPERTY(Transient)
    TObjectPtr<USpotLightComponent> FirstPersonSpill;

    /** What you can make out with no light at all, once your eyes have got used to it: just the shapes next to you (candelas). 0: nothing. */
    UPROPERTY(EditAnywhere, Category = "Torch|Dark", meta = (ClampMin = "0", ClampMax = "20"))
    float DarkEyesCandelas = 2.2f;

    UPROPERTY(Transient)
    TObjectPtr<class UPointLightComponent> DarkEyes;

    /**
     * The same, for his own hands. It can't be the light above: that's at his eye, and a light at your eye is a flash photograph. This one is
     * over his left shoulder, so there's a lit side and a dark side to an arm, and it's no brighter on them than the other is on the floor.
     */
    UPROPERTY(EditAnywhere, Category = "Torch|Dark", meta = (ClampMin = "0", ClampMax = "5"))
    float DarkHandsCandelas = 0.99f;

    UPROPERTY(EditAnywhere, Category = "Torch|Dark")
    FVector DarkHandsFrom = FVector(38.f, -78.f, 62.f);

    UPROPERTY(Transient)
    TObjectPtr<class UPointLightComponent> DarkHands;

    /** A cold edge on whoever's nearest, from behind them: it's only on them (a lighting channel of their own), so the hall stays as black as it was. Candelas at arm's length. */
    UPROPERTY(EditAnywhere, Category = "Torch|Dark", meta = (ClampMin = "0", ClampMax = "200"))
    float EdgeCandelas = 26.f;

    UPROPERTY(Transient)
    TObjectPtr<class UPointLightComponent> Edge;
    TWeakObjectPtr<class AEnemy> Edged;
    float EdgeNow = 0.f, EdgeSide = 1.f;
    void TickEdge(float DeltaTime);

    /** Dust in the air round you (Tools/air_ue59.py): you see it where the beam goes through it. 0: clean air. */
    UPROPERTY(EditAnywhere, Category = "Torch|Dust", meta = (ClampMin = "0", ClampMax = "10"))
    float DustBright = 1.f;

    UPROPERTY(Transient)
    TObjectPtr<class UStaticMeshComponent> Dust;

    UPROPERTY(Transient)
    TObjectPtr<class UMaterialInstanceDynamic> DustLook;

private:
    void ApplyBeamProfile();
    void MakeDust();
    void TickDust(float Candelas);
    void UpdateAim(float DeltaTime, bool bSnap);
    float ComputeBrightness(float DeltaTime);

    bool  bTorchOn = false;
    float Battery = 1.f;
    float PowerAlpha = 0.f;       // 0..1 fade so switching isn't a hard pop
    float ShimmerTime = 0.f;
    float StutterTimer = 0.f;     // >0 while a low-battery dropout is happening
    float StutterLevel = 1.f;
    FQuat AimRotation = FQuat::Identity;
    float DarkSeen = 0.3f;
    float BackLit = 0.f;        // how used to it they are
    float NearDim = 1.f;          // turned down against something close, as an eye (or a camera) would
    float IntensityScale = 1.f;   // NoProfileIntensityScale when the IES profile is missing
};
