// AHTable.cpp

#include "AHTable.h"
#include "AHFxComponent.h"
#include "AHLimbs.h"
#include "AHMetaHumanBodyComponent.h"
#include "AHQuarters.h"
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

namespace AHTableLocal
{
    constexpr float TableHalfTall = 46.f;       // the capsule: a small one, in the middle of it, near the floor
    constexpr float TableLow = 52.f;            // how far down it sits when it's being a table

    float TableEase(float A, float B, float X)
    {
        const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f);
        return T * T * (3.f - 2.f * T);
    }
    float TableDrift(float T, float Which) { return 0.6f * FMath::Sin(T + Which * 2.3f) + 0.4f * FMath::Sin(T * 1.73f + Which * 5.1f); }
    FQuat TableTurn(const FVector& Axis, float Degrees) { return FQuat(Axis, FMath::DegreesToRadians(Degrees)); }
    FQuat TableSwivel(const FVector& From, const FVector& FromSide, const FVector& To, const FVector& ToSide)
    {
        return FRotationMatrix::MakeFromXZ(To, ToSide).ToQuat() * FRotationMatrix::MakeFromXZ(From, FromSide).ToQuat().Inverse();
    }
    AMyFPSPawn* TableGuest(const UObject* Context)
    {
        AMyFPSPawn* Player = Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(Context, 0));
        return Player && !Player->IsDead() ? Player : nullptr;
    }

    FAutoConsoleCommandWithWorldAndArgs CmdTable(TEXT("ah.Table"), TEXT("The Table: up, part, or a number: that much damage"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            TArray<AAHTable*> All;
            for (TActorIterator<AAHTable> It(World); It; ++It) All.Add(*It);
            for (AAHTable* It : All)
            {
                if (Args.Num() && Args[0] == TEXT("part")) It->Part();
                else if (Args.Num() && Args[0].IsNumeric()) UGameplayStatics::ApplyDamage(It, FCString::Atof(*Args[0]), nullptr, nullptr, UDamageType::StaticClass());
                else It->GetUp();
            }
        }));
}
using namespace AHTableLocal;

AAHTable::AAHTable()
{
    if (HumanBody) HumanBody->ProfileName = TEXT("None");
    GetCapsuleComponent()->InitCapsuleSize(42.f, TableHalfTall);
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->bOrientRotationToMovement = false;
        Move->MaxAcceleration = 900.f;
        Move->BrakingDecelerationWalking = 900.f;
        Move->GroundFriction = 5.f;
        Move->MaxStepHeight = 84.f;             // over the other tables, not round them
        Move->SetWalkableFloorAngle(80.f);
        Move->PerchRadiusThreshold = 20.f;
    }
    for (const TCHAR* Name : { TEXT("Left"), TEXT("Right") })
    {
        UPoseableMeshComponent* M = CreateDefaultSubobject<UPoseableMeshComponent>(Name);
        M->SetupAttachment(GetCapsuleComponent());
        M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        M->SetUsingAbsoluteLocation(true);
        M->SetUsingAbsoluteRotation(true);
        M->SetUsingAbsoluteScale(true);
        M->SetBoundsScale(1.6f);
        M->SetVisibility(false);
        Meshes.Add(M);
    }
    for (int32 i = 0; i < 20; ++i)
    {
        USphereComponent* S = CreateDefaultSubobject<USphereComponent>(*FString::Printf(TEXT("Hit_%d"), i));
        S->SetupAttachment(GetCapsuleComponent());
        S->SetUsingAbsoluteLocation(true);
        S->InitSphereRadius(i < 8 ? 19.f : i < 10 ? 50.f : 13.f);
        S->SetCollisionObjectType(ECC_Pawn);
        S->SetCollisionResponseToAllChannels(ECR_Ignore);
        S->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
        S->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
        S->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        S->SetCanEverAffectNavigation(false);
        Hits.Add(S);
    }
    MaxHealth = 100000.f;
    DetectionRadius = DarkSightRange = CloseSenseRadius = 0.f;
    bPlayFootsteps = false;
    bHasVoice = false;
    bGrabbable = false;
    WakeRadius = 0.f;
    ScreamTime = 0.f;
    EyeHeight = 40.f;
    MoveSpeed = 0.f;
}

