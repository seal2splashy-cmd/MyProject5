#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AHGunSpec.h"
#include "AGun.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UAHFxComponent;
class UBoxComponent;
class ABullet;
class UCameraComponent;
class USoundBase;
class UMaterialInterface;

/**
 * The pistol. Handles like a real one (Docs/REALISM.md):
 *  - real magazines: a part-used mag goes back in the pouch with its rounds, you reload the
 *    fullest one; a round in the chamber makes it 12+1, and a reload from empty is slower
 *    because the slide has to be released
 *  - accuracy depends on what you're doing: aimed / hip, standing / moving / in the air, out of breath
 *  - recoil flips the muzzle up and stacks on quick follow-up shots, drifting slightly right
 *  - the muzzle flash lights the room for a few hundredths of a second
 *  - aiming brings the sights up to your eye (the arms follow)
 *  - gunshots, dry fire and reloads are noises enemies hear (AEnemy::ReportNoise)
 */
UCLASS()
class MYPROJECT5_API AGun : public AActor
{
    GENERATED_BODY()

public:
    AGun();

    /** Moving parts only (slide, trigger, magazine); everything else is driven by the pawn. */
    virtual void Tick(float DeltaSeconds) override;

    /** Which gun it is: before it begins play. */
    void SetKind(EAHGun Which) { Kind = Which; }
    EAHGun GetKind() const { return Kind; }
    /** Something else is coming up: this one's swung up from where the last one went. */
    void BringUp() { CarryNow = 1.f; CarryRate = 0.f; }
    /** The left hand has let go of the gun to do something with it. */
    bool IsHandWorking() const { return bWorking; }
    /** Loose rounds for it (shells, cartridges): there's room for more? and how many it took. */
    int32 AddLoose(int32 Many);
    int32 GetLoose() const { return LooseLeft; }
    void SetLoose(int32 Many) { LooseLeft = FMath::Clamp(Many, 0, GetSpec().MostSpare); }

    bool Fire(const FVector& EyeLocation, const FRotator& EyeRotation, AController* InstigatorController, APawn* OwningPawn);
    void StartReload();
    bool IsReloading() const { return bReloading; }
    /** Progress is read from the authoritative reload timer, never an animation clock. */
    float GetReloadProgress() const;
    bool HasMovingParts() const { return bHasMechParts; }
    bool IsEmptyReload() const { return bReloading && bEmptyReload; }
    /** 0..1: how far into the working-on-it pose a reload is (the head goes down to look). */
    float GetReloadPose() const;
    /** Turned over to feel what's left in it (R held). */
    void SetChecking(bool bLook) { bChecking = bLook; }
    bool IsChecked() const { return bChecking && CheckNow > 0.75f; }
    /** What the weight of it tells him. */
    FString Feel() const;
    /** A hand's come off it, or something's caught it. */
    void Nudge(float How) { TakeGripAgain(How); }
    /** What the last shots are doing further back: the arms (pitch, yaw, roll, deg), the buzz in them, and how far it's being shoved (cm). */
    FVector GetArmTip() const { return ArmTip; }
    /** What the left hand's doing when it isn't on the grip: everything it needs to close on the thing it's working (world space; Work keeps it as seen from the eye). */
    struct FHandWork
    {
        FVector P = FVector::ZeroVector;            // centre of what it's holding
        FVector Axis = FVector::UpVector;           // along it, towards the thumb
        FVector Fwd = FVector::ForwardVector;       // where the knuckles point
        FVector ThumbAim = FVector::ZeroVector;
        float A = 1.15f, B = 1.75f, N = 4.f;        // half width, half depth, how square
        float Palm = -97.f, Pad = 1.81f, Roll = 8.f;
        FVector2D Knuckle = FVector2D(-0.2f, 1.2f);
        FVector ThumbBase = FVector(-0.4f, 3.2f, 2.8f);
        float Open = 0.f;                           // degrees the fingers are held off it
        float Easy = 0.f;                           // 1: a small thing, held any way round it likes. It's the wrist that decides
    };
    /** On a long gun it always has something of its own to hold. False while it's round the right hand, on a pistol. */
    bool GetHandWork(FHandWork& Out) const;

    /** Degrees the muzzle's been thrown up, all of it. */
    float GetTossed() const { return static_cast<float>(Flip.X + ArmTip.X + Buzz.X); }
    FVector GetBuzz() const { return Buzz; }
    float GetShove() const { return static_cast<float>(-RecoilOffset.X); }
    const FAHGunSpec& GetSpec() const { return Spec ? *Spec : AHGuns::Get(EAHGun::Pistol); }
    /** How the shot just fired compares with a steady two-handed one (1). */
    float GetLastShotScale() const { return LastShotScale; }
    /** For the two or three frames there's burning gas in front of it. */
    bool IsFlashing() const;
    void SetOneHanded(bool bOne) { bOneHanded = bOne; }
    /** Running: carried in at the chest. */
    void SetCarry(bool bRunning) { bCarry = bRunning; }
    /** Where it is in front of the eye (camera space). */
    FTransform GetPose() const { return CurrentRelativeTransform; }
    /** Which way the barrel points, in the world. */
    FVector GetBarrelDirection() const;
    /** 0..1: how tired the hands are from shooting. */
    float GetStrain() const { return Strain; }
    float GetWeaponRetractionAlpha() const { return WeaponRetractionAlpha; }
    bool IsWeaponObstructed() const { return bWeaponObstructed; }

