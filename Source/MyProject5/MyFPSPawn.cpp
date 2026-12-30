#include "MyFPSPawn.h"
#include "AHLockdown.h"
#include "AHDamp.h"
#include "AHGaitData.h"
#include "AHDying.h"
#include "AHMemory.h"
#include "AHPlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Components/CapsuleComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "AEnemy.h"
#include "AGun.h"
#include "AHArmForm.h"
#include "AHArchive.h"
#include "AHChoir.h"
#include "AHDoor.h"
#include "AHLeftover.h"
#include "AHLift.h"
#include "AHPickup.h"
#include "AHStampComponent.h"
#include "GrappleComponent.h"
#include "AHFxComponent.h"
#include "AHLimbs.h"
#include "AHLockdown.h"
#include "AHMetaHumanSetup.h"
#include "AHWounds.h"
#include "AHArmsSkin.h"
#include "MeleeCombatComponent.h"
#include "InputCoreTypes.h"
#include "TimerManager.h"
#include "Components/LocalLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Animation/AnimationAsset.h"
#include "Engine/DamageEvents.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "CoreGlobals.h"
#include "Sound/SoundBase.h"
#include "Components/AudioComponent.h"
#include "UObject/UObjectIterator.h"
#include "MeleeWeapon.h"
#include "OperatorArmsComponent.h"
#include "BodycamLensComponent.h"
#include "AHAcousticsComponent.h"
#include "AHMicComponent.h"
#include "AHAmbienceComponent.h"
#include "BodycamTorchComponent.h"
#include "RealismUtils.h"
#include "AHInteractable.h"
#include "FacilityInteractionPoint.h"
#include "FacilityMissionDirector.h"

AMyFPSPawn::AMyFPSPawn()
{
    PrimaryActorTick.bCanEverTick = true;

    CapsuleComponent = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
    RootComponent = CapsuleComponent;
    CapsuleComponent->InitCapsuleSize(30.f, StandingHalfHeight);

    CapsuleComponent->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    CapsuleComponent->SetCollisionObjectType(ECC_Pawn);
    CapsuleComponent->SetCollisionResponseToAllChannels(ECR_Block);
    CapsuleComponent->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
    CapsuleComponent->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

    CameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    CameraComponent->SetupAttachment(RootComponent);
    CameraComponent->SetRelativeLocation(FVector(0.f, 0.f, 60.f));
    CameraComponent->FieldOfView = BaseFOV;
    CameraComponent->bUsePawnControlRotation = false;

    // Near clip: set project-wide in Config/DefaultEngine.ini (NearClipPlane=1.0) so the
    // arms/gun don't get cut off in front of the lens. The per-camera override members
    // don't exist on UCameraComponent in this engine version.

    // First-person arms - re-attached to the gun mesh in BeginPlay
    ArmsMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("ArmsMesh"));
    ArmsMesh->SetupAttachment(CameraComponent);
    ArmsMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ArmsMesh->CastShadow = false;
    ArmsMesh->bCastDynamicShadow = false;
    ArmsMesh->SetOnlyOwnerSee(true);

    ArmsMeshAsset = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/character.character")));
    ArmsIdleAnim  = TSoftObjectPtr<UAnimationAsset>(FSoftObjectPath(TEXT("/Game/Ch35_nonPBR__1_.Ch35_nonPBR__1_")));
    ArmsWalkAnim  = TSoftObjectPtr<UAnimationAsset>(FSoftObjectPath(TEXT("/Game/Pistol_Walk.Pistol_Walk")));

    // IK-driven first-person arms (Anomaly Hunter Containment Operator)
    OperatorArms = CreateDefaultSubobject<UOperatorArmsComponent>(TEXT("OperatorArms"));
    OperatorArms->SetupAttachment(CameraComponent);

    // Physics melee
    Melee = CreateDefaultSubobject<UMeleeCombatComponent>(TEXT("Melee"));
    Grapple = CreateDefaultSubobject<UGrappleComponent>(TEXT("Grapple"));
    Stamp = CreateDefaultSubobject<UAHStampComponent>(TEXT("Stamp"));
    ArmForm = CreateDefaultSubobject<UAHArmFormComponent>(TEXT("ArmForm"));
    Limbs = CreateDefaultSubobject<UAHLimbsComponent>(TEXT("Limbs"));
    Dying = CreateDefaultSubobject<UAHDyingComponent>(TEXT("Dying"));
    Wounds = CreateDefaultSubobject<UAHWoundsComponent>(TEXT("Wounds"));
    Wounds->CloseSeconds = 32.f;
    Limbs->RegrowDelay = 6.f;
    Limbs->RegrowSeconds = 17.f;

    // Bodycam lens look (post-process on the camera) and chest torch
    BodycamLens = CreateDefaultSubobject<UBodycamLensComponent>(TEXT("BodycamLens"));
    Ambience = CreateDefaultSubobject<UAHAmbienceComponent>(TEXT("Ambience"));
    Acoustics = CreateDefaultSubobject<UAHAcousticsComponent>(TEXT("Acoustics"));
    Mic = CreateDefaultSubobject<UAHMicComponent>(TEXT("Mic"));
    Torch = CreateDefaultSubobject<UBodycamTorchComponent>(TEXT("Torch"));
    Torch->SetupAttachment(CameraComponent);

    // Generated audio
    auto Snd = [](const TCHAR* Name)
    {
        return TSoftObjectPtr<USoundBase>(FSoftObjectPath(FString::Printf(TEXT("/Game/Generated/Audio/%s.%s"), Name, Name)));
    };
    FootstepSounds = { Snd(TEXT("SW_Footstep_Concrete_01")), Snd(TEXT("SW_Footstep_Concrete_02")),
                       Snd(TEXT("SW_Footstep_Concrete_03")), Snd(TEXT("SW_Footstep_Concrete_04")) };
    HurtSound      = Snd(TEXT("SW_Player_Hurt"));
    AmbienceSound  = Snd(TEXT("SW_Ambience_BodycamHiss_Loop"));
    BreathSound    = Snd(TEXT("SW_Breath_Heavy_Loop"));
    HeartbeatSound = Snd(TEXT("SW_Heartbeat_Loop"));

    AutoPossessPlayer = EAutoReceiveInput::Player0;
    bUseControllerRotationYaw = true;

    CurrentSpeed = WalkSpeed;
    DesiredSpeed = WalkSpeed;

    TargetCapsuleHalfHeight = StandingHalfHeight;
    TargetCameraZ = 60.f;
    CameraBaseZ = 60.f;

    Stamina = MaxStamina;

    RecoilCurrent = FRotator::ZeroRotator;
    FOVAdd = 0.f;
    bIsAiming = false;

    GunClass = AGun::StaticClass();
}

void AMyFPSPawn::BeginPlay()
{
    Super::BeginPlay();

    if (APlayerController* PC = Cast<APlayerController>(GetController()))
    {
        SmoothedCameraRotation = PC->GetControlRotation();
        PreviousControlYaw = PC->GetControlRotation().Yaw;
        PreviousControlPitch = PC->GetControlRotation().Pitch;
    }
    CameraComponent->SetFieldOfView(BaseFOV);
    BodycamLens->InitLens(CameraComponent);

    if (GunClass)
    {
        FActorSpawnParameters Params;
        Params.Owner = this;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

        CurrentGun = GetWorld()->SpawnActor<AGun>(GunClass, Params);
        if (CurrentGun)
        {
            CurrentGun->EquipToCamera(CameraComponent);
            CurrentGun->SetOwner(this);
            Guns.Add(CurrentGun);
        }
    }

    CurrentHealth = MaxHealth;
    bIsDead = false;

    SetupArms();

    // Constant bodycam mic hiss (the imported wave is set to loop)
    if (USoundBase* Amb = AHRealism::Best(AmbienceSound))
    {
        AmbienceComponent = UGameplayStatics::SpawnSound2D(this, Amb, AmbienceVolume);
    }
    // Breathing loop: always running, faded in and out with how tired you are
    if (USoundBase* Breath = AHRealism::Best(BreathSound))
    {
        BreathComponent = UGameplayStatics::SpawnSound2D(this, Breath, 0.01f, 1.f, 0.f, nullptr, false, false);
    }
    // Heartbeat loop: only heard when you're scared; faster (pitched up) the more scared you are
    if (USoundBase* Heart = AHRealism::Best(HeartbeatSound))
    {
        HeartbeatComponent = UGameplayStatics::SpawnSound2D(this, Heart, 0.01f, 1.f, 0.f, nullptr, false, false);
    }
    // died and come back, or come up from the floor below
    if (UAHMemory* Memory = UAHMemory::Get(this)) Memory->Wake(this);
}

FRotator AMyFPSPawn::GetEyeRotation() const
{
    return CameraComponent ? CameraComponent->GetComponentRotation() : GetViewRotation();
}

FVector AMyFPSPawn::GetPawnViewLocation() const
{
    return CameraComponent ? CameraComponent->GetComponentLocation() : GetActorLocation();
}

// ------------------------------------------------------------------ visibility (stealth)

bool AMyFPSPawn::IsTorchShiningAt(const FVector& Point) const
{
    if (!Torch || !Torch->IsTorchOn() || Torch->Intensity <= 1.f)
    {
        return false;
    }
    const FVector From = Torch->GetComponentLocation();
    const FVector To = Point - From;
    const float Dist = To.Size();
    if (Dist < 1.f || Dist > Torch->AttenuationRadius)
    {
        return false;
    }
    const float CosAngle = FVector::DotProduct(Torch->GetForwardVector(), To / Dist);
    return CosAngle >= FMath::Cos(FMath::DegreesToRadians(Torch->BeamHalfAngle));
}

void AMyFPSPawn::UpdateVisibility(float DeltaTime)
{
    VisibilityTimer -= DeltaTime;
    if (VisibilityTimer > 0.f)
    {
        return;
    }
    VisibilityTimer = 0.2f;   // a few times a second is plenty

    UWorld* World = GetWorld();
    const FVector Me = GetActorLocation();
    float Light = AmbientVisibility;

    // Every lamp in range that can actually see us adds to how lit we are (inverse-square-ish falloff).
    for (TObjectIterator<ULocalLightComponent> It; It; ++It)
    {
        const ULocalLightComponent* Lamp = *It;
        if (!Lamp || Lamp->GetWorld() != World || Lamp == Torch || !Lamp->IsVisible() || Lamp->Intensity <= 0.f)
        {
            continue;
        }
        if (CurrentGun && Lamp->GetOwner() == CurrentGun)
        {
            continue;   // the muzzle flash doesn't count
        }
        const FVector LampLoc = Lamp->GetComponentLocation();
        const float Radius = Lamp->AttenuationRadius;
        const float Dist = FVector::Dist(LampLoc, Me);
        if (Radius <= 0.f || Dist >= Radius)
        {
            continue;
        }
        if (const USpotLightComponent* Spot = Cast<USpotLightComponent>(Lamp))
        {
            const FVector ToMe = (Me - LampLoc) / FMath::Max(Dist, 1.f);
            if (FVector::DotProduct(Spot->GetForwardVector(), ToMe) < FMath::Cos(FMath::DegreesToRadians(Spot->OuterConeAngle)))
            {
                continue;
            }
        }
        FHitResult Hit;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerLightCheck), false, this);
        if (const AActor* LampOwner = Lamp->GetOwner())
        {
            Params.AddIgnoredActor(LampOwner);
        }
        if (World->LineTraceSingleByChannel(Hit, LampLoc, Me, ECC_Visibility, Params))
        {
            continue;   // in its shadow
        }
        const float Falloff = FMath::Square(1.f - FMath::Square(Dist / Radius));
        Light += Falloff * LampVisibility;
    }

    if (Torch && Torch->IsTorchOn())
    {
        Light += TorchVisibility;
    }
    if (bIsCrouching)
    {
        Light *= 0.7f;
    }
    if (PlanarVelocity.Size() > WalkSpeed * 1.2f)
    {
        Light += 0.1f;   // movement catches the eye
    }
    Visibility = FMath::Clamp(Light, 0.f, 1.f);
}

// ------------------------------------------------------------------ footsteps / breathing

void AMyFPSPawn::PlayFootstep(float Volume, bool bLanding)
{
    const float HalfHeight = CapsuleComponent->GetScaledCapsuleHalfHeight();
    const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, HalfHeight);
    AHRealism::ESurface Surface = AHRealism::SurfaceUnder(GetWorld(), Feet, 30.f, this);
    if (AAHDrip::IsWet(GetWorld(), Feet)) Surface = AHRealism::ESurface::Wet;
    const AHRealism::FSurfaceInfo& Info = AHRealism::Info(Surface);

    USoundBase* Sound = AHRealism::RandomVariant(Info.FootstepSound, Info.FootstepVariants);
    if (!Sound && FootstepSounds.Num() > 0)
    {
        Sound = FootstepSounds[FMath::RandRange(0, FootstepSounds.Num() - 1)].LoadSynchronous();
    }
    if (Sound)
    {
        AHRealism::PlayOwn(this, Sound, Feet, Volume * FootstepVolume * FMath::Clamp(Info.FootstepLoudness, 0.6f, 1.3f),
            FMath::FRandRange(0.92f, 1.08f));
    }

    // it comes up through him into the camera as well
    if (Mic) Mic->Step(bLanding ? FMath::Min(1.f, Volume) : (bIsRunning ? 0.85f : (bIsCrouching ? 0.06f : 0.24f)) * FMath::Min(1.f, Volume + 0.3f));
    if (bLanding || bIsRunning) KnockCamera(CrookedPerStep * (bLanding ? 4.f * Volume : 1.f));

    // Enemies hear it: louder running, on metal, landing; silent sneaking
    float Range = bLanding ? LandNoiseRange * Volume
        : (bIsCrouching ? CrouchNoiseRange : (bIsRunning ? SprintNoiseRange : WalkNoiseRange));
    Range *= Info.FootstepLoudness;
    if (Range > 1.f)
    {
        AEnemy::ReportNoise(this, Feet, Range, this);
    }
}

void AMyFPSPawn::UpdateFootsteps()
{
    // One step per head-bob cycle, landing on the bottom of the bob (sin = -1 at 1.5 pi)
    if (!bEnableHeadBob || !bIsOnGround || bIsSliding)
    {
        bHasShuffleYaw = false;
        return;
    }

    // Turning on the spot: the feet have to shuffle round under you every so often
    if (const AController* C = GetController())
    {
        const float Yaw = static_cast<float>(C->GetControlRotation().Yaw);
        if (bHasShuffleYaw && PlanarVelocity.SizeSquared() < FMath::Square(40.f))
        {
            ShuffleYawAccum += FMath::Abs(FMath::FindDeltaAngleDegrees(LastShuffleYaw, Yaw));
            if (ShuffleYawAccum > TurnShuffleDegrees)
            {
                ShuffleYawAccum = 0.f;
                PlayFootstep(bIsCrouching ? 0.15f : 0.35f);
                BodyDipVel -= 9.f;
                KickGun(0.35f, false);
            }
        }
        else
        {
            ShuffleYawAccum = 0.f;
        }
        LastShuffleYaw = Yaw;
        bHasShuffleYaw = true;
    }

    const int32 StepIndex = FMath::FloorToInt((HeadBobTimer + 0.5f * UE_PI) / (2.f * UE_PI));
    if (StepIndex != LastStepIndex)
    {
        LastStepIndex = StepIndex;
        float Vol = 0.7f;
        if (bIsRunning)   Vol = 1.f;
        if (bIsCrouching) Vol = 0.3f;
        PlayFootstep(Vol);
        StepSide = StepIndex;                       // odd = the right foot (it lands at 3/4 pi of the stride)
        KnockHead((StepIndex & 1) != 0);
        StepTiming = 1.f + StepTimingSpread * FMath::Clamp(FMath::FRandRange(-1.f, 1.f) + FMath::FRandRange(-1.f, 1.f), -1.8f, 1.8f);
        ArmSwingWanted = 1.f + ArmSwingSpread * FMath::Clamp(FMath::FRandRange(-1.f, 1.f) + FMath::FRandRange(-1.f, 1.f), -1.8f, 1.8f);
        KickGun(bIsRunning ? 1.6f : (bIsCrouching ? 0.45f : 1.f), false);
    }
}

bool AMyFPSPawn::bBodycamLook() const
{
    return BodycamLens && BodycamLens->IsBodycamLook();
}

void AMyFPSPawn::KnockCamera(float Degrees)
{
    if (!bBodycamLook() || Degrees <= 0.f) return;
    // it mostly slips the way it's already slipping
    const float Way = CrookedTo.X == 0. ? (FMath::RandBool() ? 1.f : -1.f) : (CrookedTo.X > 0. ? 1.f : -1.f);
    CrookedTo += FVector(Way * FMath::FRandRange(-0.35f, 1.f), FMath::FRandRange(-0.75f, 0.35f), FMath::FRandRange(-0.4f, 0.4f)) * Degrees;
    CrookedTo = CrookedTo.BoundToBox(FVector(-CrookedMost, -CrookedMost * 0.5, -CrookedMost * 0.4), FVector(CrookedMost, CrookedMost * 0.35, CrookedMost * 0.4));
    StrapVel += FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0.6f * FMath::FRandRange(-1.f, 1.f)) * (Degrees * 70.f);
}

void AMyFPSPawn::TickStrap(float DeltaTime)
{
    if (!bBodycamLook())
    {
        Crooked = CrookedTo = Strap = StrapVel = FVector::ZeroVector;
        return;
    }
    const float Dt = FMath::Clamp(DeltaTime, 0.f, 0.05f);
    // the case rattling in its clip
    {
        const float K = 2.f * UE_PI * 7.f;
        const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt / 0.006f), 1, 9);
        const float H = Dt / static_cast<float>(Steps);
        for (int32 i = 0; i < Steps; ++i)
        {
            StrapVel += (Strap * (-K * K) - StrapVel * (2.f * 0.28f * K)) * H;
            Strap += StrapVel * H;
        }
        Strap = Strap.BoundToCube(5.);
    }
    Crooked = FMath::VInterpTo(Crooked, CrookedTo, Dt, 7.f);

    // it works its own way back down once he's stopped throwing it about
    const float Still = bIsRunning || bGrabbed ? 0.f : 1.f;
    CrookedTo = FMath::VInterpTo(CrookedTo, FVector::ZeroVector, Dt, 0.55f * Still);
}

void AMyFPSPawn::TickScuffs(float DeltaTime)
{
    ScuffWait -= DeltaTime;
    const FVector Now = PlanarVelocity;
    ScuffWay = FMath::VInterpTo(ScuffWay, Now, DeltaTime, 6.f);          // where he was going a moment ago
    const float Change = static_cast<float>((Now - ScuffWay).Size());
    if (ScuffWait > 0.f || !bIsOnGround || bIsCrouching || bIsDead || Change < WalkSpeed * 0.72f) return;
    ScuffWait = FMath::FRandRange(0.38f, 0.6f);
    const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, CapsuleComponent->GetScaledCapsuleHalfHeight());
    const TCHAR* Name = AHRealism::Info(AHRealism::SurfaceUnder(GetWorld(), Feet, 30.f, this)).ScuffSound;
    const float Hard = FMath::Clamp(Change / FMath::Max(RunSpeed, 1.f), 0.3f, 1.f);
    AHRealism::PlayOwn(this, AHRealism::RandomVariant(Name, 5), Feet, 0.75f * Hard, FMath::FRandRange(0.9f, 1.1f));
    if (Hard > 0.7f) AEnemy::ReportNoise(this, Feet, 420.f * Hard, this);
}

void AMyFPSPawn::KnockHead(bool bRightFoot)
{
    if (!bRealGait)
    {
        return;
    }
    // the kick that makes the spring peak at StepKnock (0.59 = what the damping leaves of it by then)
    const float Effort = (bIsRunning ? StepKnockRun : (bIsCrouching ? 0.4f : 1.f))
        * FMath::Clamp(static_cast<float>(PlanarVelocity.Size()) / FMath::Max(WalkSpeed, 1.f), 0.3f, 1.f)
        * FMath::Lerp(1.f, 0.5f, AimAlpha) * HeadMotion * FMath::FRandRange(0.8f, 1.2f);
    KnockVel += FVector(StepKnock.X, StepKnock.Y * (bRightFoot ? 1.f : -1.f), StepKnock.Z) * (Effort * 2.f * UE_PI * StepKnockHz / 0.59f);
}

