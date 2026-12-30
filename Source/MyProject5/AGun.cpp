#include "AGun.h"
#include "AHMicComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ABullet.h"
#include "AEnemy.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/SoftObjectPath.h"
#include "Components/SceneComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Misc/PackageName.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Engine/HitResult.h"
#include "GameFramework/Pawn.h"
#include "AHFxComponent.h"
#include "RealismUtils.h"
#include "Components/BoxComponent.h"

#define PATH_GUN_STATIC_MESH TEXT("/Game/Fab/GUN_Pistol_Orange/pistolorange.pistolorange")

static float SafeCooldownFromRate(float FireRate)
{
    return (FireRate > 0.f) ? (1.f / FireRate) : 0.f;
}

AGun::AGun()
{
    PrimaryActorTick.bCanEverTick = true;     // moving parts only (UpdateMechanics)

    MeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MeshComp"));
    RootComponent = MeshComp;

    // Slide / trigger / magazine: empty until a model with separate parts is imported (Glock 21)
    auto MakePart = [this](const TCHAR* Name)
    {
        UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Part->SetupAttachment(MeshComp);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->bCastDynamicShadow = false;
        Part->CastShadow = false;
        return Part;
    };
    SlideComp = MakePart(TEXT("SlideComp"));
    TriggerComp = MakePart(TEXT("TriggerComp"));
    MagComp = MakePart(TEXT("MagComp"));
    Fx = CreateDefaultSubobject<UAHFxComponent>(TEXT("Fx"));

    // The old Fab pistol is optional. A ConstructorHelpers lookup logs an Error on every
    // editor start when it isn't in the project, so check the package exists first.
    if (FPackageName::DoesPackageExist(TEXT("/Game/Fab/GUN_Pistol_Orange/pistolorange")))
    {
        ConstructorHelpers::FObjectFinder<UStaticMesh> GunMeshFinder(PATH_GUN_STATIC_MESH);
        if (GunMeshFinder.Succeeded())
        {
            MeshComp->SetStaticMesh(GunMeshFinder.Object);
        }
    }

    MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    MeshComp->bCastDynamicShadow = false;
    MeshComp->CastShadow = false;

    // Held out at arm's length, BODYCAM-style. (Was 25,4,-8 for the old Mixamo arms; the operator
    // arms are longer and that crushed both hands against the bottom of the screen.)
    MeshComp->SetRelativeLocation(FVector(38.f, 9.f, -11.f));
    MeshComp->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
    MeshComp->SetRelativeScale3D(FVector(0.6f));

    // Muzzle flash light: off until a shot. Warm, short range.
    MuzzleLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("MuzzleLight"));
    MuzzleLight->SetupAttachment(MeshComp);
    MuzzleLight->SetIntensityUnits(ELightUnits::Candelas);
    MuzzleLight->SetIntensity(0.f);
    MuzzleLight->SetLightColor(FLinearColor(1.f, 0.72f, 0.42f));
    MuzzleLight->SetAttenuationRadius(900.f);
    MuzzleLight->SetCastShadows(false);    // a hand's breadth from the skin a shadow map is all scales, and it's one frame: it's put out in front of him instead (Flame)
    MuzzleLight->SetSourceRadius(2.5f);
    MuzzleLight->SetVisibility(false);
    HandsFlash = CreateDefaultSubobject<UPointLightComponent>(TEXT("HandsFlash"));
    HandsFlash->SetupAttachment(MuzzleLight);
    HandsFlash->SetIntensityUnits(ELightUnits::Candelas);
    HandsFlash->LightingChannels.bChannel0 = false;
    HandsFlash->LightingChannels.bChannel1 = true;
    HandsFlash->SetIntensity(0.f);
    HandsFlash->SetLightColor(FLinearColor(1.f, 0.72f, 0.42f));
    HandsFlash->SetAttenuationRadius(160.f);
    HandsFlash->SetCastShadows(false);
    HandsFlash->SetSourceRadius(4.f);
    HandsFlash->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sheet(TEXT("/Engine/BasicShapes/Plane.Plane"));
    for (int32 i = 0; i < 3; ++i)
    {
        UStaticMeshComponent* One = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Flame%d"), i));
        One->SetupAttachment(MeshComp);
        if (Sheet.Succeeded()) One->SetStaticMesh(Sheet.Object);
        One->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        One->SetCastShadow(false);
        One->SetVisibility(false);
        One->SetAffectDynamicIndirectLighting(false);
        Flames.Add(One);
    }

    BulletClass = ABullet::StaticClass();

    FireSound    = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Generated/Audio/SW_Gun_Shot.SW_Gun_Shot")));
    DryFireSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Generated/Audio/SW_Gun_DryFire.SW_Gun_DryFire")));
    ReloadSound  = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Generated/Audio/SW_Gun_Reload.SW_Gun_Reload")));
}

void AGun::PlayGunSound(const TSoftObjectPtr<USoundBase>& Sound, float Volume, float PitchJitter, float Pitch)
{
    if (USoundBase* S = AHRealism::Best(Sound))
    {
        const float FinalPitch = Pitch * (1.f + FMath::FRandRange(-PitchJitter, PitchJitter));
        AHRealism::PlayOwn(this, S, GetActorLocation(), Volume, FinalPitch, 6000.f);
    }
}

void AGun::BeginPlay()
{
    Super::BeginPlay();
    if (Kind != EAHGun::Pistol) SetUpModel();

    // Visual mesh, best available first. None of these are hard dependencies: whichever
    // is imported wins, otherwise the constructor's mesh and offsets stay as they are.
    auto LoadOptionalMesh = [](const TCHAR* PackageName, const TCHAR* ObjectPath) -> UStaticMesh*
    {
        // Check first so a missing asset doesn't log a load error every Play.
        return FPackageName::DoesPackageExist(PackageName)
            ? Cast<UStaticMesh>(FSoftObjectPath(ObjectPath).TryLoad())
            : nullptr;
    };

    // 0. Glock 21 in parts (Tools/prepare_glock21_blender.py -> Tools/import_glock21_ue59.py): frame + slide +
    //    trigger + magazine, real size (205 mm), all numbers measured by that script (g21_report.json).
    //    Grip: 2.8 cm wide x 5.4 cm deep, raked 22 deg; pivot puts the grip axis at middle-finger height
    //    (1 cm under the trigger guard) on GripOffset; sights 1.8 cm above the bore.
    UStaticMesh* G21Frame = Kind != EAHGun::Pistol ? nullptr : LoadOptionalMesh(
            TEXT("/Game/AnomalyHunter/Weapons/Glock21/SM_AH_G21_Frame"),
            TEXT("/Game/AnomalyHunter/Weapons/Glock21/SM_AH_G21_Frame.SM_AH_G21_Frame"));
    if (G21Frame)
    {
        MeshComp->SetStaticMesh(G21Frame);
        MeshComp->SetRelativeLocation(FVector(42.f, 3.5f, -10.f));
        MeshComp->SetRelativeRotation(FRotator::ZeroRotator);
        MeshComp->SetRelativeScale3D(FVector::OneVector);
        SlideComp->SetStaticMesh(LoadOptionalMesh(TEXT("/Game/AnomalyHunter/Weapons/Glock21/SM_AH_G21_Slide"),
            TEXT("/Game/AnomalyHunter/Weapons/Glock21/SM_AH_G21_Slide.SM_AH_G21_Slide")));
        TriggerComp->SetStaticMesh(LoadOptionalMesh(TEXT("/Game/AnomalyHunter/Weapons/Glock21/SM_AH_G21_Trigger"),
            TEXT("/Game/AnomalyHunter/Weapons/Glock21/SM_AH_G21_Trigger.SM_AH_G21_Trigger")));
        MagComp->SetStaticMesh(LoadOptionalMesh(TEXT("/Game/AnomalyHunter/Weapons/Glock21/SM_AH_G21_Mag"),
            TEXT("/Game/AnomalyHunter/Weapons/Glock21/SM_AH_G21_Mag.SM_AH_G21_Mag")));
        TriggerRestLocation = FVector(2.285f, 0.f, -2.95f);   // trigger pivot (its mesh origin)
        TriggerComp->SetRelativeLocation(TriggerRestLocation);
        MagRestLocation = FVector::ZeroVector;
        bHasMechParts = SlideComp->GetStaticMesh() != nullptr;

        GripOffset = FVector(-3.f, 0.f, -7.f);
        GripAxis = FVector(0.37f, 0.f, 0.929f);
        GripRadiusCm = 1.39f;   // mesh slices: 2.78 wide x 5.5 deep, a rounded rectangle (exponent ~4.5)
        GripDepthCm = 2.75f;
        SectionExponent = 4.5f;
        TriggerFaceOffset = FVector(0.971f, 0.f, -4.375f);
        bHasTriggerFace = true;
        // Support hand: palm heel on the exposed left panel, fingers clamped over the firing fingers
        // (firing fist ~1.8 cm thick round the front strap), index tight under the trigger guard
        SupportHandOffset = FVector(1.f, -0.6f, -1.5f);
        SupportGripRadiusCm = 2.3f;
        SupportGripDepthCm = 4.2f;
        SupportAxisTiltDeg = 15.f;
        SlideTravelCm = 3.26f;
        MuzzleOffsetLocal = FVector(12.59f, 0.f, -0.47f);
        AimLocation = FVector(32.f, 0.f, -1.54f);   // the line over both sights (1.64 at the back, 1.32 at the front, 16 apart) on the eye line
        SightTiltDeg = 1.15f;
        UE_LOG(LogTemp, Log, TEXT("AGun: Glock 21 (frame/slide/trigger/mag) loaded."));
    }
    else if (Kind != EAHGun::Pistol) {}
    // 1. Meshy pistol (Tools/prepare_meshy_weapons_blender.py -> Tools/import_meshy_weapons_ue58.py).
    //    18.7 cm, pivot placed so the grip centre is at GripOffset; numbers measured by that script.
    else if (UStaticMesh* MeshyPistol = LoadOptionalMesh(
            TEXT("/Game/Generated/Weapons/SM_AH_Pistol"),
            TEXT("/Game/Generated/Weapons/SM_AH_Pistol.SM_AH_Pistol")))
    {
        MeshComp->SetStaticMesh(MeshyPistol);
        MeshComp->SetRelativeLocation(FVector(38.f, 9.f, -11.f));
        MeshComp->SetRelativeRotation(FRotator::ZeroRotator);
        MeshComp->SetRelativeScale3D(FVector::OneVector);

        GripOffset = FVector(-3.f, 0.f, -7.f);
        GripAxis = FVector(0.35f, 0.f, 0.94f);
        // thumbs-forward two-hand grip: the support fist closes round the FRONT of the firing fist
        // (centred just ahead of / left of the grip, palm heel on the exposed left grip panel)
        SupportHandOffset = FVector(1.f, -1.2f, -1.5f);
        SupportGripRadiusCm = 2.8f;
        GripRadiusCm = 1.6f;
        MuzzleOffsetLocal = FVector(11.86f, 0.f, -0.84f);
        AimLocation = FVector(30.f, 0.f, -2.6f);   // bore 0.84 below the pivot, sights ~2.4 above the bore

        UE_LOG(LogTemp, Log, TEXT("AGun: Meshy pistol mesh loaded."));
    }
    // 2. Procedural service pistol (Tools/build_pistol_blender.py -> Tools/import_pistol_ue58.py).
    //    Unreal cm, +X out of the muzzle, +Y right, +Z up; pivot placed so the grip centre is
    //    at GripOffset below. All numbers here come from that script.
    else if (UStaticMesh* Pistol = LoadOptionalMesh(
            TEXT("/Game/Generated/Weapons/SM_AH_ServicePistol"),
            TEXT("/Game/Generated/Weapons/SM_AH_ServicePistol.SM_AH_ServicePistol")))
    {
        MeshComp->SetStaticMesh(Pistol);
        MeshComp->SetRelativeLocation(FVector(38.f, 9.f, -11.f));
        MeshComp->SetRelativeRotation(FRotator::ZeroRotator);
        MeshComp->SetRelativeScale3D(FVector::OneVector);

        GripOffset = FVector(-3.f, 0.f, -7.f);           // centre of the grip
        GripAxis = FVector(0.33f, 0.f, 0.94f);           // up the raked grip towards the slide
        SupportHandOffset = FVector(1.f, -1.2f, -1.5f);  // support fist closes round the firing fist
        SupportGripRadiusCm = 2.8f;
        GripRadiusCm = 1.6f;
        MuzzleOffsetLocal = FVector(14.42f, 0.f, 0.3f);  // bore exit
        AimLocation = FVector(30.f, 0.f, -3.6f);

        UE_LOG(LogTemp, Log, TEXT("AGun: service pistol mesh loaded."));
    }
    // 3. Operator field sidearm prop (Tools/import_operator_sidearm_ue58.py).
    else if (UStaticMesh* SidearmVisual = LoadOptionalMesh(
            TEXT("/Game/Generated/Operator/Props/SM_AH_FieldSidearm"),
            TEXT("/Game/Generated/Operator/Props/SM_AH_FieldSidearm.SM_AH_FieldSidearm")))
    {
        MeshComp->SetStaticMesh(SidearmVisual);

        // Modelled in Unreal centimetres: +X forwards, +Y right, +Z up.
        // Unlike the previous asset, it needs no 90-degree mesh correction.
        MeshComp->SetRelativeLocation(FVector(38.f, 9.f, -11.f));
        MeshComp->SetRelativeRotation(FRotator::ZeroRotator);
        MeshComp->SetRelativeScale3D(FVector::OneVector);

        // Separate primary and support grips placed on the model itself.
        // The original hands were only ~3 cm apart, causing overlap.
        GripOffset = FVector(-5.f, 0.f, -10.f);
        SupportHandOffset = FVector(21.f, -9.f, 1.f);
        GripAxis = FVector::UpVector;
        GripRadiusCm = 1.8f;
        SupportGripRadiusCm = 1.8f;                      // its support hand holds a separate foregrip
        MuzzleOffsetLocal = FVector(42.6f, 0.f, 1.f);    // its barrel tip
        AimLocation = FVector(24.f, 0.f, -4.f);

        UE_LOG(LogTemp, Log, TEXT("AGun: optional operator sidearm visual loaded."));
    }
    // 4. Otherwise: the old Fab pistol from the constructor, if it's in the project.

    // Optional material override (only when that asset exists - no load warnings otherwise)
    if (Kind == EAHGun::Pistol && MeshComp && !PistolMaterialOverride.IsNull()
        && FPackageName::DoesPackageExist(PistolMaterialOverride.ToSoftObjectPath().GetLongPackageName()))
    {
        if (UMaterialInterface* Override = PistolMaterialOverride.LoadSynchronous())
        {
            for (int32 Slot = 0; Slot < MeshComp->GetNumMaterials(); ++Slot)
            {
                MeshComp->SetMaterial(Slot, Override);
            }
        }
    }

    // Flash sits just in front of whichever muzzle we ended up with
    if (MuzzleLight && MeshComp)
    {
        if (MeshComp->DoesSocketExist(MuzzleSocketName))
        {
            MuzzleLight->AttachToComponent(MeshComp, FAttachmentTransformRules::SnapToTargetNotIncludingScale, MuzzleSocketName);
        }
        else
        {
            MuzzleLight->SetRelativeLocation(MuzzleOffsetLocal + FVector(12.f, 0.f, 0.f));
        }
    }
    UMaterialInterface* Fire = FPackageName::DoesPackageExist(TEXT("/Game/Generated/PostProcess/M_AH_MuzzleFlame"))
        ? Cast<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Generated/PostProcess/M_AH_MuzzleFlame.M_AH_MuzzleFlame")).TryLoad()) : nullptr;
    for (int32 i = 0; i < Flames.Num() && i < 3; ++i)
    {
        FlameLooks[i] = Fire ? UMaterialInstanceDynamic::Create(Fire, this) : nullptr;
        if (FlameLooks[i])
        {
            FlameLooks[i]->SetScalarParameterValue(TEXT("Facing"), i == 2 ? 1.f : 0.f);
            Flames[i]->SetMaterial(0, FlameLooks[i]);
        }
    }
    SightDots();
}

