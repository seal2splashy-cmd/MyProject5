// AGauntAnomaly.cpp

#include "AGauntAnomaly.h"
#include "AHMetaHumanBodyComponent.h"
#include "Materials/MaterialInterface.h"
#include "MyFPSPawn.h"
#include "BodycamLensComponent.h"
#include "Animation/AnimationAsset.h"
#include "Animation/AnimSequence.h"
#include "GauntAnimInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "RealismUtils.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

namespace
{
    const TCHAR* GauntFolder = TEXT("/Game/Generated/Anomaly/Gaunt");

    template <typename T>
    TSoftObjectPtr<T> GauntAsset(const TCHAR* SubPath, const TCHAR* Name)
    {
        // e.g. /Game/Generated/Anomaly/Gaunt/Anims/A_Gaunt_Walk.A_Gaunt_Walk
        return TSoftObjectPtr<T>(FSoftObjectPath(
            FString::Printf(TEXT("%s%s/%s.%s"), GauntFolder, SubPath, Name, Name)));
    }

    /** Load a soft reference only if its package exists, so missing optional assets stay quiet. */
    template <typename T>
    T* LoadIfPresent(const TSoftObjectPtr<T>& Ptr)
    {
        if (Ptr.IsNull())
        {
            return nullptr;
        }
        if (T* Loaded = Ptr.Get())
        {
            return Loaded;
        }
        return FPackageName::DoesPackageExist(Ptr.GetLongPackageName()) ? Ptr.LoadSynchronous() : nullptr;
    }
}

AGauntAnomaly::AGauntAnomaly()
{
    // 1.90 m tall, thin.
    GetCapsuleComponent()->InitCapsuleSize(34.f, 95.f);

    StandIn = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StandIn"));
    StandIn->SetupAttachment(GetCapsuleComponent());
    StandIn->SetCollisionEnabled(ECollisionEnabled::NoCollision);   // the capsule takes the hits
    StandIn->SetRelativeRotation(FRotator(0.f, MeshYaw, 0.f));

    // A lanky stalker: a bit slower than the base enemy, but long arms.
    MoveSpeed = 400.f;
    AttackRange = 175.f;
    EyeHeight = 80.f;
    bGrabbable = false;   // nobody holds the Gaunt: no grabs, staggers or knockdowns
    MovesLike = NAME_None;

    // Something that lives in the dark: sees better in it, hears better, heavy slow steps.
    DarkSightRange = 1100.f;
    HearingScale = 1.3f;
    FootstepPitch = 0.68f;
    FootstepVolume = 0.9f;
    bHasVoice = false;    // it has its own (Vocalise)

    StandInMesh = GauntAsset<UStaticMesh>(TEXT(""), TEXT("SM_AH_Gaunt"));
    RiggedMesh  = GauntAsset<USkeletalMesh>(TEXT(""), TEXT("SK_AH_Gaunt"));
    IdleAnim    = GauntAsset<UAnimationAsset>(TEXT("/Anims"), TEXT("A_Gaunt_Idle"));
    WalkAnim    = GauntAsset<UAnimationAsset>(TEXT("/Anims"), TEXT("A_Gaunt_Walk"));
    RunAnim     = GauntAsset<UAnimationAsset>(TEXT("/Anims"), TEXT("A_Gaunt_Run"));
    AttackAnim  = GauntAsset<UAnimationAsset>(TEXT("/Anims"), TEXT("A_Gaunt_Attack"));
    DyingAnim   = GauntAsset<UAnimationAsset>(TEXT("/Anims"), TEXT("A_Gaunt_Death"));
    SkinMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(
        TEXT("/Game/AnomalyHunter/Characters/Materials/MI_AH_GauntSkin.MI_AH_GauntSkin")));

    // The Gaunt is a creature, never a MetaHuman
    if (HumanBody)
    {
        HumanBody->ProfileName = TEXT("None");
    }
}