void AMyFPSPawn::UpdateBreathing(float DeltaTime)
{
    // Heavier the more tired (and the more hurt) you are; builds fast, settles slowly
    const float Tired = 1.f - Stamina / FMath::Max(MaxStamina, 1.f);
    const float Hurt = 1.f - CurrentHealth / FMath::Max(MaxHealth, 1.f);
    const float Target = bIsDead ? 0.f : FMath::Clamp(Tired * 1.25f - 0.15f + Hurt * 0.35f + Fear * 0.4f, 0.f, 1.f);
    BreathLevel = FMath::FInterpTo(BreathLevel, Target, DeltaTime, Target > BreathLevel ? 1.2f : 0.25f);

    if (BreathComponent)
    {
        BreathComponent->SetVolumeMultiplier(FMath::Max(0.01f, BreathVolume * BreathLevel));
        BreathComponent->SetPitchMultiplier(0.92f + 0.2f * BreathLevel);
    }

    // The chest itself. At rest it's a breath every four seconds: in, out, and a wait. Blown, it's one a second and there's no wait
    {
        const float Aloud = (0.92f + 0.2f * BreathLevel) * HeardBreathsPerSecond;
        HeardPhase = FMath::Frac(HeardPhase + Aloud * DeltaTime);
        const bool bWithIt = BreathComponent && BreathLevel > 0.14f;
        const float Usual = bWithIt ? Aloud : FMath::Lerp(0.24f, 0.45f, BreathLevel / 0.14f);
        BreathRate = FMath::FInterpTo(BreathRate, Usual, DeltaTime, 1.1f);
        float Rate = BreathRate;
        if (bWithIt)
        {
            // fall in with what you can hear, without a jump
            float Off = HeardPhase - BreathPhase;
            Off -= FMath::RoundToFloat(Off);
            Rate = FMath::Max(BreathRate + Off * 1.4f, 0.12f);
        }
        BreathPhase = FMath::Frac(BreathPhase + Rate * DeltaTime);
        const float Hard = FMath::Clamp((BreathRate - 0.24f) / 0.6f, 0.f, 1.f);
        const float InEnd = FMath::Lerp(0.36f, 0.42f, Hard), OutEnd = FMath::Lerp(0.80f, 0.97f, Hard);
        const float Full = BreathPhase < InEnd ? FMath::SmoothStep(0.f, 1.f, BreathPhase / InEnd) : 1.f - FMath::SmoothStep(0.f, 1.f, (BreathPhase - InEnd) / (OutEnd - InEnd));
        BreathNow = 2.f * Full - 1.f;
        // how fast it's coming out: nothing, then most of it early on
        const float Through = (BreathPhase - InEnd) / (OutEnd - InEnd);
        BreathOut = Through > 0.f && Through < 1.f ? FMath::Sin(UE_PI * FMath::Pow(Through, 0.7f)) : 0.f;
    }

    // ...and in the cold you can see it
    ColdCheck -= DeltaTime;
    if (ColdCheck <= 0.f)
    {
        ColdCheck = 0.25f;
        ColdNow = AAHCold::At(GetWorld(), GetPawnViewLocation());
    }
    NextMist -= DeltaTime;
    if (ColdNow > 0.05f && BreathOut > 0.12f && NextMist <= 0.f && !bIsDead && CameraComponent)
    {
        NextMist = FMath::Lerp(0.15f, 0.085f, BreathLevel);
        if (!BreathFx)
        {
            BreathFx = NewObject<UAHFxComponent>(this, TEXT("BreathFx"));
            BreathFx->PuffMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Surfaces/Air/M_AH_Breath.M_AH_Breath")));
            BreathFx->MaxPuffs = 30;
            BreathFx->PuffRise = 7.f;
            BreathFx->RegisterComponent();
        }
        const FTransform Eye = CameraComponent->GetComponentTransform();
        const FVector Mouth = Eye.TransformPositionNoScale(FVector(13.f, FMath::FRandRange(-1.f, 1.f), -9.5f));
        const FVector Blow = Eye.TransformVectorNoScale(FVector(1.f, FMath::FRandRange(-0.14f, 0.10f), -0.20f + FMath::FRandRange(-0.08f, 0.08f)));
        // it goes half a metre and more, out to where the torch gets it
        const FVector Vel = PlanarVelocity * 0.85f + Blow * FMath::Lerp(190.f, 320.f, BreathLevel) * (0.6f + 0.6f * BreathOut);
        // what light there is on it where it's going: the torch's, and the room's. A cloud's about as bright as a grey wall would be there
        const float Lux = FMath::Min(Torch ? Torch->LuxAt(Mouth + Vel * 0.16f) * MistInTorch : 0.f, 90.f) + 0.6f + 9.f * GetVisibility01();
        BreathFx->Puff(Mouth, Vel, 7.f, FMath::Lerp(44.f, 62.f, BreathLevel) * FMath::FRandRange(0.8f, 1.2f), FMath::Lerp(2.1f, 1.3f, BreathLevel) * FMath::FRandRange(0.85f, 1.2f),
            0.5f * MistOpacity * ColdNow * BreathOut * (0.75f + 0.5f * BreathLevel), FLinearColor(1.f, 0.98f, 0.95f) * (Lux * 0.12f));       // (big, thin and grey: it was a small blue flame down by his wrist)
    }

    // Panting gives you away to anything close
    BreathNoiseTimer -= DeltaTime;
    if (BreathLevel > 0.45f && BreathNoiseTimer <= 0.f)
    {
        BreathNoiseTimer = 1.f;
        AEnemy::ReportNoise(this, GetPawnViewLocation(), BreathNoiseRange * BreathLevel, this);
    }

    // Bodycam mic auto-gain recovering after a gunshot
    AmbienceDuck = FMath::FInterpTo(AmbienceDuck, 1.f, DeltaTime, 1.5f);
    if (AmbienceComponent)
    {
        AmbienceComponent->SetVolumeMultiplier(AmbienceVolume * AmbienceDuck * AHRealism::Hearing(this));
    }
}

// ------------------------------------------------------------------ interaction

void AMyFPSPawn::UpdateFocus()
{
    if (BodycamLens && BodycamLens->IsFrameHeld())
    {
        return;
    }
    Focused.Reset();
    if (bIsDead || !CameraComponent)
    {
        return;
    }
    // A slightly fat ray so small things (a magazine on the floor) aren't fiddly to pick up
    const FVector From = CameraComponent->GetComponentLocation();
    const FVector To = From + CameraComponent->GetForwardVector() * 380.f;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(InteractTrace), false, this);
    if (CurrentGun) Params.AddIgnoredActor(CurrentGun);
    if (Melee && Melee->GetWeapon()) Params.AddIgnoredActor(Melee->GetWeapon());

    FHitResult Hit;
    const bool bHit = GetWorld()->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(6.f), Params);
    if (bHit)
    {
        AAHInteractable* Thing = Cast<AAHInteractable>(Hit.GetActor());
        if (Thing && Hit.Distance <= Thing->GetInteractRange())
        {
            Focused = Thing;
            return;
        }
    }

    // Something small in a basin or among the clutter: the rim is always in the way of the fat ray, but you can see it
    {
        const FVector View = CameraComponent->GetForwardVector();
        double Nearest = 0.975;         // within about 13 degrees of where you're looking
        for (TActorIterator<AAHInteractable> It(GetWorld()); It; ++It)
        {
            // anything that isn't for picking up (a telephone, a key in a wall) has to be looked at a bit harder. Doors are big enough
            const bool bSmall = It->IsA<AAHPickup>();
            if (!bSmall && It->IsA<AAHDoor>()) continue;
            const FVector At = It->GetActorLocation() + FVector(0.f, 0.f, bSmall ? 3.f : 6.f), Way = At - From;
            const double Far = Way.Size(), On = FVector::DotProduct(Way / FMath::Max(Far, 1.), View);
            if (Far > It->GetInteractRange() || On < Nearest || (!bSmall && (On < 0.990 || It->GetPrompt(this).IsEmpty()))) continue;
            FHitResult Rim;
            if (GetWorld()->LineTraceSingleByChannel(Rim, From, At, ECC_Visibility, Params) && Rim.GetActor() != *It && Rim.Distance < Far - 5.) continue;
            Nearest = On;
            Focused = *It;
        }
        if (Focused.IsValid())
        {
            return;
        }
    }

    // Mission consoles/cards can sit right behind a prop collider (console shell, dead operator);
    // allow F to focus the aimed mission point when the player is looking right at its housing.
    {
        const FVector Forward = CameraComponent->GetForwardVector();
        AFacilityInteractionPoint* BestPoint = nullptr;
        float BestScore = -1.f;
        for (TActorIterator<AFacilityInteractionPoint> It(GetWorld()); It; ++It)
        {
            AFacilityInteractionPoint* Point = *It;
            if (!Point || Point->IsCompleted())
            {
                continue;
            }
            const FVector DevLoc = Point->GetDeviceLocation();
            const FVector ToDev = DevLoc - From;
            const float DevDist = static_cast<float>(ToDev.Size());
            if (DevDist < 1.f || DevDist > Point->GetInteractRange())
            {
                continue;
            }
            const float Facing = static_cast<float>(FVector::DotProduct(Forward, ToDev / DevDist));
            if (Facing < 0.65f)
            {
                continue;
            }
            const bool bClearOrHousing = !bHit
                || FVector::Dist(Hit.ImpactPoint, DevLoc) <= 125.f
                || Hit.Distance >= DevDist - 35.f;
            if (!bClearOrHousing)
            {
                continue;
            }
            const float Score = Facing * 2.f - DevDist / FMath::Max(Point->GetInteractRange(), 1.f);
            if (Score > BestScore)
            {
                BestScore = Score;
                BestPoint = Point;
            }
        }
        if (BestPoint)
        {
            Focused = BestPoint;
        }
    }

    // In the lift there's only one thing to press, wherever you happen to be looking
    if (!Focused.IsValid())
    {
        for (TActorIterator<AAHLift> It(GetWorld()); It; ++It)
        {
            if (It->IsWaitingFor(this))
            {
                Focused = *It;
                break;
            }
        }
    }
}

void AMyFPSPawn::Interact()
{
    if (SkipDying())
    {
        return;
    }
    UpdateFocus();
    if (AAHInteractable* Thing = Focused.Get())
    {
        Thing->Interact(this);
    }
    else if (Lure.IsValid())
    {
        DropLure(false);
    }
    else if (AEnemy* Body = FindCarcass())
    {
        EatFrom(Body);
    }
    else if (Stamp && Stamp->CanStamp())
    {
        Stamp->Stamp();
    }
    else if (AAHLeftover* On = HasArm(true) ? nullptr : UGrappleComponent::OnThroat(GetWorld()))
    {
        On->Struggle(0.2f);         // no hand to take it off with: anything you've got
        AddArmKick(FVector(-50.f, -10.f, 30.f), FVector(12.f, -14.f, 0.f));
        AddViewKick(1.8f);
    }
    else if (Grapple && Grapple->CanBite())
    {
        Grapple->Bite();
    }
}

AEnemy* AMyFPSPawn::FindCarcass() const
{
    if (bIsDead || bInScene || bGrabbed || GetWorld()->GetTimeSeconds() < NextBite)
    {
        return nullptr;
    }
    const FVector Eye = GetPawnViewLocation(), View = GetEyeRotation().Vector();
    AEnemy* Best = nullptr;
    double Most = 0.80;
    for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
    {
        // (anybody else's meat comes off in pieces first)
        if (It->GetMeat() == EAHMeat::Plain || !It->CanEatFrom() || FVector::DistSquared(It->GetActorLocation(), Eye) > FMath::Square(260.)) continue;
        const AAHLeftover* Arm = Cast<AAHLeftover>(*It);
        const FVector P = Arm ? Arm->ClosestPoint(Eye + View * 130.f) : It->GetActorLocation();
        const double On = FVector::DotProduct((P - Eye).GetSafeNormal(), View);
        if (On > Most && FVector::Dist2D(P, GetActorLocation()) < 135.)
        {
            Most = On;
            Best = *It;
        }
    }
    return Best;
}

void AMyFPSPawn::EatFrom(AEnemy* Body)
{
    NextBite = GetWorld()->GetTimeSeconds() + 0.9f;
    ++Body->Eaten;
    if (UAHStory* Story = UAHStory::Get(this)) ++Story->Eaten;
    Eat(16.f);
    if (ArmForm) ArmForm->Swallow(Body->GetMeat());
    // down to it, and your head pulls back with something in your teeth
    Stoop(58.f, 0.75f);
    AddBodyDip(-60.f);
    AddViewKick(2.2f);
    const FVector Mouth = GetPawnViewLocation() + GetActorForwardVector() * 18.f - FVector(0.f, 0.f, 45.f);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Flesh_Tear"), 4), Mouth, 0.6f, 1.25f, 800.f);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, Mouth, 0.7f, 600.f);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        Fx->Blood(Mouth, FVector(0.f, 0.f, -40.f), 7, 0.6f);
    }
    AEnemy::ReportNoise(this, Mouth, 350.f, this);
}

FString AMyFPSPawn::GetInteractPrompt() const
{
    const AAHInteractable* Thing = Focused.Get();
    if (!Thing && Lure.IsValid())
    {
        return FString();
    }
    if (!Thing && FindCarcass())
    {
        return TEXT("Eat some");
    }
    if (!Thing && Stamp && Stamp->CanStamp())
    {
        return Stamp->GetPrompt();
    }
    if (!Thing && !HasArm(true) && UGrappleComponent::OnThroat(GetWorld()))
    {
        return TEXT("Claw it off");
    }
    if (!Thing && Grapple && Grapple->CanBite())
    {
        return TEXT("Eat");
    }
    return Thing ? Thing->GetPrompt(this) : FString();
}

bool AMyFPSPawn::CanTakeMagazine() const
{
    return CanTakeAmmo(0);
}

bool AMyFPSPawn::TakeMagazine(int32 Rounds)
{
    return TakeAmmo(0, Rounds);
}

AGun* AMyFPSPawn::GunOf(int32 Which) const
{
    for (const TObjectPtr<AGun>& One : Guns) if (One && static_cast<int32>(One->GetKind()) == Which) return One;
    return nullptr;
}

bool AMyFPSPawn::CanTakeAmmo(int32 Which) const
{
    const AGun* For = GunOf(Which);
    return For && For->CanAddSpareMag();
}

bool AMyFPSPawn::TakeAmmo(int32 Which, int32 Rounds)
{
    AGun* For = GunOf(Which);
    return For && For->AddSpareMag(Rounds);
}

AGun* AMyFPSPawn::MakeGun(int32 Which)
{
    if (AGun* Had = GunOf(Which)) return Had;
    AGun* New = GetWorld() ? GetWorld()->SpawnActorDeferred<AGun>(GunClass ? GunClass.Get() : AGun::StaticClass(), FTransform::Identity, this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn) : nullptr;
    if (!New) return nullptr;
    New->SetKind(static_cast<EAHGun>(FMath::Clamp(Which, 0, static_cast<int32>(EAHGun::Count) - 1)));
    New->FinishSpawning(FTransform::Identity);
    New->EquipToCamera(CameraComponent);
    New->SetGunHidden(true);
    Guns.Add(New);
    return New;
}

void AMyFPSPawn::HoldGun(AGun* Next)
{
    if (!Next || Next == CurrentGun) return;
    if (CurrentGun) CurrentGun->SetGunHidden(true);
    CurrentGun = Next;
    CurrentGun->BringUp();
    bIsAiming = false;
    if (OperatorArms) OperatorArms->SetSources(CurrentGun, Melee);
}

bool AMyFPSPawn::CanUseBandage() const
{
    return !bIsDead && CurrentHealth + PendingHeal < MaxHealth - 1.f;
}

bool AMyFPSPawn::UseBandage(float Amount)
{
    if (!CanUseBandage())
    {
        return false;
    }
    // Takes effect over a few seconds, not instantly
    PendingHeal = FMath::Min(PendingHeal + Amount, MaxHealth - CurrentHealth);
    return true;
}

bool AMyFPSPawn::CanTakeBattery() const
{
    return bHasTorch && Torch && Torch->CanAddBattery();
}

bool AMyFPSPawn::TakeBattery(float Amount)
{
    return Torch && Torch->AddBattery(Amount);
}

// ------------------------------------------------------------------ fear

void AMyFPSPawn::UpdateFear(float DeltaTime)
{
    // What's scaring you, checked a few times a second
    FearScanTimer -= DeltaTime;
    if (FearScanTimer <= 0.f)
    {
        FearScanTimer = 0.25f;

        // Something hunting you nearby is the worst; something searching close by, or just
        // wandering right next to you in the dark, less so.
        float Threat = 0.f;
        const FVector Me = GetActorLocation();
        for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
        {
            const AEnemy* Enemy = *It;
            if (!Enemy || Enemy->IsDead())
            {
                continue;
            }
            const float Dist = static_cast<float>(FVector::Dist(Enemy->GetActorLocation(), Me));
            if (Dist > FearEnemyRange)
            {
                continue;
            }
            const float Close = 1.f - Dist / FMath::Max(FearEnemyRange, 1.f);
            float Weight = 0.f;
            switch (Enemy->GetState())
            {
            case EAIState::Chase:
            case EAIState::Attack: Weight = 0.35f + 0.65f * Close; break;
            case EAIState::Search: Weight = 0.45f * Close; break;
            default:               Weight = 0.2f * Close * Close; break;
            }
            Threat = FMath::Max(Threat, Weight);
        }

        const float Presence = BodycamLens ? BodycamLens->GetInterference() * 0.9f : 0.f;   // the Gaunt's pull
        const float Dark = Visibility < 0.25f ? 0.15f : 0.f;
        const float Hurt = 1.f - CurrentHealth / FMath::Max(MaxHealth, 1.f);
        FearTarget = bIsDead ? 0.f : FMath::Clamp(FMath::Max(Threat, Presence) + Dark + Hurt * 0.35f, 0.f, 1.f);
    }

    // Builds fast, fades slowly - your heart keeps going for a while after a scare
    if (FearTarget > Fear)
        Fear = FMath::Min(FearTarget, Fear + FearRiseRate * DeltaTime);
    else
        Fear = FMath::Max(FearTarget, Fear - FearFallRate * DeltaTime);

    if (HeartbeatComponent)
    {
        const float Audible = FMath::SmoothStep(0.15f, 0.7f, Fear);
        HeartbeatComponent->SetVolumeMultiplier(FMath::Max(0.01f, HeartbeatVolume * Audible));
        HeartbeatComponent->SetPitchMultiplier(1.f + 0.6f * Fear);   // ~66 bpm calm -> ~105 bpm terrified
    }
    if (BodycamLens)
    {
        BodycamLens->SetStress(Fear);
        BodycamLens->SetHurt(1.f - CurrentHealth / FMath::Max(MaxHealth, 1.f));
    }
    FearWobbleTime += DeltaTime * (5.f + 7.f * Fear);
}

// ------------------------------------------------------------------ arms

void AMyFPSPawn::SetupFirstPersonRendering()
{
    // Camera side of UE 5.9 first-person rendering (the arms/gun/melee mark themselves FirstPerson).
    // Camera physics are untouched: this only changes how those primitives are drawn.
    if (!CameraComponent) return;
    CameraComponent->SetEnableFirstPersonFieldOfView(false);   // same projection as the world: truthful sights
    CameraComponent->SetEnableFirstPersonScale(bFirstPersonRendering);
    CameraComponent->SetFirstPersonScale(FMath::Clamp(FirstPersonScale, 0.1f, 1.f));
    if (ArmsMesh)
    {
        ArmsMesh->SetFirstPersonPrimitiveType(bFirstPersonRendering
            ? EFirstPersonPrimitiveType::FirstPerson : EFirstPersonPrimitiveType::None);
    }
}

void AMyFPSPawn::SetupArms()
{
    // Preferred: the IK-driven Containment Operator arms (grip the gun and the melee weapons)
    if (OperatorArms)
    {
        OperatorArms->SetSources(CurrentGun, Melee);
        OperatorArms->bFirstPersonRendering = bFirstPersonRendering;
        bUsingOperatorArms = OperatorArms->InitOperatorArms();
    }
    SetupFirstPersonRendering();
    if (bUsingOperatorArms)
    {
        if (ArmsMesh)
        {
            ArmsMesh->SetVisibility(false);
            ArmsMesh->SetComponentTickEnabled(false);
        }
        return;
    }

    // Fallback: the old Mixamo arms, glued to the gun mesh
    if (!ArmsMesh) return;

    if (USkeletalMesh* MeshAsset = ArmsMeshAsset.LoadSynchronous())
    {
        ArmsMesh->SetSkeletalMeshAsset(MeshAsset);
    }

    // Child of the gun mesh: ApplyFirstPersonOffset moves the gun, the arms come along
    if (CurrentGun && CurrentGun->GetGunMesh())
    {
        ArmsMesh->AttachToComponent(CurrentGun->GetGunMesh(), FAttachmentTransformRules::KeepRelativeTransform);
    }

    ArmsMesh->SetRelativeLocation(ArmsOffset);
    ArmsMesh->SetRelativeRotation(ArmsRotation);
    ArmsMesh->SetRelativeScale3D(FVector(ArmsScale));

    ArmsAnimState = -1;
    UpdateArmsAnimation();
}

void AMyFPSPawn::UpdateArmsAnimation()
{
    if (bUsingOperatorArms) return;   // operator arms pose themselves
    if (!ArmsMesh || !ArmsMesh->GetSkeletalMeshAsset()) return;

    const int32 Want = (!MovementInput.IsNearlyZero() && bIsOnGround) ? 1 : 0;
    if (Want == ArmsAnimState) return;
    ArmsAnimState = Want;

    UAnimationAsset* Anim = (Want == 1) ? ArmsWalkAnim.LoadSynchronous() : ArmsIdleAnim.LoadSynchronous();
    if (!Anim) Anim = ArmsWalkAnim.LoadSynchronous();   // pistol pose beats a T-pose
    if (Anim)
    {
        ArmsMesh->PlayAnimation(Anim, true);
    }
}

// ------------------------------------------------------------------ health