bool AGun::IsFlashing() const
{
    return MuzzleFlashTimeLeft > 0.f || (GetWorld() && GetWorld()->GetTimeSeconds() - LastShotTime < 0.06f);
}

void AGun::Flame()
{
    // Most of it burns inside the barrel. What's left is a ball a hand's width across with a few tongues in it; some shots show nothing.
    const float Big = GetSpec().Flash;
    const float Size = FMath::FRand() < 0.12f / Big ? 0.f : FMath::FRandRange(0.55f, 1.15f) * FMath::Sqrt(Big);
    if (MuzzleLight)
    {
        MuzzleLight->SetVisibility(true);
        // out where the gas is, or half way to whatever's in front of it
        const FTransform& Gun = MeshComp->GetComponentTransform();
        const FVector From = Gun.TransformPosition(MuzzleOffsetLocal), Way = Gun.TransformVectorNoScale(FVector::ForwardVector).GetSafeNormal();
        FCollisionQueryParams Params(SCENE_QUERY_STAT(FlashRoom), false, this);
        if (const AActor* Holder = GetAttachParentActor()) Params.AddIgnoredActor(Holder);
        FHitResult Near;
        const float Out = GetWorld()->LineTraceSingleByChannel(Near, From, From + Way * 110.f, ECC_Visibility, Params) ? 0.5f * Near.Distance : 55.f;
        MuzzleLight->SetWorldLocation(From + Way * FMath::Max(Out, 6.f));
        MuzzleFlashPeak = MuzzleFlashIntensity * (0.35f + 0.75f * Size) * FMath::Sqrt(Big);
        MuzzleLight->SetIntensity(MuzzleFlashPeak);
        HandsFlash->SetVisibility(true);
        HandsFlash->SetIntensity(0.18f * MuzzleFlashPeak);
    }
    if (Size <= 0.f || !FlameLooks[0])
    {
        return;
    }
    FlameLeft = 0.042f;            // two frames of a camera, or half of them are never seen
    const float Turn = FMath::FRandRange(0.f, 360.f);
    for (int32 i = 0; i < Flames.Num() && i < 3; ++i)
    {
        // the one facing him has to come out past the slide, or he never sees it: a real one's as wide as a fist
        const float Long = (i == 2 ? 21.f : 17.f) * Size * FMath::FRandRange(0.85f, 1.2f), Wide = (i == 2 ? 21.f + 6.f * AimAlpha : 9.f) * Size * FMath::FRandRange(0.85f, 1.2f);
        const FQuat Q = i == 2 ? FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Turn)) * FRotator(-90.f, 0.f, 0.f).Quaternion()
            : FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Turn + 90.f * i));
        Flames[i]->SetRelativeLocationAndRotation(MuzzleOffsetLocal + FVector(0.f, GetSpec().Barrels * (AmmoInMag > 0 || bRoundChambered ? 1.f : -1.f), 0.f) + FVector(i == 2 ? 1.5f : 0.5f * Long - 0.3f, 0.f, 0.f), Q);
        const FVector Whole = MeshComp->GetComponentScale();
        Flames[i]->SetWorldScale3D(FVector(Long * 0.01f, Wide * 0.01f, 0.01f) * FMath::Sign(Whole.X));
        FlameLooks[i]->SetScalarParameterValue(TEXT("Seed"), FMath::FRandRange(0.f, 50.f));
        FlameLooks[i]->SetScalarParameterValue(TEXT("Power"), FMath::FRandRange(0.7f, 1.2f));
        Flames[i]->SetVisibility(true);
    }
}

int32 AGun::GetReserveAmmo() const
{
    int32 Total = LooseLeft;
    for (const int32 Rounds : SpareMags)
    {
        Total += Rounds;
    }
    return Total;
}

int32 AGun::AddLoose(int32 Many)
{
    const int32 Took = FMath::Clamp(GetSpec().MostSpare - LooseLeft, 0, FMath::Max(0, Many));
    LooseLeft += Took;
    if (!bReloading) SideLeft = FMath::Min(AHGuns::SideShells, LooseLeft);
    return Took;
}

bool AGun::AddSpareMag(int32 Rounds)
{
    if (GetSpec().bLoose) return AddLoose(Rounds) > 0;
    if (!CanAddSpareMag() || Rounds <= 0)
    {
        return false;
    }
    SpareMags.Add(FMath::Min(Rounds, MagSize));
    return true;
}

void AGun::Refill(int32 InMag, bool bRound, const TArray<int32>& Spare)
{
    AmmoInMag = FMath::Clamp(InMag, 0, MagSize);
    bRoundChambered = bRound;
    SpareMags = Spare;
    if (SpareMags.Num() > MaxSpareMags) SpareMags.SetNum(MaxSpareMags);
}

void AGun::SetHandling(float InAimAlpha, float InMove01, bool bInAir, float InFatigue01, bool bInCrouched)
{
    AimAlpha = FMath::Clamp(InAimAlpha, 0.f, 1.f);
    Move01 = FMath::Clamp(InMove01, 0.f, 1.f);
    bAirborne = bInAir;
    Fatigue01 = FMath::Clamp(InFatigue01, 0.f, 1.f);
    bCrouched = bInCrouched;

    // Accuracy right now. Steadier crouched; worst in the air or at a run.
    const UWorld* W = GetWorld();
    const float Dt = W ? W->GetDeltaSeconds() : 0.016f;
    FollowUpSpread = FMath::FInterpTo(FollowUpSpread, 0.f, Dt, 3.f);
    float Spread = FMath::Lerp(HipSpreadDeg, AimSpreadDeg, AimAlpha);
    Spread += MoveSpreadDeg * Move01 * FMath::Lerp(1.f, 0.6f, AimAlpha);
    Spread += Fatigue01 * FatigueSpreadDeg;
    Spread += FollowUpSpread;
    if (bAirborne) Spread += AirSpreadDeg;
    if (bCrouched) Spread *= 0.8f;
    CurrentSpreadDeg = Spread;
}

