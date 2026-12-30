// AHChoir.cpp: what it does. How it moves is in AHChoirBody.cpp

#include "AHChoir.h"
#include "AHChoirData.h"
#include "AHFxComponent.h"
#include "AHLimbs.h"
#include "AHMetaHumanBodyComponent.h"
#include "BodycamLensComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"

namespace
{
    constexpr float ChoirTall = 95.f, ChoirLow = 44.f;      // half heights: standing, and on its hands
    constexpr float ChoirReach = 178.f;                     // from your eyes, stepping in

    // ah.Choir [1 | 2 | 3 | take | hear]
    FAutoConsoleCommandWithWorldAndArgs CmdChoir(TEXT("ah.Choir"), TEXT("The Choir: 1, 2, 3 = that body, take = one more piece / lung / head, hear = you made a noise. Makes one in front of you if there isn't one"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            APawn* Player = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
            if (!Player)
            {
                return;
            }
            AAHChoir* It = nullptr;
            for (TActorIterator<AAHChoir> Each(World); Each && !It; ++Each)
            {
                It = *Each;
            }
            if (!It)
            {
                const FTransform At(FRotator(0.f, Player->GetActorRotation().Yaw + 180.f, 0.f), Player->GetActorLocation() + Player->GetActorForwardVector().GetSafeNormal2D() * 380.f);
                It = World->SpawnActorDeferred<AAHChoir>(AAHChoir::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
                It->RoomHalf = FVector(1200.f, 1200.f, 400.f);
                UGameplayStatics::FinishSpawningActor(It, At);
            }
            const FString What = Args.Num() > 0 ? Args[0].ToLower() : TEXT("");
            if (What == TEXT("take")) It->TakeOne();
            else if (What == TEXT("hear")) It->HearNoise(Player->GetActorLocation(), 3000.f, Player);
            else if (What.IsNumeric()) It->Skip(FCString::Atoi(*What));
        }));
}

AAHChoir::AAHChoir()
{
    if (HumanBody)
    {
        HumanBody->ProfileName = TEXT("None");      // it has its own. Three
    }
    GetCapsuleComponent()->InitCapsuleSize(50.f, ChoirTall);
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->bOrientRotationToMovement = false;
        Move->RotationRate = FRotator(0.f, 330.f, 0.f);
        Move->MaxAcceleration = 700.f;
        Move->BrakingDecelerationWalking = 700.f;
        Move->GroundFriction = 5.f;
        Move->MaxStepHeight = 52.f;                     // it goes over the chairs, not round them
        Move->SetWalkableFloorAngle(78.f);
    }
    static const TCHAR* const Names[] = { TEXT("Vestment"), TEXT("Bellows"), TEXT("Listeners") };
    for (const TCHAR* Name : Names)
    {
        UPoseableMeshComponent* M = CreateDefaultSubobject<UPoseableMeshComponent>(Name);
        M->SetupAttachment(GetCapsuleComponent());
        M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        M->SetUsingAbsoluteLocation(true);
        M->SetUsingAbsoluteRotation(true);
        M->SetUsingAbsoluteScale(true);
        M->SetBoundsScale(1.5f);
        M->SetVisibility(false);
        Meshes.Add(M);
    }
    for (int32 i = 0; i < 9; ++i)
    {
        // what a bullet or a blade meets
        USphereComponent* S = CreateDefaultSubobject<USphereComponent>(*FString::Printf(TEXT("Hit_%d"), i));
        S->SetupAttachment(GetCapsuleComponent());
        S->SetUsingAbsoluteLocation(true);
        S->InitSphereRadius(20.f);
        S->SetCollisionObjectType(ECC_Pawn);
        S->SetCollisionResponseToAllChannels(ECR_Ignore);
        S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        S->SetCanEverAffectNavigation(false);
        Hits.Add(S);
    }

    MaxHealth = 100000.f;
    MoveSpeed = GlideSpeed;
    DetectionRadius = DarkSightRange = CloseSenseRadius = 0.f;
    HearingScale = 1.9f;
    WallMuffle = 0.65f;
    NoiseLocationError = 0.05f;
    EyeHeight = 40.f;
    AttackRange = 120.f;
    bPlayFootsteps = false;
    bHasVoice = false;
    bGrabbable = false;             // not with one hand
    PatrolRadius = 900.f;
    WakeRadius = 0.f;
    ScreamTime = 0.f;
}

void AAHChoir::BeginPlay()
{
    Super::BeginPlay();
    GetCapsuleComponent()->SetHiddenInGame(true);
    Room = GetActorLocation() + RoomMiddle;
    HeardAt = RoamTo = GetActorLocation();
    FacingYaw = static_cast<float>(GetActorRotation().Yaw);
    FaceAt = GetActorLocation() + FVector(0.f, 0.f, 120.f);
    for (float& L : LungLeft) L = LungHealth;
    for (float& H : HeadLeft) H = HeadHealth;
    Gaze.SetNumZeroed(18);
    JawNow.SetNumZeroed(18);
    if (!BuildBody())
    {
        UE_LOG(LogTemp, Warning, TEXT("%s: no SKM_AH_Choir_*, so it's a capsule (Tools/choir_ue59.py)"), *GetName());
        GetCapsuleComponent()->SetHiddenInGame(false);
    }
    // one voice each, all started together so they stay in time
    for (int32 i = 0; i < 7; ++i)
    {
        UAudioComponent* A = NewObject<UAudioComponent>(this);
        A->bAutoActivate = false;
        A->bAutoDestroy = false;
        A->SetupAttachment(GetCapsuleComponent());
        A->SetUsingAbsoluteLocation(true);
        A->AttenuationSettings = AHRealism::Attenuation(2800.f);
        A->SetSound(AHRealism::GeneratedSound(FString::Printf(TEXT("SW_Choir_Voice_%02d_Loop"), i + 1)));
        A->SetVolumeMultiplier(0.001f);
        A->RegisterComponent();
        Voices.Add(A);
        Loud.Add(0.f);
    }
    for (UAudioComponent* A : Voices)
    {
        if (A->Sound) A->Play();
    }
    SetStage(1);
    SetMood(EAHChoirMood::Singing);
}

// ------------------------------------------------------------------ mind

float AAHChoir::MoodTime() const
{
    return static_cast<float>(GetWorld()->GetTimeSeconds()) - MoodSince;
}

int32 AAHChoir::GetHeadsLeft() const
{
    int32 N = 0;
    for (const bool b : bLost) N += b ? 0 : 1;
    return N;
}

int32 AAHChoir::PiecesOff() const
{
    int32 N = 0;
    for (const bool b : bOff) N += b ? 1 : 0;
    return N;
}

void AAHChoir::SetShape(float Radius, float Half)
{
    const float Was = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
    GetCapsuleComponent()->SetCapsuleSize(Radius, Half);
    AddActorWorldOffset(FVector(0.f, 0.f, Half - Was), false, nullptr, ETeleportType::TeleportPhysics);
}