void AGauntAnomaly::ApplySkinMaterial()
{
    UMaterialInterface* Skin = LoadIfPresent(SkinMaterial);
    if (!Skin)
    {
        return;
    }
    if (StandIn && StandIn->GetStaticMesh())
    {
        for (int32 Slot = 0; Slot < StandIn->GetNumMaterials(); ++Slot)
        {
            StandIn->SetMaterial(Slot, Skin);
        }
    }
    if (USkeletalMeshComponent* Skel = GetMesh(); Skel && Skel->GetSkeletalMeshAsset())
    {
        for (int32 Slot = 0; Slot < Skel->GetNumMaterials(); ++Slot)
        {
            Skel->SetMaterial(Slot, Skin);
        }
    }
}

void AGauntAnomaly::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    ApplyVisuals();   // so it shows up properly when placed in the editor
    ApplySkinMaterial();
}

void AGauntAnomaly::ApplyVisuals()
{
    USkeletalMeshComponent* Skel = GetMesh();
    const float HalfHeight = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();

    USkeletalMesh* Rig = LoadIfPresent(RiggedMesh);
    if (!Rig && Skel)
    {
        Rig = Skel->GetSkeletalMeshAsset();   // a Blueprint child may have assigned its own
    }

    // Readiness only: clip quality must be approved externally at the authored paths.
    const auto HasCompatibleSequence = [Rig](const TSoftObjectPtr<UAnimationAsset>& Soft) -> bool
    {
        UAnimSequence* Sequence = Cast<UAnimSequence>(LoadIfPresent(Soft));
        return Sequence && Rig && Sequence->GetSkeleton()
            && Sequence->GetSkeleton() == Rig->GetSkeleton()
            && !Sequence->IsValidAdditive() && FMath::IsFinite(Sequence->GetPlayLength())
            && Sequence->GetPlayLength() > KINDA_SMALL_NUMBER;
    };
    const bool bCompleteClipSet = Rig && Skel
        && HasCompatibleSequence(IdleAnim)
        && HasCompatibleSequence(WalkAnim)
        && HasCompatibleSequence(RunAnim)
        && HasCompatibleSequence(AttackAnim)
        && HasCompatibleSequence(DyingAnim);

    // Construction never warms up animation or reveals an uninitialized rig.
    const bool bSameRig = Skel && Skel->GetSkeletalMeshAsset() == Rig;
    UGauntAnimInstance* Anim = Skel ? Cast<UGauntAnimInstance>(Skel->GetAnimInstance()) : nullptr;
    bRiggedPoseReady = bRiggedPoseReady && bCompleteClipSet && bSameRig
        && GetWorld() && GetWorld()->IsGameWorld() && Anim && Anim->IsInitialized();
    if (!bRiggedPoseReady)
    {
        if (Skel)
        {
            Skel->SetVisibility(false);
        }
        if (UStaticMesh* StandInAsset = LoadIfPresent(StandInMesh))
        {
            StandIn->SetStaticMesh(StandInAsset);
            StandIn->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator(0.f, MeshYaw, 0.f));
        }
        StandIn->SetVisibility(true);
    }

    if (bCompleteClipSet)
    {
        if (!bSameRig)
        {
            Skel->SetSkeletalMeshAsset(Rig);
        }
        // Fit imported reference bounds, not animated bounds; never resize the capsule.
        const double SafeHalfHeight = FMath::IsFinite(HalfHeight) && HalfHeight > 0.f
            ? static_cast<double>(HalfHeight) : 95.0;
        const double TargetHeight = 2.0 * SafeHalfHeight;
        const FBoxSphereBounds ImportedBounds = Rig->GetImportedBounds();
        const double ImportedHeight = 2.0 * ImportedBounds.BoxExtent.Z;
        const double ImportedMinZ = ImportedBounds.Origin.Z - ImportedBounds.BoxExtent.Z;
        double VisualScale = 1.0;
        double VisualZ = -SafeHalfHeight; // Safe fallback for invalid bounds / foot-origin rigs.
        if (FMath::IsFinite(ImportedBounds.Origin.Z)
            && FMath::IsFinite(ImportedBounds.BoxExtent.Z)
            && FMath::IsFinite(ImportedHeight) && ImportedHeight > KINDA_SMALL_NUMBER
            && FMath::IsFinite(ImportedMinZ))
        {
            const double CandidateScale = TargetHeight / ImportedHeight;
            if (FMath::IsFinite(CandidateScale))
            {
                const double BoundedScale = FMath::Clamp(CandidateScale, 0.25, 4.0);
                const double CandidateZ = -SafeHalfHeight - ImportedMinZ * BoundedScale;
                if (FMath::IsFinite(CandidateZ))
                {
                    VisualScale = BoundedScale;
                    VisualZ = FMath::Clamp(CandidateZ, -2.0 * TargetHeight, 2.0 * TargetHeight);
                }
            }
        }
        Skel->SetRelativeScale3D(FVector(VisualScale));
        Skel->SetRelativeLocationAndRotation(FVector(0.0, 0.0, VisualZ), FRotator(0.f, MeshYaw, 0.f));
        Skel->SetVisibility(bRiggedPoseReady);
        StandIn->SetVisibility(!bRiggedPoseReady);
        bRigged = true;
        return;
    }

    bRigged = false;
    if (Skel)
    {
        Skel->SetVisibility(false);
        Skel->SetSkeletalMeshAsset(nullptr);
    }
    if (UStaticMesh* StandInAsset = LoadIfPresent(StandInMesh))
    {
        // The Meshy model's origin is the middle of the body = the capsule centre.
        StandIn->SetStaticMesh(StandInAsset);
        StandIn->SetVisibility(true);
        StandIn->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator(0.f, MeshYaw, 0.f));
    }
}