    /** The pawn tells the gun what it's doing every tick (affects spread, recoil and ADS pose). */
    void SetHandling(float InAimAlpha, float InMove01, bool bInAir, float InFatigue01, bool bInCrouched);

    float GetRecoilPitch() const { return RecoilPitch; }
    float GetRecoilYaw()   const { return RecoilYaw; }
    /** Recoil of the shot just fired (degrees, pitch up / yaw right), after stacking and stance. */
    float GetLastShotRecoilPitch() const { return LastShotRecoilPitch; }
    float GetLastShotRecoilYaw()   const { return LastShotRecoilYaw; }
    float GetWeaponFOVKick() const { return WeaponFOVKick; }
    /** Current accuracy cone half-angle in degrees (the HUD opens the crosshair to match). */
    float GetCurrentSpreadDeg() const { return CurrentSpreadDeg; }
    float GetAimAlpha() const { return AimAlpha; }

    /** Rounds ready to fire: the magazine plus the one in the chamber. */
    int32 GetAmmoInMag() const { return AmmoInMag + (bRoundChambered ? 1 : 0); }
    /** Rounds in the spare magazines. */
    int32 GetReserveAmmo() const;
    int32 GetSpareMagCount() const { return SpareMags.Num(); }
    bool CanAddSpareMag() const { return GetSpec().bLoose ? LooseLeft < GetSpec().MostSpare : SpareMags.Num() < MaxSpareMags; }
    /** A magazine found in the world goes in the pouch. False if the pouch is full. */
    bool AddSpareMag(int32 Rounds);
    /** What's in it, and on you for it. */
    void Count(int32& InMag, bool& bRound, TArray<int32>& Spare) const { InMag = AmmoInMag; bRound = bRoundChambered; Spare = SpareMags; }
    void Refill(int32 InMag, bool bRound, const TArray<int32>& Spare);

    /** World time of the last trigger pull (shot or dry fire). Used for the trigger-finger squeeze. */
    float GetLastFireTime() const { return LastFireTime; }

    void EquipToCamera(UCameraComponent* Camera, const FTransform& RelativeTransform = FTransform::Identity);
    void ApplyFirstPersonOffset(const FVector& CameraLocalPosOffset, const FRotator& CameraLocalRotOffset);

    // Returns a world-space point along the gun's aim direction (camera forward + sway).
    // Used by the crosshair AND by Fire(), so both share one source of truth.
    FVector GetMuzzleAimPoint(float Distance = 10000.f) const;

    /** Mesh the first-person arms attach to, so they inherit every bit of sway. */
    UStaticMeshComponent* GetGunMesh() const { return MeshComp; }

    /** Hide/show the gun (used when swapping to melee). */
    void SetGunHidden(bool bShouldHide);

    /**
     * Where the operator arms' hands should grip, world space. Follows the gun's sway.
     * OutAxis runs up the grip (towards the slide). Returns false while the gun is holstered.
     */
    bool GetHandTargets(FVector& OutRightGrip, FVector& OutLeftGrip, FVector& OutAxis) const;

    /** Half the grip's thickness (cm): the firing hand's fingers wrap a handle this size. */
    float GetGripRadius() const { return GripRadiusCm; }

    /** What the support hand wraps: the firing hand's fist round the grip (cm). */
    float GetSupportGripRadius() const { return SupportGripRadiusCm; }

    /** Half the grip's front-to-back depth (cm) - real grips are oval (~3 cm wide x ~5 cm deep). */
    float GetGripDepth() const { return GripDepthCm; }

    /** Half-depth of the firing fist + grip that the support fingers close round. */
    float GetSupportGripDepth() const { return SupportGripDepthCm; }

    /** Support wrist cammed forward: its fingers angle down this much more than the firing hand's. */
    float GetSupportAxisTiltDegrees() const { return SupportAxisTiltDeg; }

    /**
     * The grip's real cross-section for contact grips (world space): centre and axis as GetHandTargets,
     * OutForward = the gun's forward (the section's depth direction is this with the axis taken out),
     * OutTrigger = the trigger face, OutGunRot = the gun's camera-aligned frame (X fwd, Y right, Z up).
     * Section shape: superellipse |x/HalfDepth|^Exp + |y/HalfWidth|^Exp = 1 (a rounded rectangle).
     * Returns false when holstered or when the mesh has no measured section (SectionExponent <= 0).
     */
    bool GetGripSection(FVector& OutCenter, FVector& OutAxis, FVector& OutForward, FVector& OutTrigger,
        FQuat& OutGunRot) const;