float AMyFPSPawn::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent,
    AController* EventInstigator, AActor* DamageCauser)
{
    if (bIsDead || !CanBeDamaged()) return 0.f;   // no further damage once dead, or with God on
    const AEnemy* Attacker = Cast<AEnemy>(DamageCauser);
    const bool bPretend = Attacker && Attacker->IsHarmless();   // test arena: you feel the hit, it costs nothing

    const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);

    CurrentHealth -= bPretend ? 0.f : DamageAmount;
    CurrentHealth = FMath::Max(0.f, CurrentHealth);
    LastHurt = GetWorld()->GetTimeSeconds();
    if (Attacker && DamageAmount >= 4.f && OperatorArms && OperatorArms->GetSkin())
    {
        // You get an arm up in time, mostly. It's the arm that pays for it.
        Wounds->Use(OperatorArms->GetSkin(), AHMetaHuman::LoadMaterial(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Characters/Materials/MI_AH_PlayerWounds.MI_AH_PlayerWounds"))));
        const bool bLeft = HasArm(true) && FMath::RandBool();
        Wounds->Claw(bLeft, GetPawnViewLocation(), FMath::Clamp(DamageAmount / 30.f, 0.f, 1.f));
        if (UAHFxComponent* Blood = AHLimbs::Fx(this))
        {
            const FVector Arm = OperatorArms->GetSkin()->GetSocketLocation(bLeft ? TEXT("lowerarm_twist_01_l") : TEXT("lowerarm_twist_01_r"));
            Blood->Blood(Arm, (GetActorLocation() - Attacker->GetActorLocation()).GetSafeNormal() * 60.f + FVector(0.f, 0.f, 40.f), 7, 0.6f);
        }
    }
    if (Attacker && !bPretend && CurrentHealth > 0.f && DamageAmount >= 10.f && CurrentHealth < MaxHealth * ArmLossHealth && FMath::FRand() < ArmLossChance)
    {
        // it doesn't let go of what it hit
        LoseArm((Attacker->GetActorLocation() - GetActorLocation()).GetSafeNormal2D() * 240.f + FVector(0.f, 0.f, 110.f), DamageCauser);
    }

    if (USoundBase* S = AHRealism::Best(HurtSound))
    {
        AHRealism::PlayOwn(this, S, GetPawnViewLocation(), 1.f, FMath::FRandRange(0.9f, 1.05f));   // your own voice comes back off the walls
    }
    LandingShakeImpulse = FMath::Max(LandingShakeImpulse, 4.f);   // flinch
    AEnemy::ReportNoise(this, GetPawnViewLocation(), 600.f, this);   // a grunt of pain

    // Hit by something (not a fall): shoved back, the bodycam takes the knock
    if (DamageCauser && DamageCauser != this)
    {
        const float Strength = FMath::Clamp(DamageAmount / 25.f, 0.3f, 1.2f);
        FVector Away = GetActorLocation() - DamageCauser->GetActorLocation();
        Away.Z = 0.f;
        PlanarVelocity += Away.GetSafeNormal() * HitKnockback * Strength;
        LandingShakeImpulse = FMath::Max(LandingShakeImpulse, 7.f * Strength);

        KnockCamera(CrookedPerHurt * 22.f * Strength);
        // The blow goes through the body: knees buckle, the arms get shoved and the aim is knocked off
        BodyDipVel -= 30.f * Strength;
        if (CameraComponent)
        {
            const FVector LocalPush = CameraComponent->GetComponentQuat().UnrotateVector(Away.GetSafeNormal());
            SwayLocVel += LocalPush * (60.f * Strength) + FVector(0.f, 0.f, -25.f * Strength);
            SwayRotVel += FVector(FMath::FRandRange(-1.f, 0.4f), -LocalPush.Y, FMath::FRandRange(-1.f, 1.f)) * (90.f * Strength);
            if (FreeAimActive())
            {
                FreeAim += FVector2D(-LocalPush.Y * FreeAimYawDeg, FMath::FRandRange(-0.6f, 0.3f) * FreeAimPitchDeg) * (0.7f * Strength);
            }
        }
        if (BodycamLens)
        {
            BodycamLens->ForceGlitch(0.55f * Strength, true);
        }
    }

    if (CurrentHealth <= 0.f)
    {
        KilledBy = DamageCauser;
        OnDeath();
    }

    return Applied;
}

void AMyFPSPawn::OnDeath()
{
    if (bIsDead) return;
    bIsDead = true;
    DeathTime = GetWorld()->GetTimeSeconds();
    UE_LOG(LogTemp, Log, TEXT("Player has died"));

    bIsRunning = false;
    bIsAiming = false;
    bGrabbed = false;
    bInScene = false;
    if (Grapple) Grapple->LetGo();
    if (Melee) Melee->StopGuard();
    if (Lure.IsValid()) DropLure(false);
    DropFromChoir();

    // whatever was in your hand is on its own now
    const FVector Eyes = CameraComponent->GetComponentLocation(), Ahead = CameraComponent->GetForwardVector().GetSafeNormal2D(), Right = FVector::CrossProduct(FVector::UpVector, Ahead);
    const FVector Speed = PlanarVelocity * 0.6 + Ahead * FMath::FRandRange(50.f, 110.f) + Right * FMath::FRandRange(-60.f, 60.f) + FVector(0.f, 0.f, FMath::FRandRange(20.f, 70.f));
    const FVector Spin(FMath::FRandRange(-200.f, 200.f), FMath::FRandRange(-320.f, 320.f), FMath::FRandRange(-260.f, 260.f));
    if (IsMeleeEquipped())
    {
        if (AMeleeWeapon* Held = Melee->GetWeapon(); Held && !Held->IsUnarmed())
        {
            AAHDropped::Let(Held, Eyes, Speed, Spin, 1.9f);
            Held->SetActorHiddenInGame(true);
        }
    }
    else if (CurrentGun && bHasGun)
    {
        AAHDropped::Let(CurrentGun, Eyes, Speed, Spin, 0.95f);
        CurrentGun->SetGunHidden(true);
    }
    CapsuleComponent->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);        // they can stand where you're lying
    if (OperatorArms && !OperatorArms->HasWholeBody()) OperatorArms->SetVisibility(false);
    SetHandsAtRealDepth(true);
    Dying->Begin(KilledBy.Get(), static_cast<float>(Velocity.Z));

    // It says when it's over (Tick), and then the level starts again from the last thing you got done. This is for if it never does
    GetWorldTimerManager().SetTimer(TimerHandle_Respawn, this, &AMyFPSPawn::Respawn, Dying->IsGoing() ? 14.f : RespawnDelay, false);
}

bool AMyFPSPawn::SkipDying()
{
    if (!bIsDead) return false;
    if (Dying->IsGoing() && Dying->CanSkip()) Respawn();
    return true;
}

void AMyFPSPawn::Waken()
{
    WokeAt = static_cast<float>(GetWorld()->GetTimeSeconds());
}

float AMyFPSPawn::GetWaking() const
{
    // open, half shut again, open
    const float T = static_cast<float>(GetWorld()->GetTimeSeconds()) - WokeAt;
    return T > 2.f ? 1.f : FMath::SmoothStep(0.1f, 0.75f, T) * (1.f - 0.6f * FMath::Exp(-FMath::Square((T - 1.05f) / 0.16f)));
}

void AMyFPSPawn::Respawn()
{
    if (bRespawning) return;
    bRespawning = true;
    // Reloading the level also fires EndPlay on smart enemies, which saves the Q-table
    UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
}

void AMyFPSPawn::Grab(AActor* By, float Seconds)
{
    if (bIsDead || !By)
    {
        return;
    }
    bGrabbed = true;
    GrabbedBy = By;
    GrabEndTime = static_cast<float>(GetWorld()->GetTimeSeconds()) + Seconds;
    bIsRunning = false;
    bIsAiming = false;
    PlanarVelocity = FVector::ZeroVector;
    LandingShakeImpulse = FMath::Max(LandingShakeImpulse, 9.f);
}

void AMyFPSPawn::UpdateGrab(float DeltaTime)
{
    if (!bGrabbed)
    {
        return;
    }
    const AActor* By = GrabbedBy.Get();
    if (bIsDead || !By || GetWorld()->GetTimeSeconds() >= GrabEndTime)
    {
        bGrabbed = bWrestling = false;
        GrabbedBy.Reset();
        return;
    }
    PlanarVelocity = FVector::ZeroVector;
    if (bWrestling)
    {
        if (BodycamLens) BodycamLens->ReportInterference(0.35f);
        LandingShakeImpulse = FMath::Max(LandingShakeImpulse, 0.9f);
        return;
    }
    // Your head is wrenched round to look at it
    if (AController* C = GetController())
    {
        const FVector Face = By->IsA<APawn>() ? Cast<APawn>(By)->GetPawnViewLocation() : By->GetActorLocation();
        const FRotator Want = (Face - GetPawnViewLocation()).Rotation();
        C->SetControlRotation(FMath::RInterpTo(C->GetControlRotation(), Want, DeltaTime, 9.f));
    }
    if (BodycamLens)
    {
        BodycamLens->ReportInterference(1.f);
        if (FMath::FRand() < DeltaTime * 6.f)
        {
            BodycamLens->ForceGlitch(FMath::FRandRange(0.6f, 1.f), true);
        }
    }
    LandingShakeImpulse = FMath::Max(LandingShakeImpulse, 2.5f);
}

void AMyFPSPawn::SetBaseFOV(float FOV)
{
    BaseFOV = FMath::Clamp(FOV, 60.f, 130.f);
}

bool AMyFPSPawn::ProbeTop(const FVector& Dir, float Ahead, float High, FHitResult& Out) const
{
    // What's the top of whatever is that far in front of you? (a fist-sized ball let down from High above your feet)
    const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, CapsuleComponent->GetScaledCapsuleHalfHeight());
    const FVector At = Feet + Dir * Ahead;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(ProbeTop), false, this);
    if (CurrentGun) Params.AddIgnoredActor(CurrentGun);
    if (Melee && Melee->GetWeapon()) Params.AddIgnoredActor(Melee->GetWeapon());
    return GetWorld()->SweepSingleByChannel(Out, At + FVector(0.f, 0.f, High + 14.f), At + FVector(0.f, 0.f, 8.f), FQuat::Identity,
        ECC_Pawn, FCollisionShape::MakeSphere(6.f), Params) && !Out.bStartPenetrating;
}

bool AMyFPSPawn::TryStepUp(const FVector& Remaining)
{
    if (MaxStepHeight <= 0.f || Remaining.SizeSquared2D() < 0.01f)
    {
        return false;
    }
    const FVector Start = GetActorLocation();
    auto Undo = [this, &Start]()
    {
        SetActorLocation(Start, false, nullptr, ETeleportType::TeleportPhysics);
        return false;
    };

    // Up (as far as the ceiling allows), across, then back down onto the step. If that puts your head in the
    // lintel of a doorway, a smaller lift will do for the bar across its floor.
    float Raised = 0.f;
    bool bAcross = false;
    for (const float Lift : { MaxStepHeight, MaxStepHeight * 0.5f, 12.f })
    {
        AddActorWorldOffset(FVector(0.f, 0.f, Lift), true);
        Raised = static_cast<float>(GetActorLocation().Z - Start.Z);
        if (Raised >= 2.f)
        {
            AddActorWorldOffset(FVector(Remaining.X, Remaining.Y, 0.f), true);
            bAcross = FVector::Dist2D(GetActorLocation(), Start) >= Remaining.Size2D() * 0.2f;
        }
        if (bAcross) break;
        Undo();
    }
    if (!bAcross)
    {
        return false;       // still blocked: it's a wall, not a step
    }
    FHitResult Down;
    AddActorWorldOffset(FVector(0.f, 0.f, -(Raised + 2.f)), true, &Down);
    if (!Down.bBlockingHit || Down.bStartPenetrating)
    {
        return Undo();      // nothing to stand on up there
    }
    if (Cast<APawn>(Down.GetActor()) && GetActorLocation().Z - Start.Z > 40.f)
    {
        return Undo();      // you don't walk up people
    }
    if (Down.ImpactNormal.Z < WalkableFloorZ)
    {
        // The round shoulder of a sack, the edge of a tray: fine, as long as there's a top to it just ahead that a foot could reach
        FHitResult Top;
        if (!ProbeTop(Remaining.GetSafeNormal2D(), CapsuleComponent->GetScaledCapsuleRadius() * 0.8f, MaxStepHeight, Top) || Top.ImpactNormal.Z < 0.5f)
        {
            return Undo();
        }
    }
    return true;
}

void AMyFPSPawn::ShoveLoose(UPrimitiveComponent* Thing, const FHitResult& Hit)
{
    const float Mass = FMath::Max(Thing->GetMass(), 1.f);
    const FVector Way = (PlanarVelocity.GetSafeNormal2D() - Hit.Normal.GetSafeNormal2D()).GetSafeNormal2D();
    const float Into = static_cast<float>(FVector::DotProduct(PlanarVelocity, Way));
    if (Into < 5.f)
    {
        return;
    }
    // Your weight against its weight: a chair goes where you go, a laden trolley takes some leaning on
    const float Give = FMath::Clamp(30.f / Mass, 0.35f, 1.f);
    const FVector Middle = Thing->GetCenterOfMass();
    const FVector At(Hit.ImpactPoint.X, Hit.ImpactPoint.Y, FMath::Lerp(Middle.Z, Hit.ImpactPoint.Z, 0.25));
    const float Has = static_cast<float>(FVector::DotProduct(Thing->GetPhysicsLinearVelocityAtPoint(At), Way));
    const float Wants = Into * 1.15f * Give;
    if (Wants > Has)
    {
        Thing->AddImpulseAtLocation(Way * ((Wants - Has) * Mass * 0.8f), At);
    }
    PlanarVelocity *= FMath::Lerp(0.86f, 0.97f, Give);

    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    if (Now - LastShoveTime > 0.42f && Into > 60.f)
    {
        LastShoveTime = Now;
        const float Loud = FMath::Clamp(Into / 450.f, 0.25f, 1.f);
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Metal"), 3), Hit.ImpactPoint, 0.35f * Loud, FMath::FRandRange(0.6f, 0.8f), 1800.f);
        AEnemy::ReportNoise(this, Hit.ImpactPoint, 700.f * Loud, this);
    }
}

// ------------------------------------------------------------------ climbing on and over things

bool AMyFPSPawn::TryClamber(const FVector& Way, float MaxHigh)
{
    const FVector Dir = Way.GetSafeNormal2D();
    if (bClambering || bIsDead || bGrabbed || bInScene || bIsSliding || !bIsOnGround || Dir.IsNearlyZero() || (Grapple && Grapple->IsBusy()))
    {
        return false;
    }
    const float Radius = CapsuleComponent->GetScaledCapsuleRadius(), Half = CapsuleComponent->GetScaledCapsuleHalfHeight();
    const FVector From = GetActorLocation();
    const float Feet = static_cast<float>(From.Z) - Half;

    // The near edge of it
    FHitResult Top;
    float Ahead = Radius + 2.f;
    bool bFound = false;
    for (int32 i = 0; i < 6 && !bFound; ++i, Ahead += 8.f)
    {
        if (!ProbeTop(Dir, Ahead, MaxHigh, Top))
        {
            if (Top.bStartPenetrating) return false;                // taller than you can get up
            continue;
        }
        bFound = Top.ImpactPoint.Z - Feet > 46.f;
    }
    if (!bFound || Top.ImpactNormal.Z < 0.5f || Cast<APawn>(Top.GetActor()) || Cast<AAHInteractable>(Top.GetActor())
        || (Top.GetComponent() && Top.GetComponent()->IsSimulatingPhysics()))
    {
        return false;
    }
    const float High = static_cast<float>(Top.ImpactPoint.Z) - Feet;
    if (High > MaxHigh)
    {
        return false;
    }

    // Room to stand on it, or is it a fence?
    FHitResult Far;
    const bool bOnTop = ProbeTop(Dir, Ahead + 34.f, MaxHigh, Far) && FMath::Abs(Far.ImpactPoint.Z - Top.ImpactPoint.Z) < 22.f;
    const FVector Over(From.X, From.Y, Top.ImpactPoint.Z + Half + 5.f);
    const FVector To = Over + Dir * (bOnTop ? Ahead + 16.f : Ahead + Radius + 14.f);

    FCollisionQueryParams Params(SCENE_QUERY_STAT(Clamber), false, this);
    const FCollisionShape Body = FCollisionShape::MakeCapsule(Radius - 2.f, Half - 2.f);
    FHitResult Block;
    if (GetWorld()->SweepSingleByChannel(Block, From + FVector(0.f, 0.f, 2.f), Over, FQuat::Identity, ECC_Pawn, Body, Params)
        || GetWorld()->SweepSingleByChannel(Block, Over, To, FQuat::Identity, ECC_Pawn, Body, Params))
    {
        return false;                                               // no headroom, or something's on it
    }
    if (!GetWorld()->LineTraceSingleByChannel(Block, To, To - FVector(0.f, 0.f, Half + 420.f), ECC_Pawn, Params))
    {
        return false;                                               // and a floor on the other side
    }

    bClambering = true;
    bClamberOnTop = bOnTop;
    ClamberFrom = From;
    ClamberTo = To;
    ClamberAge = 0.f;
    ClamberTime = (0.34f + 0.0055f * High) * (bIsRunning ? 0.75f : 1.f);
    ClamberSide = FMath::RandBool() ? 1.f : -1.f;
    ClamberPush = 0.f;
    PlanarVelocity = Velocity = FVector::ZeroVector;
    BodyDipVel -= 30.f;
    SwayLocVel += FVector(-20.f, 0.f, -90.f);                       // the hands are busy
    SpendStamina(0.06f * High);
    AEnemy::ReportNoise(this, Top.ImpactPoint, bIsCrouching ? 250.f : 550.f, this);
    return true;
}

bool AMyFPSPawn::TickClamber(float DeltaTime)
{
    if (!bClambering)
    {
        return false;
    }
    if (bIsDead || bGrabbed)
    {
        bClambering = false;
        return false;
    }
    ClamberAge += DeltaTime;
    const float T = FMath::Clamp(ClamberAge / FMath::Max(ClamberTime, 0.1f), 0.f, 1.f);
    const float Up = FMath::SmoothStep(0.f, 0.62f, T), Across = FMath::SmoothStep(0.5f, 1.f, T);
    FVector At = FMath::Lerp(ClamberFrom, ClamberTo, static_cast<double>(Across));
    At.Z = FMath::Lerp(ClamberFrom.Z, ClamberTo.Z, static_cast<double>(Up));
    SetActorLocation(At, false);
    bIsOnGround = true;
    if (T >= 1.f)
    {
        bClambering = false;
        bIsOnGround = bWasOnGround = bClamberOnTop;
        FallTopZ = GetActorLocation().Z;
        PlanarVelocity = (ClamberTo - ClamberFrom).GetSafeNormal2D() * (bClamberOnTop ? 90.f : 150.f);
        Velocity = FVector::ZeroVector;
        if (bClamberOnTop) PlayFootstep(0.8f, true);
        BodyDipVel -= 22.f;
    }
    return true;
}

// ------------------------------------------------------------------ weapon slots

bool AMyFPSPawn::IsMeleeEquipped() const
{
    return Melee && Melee->IsMeleeActive();
}

FString AMyFPSPawn::GetMeleeWeaponName() const
{
    if (Melee && Melee->GetWeapon())
    {
        return Melee->GetWeapon()->GetDisplayName();
    }
    return FString();
}

void AMyFPSPawn::SpendStamina(float Amount)
{
    Stamina = FMath::Clamp(Stamina - Amount, 0.f, MaxStamina);
    TimeSinceStaminaUse = 0.f;
}

void AMyFPSPawn::SetHandsAtRealDepth(bool bReal)
{
    bHandsReal = bReal;      // eased: switching it in one frame made the light on the arms jump
}

void AMyFPSPawn::EaseHandsDepth(float DeltaTime)
{
    if (const float WantReal = bHandsReal ? 1.f : 0.f; HandsReal != WantReal && bFirstPersonRendering)
    {
        HandsReal = FMath::FInterpConstantTo(HandsReal, WantReal, DeltaTime, 4.f);
        CameraComponent->SetFirstPersonScale(FMath::Lerp(FMath::Clamp(FirstPersonScale, 0.1f, 1.f), 1.f, FMath::SmoothStep(0.f, 1.f, HandsReal)));
    }
}

void AMyFPSPawn::OnGrabbedEnemy()
{
    bIsAiming = false;
    if (Melee) Melee->StopGuard();
    if (bIsRunning) StopRun();
}

void AMyFPSPawn::GrabPressed()
{
    if (Lure.IsValid())
    {
        DropLure(true);
        return;
    }
    if (ArmForm && ArmForm->HasBone())
    {
        ArmForm->Strike();          // no hand to grab with
        return;
    }
    if (!bIsDead && !bInScene && !bGrabbed && !bIsSliding && Grapple) Grapple->PressGrab();
}

void AMyFPSPawn::GrabReleased()
{
    if (Grapple)
    {
        Grapple->SetSteering(false);
        Grapple->ReleaseGrab();
    }
}

// ------------------------------------------------------------------ disposable

bool AMyFPSPawn::HasArm(bool bLeft) const
{
    return !Limbs || !Limbs->IsReady() || Limbs->IsArmWhole(bLeft);
}

bool AMyFPSPawn::LoseArm(const FVector& Leaving, AActor* By)
{
    UAHArmsSkinComponent* Skin = OperatorArms ? OperatorArms->GetSkin() : nullptr;
    if (!Skin || !Limbs || !Limbs->IsReady() || !Limbs->IsArmWhole(true) || bIsDead)
    {
        return false;
    }
    if (Grapple) Grapple->LetGo();
    FVector Point = GetPawnViewLocation(), Dir = GetActorForwardVector();
    AHLimbs::Where(Skin, EAHLimb::ForearmL, Point, Dir);
    if (AAHTornLimb* Off = AAHTornLimb::TearFrom(this, Skin, EAHLimb::ForearmL, Limbs->GetSkin(), false, Leaving))
    {
        Off->Throw(Leaving, this);
    }
    Limbs->Lose(EAHLimb::ForearmL);
    if (ArmForm) ArmForm->Lost();
    if (UAHStory* Story = UAHStory::Get(this)) ++Story->Arms;          // they add up (AHLockdown.h)
    if (Melee) Melee->SetOffhandBusy(true, nullptr);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        Fx->Blood(Point, Dir * 190.f + FVector(0.f, 0.f, 50.f), 24, 0.7f);
        Fx->Blood(Point, Leaving * 0.5f, 12, 0.3f);
    }
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, Point, 1.f, 2600.f);
    if (USoundBase* S = AHRealism::Best(HurtSound))
    {
        AHRealism::PlayOwn(this, S, GetPawnViewLocation(), 1.4f, 0.84f);
    }
    AEnemy::ReportNoise(this, GetPawnViewLocation(), 1500.f, this);
    Fear = FMath::Min(1.f, Fear + 0.5f);
    AddViewKick(9.f);
    AddBodyDip(-85.f);
    AddArmKick(FVector(-70.f, 30.f, -40.f), FVector(-30.f, 20.f, 35.f));
    LastHurt = GetWorld()->GetTimeSeconds();
    return true;
}