bool AGun::GetMuzzleTransform(FVector& OutLoc, FRotator& OutRot) const
{
    if (MeshComp && MeshComp->DoesSocketExist(MuzzleSocketName))
    {
        const FTransform S = MeshComp->GetSocketTransform(MuzzleSocketName, ERelativeTransformSpace::RTS_World);
        OutLoc = S.GetLocation();
        OutRot = S.Rotator();
        return true;
    }

    if (MeshComp)
    {
        const FTransform T = MeshComp->GetComponentTransform();
        // (two barrels: the right one first)
        OutLoc = T.TransformPosition(MuzzleOffsetLocal + FVector(0.f, GetSpec().Barrels * (bRoundChambered && AmmoInMag > 0 ? 1.f : -1.f), 0.f));
        OutRot = T.Rotator();
        return true;
    }
    return false;
}

bool AGun::Fire(const FVector& EyeLocation, const FRotator& /*EyeRotation*/, AController* /*InstigatorController*/, APawn* OwningPawn)
{
    if (bReloading)
    {
        bStopLoading = true;        // (one at a time: that's enough of them)
        return false;
    }
    if (MeshComp && !MeshComp->IsVisible()) return false; // holstered

    UWorld* W = GetWorld();
    if (!W) return false;

    const float Now = W->GetTimeSeconds();
    const float Cooldown = SafeCooldownFromRate(FireRate);
    if ((Now - LastFireTime) < Cooldown)
        return false;
    const FAHGunSpec& Is = GetSpec();

    if (!bRoundChambered)
    {
        LastFireTime = Now;                 // rate-limit the click too
        if (!Noise(TEXT("SW_Gun_Dry"), 4, 0.8f)) PlayGunSound(DryFireSound, 0.8f);
        AEnemy::ReportNoise(this, GetActorLocation(), DryFireNoiseRange, OwningPawn);
        StartReload();
        return false;
    }

    FVector MuzzleWorldLoc;
    FRotator MuzzleWorldRot;
    if (!GetMuzzleTransform(MuzzleWorldLoc, MuzzleWorldRot)) return false;
    const FVector Down = GetBarrelDirection();
    const FVector SpawnLoc = MuzzleWorldLoc + Down * 12.f;

    // Fail closed before ammo, FX, noise or recoil. Recheck now, not just last frame's flag.
    // The eye->muzzle path catches a muzzle already beyond a thin wall; the second sweep
    // protects the existing 12 cm projectile spawn offset from jumping through geometry.
    if (bWeaponObstructed || (EquippedCamera && IsPoseObstructed(UnobstructedRelativeTransform)) ||
        IsClearanceBlocked(EyeLocation, MuzzleWorldLoc, OwningPawn) ||
        IsClearanceBlocked(MuzzleWorldLoc, SpawnLoc, OwningPawn))
    {
        return false;
    }

    // Preserve chamber/magazine mechanics for an accepted shot.
    bRoundChambered = AmmoInMag > 0;
    AmmoInMag = FMath::Max(0, AmmoInMag - 1);
    LastFireTime = Now;
    if (!bRoundChambered)
    {
        bSlideLocked = Is.Action == EAHAction::Slide;        // last round: the follower pushes the slide stop up, slide stays open
    }
    {
        UAHMicComponent* Mic = OwningPawn ? OwningPawn->FindComponentByClass<UAHMicComponent>() : nullptr;
        if (!Mic || !Mic->Shot(Kind)) PlayGunSound(FireSound, 1.f, 0.04f);
    }
    Strain = FMath::Min(1.f, Strain + Is.Tires);
    bHullIn = Is.Action != EAHAction::Slide;
    CylinderTo += 60.f;
    Wanted = Now;
    AHRealism::DullHearing(this, FMath::Min(1.f, 0.75f * FMath::Sqrt(Is.Kick.Momentum / 4.3f)));   // indoors, with nothing in his ears
    if (Is.Action == EAHAction::Slide) EjectCasing();

    // Everything within ~45 m hears that (half that through walls).
    AEnemy::ReportNoise(this, MuzzleWorldLoc, GunshotNoiseRange, OwningPawn);
    // thirteen a second, hard on and hard off, and the picture never finishes drawing one before the next: a burst glows from shot to shot
    MuzzleFlashLasts = MuzzleFlashDuration * (GetSpec().bAuto ? 2.7f : 1.f);
    MuzzleFlashTimeLeft = MuzzleFlashLasts;
    Flame();

    // Crosshair/bullet alignment fix: bullets travel towards the SAME point the
    // crosshair is projected from, so the two can never disagree. Then the accuracy cone.
    const FVector AimPoint = GetMuzzleAimPoint(8000.f);
    FVector BulletDir = (AimPoint - SpawnLoc).GetSafeNormal(UE_SMALL_NUMBER, Down);
    BulletDir = FMath::VRandCone(BulletDir, FMath::DegreesToRadians(FMath::Max(CurrentSpreadDeg, 0.01f)));

    FActorSpawnParameters Params;
    Params.Owner = this;
    Params.Instigator = OwningPawn;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for (int32 i = 0; BulletClass && i < FMath::Max(1, Is.Pellets); ++i)
    {
        // (shot spreads: most of it near the middle)
        const FVector Way = Is.Scatter > 0.f ? FMath::VRandCone(BulletDir, FMath::DegreesToRadians(Is.Scatter) * FMath::Sqrt(FMath::FRand())) : BulletDir;
        if (ABullet* Bullet = W->SpawnActor<ABullet>(BulletClass, SpawnLoc, Way.Rotation(), Params))
        {
            Bullet->Init(Way * MuzzleVelocity * (Is.Pellets > 1 ? FMath::FRandRange(0.93f, 1.03f) : 1.f), Damage);
        }
    }

    // Recoil: quick follow-ups stack, a proper aimed stance tames it, being out of breath doesn't help.
    const bool bFollowUp = (Now - LastShotTime) < RecoilStackWindow;
    RecoilStack = bFollowUp ? FMath::Min(RecoilStack + RecoilStackPerShot, RecoilStackMax) : 1.f;
    LastShotTime = Now;
    const float Scale = RecoilStack
        * FMath::Lerp(1.f, AimRecoilScale, AimAlpha)
        * (bCrouched ? 0.85f : 1.f)
        * (1.f + 0.3f * Fatigue01)
        * (1.f + 0.2f * Move01) * (bAirborne ? 1.25f : 1.f)
        * (bOneHanded ? 1.55f : 1.f);
    LastShotScale = Scale;
    LastShotRecoilPitch = RecoilPitch * Scale * FMath::FRandRange(0.9f, 1.1f);
    // No two leave the hands alike: how hard he had hold of it, how quick he was to bring it back, and tired hands are all over the place
    const float Loose = 1.f + 0.7f * Fatigue01;
    ThisKick = FVector2D(1.f + FMath::FRandRange(-0.13f, 0.13f) * Loose, 1.f + FMath::FRandRange(-0.28f, 0.18f) * Loose);
    KickBack(Scale * (1.f + FMath::FRandRange(-0.17f, 0.19f) * Loose));
    if (Fx && bMuzzleSmoke)
    {
        // burning powder leaves the muzzle fast and stalls within ~20 cm; a lazier wisp comes out of the port
        const FVector Fwd = Down;
        const FVector Inherit = OwningPawn ? OwningPawn->GetVelocity() : FVector::ZeroVector;
        for (int32 i = 0; i < 3; ++i)
        {
            Fx->Puff(MuzzleWorldLoc + Fwd * (2.f + 3.f * i), Inherit + Fwd * FMath::FRandRange(180.f, 420.f) + FMath::VRand() * 25.f,
                FMath::FRandRange(3.f, 5.f), FMath::FRandRange(16.f, 26.f), FMath::FRandRange(0.7f, 1.3f), 0.32f,
                FLinearColor(0.62f, 0.6f, 0.57f));
        }
        if (EquippedCamera)
        {
            const FQuat SwayQ = CurrentRelativeTransform.GetRotation() * BaseRelativeTransform.GetRotation().Inverse();
            const FTransform& CamT = EquippedCamera->GetComponentTransform();
            const FVector Port = CamT.TransformPosition(CurrentRelativeTransform.GetLocation() + SwayQ.RotateVector(EjectionPortOffset));
            Fx->Puff(Port, Inherit + FVector(0.f, 0.f, 25.f) + FMath::VRand() * 8.f, 1.5f, 7.f, 1.1f, 0.22f, FLinearColor(0.6f, 0.6f, 0.58f));
        }
    }
    LastShotRecoilYaw = (RecoilRightBias + FMath::FRandRange(-RecoilYaw, RecoilYaw)) * Scale;
    FollowUpSpread = FMath::Min(FollowUpSpread + FollowUpSpreadDeg, FollowUpSpreadDeg * 4.f);

    HoldLeft = FMath::Max(HoldLeft, 0.7f);
    bHoldWasBusy = true;

    return true;
}

void AGun::KickBack(float Scale)
{
    const FAHGunKick& K = GetSpec().Kick;
    // Turned about the wrists (or the butt) by a force that isn't in line with them
    const float Turn = FMath::RadiansToDegrees(K.Momentum * K.BoreAbove / FMath::Max(K.Inertia, 0.001f)) * K.Held * Scale;     // deg/s
    // ...and shoved back into whoever's behind it: hands and forearms, or half of him if it's in the shoulder
    const float Shove = 100.f * K.Momentum / (K.MassKg + FMath::Lerp(1.25f, 3.6f, K.Shoulder)) * Scale;                       // cm/s
    const float SideTurn = ((K.Right + FMath::FRandRange(-K.Side, K.Side)) * 0.35f + FMath::FRandRange(-0.20f, 0.20f)) * Turn;
    const float Lean = FMath::FRandRange(-0.10f, 0.30f) * Turn;                                                               // it twists in the grip
    auto Blow = [&](float At, float Lasts, float Of)
    {
        FBlow B;
        B.In = At;
        B.Left = Lasts;
        B.Turn = FVector(Turn, SideTurn, Lean) * (Of / Lasts);
        B.Push = FVector(-Shove, FMath::FRandRange(-0.12f, 0.12f) * Shove, 0.16f * Shove) * (Of / Lasts);
        Blows.Add(B);
    };
    if (K.Cycle > 0.f)
    {
        const float Late = FMath::FRandRange(0.90f, 1.24f);         // no two rounds cycle it in the same time: ten or fifteen thousandths either way
        Blow(0.f, 0.005f, 0.22f);                               // the bullet goes
        Blow(0.34f * K.Cycle * Late, 0.006f, 0.78f);            // the slide's run out of room
        Blow(K.Cycle * Late, 0.006f, -0.24f);                   // and it's home: the nose goes down
    }
    else
    {
        Blow(FMath::FRandRange(0.f, 0.006f), FMath::FRandRange(0.006f, 0.011f), 1.f);                                 // nothing to soften it
    }
}