void AAHChoir::SetStage(int32 New)
{
    Stage = New;
    StageAt = static_cast<float>(GetWorld()->GetTimeSeconds());
    UCharacterMovementComponent* Move = GetCharacterMovement();
    if (New == 3)
    {
        SetShape(33.f, ChoirLow);
        EyeHeight = 30.f;
        if (Move)
        {
            Move->bOrientRotationToMovement = true;
            Move->MaxAcceleration = 3000.f;
            Move->BrakingDecelerationWalking = 1700.f;
            Move->MaxStepHeight = 60.f;          // nothing in a hospital's in its way
        }
    }
    if (Bodies[0].IsReady()) Meshes[0]->SetVisibility(New == 1);
    if (Bodies[1].IsReady()) Meshes[1]->SetVisibility(New == 2);
    if (Bodies[2].IsReady()) Meshes[2]->SetVisibility(New == 3);
    for (int32 i = 0; i < Hits.Num(); ++i)
    {
        const bool bUse = New == 1 ? i < 4 : New == 2 ? i < 5 : i < 9;
        Hits[i]->SetCollisionEnabled(bUse ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
        Hits[i]->SetSphereRadius(New == 1 ? (i == 3 ? 34.f : 60.f) : New == 2 ? (i < 2 ? 32.f : i == 2 ? 48.f : 40.f) : (i < 7 ? 17.f : 42.f));
    }
}

void AAHChoir::SetMood(EAHChoirMood New)
{
    Mood = New;
    MoodSince = static_cast<float>(GetWorld()->GetTimeSeconds());
    bSaid = false;
    StuckFor = TouchFor = 0.f;
    const auto Cry = [this](const TCHAR* Sound, int32 Count, float Volume, float Range)
    {
        AHRealism::PlayAt(this, AHRealism::RandomVariant(Sound, Count), FaceAt, Volume, FMath::FRandRange(0.97f, 1.03f), Range);
    };
    switch (New)
    {
    case EAHChoirMood::Singing:     SwitchState(EAIState::Patrol); SeenFor = 0.f; break;
    case EAHChoirMood::Gliding:     SwitchState(EAIState::Chase); break;
    case EAHChoirMood::Holding:     SwitchState(EAIState::Attack); Cry(TEXT("SW_Choir_Hold"), 2, 1.f, 2500.f); break;
    case EAHChoirMood::Recoiling:   SwitchState(EAIState::Chase); MoodFor = 1.7f; Knock += -GetActorForwardVector() * 9.f; break;
    case EAHChoirMood::Unveiling:
        SwitchState(EAIState::Search);
        MoodFor = 3.0f;
        LetGo();
        Cry(TEXT("SW_Choir_Slide"), 1, 1.f, 4000.f);
        break;
    case EAHChoirMood::Walking:     SwitchState(EAIState::Chase); MoodFor = FMath::FRandRange(1.8f, 2.8f); break;
    case EAHChoirMood::Inhaling:    SwitchState(EAIState::Attack); MoodFor = InhaleSeconds; Cry(TEXT("SW_Choir_Inhale"), 1, 1.f, 4000.f); break;
    case EAHChoirMood::Screaming:
        SwitchState(EAIState::Attack);
        MoodFor = ScreamSeconds;
        NextStrike = 0.f;
        Cry(TEXT("SW_Choir_Scream"), 1, bBurst[0] || bBurst[1] ? 0.8f : 1.f, 7000.f);
        ReportNoise(this, GetActorLocation(), 4500.f, this);
        break;
    case EAHChoirMood::Winded:      SwitchState(EAIState::Search); MoodFor = 1.4f; break;
    case EAHChoirMood::Collapsing:  SwitchState(EAIState::Search); MoodFor = 3.1f; break;
    case EAHChoirMood::Listening:   SwitchState(EAIState::Patrol); MoodFor = FMath::FRandRange(2.4f, 4.6f); break;
    case EAHChoirMood::Creeping:    SwitchState(EAIState::Patrol); MoodFor = FMath::FRandRange(3.5f, 6.5f); break;
    case EAHChoirMood::Hunting:
        SwitchState(EAIState::Chase);
        MoodFor = 8.f;
        if (MoodSince - NextCreak > 0.f)
        {
            NextCreak = MoodSince + 5.f;
            Cry(TEXT("SW_Choir_Hunt"), 2, 1.f, 5000.f);
        }
        break;
    case EAHChoirMood::Feeling:     SwitchState(EAIState::Search); MoodFor = FMath::FRandRange(3.2f, 4.8f); break;
    case EAHChoirMood::Reeling:     SwitchState(EAIState::Search); MoodFor = 1.5f; break;
    case EAHChoirMood::Finished:
        LetGo();
        GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        for (USphereComponent* S : Hits) S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if (UCharacterMovementComponent* Move = GetCharacterMovement())
        {
            Move->StopMovementImmediately();
            Move->DisableMovement();
        }
        Cry(TEXT("SW_Choir_End"), 1, 1.f, 5000.f);
        break;
    }
}

void AAHChoir::FaceTo(const FVector& Where, float Dt, float Rate)
{
    const FVector To = (Where - GetActorLocation()).GetSafeNormal2D();
    if (!To.IsNearlyZero())
    {
        SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), FRotator(0.f, To.Rotation().Yaw, 0.f), Dt, Rate));
    }
}

bool AAHChoir::InRoom(const FVector& Where, float Spare) const
{
    const FVector D = (Where - Room).GetAbs();
    return D.X < RoomHalf.X + 90.f + Spare && D.Y < RoomHalf.Y + 90.f + Spare && D.Z < RoomHalf.Z;
}

FVector AAHChoir::KeepInRoom(const FVector& Where) const
{
    return FVector(FMath::Clamp(Where.X, Room.X - RoomHalf.X, Room.X + RoomHalf.X), FMath::Clamp(Where.Y, Room.Y - RoomHalf.Y, Room.Y + RoomHalf.Y), Where.Z);
}

void AAHChoir::GoTo(const FVector& Target, float Dt, float StopDist)
{
    // straight there: over what's low, round what isn't
    const FVector Me = GetActorLocation(), To = (Target - Me).GetSafeNormal2D();
    const float Far = static_cast<float>(FVector::Dist2D(Me, Target));
    UCharacterMovementComponent* Move = GetCharacterMovement();
    if (Far <= StopDist || !Move)
    {
        MoveTowards(Me, Dt, 1.e6f, 0.f);
        return;
    }
    FCollisionQueryParams Params(SCENE_QUERY_STAT(ChoirGo), true, this);
    const float Ahead = FMath::Min(60.f, Far - StopDist + 5.f);
    const FVector Middle(Me.X, Me.Y, Me.Z - ChoirTall + 54.f + 66.f);
    for (const float Aside : { 0.f, 25.f, -25.f, 50.f, -50.f, 75.f, -75.f, 100.f, -100.f })
    {
        const FVector Dir = To.RotateAngleAxis(Aside * (bGoLeft ? -1.f : 1.f), FVector::UpVector);
        FHitResult Hit;
        if (!GetWorld()->SweepSingleByObjectType(Hit, Middle, Middle + Dir * Ahead, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(46.f, 66.f), Params))
        {
            if (FMath::Abs(Aside) > 1.f) bGoLeft = Aside * (bGoLeft ? -1.f : 1.f) < 0.f;
            Move->MaxWalkSpeed = MoveSpeed * AEnemy::WorldPace;
            AddMovementInput(Dir, FMath::Clamp((Far - StopDist) / 60.f, 0.3f, 1.f));
            return;
        }
    }
    MoveTowards(Target, Dt, StopDist, 1.f);
}

