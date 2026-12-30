// AHSmile.cpp

#include "AHSmile.h"
#include "AHFxComponent.h"
#include "AHLimbs.h"
#include "AHMetaHumanBodyComponent.h"
#include "AHMirror.h"
#include "Components/CapsuleComponent.h"
#include "Components/LightComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/Light.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"
#include "ReferenceSkeleton.h"

namespace
{
    constexpr float SmileHalf = 86.f;

    float SmileEase(float A, float B, float X)
    {
        const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f);
        return T * T * (3.f - 2.f * T);
    }
    /** What her hair mustn't go into: her skull, her chest, her shoulders. Where they are as she was modelled (cm) */
    struct FSmileBall { bool bHead; FVector At; float R; };
    const FSmileBall SmileBalls[] = {
        { true, FVector(0.f, 2.6f, 161.5f), 8.6f }, { false, FVector(6.5f, 6.5f, 126.f), 11.2f }, { false, FVector(-6.5f, 6.5f, 126.f), 11.2f }, { false, FVector(0.f, 1.f, 138.f), 9.f },
        { false, FVector(14.5f, -.5f, 137.5f), 7.2f }, { false, FVector(-14.5f, -.5f, 137.5f), 7.2f }, { false, FVector(0.f, 1.5f, 118.f), 12.f }, { false, FVector(0.f, -3.f, 130.f), 8.f } };

    /** The turn that takes one direction (and what's beside it) to another. */
    FQuat SmileTurn(const FVector& From, const FVector& FromSide, const FVector& To, const FVector& ToSide)
    {
        return FRotationMatrix::MakeFromXZ(To, ToSide).ToQuat() * FRotationMatrix::MakeFromXZ(From, FromSide).ToQuat().Inverse();
    }

    // ah.Smile glass | come | yes | no | same | leave
    FAutoConsoleCommandWithWorldAndArgs CmdSmile(TEXT("ah.Smile"), TEXT("The smiling woman: glass, come, yes, no, same, leave, forget. Makes one in front of you if there isn't one"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            APawn* Player = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
            if (!Player)
            {
                return;
            }
            AAHSmile* Her = nullptr;
            for (TActorIterator<AAHSmile> It(World); It && !Her; ++It)
            {
                Her = *It;
            }
            if (!Her)
            {
                const FVector At = Player->GetActorLocation() + Player->GetActorForwardVector().GetSafeNormal2D() * 260.f;
                Her = World->SpawnActorDeferred<AAHSmile>(AAHSmile::StaticClass(), FTransform(FRotator::ZeroRotator, At), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
                Her->bWaitsInGlass = false;
                Her->RoomHalf = FVector(900.f, 900.f, 300.f);
                UGameplayStatics::FinishSpawningActor(Her, FTransform(FRotator::ZeroRotator, At));
            }
            const FString What = Args.Num() > 0 ? Args[0].ToLower() : TEXT("come");
            if (What == TEXT("glass")) Her->Come(true);
            else if (What == TEXT("yes")) Her->Answer(EAHSmileAnswer::Yes);
            else if (What == TEXT("no")) Her->Answer(EAHSmileAnswer::No);
            else if (What == TEXT("same")) Her->Answer(EAHSmileAnswer::Same);
            else if (What == TEXT("leave")) Her->Leave(true);
            else if (What == TEXT("forget")) AAHSmile::Remembers() = FAHSmileMemory();
            else Her->Come(false);
        }));
}

FAHSmileMemory& AAHSmile::Remembers()
{
    static FAHSmileMemory Memory;
    return Memory;
}

AAHSmile::AAHSmile()
{
    if (HumanBody)
    {
        HumanBody->ProfileName = TEXT("None");      // she has her own
    }
    GetCapsuleComponent()->InitCapsuleSize(26.f, SmileHalf);
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->bOrientRotationToMovement = false;
        Move->MaxAcceleration = 900.f;
        Move->BrakingDecelerationWalking = 900.f;
        Move->GroundFriction = 6.f;
        Move->MaxStepHeight = 46.f;                     // she steps over what's come down
        Move->SetWalkableFloorAngle(78.f);
    }
    Body = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("SmileBody"));
    Body->SetupAttachment(GetCapsuleComponent());
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetUsingAbsoluteLocation(true);
    Body->SetUsingAbsoluteRotation(true);
    Body->SetBoundsScale(1.6f);

    MaxHealth = 100000.f;
    MoveSpeed = WalkingSpeed;
    DetectionRadius = DarkSightRange = CloseSenseRadius = 0.f;      // she doesn't have to look for you
    HearingScale = 0.f;
    EyeHeight = 70.f;
    AttackRange = 105.f;
    bPlayFootsteps = false;
    bHasVoice = false;
    bGrabbable = false;
    WakeRadius = 0.f;
    ScreamTime = 0.f;
}

void AAHSmile::BeginPlay()
{
    Super::BeginPlay();
    GetCapsuleComponent()->SetHiddenInGame(true);
    Home = GetActorLocation();
    Facing = Gaze = GetActorForwardVector();
    if (!BuildBody())
    {
        UE_LOG(LogTemp, Warning, TEXT("%s: no SKM_AH_Smile, so she's a capsule (Tools/smile_ue59.py)"), *GetName());
        GetCapsuleComponent()->SetHiddenInGame(false);
    }
    for (TActorIterator<AAHMirror> It(GetWorld()); It; ++It)
    {
        if (InRoom(It->GetActorLocation(), 60.f))
        {
            Mirrors.Add(*It);
        }
    }
    SetMood(EAHSmileMood::Away);
}

// ------------------------------------------------------------------ where, and who can see her

float AAHSmile::MoodTime() const
{
    return static_cast<float>(GetWorld()->GetTimeSeconds()) - MoodSince;
}

bool AAHSmile::InRoom(const FVector& Where, float Spare) const
{
    const FVector D = (Where - Home).GetAbs();
    return D.X < RoomHalf.X + Spare && D.Y < RoomHalf.Y + Spare && D.Z < RoomHalf.Z + Spare;
}

FVector AAHSmile::KeepInRoom(const FVector& Where) const
{
    auto Inside = [this](const FVector& P)
    {
        return FVector(FMath::Clamp(P.X, Home.X - RoomHalf.X + 38.f, Home.X + RoomHalf.X - 38.f), FMath::Clamp(P.Y, Home.Y - RoomHalf.Y + 38.f, Home.Y + RoomHalf.Y - 38.f), P.Z);
    };
    const FVector First = Inside(Where);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(SmileRoom), true, this);
    // as near to there as there's room for her: baths, basins, what's come down from the ceiling
    for (int32 Ring = 0; Ring <= 5; ++Ring)
    {
        for (int32 k = 0; k < (Ring == 0 ? 1 : 10); ++k)
        {
            const FVector Try = Inside(First + FVector(24.f * Ring, 0.f, 0.f).RotateAngleAxis(36.f * k, FVector::UpVector));
            const float Z = FloorUnder(FVector(Try.X, Try.Y, Home.Z));
            if (FMath::Abs(Z - (Home.Z - SmileHalf)) < 24.f && !GetWorld()->OverlapAnyTestByObjectType(FVector(Try.X, Try.Y, Z + 106.f), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(23.f, 78.f), Params))
            {
                return Try;
            }
        }
    }
    return First;
}

void AAHSmile::Show(int32 How)
{
    Body->SetVisibility(How > 0);
    Body->SetVisibleInSceneCaptureOnly(How == 1);
    Body->SetCastShadow(How == 2);
    SetActorEnableCollision(How == 2);
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->SetMovementMode(How == 2 ? MOVE_Walking : MOVE_None);
    }
}