    /** The operator arms report where the support hand is (world) while it carries a magazine in a reload. */
    void SetSupportHandForMag(const FVector& HandWorld);
    float GetSectionExponent() const { return SectionExponent; }
    bool HasTriggerFace() const { return bHasTriggerFace; }

protected:
    virtual void BeginPlay() override;

private:
    bool GetMuzzleTransform(FVector& OutLoc, FRotator& OutRot) const;
    void FinishReload();
    void UpdateMuzzleFlash(float DeltaTime);
    bool IsClearanceBlocked(const FVector& Start, const FVector& End, const AActor* ExtraIgnore = nullptr) const;
    bool IsPoseObstructed(const FTransform& CameraLocalPose) const;

    // FP-02: authored limits, not measured mesh/contact results. Runtime bounds supply envelope ends.
    UPROPERTY(EditAnywhere, Category = "Gun|Clearance", meta = (ClampMin = 4, ClampMax = 6))
    float ClearanceRadius = 5.f;

    UPROPERTY(EditAnywhere, Category = "Gun|Clearance", meta = (ClampMin = 0, ClampMax = 40))
    float MaxRetractionCm = 15.f;

    /** Tucked right in, the gun also comes up this far and the muzzle tips up this much: a compressed high ready, so it's
     *  still in front of your face and not behind it. */
    UPROPERTY(EditAnywhere, Category = "Gun|Clearance", meta = (ClampMin = 0, ClampMax = 16))
    float RetractionRaiseCm = 3.f;
    UPROPERTY(EditAnywhere, Category = "Gun|Clearance", meta = (ClampMin = 0, ClampMax = 80))
    float RetractionPitchDeg = 42.f;
    /** How briskly the arms tuck it in and put it back out (Hz). */
    UPROPERTY(EditAnywhere, Category = "Gun|Clearance")
    FVector2D RetractionHz = FVector2D(2.4f, 1.5f);
    FTransform TuckedPose(const FTransform& Held, float Amount) const;
    float RetractionVel = 0.f;

    float WeaponRetractionAlpha = 0.f;
    bool bWeaponObstructed = false;
    bool bHasClearanceCamera = false;
    FVector PreviousClearanceCamera = FVector::ZeroVector;
    FTransform UnobstructedRelativeTransform;

    UPROPERTY(VisibleAnywhere)
    UStaticMeshComponent* MeshComp;

    // ---- Moving parts (the Glock 21: Tools/prepare_glock21_blender.py + Tools/import_glock21_ue59.py)
    UPROPERTY(VisibleAnywhere)
    UStaticMeshComponent* SlideComp;

    UPROPERTY(VisibleAnywhere)
    UStaticMeshComponent* TriggerComp;

    UPROPERTY(VisibleAnywhere)
    UStaticMeshComponent* MagComp;

    /** Measured from the model's own shot animation. */
    UPROPERTY(EditAnywhere, Category = "Gun|Mechanics")
    float SlideTravelCm = 3.26f;

    /** Back and forward again: ~70 ms, about a real pistol's cycle. */
    UPROPERTY(EditAnywhere, Category = "Gun|Mechanics", meta = (ClampMin = 0.03, ClampMax = 0.2))
    float SlideCycleTime = 0.062f;

    /** After the last round the slide stop holds it open just short of full travel. */
    UPROPERTY(EditAnywhere, Category = "Gun|Mechanics", meta = (ClampMin = 0.5, ClampMax = 1))
    float SlideLockFraction = 0.93f;

    UPROPERTY(EditAnywhere, Category = "Gun|Mechanics")
    float TriggerPullDegrees = 14.f;

    /** How far the magazine falls out of the grip before it disappears / the new one appears. */
    UPROPERTY(EditAnywhere, Category = "Gun|Mechanics")
    float MagDropCm = 16.f;

    bool bHasMechParts = false;
    bool bSlideLocked = false;

    // ---- Spent brass: a .45 ACP case (12 x 23 mm) kicked out of the ejection port on every shot, a real
    //      physics body that bounces and rolls; pooled (oldest reused).
    UPROPERTY(EditAnywhere, Category = "Gun|Mechanics")
    bool bEjectCasings = true;

    /** Ejection port, same frame as GripOffset (right side of the slide, behind the chamber). */
    UPROPERTY(EditAnywhere, Category = "Gun|Mechanics")
    FVector EjectionPortOffset = FVector(0.6f, 0.9f, 0.5f);

    /** Throw direction in the gun frame (right, up, a little back) and speed (cm/s). */
    UPROPERTY(EditAnywhere, Category = "Gun|Mechanics")
    FVector EjectionDirection = FVector(-0.3f, 1.f, 0.8f);

    UPROPERTY(EditAnywhere, Category = "Gun|Mechanics")
    float EjectionSpeed = 380.f;

    UPROPERTY(EditAnywhere, Category = "Gun|Mechanics", meta = (ClampMin = 1, ClampMax = 40))
    int32 MaxCasings = 16;

    UPROPERTY(EditAnywhere, Category = "Gun|Mechanics")
    FLinearColor CasingColor = FLinearColor(0.62f, 0.42f, 0.16f);

    UPROPERTY(Transient)
    TArray<TObjectPtr<UStaticMeshComponent>> Casings;
    int32 NextCasing = 0;