bool AAHChoir::Touches(const AMyFPSPawn* You, float Reach) const
{
    if (!You || You->IsDead())
    {
        return false;
    }
    const FVector Me = GetActorLocation(), At = You->GetActorLocation();
    if (FVector::Dist2D(Me, At) > Reach || FMath::Abs(Me.Z - At.Z) > 190.f)
    {
        return false;
    }
    FHitResult Wall;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(ChoirTouch), false, this);
    return !GetWorld()->LineTraceSingleByObjectType(Wall, FVector(Me.X, Me.Y, At.Z + 25.f), At + FVector(0.f, 0.f, 25.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params);
}

void AAHChoir::Think(float Dt)
{
    AMyFPSPawn* You = Cast<AMyFPSPawn>(PlayerPawn);
    if (!You || Mood == EAHChoirMood::Finished)
    {
        return;
    }
    if (Stage == 1) ThinkRobe(Dt, You);
    else if (Stage == 2) ThinkBellows(Dt, You);
    else ThinkListeners(Dt, You);
}

void AAHChoir::ThinkRobe(float Dt, AMyFPSPawn* You)
{
    const float T = MoodTime(), Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    const FVector Me = GetActorLocation(), At = You->GetActorLocation();
    const FVector To = (At - Me).GetSafeNormal2D();
    auto Brake = [&]() { MoveTowards(Me, Dt, 1.e6f, 0.f); };
    switch (Mood)
    {
    case EAHChoirMood::Singing:
        Brake();
        // it lets you look, for a bit. The heads come round one at a time
        SeenFor = InRoom(At, 0.f) && HasLineOfSightToPlayer() ? SeenFor + Dt : FMath::Max(0.f, SeenFor - Dt * 0.3f);
        Heard01 = FMath::FInterpConstantTo(Heard01, SeenFor > 1.2f ? 1.f : 0.f, Dt, 0.45f);
        if (SeenFor > 4.6f || (SeenFor > 0.3f && FVector::Dist2D(Me, At) < 210.f))
        {
            SetMood(EAHChoirMood::Gliding);
        }
        break;

    case EAHChoirMood::Gliding:
        Heard01 = 1.f;
        MoveSpeed = GlideSpeed * (1.f + 0.07f * PiecesOff());
        FaceTo(At, Dt, 75.f);
        if (IsGripped())
        {
            Brake();
            TouchFor = 0.f;
            break;
        }
        GoTo(KeepInRoom(At), Dt, 72.f);
        TouchFor = Touches(You, 122.f) && Now > NextHold ? TouchFor + Dt : FMath::Max(0.f, TouchFor - Dt);
        if (TouchFor > 0.65f)
        {
            SetMood(EAHChoirMood::Holding);
        }
        break;

    case EAHChoirMood::Holding:
        Brake();
        FaceTo(At, Dt, 240.f);
        if (!bSaid)
        {
            bSaid = true;
            LetGo();
            You->Grab(this, 1.75f);
            NextStrike = 0.35f;
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, At, 1.f, 2000.f);
        }
        if (T > NextStrike && NextStrike < 1.6f)
        {
            NextStrike += 0.48f;
            UGameplayStatics::ApplyDamage(You, HoldDamage / 3.f, GetController(), this, UDamageType::StaticClass());
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, At + FVector(0.f, 0.f, 20.f), 0.7f, 1800.f);
            You->AddViewKick(7.f);
        }
        if (T > 1.8f)
        {
            You->AddBodyPush(To * 430.f);
            You->AddViewKick(10.f);
            Clutch = 0.f;
            NextHold = Now + 3.2f;
            SetMood(EAHChoirMood::Recoiling);
            MoodFor = 1.0f;
        }
        break;

    case EAHChoirMood::Recoiling:
        MoveSpeed = 90.f;
        FaceTo(At, Dt, 60.f);
        if (T < 0.7f) GoTo(KeepInRoom(Me - To * 120.f), Dt, 20.f);
        else Brake();
        if (T > MoodFor)
        {
            SetMood(EAHChoirMood::Gliding);
        }
        break;

    case EAHChoirMood::Unveiling:
        Brake();
        FaceTo(At, Dt, 25.f);
        if (T > NextBlood)
        {
            NextBlood = T + 0.12f;
            if (UAHFxComponent* Fx = AHLimbs::Fx(this))
            {
                const FVector Side = FVector(1.f, 0.f, 0.f).RotateAngleAxis(FMath::FRandRange(0.f, 360.f), FVector::UpVector);
                Fx->Blood(FVector(Me.X, Me.Y, FloorZ + FMath::Lerp(190.f, 60.f, T / MoodFor)) + Side * 34.f, Side * 60.f, 3, 0.5f);
            }
        }
        if (!bSaid && T > 0.9f)
        {
            // what's left of it goes at once
            bSaid = true;
            for (int32 k = 0; k < 8; ++k)
            {
                if (!bOff[k]) TakePiece(k, nullptr, FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), -30.f));
            }
            if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Pool(Me, 95.f, 9.f);
        }
        if (T > MoodFor)
        {
            SetStage(2);
            SetMood(EAHChoirMood::Walking);
        }
        break;

    default:
        SetMood(EAHChoirMood::Gliding);
        break;
    }
}