/** The bone comes off at the root. It hurts just as much. */
void AMyFPSPawn::SnapBone()
{
    if (!Limbs || !ArmForm)
    {
        return;
    }
    FVector Point = GetPawnViewLocation(), Dir = GetActorForwardVector();
    Limbs->GetStump(EAHLimb::ForearmL, Point, Dir);
    // it goes on the floor as what it is
    if (const UStaticMeshComponent* Tool = Limbs->GetTool(EAHLimb::ForearmL))
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        if (AStaticMeshActor* Bit = GetWorld()->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Tool->GetComponentTransform(), Params))
        {
            UStaticMeshComponent* Shape = Bit->GetStaticMeshComponent();
            Shape->SetMobility(EComponentMobility::Movable);
            Shape->SetStaticMesh(Tool->GetStaticMesh());
            Shape->SetCollisionProfileName(TEXT("PhysicsActor"));
            Shape->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
            Shape->SetSimulatePhysics(true);
            Shape->SetPhysicsLinearVelocity(GetActorForwardVector() * 190.f + FVector(0.f, 0.f, 130.f) + GetPlanarVelocity());
            Shape->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * 260.f);
            Bit->SetLifeSpan(180.f);
        }
    }
    Limbs->Restore();
    Limbs->Lose(EAHLimb::ForearmL);
    ArmForm->Lost();
    if (Melee) Melee->SetOffhandBusy(true, nullptr);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(Point, Dir * 190.f + FVector(0.f, 0.f, 50.f), 22, 0.7f);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Break, Point, 1.f, 2600.f);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, Point, 0.8f, 2000.f);
    if (USoundBase* S = AHRealism::Best(HurtSound)) AHRealism::PlayOwn(this, S, GetPawnViewLocation(), 1.4f, 0.84f);
    AEnemy::ReportNoise(this, GetPawnViewLocation(), 1500.f, this);
    AddViewKick(9.f);
    AddBodyDip(-85.f);
    AddArmKick(FVector(-70.f, 30.f, -40.f), FVector(-30.f, 20.f, 35.f));
    LastHurt = GetWorld()->GetTimeSeconds();
}

// ------------------------------------------------------------------ the smiling woman

void AMyFPSPawn::Hear(const FString& Line, float Seconds)
{
    if (!Line.IsEmpty())
    {
        Heard = Line;
        HeardAt = static_cast<float>(GetWorld()->GetTimeSeconds());
        HeardFor = Seconds;
    }
}

void AMyFPSPawn::Suggest(const FString& Line, float Seconds)
{
    Suggestion = Line;
    SuggestedAt = static_cast<float>(GetWorld()->GetTimeSeconds());
    SuggestedFor = Seconds;
}

const FString& AMyFPSPawn::GetHeard(float& OutAlpha) const
{
    const float Age = static_cast<float>(GetWorld()->GetTimeSeconds()) - HeardAt;
    OutAlpha = FMath::Clamp(Age / 0.25f, 0.f, 1.f) * FMath::Clamp((HeardFor - Age) / 0.7f, 0.f, 1.f);
    return Heard;
}

const FString& AMyFPSPawn::GetSuggestion(float& OutAlpha) const
{
    const float Age = static_cast<float>(GetWorld()->GetTimeSeconds()) - SuggestedAt;
    OutAlpha = FMath::Clamp(Age / 0.8f, 0.f, 1.f) * FMath::Clamp((SuggestedFor - Age) / 0.6f, 0.f, 1.f);
    return Suggestion;
}

void AMyFPSPawn::ListenToHead(bool bListen)
{
    bListening = bListen;
    HeadAnswer = 0;
    Nodding = Shaking = FHeadTurn();
    if (!bListen)
    {
        SuggestedFor = FMath::Min(SuggestedFor, static_cast<float>(GetWorld()->GetTimeSeconds()) - SuggestedAt + 0.5f);
    }
}

void AMyFPSPawn::UpdateHead(float DeltaTime)
{
    if (!bListening || HeadAnswer != 0)
    {
        return;
    }
    const FRotator View = GetControlRotation();
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    // down and up again, or side to side: count the times you turn back, if they come quickly enough
    auto Follow = [Now](FHeadTurn& H, double X, double Least)
    {
        if (H.Way == 0)
        {
            if (H.Turns == 0 && H.Last < 0.f) { H.Edge = X; H.Last = 0.f; }
            if (FMath::Abs(X - H.Edge) > Least) { H.Way = X > H.Edge ? 1 : -1; H.Edge = X; H.Last = Now; }
            return;
        }
        H.Edge = H.Way > 0 ? FMath::Max(H.Edge, X) : FMath::Min(H.Edge, X);
        if ((H.Edge - X) * H.Way > Least)
        {
            H.Way = -H.Way;
            H.Edge = X;
            H.Turns = Now - H.Last < 0.9f ? H.Turns + 1 : 1;
            H.Last = Now;
        }
        else if (Now - H.Last > 1.1f)
        {
            H.Turns = 0;
        }
    };
    static double Yaw = 0.0;
    Yaw += FMath::FindDeltaAngleDegrees(FRotator::NormalizeAxis(Yaw), View.Yaw);        // unwound, so it doesn't jump at 180
    Follow(Nodding, FRotator::NormalizeAxis(View.Pitch), 3.0);
    Follow(Shaking, Yaw, 4.0);
    if (Nodding.Turns >= 3 && Nodding.Turns > Shaking.Turns) HeadAnswer = 1;
    else if (Shaking.Turns >= 3 && Shaking.Turns > Nodding.Turns) HeadAnswer = -1;
}

// ------------------------------------------------------------------ the Choir

bool AMyFPSPawn::HasBothHands() const
{
    const AMeleeWeapon* InHand = Melee && Melee->IsMeleeActive() ? Melee->GetWeapon() : nullptr;
    return HasArm(true) && HasArm(false) && (InHand ? InHand->IsUnarmed() : CurrentGun == nullptr) && !(ArmForm && ArmForm->HasBone());
}

bool AMyFPSPawn::TryChoir()
{
    AAHChoir* It = Choir.Get();
    if (!It || bOnChoir || bIsDead || bInScene || bGrabbed || ChoirHead.IsValid() || ChoirSheet.IsValid() || Stamina < 6.f
        || !(HasArm(true) || HasBothHands()) || (Grapple && Grapple->IsBusy()) || !It->Grip(this))
    {
        return false;
    }
    bOnChoir = true;
    bIsAiming = false;
    if (Melee) Melee->StopGuard();
    if (bIsRunning) StopRun();
    return true;
}

void AMyFPSPawn::HoldChoir(bool bDown, const FVector2D& Mouse)
{
    ChoirMouse = bDown ? Mouse : FVector2D::ZeroVector;
    bMouseL = bMouseR = bDown;
    if (bDown) TryChoir();
    else DropFromChoir();
}

void AMyFPSPawn::TakeFromChoir(AAHChoirSkin* Sheet, AAHChoirHead* Head)
{
    bOnChoir = false;
    ChoirSheet = Sheet;
    ChoirHead = Head;
    if (!(bMouseL && bMouseR)) DropFromChoir();
}

void AMyFPSPawn::DropFromChoir()
{
    if (bOnChoir && Choir.IsValid())
    {
        Choir->LetGo();
    }
    bOnChoir = false;
    const FVector Dir = GetEyeRotation().Vector();
    if (AAHChoirSkin* Sheet = ChoirSheet.Get()) Sheet->Drop(PlanarVelocity + Dir * 60.f);
    if (AAHChoirHead* Head = ChoirHead.Get()) Head->Throw(PlanarVelocity + Dir * 640.f + FVector(0.f, 0.f, 130.f), this);
    ChoirSheet.Reset();
    ChoirHead.Reset();
}

void AMyFPSPawn::UpdateChoir(float DeltaTime)
{
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    if (!Choir.IsValid() && Now > NextLookForChoir)
    {
        NextLookForChoir = Now + 0.7f;
        for (TActorIterator<AAHChoir> It(GetWorld()); It; ++It)
        {
            Choir = *It;
            break;
        }
    }
    AAHChoir* It = Choir.Get();
    if (bIsDead || bGrabbed)
    {
        DropFromChoir();
    }
    bCouldChoir = It && !bOnChoir && !ChoirHead.IsValid() && !ChoirSheet.IsValid() && !bIsDead && !bGrabbed && It->CanGrip(this);
    if (bOnChoir && It && !ChoirMouse.IsZero())
    {
        It->Pull(ChoirMouse * DeltaTime);
    }
    FVector L, R;
    int32 Kind = 0;
    if ((ChoirSheet.IsValid() || ChoirHead.IsValid()) && GetChoirHands(L, R, Kind))
    {
        if (AAHChoirSkin* Sheet = ChoirSheet.Get()) Sheet->Hold(L, R);
        if (AAHChoirHead* Head = ChoirHead.Get()) Head->Hold((L + R) * 0.5f, FRotator(0.f, GetEyeRotation().Yaw + 90.f, 0.f).Quaternion());        // looking back at you
    }
}

bool AMyFPSPawn::GetChoirHands(FVector& L, FVector& R, int32& Kind) const
{
    if (bOnChoir && Choir.IsValid())
    {
        Kind = Choir->GetStage() == 3 ? 1 : 0;
        Choir->GetHands(L, R);
        return true;
    }
    if (!CameraComponent || !(ChoirSheet.IsValid() || ChoirHead.IsValid()))
    {
        return false;
    }
    Kind = ChoirHead.IsValid() ? 1 : 0;
    const FTransform Cam = CameraComponent->GetComponentTransform();
    L = Cam.TransformPosition(Kind == 1 ? FVector(38.f, -10.5f, -15.f) : FVector(47.f, -17.f, -27.f));
    R = Cam.TransformPosition(Kind == 1 ? FVector(38.f, 10.5f, -15.f) : FVector(47.f, 17.f, -27.f));
    return true;
}

bool AMyFPSPawn::TakeLure(AAHLure* It)
{
    if (!It || bIsDead || bGrabbed || bInScene || !HasArm(true) || (Grapple && Grapple->IsBusy()) || bOnChoir)
    {
        if (!bIsDead && !HasArm(true)) Suggest(TEXT("You'd need a hand for that"), 3.f);
        return false;
    }
    if (Lure.IsValid()) DropLure(false);
    const bool bFirst = !bHeldALure;
    bHeldALure = true;
    Lure = It;
    if (Melee) Melee->SetOffhandBusy(true, It);
    if (bFirst) Suggest(TEXT("F puts it down. V throws it"), 5.f);
    return true;
}

void AMyFPSPawn::DropLure(bool bThrow)
{
    AAHLure* It = Lure.Get();
    Lure.Reset();
    if (Melee) Melee->SetOffhandBusy(false, nullptr);
    if (!It) return;
    const FVector Dir = GetEyeRotation().Vector();
    It->LetGo(PlanarVelocity + (bThrow ? Dir * 760.f + FVector(0.f, 0.f, 190.f) : Dir * 40.f), this);
    if (bThrow)
    {
        AddArmKick(FVector(60.f, 10.f, 20.f), FVector(-8.f, 6.f, 0.f));
        AddBodyDip(-12.f);
        AHRealism::PlayOwn(this, AHRealism::RandomVariant(TEXT("SW_Melee_Whoosh"), 3), GetPawnViewLocation(), 0.5f, 0.8f, 700.f);
    }
}

bool AMyFPSPawn::GetLureHand(FVector& Out) const
{
    if (!Lure.IsValid() || !CameraComponent) return false;
    // held out, and lower when you're not looking down
    const FTransform Flat(FRotator(FMath::Clamp(GetEyeRotation().Pitch * 0.5, -30.0, 22.0), GetEyeRotation().Yaw, 0.0), CameraComponent->GetComponentLocation());
    Out = Flat.TransformPosition(FVector(43.f, -23.f, -19.f + 1.2f * FMath::Sin(HeadBobTimer)));
    return true;
}

void AMyFPSPawn::UpdateLure()
{
    AAHLure* It = Lure.Get();
    if (!It) return;
    FVector At;
    if (bIsDead || bGrabbed || bInScene || !HasArm(true) || !GetLureHand(At))
    {
        DropLure(false);
        return;
    }
    It->Hold(At, GetEyeRotation());
}

FString AMyFPSPawn::GetChoirPrompt() const
{
    if (ChoirHead.IsValid()) return TEXT("Let go: throw it");
    if (ChoirSheet.IsValid()) return TEXT("Let go: drop it");
    const AAHChoir* It = Choir.Get();
    if (!It) return FString();
    if (bOnChoir) return TEXT("Drag the mouse away: pull");
    return bCouldChoir ? (It->GetStage() == 3 ? TEXT("Hold both mouse buttons: take its head") : TEXT("Hold both mouse buttons: get hold of its skin")) : FString();
}

void AMyFPSPawn::OfferMouth(AActor* To)
{
    MouthFor = To;
    MouthOffered = static_cast<float>(GetWorld()->GetTimeSeconds());
}

void AMyFPSPawn::TearMouth(float HowFar)
{
    MouthOpen = FMath::Max(MouthOpen, HowFar);
    const FVector At = GetPawnViewLocation() + GetEyeRotation().Vector() * 9.f - FVector(0.f, 0.f, 10.f);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        Fx->Blood(At, GetEyeRotation().Vector() * 60.f - FVector(0.f, 0.f, 60.f), 14, 0.7f);
        Fx->Feed(At, 160.f);
    }
}

void AMyFPSPawn::UpdateMouth(float DeltaTime)
{
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    const bool bSomebody = MouthFor.IsValid() && Now - MouthOffered < 0.5f;
    // it closes, but not as far as it had been
    MouthOpen = FMath::Max(MouthOpen > 0.f ? 0.35f : 0.f, MouthOpen - DeltaTime / 240.f);
    if (!bTearingMouth || !bSomebody || bIsDead)
    {
        MouthTear = bSomebody || MouthTear < 1.f ? FMath::Max(0.f, MouthTear - DeltaTime * 0.8f) : 0.f;
        if (!bSomebody) bTearingMouth = false;
        return;
    }
    const float Before = MouthTear;
    MouthTear = FMath::Min(1.f, MouthTear + DeltaTime / 3.4f);
    // slow going, then the corners give, first one and then the other
    Hobble(0.25f);
    AddViewKick(0.25f + 1.1f * MouthTear);
    AddArmKick(FVector(FMath::FRandRange(-7.f, 3.f), FMath::FRandRange(-6.f, 6.f), FMath::FRandRange(-5.f, 4.f)) * (0.25f + MouthTear), FVector(FMath::FRandRange(-3.f, 3.f), FMath::FRandRange(-3.f, 3.f), FMath::FRandRange(-4.f, 4.f)) * (0.25f + MouthTear));
    LastHurt = Now;
    CurrentHealth = FMath::Max(1.f, CurrentHealth - 26.f * DeltaTime / 3.4f);
    const FVector Lips = GetPawnViewLocation() + GetEyeRotation().Vector() * 9.f - FVector(0.f, 0.f, 10.f);
    if (Before <= 0.f)
    {
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, Lips, 1.f, 700.f);
        NextRip = 0.30f;
    }
    if (MouthTear > NextRip)
    {
        NextRip += 0.24f;
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, Lips, 0.55f + 0.45f * MouthTear, 1500.f);
        if (USoundBase* S = AHRealism::Best(HurtSound)) AHRealism::PlayOwn(this, S, GetPawnViewLocation(), 0.55f + 0.4f * MouthTear, 0.84f);
        TearMouth(MouthTear);
        AddViewKick(6.f);
    }
    MouthDrip -= DeltaTime;
    if (MouthTear > 0.3f && MouthDrip < 0.f)
    {
        MouthDrip = 0.09f;
        if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(Lips, GetEyeRotation().Vector() * 25.f - FVector(0.f, 0.f, 50.f), 1, 0.6f);
    }
    if (MouthTear >= 1.f)
    {
        TearMouth(1.f);
        bTearingMouth = false;
    }
}

void AMyFPSPawn::OwnArmPressed()
{
    if (MouthFor.IsValid() && GetWorld()->GetTimeSeconds() - MouthOffered < 0.3f)
    {
        bTearingMouth = !bIsDead && !bInScene && !bGrabbed;
        return;
    }
    bTearingOwn = !bIsDead && !bInScene && !bGrabbed && (HasArm(true) || (ArmForm && ArmForm->HasBone())) && Limbs && Limbs->IsReady() && !(Grapple && Grapple->IsBusy());
}

void AMyFPSPawn::OwnArmReleased()
{
    bTearingMouth = false;
    bTearingOwn = false;
}

void AMyFPSPawn::UpdateFlesh(float DeltaTime)
{
    if (bIsDead || !Limbs)
    {
        return;
    }
    const float Now = GetWorld()->GetTimeSeconds();
    UpdateMouth(DeltaTime);
    UpdateHead(DeltaTime);

    // Your own arm. You have to mean it.
    if (bTearingOwn && (HasArm(true) || (ArmForm && ArmForm->HasBone())))
    {
        OwnTear += DeltaTime / 1.5f;
        AddArmKick(FVector(FMath::FRandRange(-9.f, 5.f), FMath::FRandRange(-9.f, 9.f), FMath::FRandRange(-6.f, 7.f)) * (0.3f + OwnTear), FVector(FMath::FRandRange(-3.f, 3.f), FMath::FRandRange(-3.f, 3.f), FMath::FRandRange(-4.f, 4.f)) * (0.3f + OwnTear));
        AddViewKick(0.3f + 1.6f * OwnTear);
        const FVector At = GetPawnViewLocation() + GetActorForwardVector() * 30.f - FVector(0.f, 0.f, 25.f);
        if (OwnTearStage == 0)
        {
            OwnTearStage = 1;
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, At, 1.f, 900.f);
        }
        else if (OwnTearStage == 1 && OwnTear > 0.55f)
        {
            OwnTearStage = 2;
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Break, At, 1.f, 1800.f);
            if (USoundBase* S = AHRealism::Best(HurtSound)) AHRealism::PlayOwn(this, S, GetPawnViewLocation(), 0.9f, 0.95f);
        }
        if (OwnTear >= 1.f)
        {
            bTearingOwn = false;
            CurrentHealth = FMath::Max(1.f, CurrentHealth - 8.f);
            if (ArmForm && ArmForm->HasBone()) SnapBone();
            else LoseArm((CameraComponent ? CameraComponent->GetForwardVector() : GetActorForwardVector()) * 760.f + FVector(0.f, 0.f, 150.f), this);
        }
    }
    else
    {
        OwnTear = FMath::Max(0.f, OwnTear - DeltaTime * 1.5f);
        OwnTearStage = OwnTear > 0.f ? OwnTearStage : 0;
    }

    // Everything you grow has to come from somewhere
    Food = FMath::Max(0.f, Food - FoodPerMinute * DeltaTime / 60.f);
    const float Before = Limbs->GetGrown(EAHLimb::ForearmL);
    Limbs->RegrowRate = Food > 0.f ? 1.f : 0.f;
    if (!Limbs->IsArmWhole(true) && Before > 0.f && Before < 1.f)
    {
        Food = FMath::Max(0.f, Food - FoodPerArm * DeltaTime / FMath::Max(Limbs->RegrowSeconds, 1.f) * Limbs->RegrowRate);
    }
    Wounds->CloseRate = Food > 0.f ? 1.f : 0.25f;
    for (const EAHLimb Back : Limbs->TakeGrown())
    {
        if (Back == EAHLimb::ForearmL)
        {
            Wounds->Forget(TEXT("lowerarm_l"));     // new skin
            if (ArmForm) ArmForm->Grown();
            if (HasArm(true) && Melee && !(Grapple && Grapple->IsBusy())) Melee->SetOffhandBusy(false, nullptr);
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Break, GetPawnViewLocation(), 0.4f, 900.f);
            AddArmKick(FVector(12.f, -8.f, 14.f), FVector(8.f, 0.f, -10.f));
        }
    }
    if (Food > 0.f && CurrentHealth < MaxHealth && PendingHeal <= 0.f && Now - LastHurt > SelfHealDelay)
    {
        const float Heal = FMath::Min(SelfHealRate * DeltaTime, MaxHealth - CurrentHealth);
        CurrentHealth += Heal;
        Food = FMath::Max(0.f, Food - Heal * FoodPerHealth);
    }
}

// ------------------------------------------------------------------ scripted moments

void AMyFPSPawn::BeginScene()
{
    bInScene = true;
    SceneLook = FVector2D::ZeroVector;
    SceneClicks = 0;
    MovementInput = FVector::ZeroVector;
    PlanarVelocity = FVector::ZeroVector;
    Velocity = FVector::ZeroVector;
    bIsAiming = false;
    if (Melee) Melee->SetMeleeActive(false);
    if (CurrentGun) CurrentGun->SetGunHidden(true);
    if (OperatorArms) OperatorArms->SetVisibility(false, true);
}