    void EjectCasing();

    // ---- Recoil through the hands: the gun is kicked back and up on a spring (the arms hold the grip, so
    //      wrists and elbows take it); on top of the existing muzzle-flip rotation.
    UPROPERTY(EditAnywhere, Category = "Gun|Recoil", meta = (ClampMin = 2, ClampMax = 20))
    float RecoilSpringHz = 5.2f;

    UPROPERTY(EditAnywhere, Category = "Gun|Recoil", meta = (ClampMin = 0.1, ClampMax = 1.5))
    float RecoilSpringDamping = 0.5f;

    FVector RecoilOffset = FVector::ZeroVector, RecoilOffsetVel = FVector::ZeroVector;

    // ---- Smoke: a burst from the muzzle and a wisp from the ejection port on each shot (UAHFxComponent)
    UPROPERTY(VisibleAnywhere, Category = "Gun|FX")
    TObjectPtr<UAHFxComponent> Fx;

    UPROPERTY(EditAnywhere, Category = "Gun|FX")
    bool bMuzzleSmoke = true;

    // ---- Magazines: the old one drops to the floor on an empty reload (kept by the hand on a tactical one),
    //      the new one rides in the support hand from the pouch to the magwell.
    UPROPERTY(Transient)
    TArray<TObjectPtr<UBoxComponent>> DroppedMags;
    int32 NextDroppedMag = 0;
    bool bDroppedThisReload = false;
    FVector SupportHandWorld = FVector::ZeroVector;
    float SupportHandTime = -100.f;

    void DropMagazine();
    float SlideLockAlpha = 0.f;
    FVector MagRestLocation = FVector::ZeroVector;
    /** Along the grip from GripOffset (cm): where its base is, where the hand has it, and how far it has to come to be clear. */
    UPROPERTY(EditAnywhere, Category = "Gun|Reload")
    float MagBaseAt = -5.6f;
    UPROPERTY(EditAnywhere, Category = "Gun|Reload")
    float HandOnMag = -2.6f;
    UPROPERTY(EditAnywhere, Category = "Gun|Reload")
    float MagClearCm = 11.5f;
    /** Where the spare ones are, from the eye (forward, right, up). */
    UPROPERTY(EditAnywhere, Category = "Gun|Reload")
    FVector BeltFromEye = FVector(17.f, -17.f, -46.f);
    FVector TriggerRestLocation = FVector::ZeroVector;
    void UpdateMechanics(float DeltaSeconds);

    /** Lights the surroundings for a moment on every shot. */
    UPROPERTY(VisibleAnywhere)
    UPointLightComponent* MuzzleLight;

    /** Burning gas at the muzzle: two blades of it down the barrel's line and one facing you. A new shape every shot, one frame long, and not on every shot. */
    UPROPERTY(VisibleAnywhere, Category = "Gun|FX")
    TArray<TObjectPtr<UStaticMeshComponent>> Flames;
    /** The same flash on his own hands: they're on their own lighting channel, and a shadow map that close is all scales. */
    UPROPERTY(VisibleAnywhere)
    UPointLightComponent* HandsFlash;

    /** Night sights: a speck of tritium in a ring of paint. Black on black in a cellar is no sight at all. */
    UPROPERTY(Transient)
    TArray<TObjectPtr<UStaticMeshComponent>> Dots;
    void SightDot(USceneComponent* On, const FVector& At, const FVector& SizeCm, float Glow, bool bBlade = false);
    void SightDots();
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> FlameLooks[3];
    float FlameLeft = 0.f;
    void Flame();

    UPROPERTY(EditAnywhere, Category = "Gun|Stats")
    float Damage = 28.f;

    UPROPERTY(EditAnywhere, Category = "Gun|Stats")
    int32 MagSize = 12;

    /** Rounds in the magazine in the gun (not counting the chamber). */
    UPROPERTY(EditAnywhere, Category = "Gun|Stats")
    int32 AmmoInMag = 12;

    UPROPERTY(EditAnywhere, Category = "Gun|Stats")
    bool bRoundChambered = true;

    /** Spare magazines in the pouch and how many rounds each holds. */
    UPROPERTY(EditAnywhere, Category = "Gun|Stats")
    TArray<int32> SpareMags = { 12, 12, 12 };

    /** How many spare magazines the pouch holds. */
    UPROPERTY(EditAnywhere, Category = "Gun|Stats", meta = (ClampMin = 1))
    int32 MaxSpareMags = 6;

    /** Semi-auto: how fast you can realistically pull the trigger. */
    UPROPERTY(EditAnywhere, Category = "Gun|Stats")
    float FireRate = 4.f;

    /** Reload with a round still chambered (just swap the mag). */
    UPROPERTY(EditAnywhere, Category = "Gun|Stats")
    float ReloadTime = 1.6f;

    /** Reload from empty: swap the mag and release the slide. */
    UPROPERTY(EditAnywhere, Category = "Gun|Stats")
    float EmptyReloadTime = 2.2f;