void AAHSmile::PlaceAt(const FVector& Where, float Yaw)
{
    SetActorLocationAndRotation(FVector(Where.X, Where.Y, FloorUnder(FVector(Where.X, Where.Y, Home.Z)) + SmileHalf + 2.f), FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
    bPlaced = false;
}

float AAHSmile::YouFace(const AMyFPSPawn* You) const
{
    return static_cast<float>(FVector::DotProduct(You->GetEyeRotation().Vector(), (FaceAt - You->GetPawnViewLocation()).GetSafeNormal()));
}

bool AAHSmile::SeenInGlass(const AMyFPSPawn* You, const FVector& Where, const AAHMirror** Which) const
{
    const FVector Eye = You->GetPawnViewLocation(), Face(Where.X, Where.Y, FloorUnder(FVector(Where.X, Where.Y, Home.Z)) + 158.f);
    const FVector View = You->GetEyeRotation().Vector();
    for (const AAHMirror* M : Mirrors)
    {
        const FTransform Here(M->GetActorQuat(), M->GetActorLocation());
        const FVector E = Here.InverseTransformPositionNoScale(Eye), F = Here.InverseTransformPositionNoScale(Face);
        if (E.X < 5.0 || F.X < 5.0 || E.X > M->WorksWithin)
        {
            continue;
        }
        const double S = E.X / (E.X + F.X);         // where the line from your eye to the face behind the glass goes through it
        const FVector At(0.0, E.Y + (F.Y - E.Y) * S, E.Z + (F.Z - E.Z) * S);
        if (FMath::Abs(At.Y) < M->GlassSize.X * 0.5 - 4.0 && FMath::Abs(At.Z) < M->GlassSize.Y * 0.5 - 4.0
            && FVector::DotProduct(View, (Here.TransformPositionNoScale(At) - Eye).GetSafeNormal()) > 0.72)
        {
            if (Which) *Which = M;
            return true;
        }
    }
    return false;
}

void AAHSmile::Dark(float Seconds)
{
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    if (DarkUntil < 0.f)
    {
        Lit.Reset();
        for (TActorIterator<ALight> It(GetWorld()); It; ++It)
        {
            ULightComponent* L = It->GetLightComponent();
            if (L && InRoom(It->GetActorLocation(), 80.f))
            {
                Lit.Add({ L, L->IsVisible() });
                L->SetVisibility(false);
            }
        }
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Light_Pop"), 1), Home + FVector(0.f, 0.f, 120.f), 0.8f, 0.9f, 1800.f);
    }
    DarkUntil = Now + Seconds;
}

// ------------------------------------------------------------------ mind

void AAHSmile::Say(const TCHAR* Sound, const FString& Line, float Seconds, float Volume)
{
    AHRealism::PlayAt(this, AHRealism::RandomVariant(Sound, 2), FaceAt, Volume, FMath::FRandRange(0.97f, 1.02f), 1600.f);
    if (AMyFPSPawn* You = Cast<AMyFPSPawn>(PlayerPawn))
    {
        You->Hear(Line, Seconds);
    }
}

void AAHSmile::Snip(float Volume)
{
    SnipAt = Clock;
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Smile_Snip"), 4), HandAt[1].IsZero() ? FaceAt : GetActorLocation() + FVector(0.f, 0.f, 45.f), Volume, FMath::FRandRange(0.94f, 1.06f), 1500.f);
}

void AAHSmile::SetMood(EAHSmileMood New)
{
    Mood = New;
    MoodSince = static_cast<float>(GetWorld()->GetTimeSeconds());
    bSaid = bHinted = bStruck = false;
    FacedFor = LostFor = 0.f;
    switch (New)
    {
    case EAHSmileMood::Away:
        SwitchState(EAIState::Patrol);
        Show(0);
        bMasked = true;
        MaskOff = Jaw = 0.f;
        Nearer = Asked = Hurts = 0;
        InRoomFor = SeenFor = UnseenFor = 0.f;
        break;
    case EAHSmileMood::InGlass:
        SwitchState(EAIState::Patrol);
        Show(1);
        break;
    case EAHSmileMood::Standing:
        SwitchState(EAIState::Search);
        Show(2);
        break;
    case EAHSmileMood::Asking:
        ++Asked;
        SwitchState(EAIState::Search);
        break;
    case EAHSmileMood::Unmasking:
        UnmaskFrom = MoodSince;
        SwitchState(EAIState::Search);
        break;
    case EAHSmileMood::AskingAgain:
    case EAHSmileMood::Watching:
        SwitchState(EAIState::Search);
        break;
    case EAHSmileMood::Cutting:
        SwitchState(EAIState::Chase);
        NextStab = 0.6f;
        break;
    case EAHSmileMood::Marking:
        SwitchState(EAIState::Attack);
        break;
    case EAHSmileMood::Pleased:
        SwitchState(EAIState::Patrol);
        break;
    }
    if (AMyFPSPawn* You = Cast<AMyFPSPawn>(PlayerPawn))
    {
        You->ListenToHead(New == EAHSmileMood::Asking || New == EAHSmileMood::AskingAgain);
    }
}

void AAHSmile::Come(bool bThroughTheGlass)
{
    const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    if (!Player)
    {
        return;
    }
    AwayUntil = 0.f;
    if (bThroughTheGlass)
    {
        SetMood(EAHSmileMood::Away);
        SetMood(EAHSmileMood::InGlass);
        return;
    }
    SetMood(EAHSmileMood::Away);
    const FVector To = Player->GetActorForwardVector().GetSafeNormal2D();
    PlaceAt(KeepInRoom(Player->GetActorLocation() + To * 250.f), (-To).Rotation().Yaw);
    SetMood(EAHSmileMood::Standing);
}

void AAHSmile::Leave(bool bPleased)
{
    ++Remembers().Met;
    Dark(bPleased ? 1.3f : 0.7f);
    SetMood(EAHSmileMood::Away);
    AwayUntil = TNumericLimits<float>::Max();       // not here again. Somewhere else
}

void AAHSmile::Answer(EAHSmileAnswer What)
{
    AMyFPSPawn* You = Cast<AMyFPSPawn>(PlayerPawn);
    if (!You)
    {
        return;
    }
    if (What == EAHSmileAnswer::Same)
    {
        Remembers().Said = What;
        SetMood(EAHSmileMood::Pleased);
        return;
    }
    if (Mood != EAHSmileMood::Asking && Mood != EAHSmileMood::AskingAgain)
    {
        return;
    }
    Remembers().Said = What;
    if (What == EAHSmileAnswer::No)
    {
        Say(TEXT("SW_Smile_No"), TEXT("No?"), 1.6f);
        SetMood(EAHSmileMood::Cutting);
    }
    else if (Mood == EAHSmileMood::Asking)
    {
        SetMood(EAHSmileMood::Unmasking);
    }
    else
    {
        Say(TEXT("SW_Smile_Then"), TEXT("Then you should have one too."), 3.2f);
        SetMood(EAHSmileMood::Marking);
    }
}

void AAHSmile::ThinkInGlass(float DeltaTime, AMyFPSPawn* You)
{
    // behind you, on the side of you that the mirror's looking at, a bit nearer each time
    static const float Back[] = { 235.f, 165.f, 105.f, 62.f };
    const AAHMirror* Near = nullptr;
    float Best = 1.e9f;
    const FVector Me = You->GetActorLocation();
    for (const AAHMirror* M : Mirrors)
    {
        const FVector To = M->GetActorLocation() - You->GetPawnViewLocation();
        const float D = static_cast<float>(To.Size()) * (1.6f - static_cast<float>(FVector::DotProduct(You->GetEyeRotation().Vector(), To.GetSafeNormal())));
        if (FVector::DotProduct(-To, M->GetActorForwardVector()) > 0.0 && D < Best)
        {
            Best = D;
            Near = M;
        }
    }
    const int32 Step = FMath::Min(Nearer, 3);
    FVector Behind = Me;
    if (Near)
    {
        const FVector Out = Near->GetActorForwardVector().GetSafeNormal2D(), Along = Near->GetActorRightVector().GetSafeNormal2D();
        const float Side = static_cast<float>(FVector::DotProduct(Me - Near->GetActorLocation(), Along)) > 0.f ? 1.f : -1.f;
        Behind = Me + Out * Back[Step] + Along * Side * FMath::Lerp(34.f, 22.f, Step / 3.f);        // over your shoulder, not behind your head
    }
    Behind = KeepInRoom(Behind);
    const bool bSeen = Near && SeenInGlass(You, GetActorLocation());
    if (bSeen)
    {
        SeenFor += DeltaTime;
        UnseenFor = 0.f;
        // stare her out and the lights go
        if (SeenFor > 5.5f)
        {
            Dark(0.35f);
            SeenFor = 0.41f;
            UnseenFor = 1.f;
        }
    }
    else
    {
        UnseenFor += DeltaTime;
        if (SeenFor > 0.4f && UnseenFor > 0.25f)
        {
            ++Nearer;
            SeenFor = 0.f;
        }
        // she only ever moves when you aren't watching
        if (!SeenInGlass(You, Behind) || UnseenFor > 0.3f)
        {
            PlaceAt(Behind, (Me - Behind).GetSafeNormal2D().Rotation().Yaw);
        }
    }
    if ((Nearer >= 4 && UnseenFor > 0.7f) || InRoomFor > Patience)
    {
        // not in the glass any more
        Dark(0.55f);
        const FVector Door = KeepInRoom(Home + DoorPoint);
        FVector At = Door;
        if (FVector::Dist2D(Me, Door) < 170.f)
        {
            At = KeepInRoom(Me - You->GetActorForwardVector().GetSafeNormal2D() * 230.f);
        }
        PlaceAt(At, (Me - At).GetSafeNormal2D().Rotation().Yaw);
        SetMood(EAHSmileMood::Standing);
    }
}

void AAHSmile::GoTo(const FVector& Target, float DeltaTime, float StopDist)
{
    const FVector Me = GetActorLocation(), To = (Target - Me).GetSafeNormal2D();
    const float Far = static_cast<float>(FVector::Dist2D(Me, Target));
    UCharacterMovementComponent* Move = GetCharacterMovement();
    if (Far <= StopDist)
    {
        MoveTowards(Me, DeltaTime, 1.e6f, 0.f);
        return;
    }
    if (Far < 700.f && HasLineOfSightToPlayer())
    {
        FCollisionQueryParams Params(SCENE_QUERY_STAT(SmileGo), true, this);
        const float Look = FMath::Min(55.f, Far - StopDist + 5.f);
        const FVector Middle(Me.X, Me.Y, Me.Z - SmileHalf + 48.f + 62.f);          // nothing under 48 cm stops her
        for (const float Aside : { 0.f, 25.f, -25.f, 50.f, -50.f, 75.f, -75.f, 100.f, -100.f })
        {
            const FVector Dir = To.RotateAngleAxis(Aside * (bGoLeft ? -1.f : 1.f), FVector::UpVector);
            FHitResult Hit;
            if (!GetWorld()->SweepSingleByObjectType(Hit, Middle, Middle + Dir * Look, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(23.f, 62.f), Params))
            {
                if (FMath::Abs(Aside) > 1.f) bGoLeft = Aside * (bGoLeft ? -1.f : 1.f) < 0.f;       // and she keeps to that side of it
                Move->MaxWalkSpeed = MoveSpeed * AEnemy::WorldPace;
                AddMovementInput(Dir, FMath::Clamp((Far - StopDist) / 50.f, 0.35f, 1.f));
                return;
            }
        }
    }
    MoveTowards(Target, DeltaTime, StopDist, 1.f);
}

void AAHSmile::Stab(AMyFPSPawn* You, const FVector& At)
{
    const EAHMet Met = Give(At, GetActorForwardVector(), ShearsDamage, 90.f);
    if (Met == EAHMet::Parried || Met == EAHMet::Caught)
    {
        // she looks at them, and then at you
        StabAt = -10.f;
        NextStab = MoodTime() + 2.4f;
        return;
    }
    if (Met == EAHMet::Blocked) return;
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, At, 0.8f, 2000.f);
    You->AddViewKick(ShearsDamage * 0.3f);
}