void AAHTable::BeginPlay()
{
    Super::BeginPlay();
    SetTestMode(false, true);           // it thinks for itself
    GetCapsuleComponent()->SetHiddenInGame(true);
    Seed = FMath::FRandRange(0.f, 60.f);
    Health = Half ? HalfHealth : WholeHealth;
    if (RoomMiddle.IsNearlyZero()) RoomMiddle = GetActorLocation();
    FacingYaw = static_cast<float>(GetActorRotation().Yaw);
    FloorZ = FloorAt(GetActorLocation());

    static const TCHAR* const Names[] = { TEXT("SKM_AH_Q_Table_L"), TEXT("SKM_AH_Q_Table_R") };
    bReady = true;
    for (int32 i = 0; i < 2; ++i)
    {
        bReady &= Bodies[i].Load(Meshes[i], *FString::Printf(TEXT("/Game/AnomalyHunter/Characters/Quarters/%s.%s"), Names[i], Names[i]));
        if (!bReady) break;
        Meshes[i]->SetVisibility(Half == 0 || (Half > 0) == (i == 0));
        Looks.Add(Meshes[i]->CreateDynamicMaterialInstance(0));
    }
    if (!bReady)
    {
        UE_LOG(LogTemp, Warning, TEXT("%s: no SKM_AH_Q_Table_*, so it's a capsule (Tools/quarters_people_ue59.py)"), *GetName());
        GetCapsuleComponent()->SetHiddenInGame(false);
        return;
    }
    const FAHChoirBody& B = Bodies[0];
    static const TCHAR* const Letters[] = { TEXT("A"), TEXT("B"), TEXT("C"), TEXT("D"), TEXT("E"), TEXT("F"), TEXT("G"), TEXT("H") };
    for (int32 i = 0; i < 8; ++i)
    {
        Neck[i] = B.I(FString(TEXT("neck_")) + Letters[i]);
        Head[i] = B.I(FString(TEXT("head_")) + Letters[i]);
    }
    Side[0] = B.I(TEXT("body_l"));
    Side[1] = B.I(TEXT("body_r"));
    Loop[0] = B.I(TEXT("loop_l"));
    Loop[1] = B.I(TEXT("loop_r"));
    for (int32 i = 1; i <= 10; ++i)
    {
        FAHChoirLeg L;
        L.A = B.I(FString::Printf(TEXT("leg_%02d_1"), i));
        L.B = B.I(FString::Printf(TEXT("leg_%02d_2"), i));
        L.C = B.I(FString::Printf(TEXT("leg_%02d_3"), i));
        if (L.A == INDEX_NONE || L.B == INDEX_NONE || L.C == INDEX_NONE)
        {
            UE_LOG(LogTemp, Error, TEXT("SKM_AH_Q_Table: an arm's missing"));
            bReady = false;
            return;
        }
        L.Home = B.Rest[L.C];
        Arms.Add(L);
    }
    for (int32 i = 0; i < 20; ++i)
    {
        const bool bMine = Half == 0 || (Half > 0) == (i < 8 ? (i % 4) >= 2 : i < 10 ? i == 8 : i < 15);
        Hits[i]->SetCollisionEnabled(bMine ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
    }
    if (Half)
    {
        Up01 = 1.f;
        TornNow = 1.f;
        SetMood(EAHTableMood::Reeling, FMath::FRandRange(1.3f, 2.1f));
    }
}

void AAHTable::SetMood(EAHTableMood New, float For)
{
    Mood = New;
    MoodSince = Clock;
    MoodFor = For;
    bRanInto = false;
}

void AAHTable::GetUp()
{
    if (Mood != EAHTableMood::Table)
    {
        return;
    }
    SetMood(EAHTableMood::Rising, 2.6f);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Choir_Inhale"), 1), GetActorLocation() + FVector(0.f, 0.f, 60.f), 1.f, 0.7f, 4000.f);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Amb_Creak"), 2), GetActorLocation(), 1.f, 0.6f, 4000.f);
}

void AAHTable::Part()
{
    if (Half != 0 || Mood == EAHTableMood::Parting || Mood == EAHTableMood::Finished || !bReady)
    {
        return;
    }
    Up01 = FMath::Max(Up01, 0.6f);
    SetMood(EAHTableMood::Parting, 1.9f);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Choir_Scream"), 1), GetActorLocation() + FVector(0.f, 0.f, 80.f), 1.f, 0.8f, 6000.f);
}

bool AAHTable::InRoom(const FVector& Where, float Spare) const
{
    return FMath::Abs(Where.X - RoomMiddle.X) < RoomHalf.X + Spare && FMath::Abs(Where.Y - RoomMiddle.Y) < RoomHalf.Y + Spare;
}

float AAHTable::FloorAt(const FVector& At) const
{
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(TableFloor), false, this);
    return GetWorld()->LineTraceSingleByObjectType(Hit, At, At - FVector(0.f, 0.f, 320.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params)
        ? static_cast<float>(Hit.ImpactPoint.Z) : FloorZ;
}

void AAHTable::FaceTo(const FVector& Where, float Dt, float Rate)
{
    const FVector To = (Where - GetActorLocation()).GetSafeNormal2D();
    if (!To.IsNearlyZero()) SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), FRotator(0.f, To.Rotation().Yaw, 0.f), Dt, Rate));
}

void AAHTable::Go(const FVector& Way, float Speed, float Dt)
{
    UCharacterMovementComponent* Move = GetCharacterMovement();
    if (!Move)
    {
        return;
    }
    if (Speed <= 0.f || Way.IsNearlyZero())
    {
        Move->Velocity = FMath::VInterpTo(Move->Velocity, FVector(0.f, 0.f, Move->Velocity.Z), Dt, 5.f);
        return;
    }
    Move->MaxWalkSpeed = Speed * AEnemy::WorldPace;
    AddMovementInput(Way, 1.f);
}