void AAHChoir::ThinkBellows(float Dt, AMyFPSPawn* You)
{
    const float T = MoodTime();
    const FVector Me = GetActorLocation(), At = You->GetActorLocation();
    auto Brake = [&]() { MoveTowards(Me, Dt, 1.e6f, 0.f); };
    float FillTo = 0.f;
    switch (Mood)
    {
    case EAHChoirMood::Walking:
        MoveSpeed = 80.f;
        FaceTo(At, Dt, 70.f);
        GoTo(KeepInRoom(At), Dt, 230.f);
        if (T > MoodFor) SetMood(EAHChoirMood::Inhaling);
        break;

    case EAHChoirMood::Inhaling:
        Brake();
        FaceTo(At, Dt, 45.f);
        FillTo = FMath::Clamp(T / InhaleSeconds, 0.f, 1.f);
        Fill = FMath::Max(Fill, FillTo);
        // the air in the room goes with it, and so do you, a bit
        if (InRoom(At, 60.f)) You->AddBodyPush((Me - At).GetSafeNormal2D() * 170.f * Fill * Dt);
        if (T > MoodFor) SetMood(EAHChoirMood::Screaming);
        break;

    case EAHChoirMood::Screaming:
        Brake();
        FaceTo(At, Dt, 25.f);
        FillTo = 1.f - T / ScreamSeconds;
        Fill = FMath::Min(Fill, FillTo);
        Scream(Dt, You);
        if (T > MoodFor) SetMood(EAHChoirMood::Winded);
        break;

    case EAHChoirMood::Winded:
        Brake();
        if (T > MoodFor) SetMood(EAHChoirMood::Walking);
        break;

    case EAHChoirMood::Collapsing:
        Brake();
        if (!bSaid && T > 0.75f)
        {
            bSaid = true;
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Break, Me, 1.f, 4000.f);
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, Me, 1.f, 4000.f);
            if (UAHFxComponent* Fx = AHLimbs::Fx(this))
            {
                Fx->Pool(Me, 120.f, 6.f);
                Fx->Blood(FVector(Me.X, Me.Y, FloorZ + 60.f), FVector(0.f, 0.f, 120.f), 24, 1.f);
            }
        }
        if (T > MoodFor)
        {
            SetStage(3);
            HeardAt = At;                   // it knows roughly
            SetMood(EAHChoirMood::Listening);
            MoodFor = 2.2f;
        }
        break;

    default:
        SetMood(EAHChoirMood::Walking);
        break;
    }
    if (Mood != EAHChoirMood::Inhaling && Mood != EAHChoirMood::Screaming)
    {
        Fill = FMath::FInterpTo(Fill, 0.f, Dt, 3.f);
    }
}

void AAHChoir::Scream(float Dt, AMyFPSPawn* You)
{
    const FVector Eye = You->GetPawnViewLocation(), Chest = You->GetActorLocation();
    const FVector From = FVector(GetActorLocation().X, GetActorLocation().Y, FloorZ + 175.f);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(ChoirScream), true, this);
    Params.AddIgnoredActor(You);
    FCollisionObjectQueryParams Solid(ECC_WorldStatic);
    Solid.AddObjectTypesToQuery(ECC_WorldDynamic);
    float Open = 0.f;
    for (const FVector& Bit : { Eye, Chest })
    {
        FHitResult Hit;
        if (!GetWorld()->LineTraceSingleByObjectType(Hit, From, Bit, Solid, Params)) Open += 0.5f;
    }
    const float Far = static_cast<float>(FVector::Dist(From, Eye));
    const float Near = FMath::GetMappedRangeValueClamped(FVector2f(350.f, 1600.f), FVector2f(1.f, 0.3f), Far) * (bBurst[0] || bBurst[1] ? 0.6f : 1.f);
    AHRealism::DullHearing(this, Open > 0.f ? 1.f : 0.35f * Near);
    You->AddViewKick(Open > 0.f ? 3.f + 6.f * Open * Near : 1.2f * Near);
    if (UBodycamLensComponent* Lens = You->GetBodycamLens())
    {
        Lens->ReportInterference(Open > 0.f ? 1.f : 0.4f * Near);
        if (Open > 0.f && FMath::FRand() < Dt * 7.f) Lens->ForceGlitch(FMath::FRandRange(0.6f, 1.f), true);
    }
    if (Open <= 0.f)
    {
        return;
    }
    You->AddBodyPush((Eye - From).GetSafeNormal2D() * 1500.f * Open * Near * Dt);
    if (MoodTime() > NextStrike)
    {
        NextStrike = MoodTime() + 0.25f;
        UGameplayStatics::ApplyDamage(You, ScreamDamage * Open * Near * 0.25f / ScreamSeconds, GetController(), this, UDamageType::StaticClass());
    }
}

void AAHChoir::ThinkListeners(float Dt, AMyFPSPawn* You)
{
    const float T = MoodTime(), Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    const FVector Me = GetActorLocation(), At = You->GetActorLocation();
    Interest = FMath::Max(0.f, Interest - Dt * 0.10f);
    HearingScale = 1.95f * FMath::Lerp(0.45f, 1.f, GetHeadsLeft() / 7.f);
    auto Brake = [&]() { MoveTowards(Me, Dt, 1.e6f, 0.f); };
    auto Strike = [&](float Reach)
    {
        if (Now < NextStrike || IsGripped() || !Touches(You, Reach)) return false;
        NextStrike = Now + 1.6f;
        StruckAt = Now;
        bBlow = true;
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Choir_Inhale"), 2), Me + FVector(0.f, 0.f, 60.f), 1.f, 1.25f, 2600.f);
        // whichever hand's nearest
        float Best = 1.e9f;
        for (int32 i = 0; i < ListenerLegs.Num(); ++i)
        {
            const float D = static_cast<float>(FVector::DistSquared2D(ListenerLegs[i].At, At));
            if (D < Best) { Best = D; Striking = i; }
        }
        if (ListenerLegs.IsValidIndex(Striking))
        {
            FAHChoirLeg& L = ListenerLegs[Striking];
            L.From = L.At;
            L.To = At + FVector(0.f, 0.f, 10.f);
            L.Phase = 0.f;
            L.Seconds = 0.56f;
            L.Lift = 95.f;
        }
        return true;
    };
    // the blow lands a moment after it starts: you can be gone by then
    if (Now - StruckAt > 0.53f && Now - StruckAt < 0.9f && bBlow)
    {
        bBlow = false;
        const FVector Hand = ListenerLegs.IsValidIndex(Striking) ? FVector(ListenerLegs[Striking].To) : At;
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Concrete"), 3), Hand, 0.9f, 0.8f, 2600.f);
        if (You && FVector::Dist2D(Hand, At) < 52. && FMath::Abs(You->GetFeetLocation().Z - Hand.Z) < 90.f + 60.f)
        {
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Enemy_Attack"), 3), At, 1.f, FMath::FRandRange(0.85f, 0.95f), 3000.f);
            Give(FMath::Lerp(You->GetFeetLocation(), You->GetPawnViewLocation(), 0.8f), (At - Me).GetSafeNormal2D(), StrikeDamage, 260.f);
            You->AddViewKick(9.f);
            HeardAt = At;
            HeardTime = Now;
            Interest = 1.f;
        }
    }

    switch (Mood)
    {
    case EAHChoirMood::Listening:
        Brake();
        if (Now - HeardTime < 4.f) FaceTo(HeardAt, Dt, 80.f);
        if (Strike(62.f))                               // you've walked into it
        {
            HeardAt = At;
            SetMood(EAHChoirMood::Feeling);
        }
        else if (T > MoodFor)
        {
            RoamTo = RandomReachablePoint(Me, PatrolRadius);
            SetMood(EAHChoirMood::Creeping);
        }
        break;

    case EAHChoirMood::Creeping:
        MoveSpeed = 125.f;
        MoveTowards(RoamTo, Dt, -600.f, 1.f);
        if (Strike(78.f))
        {
            HeardAt = At;
            SetMood(EAHChoirMood::Feeling);
        }
        else if (T > MoodFor || FVector::Dist2D(Me, RoamTo) < 70.f)
        {
            SetMood(EAHChoirMood::Listening);
        }
        break;

    case EAHChoirMood::Hunting:
    {
        MoveSpeed = HuntSpeed;
        MoveTowards(HeardAt, Dt, -600.f, 1.f);
        StuckFor = GetVelocity().Size2D() < 70.f ? StuckFor + Dt : 0.f;
        const float Left = static_cast<float>(FVector::Dist2D(Me, HeardAt));
        if (StuckFor > 0.3f && !bSaid && Left > 150.f)
        {
            // over it, then
            bSaid = true;
            StuckFor = 0.f;
            LaunchCharacter((HeardAt - Me).GetSafeNormal2D() * 430.f + FVector(0.f, 0.f, 330.f), true, true);
        }
        if (Strike(118.f) || Left < 80.f || StuckFor > 0.7f || T > MoodFor)
        {
            SetMood(EAHChoirMood::Feeling);
        }
        break;
    }

    case EAHChoirMood::Feeling:
    {
        MoveSpeed = 95.f;
        const FVector Round = HeardAt + FVector(FMath::Cos(T * 1.1f), FMath::Sin(T * 1.1f), 0.f) * 70.f;
        MoveTowards(Round, Dt, -600.f, 1.f);
        if (Strike(138.f)) MoodFor = FMath::Max(MoodFor, T + 2.2f);
        if (T > MoodFor)
        {
            SpawnLocation = Me;
            SetMood(EAHChoirMood::Listening);
        }
        break;
    }

    case EAHChoirMood::Reeling:
        Brake();
        if (!IsGripped() && T > MoodFor)
        {
            SetMood(Now - HeardTime < 2.5f ? EAHChoirMood::Hunting : EAHChoirMood::Feeling);
        }
        break;

    default:
        SetMood(EAHChoirMood::Listening);
        break;
    }
}