    // ---- Reload variation (Bodycam: no two reloads are the same, and stressed hands fumble) ----
    /** Each reload's speed varies by up to +/- this fraction. */
    UPROPERTY(EditAnywhere, Category = "Gun|Reload", meta = (ClampMin = 0, ClampMax = 0.5))
    float ReloadSpeedJitter = 0.1f;
    /** Tired / scared hands are slower: duration x (1 + this x stress). */
    UPROPERTY(EditAnywhere, Category = "Gun|Reload", meta = (ClampMin = 0, ClampMax = 1))
    float ReloadStressSlowdown = 0.25f;
    /** Chance the fresh mag misses the well and has to be pulled back and re-seated: calm, and fully stressed. */
    UPROPERTY(EditAnywhere, Category = "Gun|Reload", meta = (ClampMin = 0, ClampMax = 1))
    float ReloadFumbleChance = 0.06f;
    UPROPERTY(EditAnywhere, Category = "Gun|Reload", meta = (ClampMin = 0, ClampMax = 1))
    float ReloadFumbleChanceStressed = 0.4f;
    /** How long a fumble costs. */
    UPROPERTY(EditAnywhere, Category = "Gun|Reload", meta = (ClampMin = 0.1, ClampMax = 2))
    float ReloadFumbleSeconds = 0.55f;
    float ReloadCleanDuration = 1.f;   // this reload's length without the fumble
    float ReloadFumbleDuration = 0.f;  // 0 = clean reload
    float ReloadFumbleDepth = 0.04f;   // how far back down the path the mag goes on the retry
public:
    bool IsReloadFumbling() const;
private:

    /** Where the gun goes for the mag change (camera-space cm offset and extra rotation): brought in and up into
     *  the workspace in front of the chest, muzzle a little up, canted so the mag well faces the support hand. */
    UPROPERTY(EditAnywhere, Category = "Gun|Reload")
    FVector ReloadPoseOffset = FVector(-9.f, -6.f, 7.5f);
    UPROPERTY(EditAnywhere, Category = "Gun|Reload")
    FRotator ReloadPoseRotation = FRotator(23.f, -9.f, 46.f);

    /** 9 mm from a pistol barrel: ~360 m/s. */
    UPROPERTY(EditAnywhere, Category = "Gun|Projectile")
    float MuzzleVelocity = 36000.f;

    // ---- Accuracy (cone half-angle, degrees) ----
    UPROPERTY(EditAnywhere, Category = "Gun|Accuracy")
    float HipSpreadDeg = 0.5f;       // the gun's own wobble is the spread now: shots go where the barrel points

    UPROPERTY(EditAnywhere, Category = "Gun|Accuracy")
    float AimSpreadDeg = 0.15f;

    /** Extra at a full sprint (scales with speed). */
    UPROPERTY(EditAnywhere, Category = "Gun|Accuracy")
    float MoveSpreadDeg = 0.8f;

    UPROPERTY(EditAnywhere, Category = "Gun|Accuracy")
    float AirSpreadDeg = 2.5f;

    /** Extra when completely out of breath. */
    UPROPERTY(EditAnywhere, Category = "Gun|Accuracy")
    float FatigueSpreadDeg = 0.4f;

    /** Each quick follow-up shot adds this before the gun settles. */
    UPROPERTY(EditAnywhere, Category = "Gun|Accuracy")
    float FollowUpSpreadDeg = 0.25f;

    // ---- Recoil ----
    /** Muzzle flip per shot (degrees up). */
    UPROPERTY(EditAnywhere, Category = "Gun|Recoil")
    float RecoilPitch = 3.2f;

    /** Random sideways kick (+/- degrees). */
    UPROPERTY(EditAnywhere, Category = "Gun|Recoil")
    float RecoilYaw = 0.5f;

    /** Right-handed shooters' muzzle drifts right a little. */
    UPROPERTY(EditAnywhere, Category = "Gun|Recoil")
    float RecoilRightBias = 0.2f;

    /** Shots closer together than this stack recoil... */
    UPROPERTY(EditAnywhere, Category = "Gun|Recoil")
    float RecoilStackWindow = 0.4f;

    /** ...by this much each... */
    UPROPERTY(EditAnywhere, Category = "Gun|Recoil")
    float RecoilStackPerShot = 0.22f;

    /** ...up to this multiple. */
    UPROPERTY(EditAnywhere, Category = "Gun|Recoil")
    float RecoilStackMax = 1.8f;

    /** Recoil x this when aimed (proper grip and stance). */
    UPROPERTY(EditAnywhere, Category = "Gun|Recoil")
    float AimRecoilScale = 0.7f;

    UPROPERTY(EditAnywhere, Category = "Gun|FX")
    float WeaponFOVKick = 2.f;

    /** Peak brightness of the muzzle flash (candelas) and how long it lasts. */
    UPROPERTY(EditAnywhere, Category = "Gun|FX")
    float MuzzleFlashIntensity = 3000.f;

    UPROPERTY(EditAnywhere, Category = "Gun|FX")
    float MuzzleFlashDuration = 0.030f;