void AGun::EjectCasing()
{
    UWorld* W = GetWorld();
    if (!bEjectCasings || !W || !EquippedCamera || MaxCasings <= 0)
    {
        return;
    }
    UStaticMeshComponent* Case = nullptr;
    if (Casings.Num() < MaxCasings)
    {
        // a real one: rim, groove, a mouth you can see into (Tools/build_guns_blender.py Case). If it's not there, a cylinder the same size
        UStaticMesh* Brass = FPackageName::DoesPackageExist(TEXT("/Game/AnomalyHunter/Weapons/Guns/SM_AH_Case_Case")) ? LoadObject<UStaticMesh>(nullptr, TEXT("/Game/AnomalyHunter/Weapons/Guns/SM_AH_Case_Case.SM_AH_Case_Case")) : nullptr;
        UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
        if (!Cyl)
        {
            return;
        }
        Case = NewObject<UStaticMeshComponent>(this);
        Case->SetStaticMesh(Cyl);
        Case->SetUsingAbsoluteLocation(true);
        Case->SetUsingAbsoluteRotation(true);
        Case->SetUsingAbsoluteScale(true);
        Case->SetWorldScale3D(FVector(0.012f, 0.012f, 0.0228f));   // 100 cm basic cylinder -> 12 x 23 mm
        Case->SetCollisionProfileName(TEXT("PhysicsActor"));
        Case->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
        Case->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
        Case->BodyInstance.bUseCCD = true;
        Case->BodyInstance.SetMassOverride(0.012f);
        Case->SetLinearDamping(0.05f);
        Case->SetAngularDamping(0.4f);
        Case->CastShadow = false;
        if (UMaterialInterface* Base = Brass ? nullptr : LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
        {
            UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, Case);
            MID->SetVectorParameterValue(TEXT("Color"), CasingColor);
            Case->SetMaterial(0, MID);
        }
        Case->RegisterComponent();
        if (Brass)
        {
            // the cylinder does the bouncing, this is what you see
            UStaticMeshComponent* Vis = NewObject<UStaticMeshComponent>(this);
            Vis->SetStaticMesh(Brass);
            Vis->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Vis->SetCastShadow(false);
            Vis->SetupAttachment(Case);
            Vis->SetUsingAbsoluteScale(true);
            Vis->SetWorldScale3D(FVector::OneVector);
            Vis->RegisterComponent();
            Case->SetVisibility(false, false);
        }
        Casings.Add(Case);
    }
    else
    {
        Case = Casings[NextCasing % Casings.Num()];
        NextCasing = (NextCasing + 1) % Casings.Num();
    }
    if (!Case)
    {
        return;
    }

    const FQuat SwayDelta = CurrentRelativeTransform.GetRotation() * BaseRelativeTransform.GetRotation().Inverse();
    const FTransform& Cam = EquippedCamera->GetComponentTransform();
    const FQuat GunRot = Cam.GetRotation() * SwayDelta;
    const FVector Port = Cam.TransformPosition(CurrentRelativeTransform.GetLocation() + SwayDelta.RotateVector(EjectionPortOffset));
    const FVector Dir = GunRot.RotateVector(FMath::VRandCone(EjectionDirection.GetSafeNormal(), FMath::DegreesToRadians(12.f)));
    // the case leaves lying across the bore (its axis along the gun's Y), mouth forward-ish
    const FQuat CaseRot = GunRot * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(90.f));

    Case->SetSimulatePhysics(false);
    Case->SetWorldLocationAndRotation(Port, CaseRot, false, nullptr, ETeleportType::TeleportPhysics);
    Case->SetVisibility(true);
    Case->SetSimulatePhysics(true);
    const FVector Inherit = GetOwner() ? GetOwner()->GetVelocity() : (GetAttachParentActor() ? GetAttachParentActor()->GetVelocity() : FVector::ZeroVector);
    Case->SetPhysicsLinearVelocity(Dir * EjectionSpeed * FMath::FRandRange(0.85f, 1.15f) + Inherit);
    Case->SetPhysicsAngularVelocityInRadians(GunRot.RotateVector(FVector(FMath::FRandRange(-8.f, 8.f), FMath::FRandRange(-4.f, 4.f), FMath::FRandRange(15.f, 30.f))));
}

float AGun::GetReloadProgress() const
{
    const UWorld* World = GetWorld();
    if (!bReloading || !World) return 0.f;
    const FTimerManager& Timers = World->GetTimerManager();
    const float Elapsed = Timers.GetTimerElapsed(TimerHandle_Reload);
    const float D0 = ReloadCleanDuration;
    if (D0 <= UE_SMALL_NUMBER || Elapsed < 0.f)
    {
        return 0.f;
    }
    // Choreography phase. A fumble is a hitch while the mag goes into the well: it stops short, comes back a
    // little and goes in again; the rest of the reload then carries on where it left off.
    const float F = ReloadFumbleDuration;
    const float HitchAt = 0.69f * D0;
    if (F <= 0.f || Elapsed <= HitchAt)
    {
        return FMath::Clamp(Elapsed / D0, 0.f, 1.f);
    }
    if (Elapsed < HitchAt + F)
    {
        const float U = (Elapsed - HitchAt) / F;
        // back off (first 40%), hover/jiggle, push in again
        const float Back = FMath::Sin(UE_PI * FMath::Clamp(U / 0.85f, 0.f, 1.f));
        const float Jiggle = 0.006f * FMath::Sin(U * 2.f * UE_PI * 4.f) * Back;
        return FMath::Clamp(0.69f - ReloadFumbleDepth * Back + Jiggle, 0.f, 1.f);
    }
    return FMath::Clamp((Elapsed - F) / D0, 0.f, 1.f);
}

bool AGun::IsReloadFumbling() const
{
    const UWorld* World = GetWorld();
    if (!bReloading || !World || ReloadFumbleDuration <= 0.f) return false;
    const float Elapsed = World->GetTimerManager().GetTimerElapsed(TimerHandle_Reload);
    return Elapsed > 0.69f * ReloadCleanDuration && Elapsed < 0.69f * ReloadCleanDuration + ReloadFumbleDuration;
}

void AGun::StartReload()
{
    if (bReloading || !GetWorld()) return;
    if (GetSpec().bLoose)
    {
        // by hand: is there room, and is there anything to put in it?
        if (LooseLeft <= 0 || GetAmmoInMag() >= GetSpec().Holds + (GetSpec().Action == EAHAction::Pump && bRoundChambered ? 1 : 0)) return;
        bReloading = true;
        bEmptyReload = !bRoundChambered;
        bFirstIn = !bClosing;
        bClosing = bStopLoading = bLetGo = false;
        WorkP = NoisesAt = 0.f;
        ReloadCleanDuration = GetSpec().Reload * (bFirstIn && GetSpec().Action == EAHAction::Pump ? 1.45f : 1.f) * FMath::FRandRange(1.f - ReloadSpeedJitter, 1.f + ReloadSpeedJitter) * (1.f + ReloadStressSlowdown * Fatigue01);
        ReloadFumbleDuration = 0.f;
        if (bFirstIn) { Noise(TEXT("SW_Gun_Handle"), 8, 0.7f); ReloadShift = FVector::ZeroVector; ReloadTurn = FVector(FMath::FRandRange(-4.f, 4.f), FMath::FRandRange(-4.f, 4.f), FMath::FRandRange(-6.f, 6.f)); }
        AEnemy::ReportNoise(this, GetActorLocation(), ReloadNoiseRange, GetOwner());
        GetWorld()->GetTimerManager().SetTimer(TimerHandle_Reload, this, &AGun::FinishReload, ReloadCleanDuration, false);
        return;
    }

    // Anything worth loading? (A mag with more rounds than the one in the gun.)
    int32 Best = INDEX_NONE;
    for (int32 i = 0; i < SpareMags.Num(); ++i)
    {
        if (SpareMags[i] > 0 && (Best == INDEX_NONE || SpareMags[i] > SpareMags[Best]))
        {
            Best = i;
        }
    }
    if (Best == INDEX_NONE) return;
    if (SpareMags[Best] <= AmmoInMag && bRoundChambered) return;   // already as full as it gets

    bReloading = true;
    bLetGo = false;
    bEmptyReload = !bRoundChambered;
    // Every reload is a little different; stress makes it slower and sometimes the mag misses the well
    const float Base = bEmptyReload ? EmptyReloadTime : ReloadTime;
    const float Speed = FMath::FRandRange(1.f - ReloadSpeedJitter, 1.f + ReloadSpeedJitter);
    ReloadCleanDuration = Base / Speed * (1.f + ReloadStressSlowdown * Fatigue01);
    const float FumbleP = FMath::Lerp(ReloadFumbleChance, ReloadFumbleChanceStressed, Fatigue01);
    ReloadFumbleDuration = FMath::FRand() < FumbleP ? ReloadFumbleSeconds * FMath::FRandRange(0.8f, 1.3f) : 0.f;
    ReloadFumbleDepth = FMath::FRandRange(0.025f, 0.05f);
    ReloadShift = FVector(FMath::FRandRange(-2.f, 1.5f), FMath::FRandRange(-2.f, 2.f), FMath::FRandRange(-1.5f, 2.f));
    ReloadTurn = FVector(FMath::FRandRange(-5.f, 5.f), FMath::FRandRange(-6.f, 6.f), FMath::FRandRange(-9.f, 7.f));
    // An empty reload ends with the slide being released, so it takes longer (sound stretched to match)
    NoisesAt = 0.f;
    if (!Noise(TEXT("SW_Gun_Handle"), 8, 0.7f)) PlayGunSound(ReloadSound, 0.9f, 0.f, (bEmptyReload ? 0.85f : 1.05f) * Base / ReloadCleanDuration);
    AEnemy::ReportNoise(this, GetActorLocation(), ReloadNoiseRange, GetOwner());
    GetWorld()->GetTimerManager().SetTimer(TimerHandle_Reload, this, &AGun::FinishReload,
        ReloadCleanDuration + ReloadFumbleDuration, false);
}