void AMyFPSPawn::SetSceneView(const FVector& Eyes, const FRotator& View, float FocusCm, float FOV)
{
    if (!bInScene || !CameraComponent)
    {
        return;
    }
    // The body goes with the eyes, so sounds, enemies and the mirror know where you are
    SetActorLocationAndRotation(Eyes - FVector(0.f, 0.f, 60.f), FRotator(0.f, View.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
    CameraComponent->SetWorldLocationAndRotation(Eyes, View);
    CameraComponent->SetFieldOfView(FOV > 0.f ? FOV : BaseFOV);
    FPostProcessSettings& Lens = CameraComponent->PostProcessSettings;
    Lens.bOverride_DepthOfFieldFocalDistance = FocusCm > 0.f;
    Lens.bOverride_DepthOfFieldFstop = FocusCm > 0.f;
    Lens.DepthOfFieldFocalDistance = FocusCm;
    Lens.DepthOfFieldFstop = 1.2f;
}

void AMyFPSPawn::StandAt(const FVector& Feet, float Yaw)
{
    SetActorLocationAndRotation(Feet + FVector(0.f, 0.f, CapsuleComponent->GetScaledCapsuleHalfHeight() + 1.f), FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
    Velocity = FVector::ZeroVector;
    PlanarVelocity = FVector::ZeroVector;
    FallTopZ = GetActorLocation().Z;            // getting up off a table isn't a fall
    SmoothedCameraRotation = FRotator(0.f, Yaw, 0.f);
    PreviousControlYaw = Yaw;
    PreviousControlPitch = 0.f;
    if (AController* C = GetController())
    {
        C->SetControlRotation(SmoothedCameraRotation);
    }
}

void AMyFPSPawn::EndScene(const FVector& Feet, float Yaw)
{
    SetSceneView(Feet + FVector(0.f, 0.f, GetStandingEyeHeight()), FRotator(0.f, Yaw, 0.f));
    bInScene = false;
    ScenePrompt.Reset();
    StandAt(Feet, Yaw);
    if (OperatorArms) OperatorArms->SetVisibility(true, true);
    if (bHasGun)
    {
        EquipGun();
    }
    else if (Melee)
    {
        Melee->SetMeleeActive(true);
    }
}

void AMyFPSPawn::GiveTorch()
{
    bHasTorch = true;
    if (Torch) Torch->SetTorchOn(true);
}

void AMyFPSPawn::StartUnarmed()
{
    bHasTorch = false;
    if (Torch)
    {
        Torch->SetTorchOn(false, false);
        Torch->SetVisibility(false);
    }
    bHasGun = bHasPistol = false;
    bIsAiming = false;
    if (CurrentGun)
    {
        CurrentGun->SetGunHidden(true);
        CurrentGun->Refill(0, false, {});
    }
    if (Melee) Melee->OnlyFists();
}

bool AMyFPSPawn::TakeGun(int32 Rounds, int32 Which)
{
    if (HasGunOf(Which)) return TakeAmmo(Which, Rounds);
    AGun* New = MakeGun(Which);
    if (!New) return false;
    if (Which == 0) bHasPistol = true;
    New->Refill(FMath::Max(0, Rounds - 1), Rounds > 0, {});
    bHasGun = true;
    HoldGun(New);
    if (Melee) Melee->SetMeleeActive(false);
    if (!bIsDead && !bInScene) New->SetGunHidden(false);
    return true;
}

bool AMyFPSPawn::HasWeapon(TSubclassOf<AMeleeWeapon> Kind) const
{
    return Melee && Melee->GetWeapons().Contains(Kind);
}

bool AMyFPSPawn::TakeWeapon(TSubclassOf<AMeleeWeapon> Kind)
{
    if (!Kind || !Melee || HasWeapon(Kind)) return false;
    bIsAiming = false;
    if (CurrentGun) CurrentGun->SetGunHidden(true);
    Melee->Take(Kind);
    Melee->SetMeleeActive(true);
    return true;
}

void AMyFPSPawn::Pack(FAHKit& Kit) const
{
    Kit.bGun = bHasGun;
    Kit.bTorch = bHasTorch;
    Kit.Health = FMath::Min(MaxHealth, CurrentHealth + PendingHeal);
    Kit.Food = Food;
    Kit.Fuses = Fuses;
    Kit.Battery = Torch ? Torch->GetBattery01() : 1.f;
    if (const AGun* Pistol = GunOf(0)) Pistol->Count(Kit.InGun, Kit.bRound, Kit.Mags);
    Kit.bGun = bHasGun && bHasPistol;
    Kit.Guns.Reset();
    for (const TObjectPtr<AGun>& One : Guns)
    {
        if (!One || One->GetKind() == EAHGun::Pistol) continue;
        FAHGunHad& Had = Kit.Guns.AddDefaulted_GetRef();
        Had.Which = static_cast<int32>(One->GetKind());
        Had.Loose = One->GetLoose();
        One->Count(Had.InGun, Had.bRound, Had.Mags);
    }
    Kit.InHand = CurrentGun ? static_cast<int32>(CurrentGun->GetKind()) : 0;
    if (Melee) Kit.Weapons = Melee->GetWeapons();
}

void AMyFPSPawn::Unpack(const FAHKit& Kit)
{
    CurrentHealth = FMath::Clamp(Kit.Health, 1.f, MaxHealth);
    PendingHeal = 0.f;
    Food = Kit.Food;
    Fuses = Kit.Fuses;
    bHasTorch = Kit.bTorch;
    if (Torch)
    {
        Torch->SetVisibility(bHasTorch);
        Torch->SetBattery(Kit.Battery);
        Torch->SetTorchOn(bHasTorch && Kit.Battery > 0.05f, false);
    }
    if (Melee && Kit.Weapons.Num()) Melee->SetWeapons(Kit.Weapons);
    bHasPistol = Kit.bGun;
    bHasGun = Kit.bGun || Kit.Guns.Num() > 0;
    bIsAiming = false;
    if (AGun* Pistol = GunOf(0)) Pistol->Refill(Kit.InGun, Kit.bRound, Kit.Mags);
    for (const FAHGunHad& Had : Kit.Guns)
    {
        if (AGun* One = MakeGun(Had.Which))
        {
            One->Refill(Had.InGun, Had.bRound, Had.Mags);
            One->SetLoose(Had.Loose);
        }
    }
    if (AGun* Held = GunOf(Kit.InHand); Held && HasGunOf(Kit.InHand)) HoldGun(Held);
    if (CurrentGun) CurrentGun->SetGunHidden(true);
    if (bHasGun) EquipGun();
    else if (Melee) Melee->SetMeleeActive(true);
}

FVector AMyFPSPawn::GetFeetLocation() const
{
    return GetActorLocation() - FVector(0.f, 0.f, CapsuleComponent->GetScaledCapsuleHalfHeight());
}

void AMyFPSPawn::EquipGun()
{
    if (bIsDead || bInScene || !bHasGun) return;
    if (!IsMeleeEquipped() && CurrentGun && HasGunOf(static_cast<int32>(CurrentGun->GetKind())) && CurrentGun->GetGunMesh() && CurrentGun->GetGunMesh()->IsVisible())
    {
        // it's in his hand already: the next one, then
        const int32 At = Guns.IndexOfByPredicate([this](const TObjectPtr<AGun>& One) { return One == CurrentGun; });
        for (int32 i = 1; i < Guns.Num(); ++i)
        {
            AGun* Next = Guns[(At + i) % Guns.Num()];
            if (Next && HasGunOf(static_cast<int32>(Next->GetKind()))) { HoldGun(Next); break; }
        }
    }
    else if (CurrentGun && !HasGunOf(static_cast<int32>(CurrentGun->GetKind())))
    {
        for (const TObjectPtr<AGun>& One : Guns) if (One && HasGunOf(static_cast<int32>(One->GetKind()))) { HoldGun(One); break; }
    }
    if (Melee) Melee->SetMeleeActive(false);
    if (CurrentGun) CurrentGun->SetGunHidden(false);
}

void AMyFPSPawn::EquipMelee()
{
    if (bIsDead || bInScene) return;

    // Already holding a melee weapon? Pressing 2 again swaps to the next one.
    if (IsMeleeEquipped())
    {
        Melee->CycleWeapon();
        return;
    }

    bIsAiming = false;
    if (CurrentGun) CurrentGun->SetGunHidden(true);
    if (Melee) Melee->SetMeleeActive(true);
}

// ------------------------------------------------------------------ tick

float AMyFPSPawn::LeanClearance(float WantedOffset) const
{
    if (FMath::Abs(WantedOffset) < 0.5f)
    {
        return WantedOffset;
    }
    UWorld* W = GetWorld();
    if (!W)
    {
        return WantedOffset;
    }
    const FVector Head = GetActorLocation() + FVector(0.f, 0.f, CameraBaseZ);
    const FVector Side = GetActorRightVector() * WantedOffset;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(LeanProbe), false, this);
    if (CurrentGun) Params.AddIgnoredActor(CurrentGun);
    if (Melee && Melee->GetWeapon()) Params.AddIgnoredActor(Melee->GetWeapon());

    FHitResult Hit;
    if (W->SweepSingleByChannel(Hit, Head, Head + Side, FQuat::Identity, ECC_Camera,
            FCollisionShape::MakeSphere(LeanProbeRadius), Params))
    {
        return FMath::Sign(WantedOffset) * FMath::Max(0.f, static_cast<float>(Hit.Distance) - 1.f);
    }
    return WantedOffset;
}

FVector AMyFPSPawn::HeadClearance(const FVector& WantedRel) const
{
    // the head only leans out as far as there is room (no poking the eyes through a wall)
    UWorld* W = GetWorld();
    if (!W || WantedRel.SizeSquared() < 1.f)
    {
        return WantedRel;
    }
    const FVector Head = GetActorLocation() + FVector(0.f, 0.f, CameraBaseZ);
    const FVector Delta = GetActorQuat().RotateVector(WantedRel);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(HeadProbe), false, this);
    if (CurrentGun) Params.AddIgnoredActor(CurrentGun);
    if (Melee && Melee->GetWeapon()) Params.AddIgnoredActor(Melee->GetWeapon());
    FHitResult Hit;
    if (W->SweepSingleByChannel(Hit, Head, Head + Delta, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(8.f), Params))
    {
        return WantedRel * FMath::Clamp(Hit.Time - 0.05f, 0.f, 1.f);
    }
    return WantedRel;
}

void AMyFPSPawn::StepVelocity(const FVector& WishVel, float DeltaTime)
{
    // What legs can do to 80 kg in this much time, in the three directions that matter: speeding up
    // (fades out as you get faster), stopping, and changing direction (both down to grip on the floor).
    const FVector Dv = WishVel - PlanarVelocity;
    const float Speed = static_cast<float>(PlanarVelocity.Size());
    const FVector Dir = Speed > 15.f ? PlanarVelocity / Speed : WishVel.GetSafeNormal();
    const float Along = static_cast<float>(FVector::DotProduct(Dv, Dir));
    const FVector Across = Dv - Dir * Along;

    // the last bit eases in instead of snapping to the exact speed
    const float Ease = 1.f - FMath::Exp(-11.f * DeltaTime);
    const float Push = FMath::Max((TopSpeedV0 - Speed) / FMath::Max(SprintTau, 0.1f), 140.f);
    const float MaxAlong = (Along > 0.f ? Push : BrakeAccel) * DeltaTime;
    const float DoAlong = FMath::Clamp(Along * Ease, -MaxAlong, MaxAlong);
    const FVector DoAcross = (Across * Ease).GetClampedToMaxSize(TurnAccel * DeltaTime);
    PlanarVelocity += Dir * DoAlong + DoAcross;
}

void AMyFPSPawn::MoveBody(float DeltaTime)
{
    // ---- Walking with momentum: you speed up and slow down over a few tenths of a second,
    //      and keep your momentum in the air.
    {
        const FVector InputDir = GetActorForwardVector() * MovementInput.X + GetActorRightVector() * MovementInput.Y;
        const float InputMag = FMath::Min(static_cast<float>(InputDir.Size()), 1.f);
        const float AimScale = FMath::Lerp(1.f, AimMoveScale, AimAlpha);
        FVector WishVel = InputDir.GetSafeNormal() * CurrentSpeed * InputMag * AimScale;
        if (bRealLocomotion && InputMag > 0.01f)
        {
            // Forwards fastest, backwards slowest, and a sprint is only a sprint if you're facing where you're going
            const FVector2D In = FVector2D(MovementInput.X, MovementInput.Y).GetSafeNormal();
            const float Fwd = static_cast<float>(In.X);
            float Scale = Fwd >= 0.f ? FMath::Lerp(StrafeSpeedScale, 1.f, Fwd) : FMath::Lerp(StrafeSpeedScale, BackwardSpeedScale, -Fwd);
            if (bIsRunning && !bIsSliding && Fwd < 0.5f)
            {
                Scale = FMath::Min(Scale, WalkSpeed * 1.2f / FMath::Max(CurrentSpeed, 1.f));
            }
            const float Fresh = Stamina / FMath::Max(MaxStamina, 1.f);
            if (bIsRunning)
            {
                Scale *= FMath::Lerp(0.86f, 1.f, FMath::Clamp(Fresh * 2.f, 0.f, 1.f));   // legs going
            }
            // each step is a push and a brake
            Scale *= 1.f + StepSurge * FMath::Sin(HeadBobTimer);
            const float Hurt = 1.f - FMath::Clamp(CurrentHealth / FMath::Max(MaxHealth * LimpHealth, 1.f), 0.f, 1.f);
            if (Hurt > 0.f && !bIsSliding)
            {
                // favouring one leg: every other step is short
                Scale *= FMath::Lerp(1.f, 0.68f, Hurt) * (1.f + 0.22f * Hurt * FMath::Sin(HeadBobTimer * 0.5f));
            }
            WishVel *= Scale;
        }
        if (Grapple)
        {
            WishVel *= Grapple->GetMoveScale();
        }
        WishVel *= HobbleLeft * (Stamp && Stamp->IsStamping() ? 0.35f : 1.f);
        HobbleLeft = 1.f;
        const FVector VelBefore = PlanarVelocity;

        float Rate = AirControl;
        if (bIsOnGround)
        {
            Rate = WishVel.SizeSquared() >= PlanarVelocity.SizeSquared() ? GroundAcceleration : GroundBraking;
        }
        if (bRealLocomotion && bIsOnGround && !bIsSliding)
        {
            StepVelocity(WishVel, DeltaTime);
        }
        else
        {
            PlanarVelocity = FMath::VInterpTo(PlanarVelocity, WishVel, DeltaTime, Rate);
        }
        PlanarVelocity.Z = 0.f;
        LeanAccel = FMath::VInterpTo(LeanAccel, bIsOnGround
            ? ((PlanarVelocity - VelBefore) / FMath::Max(DeltaTime, 1e-4f)).GetClampedToMaxSize(1200.f) : FVector::ZeroVector, DeltaTime, 7.f);

        if (!PlanarVelocity.IsNearlyZero(1.f))
        {
            const FVector Delta = PlanarVelocity * DeltaTime;
            const FVector Was = GetActorLocation();
            const bool bPlanted = bIsOnGround;
            bool bPushing = false;
            FHitResult Hit;
            AddActorWorldOffset(Delta, true, &Hit);

            if (Hit.bBlockingHit)
            {
                const FVector Remaining = Delta * (1.f - Hit.Time);
                bool bClimbed = false;
                UPrimitiveComponent* Loose = Hit.GetComponent();
                if (Loose && Loose->IsSimulatingPhysics() && Loose->ComponentHasTag(TEXT("Loose")))
                {
                    ShoveLoose(Loose, Hit);     // a chair, a bin: it goes, and so do you
                    AddActorWorldOffset(FVector::VectorPlaneProject(Remaining, Hit.Normal.GetSafeNormal2D()), true);
                    bClimbed = true;
                }
                else if (bIsOnGround && Hit.ImpactNormal.Z >= WalkableFloorZ && Hit.ImpactNormal.Z < 0.999f)
                {
                    // A walkable slope (ramp, stair ramp): keep the same horizontal speed and go up it
                    const FVector N = Hit.ImpactNormal;
                    const FVector UpSlope = Remaining + FVector(0.f, 0.f, -FVector::DotProduct(Remaining, N) / N.Z);
                    FHitResult SlopeHit;
                    AddActorWorldOffset(UpSlope, true, &SlopeHit);
                    bClimbed = !SlopeHit.bBlockingHit || SlopeHit.Time > 0.05f;
                }
                else if (bIsOnGround && TryStepUp(Remaining))
                {
                    bClimbed = true;    // stair riser, kerb, sill
                }

                if (!bClimbed)
                {
                    // Slide along the wall and lose the speed going into it
                    FVector WallNormal = Hit.Normal;
                    WallNormal.Z = 0.f;
                    WallNormal = WallNormal.GetSafeNormal();
                    const FVector Slide = FVector::VectorPlaneProject(Remaining, WallNormal);
                    AddActorWorldOffset(Slide, true);

                    // Keep walking at a crate and you get up on it (anything taller wants Space)
                    const FVector Ahead = GetActorForwardVector().GetSafeNormal2D();
                    if (bIsOnGround && !bIsCrouching && !bIsAiming && MovementInput.X > 0.5f && FVector::DotProduct(WallNormal, Ahead) < -0.6)
                    {
                        bPushing = true;
                        ClamberPush += DeltaTime;
                        AAHDoor* Door = Cast<AAHDoor>(Hit.GetActor());
                        if (Door && ClamberPush > 0.1f && !Door->IsLocked() && !Door->IsJammed() && !Door->IsOpen())
                        {
                            Door->OpenAwayFrom(GetActorLocation(), bIsRunning, this);      // shoulder it
                        }
                        if (ClamberPush > 0.16f && TryClamber(Ahead, AutoClimbHeight))
                        {
                            return;
                        }
                    }
                    if (!WallNormal.IsNearlyZero())
                    {
                        // Ran into it: shoulder first, knees give, wind out of you a bit
                        const float Into = -static_cast<float>(FVector::DotProduct(PlanarVelocity, WallNormal));
                        const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
                        if (bRealLocomotion && Into > 400.f && Now - LastWallHitTime > 0.7f)
                        {
                            LastWallHitTime = Now;
                            const float Hard = FMath::Clamp(Into / 600.f, 0.5f, 1.3f);
                            const FVector N = CameraComponent->GetComponentQuat().UnrotateVector(WallNormal);
                            BodyDipVel -= 35.f * Hard;
                            SwayLocVel += -N * (70.f * Hard);
                            SwayRotVel += FVector(-20.f, 25.f * N.Y, 30.f * N.Y) * Hard;
                            LandingShakeImpulse = FMath::Max(LandingShakeImpulse, 3.f * Hard);
                            SpendStamina(6.f * Hard);
                            PlayFootstep(1.2f * Hard, true);
                            PlanarVelocity += WallNormal * (70.f * Hard);
                        }
                        PlanarVelocity = FVector::VectorPlaneProject(PlanarVelocity, WallNormal);
                    }
                }
            }

            // Walking down a slope or stairs: stay on it instead of falling a few cm every frame
            if (bIsOnGround && !bIsJumping && Velocity.Z <= 0.f && MaxStepHeight > 0.f)
            {
                const FVector Here = GetActorLocation();
                FHitResult Snap;
                AddActorWorldOffset(FVector(0.f, 0.f, -MaxStepHeight), true, &Snap);
                if (!Snap.bBlockingHit || Snap.ImpactNormal.Z < WalkableFloorZ)
                {
                    SetActorLocation(Here, false, nullptr, ETeleportType::TeleportPhysics);   // a real drop: fall
                }
            }
            if (!bPushing)
            {
                ClamberPush = 0.f;
            }

            // Whatever was steeper than a slope was a step: your legs take it, not your neck
            if (bPlanted && bIsOnGround)
            {
                const float Rose = static_cast<float>(GetActorLocation().Z - Was.Z), Went = static_cast<float>(FVector::Dist2D(GetActorLocation(), Was));
                const float Step = Rose - FMath::Clamp(Rose, -Went, Went);
                StepEase = FMath::Clamp(StepEase - Step, -MaxStepHeight - 5.f, MaxStepHeight + 5.f);
                if (Step > 0.f)
                {
                    PlanarVelocity *= FMath::Exp(-Step / 95.f);
                }
            }
        }
        else
        {
            PlanarVelocity = FVector::ZeroVector;
        }
    }

    // ---- Gravity, landing, fall damage
    bWasOnGround = bIsOnGround;
    if (bIsOnGround)
    {
        FallTopZ = GetActorLocation().Z;
    }
    FallTopZ = FMath::Max(FallTopZ, GetActorLocation().Z);
    Velocity.Z += Gravity * DeltaTime;
    Velocity.Z = FMath::Max(Velocity.Z, TerminalVelocity);

    FHitResult Hit;
    AddActorWorldOffset(FVector(0.f, 0.f, Velocity.Z * DeltaTime), true, &Hit);

    if (Hit.bStartPenetrating)
    {
        // Something is standing in the same place (an enemy getting up against you): you get eased apart. You aren't
        // falling, so no falling speed builds up either.
        FVector Apart = Hit.Normal;
        if (const AActor* Other = Hit.GetActor(); Other && Other->IsA<APawn>())
        {
            Apart = (GetActorLocation() - Other->GetActorLocation()).GetSafeNormal2D();
            if (Apart.IsNearlyZero()) Apart = -GetActorForwardVector();
        }
        const FVector Step = Apart * FMath::Min(Hit.PenetrationDepth + 0.5f, 220.f * DeltaTime);
        const FVector Before = GetActorLocation();
        AddActorWorldOffset(Step, true);
        if (FVector::DistSquared(Before, GetActorLocation()) < 0.0001f)
        {
            AddActorWorldOffset(Step, false);
        }
        Velocity.Z = 0.f;
        bIsOnGround = bWasOnGround;
    }
    else if (Hit.IsValidBlockingHit())
    {
        if (Velocity.Z < 0.f)
        {
            const float Drop = static_cast<float>(FMath::Max(FallTopZ - GetActorLocation().Z, 0.0));
            const float ImpactSpeed = FMath::Min(static_cast<float>(-Velocity.Z), FMath::Sqrt(2.f * FMath::Abs(Gravity) * Drop) + 40.f);
            bIsOnGround = true;
            bIsJumping  = false;

            if (!bWasOnGround && ImpactSpeed > 150.f)
            {
                const float Hardness = FMath::Clamp(ImpactSpeed / 600.f, 0.3f, 2.f);
                if (bEnableCameraShake)
                    LandingShakeImpulse = LandingShakeAmountDeg * Hardness;
                PlayFootstep(FMath::Min(1.2f * Hardness, 1.6f), true);   // landing thud
                KickGun(Hardness, true);
                BodyDipVel -= LandDipCmPerSec * Hardness * (bIsCrouching ? 0.6f : 1.f);

                if (ImpactSpeed > SafeFallSpeed)
                {
                    // ~4 m hurts, ~15 m kills; a hard landing knocks the wind out of you
                    const float Damage = (ImpactSpeed - SafeFallSpeed) / FMath::Max(LethalFallSpeed - SafeFallSpeed, 1.f) * MaxHealth;
                    PlanarVelocity *= 0.25f;
                    Stamina = FMath::Max(0.f, Stamina - 25.f);
                    TimeSinceStaminaUse = 0.f;
                    UGameplayStatics::ApplyDamage(this, Damage, GetController(), this, UDamageType::StaticClass());
                }
            }
        }
        Velocity.Z = 0.f;
    }
    else
    {
        bIsOnGround = false;
    }
}

// Testing: walks you forward by itself (1 = walk, 2 = sprint, -1 = backwards, 0 = your keys)
static TAutoConsoleVariable<float> CVarTestMove(TEXT("ah.TestMove"), 0.f, TEXT("1 walk / 2 sprint / -1 back, by itself (testing)"), ECVF_Cheat);

void AMyFPSPawn::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    if (bInScene)
    {
        // Something else has your head: only the body's own noises carry on
        UpdateFear(DeltaTime);
        UpdateBreathing(DeltaTime);
        return;
    }
    if (bIsDead && Dying->IsGoing())
    {
        // and here it's your head that has you
        EaseHandsDepth(DeltaTime);
        UpdateFear(DeltaTime);
        UpdateBreathing(DeltaTime);
        const float Still = Dying->GetStill();          // (the heart does its own, after that)
        if (HeartbeatComponent) HeartbeatComponent->SetVolumeMultiplier(FMath::Max(0.001f, HeartbeatVolume * FMath::SmoothStep(0.15f, 0.7f, Fear) * Still));
        if (BreathComponent) BreathComponent->SetVolumeMultiplier(FMath::Max(0.001f, BreathVolume * BreathLevel * Still));
        if (Dying->Drive(DeltaTime)) Respawn();
        return;
    }

    if (const float Auto = CVarTestMove.GetValueOnGameThread(); Auto != 0.f && !bIsDead)
    {
        MovementInput = FVector(FMath::Clamp(Auto, -1.f, 1.f), 0.f, 0.f);
        const bool bWantRun = Auto >= 2.f;
        if (bWantRun != bIsRunning)
        {
            if (bWantRun) StartRun(); else StopRun();
        }
    }

    if (bIsDead || bGrabbed)
    {
        Wriggle(static_cast<float>(MovementInput.Y));
        MovementInput = FVector::ZeroVector;
        CurrentTurnInput = 0.f;
        CurrentLookInput = 0.f;
    }
    UpdateGrab(DeltaTime);
    UpdateChoir(DeltaTime);
    UpdateLure();

    CurrentSpeed = FMath::FInterpTo(CurrentSpeed, DesiredSpeed, DeltaTime, SpeedInterp);

    if (!TickClamber(DeltaTime))
    {
        MoveBody(DeltaTime);
    }

    if (bIsSliding)
    {
        SlideTimer -= DeltaTime;
        DesiredSpeed = FMath::FInterpTo(DesiredSpeed, WalkSpeed, DeltaTime, 3.f);
        TimeSinceStaminaUse = 0.f;
        if (SlideTimer <= 0.f)
            StopSlide();
    }

    const bool bSprinting = bIsRunning && !bIsCrouching && !bIsSliding
        && MovementInput.SizeSquared() > 0.01f && bIsOnGround;
    const bool bDraining = bSprinting || bIsSliding;

    if (bDraining)
    {
        float Drain = 0.f;
        if (bSprinting) Drain += SprintDrainRate;
        if (bIsSliding)  Drain += SlideDrainRate;
        Stamina = FMath::Max(0.f, Stamina - Drain * DeltaTime);
        TimeSinceStaminaUse = 0.f;

        if (Stamina <= 0.f)
        {
            bOutOfStamina = true;
            if (bIsSliding) StopSlide();
            bIsRunning = false;
            DesiredSpeed = WalkSpeed;
        }
    }
    else
    {
        TimeSinceStaminaUse += DeltaTime;
        if (TimeSinceStaminaUse >= RegenDelay)
        {
            Stamina = FMath::Min(MaxStamina, Stamina + RegenRate * DeltaTime);
            if (bOutOfStamina && Stamina >= MinSprintStamina * 1.2f)
                bOutOfStamina = false;
        }
    }

    const float CurrentHH = CapsuleComponent->GetUnscaledCapsuleHalfHeight();
    if (TargetCapsuleHalfHeight > CurrentHH + 0.1f && !CanStandUp())
    {
        bIsCrouching = true;
        TargetCapsuleHalfHeight = CrouchingHalfHeight;
        TargetCameraZ = 40.f;
        bIsRunning = false;
        DesiredSpeed = CrouchSpeed;
    }
    const float NewHH = FMath::FInterpTo(CurrentHH, TargetCapsuleHalfHeight, DeltaTime, CrouchInterpSpeed);
    const float DeltaHH = NewHH - CurrentHH;
    if (!FMath::IsNearlyZero(DeltaHH))
    {
        CapsuleComponent->SetCapsuleHalfHeight(NewHH, true);
        AddActorWorldOffset(FVector(0.f, 0.f, DeltaHH), true);
    }

    // ---- Head bob: one bob per footstep, steps paced by the distance actually walked
    const float PlanarSpeed = static_cast<float>(PlanarVelocity.Size());
    const bool bStepping = bEnableHeadBob && bIsOnGround && !bIsSliding && PlanarSpeed > 25.f;
    float WantBob = 0.f;
    if (bStepping)
    {
        const float Run01 = FMath::Clamp((PlanarSpeed - WalkSpeed) / FMath::Max(RunSpeed - WalkSpeed, 1.f), 0.f, 1.f);
        const float StepLength = bIsCrouching ? CrouchStepLength : FMath::Lerp(WalkStepLength, RunStepLength, Run01);
        HeadBobTimer += 2.f * UE_PI * PlanarSpeed * DeltaTime / FMath::Max(StepLength * StepTiming, 10.f);
        WantBob = FMath::Lerp(HeadBobAmplitude, HeadBobRunAmplitude, Run01)
            * FMath::Clamp(PlanarSpeed / FMath::Max(WalkSpeed, 1.f), 0.f, 1.f)
            * (bIsCrouching ? 0.6f : 1.f);
    }
    BobAmount = FMath::FInterpTo(BobAmount, bRealGait ? 0.f : WantBob, DeltaTime, 6.f);
    UpdateGait(PlanarSpeed, bStepping, DeltaTime);

    EaseHandsDepth(DeltaTime);

    FollowGun(DeltaTime);
    if (APlayerController* PC = Cast<APlayerController>(GetController()))
    {
        const FRotator TargetRot = PC->GetControlRotation();
        SmoothedCameraRotation = FMath::RInterpTo(SmoothedCameraRotation, TargetRot, DeltaTime, FreeAimActive() ? GunViewSmoothing : CameraSmoothingSpeed);
    }

    float TurnRoll = 0.f;
    float AngularSpeed = 0.f, TurnRate = 0.f;
    if (APlayerController* PC = Cast<APlayerController>(GetController()))
    {
        const float CurrentYaw = PC->GetControlRotation().Yaw;
        const float CurrentPitch = PC->GetControlRotation().Pitch;
        const float DeltaYaw = FMath::FindDeltaAngleDegrees(CurrentYaw, PreviousControlYaw);
        const float DeltaPitch = FMath::FindDeltaAngleDegrees(CurrentPitch, PreviousControlPitch);
        const float YawSpeed = DeltaYaw / FMath::Max(DeltaTime, 1e-6f);
        TurnRate = -DeltaYaw / FMath::Max(DeltaTime, 1e-6f);
        AngularSpeed = FMath::Sqrt(FMath::Square(DeltaYaw) + FMath::Square(DeltaPitch)) / FMath::Max(DeltaTime, 1e-6f);
        PreviousControlYaw = CurrentYaw;
        PreviousControlPitch = CurrentPitch;
        // how fast the view's turning, for the gun's drag: in mouse units a 60th of a second long, whatever the frame rate
        CurrentTurnInput = -YawSpeed / 150.f;
        CurrentLookInput = DeltaPitch / FMath::Max(DeltaTime, 1e-6f) / 150.f;
        const float Normalized = FMath::Clamp(YawSpeed / YawSpeedForFullTilt, -1.f, 1.f);
        TurnRoll = Normalized * TurnRollMax;
    }
    const float StrafeRoll = MovementInput.Y * StrafeRollMax;
    TargetRoll  = (TurnRoll + StrafeRoll) * HeadMotion;
    CurrentRoll = FMath::FInterpTo(CurrentRoll, TargetRoll, DeltaTime, RollInterpSpeed);

    const float WantSlidePitch = bIsSliding ? SlideTiltPitch : 0.f;
    CurrentSlidePitch = FMath::FInterpTo(CurrentSlidePitch, WantSlidePitch, DeltaTime, SlideTiltInterpSpeed);

    // Head tilt
    if (!bIsSliding)
    {
        if      (bTiltLeftHeld  && !bTiltRightHeld) TiltTarget = -TiltMaxAngle;
        else if (bTiltRightHeld && !bTiltLeftHeld)  TiltTarget =  TiltMaxAngle;
        else                                         TiltTarget =  0.f;
    }
    else
    {
        TiltTarget = 0.f;
    }
    TiltCurrent = FMath::FInterpTo(TiltCurrent, TiltTarget, DeltaTime, TiltInterpSpeed);

    float ShakePitch = 0.f, ShakeYaw = 0.f, ShakeRoll = 0.f;
    float JitterX = 0.f, JitterY = 0.f;
    if (bEnableCameraShake)
    {
        const float MoveAlpha  = FMath::Clamp(PlanarSpeed / FMath::Max(WalkSpeed, 1.f), 0.f, 1.f);
        const float SpeedAlpha = FMath::Clamp(PlanarSpeed / FMath::Max(RunSpeed, 1.f), 0.f, 1.f);
        const float ShakeAlpha = MoveAlpha * (0.5f + 0.5f * SpeedAlpha);

        ShakeNoiseTime += DeltaTime * RunShakeFrequency * (0.35f + 0.65f * ShakeAlpha);
        const float n1 = FMath::PerlinNoise1D(ShakeNoiseTime);
        const float n2 = FMath::PerlinNoise1D(ShakeNoiseTime + 37.1f);
        const float n3 = FMath::PerlinNoise1D(ShakeNoiseTime + 81.7f);
        const float Amp = RunShakeAmplitudeDeg * ShakeAlpha * HeadMotion;

        ShakePitch += n1 * Amp * 1.0f;
        ShakeYaw   += n2 * Amp * 0.6f;
        ShakeRoll  += n3 * Amp * 0.8f;

        if (LandingShakeImpulse > 0.f)
        {
            ShakePitch -= LandingShakeImpulse;
            LandingShakeImpulse = FMath::FInterpTo(LandingShakeImpulse, 0.f, DeltaTime, ShakeDecaySpeed);
        }

        JitterX = n3 * PosJitterAmplitude * 0.5f;
        JitterY = n2 * PosJitterAmplitude * 0.5f;
    }

    if (bIsSliding || bSprinting) LeanTarget = 0.f;
    else LeanTarget = (bLeanLeftHeld == bLeanRightHeld) ? 0.f : (bLeanRightHeld ? 1.f : -1.f);
    LeanAmount = FMath::FInterpTo(LeanAmount, LeanTarget, DeltaTime, LeanInterpSpeed);

    // ---- Camera position, rebuilt every frame: crouch height + footstep bob + jitter + lean
    //      (lateral offset stops short of walls so bob/jitter/lean can't poke through the 1cm near plane)
    CameraBaseZ = FMath::FInterpTo(CameraBaseZ, TargetCameraZ, DeltaTime, CameraLerpSpeed);
    {
        const float WantedY = LeanAmount * LeanOffset + JitterY + FMath::Sin(HeadBobTimer * 0.5f) * BobAmount * 0.6f + static_cast<float>(GaitHead.Y);
        const float SafeY = LeanClearance(WantedY);
        FVector CamLoc(JitterX + GaitHead.X, SafeY, CameraBaseZ - FMath::Abs(LeanAmount) * 3.f);
        CamLoc.Z += FMath::Sin(HeadBobTimer) * BobAmount + GaitHead.Z;

        // Heels landing: a quick knock that rings once and is gone before the next step
        {
            const float W = 2.f * UE_PI * StepKnockHz;
            const float Dt = FMath::Clamp(DeltaTime, 0.f, 0.1f);
            const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt / 0.004f), 1, 25);
            const float H = Dt / static_cast<float>(Steps);
            for (int32 i = 0; i < Steps; ++i)
            {
                KnockVel += (Knock * (-W * W) - KnockVel * (2.f * StepKnockDamping * W)) * H;
                Knock += KnockVel * H;
            }
            CamLoc.Z -= Knock.Z;
        }
        if (bRealGait)
        {
            const float Still = IdleSway.Y * (1.f - 0.7f * GaitAlpha) * FMath::Lerp(1.f, 0.4f, AimAlpha) * HeadMotion;
            CamLoc += HeadClearance(FVector(FMath::PerlinNoise1D(IdleSwayTime * 0.38f + 5.1f) * Still, FMath::PerlinNoise1D(IdleSwayTime * 0.33f + 71.7f) * Still, 0.f));
        }

        // Head on a neck: the eyes swing on a small arc about the neck joint as you look up/down
        {
            const float NeckPitch = FMath::Clamp(FRotator::NormalizeAxis(SmoothedCameraRotation.Pitch), -85.f, 85.f) * NeckPitchFraction;
            const FVector Rest(EyeForward, 0.f, NeckPivotDown);
            const FVector Arc = FRotator(NeckPitch, 0.f, 0.f).RotateVector(Rest) - FVector(0.f, 0.f, NeckPivotDown);   // keeps the eye-forward offset
            CamLoc += HeadClearance(Arc);
        }

        // Legs as springs: landings (and jump push-off) dip the head and it comes back up
        {
            const float Dt = FMath::Clamp(DeltaTime, 0.f, 0.05f);
            const float W0 = 2.f * UE_PI * LandDipSpringHz;
            BodyDipVel += (-BodyDipZ * W0 * W0 - BodyDipVel * 2.f * LandDipDamping * W0) * Dt;
            BodyDipZ = FMath::Clamp(BodyDipZ + BodyDipVel * Dt, -14.f, 6.f);
            CamLoc.Z += BodyDipZ;
            StepEase = FMath::FInterpTo(StepEase, 0.f, Dt, 9.f);
            CamLoc.Z += StepEase;
        }

        // Bending down into something (driving a body into the floor): fast down, slower up
        {
            StoopLeft -= DeltaTime;
            const float Want = StoopLeft > 0.f ? StoopWanted : 0.f;
            StoopNow = FMath::FInterpTo(StoopNow, Want, DeltaTime, Want > StoopNow ? 10.f : 4.5f);
            if (StoopNow > 0.1f)
            {
                CamLoc += HeadClearance(FVector(StoopNow * 0.4f, 0.f, 0.f)) - FVector(0.f, 0.f, FMath::Min(StoopNow, CameraBaseZ + 45.f));
            }
        }

        // Out of breath: the head rises and falls with each breath
        {
            const float Blown = FMath::Clamp(1.f - Stamina / FMath::Max(MaxStamina, 1.f), 0.f, 1.f);
            const float B = FMath::SmoothStep(0.25f, 1.f, Blown);
            CamLoc.Z += BreathNow * BreathHeadCm * B;
        }
        TickHurt(DeltaTime);
        if (!HurtLoc.IsNearlyZero(0.02)) CamLoc += HeadClearance(HurtLoc * FMath::Min(HeadMotion, 1.f));
        CameraComponent->SetRelativeLocation(CamLoc);
    }

    RecoilCurrent = FMath::RInterpTo(RecoilCurrent, FRotator::ZeroRotator, DeltaTime, RecoilRecoverSpeed);
    if (bTriggerDown && CurrentGun && CurrentGun->GetSpec().bAuto && !IsMeleeEquipped() && !bIsDead && !bInScene) PullTrigger();     // it goes on for as long as he holds it
    TickClimb(DeltaTime);
    FOVAdd = FMath::FInterpTo(FOVAdd, 0.f, DeltaTime, FOVRecoverSpeed);

    FRotator FinalRot = SmoothedCameraRotation;
    // a little shoulder twist leaks through to the head each stride; aiming steadies it
    if (bRealGait)
    {
        FinalRot.Yaw += GaitView.X;
        FinalRot.Pitch += GaitView.Y - Knock.X;
        FinalRot.Roll += GaitView.Z + Knock.Y;
        if (bClambering)
        {
            // one knee up, a hand on it, look where the hand's going
            const float Bend = FMath::Sin(UE_PI * FMath::Clamp(ClamberAge / FMath::Max(ClamberTime, 0.1f), 0.f, 1.f)) * HeadMotion;
            FinalRot.Pitch -= 7.f * Bend;
            FinalRot.Roll += 4.5f * Bend * ClamberSide;
        }

        // standing still is a balancing act: slow drift with a little quicker correction on top
        const float Still = (1.f - 0.7f * GaitAlpha) * FMath::Lerp(1.f, 0.3f, AimAlpha) * HeadMotion;
        auto Drift = [this](float Seed) { return FMath::PerlinNoise1D(IdleSwayTime * 0.42f + Seed) + 0.35f * FMath::PerlinNoise1D(IdleSwayTime * 1.5f + Seed * 1.7f); };
        FinalRot.Yaw += Drift(11.3f) * IdleSway.X * Still;
        FinalRot.Pitch += Drift(47.9f) * IdleSway.X * 0.8f * Still;
        FinalRot.Roll += Drift(83.1f) * IdleSway.X * 0.9f * Still;
    }
    else if (bIsOnGround && PlanarSpeed > 25.f)
    {
        const float Run01 = FMath::Clamp((PlanarSpeed - WalkSpeed) / FMath::Max(RunSpeed - WalkSpeed, 1.f), 0.f, 1.f);
        const float Move01 = FMath::Clamp(PlanarSpeed / FMath::Max(WalkSpeed, 1.f), 0.f, 1.f);
        const float Twist = FMath::Lerp(HeadTwistWalkDeg, HeadTwistRunDeg, Run01) * Move01 * FMath::Lerp(1.f, 0.35f, AimAlpha);
        FinalRot.Yaw += FMath::Sin(HeadBobTimer * 0.5f + 0.4f) * Twist;
        FinalRot.Roll += FMath::Sin(HeadBobTimer * 0.5f + 0.4f) * Twist * 0.35f;
    }
    // the body leans into every change of speed; the neck takes most of it back out
    if (bRealLocomotion)
    {
        const FVector A = FRotator(0.f, SmoothedCameraRotation.Yaw, 0.f).UnrotateVector(LeanAccel) / 1000.f;
        const float K = AccelLeanDeg * FMath::Lerp(1.f, 0.4f, AimAlpha) * HeadMotion;
        FinalRot.Pitch -= static_cast<float>(A.X) * K;
        FinalRot.Roll += static_cast<float>(A.Y) * K;
    }
    // hips and shoulders turning into a swing take the head with them
    {
        MeleeLean = FMath::VInterpTo(MeleeLean, MeleeLeanWanted, DeltaTime, MeleeLeanWanted.IsNearlyZero() ? 5.f : 13.f);
        MeleeLeanWanted = FVector::ZeroVector;
        FinalRot.Yaw += MeleeLean.X * HeadMotion;
        FinalRot.Pitch += MeleeLean.Y * HeadMotion;
        FinalRot.Roll += MeleeLean.Z * HeadMotion;
    }
    // breathing nods the head when you're blown (a lag behind the rise of the chest)
    {
        const float Blown = FMath::Clamp(1.f - Stamina / FMath::Max(MaxStamina, 1.f), 0.f, 1.f);
        FinalRot.Pitch += BreathNow * BreathHeadDeg * FMath::SmoothStep(0.25f, 1.f, Blown) * FMath::Lerp(1.f, 0.5f, AimAlpha);
    }
    FinalRot.Roll  += CurrentRoll + (LeanAmount * LeanRoll) + ShakeRoll + TiltCurrent + RecoilCurrent.Roll;
    FinalRot.Pitch += CurrentSlidePitch + ShakePitch + RecoilCurrent.Pitch;
    FinalRot.Yaw   += ShakeYaw + (LeanAmount * LeanYaw) + RecoilCurrent.Yaw;

    TickStrap(DeltaTime);
    FinalRot.Roll += Crooked.X + Strap.X;
    FinalRot.Pitch += Crooked.Y + Strap.Y;
    FinalRot.Yaw += Crooked.Z + Strap.Z;

    // he looks down at what his hands are doing
    if (CurrentGun && !IsMeleeEquipped())
    {
        const float Busy = CurrentGun->GetReloadPose() * HeadMotion;
        FinalRot.Pitch -= 4.f * Busy;
        FinalRot.Roll += 1.8f * Busy;
    }

    // The kick gets to his head last: through the wrists, the elbows and the shoulders, so it's later and softer than the gun's
    if (CurrentGun && !IsMeleeEquipped())
    {
        const FVector Arm = CurrentGun->GetArmTip() * RecoilToHead, Rattle = CurrentGun->GetBuzz() * RecoilBuzzToHead;
        FinalRot.Pitch += Arm.X + Rattle.X - 0.10f * CurrentGun->GetShove() * RecoilToHead;
        FinalRot.Yaw += Arm.Y + Rattle.Y;
        FinalRot.Roll += 0.5f * Arm.Z + Rattle.Z * 1.4f;
    }

    FinalRot.Yaw += HurtRot.X * HeadMotion;
    FinalRot.Pitch += HurtRot.Y * HeadMotion;
    FinalRot.Roll += HurtRot.Z * HeadMotion;

    CameraComponent->SetWorldRotation(FinalRot);

    // ---- Aim down sights
    static IConsoleVariable* CVarForceAim = IConsoleManager::Get().RegisterConsoleVariable(TEXT("ah.ForceAim"), 0,
        TEXT("1 = hold aim down sights (for screenshots / grip tuning)."), ECVF_Cheat);
    const bool bWantsAim = bIsAiming || (CVarForceAim && CVarForceAim->GetInt() > 0);
    const bool bCanAim = bWantsAim && !IsMeleeEquipped() && !bSprinting && !bIsSliding;
    {
        // two arms and a kilo: it gets going, and it slows down before it gets there
        const float Was = AimAlpha;
        FMath::CriticallyDampedSmoothing(AimAlpha, AimRate, bCanAim ? 1.f : 0.f, 0.f, FMath::Min(DeltaTime, 0.1f), 0.42f * static_cast<float>(bCanAim ? AimSeconds.X : AimSeconds.Y));
        if (FMath::Abs(AimAlpha - (bCanAim ? 1.f : 0.f)) < 0.002f) { AimAlpha = bCanAim ? 1.f : 0.f; AimRate = 0.f; }
        AimAlpha = FMath::Clamp(AimAlpha, 0.f, 1.f);
        if (Was < 0.8f && AimAlpha >= 0.8f && CurrentGun)
        {
            SwayLocVel += FVector(2.f, FMath::FRandRange(-3.f, 3.f), 7.f);        // and it still goes a bit too high
            SwayRotVel += FVector(6.f, FMath::FRandRange(-4.f, 4.f), FMath::FRandRange(-8.f, 8.f));
        }
    }

    float TargetFOV = BaseFOV;
    if (bIsSliding) TargetFOV = BaseFOV + SlideFOVAdd;
    else if (bIsRunning && PlanarSpeed > WalkSpeed * 1.1f) TargetFOV = BaseFOV + SprintFOVAdd;
    TargetFOV = FMath::Max(10.f, TargetFOV - AimFOVAdd * AimAlpha);
    TargetFOV += FOVAdd;

    // the bodycam's glass is much wider than an eye. It bulges, so the middle comes out about the size it was and the edges crowd in
    if (bBodycamLook()) TargetFOV += BodycamLens->GetExtraFOV();

    const float NewFOV = FMath::FInterpTo(CameraComponent->FieldOfView, TargetFOV, DeltaTime, FOVInterpSpeed);
    CameraComponent->SetFieldOfView(NewFOV);

    if (BodycamLens)
    {
        BodycamLens->SetCameraMotion(AngularSpeed);
    }
    if (Mic) Mic->Carry(TurnRate, PlanarSpeed);
    TickScuffs(DeltaTime);

    UpdateFreeAim();
    UpdateGunSway(DeltaTime);
    if (CurrentGun)
    {
        CurrentGun->SetHandling(AimAlpha,
            PlanarSpeed / FMath::Max(RunSpeed, 1.f),
            !bIsOnGround,
            // shaking hands count too: afraid, hurt, or worn out with shooting
            FMath::Max(FMath::Max(1.f - Stamina / FMath::Max(MaxStamina, 1.f), Fear * 0.7f), FMath::Max(0.6f * (1.f - CurrentHealth / FMath::Max(MaxHealth, 1.f)), 0.55f * CurrentGun->GetStrain())),
            bIsCrouching);
        if (bReloadHeld) ReloadHeldFor += DeltaTime;
        CurrentGun->SetChecking(bReloadHeld && ReloadHeldFor >= 0.28f && !bIsDead && !bSprinting && !bIsAiming);
        CurrentGun->SetCarry(bSprinting);
        CurrentGun->SetOneHanded(!ArmWorks(true) || (Grapple && Grapple->IsBusy()));
        CurrentGun->ApplyFirstPersonOffset(SwayCurrentLoc, SwayCurrentRot);
    }

    UpdateArmsAnimation();
    UpdateFootsteps();
    // Bandage working
    if (PendingHeal > 0.f && !bIsDead)
    {
        const float Heal = FMath::Min(PendingHeal, BandageHealRate * DeltaTime);
        CurrentHealth = FMath::Min(MaxHealth, CurrentHealth + Heal);
        PendingHeal -= Heal;
    }

    UpdateFlesh(DeltaTime);
    UpdateFocus();
    UpdateFear(DeltaTime);
    UpdateBreathing(DeltaTime);
    UpdateVisibility(DeltaTime);
    if (UAHMemory* Memory = UAHMemory::Get(this)) Memory->Passing(this);
}

void AMyFPSPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
    Super::SetupPlayerInputComponent(PlayerInputComponent);

    PlayerInputComponent->BindAxis("MoveForward", this, &AMyFPSPawn::MoveForward);
    PlayerInputComponent->BindAxis("MoveRight",   this, &AMyFPSPawn::MoveRight);
    PlayerInputComponent->BindAxis("Turn",        this, &AMyFPSPawn::Turn);
    PlayerInputComponent->BindAxis("LookUp",      this, &AMyFPSPawn::LookUp);

    PlayerInputComponent->BindAction("Jump",   IE_Pressed,  this, &AMyFPSPawn::StartJump);
    PlayerInputComponent->BindAction("Jump",   IE_Released, this, &AMyFPSPawn::StopJump);
    PlayerInputComponent->BindAction("Run",    IE_Pressed,  this, &AMyFPSPawn::StartRun);
    PlayerInputComponent->BindAction("Run",    IE_Released, this, &AMyFPSPawn::StopRun);
    PlayerInputComponent->BindAction("Crouch", IE_Pressed,  this, &AMyFPSPawn::ToggleCrouch);
    PlayerInputComponent->BindAction("Fire",   IE_Pressed,  this, &AMyFPSPawn::OnFirePressed);
    PlayerInputComponent->BindAction("Reload", IE_Pressed,  this, &AMyFPSPawn::OnReloadPressed);
    PlayerInputComponent->BindAction("Reload", IE_Released, this, &AMyFPSPawn::OnReloadReleased);
    PlayerInputComponent->BindAction("Aim",    IE_Pressed,  this, &AMyFPSPawn::OnAimPressed);
    PlayerInputComponent->BindAction("Aim",    IE_Released, this, &AMyFPSPawn::OnAimReleased);

    PlayerInputComponent->BindKey(EKeys::LeftMouseButton,  IE_Pressed,  this, &AMyFPSPawn::OnFirePressed);
    PlayerInputComponent->BindKey(EKeys::LeftMouseButton,  IE_Released, this, &AMyFPSPawn::OnFireReleased);
    PlayerInputComponent->BindKey(EKeys::R,                IE_Pressed,  this, &AMyFPSPawn::OnReloadPressed);
    PlayerInputComponent->BindKey(EKeys::R,                IE_Released, this, &AMyFPSPawn::OnReloadReleased);
    PlayerInputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed,  this, &AMyFPSPawn::OnAimPressed);
    PlayerInputComponent->BindKey(EKeys::RightMouseButton, IE_Released, this, &AMyFPSPawn::OnAimReleased);
    PlayerInputComponent->BindKey(EKeys::Q,                IE_Pressed,  this, &AMyFPSPawn::TiltLeftPressed);
    PlayerInputComponent->BindKey(EKeys::Q,                IE_Released, this, &AMyFPSPawn::TiltLeftReleased);
    PlayerInputComponent->BindKey(EKeys::E,                IE_Pressed,  this, &AMyFPSPawn::TiltRightPressed);
    PlayerInputComponent->BindKey(EKeys::E,                IE_Released, this, &AMyFPSPawn::TiltRightReleased);

    // Lean (Z/C)
    PlayerInputComponent->BindKey(EKeys::Z, IE_Pressed,  this, &AMyFPSPawn::LeanLeftPressed);
    PlayerInputComponent->BindKey(EKeys::Z, IE_Released, this, &AMyFPSPawn::LeanLeftReleased);
    PlayerInputComponent->BindKey(EKeys::C, IE_Pressed,  this, &AMyFPSPawn::LeanRightPressed);
    PlayerInputComponent->BindKey(EKeys::C, IE_Released, this, &AMyFPSPawn::LeanRightReleased);

    // Weapon slots
    PlayerInputComponent->BindKey(EKeys::One, IE_Pressed, this, &AMyFPSPawn::EquipGun);
    PlayerInputComponent->BindKey(EKeys::Two, IE_Pressed, this, &AMyFPSPawn::EquipMelee);

    // The free hand: hold to reach out and grab, let go to drop / throw
    PlayerInputComponent->BindKey(EKeys::V, IE_Pressed,  this, &AMyFPSPawn::GrabPressed);
    PlayerInputComponent->BindKey(EKeys::V, IE_Released, this, &AMyFPSPawn::GrabReleased);
    PlayerInputComponent->BindKey(EKeys::MiddleMouseButton, IE_Pressed,  this, &AMyFPSPawn::GrabPressed);
    PlayerInputComponent->BindKey(EKeys::MiddleMouseButton, IE_Released, this, &AMyFPSPawn::GrabReleased);

    // F uses whatever you're looking at (doors, pickups); T is the chest torch
    PlayerInputComponent->BindKey(EKeys::F, IE_Pressed, this, &AMyFPSPawn::Interact);

    // Your own arm (hold)
    PlayerInputComponent->BindKey(EKeys::X, IE_Pressed,  this, &AMyFPSPawn::OwnArmPressed);
    PlayerInputComponent->BindKey(EKeys::X, IE_Released, this, &AMyFPSPawn::OwnArmReleased);
    PlayerInputComponent->BindKey(EKeys::T, IE_Pressed, this, &AMyFPSPawn::ToggleTorch);
}