void AAHChoir::HearNoise(const FVector& Location, float Range, AActor* NoiseMaker)
{
    if (NoiseMaker == this || Mood == EAHChoirMood::Finished)
    {
        return;
    }
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    if (Stage != 3)
    {
        // the first body has faces: it only needs telling
        if (Mood == EAHChoirMood::Singing && NoiseMaker == PlayerPawn && InRoom(Location, 0.f) && LoudnessHere(Location, Range, NoiseMaker) > 0.3f) SeenFor = FMath::Max(SeenFor, 3.f);
        return;
    }
    const float Loudness = LoudnessHere(Location, Range * (Mood == EAHChoirMood::Hunting ? 0.55f : 1.f), NoiseMaker);
    if (Loudness < 0.f || (Loudness < Interest * 0.75f && FVector::Dist2D(Location, HeardAt) > 160.f))
    {
        return;
    }
    const FVector2D Err = FMath::RandPointInCircle(NoiseLocationError * static_cast<float>(FVector::Dist(Location, GetActorLocation())) * (1.f + 0.35f * (7 - GetHeadsLeft())));
    HeardAt = Location + FVector(Err.X, Err.Y, 0.f);
    HeardTime = Now;
    Interest = FMath::Max(Interest, Loudness);
    if (bPassive || Mood == EAHChoirMood::Reeling)
    {
        return;
    }
    if (Mood == EAHChoirMood::Hunting)
    {
        MoodSince = Now;
        return;
    }
    if (Loudness > 0.24f)
    {
        SetMood(EAHChoirMood::Hunting);
    }
    else if (Mood == EAHChoirMood::Listening || Mood == EAHChoirMood::Creeping)
    {
        // was that something?
        SetMood(EAHChoirMood::Listening);
        MoodFor = FMath::FRandRange(1.f, 1.8f);
    }
}

// ------------------------------------------------------------------ coming apart

void AAHChoir::TakePiece(int32 Which, AMyFPSPawn* InHands, const FVector& Going)
{
    if (Which < 0 || Which > 7 || bOff[Which])
    {
        return;
    }
    bOff[Which] = true;
    Torn[Which] = 1.f;
    const FTransform Where = Meshes[0]->GetComponentTransform();
    const FVector At = Where.TransformPosition(AHChoirData::Sheets[Which].Middle);
    if (Pieces.IsValidIndex(Which) && Pieces[Which]) Pieces[Which]->SetScalarParameterValue(TEXT("Gone"), 1.f);
    if (Bodies[0].IsReady())
    {
        AAHChoirSkin* Sheet = GetWorld()->SpawnActor<AAHChoirSkin>(AAHChoirSkin::StaticClass(), FTransform(At));
        if (Sheet && Sheet->Take(Which, Bodies[0], Where, Going))
        {
            LastSheet = Sheet;
            if (InHands) InHands->TakeFromChoir(Sheet, nullptr);
        }
        else if (Sheet)
        {
            Sheet->Destroy();
        }
    }
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        Fx->Blood(At, Going * 0.6f + FVector(0.f, 0.f, 60.f), 12, 0.7f);
        Fx->Feed(FVector(At.X, At.Y, FloorZ + 30.f), 900.f);
    }
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, At, 1.f, 3000.f);
}

void AAHChoir::Burst(int32 Lung, const FVector& Going)
{
    if (Lung < 0 || Lung > 1 || bBurst[Lung] || Stage != 2)
    {
        return;
    }
    bBurst[Lung] = true;
    const int32 Bone = Bodies[1].I(Lung == 0 ? TEXT("lung_l") : TEXT("lung_r"));
    const FVector At = Bone != INDEX_NONE ? Meshes[1]->GetComponentTransform().TransformPosition(Bodies[1].P[Bone]) : GetActorLocation();
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Choir_Burst"), 1), At, 1.f, 1.f, 5000.f);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, At, 1.f, 3500.f);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        Fx->Blood(At, Going * 0.4f + FVector(0.f, 0.f, 90.f), 34, 1.f);
        Fx->Feed(FVector(At.X, At.Y, FloorZ + 30.f), 2600.f);
        for (int32 i = 0; i < 6; ++i) Fx->Puff(At + FMath::VRand() * 15.f, FMath::VRand() * 160.f + FVector(0.f, 0.f, 60.f), 8.f, 50.f, 1.1f, 0.4f, FLinearColor(0.20f, 0.02f, 0.018f));
    }
    Flinch = 1.f;
    Knock += Going.GetSafeNormal() * 12.f;
    const bool bBoth = bBurst[0] && bBurst[1];
    SetMood(bBoth ? EAHChoirMood::Collapsing : EAHChoirMood::Winded);
    if (!bBoth) MoodFor = 2.6f;
}