void AGun::FinishReload()
{
    bReloading = false;
    if (GetSpec().bLoose)
    {
        const FAHGunSpec& Is = GetSpec();
        if (Is.Action == EAHAction::Pump)
        {
            if (LooseLeft > 0 && AmmoInMag < Is.Holds) { ++AmmoInMag; --LooseLeft; }
            if (!bStopLoading && LooseLeft > 0 && AmmoInMag < Is.Holds)
            {
                bClosing = true;            // his hand's still down there
                StartReload();
                return;
            }
            if (!bRoundChambered && AmmoInMag > 0)
            {
                // one of them's no use till it's in the chamber
                --AmmoInMag;
                bRoundChambered = true;
                WorkedAt = static_cast<float>(GetWorld()->GetTimeSeconds());
                LastFireTime = WorkedAt - 0.25f;
            }
        }
        else
        {
            const int32 Put = FMath::Min(LooseLeft, Is.Holds - GetAmmoInMag());
            const int32 All = GetAmmoInMag() + Put;
            LooseLeft -= Put;
            bRoundChambered = All > 0;
            AmmoInMag = FMath::Max(0, All - 1);
        }
        bHullIn = bEmptyReload = false;
        return;
    }

    int32 Best = INDEX_NONE;
    for (int32 i = 0; i < SpareMags.Num(); ++i)
    {
        if (SpareMags[i] > 0 && (Best == INDEX_NONE || SpareMags[i] > SpareMags[Best]))
        {
            Best = i;
        }
    }
    if (Best == INDEX_NONE) return;

    // The mag coming out goes back in the pouch with whatever is left in it (empties are dropped).
    const int32 OldMag = AmmoInMag;
    AmmoInMag = SpareMags[Best];
    SpareMags.RemoveAt(Best);
    if (OldMag > 0)
    {
        SpareMags.Add(OldMag);
    }

    // From empty: releasing the slide strips a round off the new mag into the chamber.
    if (!bRoundChambered && AmmoInMag > 0)
    {
        --AmmoInMag;
        bRoundChambered = true;
    }
    if (bRoundChambered)
    {
        if (!bLetGo && (bSlideLocked || bEmptyReload)) Noise(TEXT("SW_Slide_Release"), 4, 1.f);
        bSlideLocked = false;       // slide release: it slams forward and chambers
    }
    bEmptyReload = false;
}

void AGun::EquipToCamera(UCameraComponent* Camera, const FTransform& RelativeTransform)
{
    SideLeft = FMath::Min(AHGuns::SideShells, LooseLeft);      // (filled up again while it was away)
    if (!Camera) return;

    EquippedCamera = Camera;
    AttachToComponent(Camera, FAttachmentTransformRules::KeepRelativeTransform);

    // Held by a first-person camera: render it as first person (scaled towards the eye, no wall clipping)
    TArray<UStaticMeshComponent*> Whole = { MeshComp, SlideComp, TriggerComp, MagComp };
    for (const TPair<FName, TObjectPtr<UStaticMeshComponent>>& One : Parts) Whole.Add(One.Value);
    for (UStaticMeshComponent* Part : Whole)
    {
        if (Part)
        {
            Part->SetFirstPersonPrimitiveType(bFirstPersonRendering
                ? EFirstPersonPrimitiveType::FirstPerson : EFirstPersonPrimitiveType::None);
            // first-person channel (lit by the torch's scaled spill, see UBodycamTorchComponent)
            Part->SetLightingChannels(!bFirstPersonRendering, bFirstPersonRendering, false);
        }
    }
    for (UStaticMeshComponent* One : Flames) One->SetFirstPersonPrimitiveType(bFirstPersonRendering ? EFirstPersonPrimitiveType::FirstPerson : EFirstPersonPrimitiveType::None);
    for (UStaticMeshComponent* One : Dots)
    {
        One->SetFirstPersonPrimitiveType(bFirstPersonRendering ? EFirstPersonPrimitiveType::FirstPerson : EFirstPersonPrimitiveType::None);
        One->SetLightingChannels(!bFirstPersonRendering, bFirstPersonRendering, false);
    }

    if (RelativeTransform.Equals(FTransform::Identity))
    {
        if (USceneComponent* Root = GetRootComponent())
        {
            BaseRelativeTransform = Root->GetRelativeTransform();
        }
        else
        {
            BaseRelativeTransform = GetActorTransform().GetRelativeTransform(Camera->GetComponentTransform());
        }
    }
    else
    {
        BaseRelativeTransform = RelativeTransform;
        if (USceneComponent* Root = GetRootComponent())
        {
            Root->SetRelativeTransform(BaseRelativeTransform);
        }
        else
        {
            SetActorTransform(Camera->GetComponentTransform() * BaseRelativeTransform);
        }
    }

    CurrentRelativeTransform = BaseRelativeTransform;
    UnobstructedRelativeTransform = BaseRelativeTransform;
    WeaponRetractionAlpha = 0.f;
    bWeaponObstructed = false;
    bHasClearanceCamera = false;
    BaseCameraRotation = Camera->GetComponentRotation();
}

void AGun::UpdateMuzzleFlash(float DeltaTime)
{
    if (FlameLeft > 0.f)
    {
        FlameLeft -= DeltaTime;
        if (FlameLeft <= 0.f) for (UStaticMeshComponent* One : Flames) One->SetVisibility(false);
        else if (FlameLeft < 0.026f) for (int32 i = 0; i < Flames.Num() && i < 3; ++i) if (FlameLooks[i]) FlameLooks[i]->SetScalarParameterValue(TEXT("Power"), 0.42f);     // going out
    }
    if (!MuzzleLight || MuzzleFlashTimeLeft <= 0.f)
    {
        return;
    }
    MuzzleFlashTimeLeft -= DeltaTime;
    if (MuzzleFlashTimeLeft <= 0.f)
    {
        MuzzleLight->SetIntensity(0.f);
        MuzzleLight->SetVisibility(false);
        HandsFlash->SetIntensity(0.f);
        HandsFlash->SetVisibility(false);
    }
    else
    {
        // fades over its short life
        const float Left = MuzzleFlashTimeLeft / FMath::Max(MuzzleFlashLasts, 0.001f), Now = GetSpec().bAuto ? 0.85f * Left * Left : Left;
        HandsFlash->SetIntensity(0.18f * MuzzleFlashPeak * Now);
        MuzzleLight->SetIntensity(MuzzleFlashPeak * Now);
    }
}

bool AGun::IsClearanceBlocked(const FVector& Start, const FVector& End, const AActor* ExtraIgnore) const
{
    const UWorld* World = GetWorld();
    if (!World || Start.ContainsNaN() || End.ContainsNaN()) return true;
    FCollisionQueryParams Params(FName(TEXT("FPWeaponClearance")), true, this);
    if (GetOwner()) Params.AddIgnoredActor(GetOwner());
    if (GetInstigator()) Params.AddIgnoredActor(GetInstigator());
    if (EquippedCamera && EquippedCamera->GetOwner()) Params.AddIgnoredActor(EquippedCamera->GetOwner());
    if (ExtraIgnore) Params.AddIgnoredActor(ExtraIgnore);
    FHitResult Hit;
    return World->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Visibility,
        FCollisionShape::MakeSphere(FMath::Clamp(ClearanceRadius, 4.f, 6.f)), Params);
}

bool AGun::IsPoseObstructed(const FTransform& CameraLocalPose) const
{
    if (!EquippedCamera || !MeshComp) return true;
    const FTransform& Camera = EquippedCamera->GetComponentTransform();
    const FVector Start = Camera.GetLocation();
    const FTransform PoseWorld = CameraLocalPose * Camera;
    if (IsClearanceBlocked(Start, PoseWorld.TransformPosition(MuzzleOffsetLocal))) return true;
    if (MeshComp->GetStaticMesh())
    {
        FVector Min, Max;
        MeshComp->GetLocalBounds(Min, Max);
        // Probe all eight transformed corners, not a hard-coded barrel length. These
        // padded spokes approximate an envelope; they are not a full mesh collision solve.
        for (int32 Corner = 0; Corner < 8; ++Corner)
        {
            const FVector Local((Corner & 1) ? Max.X : Min.X,
                (Corner & 2) ? Max.Y : Min.Y, (Corner & 4) ? Max.Z : Min.Z);
            if (IsClearanceBlocked(Start, PoseWorld.TransformPosition(Local))) return true;
        }
    }
    return false;
}

FTransform AGun::TuckedPose(const FTransform& Held, float Amount) const
{
    FTransform P = Held;
    P.SetLocation(Held.GetLocation() + FVector(-MaxRetractionCm, 0.f, RetractionRaiseCm) * Amount);
    P.SetRotation((FRotator(RetractionPitchDeg * Amount, -8.f * Amount, 0.f).Quaternion() * Held.GetRotation()).GetNormalized());
    return P;
}

void AGun::UpdateHold(float Dt)
{
    const bool bAimed = AimAlpha > 0.5f, bBusy = bReloading || bCarry;
    HoldLeft -= Dt;
    // lowering it, finishing with it or stopping running never puts it back quite where it was
    const bool bNow = (bHoldWasAimed != bAimed) || (bHoldWasBusy && !bBusy && HoldLeft <= 0.f) || HoldLeft <= 0.f;
    if (bNow)
    {
        if (bHoldWasBusy && !bBusy && !bAimed) TakeGripAgain(1.f);
        else if (bHoldWasBusy && bAimed) TakeGripAgain(0.45f);
        HoldLeft = FMath::FRandRange(5.f, 13.f);
        HoldLocTo = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f)) * HoldShiftCm;
        HoldRotTo = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f)) * HoldShiftDeg;
        bHoldWasBusy = false;
    }
    bHoldWasBusy |= bBusy;
    bHoldWasAimed = bAimed;
    HoldLoc = FMath::VInterpTo(HoldLoc, HoldLocTo, Dt, 1.6f);
    HoldRot = FMath::VInterpTo(HoldRot, HoldRotTo, Dt, 1.6f);
}

FString AGun::Feel() const
{
    const int32 All = GetAmmoInMag();
    if (All == 0) return TEXT("Empty");
    if (AmmoInMag == 0) return TEXT("One in the chamber");
    const float Full = static_cast<float>(AmmoInMag) / static_cast<float>(FMath::Max(MagSize, 1));
    if (Full > 0.95f) return TEXT("Full");
    if (Full > 0.7f) return TEXT("Nearly full");
    if (Full > 0.38f) return TEXT("About half");
    return TEXT("A few left");
}

void AGun::TakeGripAgain(float How)
{
    if (bReloading || Regrip < 1.f) return;
    Regrip = 0.f;
    FlipVel += FVector(-26.f, FMath::FRandRange(-14.f, 14.f), FMath::FRandRange(18.f, 55.f)) * How;
    RecoilOffsetVel += FVector(-14.f, FMath::FRandRange(-8.f, 8.f), -20.f) * How;
    Noise(TEXT("SW_Gun_Handle"), 8, 0.55f * How + 0.2f);
}

bool AGun::Noise(const TCHAR* Name, int32 Count, float Volume, float Pitch)
{
    USoundBase* S = AHRealism::RandomVariant(Name, Count);
    if (S) AHRealism::PlayOwn(this, S, GetActorLocation(), Volume, Pitch * FMath::FRandRange(0.95f, 1.06f), 1200.f);
    return S != nullptr;
}