void AGauntAnomaly::BeginPlay()
{
    ApplyVisuals();   // before Super, so AEnemy sees a body and doesn't show the debug capsule
    ApplySkinMaterial();

    if (bRigged)
    {
        const auto LoadSequence = [this](const TSoftObjectPtr<UAnimationAsset>& Soft) -> UAnimationAsset*
        {
            UAnimationAsset* Asset = LoadIfPresent(Soft);
            UAnimSequence* Sequence = Cast<UAnimSequence>(Asset);
            USkeletalMesh* MeshAsset = GetMesh()->GetSkeletalMeshAsset();
            if (Sequence && MeshAsset && Sequence->GetSkeleton()
                && Sequence->GetSkeleton() == MeshAsset->GetSkeleton()
                && !Sequence->IsValidAdditive() && FMath::IsFinite(Sequence->GetPlayLength())
                && Sequence->GetPlayLength() > KINDA_SMALL_NUMBER)
            {
                return Sequence;
            }
            if (Asset)
            {
                UE_LOG(LogTemp, Warning, TEXT("Gaunt ignores unsupported, additive, empty or mismatched clip: %s"),
                    *Soft.ToSoftObjectPath().ToString());
            }
            return nullptr;
        };
        LoadedIdle   = LoadSequence(IdleAnim);
        LoadedWalk   = LoadSequence(WalkAnim);
        LoadedRun    = LoadSequence(RunAnim);
        LoadedAttack = LoadSequence(AttackAnim);
        USkeletalMeshComponent* Skel = GetMesh();
        // Only BeginPlay in a game world may warm up the hidden rig, never construction.
        if (GetWorld() && GetWorld()->IsGameWorld())
        {
            Skel->SetAnimInstanceClass(UGauntAnimInstance::StaticClass());
            UGauntAnimInstance* Anim = Cast<UGauntAnimInstance>(Skel->GetAnimInstance());
            UAnimSequence* IdleSequence = Cast<UAnimSequence>(LoadedIdle.Get());
            bool bCanEvaluate = Anim && Anim->IsInitialized() && Anim->IsUpdateAnimationEnabled() && IdleSequence
                && Skel->IsRegistered() && Skel->bEnableAnimation && !Skel->bForceRefpose
                && Skel->GetNumComponentSpaceTransforms() > 0;
#if WITH_EDITOR
            bCanEvaluate = bCanEvaluate && !Skel->GetSkeletalMeshAsset()->IsCompiling();
#endif
            if (bCanEvaluate)
            {
                // Drain old work before requesting Idle; the refresh below must evaluate this request.
                Skel->HandleExistingParallelEvaluationTask(true, true);
                const auto SavedVisibilityTick = Skel->VisibilityBasedAnimTickOption;
                const bool bSavedURO = Skel->bEnableUpdateRateOptimizations;
                const bool bSavedExternalTick = Skel->IsUsingExternalTickRateControl();
                Skel->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
                Skel->bEnableUpdateRateOptimizations = false;
                Skel->EnableExternalTickRateControl(false);
                const uint64 IdleRequestSerial = Anim->RequestClip(IdleSequence, true, 1.f, LocomotionBlendSeconds, false);
                Skel->TickAnimation(0.f, false);
                Skel->RefreshBoneTransforms(nullptr); // No tick function: synchronous evaluation/finalization.
                Skel->EnableExternalTickRateControl(bSavedExternalTick);
                Skel->bEnableUpdateRateOptimizations = bSavedURO;
                Skel->VisibilityBasedAnimTickOption = SavedVisibilityTick;
                bRiggedPoseReady = Skel->GetAnimInstance() == Anim && Anim->IsInitialized()
                    && IdleRequestSerial != 0
                    && Anim->HasEvaluatedClipRequest(IdleSequence, IdleRequestSerial);
            }
        }
        if (bRiggedPoseReady)
        {
            // Do not reassign the mesh or animation class during the reveal.
            Skel->SetVisibility(true);
            StandIn->SetVisibility(false);
            PreviousAnimationLocation = GetActorLocation();
            PreviousAnimationTime = GetWorld()->GetTimeSeconds();
            UpdateRiggedAnimation();
        }
        else
        {
            // Failed initialization stays on the original static body, including its death fallback.
            bRigged = false;
            Skel->SetVisibility(false);
            Skel->SetSkeletalMeshAsset(nullptr);
            StandIn->SetVisibility(true);
        }
    }
    Super::BeginPlay();

    NextTwitchTime = static_cast<float>(GetWorld()->GetTimeSeconds() + FMath::FRandRange(TwitchInterval.X, TwitchInterval.Y));
    NextClickTime = static_cast<float>(GetWorld()->GetTimeSeconds()) + FMath::FRandRange(ClickInterval.X, ClickInterval.Y);

    // Its breathing, always on, carried with it (walls muffle it through the attenuation)
    if (USoundBase* Breath = AHRealism::GeneratedSound(TEXT("SW_Gaunt_Breath_Loop")))
    {
        BreathAudio = UGameplayStatics::SpawnSoundAttached(Breath, GetRootComponent(), NAME_None,
            FVector(0.f, 0.f, 60.f), EAttachLocation::KeepRelativeOffset, true, 0.5f, 1.f,
            FMath::FRandRange(0.f, 4.f), AHRealism::Attenuation(BreathRange), nullptr, false);
    }
}