void AAHChoir::TakeHead(int32 Which, AMyFPSPawn* InHands, const FVector& Going)
{
    if (Which < 0 || Which > 6 || bLost[Which] || Stage != 3)
    {
        return;
    }
    const FVector At = HeadPoint(Which);
    bLost[Which] = true;
    LostAt[Which] = static_cast<float>(GetWorld()->GetTimeSeconds());
    AAHChoirHead* Off = GetWorld()->SpawnActor<AAHChoirHead>(AAHChoirHead::StaticClass(), FTransform(Meshes[2]->GetComponentQuat(), At));
    if (Off && Off->Take(Which))
    {
        if (InHands) InHands->TakeFromChoir(nullptr, Off);
        else Off->Throw(Going, PlayerPawn);
    }
    else if (Off)
    {
        Off->Destroy();
    }
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        Fx->Blood(At, Going * 0.5f + FVector(0.f, 0.f, 120.f), 22, 0.7f);
        Fx->Feed(FVector(At.X, At.Y, FloorZ + 30.f), 1500.f);
    }
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Break, At, 1.f, 3000.f);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, At, 1.f, 3000.f);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Choir_HeadOff"), 3), At, 1.f, FMath::FRandRange(0.92f, 1.1f), 4500.f);
    Flinch = 1.f;
    Knock += Going.GetSafeNormal() * 14.f;
    if (GetHeadsLeft() == 0)
    {
        SetMood(EAHChoirMood::Finished);
    }
    else
    {
        SetMood(EAHChoirMood::Reeling);
    }
}

void AAHChoir::TakeOne()
{
    const FVector Going = GetActorForwardVector() * 220.f;
    if (Stage == 1)
    {
        // from the front, round
        for (const int32 k : { 7, 3, 4, 2, 6, 0, 5, 1 })
        {
            if (!bOff[k])
            {
                TakePiece(k, nullptr, Going);
                SetMood(PiecesOff() >= PiecesToTake ? EAHChoirMood::Unveiling : EAHChoirMood::Recoiling);
                return;
            }
        }
    }
    else if (Stage == 2)
    {
        Burst(bBurst[0] ? 1 : 0, Going);
    }
    else
    {
        for (int32 i = 0; i < 7; ++i)
        {
            if (!bLost[i])
            {
                TakeHead(i, nullptr, Going);
                return;
            }
        }
    }
}

void AAHChoir::Skip(int32 To)
{
    if (Mood == EAHChoirMood::Finished || To <= Stage)
    {
        if (To == 1 && Mood == EAHChoirMood::Singing) SetMood(EAHChoirMood::Gliding);
        return;
    }
    LetGo();
    if (Stage == 1)
    {
        for (bool& b : bOff) b = true;
        SetStage(2);
        SetMood(EAHChoirMood::Walking);
    }
    if (To >= 3)
    {
        bBurst[0] = bBurst[1] = true;
        SetStage(3);
        SetMood(EAHChoirMood::Listening);
    }
    bPlaced = false;
}

float AAHChoir::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    if (Mood == EAHChoirMood::Finished || Mood == EAHChoirMood::Unveiling || Mood == EAHChoirMood::Collapsing)
    {
        return 0.f;
    }
    FVector Dir = PlayerPawn ? (GetActorLocation() - PlayerPawn->GetActorLocation()).GetSafeNormal() : FVector::ForwardVector, Point = FaceAt;
    if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
    {
        const FPointDamageEvent& P = static_cast<const FPointDamageEvent&>(DamageEvent);
        Point = P.HitInfo.ImpactPoint;
        Dir = FVector(P.ShotDirection).GetSafeNormal(UE_SMALL_NUMBER, Dir);
    }
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    LastHitTime = Now;
    Knock += Dir * FMath::Clamp(DamageAmount * 0.10f, 0.5f, 5.f);
    // how far that went past something
    auto Miss = [&](const FVector& What) { return static_cast<float>(FMath::PointDistToLine(What, Dir, Point)); };
    UAHFxComponent* Fx = AHLimbs::Fx(this);
    if (Fx) Fx->Blood(Point - Dir * 2.f, -Dir * 110.f + FVector(0.f, 0.f, 40.f), 6, 0.6f);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, Point, 0.6f, 2000.f);

    if (Stage == 1)
    {
        if (Mood == EAHChoirMood::Singing) SetMood(EAHChoirMood::Gliding);
        // it's skin. An edge opens it, a bullet makes a hole in it
        const bool bShot = DamageCauser && !DamageCauser->IsA<AMyFPSPawn>() && DamageCauser->GetVelocity().Size() > 3000.f;
        const FTransform T = Meshes[0]->GetComponentTransform();
        int32 Best = INDEX_NONE;
        float Near = 85.f;
        for (int32 k = 0; k < 8; ++k)
        {
            const float D = static_cast<float>(FVector::Dist(T.TransformPosition(AHChoirData::Sheets[k].Middle), Point));
            if (!bOff[k] && D < Near) { Near = D; Best = k; }
        }
        if (Best != INDEX_NONE)
        {
            Torn[Best] = FMath::Min(1.f, Torn[Best] + DamageAmount * (bShot ? 0.0016f : 0.0050f));
            if (Torn[Best] >= 1.f)
            {
                TakePiece(Best, nullptr, Dir * 160.f);
                AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Choir_Gasp"), 2), FaceAt, 1.f, 1.f, 4000.f);
                SetMood(PiecesOff() >= PiecesToTake ? EAHChoirMood::Unveiling : EAHChoirMood::Recoiling);
            }
        }
        return 0.f;
    }
    if (Stage == 2)
    {
        Flinch = FMath::Max(Flinch, 0.3f);
        const FTransform T = Meshes[1]->GetComponentTransform();
        int32 Best = INDEX_NONE;
        float Near = 40.f;
        for (int32 k = 0; k < 2; ++k)
        {
            const int32 Bone = Bodies[1].I(k == 0 ? TEXT("lung_l") : TEXT("lung_r"));
            const float D = Bone != INDEX_NONE ? Miss(T.TransformPosition(Bodies[1].P[Bone])) : 0.f;
            if (!bBurst[k] && D < Near) { Near = D; Best = k; }
        }
        if (Best != INDEX_NONE && Fill > 0.35f)
        {
            LungLeft[Best] -= DamageAmount * FMath::GetMappedRangeValueClamped(FVector2f(0.35f, 0.9f), FVector2f(0.4f, 1.f), Fill);
            if (LungLeft[Best] <= 0.f) Burst(Best, Dir * 200.f);
        }
        return 0.f;
    }
    int32 Best = INDEX_NONE;
    float Near = 24.f;
    for (int32 k = 0; k < 7; ++k)
    {
        const float D = Miss(HeadPoint(k));
        if (!bLost[k] && D < Near) { Near = D; Best = k; }
    }
    if (PlayerPawn && FVector::Dist2D(PlayerPawn->GetActorLocation(), GetActorLocation()) < 260.f)
    {
        HeardAt = PlayerPawn->GetActorLocation();
        HeardTime = Now;
        Interest = 1.f;
    }
    if (Best != INDEX_NONE)
    {
        HeadLeft[Best] -= DamageAmount;
        Flinch = FMath::Max(Flinch, 0.5f);
        if (HeadLeft[Best] <= 0.f)
        {
            TakeHead(Best, nullptr, Dir * 260.f + FVector(0.f, 0.f, 120.f));
            return 0.f;
        }
    }
    if (Mood == EAHChoirMood::Listening || Mood == EAHChoirMood::Creeping) SetMood(EAHChoirMood::Hunting);
    return 0.f;
}