void AAHTable::Think(float Dt)
{
    AMyFPSPawn* You = TableGuest(this);
    const float T = MoodTime();
    const FVector Me = GetActorLocation();
    const FVector At = You ? You->GetActorLocation() : Me;
    const float Dist = You ? static_cast<float>(FVector::Dist2D(Me, At)) : 1.e6f;
    const bool bCanSee = You && InRoom(At, 160.f);
    const float Fast = Half ? 1.25f : 1.f;
    const float Now = Clock;

    if (Slapping != INDEX_NONE && !bSlapped && Now > NextSlap - 0.72f)
    {
        // it comes down
        bSlapped = true;
        const FVector Hit = SlapAt;
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Melee_HitFlesh"), 3), Hit, 1.f, 0.7f, 2500.f);
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Wood"), 3), Hit, 0.8f, 0.7f, 2500.f);
        if (You && FVector::Dist2D(Hit, At) < 66.f && FMath::Abs(You->GetFeetLocation().Z - Hit.Z) < 130.f)
        {
            Give(You->GetPawnViewLocation(), (At - Me).GetSafeNormal2D(), SlapDamage, 180.f);
        }
        else if (You && FVector::Dist2D(Hit, At) < 260.f)
        {
            You->AddViewKick(2.4f);         // that was meant for you
        }
    }
    if (Slapping != INDEX_NONE && Now > NextSlap - 0.25f) Slapping = INDEX_NONE;

    switch (Mood)
    {
    case EAHTableMood::Table:
    {
        Go(FVector::ZeroVector, 0.f, Dt);
        const AAHRoutine* Hours = AAHRoutine::Get(this);
        Near = Dist < 300.f ? Near + Dt : FMath::Max(0.f, Near - 0.5f * Dt);
        if (bCanSee && Hours && ((Hours->HasEaten() && Dist < 1500.f) || (Hours->IsNight() && Dist < 700.f))) Still += Dt;
        if (Still > 1.6f || Near > 6.f) GetUp();
        break;
    }
    case EAHTableMood::Rising:
        Go(FVector::ZeroVector, 0.f, Dt);
        if (T > 1.5f && !bRanInto)
        {
            bRanInto = true;
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Choir_Scream"), 1), Me + FVector(0.f, 0.f, 60.f), 1.f, 0.72f, 6000.f);
            AEnemy::ReportNoise(this, Me, 3500.f, this);
        }
        if (You) FaceTo(At, Dt, 60.f);
        if (T > MoodFor)
        {
            NextRun = Now + 3.f;
            SetMood(EAHTableMood::Coming, 0.f);
        }
        break;
    case EAHTableMood::Coming:
    {
        if (!bCanSee)
        {
            // it can't get out. It waits by the way you went
            const FVector Door(FMath::Clamp(At.X, RoomMiddle.X - RoomHalf.X, RoomMiddle.X + RoomHalf.X), FMath::Clamp(At.Y, RoomMiddle.Y - RoomHalf.Y, RoomMiddle.Y + RoomHalf.Y), Me.Z);
            FaceTo(At, Dt, 70.f);
            Go((Door - Me).GetSafeNormal2D(), FVector::Dist2D(Door, Me) > 120.f ? WalkSpeed * 0.7f : 0.f, Dt);
            break;
        }
        FaceTo(At, Dt, 105.f * Fast);
        const float Reach = Half ? 205.f : 250.f;
        const FVector Way = (At - Me).GetSafeNormal2D();
        Go(Way, Dist > Reach * 0.72f ? WalkSpeed * Fast * FMath::GetMappedRangeValueClamped(FVector2f(200.f, 600.f), FVector2f(0.75f, 1.25f), Dist) : 0.f, Dt);
        if (Dist < Reach && Now > NextSlap && Slapping == INDEX_NONE)
        {
            // whichever arm's nearest you
            float Best = 1.e9f;
            for (int32 i = 0; i < Arms.Num(); ++i)
            {
                if (Half && (Half > 0) != (i < 5)) continue;
                const float D = static_cast<float>(FVector::DistSquared2D(Arms[i].At, At));
                if (D < Best) { Best = D; Slapping = i; }
            }
            if (Slapping != INDEX_NONE)
            {
                SlapAt = You->GetFeetLocation() + You->GetVelocity() * 0.22f;
                Arms[Slapping].From = Arms[Slapping].At;
                bSlapped = false;
                NextSlap = Now + 1.25f / Fast;
                LastAttackTime = static_cast<float>(GetWorld()->GetTimeSeconds());
                AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Melee_Whoosh"), 2), Arms[Slapping].At, 0.9f, 0.6f, 1800.f);
            }
        }
        if (Dist > 430.f && Now > NextRun && FVector::DotProduct(GetActorForwardVector(), Way) > 0.9f)
        {
            SetMood(EAHTableMood::Bracing, Half ? 0.65f : 0.95f);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Choir_Hunt"), 2), Me + FVector(0.f, 0.f, 60.f), 1.f, 0.75f, 5000.f);
        }
        break;
    }
    case EAHTableMood::Bracing:
        Go(FVector::ZeroVector, 0.f, Dt);
        if (You && T < MoodFor * 0.75f) FaceTo(At, Dt, 120.f);
        if (T > MoodFor)
        {
            RunWay = GetActorForwardVector().GetSafeNormal2D();
            SetMood(EAHTableMood::Running, 2.4f);
        }
        break;
    case EAHTableMood::Running:
    {
        Go(RunWay, RunSpeed * (Half ? 0.85f : 1.f), Dt);
        if (You && !bRanInto && Dist < (Half ? 120.f : 165.f) && FMath::Abs(At.Z - Me.Z) < 190.f)
        {
            bRanInto = true;
            Give(You->GetPawnViewLocation() - FVector(0.f, 0.f, 30.f), RunWay, RunDamage * (Half ? 0.7f : 1.f), 260.f, true);
            You->Trip(1.1f);
            You->AddActorWorldOffset((RunWay * 0.6f + FVector::CrossProduct(FVector::UpVector, RunWay) * (FMath::RandBool() ? 1.f : -1.f)) * 90.f, true);
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, At, 1.f, 2500.f);
        }
        FHitResult Wall;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(TableWall), false, this);
        const FVector Chest(Me.X, Me.Y, FloorZ + 150.f);
        const bool bWall = GetWorld()->LineTraceSingleByObjectType(Wall, Chest, Chest + RunWay * (Half ? 150.f : 185.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params)
            || !InRoom(Me + RunWay * 60.f, 40.f);
        const bool bStuck = T > 0.5f && GetVelocity().Size2D() < 90.f;
        if (bWall || bStuck)
        {
            const FVector Where = bWall && Wall.bBlockingHit ? FVector(Wall.ImpactPoint) : Me + RunWay * 150.f;
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Door_Slam"), 1), Where, 1.f, 0.6f, 6000.f);
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Break, Where, 1.f, 3500.f);
            AEnemy::ReportNoise(this, Where, 3000.f, this);
            Knock = -RunWay * 26.f;
            Flinch = 1.f;
            SetMood(EAHTableMood::Reeling, Half ? 1.8f : 2.8f);
            NextRun = Now + (Half ? 5.f : 7.5f);
        }
        else if (T > MoodFor)
        {
            SetMood(EAHTableMood::Coming, 0.f);
            NextRun = Now + 4.f;
        }
        break;
    }
    case EAHTableMood::Reeling:
        Go(FVector::ZeroVector, 0.f, Dt);
        if (T > MoodFor)
        {
            NextRun = FMath::Max(NextRun, Now + 2.5f);
            SetMood(EAHTableMood::Coming, 0.f);
        }
        break;
    case EAHTableMood::Parting:
        Go(FVector::ZeroVector, 0.f, Dt);
        if (Now > NextMark)
        {
            NextMark = Now + 0.16f;
            const FVector Seam = Me + GetActorForwardVector() * FMath::FRandRange(-70.f, 120.f) + FVector(0.f, 0.f, 95.f);
            if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(Seam, FVector(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-90.f, 90.f), 140.f), 14, 1.f);
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, Seam, 0.8f, 3000.f);
        }
        if (T > MoodFor)
        {
            // and now there are two of them
            const FVector Out = -GetActorRightVector();         // its left
            FTransform There(FRotator(0.f, (-Out).Rotation().Yaw, 0.f), Me - Out * 95.f);
            AAHTable* Other = GetWorld()->SpawnActorDeferred<AAHTable>(GetClass(), There, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            if (Other)
            {
                Other->Half = -1;
                Other->RoomMiddle = RoomMiddle;
                Other->RoomHalf = RoomHalf;
                UGameplayStatics::FinishSpawningActor(Other, There);
            }
            Half = 1;
            Health = HalfHealth;
            Meshes[1]->SetVisibility(false);
            for (int32 i = 0; i < 20; ++i)
            {
                if (!(i < 8 ? (i % 4) >= 2 : i < 10 ? i == 8 : i < 15)) Hits[i]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            }
            SetActorLocationAndRotation(Me + Out * 95.f, FRotator(0.f, Out.Rotation().Yaw, 0.f), true);
            FacingYaw = static_cast<float>(GetActorRotation().Yaw);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Q_Rip"), 2), Me, 1.f, 0.7f, 5000.f);
            SetMood(EAHTableMood::Reeling, 1.9f);
            if (You) You->Suggest(TEXT("Both halves are still hungry"), 4.f);
        }
        break;
    case EAHTableMood::Finished:
        Go(FVector::ZeroVector, 0.f, Dt);
        break;
    }
}