void AMyFPSPawn::ToggleTorch()
{
    if (!bIsDead && bHasTorch && !bInScene && Torch)
    {
        Torch->Toggle();
        AEnemy::ReportNoise(this, GetPawnViewLocation(), 150.f, this);   // the click
    }
}

void AMyFPSPawn::MoveForward(float Value) { MovementInput.X = bIsDead ? 0.f : FMath::Clamp(Value, -1.f, 1.f); }
void AMyFPSPawn::MoveRight(float Value)   { MovementInput.Y = bIsDead ? 0.f : FMath::Clamp(Value, -1.f, 1.f); }

void AMyFPSPawn::Turn(float Value)
{
    if (bIsDead || (bGrabbed && !bWrestling)) return;
    Value *= LookSensitivity * (bWrestling ? 0.45f : 1.f);
    if (bInScene) { SceneLook.X += Value; return; }
    const bool bHolding = Grapple && Grapple->IsHolding();
    if (bOnChoir && Choir.IsValid()) { Choir->Pull(FVector2D(Value, 0.f)); Value *= 0.10f; }
    else if (bHolding) Value = Grapple->FilterLook(FVector2D(Value, 0.f)).X;
    // While guarding with melee, most of the mouse steers the blade instead of the camera
    else if (Melee) Value = Melee->FilterLook(FVector2D(Value, 0.f)).X;
    const float ViewTurn = ConsumeFreeAim(Value, true);
    AddControllerYawInput(ViewTurn);
}

void AMyFPSPawn::LookUp(float Value)
{
    if (bIsDead || (bGrabbed && !bWrestling)) return;
    Value *= LookSensitivity * (bInvertLookY ? -1.f : 1.f) * (bWrestling ? 0.45f : 1.f);
    if (bInScene) { SceneLook.Y -= Value; return; }
    // LookUp is mapped with Scale -1, so flip it for the blade (mouse up = blade up)
    if (bOnChoir && Choir.IsValid()) { Choir->Pull(FVector2D(0.f, -Value)); Value *= 0.10f; }
    else if (Grapple && Grapple->IsHolding()) Value = -Grapple->FilterLook(FVector2D(0.f, -Value)).Y;
    else if (Melee) Value = -Melee->FilterLook(FVector2D(0.f, -Value)).Y;
    const float ViewLook = ConsumeFreeAim(Value, false);
    AddControllerPitchInput(ViewLook);
}

bool AMyFPSPawn::FreeAimActive() const
{
    return bFreeAim && CurrentGun && !bIsDead && !(Melee && Melee->IsMeleeActive());
}

float AMyFPSPawn::ConsumeFreeAim(float InputValue, bool bYaw)
{
    if (!FreeAimActive() || FreeAimInputToDeg <= KINDA_SMALL_NUMBER || FMath::IsNearlyZero(InputValue))
    {
        return InputValue;
    }
    const float S = FMath::Lerp(1.f, FreeAimAimedScale, AimAlpha);
    // (already outside, because aiming's drawing the edge in: it can stay there or come back, not go further)
    const float A = FMath::Max3(static_cast<float>(FreeAimEdgeDeg.X) * S, FMath::Abs(static_cast<float>(FreeAim.X)), 0.01f);
    const float B = FMath::Max3(static_cast<float>(FreeAimEdgeDeg.Y) * S, FMath::Abs(static_cast<float>(FreeAim.Y)), 0.01f);
    // pitch input: LookUp is mapped Scale -1 and UE's pitch scale is negative, so view-up degrees = -Value * scale
    const float Deg = bYaw ? InputValue * FreeAimInputToDeg : -InputValue * FreeAimInputToDeg;
    if (!bYaw && Deg < 0.f) ClimbOwed.Y = FMath::Max(0., ClimbOwed.Y + Deg);          // you've pulled that much of the climb down yourself
    FVector2D::FReal& Axis = bYaw ? FreeAim.X : FreeAim.Y;
    const float Other = static_cast<float>(bYaw ? FreeAim.Y / B : FreeAim.X / A);
    const float Old = static_cast<float>(Axis);
    const float Lim = FMath::Max((bYaw ? A : B) * FMath::Sqrt(FMath::Max(0.f, 1.f - Other * Other)), FMath::Abs(Old));   // an ellipse
    const float New = FMath::Clamp(Old + Deg, -Lim, Lim);
    Axis = New;
    const float Excess = Deg - (New - Old);   // what the gun couldn't take turns the view
    return bYaw ? Excess / FreeAimInputToDeg : -Excess / FreeAimInputToDeg;
}

void AMyFPSPawn::FollowGun(float DeltaTime)
{
    APlayerController* PC = Cast<APlayerController>(GetController());
    if (!PC || bIsDead)
    {
        ViewRate = FVector2D::ZeroVector;
        return;
    }
    const float Dt = FMath::Clamp(DeltaTime, 0.f, 0.1f);
    FVector2D Left = FreeAim;
    if (!FreeAimActive())
    {
        ViewRate = FVector2D::ZeroVector;
        Left = FMath::Vector2DInterpConstantTo(FreeAim, FVector2D::ZeroVector, Dt, 40.f);
    }
    else
    {
        const float S = FMath::Lerp(1.f, FreeAimAimedScale, AimAlpha);
        const float R = static_cast<float>(FMath::Sqrt(FMath::Square(FreeAim.X / FMath::Max(FreeAimYawDeg * S, 0.01f))
            + FMath::Square(FreeAim.Y / FMath::Max(FreeAimPitchDeg * S, 0.01f))));
        FVector2D Want = R > 1.f ? FreeAim * ((1.f - 1.f / R) * ViewChase) : FVector2D::ZeroVector;
        // walking, the body squares up to the gun little by little
        const float Move = FMath::Clamp(static_cast<float>(PlanarVelocity.Size()) / FMath::Max(WalkSpeed, 1.f), 0.f, 1.f);
        Want += FreeAim.GetSafeNormal() * FMath::Min(static_cast<double>(FreeAimMoveRecentre * Move), FreeAim.Size() * 2.);
        ViewRate = FMath::Vector2DInterpTo(ViewRate, Want, Dt, ViewChaseEase);
        Left -= ViewRate * Dt;
        if (Left.X * FreeAim.X < 0.) { Left.X = 0.; ViewRate.X = 0.; }        // never past it
        if (Left.Y * FreeAim.Y < 0.) { Left.Y = 0.; ViewRate.Y = 0.; }
        // aiming draws the edge in: what's outside it now turns the view
        const float E = static_cast<float>(FMath::Sqrt(FMath::Square(Left.X / FMath::Max(FreeAimEdgeDeg.X * S, 0.01))
            + FMath::Square(Left.Y / FMath::Max(FreeAimEdgeDeg.Y * S, 0.01))));
        if (E > 1.f) Left = FMath::Vector2DInterpTo(Left, Left / E, Dt, 10.f);
    }
    // What the gun gives up the view takes, so the gun goes on pointing at the same thing.
    const FVector2D Moved = FreeAim - Left;
    if (!Moved.IsNearlyZero(0.00001))
    {
        FRotator Control = PC->GetControlRotation();
        const double Pitch = FRotator::NormalizeAxis(Control.Pitch);
        const double NewPitch = FMath::Clamp(Pitch + Moved.Y, -88., 88.);
        Control.Pitch = NewPitch;
        Control.Yaw += Moved.X;
        PC->SetControlRotation(Control);
        FreeAim.X = Left.X;
        FreeAim.Y -= NewPitch - Pitch;
    }
}

void AMyFPSPawn::TickClimb(float DeltaTime)
{
    APlayerController* PC = Cast<APlayerController>(GetController());
    if (!PC || !CurrentGun || bIsDead)
    {
        ClimbLeft = ClimbOwed = FVector2D::ZeroVector;
        return;
    }
    const float Dt = FMath::Clamp(DeltaTime, 0.f, 0.05f);
    // up over about a tenth of a second, while the kick's going through him
    const FVector2D Up = ClimbLeft * (1.f - FMath::Exp(-Dt / 0.045f));
    ClimbLeft -= Up;
    ClimbOwed += Up * CurrentGun->GetSpec().Kick.Recover;
    FVector2D Go = Up;
    // then he brings some of it back by himself. Pull it down first (ConsumeFreeAim) and there's nothing left for him to do.
    const float Since = GetWorld()->GetTimeSeconds() - CurrentGun->GetLastFireTime();
    if (Since > 0.16f)
    {
        const FVector2D Down = ClimbOwed * (1.f - FMath::Exp(-Dt * 4.2f * FMath::SmoothStep(0.16f, 0.4f, Since) * (1.f - 0.5f * Fear)));
        ClimbOwed -= Down;
        Go -= Down;
    }
    if (!Go.IsNearlyZero(1.e-5))
    {
        FRotator Control = PC->GetControlRotation();
        Control.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Control.Pitch) + Go.Y, -88., 88.);
        Control.Yaw += Go.X;
        PC->SetControlRotation(Control);
    }
}

void AMyFPSPawn::UpdateFreeAim()
{
    if (!CurrentGun) return;
    FRotator Aim(static_cast<float>(FreeAim.Y), static_cast<float>(FreeAim.X), 0.f);
    if (const AController* C = GetController(); C && FreeAimActive())
    {
        // the camera's a little behind where the head's going, the gun isn't
        const FRotator Behind = (C->GetControlRotation() - SmoothedCameraRotation).GetNormalized();
        Aim.Yaw = FMath::Clamp(Aim.Yaw + Behind.Yaw, FreeAimEdgeDeg.X * -1.4, FreeAimEdgeDeg.X * 1.4);
        Aim.Pitch = FMath::Clamp(Aim.Pitch + Behind.Pitch, FreeAimEdgeDeg.Y * -1.4, FreeAimEdgeDeg.Y * 1.4);
    }
    CurrentGun->SetFreeAim(Aim);
}

void AMyFPSPawn::TestHands(const FVector2D& Degrees, bool bAim, bool bFire, bool bReload, bool bCheck)
{
    const float K = FMath::Max(FreeAimInputToDeg * LookSensitivity, 0.01f);
    if (Degrees.X != 0.) Turn(static_cast<float>(Degrees.X) / K);
    if (Degrees.Y != 0.) LookUp(static_cast<float>(-Degrees.Y) / K * (bInvertLookY ? -1.f : 1.f));
    if (bAim != bIsAiming) { if (bAim) OnAimPressed(); else OnAimReleased(); }
    if (bFire) { OnFirePressed(); OnFireReleased(); }
    if (bReload) Reload();
    if (bCheck != bReloadHeld) { if (bCheck) OnReloadPressed(); else OnReloadReleased(); }
}

void AMyFPSPawn::TestHold(bool bDown)
{
    if (bDown == bTriggerDown) return;
    if (bDown) OnFirePressed(); else OnFireReleased();
}

void AMyFPSPawn::TiltLeftPressed()   { bTiltLeftHeld  = true;  }
void AMyFPSPawn::TiltLeftReleased()  { bTiltLeftHeld  = false; }
void AMyFPSPawn::TiltRightPressed()  { bTiltRightHeld = true;  }
void AMyFPSPawn::TiltRightReleased() { bTiltRightHeld = false; }

void AMyFPSPawn::StartJump()
{
    if (SkipDying() || bInScene || bClambering) return;
    {
        // Something in front of you that you could get up on, or over: do that instead
        const FVector Way = GetActorForwardVector() * MovementInput.X + GetActorRightVector() * MovementInput.Y;
        if (TryClamber(Way.IsNearlyZero(0.1f) ? GetActorForwardVector() : Way, ClimbHeight)) return;
    }
    if (bIsOnGround && Stamina >= JumpCost)
    {
        Velocity.Z = JumpVelocity;
        bIsOnGround = false;
        bIsJumping  = true;
        BodyDipVel -= JumpPushCmPerSec;                                         // legs extend under you
        SwayLocVel.Z -= JumpGunLagCmPerSec * FMath::Lerp(1.f, AimSwayScale, AimAlpha);   // the gun lags behind the lift
        Stamina = FMath::Max(0.f, Stamina - JumpCost);
        TimeSinceStaminaUse = 0.f;
    }
}

void AMyFPSPawn::StopJump()
{
    if (bIsJumping && Velocity.Z > 0.f)
        Velocity.Z *= 0.5f;
}

void AMyFPSPawn::StartRun()
{
    if (Grapple && Grapple->IsHolding()) return;
    if (!bIsCrouching && !bIsSliding && !bOutOfStamina && Stamina >= MinSprintStamina)
    {
        bIsRunning = true;
        DesiredSpeed = RunSpeed;
    }
}

void AMyFPSPawn::StopRun()
{
    bIsRunning = false;
    if (!bIsCrouching && !bIsSliding)
        DesiredSpeed = WalkSpeed;
}