void AAHSmile::Think(float DeltaTime)
{
    AMyFPSPawn* You = Cast<AMyFPSPawn>(PlayerPawn);
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    if (DarkUntil >= 0.f && Now > DarkUntil)
    {
        DarkUntil = -1.f;
        for (const FLit& L : Lit)
        {
            if (ULightComponent* Light = L.Light.Get()) Light->SetVisibility(L.bWas);
        }
        Lit.Reset();
    }
    if (!You)
    {
        return;
    }
    if (You->IsDead())
    {
        if (Mood != EAHSmileMood::Away && MoodTime() > 6.f) SetMood(EAHSmileMood::Away);
        return;
    }
    const float T = MoodTime();
    const FVector Me = GetActorLocation(), Them = You->GetActorLocation();
    const float Far = static_cast<float>(FVector::Dist2D(Me, Them));
    auto Brake = [&]() { MoveTowards(Me, DeltaTime, 1.e6f, 0.f); };
    auto FaceYou = [&](float Rate)
    {
        const FVector To = (Them - Me).GetSafeNormal2D();
        if (!To.IsNearlyZero())
        {
            SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), FRotator(0.f, To.Rotation().Yaw, 0.f), DeltaTime, Rate));
        }
    };
    const float Faced = YouFace(You);
    // her answer to yours: from the moment there's a question until she has you
    const bool bCouldShow = (Mood == EAHSmileMood::Asking && Remembers().Met > 0) || Mood == EAHSmileMood::AskingAgain || Mood == EAHSmileMood::Cutting || Mood == EAHSmileMood::Watching;
    if (Mood == EAHSmileMood::Unmasking)
    {
        You->OfferMouth(this);          // X is about your mouth by now, not your arm
    }
    if (bCouldShow)
    {
        You->OfferMouth(this);
        if (You->GetMouthTear01() > 0.08f && Faced > 0.90f && Mood != EAHSmileMood::Watching)
        {
            WatchedFrom = Far;
            SetMood(EAHSmileMood::Watching);
            return;
        }
    }

    switch (Mood)
    {
    case EAHSmileMood::Away:
        if (bWaitsInGlass && Now > AwayUntil && InRoom(Them) && !You->IsInScene())
        {
            InRoomFor = 0.f;
            SetMood(EAHSmileMood::InGlass);
        }
        break;

    case EAHSmileMood::InGlass:
        if (!InRoom(Them, 40.f))
        {
            LostFor += DeltaTime;
            if (LostFor > 1.5f) SetMood(EAHSmileMood::Away);
            break;
        }
        LostFor = 0.f;
        InRoomFor += DeltaTime;
        ThinkInGlass(DeltaTime, You);
        break;

    case EAHSmileMood::Standing:
        Brake();
        FaceYou(140.f);
        FacedFor = Faced > 0.86f && HasLineOfSightToPlayer() ? FacedFor + DeltaTime : 0.f;
        if (!bSaid && T > 0.9f)
        {
            bSaid = true;                   // heels, behind you
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Smile_Heel"), 4), Me - FVector(0.f, 0.f, SmileHalf), 0.9f, 1.f, 1800.f);
        }
        if ((FacedFor > 0.7f && T > 1.2f) || T > 9.f)
        {
            SetMood(EAHSmileMood::Asking);
        }
        break;

    case EAHSmileMood::Asking:
    case EAHSmileMood::AskingAgain:
    {
        const bool bAgain = Mood == EAHSmileMood::AskingAgain;
        // a step nearer now and then, never quite at arm's length
        const float Keep = bAgain ? 95.f : 135.f;
        MoveSpeed = WalkingSpeed * 0.7f;
        if (Far > Keep && T > 1.2f) GoTo(Them, DeltaTime, Keep); else Brake();
        FaceYou(200.f);
        if (!bSaid && T > 0.45f)
        {
            bSaid = true;
            if (bAgain) Say(TEXT("SW_Smile_Even"), TEXT("Even like this?"), 3.f);
            else if (Asked > 1) Say(TEXT("SW_Smile_Ask"), TEXT("I asked you something. Am I beautiful?"), 4.f);
            else if (Remembers().Met > 0 && Remembers().Said == EAHSmileAnswer::Yes) Say(TEXT("SW_Smile_Ask"), TEXT("You said I was beautiful. Am I still?"), 4.f);
            else if (Remembers().Met > 0 && Remembers().Said == EAHSmileAnswer::No) Say(TEXT("SW_Smile_Ask"), TEXT("I'll ask you again. Am I beautiful?"), 4.f);
            else Say(TEXT("SW_Smile_Ask"), TEXT("Am I beautiful?"), 3.4f);
        }
        if (!bHinted && T > 2.6f)
        {
            bHinted = true;
            You->Suggest(bAgain ? TEXT("Nod, shake your head, or hold X and show her yours") : TEXT("Nod, or shake your head"), AnswerSeconds - 2.4f);
        }
        const int32 Said = bSaid && T > 0.9f ? You->TakeHeadAnswer() : 0;
        if (Said != 0)
        {
            Answer(Said > 0 ? EAHSmileAnswer::Yes : EAHSmileAnswer::No);
        }
        else if (T > AnswerSeconds || (Far > 420.f && T > 1.5f))
        {
            if (!bAgain && Asked < 2 && Far < 420.f) SetMood(EAHSmileMood::Asking);
            else
            {
                Say(TEXT("SW_Smile_No"), Far > 420.f ? TEXT("Don't walk away from me.") : TEXT("Say it."), 2.2f);
                SetMood(EAHSmileMood::Cutting);
            }
        }
        break;
    }

    case EAHSmileMood::Unmasking:
        FaceYou(200.f);
        if (Far > 150.f && T < 0.5f && Now - UnmaskFrom < 3.5f)
        {
            // near enough for you to see it properly, first
            MoveSpeed = WalkingSpeed;
            GoTo(Them, DeltaTime, 140.f);
            MoodSince = Now;
            break;
        }
        Brake();
        if (T > 0.75f && !bSaid)
        {
            bSaid = true;
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Cloth_Grab"), 2), FaceAt, 0.6f, 1.25f, 900.f);
        }
        if (T > 1.5f && !bStruck)
        {
            bStruck = true;
            bMasked = false;
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Flesh_Squeeze"), 3), FaceAt, 0.7f, 1.2f, 900.f);
        }
        if (T > 2.6f) SetMood(EAHSmileMood::AskingAgain);
        break;

    case EAHSmileMood::Cutting:
    {
        if (bMasked && T > 0.35f)
        {
            bMasked = false;                // she does it with one hand, on her way
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Cloth_Grab"), 2), FaceAt, 0.7f, 1.3f, 900.f);
        }
        if (!bHinted && T > 1.4f)
        {
            bHinted = true;
            You->Suggest(TEXT("Hold X and show her yours"), 6.f);
        }
        MoveSpeed = FMath::Min(CuttingSpeed + AngerSpeed * Hurts, 470.f);
        FaceYou(300.f);
        const bool bStabbing = Now - StabAt < 1.05f;
        if (T < 0.5f || bStabbing) Brake(); else GoTo(Them, DeltaTime, 62.f);
        NextSnip -= DeltaTime;
        if (NextSnip < 0.f && !bStabbing)
        {
            Snip(0.8f);
            NextSnip = FMath::FRandRange(0.45f, 0.8f);
        }
        if (Far < AttackRange && T > NextStab && HasLineOfSightToPlayer())
        {
            // open: a long clean sound. Then they come at you
            StabAt = Now;
            LastAttackTime = Now;
            NextStab = T + 1.85f;
            bStruck = false;
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Smile_Snip"), 0), FaceAt - FVector(0.f, 0.f, 20.f), 1.f, 0.62f, 2200.f);
        }
        if (FVector On; bStabbing && !bStruck && Now - StabAt > 0.55f)
        {
            const FVector Fwd = GetActorForwardVector(), Shoulder = Me + FVector(0.f, 0.f, 42.f);
            if (Reaches(Shoulder + Fwd * 20.f, Shoulder + Fwd * 66.f + FVector(0.f, 0.f, 6.f), 12.f, On))
            {
                bStruck = true;
                Snip(1.f);
                Stab(You, On);
            }
            else if (Now - StabAt > 0.74f)
            {
                bStruck = true;             // on nothing
                Snip(1.f);
            }
        }
        // get right away from her and she lets you. This time
        LostFor = Far > 1100.f && !HasLineOfSightToPlayer() ? LostFor + DeltaTime : 0.f;
        if (LostFor > 6.f) Leave(false);
        break;
    }

    case EAHSmileMood::Marking:
        FaceYou(400.f);
        if (!bStruck)
        {
            MoveSpeed = WalkingSpeed * 1.8f;
            if (Far > 58.f) GoTo(Them, DeltaTime, 52.f); else Brake();
            if (Far < 74.f && T > 1.1f)
            {
                bStruck = true;
                MoodSince = Now;
                You->Grab(this, 2.5f);
            }
            else if (T > 7.f) SetMood(EAHSmileMood::Cutting);         // you didn't wait for her
            break;
        }
        Brake();
        if (T > 1.35f && !bSaid)
        {
            bSaid = true;
            Snip(1.f);
            Remembers().bMarkedYou = true;
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, You->GetPawnViewLocation(), 1.f, 2500.f);
            You->TearMouth(1.f);
            UGameplayStatics::ApplyDamage(You, MarkingDamage, GetController(), this, UDamageType::StaticClass());
            You->AddViewKick(15.f);
        }
        if (T > 2.7f) SetMood(EAHSmileMood::Pleased);
        break;

    case EAHSmileMood::Watching:
    {
        // she comes to see. If you stop, or can't look at her while you do it, you've only made it worse
        const float Torn = You->GetMouthTear01();
        FaceYou(260.f);
        MoveSpeed = WalkingSpeed * 1.05f;
        const float Want = FMath::Lerp(FMath::Clamp(WatchedFrom, 80.f, 260.f), 66.f, FMath::Clamp(Torn, 0.f, 1.f));
        if (Far > Want + 6.f) GoTo(Them, DeltaTime, Want); else Brake();
        if (Torn >= 1.f)
        {
            Answer(EAHSmileAnswer::Same);
            break;
        }
        LostFor = Faced < 0.88f || Torn < 0.04f ? LostFor + DeltaTime : 0.f;
        if (LostFor > 0.8f)
        {
            Say(TEXT("SW_Smile_No"), Torn < 0.04f ? TEXT("No. All the way.") : TEXT("Look at me."), 2.f);
            ++Hurts;
            SetMood(EAHSmileMood::Cutting);
        }
        break;
    }

    case EAHSmileMood::Pleased:
        Brake();
        FaceYou(200.f);
        if (!bSaid && T > 0.5f)
        {
            bSaid = true;
            Say(TEXT("SW_Smile_Laugh"), FString(), 0.f, 1.f);
        }
        if (!bHinted && T > 2.1f)
        {
            bHinted = true;
            Say(TEXT("SW_Smile_Same"), Remembers().Said == EAHSmileAnswer::Same ? TEXT("There. Now we match.") : TEXT("Beautiful."), 3.2f);
        }
        if (T > 4.8f) Leave(true);
        break;
    }
}