float AAHTable::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    FVector Dir = PlayerPawn ? (GetActorLocation() - PlayerPawn->GetActorLocation()).GetSafeNormal() : FVector::ForwardVector, Point = GetActorLocation() + FVector(0.f, 0.f, 60.f);
    int32 Which = INDEX_NONE;
    if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
    {
        const FPointDamageEvent& P = static_cast<const FPointDamageEvent&>(DamageEvent);
        Point = P.HitInfo.ImpactPoint;
        Dir = FVector(P.ShotDirection).GetSafeNormal(UE_SMALL_NUMBER, Dir);
        for (int32 i = 0; i < Hits.Num(); ++i) if (P.HitInfo.GetComponent() == Hits[i]) Which = i;
    }
    const bool bHead = Which >= 0 && Which < 8;
    if (UAHFxComponent* Fx = AHLimbs::Fx(this)) Fx->Blood(Point - Dir * 2.f, -Dir * 110.f + FVector(0.f, 0.f, 40.f), bHead ? 12 : 6, bHead ? 1.f : 0.6f);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, Point, 0.7f, 2200.f);
    if (Mood == EAHTableMood::Finished || Mood == EAHTableMood::Parting)
    {
        return 0.f;
    }
    if (Mood == EAHTableMood::Table) GetUp();
    LastHitTime = static_cast<float>(GetWorld()->GetTimeSeconds());
    const float Real = DamageAmount * (bHead ? 2.1f : Which >= 10 ? 0.5f : 0.8f) * (Mood == EAHTableMood::Reeling ? 1.7f : 1.f);
    Health -= Real;
    Knock += Dir * FMath::Clamp(DamageAmount * 0.12f, 0.5f, 6.f);
    Flinch = FMath::Max(Flinch, bHead ? 0.55f : 0.25f);
    if (bHead)
    {
        HeadHurt[Which] = 1.f;
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Choir_Gasp"), 2), Point, 0.9f, FMath::FRandRange(0.8f, 1.2f), 2500.f);
    }
    if (Half == 0 && Health < WholeHealth * 0.45f)
    {
        Part();
    }
    else if (Half != 0 && Health <= 0.f)
    {
        SetMood(EAHTableMood::Finished, 0.f);
        Slapping = INDEX_NONE;
        GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Choir_End"), 1), GetActorLocation(), 1.f, 0.8f, 5000.f);
    }
    return Real;
}