    // ---- Noise (how far enemies hear it, cm) ----
    UPROPERTY(EditAnywhere, Category = "Gun|Noise")
    float GunshotNoiseRange = 4500.f;

    UPROPERTY(EditAnywhere, Category = "Gun|Noise")
    float ReloadNoiseRange = 350.f;

    UPROPERTY(EditAnywhere, Category = "Gun|Noise")
    float DryFireNoiseRange = 250.f;

    UPROPERTY(EditAnywhere, Category = "Gun|Visual")
    FName MuzzleSocketName = "Muzzle";

    UPROPERTY(EditAnywhere, Category = "Gun|Visual")
    FVector MuzzleOffsetLocal = FVector(42.f, 8.f, -5.f);

    /** Where the gun sits when fully aimed (camera space, cm): sights up on the eye line. */
    UPROPERTY(EditAnywhere, Category = "Gun|Visual")
    FVector AimLocation = FVector(30.f, 0.f, -3.4f);
    /** A pistol's back sight is taller than its front one: tipped up this much (deg) the two are level. Shots still go where they point. */
    float SightTiltDeg = 0.f;

    // ---- Hands (operator arms). Camera-aligned frame: X forward, Y right, Z up, cm,
    //      relative to the gun's pivot. Tweak live in PIE until the hands sit on your mesh's grip.
    UPROPERTY(EditAnywhere, Category = "Gun|Hands")
    FVector GripOffset = FVector(-3.f, 0.f, -7.f);

    /** Direction up the grip towards the slide (pistol grips rake back, so this tips forward). */
    UPROPERTY(EditAnywhere, Category = "Gun|Hands")
    FVector GripAxis = FVector(0.25f, 0.f, 1.f);

    /** Support (left) hand relative to the right hand's grip. */
    UPROPERTY(EditAnywhere, Category = "Gun|Hands")
    FVector SupportHandOffset = FVector(1.f, -1.2f, -1.5f);

    /** Half the grip thickness (a service pistol grip is ~3 cm wide, ~5 cm front to back). */
    UPROPERTY(EditAnywhere, Category = "Gun|Hands", meta = (ClampMin = 0.5, ClampMax = 4))
    float GripRadiusCm = 1.6f;

    /** The support hand wraps the firing fist, not the grip itself. */
    UPROPERTY(EditAnywhere, Category = "Gun|Hands", meta = (ClampMin = 1, ClampMax = 6))
    float SupportGripRadiusCm = 2.8f;

    /** Half the grip's front-to-back depth (cm). Glock 17 ~2.6, Glock 21 ~2.9. */
    UPROPERTY(EditAnywhere, Category = "Gun|Hands", meta = (ClampMin = 0.5, ClampMax = 5))
    float GripDepthCm = 2.6f;

    UPROPERTY(EditAnywhere, Category = "Gun|Hands", meta = (ClampMin = 1, ClampMax = 7))
    float SupportGripDepthCm = 4.0f;

    UPROPERTY(EditAnywhere, Category = "Gun|Hands", meta = (ClampMin = -40, ClampMax = 40))
    float SupportAxisTiltDeg = 15.f;

    /** Grip cross-section squareness for contact grips: 2 = oval, 4-5 = a real polymer frame's rounded
     *  rectangle. 0 = not measured (the arms fall back to the oval wrap). */
    UPROPERTY(EditAnywhere, Category = "Gun|Hands", meta = (ClampMin = 0, ClampMax = 10))
    float SectionExponent = 0.f;

    /** Trigger face (where the finger pad presses), same frame as GripOffset. */
    UPROPERTY(EditAnywhere, Category = "Gun|Hands")
    FVector TriggerFaceOffset = FVector::ZeroVector;

    bool bHasTriggerFace = false;

    /** Optional: a material (e.g. a Megascans-based polymer/steel MI) put on every slot of the
     *  pistol mesh when it exists. Empty / not imported = the mesh's own textures. */
    UPROPERTY(EditAnywhere, Category = "Gun|Visual")
    TSoftObjectPtr<UMaterialInterface> PistolMaterialOverride;

    /** Draw the pistol with UE 5.9 first-person rendering (camera FirstPersonScale): it never goes
     *  through walls, and the projection is unchanged so the sights stay where the bullets go. */
    UPROPERTY(EditAnywhere, Category = "Gun|Visual")
    bool bFirstPersonRendering = true;

    UPROPERTY()
    TSubclassOf<ABullet> BulletClass;

    // Audio (generated by Tools/generate_assets.py; silently skipped if not imported)
    UPROPERTY(EditAnywhere, Category = "Gun|Audio")
    TSoftObjectPtr<USoundBase> FireSound;

    UPROPERTY(EditAnywhere, Category = "Gun|Audio")
    TSoftObjectPtr<USoundBase> DryFireSound;

    UPROPERTY(EditAnywhere, Category = "Gun|Audio")
    TSoftObjectPtr<USoundBase> ReloadSound;

    void PlayGunSound(const TSoftObjectPtr<USoundBase>& Sound, float Volume = 1.f, float PitchJitter = 0.f, float Pitch = 1.f);