void AGauntAnomaly::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);   // the AI; does nothing once dead

    if (bRigged)
    {
        if (!bDead)
        {
            UpdateRiggedAnimation();
        }
    }
    else
    {
        UpdateStandIn(DeltaTime);   // also runs the death topple
    }

    if (!bDead)
    {
        UpdateInterference();
        UpdateVoice(DeltaTime);
        UpdateGrab();
    }
}

// ------------------------------------------------------------------ hunting

void AGauntAnomaly::HandleState_Chase(float DeltaTime)
{
    AMyFPSPawn* Player = Cast<AMyFPSPawn>(PlayerPawn);
    if (bGrabbing)
    {
        MoveTowards(GetActorLocation(), DeltaTime, 1000000.f, 0.f);    // hold on
        FacePlayer(DeltaTime);
        return;
    }
    if (!Player || Player->IsDead())
    {
        Super::HandleState_Chase(DeltaTime);
        return;
    }

    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    const FVector Head = GetPawnViewLocation();
    const float Dist = static_cast<float>(FVector::Dist(GetActorLocation(), Player->GetActorLocation()));

    // The light: up close the beam makes it shriek and back off into the dark
    if (Now < FlinchUntil)
    {
        FVector Away = GetActorLocation() - Player->GetActorLocation();
        Away.Z = 0.f;
        MoveTowards(GetActorLocation() + Away.GetSafeNormal() * 500.f, DeltaTime, 60.f, 1.15f);
        return;
    }
    if (Now >= FlinchCooldownUntil && Dist < TorchFlinchDistance && Player->IsTorchShiningAt(Head))
    {
        FlinchUntil = Now + FlinchDuration;
        FlinchCooldownUntil = FlinchUntil + FlinchCooldown;
        Vocalise(TEXT("SW_Gaunt_Screech"), 1, 1.f, 3500.f);
        TwitchRot = FRotator(16.f, FMath::FRandRange(-25.f, 25.f), FMath::FRandRange(-12.f, 12.f));   // recoils
        Lunge = 0.f;
        if (UBodycamLensComponent* Lens = Player->GetBodycamLens())
        {
            Lens->ForceGlitch(0.5f, false);
        }
        return;
    }

    // Stalking: at a distance it only moves while you aren't looking at it
    if (Dist > StalkDistance && CanDetectPlayer(true))
    {
        UpdatePlayerObservation(DeltaTime);
        const FVector ToMe = (Head - Player->GetPawnViewLocation()).GetSafeNormal();
        bStalkFrozen = FVector::DotProduct(Player->GetViewRotation().Vector(), ToMe) > LookedAtCosine;
        if (bStalkFrozen)
        {
            MoveTowards(GetActorLocation(), DeltaTime, 1000000.f, 0.f);
            FacePlayer(DeltaTime);
        }
        else
        {
            MoveTowards(Player->GetActorLocation(), DeltaTime, 60.f, StalkSpeedScale);
        }
        return;
    }
    bStalkFrozen = false;
    Super::HandleState_Chase(DeltaTime);   // close: the learned chase (rush / flank / circle...) and attack
}