void AAHTable::Voices(float Dt)
{
    if (Clock < NextVoice || Mood == EAHTableMood::Finished)
    {
        return;
    }
    const bool bAsleep = Mood == EAHTableMood::Table;
    NextVoice = Clock + (bAsleep ? FMath::FRandRange(6.f, 13.f) : FMath::FRandRange(0.8f, 2.4f));
    const int32 i = FMath::RandHelper(8);
    if (Half && (Half > 0) != ((i % 4) >= 2)) return;
    AHRealism::PlayAt(this, AHRealism::RandomVariant(bAsleep || FMath::FRand() < 0.6f ? TEXT("SW_Choir_Gasp") : TEXT("SW_Choir_Hold"), 2), Hits[i]->GetComponentLocation(),
        bAsleep ? 0.22f : 0.7f, FMath::FRandRange(0.65f, 1.25f), bAsleep ? 900.f : 2600.f);
}

void AAHTable::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (DeltaTime <= 0.f)
    {
        return;
    }
    const float Dt = FMath::Min(DeltaTime, 0.05f);
    Clock += Dt;
    const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    const bool bFar = Player && FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()) > 4500.f;
    SetActorHiddenInGame(bFar);
    if (bFar)
    {
        return;
    }
    Think(Dt);
    Voices(Dt);
    if (bReady) Animate(Dt);
}

// ------------------------------------------------------------------ how it moves

void AAHTable::Walk(float Dt, const FTransform& T, const FVector& Vel)
{
    const float V = static_cast<float>(Vel.Size2D());
    const FVector Way = V > 10.f ? Vel.GetSafeNormal2D() : FVector::ZeroVector;
    const float Seconds = FMath::Clamp(0.36f - V * 0.00034f, 0.11f, 0.36f), Slack = FMath::GetMappedRangeValueClamped(FVector2f(0.f, 700.f), FVector2f(17.f, 46.f), V);
    const int32 AtOnce = Half ? 2 : V > 450.f ? 5 : 4;
    TArray<TPair<float, int32>> Late;
    int32 Going = 0;
    for (int32 i = 0; i < Arms.Num(); ++i)
    {
        FAHChoirLeg& One = Arms[i];
        if (i == Slapping || (Half && (Half > 0) != (i < 5))) continue;
        const FVector HomeW = T.TransformPosition(One.Home);
        if (One.At.IsZero())
        {
            One.At = One.From = One.To = FVector(HomeW.X, HomeW.Y, FloorAt(FVector(HomeW.X, HomeW.Y, FloorZ + 120.f)) + One.Home.Z);
            One.Phase = 1.f;
        }
        if (One.Phase < 1.f)
        {
            ++Going;
            One.Phase = FMath::Min(1.f, One.Phase + Dt / One.Seconds);
            const float A = One.Phase * One.Phase * (3.f - 2.f * One.Phase);
            One.At = FMath::Lerp(One.From, One.To, A) + FVector(0.f, 0.f, One.Lift * FMath::Sin(PI * FMath::Pow(One.Phase, 0.8f)));
            if (One.Phase >= 1.f)
            {
                One.At = One.To;
                AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Choir_Hand"), 5), One.At, FMath::GetMappedRangeValueClamped(FVector2f(0.f, 600.f), FVector2f(0.35f, 1.f), V), FMath::FRandRange(0.7f, 0.9f), 2800.f);
            }
            continue;
        }
        const float Off = static_cast<float>(FVector::Dist2D(One.At, HomeW)), Behind = static_cast<float>(-FVector::DotProduct(One.At - HomeW, Way));
        if (Off > 330.f)
        {
            One.At = FVector::ZeroVector;           // moved, not walked: put it down again next time
            continue;
        }
        if (Off > (V > 10.f ? (Behind > 0.f ? Slack : Slack * 1.6f) : 11.f)) Late.Add({ Off, i });
    }
    Late.Sort([](const TPair<float, int32>& X, const TPair<float, int32>& Y) { return X.Key > Y.Key; });
    for (const TPair<float, int32>& Next : Late)
    {
        if (Going >= AtOnce) break;
        ++Going;
        FAHChoirLeg& One = Arms[Next.Value];
        FVector To = T.TransformPosition(One.Home) + Vel * Seconds + Way * Slack * 0.9f;
        // whatever's there: the floor, a chair, somebody's plate
        To.Z = FloorAt(FVector(To.X, To.Y, FloorZ + 125.f)) + One.Home.Z;
        One.From = One.At;
        One.To = To;
        One.Phase = 0.f;
        One.Seconds = Seconds * FMath::FRandRange(0.9f, 1.15f);
        One.Lift = FMath::GetMappedRangeValueClamped(FVector2f(0.f, 600.f), FVector2f(17.f, 34.f), V) + FMath::Max(0.f, 0.4f * FMath::Abs(static_cast<float>(One.To.Z - One.From.Z)));
    }
}