float AAHSmile::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    if (Mood == EAHSmileMood::Away || Mood == EAHSmileMood::InGlass || Mood == EAHSmileMood::Pleased || Mood == EAHSmileMood::Marking)
    {
        return 0.f;
    }
    FVector Point = FaceAt - FVector(0.f, 0.f, 30.f), Dir = -Facing;
    if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
    {
        const FPointDamageEvent& P = static_cast<const FPointDamageEvent&>(DamageEvent);
        Point = P.HitInfo.ImpactPoint;
        Dir = FVector(P.ShotDirection);
    }
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        Fx->Blood(Point, Dir * 160.f, 5, 0.5f);
    }
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, Point, 0.6f, 2000.f);
    Lean = -7.f;
    Hurts = FMath::Min(Hurts + 1, 6);
    LastHitTime = static_cast<float>(GetWorld()->GetTimeSeconds());
    if (Mood != EAHSmileMood::Cutting)
    {
        Say(TEXT("SW_Smile_No"), TEXT("That was rude."), 2.2f);
        SetMood(EAHSmileMood::Cutting);
    }
    return 0.f;         // not like that
}

// ------------------------------------------------------------------ body

bool AAHSmile::BuildBody()
{
    static const TSoftObjectPtr<USkeletalMesh> Source(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Characters/Smile/SKM_AH_Smile.SKM_AH_Smile")));
    USkeletalMesh* Made = Source.LoadSynchronous();
    if (!Made)
    {
        return false;
    }
    Body->SetSkinnedAssetAndUpdate(Made);
    const FReferenceSkeleton& Ref = Made->GetRefSkeleton();
    TArray<FTransform> Whole = Ref.GetRefBonePose();
    const int32 N = Whole.Num();
    Up.SetNum(N);
    for (int32 i = 0; i < N; ++i)
    {
        Up[i] = Ref.GetParentIndex(i);
        if (Up[i] != INDEX_NONE)
        {
            Whole[i] = Whole[i] * Whole[Up[i]];
        }
        Rest.Add(Whole[i].GetTranslation());
        RestTurn.Add(Whole[i].GetRotation());
        Index.Add(Ref.GetBoneName(i), i);
    }
    for (const TCHAR* Need : { TEXT("pelvis"), TEXT("spine_05"), TEXT("head"), TEXT("jaw"), TEXT("eye_l"), TEXT("hand_l"), TEXT("hand_r"), TEXT("foot_l"), TEXT("ball_r"), TEXT("mask"), TEXT("blade"), TEXT("hair_00_01"), TEXT("hair_02_01") })
    {
        if (!Index.Contains(Need))
        {
            UE_LOG(LogTemp, Error, TEXT("SKM_AH_Smile has no bone %s"), Need);
            return false;
        }
    }
    for (int32 s = 0; s < 3; ++s)
    {
        FStrand S;
        for (int32 i = 1; const int32* Bone = Index.Find(*FString::Printf(TEXT("hair_%02d_%02d"), s, i)); ++i)
        {
            S.Bones.Add(*Bone);
        }
        for (int32 i = 0; i < S.Bones.Num(); ++i)
        {
            const int32 a = S.Bones[FMath::Min(i, S.Bones.Num() - 2)], b = S.Bones[FMath::Min(i + 1, S.Bones.Num() - 1)];
            S.Length.Add(static_cast<float>((Rest[b] - Rest[a]).Size()));
        }
        for (const FSmileBall& Ball : SmileBalls)
        {
            // as she was modelled nothing's touching: what's in the way then isn't really in the way
            float R = Ball.R;
            for (int32 i = 1; i < S.Bones.Num(); ++i)
            {
                R = FMath::Min(R, static_cast<float>(FVector::Dist(Rest[S.Bones[i]], Ball.At)) - 0.2f);
            }
            S.Room.Add(FMath::Max(R, 0.f));
        }
        Strands.Add(MoveTemp(S));
    }
    const int32 Suit = Made->GetMaterials().IndexOfByPredicate([](const FSkeletalMaterial& M) { return M.MaterialSlotName.ToString().StartsWith(TEXT("suit")); });
    if (Suit != INDEX_NONE)
    {
        SuitLook = Body->CreateDynamicMaterialInstance(Suit);
        if (SuitLook) SuitLook->SetScalarParameterValue(TEXT("Blood"), FMath::Clamp(Remembers().Met * 0.35f, 0.f, 1.f));
    }
    return true;
}

float AAHSmile::FloorUnder(const FVector& P) const
{
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(SmileFloor), false, this);
    const FVector From(P.X, P.Y, P.Z + 20.f);
    return GetWorld()->LineTraceSingleByObjectType(Hit, From, From - FVector(0.f, 0.f, 260.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params)
        ? static_cast<float>(Hit.ImpactPoint.Z) : static_cast<float>(P.Z) - SmileHalf;
}

void AAHSmile::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (Rest.Num() > 0 && DeltaTime > 0.f && Mood != EAHSmileMood::Away)
    {
        Animate(FMath::Min(DeltaTime, 0.05f));
    }
    else if (Rest.Num() == 0)
    {
        FaceAt = GetActorLocation() + FVector(0.f, 0.f, 72.f);
    }
}