void AGauntAnomaly::UpdateGrab()
{
    if (!bGrabbing)
    {
        return;
    }
    Lunge = FMath::Max(Lunge, 0.8f);                 // leaning right into your face
    AMyFPSPawn* Player = Cast<AMyFPSPawn>(PlayerPawn);
    if (!Player || Player->IsDead())
    {
        bGrabbing = false;
        return;
    }
    if (GetWorld()->GetTimeSeconds() >= GrabEndTime)
    {
        bGrabbing = false;
        ASmartEnemy::PerformAttack();                // the blow (and the learning reward) lands now
    }
}

// ------------------------------------------------------------------ voice

void AGauntAnomaly::Vocalise(const TCHAR* Prefix, int32 Variants, float Volume, float Range)
{
    AHRealism::PlayAt(this, AHRealism::RandomVariant(Prefix, Variants), GetPawnViewLocation(), Volume,
        FMath::FRandRange(0.92f, 1.06f), Range);
}

void AGauntAnomaly::UpdateVoice(float DeltaTime)
{
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    const bool bHunting = (State == EAIState::Chase || State == EAIState::Attack);

    // It's seen you
    if (bHunting && (PrevAIState == EAIState::Patrol || PrevAIState == EAIState::Search))
    {
        Vocalise(TEXT("SW_Gaunt_Growl"), 1, 1.f, 3000.f);
    }
    PrevAIState = State;

    if (BreathAudio)
    {
        const float Want = bGrabbing ? 1.3f : (bHunting ? 1.f : (State == EAIState::Search ? 0.75f : 0.45f));
        BreathAudio->SetVolumeMultiplier(FMath::FInterpTo(BreathAudio->VolumeMultiplier, Want, DeltaTime, 2.f));
        BreathAudio->SetPitchMultiplier(bHunting ? 1.12f : 1.f);   // breathing faster
    }

    if (Now >= NextClickTime)
    {
        Vocalise(TEXT("SW_Gaunt_Click"), 3, bStalkFrozen ? 1.f : 0.75f, 2200.f);
        const float Scale = bStalkFrozen ? 0.4f : (bHunting ? 0.7f : 1.f);   // clicks at you while you stare
        NextClickTime = Now + FMath::FRandRange(ClickInterval.X, ClickInterval.Y) * Scale;
    }
}