    bool bReloading = false;
    bool bEmptyReload = false;
    float LastFireTime = -1000.f;
    float LastShotTime = -1000.f;
    float RecoilStack = 1.f;
    float LastShotRecoilPitch = 0.f;
    float LastShotRecoilYaw = 0.f;
    float LastShotScale = 1.f;
    FVector2D ThisKick = FVector2D(1.f, 1.f);         // this shot's own: how quick it comes back, how well it's held
    float MuzzleFlashTimeLeft = 0.f, MuzzleFlashPeak = 0.f, MuzzleFlashLasts = 0.04f;

    FHandWork Work;
    bool bWorking = false;
    /** One frame carries the magazine AND the hand that's got it, so neither can be anywhere the other isn't. Worked out in the gun's own frame. */
    void WorkMagazine(float P);

    // ---- the other guns (AHGunWork.cpp): their own models, put together from parts, and what the left hand does with each
    EAHGun Kind = EAHGun::Pistol;
    UPROPERTY(Transient)
    TMap<FName, TObjectPtr<UStaticMeshComponent>> Parts;
    int32 LooseLeft = 0;                                // shells or cartridges in his pocket
    float WorkedAt = -100.f;                        // when he last worked the action
    bool bShut = true;                              // ...and shut it again
    bool bEmptied = false, bStopLoading = false, bFirstIn = true, bClosing = false, bLetGo = false, bHullIn = false;
    float CylinderTurn = 0.f, CylinderTo = 0.f;
    FHandWork Hold;                                 // the left hand's place on it
    void SetUpModel();
    void WorkParts(float Dt);
    void WorkPump(float P, float Since);
    /** On the side of the shotgun: how many are left, and which one he's going for (-1: his pocket). */
    int32 SideLeft = 6, SideAt = -1;
    void WorkCylinder(float P, float Since);
    void WorkBreak(float P, float Since);
    UStaticMeshComponent* Part(const TCHAR* Name) const;
    FVector PivotOf(const TCHAR* Name) const;
    void Put(const TCHAR* Name, const FTransform& Where, bool bSeen = true);
    /** The hand on something round lying along the barrel, from underneath. Gun's frame; turned into the eye's. */
    FHandWork Under(const FVector& At, float HalfWide, float HalfHigh, const FQuat& Turn = FQuat::Identity) const;
    void HandTo(const FHandWork& InGun);
    FVector BeltInGun(FQuat& OutTurn) const;
    void Throw(const FVector& From, const FVector& Way, float Speed, const FQuat& Lie);
    bool Reached(float When, float P) const { return WorkP < When && P >= When; }
    float WorkP = 0.f;                              // where the job had got to last frame

    // What the pawn last told us (SetHandling)
    float AimAlpha = 0.f;
    float Move01 = 0.f;
    bool bAirborne = false;
    float Fatigue01 = 0.f;
    bool bCrouched = false;
    float CurrentSpreadDeg = 1.4f;
    float FollowUpSpread = 0.f;

    FTimerHandle TimerHandle_Reload;

    UCameraComponent* EquippedCamera = nullptr;
    FTransform BaseRelativeTransform;
    FTransform CurrentRelativeTransform;
    FRotator BaseCameraRotation = FRotator::ZeroRotator;

    UPROPERTY(EditAnywhere, Category = "Gun|FP")
    float FPInterpSpeed = 18.f;   // takes the edge off; the weight is in the springs

    // ---- Recoil (numbers per gun: AHGunSpec.h). Three things on springs, one behind the other: the gun in the hands, the arms
    // holding it, and the metal buzzing in the flesh. The blows land on them when they really would, a few hundredths apart.
    FVector Flip = FVector::ZeroVector, FlipVel = FVector::ZeroVector;      // the gun about the wrists: pitch, yaw, roll (deg)
    FVector ArmTip = FVector::ZeroVector, ArmTipVel = FVector::ZeroVector;  // what gets as far as the elbows and shoulders
    FVector Buzz = FVector::ZeroVector, BuzzVel = FVector::ZeroVector;
    /** One blow: how long till it lands, how long it takes, and how much of the kick it is. */
    struct FBlow { float In = 0.f; float Left = 0.f; FVector Turn = FVector::ZeroVector; FVector Push = FVector::ZeroVector; };
    TArray<FBlow> Blows;
    void KickBack(float Scale);
    /** How much of the turn goes on up the arms. More when he's tired or it's only in one hand. */
    UPROPERTY(EditAnywhere, Category = "Gun|Recoil", meta = (ClampMin = 0, ClampMax = 0.8))
    float ArmShare = 0.30f;
    UPROPERTY(EditAnywhere, Category = "Gun|Recoil")
    FVector2D ArmHzDamping = FVector2D(2.1f, 0.70f);
    UPROPERTY(EditAnywhere, Category = "Gun|Recoil")
    FVector2D BuzzHzDamping = FVector2D(17.f, 0.40f);
    UPROPERTY(EditAnywhere, Category = "Gun|Recoil")
    float BuzzShare = 0.05f;
    const FAHGunSpec* Spec = nullptr;
    bool bOneHanded = false;