void AGun::Noises()
{
    if (bReloading)
    {
        // the same moments UpdateMechanics moves the magazine by
        const float Was = NoisesAt;
        NoisesAt = FMath::Max(NoisesAt, GetReloadProgress());
        auto At = [&](float When) { return Was < When && NoisesAt >= When; };
        if (GetSpec().Action != EAHAction::Slide) return;      // (the others make theirs where they do it: AHGunWork.cpp)
        if (At(0.10f)) Noise(TEXT("SW_Mag_Release"), 4, 0.9f);
        if (At(0.14f)) Noise(TEXT("SW_Mag_Out"), 4, 0.9f);
        if (At(0.50f)) Noise(TEXT("SW_Gun_Raise"), 4, 1.f);
        if (At(0.67f)) Noise(TEXT("SW_Mag_In"), 4, 0.9f);
        if (At(0.765f)) Noise(TEXT("SW_Mag_Seat"), 4, 1.f);
        if (At(0.90f)) Noise(TEXT("SW_Gun_Handle"), 8, 0.6f);
    }
    if (const bool bUp = AimAlpha > 0.12f; bUp != bNoiseAimed)
    {
        bNoiseAimed = bUp;
        Noise(TEXT("SW_Gun_Raise"), 4, bUp ? 0.9f : 0.6f);
    }
    if (bCarry != bNoiseCarry)
    {
        bNoiseCarry = bCarry;
        Noise(TEXT("SW_Gun_Handle"), 8, 0.7f);
    }
}

float AGun::GetReloadPose() const
{
    if (!bReloading) return 0.f;
    const float Progress = GetReloadProgress();
    const bool bMore = GetSpec().Action == EAHAction::Pump && !bStopLoading && LooseLeft > 1 && AmmoInMag + 1 < GetSpec().Holds;
    return (bFirstIn || !GetSpec().bLoose ? FMath::SmoothStep(0.f, 0.15f, Progress) : 1.f) * (bMore ? 1.f : 1.f - FMath::SmoothStep(0.9f, 1.f, Progress));
}

void AGun::ApplyFirstPersonOffset(const FVector& CameraLocalPosOffset, const FRotator& CameraLocalRotOffset)
{
    if (!EquippedCamera) return;
    UWorld* W = GetWorld();
    if (!W) return;
    const float DeltaTime = W->GetDeltaSeconds();
    const float Dt = FMath::Clamp(DeltaTime, 0.f, 0.1f);

    UpdateMuzzleFlash(DeltaTime);
    UpdateHold(Dt);
    Noises();
    Strain = FMath::Max(0.f, Strain - 0.05f * Dt);
    Regrip = FMath::Min(1.f, Regrip + Dt / 0.42f);
    if (AimAlpha > 0.3f || bReloading) Wanted = static_cast<float>(W->GetTimeSeconds());
    const float LowTo = bCarry || W->GetTimeSeconds() - Wanted < LowAfter ? 0.f : FMath::SmoothStep(0.12f, 0.42f, Move01);

    const FVector CameraPos = EquippedCamera->GetComponentLocation();
    const bool bReset = !bHasClearanceCamera ||
        FVector::DistSquared(CameraPos, PreviousClearanceCamera) > FMath::Square(300.f);
    PreviousClearanceCamera = CameraPos;
    bHasClearanceCamera = true;

    // The springs, in steps small enough for any frame rate
    if (bReset)
    {
        FreeAimCurrent = FreeAimTarget;
        FreeAimVel = FVector2D::ZeroVector;
        Flip = FlipVel = ArmTip = ArmTipVel = Buzz = BuzzVel = RecoilOffset = RecoilOffsetVel = FVector::ZeroVector;
        Blows.Reset();
        CarryNow = bCarry ? 1.f : 0.f;
        CarryRate = CheckNow = CheckRate = LowRate = 0.f;
        LowNow = LowTo;
    }
    else
    {
        const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt / 0.002f), 1, 50);
        const float H = Dt / static_cast<float>(Steps);
        const float WK = 2.f * UE_PI * RecoilSpringHz * FMath::Lerp(1.f, 0.66f, GetSpec().Kick.Shoulder),       // a shoulder gives further than a pair of hands, and comes back slower
             WF = 2.f * UE_PI * GetSpec().Kick.Hz * ThisKick.X, ZF = GetSpec().Kick.Damping * ThisKick.Y, WC = 2.f * UE_PI * 1.6f;
        const float WA = 2.f * UE_PI * FMath::Lerp(static_cast<float>(FreeAimHz.X), static_cast<float>(FreeAimHz.Y), AimAlpha);
        const float ZA = FMath::Lerp(static_cast<float>(FreeAimDamping.X), static_cast<float>(FreeAimDamping.Y), AimAlpha);
        const float WT = 2.f * UE_PI * static_cast<float>(ArmHzDamping.X), ZT = static_cast<float>(ArmHzDamping.Y);
        const float WB = 2.f * UE_PI * static_cast<float>(BuzzHzDamping.X), ZB = static_cast<float>(BuzzHzDamping.Y);
        const float Up = FMath::Clamp(ArmShare * (1.f + 0.4f * Fatigue01) * (bOneHanded ? 1.4f : 1.f), 0.f, 0.8f);
        FVector2D Aim(FreeAimCurrent.Yaw, FreeAimCurrent.Pitch);
        const FVector2D To(FreeAimTarget.Yaw, FreeAimTarget.Pitch);
        for (int32 i = 0; i < Steps; ++i)
        {
            for (FBlow& B : Blows)
            {
                if (B.In > 0.f) { B.In -= H; continue; }
                if (B.Left <= 0.f) continue;
                const float On = FMath::Min(H, B.Left);
                B.Left -= On;
                FlipVel += B.Turn * ((1.f - Up) * On);
                ArmTipVel += B.Turn * (Up * On);
                BuzzVel += B.Turn * (BuzzShare * WB / WF * On);
                RecoilOffsetVel += B.Push * On;
            }
            ArmTipVel += (ArmTip * (-WT * WT) - ArmTipVel * (2.f * ZT * WT)) * H;
            ArmTip += ArmTipVel * H;
            BuzzVel += (Buzz * (-WB * WB) - BuzzVel * (2.f * ZB * WB)) * H;
            Buzz += BuzzVel * H;
            RecoilOffsetVel += (RecoilOffset * (-WK * WK) - RecoilOffsetVel * (2.f * RecoilSpringDamping * WK)) * H;
            RecoilOffset += RecoilOffsetVel * H;
            FlipVel += (Flip * (-WF * WF) - FlipVel * (2.f * ZF * WF)) * H;
            Flip += FlipVel * H;
            FreeAimVel += ((To - Aim) * (WA * WA) - FreeAimVel * (2.f * ZA * WA)) * H;
            Aim += FreeAimVel * H;
            CarryRate += (((bCarry ? 1.f : 0.f) - CarryNow) * WC * WC - CarryRate * 2.f * WC) * H;
            CarryNow += CarryRate * H;
            LowRate += ((LowTo - LowNow) * WC * WC * 0.6f - LowRate * 1.55f * WC) * H;
            LowNow += LowRate * H;
            CheckRate += (((bChecking && !bReloading ? 1.f : 0.f) - CheckNow) * WC * WC - CheckRate * 2.f * WC) * H;
            CheckNow += CheckRate * H;
        }
        Blows.RemoveAll([](const FBlow& B) { return B.In <= 0.f && B.Left <= 0.f; });
        RecoilOffset = RecoilOffset.GetClampedToMaxSize(9.f);
        Flip = Flip.BoundToBox(FVector(-10., -15., -15.), FVector(32., 15., 18.));
        FreeAimCurrent = FRotator(static_cast<float>(Aim.Y), static_cast<float>(Aim.X), 0.f);
    }

    // Where it's held: at arm's length below the eye, or up with the sights on the eye line. On the way between the two it
    // comes in a little, cants, and the muzzle leads.
    const FVector HipLoc = BaseRelativeTransform.GetLocation();
    const FQuat BaseQ = BaseRelativeTransform.GetRotation();
    const float Arc = 4.f * AimAlpha * (1.f - AimAlpha);
    const float Loose = FMath::Lerp(1.f, HoldShiftAimed, AimAlpha);
    // With the sights up he keeps them lined up without thinking about it: breathing and the rest of it swing the lot about the
    // eye, up and down the target, instead of sliding the back sight about in front of the front one.
    const float AtEye = 0.9f * AimAlpha;
    const FVector Slide(CameraLocalPosOffset.X, CameraLocalPosOffset.Y * (1.f - AtEye), CameraLocalPosOffset.Z * (1.f - AtEye));
    const float Reach = FMath::Max(static_cast<float>(AimLocation.X), 10.f);
    const FRotator Swing(FMath::RadiansToDegrees(CameraLocalPosOffset.Z / Reach) * AtEye, FMath::RadiansToDegrees(CameraLocalPosOffset.Y / Reach) * AtEye, 0.f);
    const FVector DesiredLoc = FMath::Lerp(HipLoc, AimLocation, AimAlpha) + Slide + HoldLoc * Loose
        + FVector(-2.f, 0.f, -0.8f) * Arc + CarryOffset * CarryNow + CheckOffset * CheckNow + LowOffset * (LowNow * (1.f - AimAlpha));
    const FRotator DesiredTurn = CameraLocalRotOffset + FRotator(static_cast<float>(HoldRot.X), static_cast<float>(HoldRot.Y), static_cast<float>(HoldRot.Z)) * Loose
        + FRotator(3.f * Arc + SightTiltDeg * AimAlpha, 0.f, -5.f * Arc) + CarryRotation * CarryNow + CheckRotation * CheckNow;
    const float Alpha = bReset ? 1.f : FMath::Clamp(FPInterpSpeed * Dt, 0.f, 1.f);
    const FVector NewLoc = FMath::Lerp(UnobstructedRelativeTransform.GetLocation(), DesiredLoc, Alpha);
    const FQuat NewQ = FQuat::Slerp(UnobstructedRelativeTransform.GetRotation(), DesiredTurn.Quaternion() * BaseQ, Alpha).GetNormalized();
    UnobstructedRelativeTransform = FTransform(NewQ, NewLoc, BaseRelativeTransform.GetScale3D());

    // Reload: brought in and canted over so he can see the well, never twice the same
    const float ReloadPose = GetReloadPose();
    // (one hand holding a kilo out in front of him: it's never still)
    const float ReloadClock = static_cast<float>(W->GetTimeSeconds());
    auto Drift = [ReloadClock](float Hz, float Seed) { return FMath::PerlinNoise1D(ReloadClock * Hz * 2.f + Seed * 17.3f) + 0.35f * FMath::PerlinNoise1D(ReloadClock * Hz * 7.f + Seed * 5.1f); };
    const bool bUnderneath = GetSpec().Action == EAHAction::Pump;            // it's loaded from below: held up, or the hand's off the bottom of the picture
    const FVector ReloadTo = ReloadPoseOffset + (bUnderneath ? FVector(3.f, 1.5f, 4.5f) : FVector::ZeroVector);
    const FQuat ReloadQ = FRotator((ReloadPoseRotation.Pitch + static_cast<float>(ReloadTurn.X) + 1.3f * Drift(0.53f, 1.f)) * ReloadPose,
        (ReloadPoseRotation.Yaw + static_cast<float>(ReloadTurn.Y) + 0.9f * Drift(0.61f, 3.f)) * ReloadPose,
        (ReloadPoseRotation.Roll * (bUnderneath ? 0.62f : 1.f) + static_cast<float>(ReloadTurn.Z) + 1.6f * Drift(0.47f, 9.f)) * ReloadPose).Quaternion();

    // Free aim: the arms swing the gun round to where the mouse says
    const FQuat FreeQ = FRotator(FreeAimCurrent.Pitch + Swing.Pitch, FreeAimCurrent.Yaw + Swing.Yaw, 0.f).Quaternion();
    const FVector Round = FreeAimPivot * (1.f - AimAlpha);
    FVector Loc = Round + FreeQ.RotateVector(NewLoc + (ReloadTo + ReloadShift) * ReloadPose - Round);
    FQuat Turn = (FreeQ * ReloadQ * NewQ * BaseQ.Inverse()).GetNormalized();

    // The kick: up about the wrists, back into the arms
    const FVector Tossed = Flip + ArmTip + Buzz;
    const FQuat FlipQ = FRotator(static_cast<float>(Tossed.X), static_cast<float>(Tossed.Y), static_cast<float>(Tossed.Z)).Quaternion();
    Loc += Turn.RotateVector(GripOffset - FlipQ.RotateVector(GripOffset) + RecoilOffset + FVector(0.f, 0.f, 0.22f * ArmTip.X));     // (the arms lift it as well as tipping it)
    Turn = (Turn * FlipQ).GetNormalized();
    Barrel = Turn * FRotator(-SightTiltDeg * AimAlpha, 0.f, 0.f).Quaternion();      // (sighted in)

    const FTransform Intended((Turn * BaseQ).GetNormalized(), Loc, BaseRelativeTransform.GetScale3D());
    // Something in the way: tuck the gun in just as far as it takes, no further. (It used to be all or nothing: 5 cm of
    // doorframe threw the gun and both arms 32 cm back in four frames.)
    bWeaponObstructed = IsPoseObstructed(Intended);
    float Need = 0.f;
    if (bWeaponObstructed)
    {
        Need = 1.f;
        if (!IsPoseObstructed(TuckedPose(Intended, 1.f)))
        {
            float Short = 0.f;
            for (int32 i = 0; i < 4; ++i)
            {
                const float Mid = 0.5f * (Short + Need);
                if (IsPoseObstructed(TuckedPose(Intended, Mid))) { Short = Mid; } else { Need = Mid; }
            }
        }
    }
    if (bReset)
    {
        WeaponRetractionAlpha = Need;
        RetractionVel = 0.f;
    }
    else
    {
        const float Rate = 2.f * UE_PI * static_cast<float>(Need > WeaponRetractionAlpha ? RetractionHz.X : RetractionHz.Y);
        const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt / 0.01f), 1, 10);
        const float H = Dt / static_cast<float>(Steps);
        for (int32 i = 0; i < Steps; ++i)
        {
            RetractionVel += ((Need - WeaponRetractionAlpha) * Rate * Rate - RetractionVel * 2.f * Rate) * H;
            WeaponRetractionAlpha += RetractionVel * H;
        }
        WeaponRetractionAlpha = FMath::Clamp(WeaponRetractionAlpha, 0.f, 1.f);
    }
    CurrentRelativeTransform = TuckedPose(Intended, WeaponRetractionAlpha);

    if (USceneComponent* Root = GetRootComponent())
    {
        Root->SetRelativeTransform(CurrentRelativeTransform);
    }
    else
    {
        SetActorTransform(EquippedCamera->GetComponentTransform() * CurrentRelativeTransform);
    }
    if (Kind != EAHGun::Pistol) WorkParts(Dt);
    else if (bHasMechParts) WorkMagazine(bReloading ? GetReloadProgress() : -1.f);
}