void AGauntAnomaly::PerformAttack()
{
    if (bGrabbing)
    {
        return;
    }
    AMyFPSPawn* Player = Cast<AMyFPSPawn>(PlayerPawn);
    if (GrabDuration > 0.f && Player && !Player->IsDead() && Player->GetHealth() <= AttackDamage + 0.5f)
    {
        // A killing blow is a grab first
        bGrabbing = true;
        GrabEndTime = static_cast<float>(GetWorld()->GetTimeSeconds()) + GrabDuration;
        Player->Grab(this, GrabDuration + 0.3f);
        Vocalise(TEXT("SW_Gaunt_Scream"), 1, 1.f, 5000.f);
        Lunge = 1.f;
        if (bRigged && LoadedAttack)
        {
            AttackAnimUntil = static_cast<float>(GetWorld()->GetTimeSeconds()) + LoadedAttack->GetPlayLength();
            bRestartRiggedAttack = true;
        }
        return;
    }

    Super::PerformAttack();
}

void AGauntAnomaly::OnTell(const FAHSwing& Swing)
{
    // it rattles, and leans back before it leans in
    Vocalise(TEXT("SW_Gaunt_Growl"), 1, 1.f, 3000.f);
    Lunge = 1.f;
    if (bRigged && LoadedAttack)
    {
        AttackAnimUntil = static_cast<float>(GetWorld()->GetTimeSeconds()) + LoadedAttack->GetPlayLength();
        bRestartRiggedAttack = true;   // blend into a fresh player, retaining the outgoing pose
    }
}

void AGauntAnomaly::OnDeath()
{
    Super::OnDeath();   // Q-table bookkeeping, stop moving, death clip + ragdoll when rigged

    bGrabbing = false;
    if (BreathAudio)
    {
        BreathAudio->FadeOut(1.5f, 0.f);
    }
    Vocalise(TEXT("SW_Gaunt_Screech"), 1, 1.f, 4000.f);

    if (!bRigged)
    {
        // Topple away from whoever killed it.
        FallAlpha = 0.f;
        FallSign = 1.f;
        if (PlayerPawn)
        {
            const FVector Away = GetActorLocation() - PlayerPawn->GetActorLocation();
            FallSign = FVector::DotProduct(Away, GetActorForwardVector()) >= 0.f ? 1.f : -1.f;
        }
        FallSide = FMath::FRandRange(-0.35f, 0.35f);
    }
}

// ------------------------------------------------------------------ rigged