void AMyFPSPawn::ToggleCrouch()
{
    if (bIsSliding || bInScene) return;

    const bool bSprinting = bIsRunning && bIsOnGround && MovementInput.SizeSquared() > 0.01f;
    if (bSprinting && !bIsCrouching && Stamina >= MinSlideStamina && !bOutOfStamina)
    {
        StartSlide();
        return;
    }

    if (bIsCrouching)
    {
        if (!CanStandUp()) return;
        bIsCrouching = false;
        TargetCapsuleHalfHeight = StandingHalfHeight;
        TargetCameraZ = 60.f;
        DesiredSpeed = bIsRunning ? RunSpeed : WalkSpeed;
        BodyDipVel += CrouchSettleCmPerSec * 0.5f;   // standing up overshoots a touch, then settles
    }
    else
    {
        bIsCrouching = true;
        TargetCapsuleHalfHeight = CrouchingHalfHeight;
        TargetCameraZ = 40.f;
        DesiredSpeed = CrouchSpeed;
        bIsRunning = false;
        BodyDipVel -= CrouchSettleCmPerSec;           // dropping into a crouch sinks past it and comes back up
        KickGun(0.6f, false);
    }
}

void AMyFPSPawn::StartSlide()
{
    if (bIsSliding) return;
    if (Stamina < MinSlideStamina || bOutOfStamina) return;

    bIsSliding = true;
    SlideTimer = SlideDuration;
    DesiredSpeed = SlideSpeedBoost;
    CurrentSpeed = FMath::Max(CurrentSpeed, SlideSpeedBoost);
    TargetCapsuleHalfHeight = CrouchingHalfHeight;
    TargetCameraZ = 40.f;

    Stamina = FMath::Max(0.f, Stamina - MinSlideStamina * 0.2f);
    TimeSinceStaminaUse = 0.f;
}

void AMyFPSPawn::StopSlide()
{
    bIsSliding = false;
    if (!CanStandUp())
    {
        bIsCrouching = true;
        TargetCapsuleHalfHeight = CrouchingHalfHeight;
        TargetCameraZ = 40.f;
        bIsRunning = false;
        DesiredSpeed = CrouchSpeed;
        return;
    }

    TargetCapsuleHalfHeight = StandingHalfHeight;
    TargetCameraZ = 60.f;

    if (!bIsCrouching && MovementInput.SizeSquared() > 0.01f && !bOutOfStamina && Stamina >= MinSprintStamina)
    {
        bIsRunning = true;
        DesiredSpeed = RunSpeed;
    }
    else
    {
        bIsRunning = false;
        DesiredSpeed = WalkSpeed;
    }
}

void AMyFPSPawn::LeanLeftPressed()   { bLeanLeftHeld  = true;  }
void AMyFPSPawn::LeanLeftReleased()  { bLeanLeftHeld  = false; }
void AMyFPSPawn::LeanRightPressed()  { bLeanRightHeld = true;  }
void AMyFPSPawn::LeanRightReleased() { bLeanRightHeld = false; }

bool AMyFPSPawn::CanStandUp() const
{
    UWorld* W = GetWorld();
    if (!W || !CapsuleComponent) return true;

    const float Radius    = CapsuleComponent->GetUnscaledCapsuleRadius();
    const float CurrentHH = CapsuleComponent->GetUnscaledCapsuleHalfHeight();
    const float TargetHH  = StandingHalfHeight;

    const FVector StartCenter = GetActorLocation();
    const FVector EndCenter   = StartCenter + FVector(0.f, 0.f, TargetHH - CurrentHH);

    FCollisionQueryParams Params(SCENE_QUERY_STAT(CanStandUp), false, this);

    if (W->OverlapBlockingTestByChannel(EndCenter + FVector(0.f, 0.f, 2.f), FQuat::Identity, ECC_Pawn,
        FCollisionShape::MakeCapsule(FMath::Max(Radius - 1.f, 1.f), FMath::Max(TargetHH - 2.f, 1.f)), Params))
        return false;

    FHitResult Hit;
    if (W->SweepSingleByChannel(Hit, StartCenter, EndCenter, FQuat::Identity, ECC_Pawn,
        FCollisionShape::MakeCapsule(Radius, CurrentHH), Params))
        return false;

    return true;
}

void AMyFPSPawn::OnFirePressed()
{
    // LMB is bound twice (action mapping + direct key) - only act once per frame
    if (LastFireFrame == GFrameCounter) return;
    LastFireFrame = GFrameCounter;

    bMouseL = true;
    if (SkipDying()) return;
    if (const AAHPlayerController* Menu = Cast<AAHPlayerController>(GetController()); Menu && Menu->WasClickForMenu())
    {
        return;
    }
    if (bInScene)
    {
        ++SceneClicks;
        return;
    }

    if (bMouseR && TryChoir()) return;        // both hands in it
    if (ChoirHead.IsValid() || ChoirSheet.IsValid()) return;

    if (Grapple && Grapple->IsSteering())
    {
        Grapple->Slam();      // swinging somebody: put your weight behind it
        return;
    }

    if (Grapple && Grapple->PressPull())
    {
        return;               // both hands on its arm
    }

    if (IsMeleeEquipped())
    {
        Melee->DoThrust();
        return;
    }

    bTriggerDown = true;
    PullTrigger();
}

void AMyFPSPawn::PullTrigger()
{
    if (!CurrentGun) return;

    APlayerController* PC = Cast<APlayerController>(GetController());
    if (!PC) return;

    const FVector  EyeLoc = CameraComponent->GetComponentLocation();
    const FRotator EyeRot = PC->GetControlRotation();

    const bool bFired = CurrentGun->Fire(EyeLoc, EyeRot, PC, this);
    if (bFired)
    {
        const FAHGunKick& Kick = CurrentGun->GetSpec().Kick;
        const float Climbs = Kick.Climb * CurrentGun->GetLastShotScale() * FMath::FRandRange(0.85f, 1.15f);
        ClimbLeft += FVector2D((Kick.Right + FMath::FRandRange(-Kick.Side, Kick.Side)) * Climbs, Climbs);
        AddFOVKick(CurrentGun->GetWeaponFOVKick());

        if (BodycamLens)
        {
            BodycamLens->OnGunshot();
        }
        AmbienceDuck = 0.2f;   // the mic's auto-gain clamps down on the bang
    }
}

void AMyFPSPawn::OnFireReleased()
{
    bMouseL = bTriggerDown = false;
    DropFromChoir();
    if (Grapple) Grapple->ReleasePull();
    if (Melee) Melee->ReleaseAttack();     // a wound-up blow is let go
}

void AMyFPSPawn::OnReloadPressed()
{
    if (bReloadHeld) return;
    bReloadHeld = true;
    ReloadHeldFor = 0.f;
}

void AMyFPSPawn::OnReloadReleased()
{
    if (!bReloadHeld) return;
    bReloadHeld = false;
    if (ReloadHeldFor < 0.28f) Reload();
}

void AMyFPSPawn::Reload()
{
    if ((Grapple && Grapple->IsBusy()) || !ArmWorks(true)) return;   // no hand free for the magazine
    if (!bIsDead && !IsMeleeEquipped() && CurrentGun) CurrentGun->StartReload();
}

void AMyFPSPawn::OnAimPressed()
{
    bMouseR = true;
    if (bIsDead || bInScene) return;
    if (bMouseL && TryChoir()) return;
    if (ChoirHead.IsValid() || ChoirSheet.IsValid()) return;
    if (Grapple && Grapple->IsHolding()) { Grapple->SetSteering(true); return; }   // RMB = swing them
    if (IsMeleeEquipped()) { Melee->StartGuard(); return; }   // RMB = guard / steer blade
    bIsAiming = true;
    if (bIsRunning)
    {
        StopRun();   // you can't sprint and aim
    }
}

void AMyFPSPawn::OnAimReleased()
{
    bMouseR = false;
    DropFromChoir();
    if (Grapple) Grapple->SetSteering(false);
    if (Melee) Melee->StopGuard();
    bIsAiming = false;
}

void AMyFPSPawn::AddRecoil(float PitchDegrees, float YawDegrees)
{
    // Positive pitch = up: the muzzle flips up and the view goes with it, then settles
    RecoilCurrent.Pitch += PitchDegrees;
    RecoilCurrent.Yaw   += YawDegrees;
}

void AMyFPSPawn::AddFOVKick(float Amount)
{
    FOVAdd += Amount;
}

void AMyFPSPawn::UpdateGait(float PlanarSpeed, bool bStepping, float DeltaTime)
{
    // This game's 2.3 m/s walk is close to what the measured people did at a brisk 1.95, and its 5.1 m/s sprint is past the
    // fastest of them (4.3): 5.2 here means "as they ran, and a bit more" (UOperatorArmsComponent lifts the swing).
    const float Over = FMath::Clamp((PlanarSpeed - WalkSpeed) / FMath::Max(RunSpeed - WalkSpeed, 1.f), 0.f, 1.f);
    const float Wanted = PlanarSpeed <= WalkSpeed
        ? 1.95f * PlanarSpeed / FMath::Max(WalkSpeed, 1.f)
        : FMath::Lerp(1.95f, 5.2f, Over);
    GaitSpeed = FMath::FInterpTo(GaitSpeed, Wanted, DeltaTime, 8.f);
    GaitAlpha = FMath::FInterpTo(GaitAlpha, bRealGait && bStepping ? FMath::Clamp(PlanarSpeed / 90.f, 0.f, 1.f) : 0.f, DeltaTime, 7.f);
    ArmSwingScale = FMath::FInterpTo(ArmSwingScale, ArmSwingWanted, DeltaTime, 5.f);

    GaitHead = GaitView = GunHead = GunView = FVector::ZeroVector;
    if (GaitAlpha > 0.001f)
    {
        const float Phase = GetStridePhase();
        const float Careful = FMath::Lerp(1.f, GaitAimScale, AimAlpha);
        const FVector Path = AHGait::Sample(AHGait::Head, GaitSpeed, Phase) * (GaitAlpha * Careful * (bIsCrouching ? 0.65f : 1.f));
        // measured along the way they were going: turn it if you're going sideways
        const FVector Local = GetActorTransform().InverseTransformVectorNoScale(PlanarVelocity).GetSafeNormal2D();
        const FVector Dir = Local.IsNearlyZero() ? FVector::ForwardVector : Local;
        const FVector Side(-Dir.Y, Dir.X, 0.f);
        const FVector Life = Dir * Path.X + Side * (Path.Y * (Dir.X >= 0.f ? 1.f : -1.f)) + FVector(0.f, 0.f, Path.Z);
        GaitHead = Life * (GaitHeadPath * HeadMotion);

        FVector Chest = AHGait::Sample(AHGait::ChestRot, GaitSpeed, Phase);
        Chest.Y -= AHGait::Mean(AHGait::ChestRot, GaitSpeed).Y;           // the lean is the body's, not the view's
        const FVector Head = AHGait::Sample(AHGait::HeadRot, GaitSpeed, Phase);
        GaitView = (Head * GaitHeadTurn + Chest * FMath::Lerp(static_cast<float>(GaitChestTurn.X), static_cast<float>(GaitChestTurn.Y), Over))
            * (GaitAlpha * Careful * HeadMotion);

        // the gun's own sway is tuned against this much of the head; the view can move more without the gun joining in
        GunHead = Life * 0.8f;
        GunView = Head * 0.35f;
    }
}

void AMyFPSPawn::UpdateGunSway(float DeltaTime)
{
    const float InputX = CurrentTurnInput;
    const float InputY = CurrentLookInput;
    const float PlanarSpeed = static_cast<float>(PlanarVelocity.Size());
    const float Fatigue = 1.f - Stamina / FMath::Max(MaxStamina, 1.f);
    const float AimScale = FMath::Lerp(1.f, AimSwayScale, AimAlpha);

    // Smooth mouse input into velocity so gun has inertia/lag
    SwayVelocity = FMath::VInterpTo(
        SwayVelocity,
        FVector(0.f, InputX, InputY),
        DeltaTime,
        SwayVelocitySmoothing);

    // Position sway driven by smoothed velocity
    FVector DesiredPos = FVector(0.f,
        -SwayVelocity.Y * SwayPosScale,
        -SwayVelocity.Z * SwayPosScale * 0.8f);

    // Stride sway - gun rocks when walking, synced to the footsteps
    FVector StrideRot = FVector::ZeroVector;     // yaw, pitch, roll
    if (bRealGait)
    {
        // The gun is on the end of two arms on a chest that twists and shifts with every step, and the head it's
        // seen from is going up and down by itself.
        const float Phase = GetStridePhase();
        const FVector Mid = 0.5f * (AHGait::Sample(AHGait::Shoulder, GaitSpeed, Phase) + AHGait::SampleRight(AHGait::Shoulder, GaitSpeed, Phase));
        const FVector Twist = AHGait::Sample(AHGait::ChestRot, GaitSpeed, Phase) - GunView;
        const float Follow = GunFollowsChest * GaitAlpha;
        DesiredPos += Mid * GaitAlpha;
        DesiredPos.Y += 45.f * FMath::Sin(FMath::DegreesToRadians(static_cast<float>(Twist.X))) * Follow;
        DesiredPos -= GunHead * GunSteadiness;
        StrideRot = FVector(Twist.X * 0.6f, 0.f, Twist.Z) * Follow;
    }
    else if (bIsOnGround && !bIsSliding && PlanarSpeed > 25.f)
    {
        const float MoveScale = FMath::Clamp(PlanarSpeed / FMath::Max(WalkSpeed, 1.f), 0.f, 1.f);
        const float RunScale  = bIsRunning ? 2.0f : 1.0f;
        const float StrideAmp = SwayStrideAmplitude * MoveScale * RunScale;

        DesiredPos.Y += FMath::Sin(HeadBobTimer * 0.5f) * StrideAmp;
        DesiredPos.Z += FMath::Abs(FMath::Sin(HeadBobTimer)) * StrideAmp * -0.4f;
        DesiredPos.X += FMath::Sin(HeadBobTimer * 0.5f + 1.f) * StrideAmp * 0.3f;
    }

    // Whipping round drops the gun a little (the arms can't hold it up through a fast turn)
    const float TurnSpeed = FMath::Min(FMath::Abs(SwayVelocity.Y) + 0.5f * FMath::Abs(SwayVelocity.Z), 3.f);
    DesiredPos.Z -= TurnSpeed * TurnLowerCm;

    // Tired arms (after sprinting) sway more
    const float FatigueBoost = 1.f + FatigueSwayBoost * Fatigue;
    DesiredPos = DesiredPos.GetClampedToMaxSize(SwayMaxOffset) * AimScale * FatigueBoost;

    // Breathing: the sights rise and fall with each breath - faster and bigger when you're blown
    IdleSwayTime += DeltaTime * (1.f + 1.4f * Fatigue);
    const float BreathAmp = (1.f + 1.6f * Fatigue) * FMath::Lerp(1.f, 0.6f, AimAlpha);
    DesiredPos.Z += BreathNow * BreathAmp;
    DesiredPos.Y += FMath::Sin(IdleSwayTime * 0.9f + 2.1f) * 0.7f * BreathAmp;

    // Inertia: speeding up / stopping / strafing leaves the gun behind for a moment (camera space)
    if (CameraComponent && DeltaTime > KINDA_SMALL_NUMBER)
    {
        const FVector LocalVel = CameraComponent->GetComponentQuat().UnrotateVector(PlanarVelocity);
        if (bHasPrevPlanarVel)
        {
            const FVector Accel = ((LocalVel - PrevLocalPlanarVel) / DeltaTime).GetClampedToMaxSize(6000.f);
            SmoothedAccel = FMath::VInterpTo(SmoothedAccel, Accel, DeltaTime, 12.f);
        }
        PrevLocalPlanarVel = LocalVel;
        bHasPrevPlanarVel = true;
        DesiredPos += (SmoothedAccel * -AccelSwayScale).GetClampedToMaxSize(AccelSwayMaxCm) * AimScale;
    }

    SwayTargetLoc  = DesiredPos;

    // Rotation sway driven by smoothed velocity
    FRotator DesiredRot;
    DesiredRot.Pitch = -SwayVelocity.Z * SwayRotScalePitch;
    DesiredRot.Yaw   =  SwayVelocity.Y * SwayRotScaleYaw;
    DesiredRot.Roll  = -SwayVelocity.Y * SwayRotScaleRoll;
    DesiredRot.Yaw  += StrideRot.X;
    DesiredRot.Roll += StrideRot.Z;

    // Extra roll from strafing
    DesiredRot.Roll += MovementInput.Y * SwayStrideAmplitude * 1.2f;
    DesiredRot.Pitch -= TurnSpeed * TurnLowerDeg;
    DesiredRot.Pitch *= FatigueBoost; DesiredRot.Yaw *= FatigueBoost; DesiredRot.Roll *= FatigueBoost;

    // Breathing tips the muzzle too (this is what moves the crosshair when aimed)
    DesiredRot.Pitch += BreathNow * 0.15f * BreathAmp;

    // Fear: a fine tremor in the hands that aiming only partly steadies
    if (Fear > 0.01f)
    {
        const float Shake = FearAimWobbleDeg * Fear * Fear * FMath::Lerp(1.f, 0.6f, AimAlpha) / FMath::Max(AimScale, 0.01f);
        DesiredRot.Pitch += FMath::PerlinNoise1D(FearWobbleTime) * Shake;
        DesiredRot.Yaw   += FMath::PerlinNoise1D(FearWobbleTime + 51.3f) * Shake;
    }

    // Physiological tremor: always there, tiny, 8-12 Hz; tiredness and fear make it bigger
    TremorTime += DeltaTime;
    {
        const float Hands = ((Grapple && Grapple->IsBusy()) || !HasArm(true) ? OneHandedWobble : FMath::Lerp(1.f, OneHandedWobble, GetArmLimp(true))) * (1.f + 0.9f * GetArmLimp(false));
        const float Amp = TremorDegrees * Hands * (1.f + 2.f * Fatigue + 3.f * Fear) * FMath::Lerp(1.f, 0.7f, AimAlpha);
        // the slow part: a wander at 1-4 Hz (three octaves), bigger side to side
        const float Slow = WanderDegrees * Hands * (1.f + 1.5f * Fatigue + 1.5f * Fear);
        auto Wander = [this](float Seed)
        {
            return FMath::PerlinNoise1D(TremorTime * 1.1f + Seed) + 0.55f * FMath::PerlinNoise1D(TremorTime * 2.3f + Seed * 1.7f)
                + 0.3f * FMath::PerlinNoise1D(TremorTime * 3.9f + Seed * 2.3f);
        };
        DesiredRot.Pitch += Slow * Wander(11.7f);
        DesiredRot.Yaw   += Slow * 1.25f * Wander(47.1f);
        DesiredRot.Pitch += Amp * (FMath::Sin(TremorTime * 2.f * UE_PI * 9.3f) * 0.6f + FMath::PerlinNoise1D(TremorTime * 11.f) * 0.8f);
        DesiredRot.Yaw   += Amp * (FMath::Sin(TremorTime * 2.f * UE_PI * 10.7f + 1.3f) * 0.5f + FMath::PerlinNoise1D(TremorTime * 13.f + 7.7f) * 0.7f);
    }

    SwayTargetRot  = DesiredRot * AimScale;
    if (const float Limp = GetArmLimp(false); Limp > 0.01f)
    {
        SwayTargetRot.Pitch -= 13.f * Limp;         // it's all it can do to hold on to it
        SwayTargetRot.Roll += 7.f * Limp;
        SwayTargetLoc.Z -= 4.5f * Limp;
    }

    // The gun is a mass on a spring (the arms): it follows the targets with inertia and a little overshoot,
    // and takes kicks from footsteps/landings. Sub-stepped so it's stable at any frame rate.
    {
        const float Dt = FMath::Clamp(DeltaTime, 0.f, 0.1f);
        const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt / 0.008f), 1, 16);
        const float H = Dt / static_cast<float>(Steps);
        const float WP = 2.f * UE_PI * SwaySpringHz, WR = 2.f * UE_PI * SwayRotSpringHz;
        // returning to rest after you stop turning is a bit softer than following
        const bool bMouseMoving = (FMath::Abs(InputX) + FMath::Abs(InputY)) > 0.001f;
        const float Soft = bMouseMoving ? 1.f : FMath::Clamp(SwayReturnSpeed / FMath::Max(SwayFollowSpeed, 0.1f), 0.5f, 1.f);
        const float KP = WP * WP * Soft, CP = 2.f * SwaySpringDamping * WP * FMath::Sqrt(Soft);
        const float KR = WR * WR * Soft, CR = 2.f * SwayRotSpringDamping * WR * FMath::Sqrt(Soft);
        const FVector TargetRot(SwayTargetRot.Pitch, SwayTargetRot.Yaw, SwayTargetRot.Roll);
        for (int32 Step = 0; Step < Steps; ++Step)
        {
            SwayLocVel += ((SwayTargetLoc - SwayCurrentLoc) * KP - SwayLocVel * CP) * H;
            SwayCurrentLoc += SwayLocVel * H;
            SwayRotVel += ((TargetRot - SwayRotVal) * KR - SwayRotVel * CR) * H;
            SwayRotVal += SwayRotVel * H;
        }
        SwayCurrentLoc = SwayCurrentLoc.GetClampedToMaxSize(SwayMaxOffset * 1.5f);
        SwayRotVal = SwayRotVal.BoundToCube(25.f);
        SwayCurrentRot = FRotator(SwayRotVal.X, SwayRotVal.Y, SwayRotVal.Z);
    }
}

void AMyFPSPawn::KickGun(float Strength, bool bLanding)
{
    // A heel strike: the gun dips and rocks towards the foot that landed, then the arms catch it
    const float AimScale = FMath::Lerp(1.f, AimSwayScale, AimAlpha);
    const float Side = (StepSide++ & 1) ? 1.f : -1.f;
    const float K = Strength * AimScale * (bLanding ? LandKickScale : 1.f);
    SwayLocVel += FVector(-0.25f, 0.2f * Side, -1.f) * StepKickCmPerSec * K;
    SwayRotVel += FVector(-1.f, 0.25f * Side, 0.8f * Side) * StepKickDegPerSec * K;
}