bool AGun::GetHandTargets(FVector& OutRightGrip, FVector& OutLeftGrip, FVector& OutAxis) const
{
    if (!EquippedCamera || IsHidden())
    {
        return false;
    }

    // The gun's sway, as a rotation in camera space (current pose relative to its resting pose).
    // Using the delta keeps GripOffset in an intuitive camera-aligned frame, independent of the
    // mesh's baked-in 90 degree yaw.
    const FQuat SwayDelta = CurrentRelativeTransform.GetRotation() * BaseRelativeTransform.GetRotation().Inverse();
    const FVector Pivot = CurrentRelativeTransform.GetLocation();
    const FTransform& Cam = EquippedCamera->GetComponentTransform();

    OutRightGrip = Cam.TransformPosition(Pivot + SwayDelta.RotateVector(GripOffset));
    const FVector Slip = RegripSlip * FMath::Square(FMath::Sin(UE_PI * Regrip));      // off, and back on
    OutLeftGrip  = Cam.TransformPosition(Pivot + SwayDelta.RotateVector(GripOffset + SupportHandOffset + Slip));
    OutAxis      = Cam.TransformVectorNoScale(SwayDelta.RotateVector(GripAxis.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)));
    return true;
}

bool AGun::GetGripSection(FVector& OutCenter, FVector& OutAxis, FVector& OutForward, FVector& OutTrigger,
    FQuat& OutGunRot) const
{
    if (!EquippedCamera || IsHidden() || SectionExponent <= 0.f)
    {
        return false;
    }
    const FQuat SwayDelta = CurrentRelativeTransform.GetRotation() * BaseRelativeTransform.GetRotation().Inverse();
    const FVector Pivot = CurrentRelativeTransform.GetLocation();
    const FTransform& Cam = EquippedCamera->GetComponentTransform();
    OutCenter = Cam.TransformPosition(Pivot + SwayDelta.RotateVector(GripOffset));
    OutAxis = Cam.TransformVectorNoScale(SwayDelta.RotateVector(GripAxis.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)));
    OutForward = Cam.TransformVectorNoScale(SwayDelta.RotateVector(FVector::ForwardVector));
    OutTrigger = Cam.TransformPosition(Pivot + SwayDelta.RotateVector(TriggerFaceOffset));
    OutGunRot = Cam.GetRotation() * SwayDelta;
    return true;
}

FVector AGun::GetMuzzleAimPoint(float Distance) const
{
    // Muzzle world POSITION only - the mesh rotation has a baked-in 90 degree offset
    FVector MuzzleLoc;
    FRotator Unused;
    if (!GetMuzzleTransform(MuzzleLoc, Unused))
    {
        MuzzleLoc = GetActorLocation();
    }

    return MuzzleLoc + GetBarrelDirection() * Distance;
}

FVector AGun::GetBarrelDirection() const
{
    return EquippedCamera ? EquippedCamera->GetComponentQuat().RotateVector(Barrel.RotateVector(FVector::ForwardVector)) : GetActorForwardVector();
}

void AGun::SetGunHidden(bool bShouldHide)
{
    if (bShouldHide && bReloading)
    {
        // put away half way through: it's as it was
        if (UWorld* W = GetWorld()) W->GetTimerManager().ClearTimer(TimerHandle_Reload);
        bReloading = bClosing = bWorking = false;
    }
    SetActorHiddenInGame(bShouldHide);
    if (MeshComp)
    {
        // propagate so the attached arms hide with it
        MeshComp->SetVisibility(!bShouldHide, true);
        for (UStaticMeshComponent* One : Flames) One->SetVisibility(false);
        if (MuzzleLight) MuzzleLight->SetVisibility(false);
    }
    if (MuzzleLight && bShouldHide)
    {
        MuzzleLight->SetVisibility(false);
        MuzzleFlashTimeLeft = 0.f;
    }
}

// ------------------------------------------------------------------ moving parts

void AGun::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UpdateMechanics(DeltaSeconds);
}

void AGun::UpdateMechanics(float DeltaSeconds)
{
    if (!bHasMechParts)
    {
        return;
    }
    const UWorld* W = GetWorld();
    if (!W)
    {
        return;
    }
    const float Since = static_cast<float>(W->GetTimeSeconds()) - LastShotTime;

    // Slide: driven back by the shot (fast), the recoil spring returns it (a little slower)
    float Back = 0.f;
    if (Since >= 0.f && Since < SlideCycleTime)
    {
        const float T = Since / SlideCycleTime;
        Back = T < 0.35f ? FMath::Sin(0.5f * UE_PI * T / 0.35f)
                         : 0.5f * (1.f + FMath::Cos(UE_PI * (T - 0.35f) / 0.65f));
    }
    // Locked open after the last round (eases in as the slide arrives at the stop)
    const float LockTarget = bSlideLocked && Since >= 0.35f * SlideCycleTime ? 1.f : 0.f;
    SlideLockAlpha = LockTarget > SlideLockAlpha ? 1.f : FMath::FInterpTo(SlideLockAlpha, LockTarget, DeltaSeconds, 40.f);
    Back = FMath::Max(Back, SlideLockAlpha * SlideLockFraction);
    SlideComp->SetRelativeLocation(FVector(-SlideTravelCm * Back, 0.f, 0.f));

    // Trigger: back as the shot breaks, then resets forward
    const float Pull = (LastFireTime > -100.f) ? FMath::Clamp(1.f - (static_cast<float>(W->GetTimeSeconds()) - LastFireTime) / 0.15f, 0.f, 1.f) : 0.f;
    TriggerComp->SetRelativeRotation(FRotator(-TriggerPullDegrees * Pull, 0.f, 0.f));

}

bool AGun::GetHandWork(FHandWork& Out) const
{
    if (!EquippedCamera || (!bWorking && GetSpec().Support.IsNearlyZero())) return false;
    const FTransform& Eye = EquippedCamera->GetComponentTransform();
    Out = bWorking ? Work : Hold;
    Out.P = Eye.TransformPosition(Out.P);
    Out.Axis = Eye.TransformVectorNoScale(Out.Axis);
    Out.Fwd = Eye.TransformVectorNoScale(Out.Fwd);
    Out.ThumbAim = Eye.TransformVectorNoScale(Out.ThumbAim);
    return true;
}