    // ---- Nobody holds a gun in the same place twice: a new resting place after every aim, reload, string of shots or few seconds ----
    UPROPERTY(EditAnywhere, Category = "Gun|Hold")
    FVector HoldShiftCm = FVector(1.4f, 1.8f, 1.3f);
    /** Pitch, yaw, roll (deg). */
    UPROPERTY(EditAnywhere, Category = "Gun|Hold")
    FVector HoldShiftDeg = FVector(1.6f, 2.f, 4.f);
    /** What's left of it down the sights. */
    UPROPERTY(EditAnywhere, Category = "Gun|Hold", meta = (ClampMin = 0, ClampMax = 1))
    float HoldShiftAimed = 0.08f;
    FVector HoldLoc = FVector::ZeroVector, HoldRot = FVector::ZeroVector, HoldLocTo = FVector::ZeroVector, HoldRotTo = FVector::ZeroVector;
    float HoldLeft = 3.f;
    bool bHoldWasAimed = false, bHoldWasBusy = false;
    void UpdateHold(float Dt);

    // ---- Running: in to the chest, muzzle down and across ----
    UPROPERTY(EditAnywhere, Category = "Gun|Hold")
    FVector CarryOffset = FVector(-4.f, 1.f, -10.5f);
    UPROPERTY(EditAnywhere, Category = "Gun|Hold")
    FRotator CarryRotation = FRotator(-20.f, -29.f, -12.f);
    bool bCarry = false;
    float CarryNow = 0.f, CarryRate = 0.f;
    /** Checking it: in close and canted over, so the magazine's towards him. */
    UPROPERTY(EditAnywhere, Category = "Gun|Hold")
    FVector CheckOffset = FVector(-9.f, -3.f, 3.5f);
    UPROPERTY(EditAnywhere, Category = "Gun|Hold")
    FRotator CheckRotation = FRotator(16.f, -10.f, 40.f);
    bool bChecking = false;
    float CheckNow = 0.f, CheckRate = 0.f;

    // ---- Walking: it rides low, down by the bottom of the picture, and comes up when it's wanted ----
    UPROPERTY(EditAnywhere, Category = "Gun|Hold")
    FVector LowOffset = FVector(-3.f, -1.f, -8.5f);
    /** It stays up this long after a shot or an aim (s). */
    UPROPERTY(EditAnywhere, Category = "Gun|Hold")
    float LowAfter = 1.5f;
    float LowNow = 0.f, LowRate = 0.f, Wanted = -100.f;

    // ---- The grip works loose with shooting, and he takes it again when it's quiet ----
    /** How far the support hand comes away and slides back on (camera space, cm). */
    UPROPERTY(EditAnywhere, Category = "Gun|Hold")
    FVector RegripSlip = FVector(-1.2f, -2.4f, -2.8f);
    float Regrip = 1.f;                         // 0 = just started, 1 = done
    float Strain = 0.f;                         // tired hands: up with every shot, down slowly
    void TakeGripAgain(float How);
    /** The small noises, each when it happens. */
    void Noises();
    bool Noise(const TCHAR* Name, int32 Count, float Volume, float Pitch = 1.f);
    float NoisesAt = 0.f;                       // how far into the reload they've got to
    bool bNoiseAimed = false, bNoiseCarry = false;

    /** Each reload's own hand-held angle and place. */
    FVector ReloadShift = FVector::ZeroVector, ReloadTurn = FVector::ZeroVector;

    // ---- Free aim (Bodycam-style deadzone): the pawn says where in the deadzone the gun points ----
public:
    /** Camera-space pitch/yaw (deg) the gun is pointed off the screen centre. Bullets and the crosshair follow it. */
    void SetFreeAim(const FRotator& InFreeAim) { FreeAimTarget = InFreeAim; }
    FRotator GetFreeAim() const { return FreeAimCurrent; }
private:
    /** The gun's a kilo at the end of two arms: how stiffly they take it to where the mouse says (Hz), and how much it
     *  swings past (damping; 1 = not at all). X from the hip, Y down the sights. */
    UPROPERTY(EditAnywhere, Category = "Gun|FreeAim")
    FVector2D FreeAimHz = FVector2D(3.4f, 4.6f);
    UPROPERTY(EditAnywhere, Category = "Gun|FreeAim")
    FVector2D FreeAimDamping = FVector2D(0.76f, 0.88f);
    /** What it swings round (camera space): between the shoulders from the hip, the eye itself down the sights - so
     *  the sights stay lined up wherever on the screen they're pointed. */
    UPROPERTY(EditAnywhere, Category = "Gun|FreeAim")
    FVector FreeAimPivot = FVector(-7.f, 2.f, -20.f);
    FVector2D FreeAimVel = FVector2D::ZeroVector;
    FRotator FreeAimTarget = FRotator::ZeroRotator;
    FRotator FreeAimCurrent = FRotator::ZeroRotator;

    /** Which way the barrel really points (camera space), before any tucking in. */
    FQuat Barrel = FQuat::Identity;
};