void AAHSmile::MoveFeet(float Dt, const FVector& Ground, const FVector& Fwd, const FVector& Left, const FVector& Vel)
{
    // one straight line, one foot after the other: that's how you walk in those
    const float V = static_cast<float>(Vel.Size2D());
    const FVector Way = V > 8.f ? Vel.GetSafeNormal2D() : Fwd;
    const float Stride = FMath::Clamp(18.f + V * 0.16f, 18.f, 62.f), Seconds = FMath::Clamp(0.52f - V * 0.0011f, 0.20f, 0.52f);
    const float Yaw = static_cast<float>(Fwd.Rotation().Yaw);
    const float Wide = FMath::Lerp(9.5f, 4.5f, SmileEase(20.f, 120.f, V));
    for (int32 k = 0; k < 2; ++k)
    {
        FFoot& F = Feet[k];
        const FFoot& Other = Feet[1 - k];
        const FVector HomeAt = Ground + Left * (k == 0 ? Wide : -Wide) + Fwd * (k == 0 ? 2.f : -2.f);
        if (F.Phase >= 1.f)
        {
            const FVector Off = FVector(F.At.X - HomeAt.X, F.At.Y - HomeAt.Y, 0.f);
            const float Behind = static_cast<float>(-FVector::DotProduct(Off, Way)), Turned = FMath::Abs(FMath::FindDeltaAngleDegrees(F.Yaw, Yaw));
            const bool bStep = V > 8.f ? Behind > Stride * 0.5f || Off.Size2D() > Stride : Off.Size2D() > 7.f || Turned > 28.f;
            if (bStep && Other.Phase >= (V > 170.f ? 0.8f : 1.f) && (LastFoot != k || V < 8.f || Off.Size2D() > Stride * 1.2f))
            {
                F.From = F.At;
                F.To = HomeAt + Way * (V > 8.f ? Stride * 0.5f : 0.f) + Vel * Seconds;
                F.To.Z = FloorUnder(FVector(F.To.X, F.To.Y, Ground.Z + SmileHalf));
                if (FMath::Abs(F.To.Z - Ground.Z) > 30.f) F.To.Z = Ground.Z;
                F.YawFrom = F.Yaw;
                F.YawTo = Yaw + (k == 0 ? -3.f : 3.f);
                F.Seconds = Seconds;
                F.Phase = 0.f;
                LastFoot = k;
            }
        }
        if (F.Phase < 1.f)
        {
            F.Phase = FMath::Min(1.f, F.Phase + Dt / F.Seconds);
            const float S = F.Phase * F.Phase * (3.f - 2.f * F.Phase);
            F.At = FMath::Lerp(F.From, F.To, S) + FVector(0.f, 0.f, (3.5f + V * 0.018f) * FMath::Sin(PI * FMath::Pow(F.Phase, 0.75f)));
            F.Yaw = F.YawFrom + FMath::FindDeltaAngleDegrees(F.YawFrom, F.YawTo) * S;
            if (F.Phase >= 1.f)
            {
                F.At = F.To;
                if (Mood != EAHSmileMood::InGlass)
                {
                    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Smile_Heel"), 4), F.At, FMath::GetMappedRangeValueClamped(FVector2f(0.f, 300.f), FVector2f(0.35f, 1.f), V), FMath::FRandRange(0.95f, 1.06f), 2200.f);
                }
            }
        }
    }
}

void AAHSmile::Swing(FStrand& S, float Dt, float Part, const TArray<FQuat>& Q, const TArray<FVector>& P)
{
    const int32 Head = Index[TEXT("head")], Chest = Index[TEXT("spine_05")];
    const FQuat& Turned = Q[Head];
    const FVector HookNow = P[Head] + Turned.RotateVector(Rest[S.Bones[0]] - Rest[Head]);
    const FVector Start = S.P.Num() ? FMath::Lerp(S.Hook, HookNow, Part) : HookNow;
    const int32 N = S.Bones.Num() + 1;
    if (S.P.Num() != N || FVector::DistSquared(S.P[0], Start) > FMath::Square(60.f))
    {
        S.P.SetNum(N);
        S.P[0] = Start;
        for (int32 i = 1; i < N; ++i)
        {
            const int32 a = S.Bones[FMath::Min(i, N - 2)], b = S.Bones[FMath::Min(i, N - 2) - 1];
            S.P[i] = S.P[i - 1] + Turned.RotateVector(Rest[a] - Rest[b]).GetSafeNormal() * S.Length[i - 1];
        }
        S.Was = S.P;
        S.Hook = HookNow;
        return;
    }
    FVector Balls[UE_ARRAY_COUNT(SmileBalls)];
    for (int32 i = 0; i < UE_ARRAY_COUNT(SmileBalls); ++i)
    {
        const int32 On = SmileBalls[i].bHead ? Head : Chest;
        Balls[i] = P[On] + Q[On].RotateVector(SmileBalls[i].At - Rest[On]);
    }
    const FVector Fall(0.f, 0.f, -980.f * Dt * Dt);
    for (int32 i = 1; i < N; ++i)
    {
        const FVector Go = (S.P[i] - S.Was[i]) * 0.90f;
        S.Was[i] = S.P[i];
        S.P[i] += Go.GetClampedToMaxSize(6.f) + Fall;
        // the lower it is the more it lies on her than hangs from her
        const FVector& Was = i < N - 1 ? Rest[S.Bones[i]] : Rest[S.Bones[N - 2]] * 2.0 - Rest[S.Bones[N - 3]];
        const FVector Lies = P[Chest] + Q[Chest].RotateVector(Was - Rest[Chest]);
        S.P[i] = FMath::Lerp(S.P[i], Lies, 0.09f * static_cast<float>(i) / static_cast<float>(N - 1));
    }
    S.P[0] = Start;
    for (int32 Pass = 0; Pass < 4; ++Pass)
    {
        FQuat Along = Turned;
        for (int32 i = 1; i < N; ++i)
        {
            const int32 b = FMath::Min(i, N - 2);
            const FVector Stiff = Along.RotateVector((Rest[S.Bones[b]] - Rest[S.Bones[b - 1]]).GetSafeNormal());
            FVector& Me = S.P[i];
            if (Pass == 0)
            {
                Me = FMath::Lerp(Me, S.P[i - 1] + Stiff * S.Length[i - 1], i == 1 ? 0.55f : 0.10f);
            }
            for (int32 k = 0; k < UE_ARRAY_COUNT(SmileBalls); ++k)
            {
                const FVector D = Me - Balls[k];
                if (D.SizeSquared() < FMath::Square(S.Room[k]))
                {
                    Me = Balls[k] + D.GetSafeNormal() * S.Room[k];
                    S.Was[i] = FMath::Lerp(S.Was[i], Me, 0.4f);         // it doesn't slide about on cloth
                }
            }
            const FVector Dir = (Me - S.P[i - 1]).GetSafeNormal(UE_SMALL_NUMBER, Stiff);
            Me = S.P[i - 1] + Dir * S.Length[i - 1];
            Along = FQuat::FindBetweenNormals(Stiff, Dir) * Along;
        }
    }
}