// ------------------------------------------------------------------ your hands on it

int32 AAHChoir::PickPiece(const FVector& Eye, const FVector& Dir, float Reach, FVector& Where) const
{
    const FTransform T = Meshes[0]->GetComponentTransform();
    const FVector Me = GetActorLocation();
    int32 Best = INDEX_NONE;
    float Score = 1.e9f;
    for (int32 k = 0; k < 8; ++k)
    {
        if (bOff[k]) continue;
        const FVector At = T.TransformPosition(AHChoirData::Sheets[k].Middle);
        const FVector Out = (At - Me).GetSafeNormal2D();
        const float Far = static_cast<float>(FVector::Dist(Eye, At)), Facing = static_cast<float>(FVector::DotProduct(Out, (Eye - At).GetSafeNormal2D()));
        const float Off = static_cast<float>(FMath::PointDistToLine(At, Dir, Eye));
        if (Far > Reach || Facing < 0.15f || Off > 62.f || FVector::DotProduct(At - Eye, Dir) < 0.f) continue;
        const float S = Off - 25.f * Facing - 20.f * Torn[k];
        if (S < Score) { Score = S; Best = k; Where = AHChoirData::Sheets[k].Middle; }
    }
    return Best;
}

FVector AAHChoir::HeadPoint(int32 Which) const
{
    const FAHChoirBody& B = Bodies[2];
    const AHChoirData::FHead& H = AHChoirData::Listeners[Which];
    const int32 Bone = B.IsReady() ? B.I(FString(TEXT("head_")) + H.Name) : INDEX_NONE;
    if (Bone == INDEX_NONE)
    {
        return GetActorLocation();
    }
    return Meshes[2]->GetComponentTransform().TransformPosition(B.P[Bone] + B.Q[Bone].RotateVector(H.Centre - B.Rest[Bone]));
}

int32 AAHChoir::PickHead(const FVector& Eye, const FVector& Dir, float Reach, FVector& Where) const
{
    int32 Best = INDEX_NONE;
    float Score = 42.f;
    for (int32 k = 0; k < 7; ++k)
    {
        if (bLost[k]) continue;
        const FVector At = HeadPoint(k);
        const float Off = static_cast<float>(FMath::PointDistToLine(At, Dir, Eye));
        if (FVector::Dist(Eye, At) > Reach || FVector::DotProduct(At - Eye, Dir) < 0.f || Off > Score) continue;
        Score = Off;
        Best = k;
        Where = AHChoirData::Listeners[k].Centre;
    }
    return Best;
}

bool AAHChoir::CanGrip(const AMyFPSPawn* You) const
{
    if (!You || IsGripped() || !Bodies[0].IsReady())
    {
        return false;
    }
    const FVector Eye = You->GetPawnViewLocation(), Dir = You->GetEyeRotation().Vector();
    if (FVector::DistSquared2D(Eye, GetActorLocation()) > FMath::Square(400.f))
    {
        return false;
    }
    FVector Where;
    if (Stage == 1)
    {
        return (Mood == EAHChoirMood::Singing || Mood == EAHChoirMood::Gliding || Mood == EAHChoirMood::Recoiling) && PickPiece(Eye, Dir, ChoirReach, Where) != INDEX_NONE;
    }
    return Stage == 3 && Mood != EAHChoirMood::Finished && PickHead(Eye, Dir, ChoirReach + 25.f, Where) != INDEX_NONE;
}

bool AAHChoir::Grip(AMyFPSPawn* You)
{
    if (!CanGrip(You))
    {
        return false;
    }
    const FVector Eye = You->GetPawnViewLocation(), Dir = You->GetEyeRotation().Vector();
    FVector Where = FVector::ZeroVector;
    Gripped = Stage == 1 ? PickPiece(Eye, Dir, ChoirReach, Where) : PickHead(Eye, Dir, ChoirReach + 25.f, Where);
    if (Gripped == INDEX_NONE)
    {
        return false;
    }
    Gripper = You;
    GripLocal = Where;
    PullOff = FVector2D::ZeroVector;
    PullDir = FVector::ZeroVector;
    NextRip = GetTorn01() + 0.12f;
    GripBone = INDEX_NONE;
    if (Stage == 1)
    {
        // whichever bit of it moves most like skin
        float Near = 1.e9f;
        for (const TCHAR* Name : AHChoirData::Sheets[Gripped].Bones)
        {
            const int32 i = Bodies[0].I(Name);
            const FString S(Name);
            const float D = i != INDEX_NONE ? static_cast<float>(FVector::Dist(Bodies[0].Rest[i], Where)) + (S.StartsWith(TEXT("robe")) ? 500.f : S.StartsWith(TEXT("face")) ? -12.f : 0.f) : 1.e9f;
            if (D < Near) { Near = D; GripBone = i; }
        }
        SetMood(EAHChoirMood::Gliding);
    }
    else
    {
        SetMood(EAHChoirMood::Reeling);
        MoodFor = 99.f;
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Choir_Gasp"), 2), HeadPoint(Gripped), 0.9f, 1.1f, 3000.f);
    }
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, Meshes[Stage - 1]->GetComponentTransform().TransformPosition(Where), 1.f, 1200.f);
    return true;
}

void AAHChoir::Pull(const FVector2D& Mouse)
{
    PullOff = (PullOff + Mouse * 2.6f).GetClampedToMaxSize(52.f);
}

void AAHChoir::LetGo()
{
    if (!IsGripped())
    {
        return;
    }
    Gripped = GripBone = INDEX_NONE;
    PullDir = FVector::ZeroVector;
    if (AMyFPSPawn* You = Gripper.Get()) You->LostChoir();
    Gripper.Reset();
    if (Stage == 3 && Mood == EAHChoirMood::Reeling)
    {
        MoodFor = MoodTime() + 0.35f;
    }
}

float AAHChoir::GetTorn01() const
{
    return !IsGripped() ? 0.f : Stage == 1 ? Torn[Gripped] : HeadTorn[Gripped];
}

void AAHChoir::GetHands(FVector& L, FVector& R) const
{
    const AMyFPSPawn* You = Gripper.Get();
    const FVector At = (Stage == 3 && IsGripped() ? HeadPoint(Gripped) : Meshes[0]->GetComponentTransform().TransformPosition(GripLocal) + PullDir);
    const FVector Side = You ? FRotationMatrix(You->GetEyeRotation()).GetUnitAxis(EAxis::Y) : GetActorRightVector();
    const float Wide = Stage == 3 ? 10.5f : 8.f + 5.f * GetTorn01();
    L = At - Side * Wide;
    R = At + Side * Wide;
}