void AGauntAnomaly::UpdateRiggedAnimation()
{
    // Never reclaim the mesh from AEnemy's death single-node player or ragdoll.
    if (bDead)
    {
        return;
    }
    UGauntAnimInstance* Anim = Cast<UGauntAnimInstance>(GetMesh()->GetAnimInstance());
    if (!Anim)
    {
        return;
    }

    const double Now = GetWorld()->GetTimeSeconds();
    const double Elapsed = Now - PreviousAnimationTime;
    const FVector Position = GetActorLocation();
    const double Distance = FVector::Dist2D(Position, PreviousAnimationLocation);
    // Includes realized CharacterMovement motion, not just requested velocity/input.
    // Reject teleports and long sampling gaps instead of interpreting them as strides.
    const double MaxSpeed = FMath::Max(1.0, static_cast<double>(FMath::Abs(MoveSpeed)) * 1.5);
    if (Elapsed > KINDA_SMALL_NUMBER && Elapsed <= 0.25 && FMath::IsFinite(Distance)
        && Distance <= FMath::Max(100.0, MaxSpeed * Elapsed * 3.0))
    {
        const float MeasuredSpeed = static_cast<float>(Distance / Elapsed);
        RiggedSpeed = FMath::FInterpTo(RiggedSpeed, MeasuredSpeed, static_cast<float>(Elapsed), 10.f);
    }
    else if (Elapsed > KINDA_SMALL_NUMBER)
    {
        RiggedSpeed = 0.f;
    }
    PreviousAnimationLocation = Position;
    PreviousAnimationTime = Now;

    // Schmitt thresholds prevent speed noise from constantly restarting transitions.
    bAnimationMoving = RiggedSpeed > (bAnimationMoving ? 10.f : 20.f);
    const float RunThreshold = FMath::IsFinite(RunSpeedThreshold) ? FMath::Max(40.f, RunSpeedThreshold) : 260.f;
    bAnimationRunning = bAnimationMoving
        && RiggedSpeed > RunThreshold + (bAnimationRunning ? -20.f : 20.f);

    UAnimationAsset* Want = LoadedIdle.Get();
    const bool bAttack = LoadedAttack && (Now < AttackAnimUntil || bRestartRiggedAttack);
    if (bAttack)
    {
        Want = LoadedAttack.Get();
    }
    else if (bAnimationRunning)
    {
        Want = LoadedRun ? LoadedRun.Get() : (LoadedWalk ? LoadedWalk.Get() : LoadedIdle.Get());
    }
    else if (bAnimationMoving)
    {
        Want = LoadedWalk ? LoadedWalk.Get() : (LoadedRun ? LoadedRun.Get() : LoadedIdle.Get());
    }
    else if (!Want)
    {
        Want = LoadedWalk ? LoadedWalk.Get() : LoadedRun.Get();
    }

    float Rate = 1.f; // Attack length and authoritative gameplay timers remain unchanged.
    if (!bAttack && Want && (Want == LoadedWalk.Get() || Want == LoadedRun.Get()))
    {
        const float Nominal = Want == LoadedRun.Get() ? NominalRunSpeed : NominalWalkSpeed;
        Rate = FMath::Clamp(RiggedSpeed / (FMath::IsFinite(Nominal) ? FMath::Max(1.f, Nominal) : 180.f), 0.65f, 1.5f);
    }
    const float Blend = bAttack ? FMath::Clamp(AttackEntrySeconds, 0.08f, 0.12f)
        : (bWasAnimatingAttack ? FMath::Clamp(AttackRecoverySeconds, 0.12f, 0.18f)
            : FMath::Clamp(LocomotionBlendSeconds, 0.12f, 0.20f));
    Anim->RequestClip(Cast<UAnimSequence>(Want), !bAttack, Rate, Blend, bAttack && bRestartRiggedAttack);
    bRestartRiggedAttack = false;
    bWasAnimatingAttack = bAttack;
}

// ------------------------------------------------------------------ stand-in