void AAHSmile::Animate(float Dt)
{
    Clock += Dt;
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds()), T = MoodTime();
    const AMyFPSPawn* You = Cast<AMyFPSPawn>(PlayerPawn);
    const bool bGlass = Mood == EAHSmileMood::InGlass;
    const FVector Foot = GetActorLocation() - FVector(0.f, 0.f, SmileHalf + (bGlass ? 2.f : 0.f));
    const FVector Vel(GetVelocity().X, GetVelocity().Y, 0.f);
    const float V = static_cast<float>(Vel.Size());

    if (!bPlaced)
    {
        Facing = GetActorForwardVector().GetSafeNormal2D();
        FloorZ = static_cast<float>(Foot.Z);
        LastGround = Foot;
        Gaze = Facing;
    }
    Facing = FMath::VInterpNormalRotationTo(Facing, GetActorForwardVector().GetSafeNormal2D(), Dt, 260.f).GetSafeNormal2D();
    FloorZ = FMath::FInterpTo(FloorZ, static_cast<float>(Foot.Z), Dt, 14.f);
    const FVector Left = FVector::CrossProduct(Facing, FVector::UpVector);
    const FVector Ground(Foot.X, Foot.Y, FloorZ);
    if (!bPlaced)
    {
        bPlaced = true;
        for (int32 k = 0; k < 2; ++k)
        {
            Feet[k].At = Feet[k].From = Feet[k].To = Ground + Left * (k == 0 ? 9.5f : -9.5f) + Facing * (k == 0 ? 2.f : -2.f);
            Feet[k].Yaw = Feet[k].YawFrom = Feet[k].YawTo = static_cast<float>(Facing.Rotation().Yaw);
            Feet[k].Phase = 1.f;
            HandAt[k] = FVector(5.f, k == 0 ? 25.f : -25.f, -46.f);
        }
        for (FStrand& S : Strands) S.P.Reset();
    }
    MoveFeet(Dt, Ground, Facing, Left, Vel);

    const int32 N = Rest.Num();
    TArray<FQuat> Q;
    TArray<FVector> P;
    TArray<bool> Done;
    Q.Init(FQuat::Identity, N);
    P.Init(FVector::ZeroVector, N);
    Done.Init(false, N);
    auto I = [this](const TCHAR* Name) { return Index[Name]; };
    auto Put = [&](int32 i, const FQuat& Rot, const FVector& At) { Q[i] = Rot; P[i] = At; Done[i] = true; };
    auto Hang = [&](int32 i, const FQuat& Rot) { const int32 p = Up[i]; Put(i, Rot, P[p] + Q[p].RotateVector(Rest[i] - Rest[p])); };
    const FVector RestFwd = FVector::RightVector, RestLeft = FVector::ForwardVector;        // she was modelled looking along +Y

    // ---- hips: over whichever foot is taking the weight
    const float Swinging = Feet[0].Phase < 1.f ? 1.f : Feet[1].Phase < 1.f ? -1.f : 0.f;      // left foot off the floor: weight goes right
    const float Pace = SmileEase(15.f, 130.f, V);
    HipSway = FMath::FInterpTo(HipSway, -Swinging * FMath::Lerp(1.2f, 3.4f, Pace) + (V < 8.f ? 1.6f * FMath::Sin(Clock * 0.31f) : 0.f), Dt, 7.f);
    Bob = FMath::FInterpTo(Bob, (Feet[0].Phase < 1.f ? FMath::Sin(PI * Feet[0].Phase) : Feet[1].Phase < 1.f ? FMath::Sin(PI * Feet[1].Phase) : 0.f) * 1.6f * Pace, Dt, 18.f);
    float LeanTo = 1.5f + V * 0.018f;
    if (Mood == EAHSmileMood::Watching || Mood == EAHSmileMood::AskingAgain) LeanTo = 7.f;
    if (Mood == EAHSmileMood::Marking && bStruck) LeanTo = 9.f;
    if (Now - StabAt < 0.85f) LeanTo = Now - StabAt < 0.5f ? -5.f : 18.f;
    Lean = FMath::FInterpTo(Lean, LeanTo, Dt, 6.f);
    const float Breath = FMath::Sin(Clock * 1.5f);
    const FVector Hips = Ground + FVector(0.f, 0.f, Rest[I(TEXT("pelvis"))].Z - 1.2f - 2.2f * Pace + Bob) + Left * HipSway + Facing * (1.f + V * 0.008f);
    const FQuat Whole = SmileTurn(RestFwd, FVector::UpVector, Facing, FVector::UpVector);
    const float HipRoll = -HipSway * 1.5f, HipYaw = -Swinging * 5.f * Pace;
    const FQuat Pelvis = FQuat(Facing, FMath::DegreesToRadians(HipRoll)) * FQuat(FVector::UpVector, FMath::DegreesToRadians(HipYaw)) * Whole;
    Put(I(TEXT("pelvis")), Pelvis, Hips);
    const FQuat ChestQ = FQuat(Facing, FMath::DegreesToRadians(-HipRoll * 0.6f)) * FQuat(FVector::UpVector, FMath::DegreesToRadians(-HipYaw * 1.2f)) * FQuat(Left, FMath::DegreesToRadians(-Lean)) * Whole;
    static const TCHAR* const Spine[] = { TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05") };
    for (int32 i = 0; i < 5; ++i)
    {
        Hang(I(Spine[i]), FQuat::Slerp(Pelvis, ChestQ, (i + 1) / 5.f) * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(i == 3 ? 0.5f * Breath : 0.f)));
    }
    const int32 S5 = I(TEXT("spine_05")), Head = I(TEXT("head"));

    // ---- the head. It's always on you, whatever the rest of her's doing, and it gets there before she does
    const FVector Neck = P[S5] + Q[S5].RotateVector(Rest[I(TEXT("neck_01"))] - Rest[S5]);
    FVector LookAt = Neck + Facing * 200.f + FVector(0.f, 0.f, 12.f);
    if (You) LookAt = You->GetPawnViewLocation();
    FVector Want = (LookAt - (Neck + FVector(0.f, 0.f, 14.f))).GetSafeNormal();
    const float Off = FMath::Clamp(FMath::FindDeltaAngleDegrees(static_cast<float>(Facing.Rotation().Yaw), static_cast<float>(Want.Rotation().Yaw)), -78.f, 78.f);
    const float Nod = FMath::Clamp(static_cast<float>(Want.Rotation().Pitch), -38.f, 32.f);
    Want = FRotator(Nod, Facing.Rotation().Yaw + Off, 0.f).Vector();
    Gaze = FMath::VInterpNormalRotationTo(Gaze, Want, Dt, 190.f);
    float TiltTo = 4.f * FMath::Sin(Clock * 0.23f);
    if (Mood == EAHSmileMood::InGlass) TiltTo = 7.f + 4.f * Nearer;
    if (Mood == EAHSmileMood::Asking) TiltTo = T > 0.4f ? 13.f : 0.f;
    if (Mood == EAHSmileMood::AskingAgain) TiltTo = -17.f;
    if (Mood == EAHSmileMood::Watching) TiltTo = 22.f;
    if (Mood == EAHSmileMood::Pleased) TiltTo = T > 2.f ? 15.f : -6.f;
    Tilt = FMath::FInterpTo(Tilt, TiltTo, Dt, 3.2f);
    const FVector GazeUp = FVector::UpVector.RotateAngleAxis(Tilt, Gaze);
    const FQuat Skull = SmileTurn(RestFwd, FVector::UpVector, Gaze, GazeUp);
    Hang(I(TEXT("neck_01")), FQuat::Slerp(ChestQ, Skull, 0.28f));
    Hang(I(TEXT("neck_02")), FQuat::Slerp(ChestQ, Skull, 0.62f));
    Hang(Head, Skull);
    FaceAt = P[Head] + Skull.RotateVector(FVector(0.f, 9.f, 156.f) - Rest[Head]);

    // jaw: a word at a time, a grin the rest of it
    float JawTo = bMasked ? 0.5f : 2.5f;
    const bool bTalking = bSaid && T < 2.4f && (Mood == EAHSmileMood::Asking || Mood == EAHSmileMood::AskingAgain);
    if (bTalking) JawTo += 4.5f + 4.5f * FMath::Sin(Clock * 17.f) * FMath::Sin(Clock * 6.3f);
    if (Mood == EAHSmileMood::AskingAgain && T > 2.2f) JawTo = 9.f;
    if (Mood == EAHSmileMood::Cutting) JawTo = Now - StabAt < 0.9f ? 24.f : 9.f + 2.f * FMath::Sin(Clock * 9.f);
    if (Mood == EAHSmileMood::Watching && You) JawTo = 4.f + 20.f * You->GetMouthTear01();
    if (Mood == EAHSmileMood::Marking) JawTo = 13.f;
    if (Mood == EAHSmileMood::Pleased) JawTo = T < 2.f ? 15.f + 9.f * FMath::Sin(Clock * 21.f) : 6.f;
    Jaw = FMath::FInterpTo(Jaw, JawTo, Dt, 13.f);
    Hang(I(TEXT("jaw")), Skull * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(-Jaw)));
    for (const TCHAR* Name : { TEXT("eye_l"), TEXT("eye_r") })
    {
        const int32 E = I(Name);
        const FVector At = P[Head] + Skull.RotateVector(Rest[E] - Rest[Head]);
        const FVector To = Skull.UnrotateVector((LookAt - At).GetSafeNormal());        // in her head's own space: +Y is ahead
        const float Aside = FMath::Clamp(FMath::RadiansToDegrees(static_cast<float>(FMath::Atan2(To.X, To.Y))), -24.f, 24.f), High = FMath::Clamp(FMath::RadiansToDegrees(static_cast<float>(FMath::Asin(To.Z))), -12.f, 12.f);
        Put(E, Skull * FQuat(FVector::UpVector, FMath::DegreesToRadians(-Aside)) * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(High)), At);
    }

    // ---- legs
    for (int32 k = 0; k < 2; ++k)
    {
        const bool bL = k == 0;
        const FFoot& F = Feet[k];
        const int32 A = I(bL ? TEXT("thigh_l") : TEXT("thigh_r")), B = I(bL ? TEXT("calf_l") : TEXT("calf_r")), C = I(bL ? TEXT("foot_l") : TEXT("foot_r")), D = I(bL ? TEXT("ball_l") : TEXT("ball_r"));
        const FVector FootFwd = FRotator(0.f, F.Yaw, 0.f).Vector(), FootLeft = FVector::CrossProduct(FootFwd, FVector::UpVector);
        const float Roll = F.Phase < 1.f ? 26.f * FMath::Sin(PI * F.Phase) * (1.f - F.Phase) * 1.6f - 8.f * FMath::Sin(PI * F.Phase) * F.Phase : 0.f;
        const FQuat Sole = FQuat(FootLeft, FMath::DegreesToRadians(-Roll)) * SmileTurn(RestFwd, FVector::UpVector, FootFwd, FVector::UpVector);
        // where the ankle is over the ball of the foot, in those heels
        const FVector Ankle = F.At + Sole.RotateVector(FVector(0.f, Rest[C].Y - 3.f, Rest[C].Z));
        const FVector Hip = Hips + Pelvis.RotateVector(Rest[A] - Rest[I(TEXT("pelvis"))]);
        const float L1 = static_cast<float>((Rest[B] - Rest[A]).Size()), L2 = static_cast<float>((Rest[C] - Rest[B]).Size());
        FVector To = Ankle - Hip;
        const float Dist = FMath::Clamp(static_cast<float>(To.Size()), FMath::Abs(L1 - L2) + 2.f, L1 + L2 - 0.25f);
        To = To.GetSafeNormal(UE_SMALL_NUMBER, -FVector::UpVector);
        const FVector Pole = FootFwd + (bL ? Left : -Left) * 0.10f;
        const FVector Bend = (Pole - To * FVector::DotProduct(Pole, To)).GetSafeNormal(UE_SMALL_NUMBER, FootFwd);
        const float Cos = FMath::Clamp((L1 * L1 + Dist * Dist - L2 * L2) / (2.f * L1 * Dist), -1.f, 1.f);
        const FVector Knee = Hip + To * (L1 * Cos) + Bend * (L1 * FMath::Sqrt(1.f - Cos * Cos)), End = Hip + To * Dist;
        Put(A, SmileTurn(Rest[B] - Rest[A], RestFwd, Knee - Hip, Bend), Hip);
        Put(B, SmileTurn(Rest[C] - Rest[B], RestFwd, End - Knee, Bend), Knee);
        Put(C, Sole, End);
        Hang(D, Sole * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(F.Phase < 0.5f ? 14.f * FMath::Sin(2.f * PI * F.Phase) : 0.f)));
    }

    // ---- arms, from the hands back
    const FVector RestMid = (Rest[I(TEXT("upperarm_l"))] + Rest[I(TEXT("upperarm_r"))]) * 0.5f;
    const FVector Mid = P[S5] + Q[S5].RotateVector(RestMid - Rest[S5]);
    const FVector CFwd = ChestQ.RotateVector(RestFwd), CLeft = ChestQ.RotateVector(RestLeft), CUp = ChestQ.RotateVector(FVector::UpVector);
    auto InHers = [&](const FVector& World) { const FVector D = World - Mid; return FVector(FVector::DotProduct(D, CFwd), FVector::DotProduct(D, CLeft), FVector::DotProduct(D, CUp)); };
    const float Swing01 = FMath::Lerp(1.5f, 9.f, Pace);
    enum EPose { Down, AtFace, Reaching };
    for (int32 k = 0; k < 2; ++k)
    {
        const bool bL = k == 0;
        const float Out = bL ? 1.f : -1.f;
        const FFoot& Opposite = Feet[1 - k];
        // hanging, going with the other foot
        const float Along = Opposite.Phase < 1.f ? FMath::Lerp(-1.f, 1.f, Opposite.Phase) : Feet[k].Phase < 1.f ? FMath::Lerp(1.f, -1.f, Feet[k].Phase) : 0.f;
        FVector To(4.f + Along * Swing01, Out * 26.5f, -45.f + 0.35f * FMath::Abs(Along) * Swing01);
        int32 Pose = Down;
        float Rate = 7.f;
        if (!bL)
        {
            // the shears hand
            if (Mood == EAHSmileMood::AskingAgain || Mood == EAHSmileMood::Watching) { To = FVector(17.f, -17.f, 7.f + 0.8f * Breath); Pose = AtFace; Rate = 3.5f; }
            if (Mood == EAHSmileMood::Pleased) { To = FVector(22.f, -20.f, -4.f); Pose = AtFace; Rate = 4.f; }
            if (Mood == EAHSmileMood::Cutting) { To = FVector(22.f, -23.f, -4.f + 3.f * FMath::Sin(Clock * 5.f)); Pose = AtFace; Rate = 8.f; }
            if (Now - StabAt < 1.05f)
            {
                const float A = Now - StabAt;
                Pose = Reaching;
                Rate = A < 0.5f ? 9.f : 30.f;
                To = A < 0.5f ? FVector(4.f, -30.f, 20.f) : A < 0.78f && You ? InHers(You->GetPawnViewLocation() - Facing * 26.f - FVector(0.f, 0.f, 16.f)) : FVector(26.f, -14.f, -6.f);
            }
            if (Mood == EAHSmileMood::Marking) { Pose = Reaching; Rate = 6.f; To = bStruck && You ? InHers(You->GetPawnViewLocation() - Facing * (T < 1.3f ? 21.f : 15.f) - FVector(0.f, 0.f, T < 1.3f ? 9.f : 7.f) - Left * 5.f) : FVector(26.f, -14.f, 4.f); }
        }
        else
        {
            if (Mood == EAHSmileMood::Unmasking && T < 2.2f)
            {
                Pose = AtFace;
                Rate = 6.f;
                const float A = SmileEase(1.15f, 1.9f, T);
                To = InHers(FaceAt + Gaze * 6.f + Left * 6.f) + FVector(8.f * A, 9.f * A, -30.f * A);
            }
            if (Mood == EAHSmileMood::Marking && bStruck && You) { Pose = Reaching; Rate = 7.f; To = InHers(You->GetPawnViewLocation() - Facing * 9.f + Left * 11.f - FVector(0.f, 0.f, 8.f)); }        // your chin
            if (Mood == EAHSmileMood::Watching && You && You->GetMouthTear01() > 0.5f) { Pose = AtFace; Rate = 3.f; To = InHers(FaceAt + Gaze * 5.f + Left * 7.f - FVector(0.f, 0.f, 3.f)); }        // touching her own
        }
        HandAt[k] = FMath::VInterpTo(HandAt[k], To, Dt, Rate);
        const FVector Wrist0 = Mid + CFwd * HandAt[k].X + CLeft * HandAt[k].Y + CUp * HandAt[k].Z;

        const int32 Clav = I(bL ? TEXT("clavicle_l") : TEXT("clavicle_r")), A = I(bL ? TEXT("upperarm_l") : TEXT("upperarm_r")), B = I(bL ? TEXT("lowerarm_l") : TEXT("lowerarm_r")), C = I(bL ? TEXT("hand_l") : TEXT("hand_r"));
        const int32 M1 = I(bL ? TEXT("middle_01_l") : TEXT("middle_01_r")), Ix = I(bL ? TEXT("index_01_l") : TEXT("index_01_r")), Pk = I(bL ? TEXT("pinky_01_l") : TEXT("pinky_01_r"));
        const FVector RestFingers = (Rest[M1] - Rest[C]).GetSafeNormal();
        FVector RestPalm = FVector::CrossProduct(Rest[Ix] - Rest[Pk], RestFingers).GetSafeNormal();
        if (RestPalm.Y < 0.f) RestPalm *= -1.f;         // she was modelled with her palms to the front

        // which way the hand points and faces
        FVector Fingers = -FVector::UpVector + CFwd * 0.18f, Palm = -CLeft * Out;
        if (Pose == AtFace)
        {
            Fingers = -CLeft * 0.55f + CUp * 0.75f + CFwd * 0.1f;
            Palm = -CFwd * 0.8f - CLeft * 0.4f;
            if (!bL)
            {
                // the blades go the way her thumb does: up beside her face, or leaning at you
                const FVector Blade = (Mood == EAHSmileMood::Cutting ? CUp * 0.62f + CFwd * 0.70f + CLeft * 0.30f : CUp * 0.90f + CLeft * 0.42f + CFwd * 0.15f).GetSafeNormal();
                Palm = CLeft * 0.75f - CFwd * 0.55f;
                Palm = (Palm - Blade * FVector::DotProduct(Palm, Blade)).GetSafeNormal();
                Fingers = FVector::CrossProduct(Blade, Palm);
            }
        }
        if (Pose == Reaching)
        {
            Fingers = bL ? (CFwd * 0.8f - CLeft * 0.35f + CUp * 0.2f) : (CLeft * 0.92f + CFwd * 0.2f);
            Palm = bL ? (-CLeft + CUp * 0.2f) : CUp;        // thumb and blades towards you
        }
        Fingers = Fingers.GetSafeNormal();
        Palm = (Palm - Fingers * FVector::DotProduct(Palm, Fingers)).GetSafeNormal();
        const FQuat HandQ = SmileTurn(RestFingers, RestPalm, Fingers, Palm);

        const FVector Sh0 = P[S5] + Q[S5].RotateVector(Rest[A] - Rest[S5]);
        const FVector PC = P[S5] + Q[S5].RotateVector(Rest[Clav] - Rest[S5]);
        const float L1 = static_cast<float>((Rest[B] - Rest[A]).Size()), L2 = static_cast<float>((Rest[C] - Rest[B]).Size());
        const FVector Slip = ((Wrist0 - Sh0) / (L1 + L2)).GetClampedToMaxSize(1.f) * 2.5f + CUp * (Pose == Down ? -1.2f : 1.2f);
        const FQuat QC = FQuat::FindBetweenVectors(Sh0 - PC, Sh0 + Slip - PC) * ChestQ;
        Put(Clav, QC, PC);
        const FVector Sh = PC + QC.RotateVector(Rest[A] - Rest[Clav]);
        const FVector Pole = -CUp * 0.7f + CLeft * Out * (Pose == Down ? 0.35f : 0.8f) - CFwd * (Pose == Down ? 1.f : 0.25f);
        FVector Dir = Wrist0 - Sh;
        const float D = FMath::Clamp(static_cast<float>(Dir.Size()), FMath::Abs(L1 - L2) + 3.f, L1 + L2 - 0.5f);
        Dir = Dir.GetSafeNormal(UE_SMALL_NUMBER, -FVector::UpVector);
        const FVector Bend = (Pole - Dir * FVector::DotProduct(Pole, Dir)).GetSafeNormal(UE_SMALL_NUMBER, -CFwd);
        const float Cos = FMath::Clamp((L1 * L1 + D * D - L2 * L2) / (2.f * L1 * D), -1.f, 1.f);
        const FVector Elbow = Sh + Dir * (L1 * Cos) + Bend * (L1 * FMath::Sqrt(1.f - Cos * Cos)), End = Sh + Dir * D;
        Put(A, SmileTurn(Rest[B] - Rest[A], -RestFwd, Elbow - Sh, Bend), Sh);
        // the forearm turns half the way the wrist does
        const FQuat Fore = SmileTurn(Rest[C] - Rest[B], -RestFwd, End - Elbow, Bend);
        const FVector ForeDir = (End - Elbow).GetSafeNormal();
        const FVector PalmNow = (Fore.RotateVector(RestPalm) - ForeDir * FVector::DotProduct(Fore.RotateVector(RestPalm), ForeDir)).GetSafeNormal(), PalmTo = (Palm - ForeDir * FVector::DotProduct(Palm, ForeDir)).GetSafeNormal(UE_SMALL_NUMBER, PalmNow);
        const float Twist = FMath::Atan2(static_cast<float>(FVector::DotProduct(FVector::CrossProduct(PalmNow, PalmTo), ForeDir)), static_cast<float>(FVector::DotProduct(PalmNow, PalmTo)));
        Put(B, FQuat(ForeDir, FMath::Clamp(Twist, -2.0f, 2.0f) * 0.5f) * Fore, Elbow);
        Put(C, HandQ, End);

        // fingers
        const FVector Knuckles = FVector::CrossProduct(RestFingers, RestPalm).GetSafeNormal();
        static const TCHAR* const Names[] = { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky"), TEXT("thumb") };
        for (int32 f = 0; f < 5; ++f)
        {
            FQuat Turned = HandQ;
            for (int32 j = 1; j <= 3; ++j)
            {
                const int32* Bone = Index.Find(*FString::Printf(TEXT("%s_%02d_%s"), Names[f], j, bL ? TEXT("l") : TEXT("r")));
                if (!Bone) continue;
                float Curl = bL ? (Pose == Down ? 13.f + 2.5f * f : Pose == AtFace ? 20.f + 4.f * f : 24.f) + 2.f * FMath::Sin(Clock * (0.7f + 0.2f * f) + f) : (j == 1 ? 58.f : j == 2 ? 66.f : 40.f) + 6.f * SmileEase(0.f, 0.12f, Clock - SnipAt) * (1.f - SmileEase(0.12f, 0.3f, Clock - SnipAt));
                if (f == 4) Curl = bL ? 8.f : 17.f;
                Turned = Turned * (f == 4 ? FQuat(RestFingers, FMath::DegreesToRadians(Curl * Out)) : FQuat(Knuckles, FMath::DegreesToRadians(Curl)));
                Hang(*Bone, Turned);
            }
        }
        if (!bL)
        {
            // open a little, always; and shut, hard, when she means it
            const float Since = Clock - SnipAt;
            const float Open = Pose == Down ? 2.f : Since < 0.09f ? FMath::Lerp(24.f, 0.f, Since / 0.09f) : FMath::Lerp(0.f, 22.f, SmileEase(0.12f, 0.42f, Since));
            Blades = FMath::FInterpTo(Blades, Open, Dt, 30.f);
            Hang(I(TEXT("blade")), HandQ * FQuat(RestPalm, FMath::DegreesToRadians(Blades)));
        }
    }

    // ---- the mask: on her face, then in her hand, then gone
    MaskOff = bMasked ? 0.f : FMath::Min(1.f, MaskOff + Dt / 0.45f);
    const int32 Mask = I(TEXT("mask"));
    {
        const FVector OnFace = P[Head] + Skull.RotateVector(Rest[Mask] - Rest[Head]);
        const FVector InHand = P[I(TEXT("hand_l"))] + Q[I(TEXT("hand_l"))].RotateVector((Rest[I(TEXT("middle_02_l"))] - Rest[I(TEXT("hand_l"))]));
        Put(Mask, FQuat::Slerp(Skull, Q[I(TEXT("hand_l"))] * Skull.Inverse() * Skull, MaskOff * 0.35f), FMath::Lerp(OnFace, InHand, SmileEase(0.f, 0.8f, MaskOff)));
    }

    // ---- hair
    const int32 Steps = FMath::Clamp(FMath::RoundToInt(Dt * 90.f), 1, 5);
    for (int32 s = 1; s <= Steps; ++s)
    {
        for (FStrand& S : Strands) Swing(S, Dt / Steps, static_cast<float>(s) / Steps, Q, P);
    }
    for (FStrand& S : Strands)
    {
        const FVector Start = P[Head] + Q[Head].RotateVector(Rest[S.Bones[0]] - Rest[Head]), Late = Start - S.P[0];
        S.Hook = Start;
        FQuat AlongQ = Q[Head];
        for (int32 i = 0; i < S.Bones.Num(); ++i)
        {
            const int32 a = FMath::Min(i, S.Bones.Num() - 2);
            AlongQ = FQuat::FindBetweenVectors(AlongQ.RotateVector(Rest[S.Bones[a + 1]] - Rest[S.Bones[a]]), S.P[i + 1] - S.P[i]) * AlongQ;
            Put(S.Bones[i], AlongQ, S.P[i] + Late);
        }
    }

    // ---- and onto the mesh
    Body->SetWorldLocationAndRotation(Ground, FQuat::Identity);
    if (Body->BoneSpaceTransforms.Num() != N)
    {
        return;
    }
    TArray<FTransform> Bones;
    Bones.SetNum(N);
    for (int32 i = 0; i < N; ++i)
    {
        const int32 Parent = Up[i];
        if (!Done[i] && Parent != INDEX_NONE)
        {
            Q[i] = Q[Parent];
            P[i] = P[Parent] + Q[Parent].RotateVector(Rest[i] - Rest[Parent]);
        }
        else if (!Done[i])
        {
            P[i] = Ground;
        }
        Bones[i] = FTransform(Q[i] * RestTurn[i], P[i] - Ground);
        if (i == Mask && MaskOff > 0.75f)
        {
            Bones[i].SetScale3D(FVector(FMath::Max(0.001f, (1.f - MaskOff) * 4.f)));
        }
        Body->BoneSpaceTransforms[i] = Parent == INDEX_NONE ? Bones[i] : Bones[i].GetRelativeTransform(Bones[Parent]);
    }
    Body->MarkRefreshTransformDirty();
    Body->RefreshBoneTransforms();
}