void AAHTable::PlaceArms(const FTransform& T)
{
    FAHChoirBody& B = Bodies[0];
    for (const FAHChoirLeg& One : Arms)
    {
        const FVector Hip = B.P[One.A], RA = B.Rest[One.B] - B.Rest[One.A], RB = B.Rest[One.C] - B.Rest[One.B], RWhole = B.Rest[One.C] - B.Rest[One.A];
        float L1 = static_cast<float>(RA.Size()), L2 = static_cast<float>(RB.Size());
        FVector To = T.InverseTransformPosition(One.At) - Hip;
        const float D = FMath::Clamp(static_cast<float>(To.Size()), FMath::Abs(L1 - L2) + 3.f, (L1 + L2) * 1.2f);
        const float Stretch = FMath::Max(1.f, D / (L1 + L2 - 0.6f));           // they give a little. They've had to
        L1 *= Stretch;
        L2 *= Stretch;
        To = To.GetSafeNormal(UE_SMALL_NUMBER, -FVector::UpVector);
        const FVector RDir = RWhole.GetSafeNormal();
        const FVector RPole = (RA - RDir * FVector::DotProduct(RA, RDir)).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
        const FVector Turned = B.Q[B.Up[One.A]].RotateVector(RPole) + FVector(0.f, 0.f, 0.35f);
        const FVector Bend = (Turned - To * FVector::DotProduct(Turned, To)).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
        const float Cos = FMath::Clamp((L1 * L1 + D * D - L2 * L2) / (2.f * L1 * D), -1.f, 1.f);
        const FVector Knee = Hip + To * (L1 * Cos) + Bend * (L1 * FMath::Sqrt(1.f - Cos * Cos)), End = Hip + To * D;
        B.Put(One.A, TableSwivel(RA, RPole, Knee - Hip, Bend), Hip);
        B.Put(One.B, TableSwivel(RB, RPole, End - Knee, Bend), Knee);
        B.Put(One.C, One.Phase < 1.f ? FQuat::Slerp(FQuat::Identity, B.SetQ[One.B], 0.4f * FMath::Sin(PI * One.Phase)) : FQuat::Identity, End);
    }
}