void AGauntAnomaly::UpdateStandIn(float DeltaTime)
{
    if (!StandIn || !StandIn->GetStaticMesh())
    {
        return;
    }

    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    const float HalfHeight = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
    const FVector Feet(0.f, 0.f, -HalfHeight);

    FQuat Offset = FQuat::Identity;   // in the actor's frame: pitch < 0 leans forwards
    FVector Lift = FVector::ZeroVector;

    if (FallAlpha >= 0.f)
    {
        // Dead: tip over from the feet, accelerating like a falling plank.
        FallAlpha = FMath::Min(1.f, FallAlpha + DeltaTime / 0.8f);
        const float T = FallAlpha * FallAlpha;
        const float Angle = 84.f * T;
        Offset = FRotator(-FallSign * Angle, 0.f, FallSide * Angle).Quaternion();
        Lift = FVector(0.f, 0.f, 12.f * T);   // it's ~20 cm thick lying down
    }
    else
    {
        const float Speed = static_cast<float>(GetVelocity().Size2D());
        SmoothedSpeed = FMath::FInterpTo(SmoothedSpeed, Speed, DeltaTime, 6.f);
        const float Move01 = FMath::Clamp(SmoothedSpeed / FMath::Max(MoveSpeed, 1.f), 0.f, 1.f);

        StridePhase += DeltaTime * SmoothedSpeed / FMath::Max(StrideLength, 1.f) * UE_PI;
        const float Bob = FMath::Abs(FMath::Sin(StridePhase)) * BobHeight * Move01;
        const float Sway = FMath::Sin(StridePhase) * SwayDegrees * Move01;
        const float Breath = FMath::Sin(Now * 1.3f) * 1.5f * (1.f - Move01);

        // Nervous twitches, more often while it's hunting you.
        if (Now >= NextTwitchTime)
        {
            TwitchRot = FRotator(FMath::FRandRange(-0.5f, 0.5f) * TwitchDegrees,
                                 FMath::FRandRange(-1.f, 1.f) * TwitchDegrees,
                                 FMath::FRandRange(-0.7f, 0.7f) * TwitchDegrees);
            const bool bHunting = (State == EAIState::Chase || State == EAIState::Attack);
            NextTwitchTime = Now + static_cast<float>(FMath::FRandRange(TwitchInterval.X, TwitchInterval.Y)) * (bHunting ? 0.5f : 1.f);
        }
        TwitchRot = FMath::RInterpTo(TwitchRot, FRotator::ZeroRotator, DeltaTime, 7.f);
        Lunge = FMath::FInterpTo(Lunge, 0.f, DeltaTime, 5.f);

        const float Lean = MaxLean * Move01 + 22.f * Lunge + Breath;
        Offset = (FRotator(-Lean, 0.f, Sway) + TwitchRot).Quaternion();
        Lift = FVector(0.f, 0.f, Bob);
    }

    // Pivot about the feet so leaning/falling doesn't slide them along the ground.
    const FQuat Rot = Offset * FRotator(0.f, MeshYaw, 0.f).Quaternion();
    const FVector Loc = Feet - Offset.RotateVector(Feet) + Lift;
    StandIn->SetRelativeLocationAndRotation(Loc, Rot);
}

// ------------------------------------------------------------------ bodycam

void AGauntAnomaly::UpdateInterference()
{
    AMyFPSPawn* Player = Cast<AMyFPSPawn>(PlayerPawn);
    UBodycamLensComponent* Lens = Player ? Player->GetBodycamLens() : nullptr;
    if (!Lens || InterferenceStartDistance <= InterferenceFullDistance)
    {
        return;
    }

    const float Dist = static_cast<float>(FVector::Dist(GetActorLocation(), Player->GetActorLocation()));
    if (Dist >= InterferenceStartDistance)
    {
        return;
    }

    float Amount = 1.f - FMath::Clamp((Dist - InterferenceFullDistance) /
        (InterferenceStartDistance - InterferenceFullDistance), 0.f, 1.f);
    Amount *= Amount;   // faint at the edge, ramps up as it closes in
    if (State == EAIState::Chase || State == EAIState::Attack)
    {
        Amount += HuntingInterferenceBoost;
    }
    Lens->ReportInterference(FMath::Clamp(Amount, 0.f, 1.f));
}