void AAHChoir::TickGrip(float Dt)
{
    if (!IsGripped())
    {
        Clutch = FMath::Max(0.f, Clutch - Dt * 0.55f);
        return;
    }
    AMyFPSPawn* You = Gripper.Get();
    const FTransform T = Meshes[Stage == 1 ? 0 : 2]->GetComponentTransform();
    const FVector At = Stage == 1 ? T.TransformPosition(GripLocal) : HeadPoint(Gripped);
    if (!You || You->IsDead() || FVector::Dist(You->GetPawnViewLocation(), At) > ChoirReach + 60.f || You->GetStamina() < 1.f)
    {
        LetGo();
        return;
    }
    const FRotationMatrix Eye(You->GetEyeRotation());
    // the arms don't stay out there by themselves: you have to keep hauling
    PullOff *= FMath::Exp(-1.5f * Dt);
    const float Str = FMath::Clamp(static_cast<float>(PullOff.Size()) / 48.f, 0.f, 1.f);
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    const FVector Want = Eye.GetUnitAxis(EAxis::Y) * PullOff.X * 0.42f + Eye.GetUnitAxis(EAxis::Z) * PullOff.Y * 0.34f - Eye.GetUnitAxis(EAxis::X) * 17.f * Str
        + FMath::VRand() * 0.8f * Str + Eye.GetUnitAxis(EAxis::Z) * 0.7f * FMath::Sin(Now * 41.f) * Str;
    if (Stage == 1)
    {
        PullDir = FMath::VInterpTo(PullDir, Want, Dt, 14.f);
    }
    else
    {
        // it comes to you: there's a lot of neck in there
        const FVector Ideal = You->GetPawnViewLocation() + Eye.GetUnitAxis(EAxis::X) * 58.f - Eye.GetUnitAxis(EAxis::Z) * 13.f + Want;
        PullDir = (PullDir + (Ideal - At) * FMath::Min(1.f, Dt * 7.f)).GetClampedToMaxSize(52.f);
    }

    // you've stepped in to it, and your feet are planted
    const FVector To = (At - You->GetPawnViewLocation());
    const float Far = static_cast<float>(To.Size2D());
    if (Far > 74.f) You->AddBodyPush(To.GetSafeNormal2D() * FMath::Min(900.f, (Far - 74.f) * 30.f) * Dt);
    You->Hobble(0.12f);

    float& Off = Stage == 1 ? Torn[Gripped] : HeadTorn[Gripped];
    const bool bTwo = You->HasBothHands();
    const float Power = (bTwo ? 1.f : 0.6f) * FMath::Lerp(0.55f, 1.f, You->GetStamina() / FMath::Max(1.f, You->GetMaxStamina()));
    if (Str > 0.22f)
    {
        Off = FMath::Min(1.f, Off + Dt * Power * FMath::Pow(Str, 1.3f) / (Stage == 1 ? PieceSeconds : HeadSeconds));
        You->SpendStamina(11.f * Str * Dt);
        You->AddViewKick(0.4f + 1.5f * Str * Off);
    }
    if (Off > NextRip)
    {
        NextRip = Off + 0.14f;
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, At, 0.45f + 0.5f * Off, 1800.f);
        if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(At + PullDir, PullDir * 4.f + FVector(0.f, 0.f, 30.f), 3 + FMath::RoundToInt(5.f * Off), 0.6f);
    }

    // and all this time...
    Clutch = FMath::Min(1.f, Clutch + Dt / (Stage == 1 ? FMath::Max(1.4f, ClutchSeconds - 0.18f * PiecesOff()) : 1.9f));
    if (Off >= 1.f)
    {
        const int32 Which = Gripped;
        const FVector Going = PullDir.GetSafeNormal() * 190.f;
        Gripped = GripBone = INDEX_NONE;
        if (Stage == 1)
        {
            TakePiece(Which, You, Going);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Choir_Gasp"), 2), FaceAt, 1.f, 1.f, 4000.f);
            ReportNoise(this, At, 1400.f, this);
            SetMood(PiecesOff() >= PiecesToTake ? EAHChoirMood::Unveiling : EAHChoirMood::Recoiling);
        }
        else
        {
            HeardAt = You->GetActorLocation();
            HeardTime = Now;
            TakeHead(Which, You, Going);
        }
        PullDir = FVector::ZeroVector;
        Clutch *= 0.4f;
        You->AddViewKick(8.f);
        You->AddBodyPush(-To.GetSafeNormal2D() * 150.f);            // it comes away all at once
        Gripper.Reset();
        return;
    }
    if (Clutch >= 1.f)
    {
        LetGo();
        if (Stage == 1)
        {
            SetMood(EAHChoirMood::Holding);
        }
        else
        {
            Clutch = 0.3f;
            NextStrike = Now + 1.f;
            HeardAt = You->GetActorLocation();
            HeardTime = Now;
            UGameplayStatics::ApplyDamage(You, StrikeDamage, GetController(), this, UDamageType::StaticClass());
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, You->GetActorLocation(), 1.f, 2200.f);
            You->AddBodyPush(-To.GetSafeNormal2D() * 520.f);
            You->AddViewKick(12.f);
        }
    }
}

// ------------------------------------------------------------------ the song

void AAHChoir::Sing(float Dt)
{
    float Want = 0.f;
    switch (Mood)
    {
    case EAHChoirMood::Singing:   Want = 0.55f; break;
    case EAHChoirMood::Gliding:   Want = IsGripped() ? 0.45f : 0.85f; break;
    case EAHChoirMood::Holding:   Want = 1.f; break;
    case EAHChoirMood::Recoiling: Want = MoodTime() < 0.9f ? 0.f : 0.6f; break;
    case EAHChoirMood::Walking:   Want = 0.45f; break;
    case EAHChoirMood::Creeping:  Want = 0.6f; break;
    case EAHChoirMood::Feeling:   Want = 0.45f; break;
    case EAHChoirMood::Hunting:   Want = 0.8f; break;
    default: break;                         // not a sound
    }
    const int32 Singers = Stage == 1 ? 6 : Stage == 2 ? 5 : 7;
    for (int32 i = 0; i < Voices.Num(); ++i)
    {
        const bool bHas = i < Singers && !(Stage == 3 && bLost[i]);
        Loud[i] = FMath::FInterpTo(Loud[i], bHas ? Want : 0.f, Dt, bHas && Want > Loud[i] ? 1.2f : 9.f);
        Voices[i]->SetVolumeMultiplier(FMath::Max(Loud[i], 0.001f));
        Voices[i]->SetWorldLocation(Stage == 3 && !bLost[i] ? HeadPoint(i) : FaceAt);
    }
}

void AAHChoir::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (DeltaTime <= 0.f)
    {
        return;
    }
    const float Dt = FMath::Min(DeltaTime, 0.05f);
    TickGrip(Dt);
    Sing(Dt);
    if (Bodies[0].IsReady())
    {
        Animate(Dt);
    }
    else
    {
        FaceAt = GetActorLocation() + FVector(0.f, 0.f, 70.f);
    }
}