void AGun::WorkMagazine(float P)
{
    if (P < 0.f)
    {
        bWorking = bDroppedThisReload = false;
        MagComp->SetRelativeTransform(FTransform(MagRestLocation));
        MagComp->SetHiddenInGame(false);
        return;
    }
    // Everything below is in the gun's frame (the mesh's own: X down the barrel, Y right, Z up).
    //   hand to the magazine, straight out along the grip until it's clear, away to the belt, a full one, back to the mouth of the
    //   grip, stop, straight in, the heel of the hand drives it home, hand back round the grip.
    // (On the long ones it hangs out of the bottom of its own well, so the hand can stay on it all the way in.)
    const bool bWell = Kind != EAHGun::Pistol;
    const FVector Ax = (bWell ? GetSpec().MagAxis : GripAxis).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector), Right = FVector::RightVector;
    const FVector Fw = FVector::CrossProduct(Right, Ax).GetSafeNormal();
    const float Clear = MagClearCm;
    const FVector OnMag = bWell ? GetSpec().Mouth : GripOffset;
    auto Span = [P](float From, float To) { return FMath::Clamp((P - From) / (To - From), 0.f, 1.f); };
    auto Ease = [&Span](float From, float To) { const float T = Span(From, To); return T * T * T * (T * (6.f * T - 15.f) + 10.f); };   // starts and stops like a hand does

    // where the belt is, seen from the gun as it's held right now
    const FTransform Gun = CurrentRelativeTransform;                                     // gun -> eye
    const FVector Belt = Gun.InverseTransformPosition(BeltFromEye);
    const FQuat BeltTurn = Gun.GetRotation().Inverse() * FRotator(-28.f, 38.f, -24.f).Quaternion();

    const bool bOut = !bEmptyReload;
    const float Off = bOut ? 0.10f : 0.02f;                                              // off the grip
    float Out = 0.f;                                                                      // how far down the grip's line it is (cm)
    float Away = 0.f;                                                                     // 0 = on that line, 1 = at the belt
    bool bSeen = true;
    if (bOut && P < 0.46f)
    {
        Out = Clear * FMath::Pow(Span(0.12f, 0.27f), 1.7f);                               // it sticks, then comes
        Away = Ease(0.27f, 0.46f);
    }
    else if (!bOut && P < 0.44f)
    {
        // it falls out by itself while the hand's already on its way down
        Out = 5.f * FMath::Square(Span(0.10f, 0.16f));
        if (P >= 0.16f)
        {
            if (!bDroppedThisReload) { MagComp->SetRelativeLocation(MagRestLocation - Ax * Out); DropMagazine(); bDroppedThisReload = true; }
            bSeen = false;
        }
        Away = Ease(0.02f, 0.36f);
    }
    else
    {
        Away = 1.f - Ease(bOut ? 0.51f : 0.46f, 0.635f);
        // up to the mouth of the grip, a breath while it finds the edge, in, and the last of it with the heel of the hand
        Out = Clear * (1.f - Ease(0.645f, 0.715f) * 0.80f) - Clear * 0.20f * FMath::Square(Span(0.735f, 0.765f));
        if (P > 0.765f) Out = 0.f;
        bSeen = Away < 0.985f;
    }
    // the magazine: on the line, or in the hand on its way to and from the belt (a curve, not a straight line)
    const FVector OnLine = MagRestLocation - Ax * Out;
    const float HoldAt = bWell ? HandOnMag : FMath::Lerp(HandOnMag, MagBaseAt - 1.4f, FMath::SmoothStep(0.45f * Clear, 0.12f * Clear, Out));     // the hand gives way as it goes in
    const FVector HoldIn = OnMag + Ax * HoldAt;                                      // on the magazine, in its own frame
    const FQuat Turn = FQuat::Slerp(FQuat::Identity, BeltTurn, Away).GetNormalized();
    const bool bHeld = bOut || P >= 0.44f;
    const FVector Hand = FMath::Lerp(OnLine + HoldIn, Belt, Away) + (Fw * 3.f - Ax * 2.5f) * FMath::Sin(UE_PI * Away);
    MagComp->SetRelativeTransform(bHeld && Away > 0.f ? FTransform(Turn, Hand - Turn.RotateVector(HoldIn)) : FTransform(OnLine));
    MagComp->SetHiddenInGame(!bSeen);

    // The gun feels all of it: dragged down till the magazine lets go of it, jumps when it does, nudged by the new one finding the edge, and
    // knocked up hard when it goes home. His wrist gives, and it settles.
    auto Knock = [this](float When, float P1, const FVector& Turned, const FVector& Moved)
    {
        if (!Reached(When, P1)) return;
        const float How = FMath::FRandRange(0.75f, 1.3f);
        FlipVel += Turned * How + FVector(0.f, FMath::FRandRange(-9.f, 9.f), FMath::FRandRange(-12.f, 12.f));
        RecoilOffsetVel += Moved * How;
    };
    if (bOut)
    {
        Knock(0.13f, P, FVector(-40.f, 5.f, 14.f), FVector(4.f, 0.f, -22.f));
        Knock(0.225f, P, FVector(30.f, 0.f, -12.f), FVector(0.f, 0.f, 14.f));
    }
    else Knock(0.11f, P, FVector(-16.f, 0.f, 8.f), FVector(0.f, 0.f, -6.f));
    Knock(0.665f, P, FVector(13.f, -14.f, -20.f), FVector(-3.f, 6.f, 8.f));
    Knock(0.755f, P, FVector(56.f, 6.f, -22.f), FVector(-6.f, 0.f, 38.f));

    // and the hand
    const float Home = 0.80f;
    bWorking = P > Off && P < Home;
    const float Cup = bHeld && !bWell ? FMath::SmoothStep(0.30f * Clear, 0.12f * Clear, Out) * (P > 0.5f ? 1.f : 0.f) : 0.f;
    const FVector CupAxis = FQuat(Fw, FMath::DegreesToRadians(-24.f * Cup)).RotateVector(Ax);      // the heel of the hand comes under the base
    auto Dir = [&](const FVector& D) { return Gun.TransformVectorNoScale(Turn.RotateVector(D)).GetSafeNormal(); };      // (seen from the eye)
    Work = FHandWork();
    Work.P = Gun.TransformPosition(Hand);
    Work.Axis = Dir(CupAxis);
    Work.Fwd = Dir((Fw + Right * 0.18f).GetSafeNormal());
    Work.ThumbAim = Dir(Ax * 0.80f + Fw * 0.55f - Right * 0.10f);
    // open on the way to it, shut on it, flat for the slap
    const float Reach = bOut ? 1.f - Span(0.10f, 0.135f) : 0.f, Grab = !bOut && P < 0.44f ? 1.f : 0.f;
    Work.Open = 26.f * FMath::Max(Reach, 0.7f * Grab) + 14.f * Cup;
    // It lies across the palm from the heel to the first finger, like a hammer does: that way the wrist's nearly straight the whole way to
    // his belt and back (square across it, it was asked for 25 degrees more than it's got. Tools/handsim/mag.py)
    if (!bWell) Work.Roll = 42.f;
    Work.Easy = bWell ? 0.f : 0.4f;
    if (bWell)
    {
        Work.A = static_cast<float>(GetSpec().MagHalf.X) + 0.1f;
        Work.B = static_cast<float>(GetSpec().MagHalf.Y);
        if (!GetSpec().Handle.IsNearlyZero() && bEmptyReload && P > 0.775f)
        {
            // an empty one: up to the handle, back with it, and let it go
            const float To = Ease(0.775f, 0.85f), Pull = Ease(0.855f, 0.90f) * (P < 0.905f ? 1.f : 0.f), Off2 = Span(0.905f, 0.93f);
            FHandWork H;
            H.P = FMath::Lerp(OnLine + HoldIn, GetSpec().Handle + FVector(-Pull * FMath::Min(GetSpec().Travel, 5.f) - 2.f * Off2, -1.2f - 1.5f * Off2, 0.f), To) - Right * (5.f * FMath::Sin(UE_PI * To));
            H.Axis = FMath::Lerp(Ax, FVector(0.35f, -0.25f, 0.9f), To).GetSafeNormal();
            H.Fwd = FMath::Lerp(Fw, FVector(0.75f, 0.65f, 0.f), To).GetSafeNormal();
            H.ThumbAim = FVector(0.6f, 0.3f, 0.7f).GetSafeNormal();
            H.A = H.B = FMath::Lerp(Work.A, 0.8f, To);
            H.N = 2.4f;
            H.Open = 18.f * Off2;
            bWorking = P < 0.93f;
            HandTo(H);
            if (P >= 0.90f && !bLetGo)
            {
                bLetGo = true;
                bSlideLocked = false;
                Noise(TEXT("SW_Slide_Release"), 4, 1.f);
            }
        }
    }
}

void AGun::SetSupportHandForMag(const FVector& HandWorld)
{
    SupportHandWorld = HandWorld;
    if (const UWorld* W = GetWorld())
    {
        SupportHandTime = static_cast<float>(W->GetTimeSeconds());
    }
}

void AGun::DropMagazine()
{
    UWorld* W = GetWorld();
    if (!W || !MagComp || !MagComp->GetStaticMesh() || !MeshComp)
    {
        return;
    }
    // a box body (the mesh has no collision of its own) carrying a copy of the magazine mesh
    const FVector Ax = GripAxis.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
    const FVector Fw = (FVector::ForwardVector - Ax * FVector::DotProduct(FVector::ForwardVector, Ax)).GetSafeNormal();
    const FQuat BoxRotLocal = FRotationMatrix::MakeFromZX(Ax, Fw).ToQuat();   // box Z along the magazine
    const FVector CentreLocal = MagComp->GetRelativeLocation() + GripOffset - Ax * 1.5f;
    const FTransform MeshXf = MeshComp->GetComponentTransform();
    const FTransform BoxLocal(BoxRotLocal, CentreLocal);
    const FTransform BoxWorld = BoxLocal * MeshXf;

    UBoxComponent* Box = nullptr;
    const int32 MaxMags = 4;
    if (DroppedMags.Num() < MaxMags)
    {
        Box = NewObject<UBoxComponent>(this);
        Box->SetUsingAbsoluteLocation(true);
        Box->SetUsingAbsoluteRotation(true);
        Box->SetUsingAbsoluteScale(true);
        Box->SetBoxExtent(FVector(1.6f, 1.15f, 5.4f));
        Box->SetCollisionProfileName(TEXT("PhysicsActor"));
        Box->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
        Box->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
        Box->BodyInstance.bUseCCD = true;
        Box->BodyInstance.SetMassOverride(0.25f);   // loaded-out empty .45 magazine ~ 80 g + spring/follower; heavier feels right
        Box->SetHiddenInGame(true);
        Box->RegisterComponent();
        UStaticMeshComponent* Vis = NewObject<UStaticMeshComponent>(this);
        Vis->SetStaticMesh(MagComp->GetStaticMesh());
        for (int32 i = 0; i < MagComp->GetNumMaterials(); ++i)
        {
            Vis->SetMaterial(i, MagComp->GetMaterial(i));
        }
        Vis->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Vis->SetupAttachment(Box);
        Vis->RegisterComponent();
        Vis->SetHiddenInGame(false);
        DroppedMags.Add(Box);
    }
    else
    {
        Box = DroppedMags[NextDroppedMag % DroppedMags.Num()];
        NextDroppedMag = (NextDroppedMag + 1) % DroppedMags.Num();
    }
    if (!Box)
    {
        return;
    }
    Box->SetSimulatePhysics(false);
    if (USceneComponent* Vis = Box->GetNumChildrenComponents() > 0 ? Box->GetChildComponent(0) : nullptr)
    {
        // the mesh's origin is the gun's pivot: put it back where it is relative to the box
        Vis->SetRelativeTransform(FTransform(MagComp->GetRelativeLocation()) * BoxLocal.Inverse());
    }
    Box->SetWorldTransform(BoxWorld, false, nullptr, ETeleportType::TeleportPhysics);
    Box->SetSimulatePhysics(true);
    const FVector Inherit = GetAttachParentActor() ? GetAttachParentActor()->GetVelocity() : FVector::ZeroVector;
    Box->SetPhysicsLinearVelocity(Inherit - MeshXf.TransformVectorNoScale(Ax) * 140.f);
    Box->SetPhysicsAngularVelocityInRadians(FMath::VRand() * 2.f);
}