void AAHTable::Animate(float Dt)
{
    FAHChoirBody& B = Bodies[0];
    const FVector Me = GetActorLocation();
    const FVector Vel(GetVelocity().X, GetVelocity().Y, 0.f);
    const float V = static_cast<float>(Vel.Size()), T = MoodTime();
    Lag = FMath::VInterpTo(Lag, Vel, Dt, 3.5f);
    Knock = FMath::VInterpTo(Knock, FVector::ZeroVector, Dt, 4.f);
    Flinch = FMath::FInterpTo(Flinch, 0.f, Dt, 2.f);
    FacingYaw += FMath::FindDeltaAngleDegrees(FacingYaw, static_cast<float>(GetActorRotation().Yaw)) * FMath::Min(1.f, Dt * 8.f);
    const bool bDead01 = Mood == EAHTableMood::Finished;
    const float WantUp = Mood == EAHTableMood::Table ? 0.f : Mood == EAHTableMood::Rising ? TableEase(0.5f, 2.f, T) : 1.f;
    Up01 = Mood == EAHTableMood::Rising ? FMath::Max(Up01, WantUp) : FMath::FInterpTo(Up01, WantUp, Dt, 3.f);

    // what it's standing on: the middle of its hands
    float Sum = 0.f;
    int32 N = 0;
    for (int32 i = 0; i < Arms.Num(); ++i)
    {
        if (Arms[i].At.IsZero() || i == Slapping || (Half && (Half > 0) != (i < 5))) continue;
        Sum += static_cast<float>((Arms[i].Phase < 1.f ? Arms[i].To.Z : Arms[i].At.Z) - Arms[i].Home.Z);
        ++N;
    }
    FloorZ = FMath::FInterpTo(FloorZ, N ? Sum / N : static_cast<float>(Me.Z) - TableHalfTall, Dt, 7.f);

    // whole: heads first. Half: arms first, and the torn edge drags behind
    const float Yaw = Half == 0 ? FacingYaw - 90.f : Half > 0 ? FacingYaw : FacingYaw + 180.f;
    const FQuat Faces = FRotator(0.f, Yaw, 0.f).Quaternion();
    const float Aside = Half == 0 ? 0.f : 105.f * static_cast<float>(Half);
    const FVector Ground = FVector(Me.X, Me.Y, FloorZ) - Faces.RotateVector(FVector(Aside, 0.f, 0.f)) + FVector(Knock.X, Knock.Y, 0.f);
    const FTransform W(Faces, Ground);
    for (UPoseableMeshComponent* M : Meshes) M->SetWorldTransform(W);

    if (!bDead01) Walk(Dt, W, Vel);
    const FVector LV = Faces.UnrotateVector(Lag);

    if (Slapping != INDEX_NONE)
    {
        FAHChoirLeg& One = Arms[Slapping];
        const float S = 1.f - (NextSlap - Clock) / (1.25f / (Half ? 1.25f : 1.f));       // 0..1
        const FVector High = FMath::Lerp(One.From, SlapAt, 0.45f) + FVector(0.f, 0.f, 175.f), Down = SlapAt + FVector(0.f, 0.f, One.Home.Z);
        One.At = S < 0.32f ? FMath::Lerp(One.From, High, TableEase(0.f, 0.32f, S)) : FMath::Lerp(High, Down, FMath::Pow(FMath::Clamp((S - 0.32f) / 0.11f, 0.f, 1.f), 1.6f));
        One.To = One.At;
        One.Phase = 1.f;
    }

    // ---- the body
    B.Begin();
    const float Breath = FMath::Sin(Clock * (Mood == EAHTableMood::Table ? 0.9f : 2.1f) + Seed);
    float Lift = -TableLow * (1.f - Up01) - 11.f * Up01 + (Mood == EAHTableMood::Table ? 0.7f : 2.2f) * Breath;
    float Pitch = FMath::Clamp(static_cast<float>(LV.Y) * 0.010f, -6.f, 6.f), Roll = 1.6f * TableDrift(Clock * 1.3f, Seed) * Up01;
    float Arch = 1.5f * Breath * Up01;
    if (V > 40.f) Lift += 3.5f * FMath::Sin(Clock * (6.f + V * 0.012f));
    if (Mood == EAHTableMood::Rising) { const float S = FMath::Sin(PI * TableEase(1.2f, 2.6f, T)); Lift += 30.f * S; Pitch -= 13.f * S; }
    if (Mood == EAHTableMood::Bracing) { const float S = TableEase(0.f, MoodFor * 0.7f, T); Lift -= 24.f * S; Pitch += 7.f * S; Roll += 1.2f * FMath::Sin(Clock * 34.f) * S; }
    if (Mood == EAHTableMood::Running) { Lift -= 12.f; Pitch += 5.f; }
    if (Mood == EAHTableMood::Reeling) { const float S = 1.f - TableEase(MoodFor * 0.7f, MoodFor, T); Lift -= 30.f * S; Roll += 5.f * S * TableDrift(Clock * 3.f, Seed + 3.f); }
    if (Mood == EAHTableMood::Parting) { const float S = TableEase(0.f, MoodFor, T); Arch += 24.f * S; Lift += 24.f * FMath::Sin(PI * S); Roll += 2.5f * S * FMath::Sin(Clock * 41.f); }
    Lift -= 8.f * Flinch;
    const float Fall = bDead01 ? TableEase(0.f, 1.5f, T) : 0.f;
    Lift = FMath::Lerp(Lift, Half ? -48.f : -72.f, Fall);

    const int32 Root = 0;
    FQuat Whole = TableTurn(FVector::XAxisVector, -Pitch) * TableTurn(FVector::YAxisVector, Roll);
    FVector Shift(0.f, 0.f, Lift);
    if (Half)
    {
        // its good side's up on its arms, and the rest of it hangs off that
        const float Lean = FMath::Lerp(31.f + 3.f * TableDrift(Clock * 2.f, Seed), 38.f, Fall) * static_cast<float>(Half);
        const FQuat Lie = TableTurn(FVector::YAxisVector, -Lean);
        const FVector Pivot(140.f * static_cast<float>(Half), 0.f, 92.f), Middle = B.Rest[Root];
        Whole = Lie * Whole;
        Shift += Pivot + Lie.RotateVector(Middle - Pivot) - Middle;
    }
    B.Turn(Root, Whole);
    B.Move(Root, Shift);
    B.Turn(Side[0], TableTurn(FVector::YAxisVector, Arch));
    B.Turn(Side[1], TableTurn(FVector::YAxisVector, -Arch));
    for (int32 i = 0; i < 2; ++i)
    {
        if (Loop[i] != INDEX_NONE) B.Turn(Loop[i], TableTurn(FVector::XAxisVector, 7.f * TableDrift(Clock * 1.7f, 9.f + i) + FMath::Clamp(static_cast<float>(-LV.Y) * 0.03f, -16.f, 16.f)));
    }

    // ---- the heads: they hang, they swing, and they'd all like to see you
    const AMyFPSPawn* You = TableGuest(this);
    const FVector Eye = You ? W.InverseTransformPosition(You->GetPawnViewLocation()) : FVector(0.f, 400.f, 100.f);
    for (int32 i = 0; i < 8; ++i)
    {
        HeadHurt[i] = FMath::FInterpTo(HeadHurt[i], 0.f, Dt, 1.6f);
        if (Neck[i] == INDEX_NONE || Head[i] == INDEX_NONE) continue;
        const float Awake = Up01 * (1.f - Fall), S = Seed + 4.f * i;
        const FQuat Swing = TableTurn(FVector::XAxisVector, FMath::Clamp(static_cast<float>(-LV.Y) * 0.045f, -26.f, 26.f) + 5.f * Awake * TableDrift(Clock * 1.9f, S))
            * TableTurn(FVector::YAxisVector, FMath::Clamp(static_cast<float>(LV.X) * 0.045f, -26.f, 26.f) + 5.f * Awake * TableDrift(Clock * 1.6f, S + 1.f));
        // the body's lean isn't theirs: they hang straight down
        B.Turn(Neck[i], FQuat::Slerp(FQuat::Identity, Whole.Inverse(), Half ? 0.9f : 0.6f) * Swing);
        const FVector To = (Eye - B.Rest[Head[i]]).GetSafeNormal(UE_SMALL_NUMBER, FVector::YAxisVector);
        const float YawTo = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(-To.X), static_cast<float>(To.Y))), -65.f, 65.f), Raise = FMath::Clamp(FMath::RadiansToDegrees(FMath::Asin(static_cast<float>(To.Z))), -10.f, 38.f);
        const float Shake = HeadHurt[i] * 24.f * FMath::Sin(Clock * 37.f + i) + (Mood == EAHTableMood::Bracing || Mood == EAHTableMood::Parting ? 9.f * FMath::Sin(Clock * (29.f + i) + S) : 0.f);
        B.Turn(Head[i], TableTurn(FVector::ZAxisVector, YawTo * 0.85f * Awake + Shake) * TableTurn(FVector::XAxisVector, Raise * Awake + 6.f * Awake * TableDrift(Clock * 2.7f, S + 2.f)));
    }
    B.Solve();
    if (bDead01)
    {
        for (FAHChoirLeg& One : Arms)
        {
            // the arms go out from under it
            if (One.At.IsZero()) continue;
            const FVector Out = (One.At - Ground).GetSafeNormal2D();
            One.At += Out * 26.f * Dt * (1.f - Fall);
            One.At.Z = FMath::FInterpTo(static_cast<float>(One.At.Z), FloorZ + 7.f, Dt, 4.f);
        }
    }
    PlaceArms(W);
    B.Solve();
    B.Apply();
    if (Half <= 0)
    {
        Bodies[1].P = B.P;
        Bodies[1].Q = B.Q;
        Bodies[1].Size = B.Size;
        Bodies[1].Apply();
    }

    // ---- where it can be hit
    for (int32 i = 0; i < 8; ++i) if (Head[i] != INDEX_NONE) Hits[i]->SetWorldLocation(W.TransformPosition(B.P[Head[i]] + B.Q[Head[i]].RotateVector(FVector(0.f, 6.f, -21.f))));
    for (int32 i = 0; i < 2; ++i) if (Side[i] != INDEX_NONE) Hits[8 + i]->SetWorldLocation(W.TransformPosition(B.P[Side[i]] + B.Q[Side[i]].RotateVector(FVector(i ? -25.f : 25.f, 0.f, 0.f))));
    for (int32 i = 0; i < 10; ++i) Hits[10 + i]->SetWorldLocation(W.TransformPosition((B.P[Arms[i].B] + B.P[Arms[i].C]) * 0.5f));

    const float WantTorn = Half ? 1.f : Mood == EAHTableMood::Parting ? FMath::Max(TornNow, TableEase(0.f, MoodFor * 0.8f, T)) : 0.35f * FMath::Clamp(1.f - Health / WholeHealth, 0.f, 1.f);
    if (FMath::Abs(WantTorn - TornNow) > 0.004f || Half)
    {
        TornNow = WantTorn;
        for (UMaterialInstanceDynamic* Look : Looks) if (Look) Look->SetScalarParameterValue(TEXT("Torn"), TornNow);
    }
}
