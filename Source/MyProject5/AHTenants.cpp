// AHTenants.cpp

#include "AHTenants.h"
#include "AHDoor.h"
#include "AHMetaHumanBodyComponent.h"
#include "AHQuarters.h"
#include "BodycamTorchComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "MeleeWeapon.h"
#include "Misc/PackageName.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"

namespace AHTenantsLocal
{
    const FName TagGlass(TEXT("Glass"));
    constexpr float TenantFar = 5200.f;       // beyond this nobody's drawn

    UStaticMesh* TenantMesh(const TCHAR* Folder, const TCHAR* Name)
    {
        const FString Package = FString(TEXT("/Game/AnomalyHunter/")) + Folder + Name;
        return FPackageName::DoesPackageExist(Package) ? LoadObject<UStaticMesh>(nullptr, *(Package + TEXT(".") + Name)) : nullptr;
    }

    AMyFPSPawn* TenantYou(const UObject* Context)
    {
        AMyFPSPawn* Player = Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(Context, 0));
        return Player && !Player->IsDead() ? Player : nullptr;
    }

    bool TenantSeen(const AActor* Of, const AMyFPSPawn* Player, const FVector& Where, float Degrees, const AActor* Through)
    {
        if (!Player)
        {
            return false;
        }
        const FVector Eye = Player->GetPawnViewLocation();
        if (FVector::DotProduct(Player->GetViewRotation().Vector(), (Where - Eye).GetSafeNormal()) < FMath::Cos(FMath::DegreesToRadians(Degrees)))
        {
            return false;
        }
        FCollisionQueryParams Params(SCENE_QUERY_STAT(TenantSeen), false, Of);
        Params.AddIgnoredActor(Player);
        if (Through) Params.AddIgnoredActor(Through);
        AEnemy::SeePastCapsules(Of->GetWorld(), Params);
        FHitResult Hit;
        return !Of->GetWorld()->LineTraceSingleByChannel(Hit, Eye, Where, ECC_Visibility, Params);
    }

    float TenantEase(float T)
    {
        T = FMath::Clamp(T, 0.f, 1.f);
        return T * T * (3.f - 2.f * T);
    }

    // ah.Tenant lodger | drowned | paper | hat | knock
    FAutoConsoleCommandWithWorldAndArgs CmdTenant(TEXT("ah.Tenant"), TEXT("The quarters: lodger (comes out), hat (turns up), knock (three times), paper (starts asking)"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            const FString What = Args.Num() ? Args[0].ToLower() : FString();
            if (What == TEXT("lodger"))
            {
                for (TActorIterator<AAHLodger> It(World); It; ++It) It->ComeOut();
            }
            else if (What == TEXT("hat"))
            {
                for (TActorIterator<AAHHatMan> It(World); It; ++It) It->Appear();
            }
            else if (What == TEXT("knock"))
            {
                AAHKnocker::Warn(World, 3);
            }
        }));
}
using namespace AHTenantsLocal;

// ------------------------------------------------------------------ what they have in common

AAHTenant::AAHTenant()
{
    HearingScale = 1.2f;
}

void AAHTenant::PostInitializeComponents()
{
    if (HumanBody && !Wearing.IsEmpty())
    {
        const FString Path = TEXT("/Game/AnomalyHunter/Characters/") + Folder + Wearing;
        HumanBody->OtherBody = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(Path + TEXT(".") + FPackageName::GetShortName(Path)));
    }
    if (!Wearing.IsEmpty())
    {
        // whose body it is says whose walk it has (AHMoves.cpp)
        FString Name = Wearing;
        Name.RemoveFromStart(TEXT("The_"));
        Name.RemoveFromStart(TEXT("A_"));
        MovesLike = Name.StartsWith(TEXT("Looker")) ? FName(TEXT("Looker")) : Name.StartsWith(TEXT("Visitor")) ? FName(TEXT("Visitor")) : FName(*Name);
    }
    Super::PostInitializeComponents();
}

AMyFPSPawn* AAHTenant::You() const { return TenantYou(this); }
float AAHTenant::Clock() const { return static_cast<float>(GetWorld()->GetTimeSeconds()); }

bool AAHTenant::IsSeen(const FVector& Where, float Degrees, const AActor* Through) const
{
    return TenantSeen(this, You(), Where, Degrees, Through);
}

void AAHTenant::Fold(const FVector& Size)
{
    if (USkeletalMeshComponent* Skel = GetMesh()) Skel->SetRelativeScale3D(Size);
}

void AAHTenant::PutAway(bool bAway, bool bHide)
{
    SetActorHiddenInGame(bAway && bHide);
    SetActorEnableCollision(!bAway);
    SetTestMode(false, bAway);
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->StopMovementImmediately();
        if (bAway) Move->DisableMovement();
        else Move->SetMovementMode(MOVE_Walking);
    }
}

void AAHTenant::Pace(float Speed)
{
    MoveSpeed = BaseMoveSpeed = Speed;
}

void AAHTenant::Hunt(float Burst)
{
    if (const AMyFPSPawn* Player = You())
    {
        LastSeenPlayerLocation = Player->GetActorLocation();
        LastSeenTime = Clock();
    }
    Awareness = 1.f;
    ChargeUntil = FMath::Max(ChargeUntil, Clock() + Burst);
    if (State != EAIState::Attack) SwitchState(EAIState::Chase);
}

void AAHTenant::Say(const TCHAR* Sound, const FString& Line, float Seconds, const FVector& Where, float Volume)
{
    AHRealism::PlayAt(this, AHRealism::RandomVariant(Sound, 2), Where, Volume, FMath::FRandRange(0.98f, 1.02f), 1500.f);
    if (AMyFPSPawn* Player = You())
    {
        if (!Line.IsEmpty()) Player->Hear(Line, Seconds);
    }
}

// ------------------------------------------------------------------ the wardrobes

AAHWardrobe::AAHWardrobe()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    InteractRange = 185.f;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    Wood = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wood"));
    Wood->SetupAttachment(RootComponent);
    Wood->SetMobility(EComponentMobility::Movable);
    Wood->SetCollisionProfileName(TEXT("BlockAll"));
}

void AAHWardrobe::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Shut = TenantMesh(TEXT("Quarters/Meshes/"), TEXT("SM_AH_Q_Wardrobe"));
    Open = TenantMesh(TEXT("Quarters/Meshes/"), TEXT("SM_AH_Q_Wardrobe_Ajar"));
    SetAjar(bAjar);
}

void AAHWardrobe::SetAjar(bool bOpen)
{
    bAjar = bOpen;
    if (UStaticMesh* Mesh = bAjar ? Open : Shut) Wood->SetStaticMesh(Mesh);
}

// its front is the way it was modelled: -Y once it's in here
FVector AAHWardrobe::Facing() const { return -GetActorRightVector(); }
FVector AAHWardrobe::Inside() const { return GetActorTransform().TransformPosition(FVector(-9.f, -29.f, 10.f)); }
FVector AAHWardrobe::Outside() const { return GetActorTransform().TransformPosition(FVector(0.f, -112.f, 2.f)); }

bool AAHWardrobe::IsAnybodyUnder() const
{
    for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
    {
        if (It->IsDead() || It->IsHidden() || It->IsHarmless()) continue;
        const FVector P = GetActorTransform().InverseTransformPosition(It->GetActorLocation());
        if (P.Y < -20. && P.Y > -205. && FMath::Abs(P.X) < 66. && FMath::Abs(P.Z - 90.) < 110.) return true;
    }
    return false;
}

void AAHWardrobe::PullOver(AMyFPSPawn* By)
{
    if (Toppling >= 0.f) return;
    Toppling = 0.10f;
    TopplingSpeed = 1.35f;
    Shaking = 0.f;
    SetActorTickEnabled(true);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Amb_Creak"), 2), Inside() + FVector(0.f, 0.f, 120.f), 1.f, 0.8f, 2800.f);
    if (By)
    {
        By->SpendStamina(14.f);
        By->AddArmKick(FVector(-70.f, 0.f, -30.f), FVector(-30.f, 0.f, 0.f));
    }
    if (Who.IsValid() && Who->IsIn(this))
    {
        // with him in it
        AAHLodger* Him = Who.Get();
        Him->HurtThrough(150.f, By ? By->GetController() : nullptr, By);
    }
}

void AAHWardrobe::TickTopple(float DeltaTime)
{
    if (bLanded)
    {
        SetActorTickEnabled(false);
        return;
    }
    // a tall box going over: slowly, and then not slowly
    TopplingSpeed += 7.3f * FMath::Sin(Toppling) * DeltaTime;
    Toppling += TopplingSpeed * DeltaTime;
    AEnemy* Under = nullptr;
    for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
    {
        const FVector P = GetActorTransform().InverseTransformPosition(It->GetActorLocation());
        if (!It->IsDead() && !It->IsHidden() && P.Y < -20. && P.Y > -205. && FMath::Abs(P.X) < 66. && FMath::Abs(P.Z - 90.) < 110.) Under = *It;
    }
    const float Flat = Under ? 1.30f : 1.545f;
    if (Toppling >= Flat)
    {
        Toppling = Flat;
        bLanded = true;
        const FVector At = GetActorTransform().TransformPosition(FVector(0.f, -120.f, 30.f));
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Door_Slam"), 1), At, 1.f, 0.62f, 6000.f);
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Wood"), 3), At, 1.f, 0.5f, 4000.f);
        AEnemy::ReportNoise(this, At, 3200.f, this);
        if (Under)
        {
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Break, At, 1.f, 3000.f);
            FHitResult Hit(Under, Under->GetMesh(), At, FVector::UpVector);
            UGameplayStatics::ApplyPointDamage(Under, 140.f, -FVector::UpVector, Hit, nullptr, this, UDamageType::StaticClass());
            if (!Under->IsDead()) Under->KnockDown(4.5f, Facing() * 60.f);
        }
        if (AMyFPSPawn* Player = TenantYou(this))
        {
            const FVector P = GetActorTransform().InverseTransformPosition(Player->GetActorLocation());
            Player->AddViewKick(FMath::GetMappedRangeValueClamped(FVector2f(120.f, 700.f), FVector2f(7.f, 1.f), static_cast<float>(FVector::Dist(Player->GetActorLocation(), At))));
            if (P.Y < -20. && P.Y > -205. && FMath::Abs(P.X) < 60.)
            {
                UGameplayStatics::ApplyDamage(Player, 32.f, nullptr, this, UDamageType::StaticClass());
                Player->Trip(1.4f);
            }
        }
    }
    // over its own front edge
    const FVector Edge(0.f, -27.f, 0.f);
    const FQuat Over(FVector::XAxisVector, Toppling);
    Wood->SetRelativeLocationAndRotation(Edge - Over.RotateVector(Edge), Over);
}

void AAHWardrobe::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (Toppling >= 0.f)
    {
        TickTopple(DeltaTime);
        return;
    }
    Shaking -= DeltaTime;
    if (Shaking <= 0.f)
    {
        Wood->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
        SetActorTickEnabled(false);
        return;
    }
    NextBang -= DeltaTime;
    if (NextBang < 0.f)
    {
        NextBang = FMath::FRandRange(0.28f, 0.75f);
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Wood"), 3), Inside() + FVector(0.f, 0.f, 110.f), 0.9f, FMath::FRandRange(0.55f, 0.75f), 2600.f);
        AEnemy::ReportNoise(this, GetActorLocation(), 1200.f, this);
    }
    const float Hard = 1.f - FMath::Clamp(NextBang / 0.22f, 0.f, 1.f);
    const float T = static_cast<float>(GetWorld()->GetTimeSeconds());
    Wood->SetRelativeLocationAndRotation(FVector(0.f, -1.6f * Hard, 0.f), FRotator(0.f, 0.f, 0.f) + FRotator(0.5f * Hard * FMath::Sin(T * 61.f), 0.9f * Hard * FMath::Sin(T * 47.f), 1.2f * Hard));
}

FString AAHWardrobe::GetPrompt(const AMyFPSPawn* User) const
{
    if (Toppling >= 0.f) return FString();
    if (IsAnybodyUnder()) return TEXT("Pull it over");
    if (bAjar) return TEXT("Shut it");
    return Who.IsValid() && Who->IsIn(this) ? FString(TEXT("Hold it shut")) : FString();
}

void AAHWardrobe::Interact(AMyFPSPawn* User)
{
    if (Toppling >= 0.f) return;
    if (IsAnybodyUnder())
    {
        PullOver(User);
        return;
    }
    if (!bAjar)
    {
        return;
    }
    SetAjar(false);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Door_Close"), 1), Inside() + FVector(0.f, 0.f, 100.f), 0.8f, 1.25f, 1800.f);
    if (Who.IsValid() && Who->IsIn(this))
    {
        Who->ShutIn();
        if (User) User->Suggest(TEXT("It won't hold him. Hit it while it does"), 4.f);
    }
}

float AAHWardrobe::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Wood"), 3), Inside() + FVector(0.f, 0.f, 110.f), 0.8f, 0.9f, 2000.f);
    if (Who.IsValid() && Who->IsIn(this))
    {
        Who->HurtThrough(DamageAmount, EventInstigator, DamageCauser);
    }
    return DamageAmount;
}

// ------------------------------------------------------------------ the lodger

AAHLodger::AAHLodger()
{
    Wearing = TEXT("The_Lodger");
    MaxHealth = 170.f;
    MoveSpeed = 410.f;
    AttackRange += 30.f;
    ScreamTime = 0.45f;
    ScreamSound = TEXT("SW_Gaunt_Screech");
    ScreamPitch = 0.8f;
    PatrolRadius = 600.f;
}

void AAHLodger::BeginPlay()
{
    Super::BeginPlay();
    for (TActorIterator<AAHWardrobe> It(GetWorld()); It; ++It) Rooms.Add(*It);
    AAHWardrobe* First = nullptr;
    for (const TWeakObjectPtr<AAHWardrobe>& Each : Rooms)
    {
        if (Each->IsAjar() && (!First || FVector::DistSquared(Each->GetActorLocation(), GetActorLocation()) < FVector::DistSquared(First->GetActorLocation(), GetActorLocation()))) First = Each.Get();
    }
    if (!First && Rooms.Num()) First = Rooms[0].Get();
    if (First) MoveTo(First);
    else Stage = EStage::Out;           // nowhere to live
}

void AAHLodger::MoveTo(AAHWardrobe* It)
{
    if (AAHWardrobe* Old = Home.Get())
    {
        Old->Who.Reset();
        Old->SetAjar(false);
    }
    Home = It;
    It->Who = this;
    It->SetAjar(true);
    Stage = EStage::In;
    Since = Moved = Near = Looked = 0.f;
    PutAway(true, false);
    const float Half = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
    SetActorLocationAndRotation(It->Inside() + FVector(0.f, 0.f, Half), It->Facing().Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
    Fold(FVector(0.62f, 0.62f, 0.95f));
    SwitchState(EAIState::Patrol);
    Awareness = 0.f;
}

AAHWardrobe* AAHLodger::Choose(float From, float To, bool bBehind) const
{
    const AMyFPSPawn* Player = You();
    if (!Player)
    {
        return nullptr;
    }
    const FVector Eye = Player->GetPawnViewLocation(), View = Player->GetViewRotation().Vector();
    AAHWardrobe* Best = nullptr;
    float BestScore = TNumericLimits<float>::Max();
    for (const TWeakObjectPtr<AAHWardrobe>& Each : Rooms)
    {
        AAHWardrobe* It = Each.Get();
        if (!It || It == Home.Get() || It->IsDown()) continue;
        const FVector At = It->Inside() + FVector(0.f, 0.f, 100.f);
        const float Dist = FVector::Dist(At, Eye);
        if (Dist < From || Dist > To || IsSeen(It->Outside() + FVector(0.f, 0.f, 110.f), 62.f, It)) continue;
        const float Front = FVector::DotProduct(View, (At - Eye).GetSafeNormal());
        const float Score = Dist + (bBehind ? 500.f * FMath::Max(0.f, Front) : 0.f);
        if (Score < BestScore)
        {
            BestScore = Score;
            Best = It;
        }
    }
    return Best;
}

void AAHLodger::ShutIn()
{
    Stage = EStage::Shut;
    Since = 0.f;
    if (AAHWardrobe* It = Home.Get()) It->Rattle(HoldSeconds);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Gaunt_Growl"), 1), GetActorLocation(), 0.8f, 0.8f, 2000.f);
}

void AAHLodger::HurtThrough(float Amount, AController* By, AActor* With)
{
    // nowhere to go in there
    Amount *= Stage == EStage::Shut ? 2.2f : 1.4f;
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, GetActorLocation(), 0.7f, 1800.f);
    if (Stage == EStage::Shut && Amount < CurrentHealth)
    {
        CurrentHealth -= Amount;
        LastHitTime = Clock();
        return;
    }
    ComeOut();
    ScreamUntil = -1.f;
    UGameplayStatics::ApplyDamage(this, Amount, By, With, UDamageType::StaticClass());
}

void AAHLodger::ComeOut()
{
    AAHWardrobe* It = Home.Get();
    if (Stage == EStage::Out || !It || IsDead())
    {
        return;
    }
    Peeking = -1.f;
    Stage = EStage::Out;
    Since = Lost = 0.f;
    Unfold = 0.f;
    It->Rattle(0.f);
    It->SetAjar(true);
    const float Half = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
    SetActorLocationAndRotation(It->Outside() + FVector(0.f, 0.f, Half), It->Facing().Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
    PutAway(false, false);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Door_Slam"), 1), GetActorLocation(), 1.f, 1.2f, 3500.f);
    bDormantNow = true;
    Wake(true);
    Awareness = 1.f;
}

void AAHLodger::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    AMyFPSPawn* Player = You();
    if (IsDead() || !Player)
    {
        if (IsDead() && Unfold < 1.f) { Unfold = 1.f; Fold(FVector::OneVector); }
        return;
    }
    Since += DeltaTime;
    Moved += DeltaTime;
    AAHWardrobe* It = Home.Get();

    if (Stage == EStage::Out)
    {
        if (Unfold < 1.f)
        {
            Unfold = FMath::Min(1.f, Unfold + DeltaTime / 0.4f);
            const float T = TenantEase(Unfold);
            Fold(FVector(FMath::Lerp(0.62f, 1.f, T), FMath::Lerp(0.62f, 1.f, T), FMath::Lerp(0.95f, 1.f, T)));
        }
        // lost you: home, when nobody's looking
        Lost = State == EAIState::Patrol ? Lost + DeltaTime : 0.f;
        if (Lost > 4.f && Rooms.Num() && BodyState == EAHBodyState::Animated && !IsSeen(GetActorLocation(), 60.f))
        {
            if (AAHWardrobe* To = Choose(500.f, 6000.f, true)) MoveTo(To);
        }
        return;
    }
    if (!It)
    {
        return;
    }
    if (Stage == EStage::Shut)
    {
        if (Since > HoldSeconds) ComeOut();
        return;
    }

    if (Peeking >= 0.f)
    {
        // a hand on the edge of the door, and then a face. He's having a look first
        Peeking += DeltaTime;
        const float A = TenantEase(Peeking / 0.75f), Half = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
        SetActorHiddenInGame(false);
        SetActorLocationAndRotation(FMath::Lerp(It->Inside(), It->Outside(), 0.42f * A) + FVector(0.f, 0.f, Half), (Player->GetActorLocation() - It->Inside()).GetSafeNormal2D().Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
        Fold(FVector(FMath::Lerp(0.62f, 0.8f, A), FMath::Lerp(0.62f, 0.8f, A), 0.95f));
        if (Peeking > 0.95f) ComeOut();
        return;
    }

    // ---- in
    const FVector Gap = It->Inside() + It->Facing() * 45.f + FVector(0.f, 0.f, 125.f);
    const FVector Eye = Player->GetPawnViewLocation();
    const float Dist = FVector::Dist2D(Eye, Gap);
    SetActorHiddenInGame(Dist > 3000.f);
    const bool bNight = AAHRoutine::Get(this) && AAHRoutine::Get(this)->IsNight();
    if (Dist < 330.f && IsSeen(Gap, 180.f, It))
    {
        const float Front = FVector::DotProduct(Player->GetViewRotation().Vector().GetSafeNormal2D(), (Gap - Eye).GetSafeNormal2D());
        Near += DeltaTime;
        if (Front > 0.8f) Looked += DeltaTime;
        if (NextThink < Clock() && Near > 0.8f)
        {
            // he's breathing in there, if you listen
            NextThink = Clock() + FMath::FRandRange(2.4f, 4.f);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Amb_Creak"), 2), Gap, 0.35f, 1.5f, 700.f);
        }
        const bool bTurned = Front < 0.25f && Near > (bNight ? 0.5f : 1.2f);        // you looked, and then you looked away
        if (bTurned || Looked > (bNight ? 2.5f : 5.5f) || Dist < 95.f)
        {
            Peeking = 0.f;
            Awareness = 1.f;
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Amb_Creak"), 2), Gap, 1.f, 1.15f, 2200.f);
        }
        return;
    }
    Near = FMath::Max(0.f, Near - DeltaTime);
    Looked = FMath::Max(0.f, Looked - 0.5f * DeltaTime);
    if (Moved > Restless * (bNight ? 0.6f : 1.f) && Clock() > NextThink)
    {
        NextThink = Clock() + 0.7f;
        if (Dist > 420.f && !IsSeen(Gap, 62.f, It))
        {
            AAHWardrobe* To = Choose(230.f, 1300.f, true);
            const FVector Ear = Player->GetActorLocation();
            if (To && FVector::Dist(To->GetActorLocation(), Ear) < FVector::Dist(It->GetActorLocation(), Ear) - 100.f)
            {
                MoveTo(To);
                AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Amb_Creak"), 2), To->Inside() + FVector(0.f, 0.f, 100.f), 0.7f, 1.2f, 1600.f);
                AAHKnocker::Warn(this, 2);
            }
        }
    }
}

// ------------------------------------------------------------------ the drowned

AAHDrowned::AAHDrowned()
{
    Wearing = TEXT("The_Drowned");
    MaxHealth = 240.f;
    MoveSpeed = 330.f;
    AttackRange += 45.f;
    AttackDamage = 15.f;
    AttackCooldown = 1.7f;
    ScreamTime = 0.f;
    bUseNavMesh = false;
    bUseLighting = false;
    AlertVisionHalfAngle = 180.f;
}

FVector AAHDrowned::InWater(const AAHBaths* Baths, const FVector& Where, float Margin) const
{
    FVector P = Baths->GetActorTransform().InverseTransformPosition(Where);
    P.X = FMath::Clamp(P.X, -Baths->HalfSize.X + Margin, Baths->HalfSize.X - Margin);
    P.Y = FMath::Clamp(P.Y, -Baths->HalfSize.Y + Margin, Baths->HalfSize.Y - Margin);
    return Baths->GetActorTransform().TransformPosition(P);
}

float AAHDrowned::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    // two metres of water in front of her; and nothing holding her up once there isn't
    const AAHBaths* Baths = AAHBaths::Get(this);
    const bool bUnder = Baths && !Baths->IsDry() && Baths->GetSurface() > GetActorLocation().Z + 40.f;
    return Super::TakeDamage(DamageAmount * (bBeached ? 1.9f : bUnder ? 0.35f : 1.f), DamageEvent, EventInstigator, DamageCauser);
}

void AAHDrowned::Rise(float Over, float Deep, float DeltaTime)
{
    // she's as tall as it's deep, so the rest of her has to go somewhere: into the bottom, where it's black
    constexpr float Tall = 236.f;
    Sunk = FMath::FInterpTo(Sunk, FMath::Clamp(Tall - Deep - Over, 0.f, 190.f), DeltaTime, 3.f);
    if (HumanBody) HumanBody->Drop = Sunk;
}

void AAHDrowned::Tick(float DeltaTime)
{
    AMyFPSPawn* Player = You();
    const AAHBaths* Baths = AAHBaths::Get(this);
    const FVector Me = GetActorLocation();
    if (IsDead() || !Player || !Baths || BodyState != EAHBodyState::Animated)
    {
        Super::Tick(DeltaTime);
        return;
    }
    const FVector At = Player->GetActorLocation();
    const float Dist = FVector::Dist2D(Me, At);
    SetActorHiddenInGame(Dist > TenantFar);
    const float Feet = Me.Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const float Deep = Baths->GetSurface() - Feet;

    if (Pull > 0.f)
    {
        // in you come
        Pull -= DeltaTime;
        FVector Way = PullTo - At;
        Way.Z = 0.f;
        Player->AddActorWorldOffset(Way.GetClampedToMaxSize(310.f * WorldPace * DeltaTime), true);
        Player->Hobble(0.2f);
        if (Pull <= 0.f && Baths->IsOver(Player->GetActorLocation()))
        {
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Q_Splash"), 2), Player->GetFeetLocation(), 1.f, 1.f, 3000.f);
        }
    }

    if (!bBeached && Deep < 85.f && Baths->GetActorLocation().Z - Baths->GetSurface() > 110.f)
    {
        bBeached = true;
        AttackDamage *= 0.55f;
        NextFall = Clock() + 2.5f;
        bUseNavMesh = true;
        Pace(DrySpeed);
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Q_Gurgle"), 2), Me, 1.f, 0.9f, 3000.f);
        Player->Suggest(TEXT("She can't stand up without it"), 5.f);
    }
    if (bBeached)
    {
        Rise(0.f, 236.f, DeltaTime);
        SetTestMode(false, false);
        if (Dist < 1500.f && State == EAIState::Patrol) Hunt(0.f);
        Super::Tick(DeltaTime);
        if (Clock() > NextFall && Sunk < 2.f)
        {
            // up, a step or two, and down
            NextFall = Clock() + FMath::FRandRange(5.5f, 8.f);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Flesh"), 2), Me, 0.9f, 0.7f, 2200.f);
            KnockDown(FMath::FRandRange(1.6f, 2.6f), GetActorForwardVector() * 90.f);
        }
        return;
    }

    const bool bYoureIn = Baths->IsOver(At) && Baths->GetSurface() - Player->GetFeetLocation().Z > 25.f;
    NextRipple -= DeltaTime;
    if (bYoureIn)
    {
        Rise(Dist > 420.f ? -30.f : 40.f, Deep, DeltaTime);         // along the bottom, and then she gets up
        Pace(WetSpeed);
        SetTestMode(false, false);
        Hunt(0.f);
        if (NextRipple < 0.f)
        {
            NextRipple = FMath::FRandRange(1.4f, 2.6f);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Q_Gurgle"), 2), Me, 0.75f, FMath::FRandRange(0.7f, 0.9f), 2200.f);
        }
        Super::Tick(DeltaTime);
        return;
    }

    // ---- you're out of it. She'd like you not to be
    SetTestMode(false, true);
    Super::Tick(DeltaTime);
    if (State != EAIState::Patrol) SwitchState(EAIState::Patrol);
    const FVector Edge = InWater(Baths, At, 55.f);
    const float FromEdge = FVector::Dist2D(At, InWater(Baths, At, 0.f));
    float Show = -35.f;
    if (FromEdge < 520.f)
    {
        MoveTowards(Edge, DeltaTime, 25.f, 0.62f);
        const bool bHere = FVector::Dist2D(Me, Edge) < 90.f;
        if (bHere) FacePlayer(DeltaTime);
        Show = bHere ? 22.f : -12.f;        // hair, and then eyes
        if (bHere && FromEdge < Reach && Clock() > NextGrab)
        {
            if (Wind <= 0.f)
            {
                AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Q_Gurgle"), 2), FVector(Edge.X, Edge.Y, Baths->GetSurface()), 1.f, 1.1f, 1400.f);
            }
            Wind += DeltaTime;
            Show = 95.f;                    // up out of it
            if (Wind > 1.05f)
            {
                Wind = 0.f;
                NextGrab = Clock() + 6.f;
                LastAttackTime = Clock();
                Pull = 0.85f;
                PullTo = InWater(Baths, At, 210.f);
                UGameplayStatics::ApplyDamage(Player, 9.f, GetController(), this, UDamageType::StaticClass());
                AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Q_Splash"), 2), Edge, 1.f, 1.f, 3500.f);
                AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, At, 1.f, 1500.f);
            }
        }
        else
        {
            Wind = FMath::Max(0.f, Wind - 2.f * DeltaTime);
        }
    }
    else
    {
        Wind = 0.f;
        if (NextStroll < Clock() || FVector::Dist2D(Me, Stroll) < 80.f)
        {
            NextStroll = Clock() + FMath::FRandRange(8.f, 16.f);
            Stroll = InWater(Baths, Baths->GetActorLocation() + FVector(FMath::FRandRange(-900.f, 500.f), FMath::FRandRange(-600.f, 600.f), 0.f), 120.f);
        }
        MoveTowards(Stroll, DeltaTime, 40.f, 0.3f);
    }
    Rise(Show, Deep, DeltaTime);
}

// ------------------------------------------------------------------ red or blue

AAHPaper::AAHPaper()
{
    PrimaryActorTick.bCanEverTick = false;
    InteractRange = 150.f;
    Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
    RootComponent = Box;
    Box->SetBoxExtent(FVector(9.f, 9.f, 8.f));
    Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Box->SetCollisionResponseToAllChannels(ECR_Ignore);
    Box->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Box->SetCanEverAffectNavigation(false);
}

FString AAHPaper::GetPrompt(const AMyFPSPawn* User) const
{
    const AAHRedBlue* Him = AAHRedBlue::Get(this);
    if (Which == EAHPaperKind::Chain) return TEXT("Pull the chain");
    if (!Him || !Him->IsAsking()) return FString();
    return Which == EAHPaperKind::Red ? TEXT("Take the red paper") : TEXT("Take the blue paper");
}

void AAHPaper::Interact(AMyFPSPawn* User)
{
    AAHRedBlue* Him = AAHRedBlue::Get(this);
    if (Which == EAHPaperKind::Chain)
    {
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Q_Flush"), 1), GetActorLocation(), 0.9f, FMath::FRandRange(0.95f, 1.05f), 2600.f);
        AEnemy::ReportNoise(this, GetActorLocation(), 1100.f, User);
    }
    if (Him && Him->IsAsking()) Him->Answer(Which);
}

AAHRedBlue::AAHRedBlue()
{
    Wearing = TEXT("Red_or_Blue");
    MaxHealth = 130.f;
    MoveSpeed = 370.f;
    ScreamTime = 0.f;
}

AAHRedBlue* AAHRedBlue::Get(const UObject* World)
{
    const UWorld* InWorld = World ? World->GetWorld() : nullptr;
    if (!InWorld)
    {
        return nullptr;
    }
    TActorIterator<AAHRedBlue> It(InWorld);
    return It ? *It : nullptr;
}

void AAHRedBlue::BeginPlay()
{
    Super::BeginPlay();
    PutAway(true, true);
    Go(EStage::Quiet);
}

void AAHRedBlue::Go(EStage New)
{
    Stage = New;
    Since = 0.f;
    bAgain = false;
}

float AAHRedBlue::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    // wet paper: a blade goes straight through, a bullet leaves a hole
    const float Scale = Cast<AMeleeWeapon>(DamageCauser) ? 1.8f : 0.7f;
    return Super::TakeDamage(DamageAmount * Scale, DamageEvent, EventInstigator, DamageCauser);
}

void AAHRedBlue::Answer(EAHPaperKind What)
{
    if (Stage != EStage::Asking)
    {
        return;
    }
    if (What == EAHPaperKind::Chain)
    {
        bSoaked = true;                     // half of him's gone down it
        CurrentHealth *= 0.4f;
        Pace(210.f);
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Gaunt_Screech"), 1), GetActorLocation(), 0.9f, 1.15f, 3000.f);
        Go(EStage::Coming);
        return;
    }
    Took = What;
    NextCut = 1.6f;
    Say(TEXT("SW_Q_Paper_Good"), TEXT("Good choice."), 3.f, GetActorLocation() + FVector(0.f, 0.f, 60.f), 1.f);
    Go(EStage::Paying);
}

void AAHRedBlue::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    AMyFPSPawn* Player = You();
    if (IsDead() || !Player)
    {
        if (IsDead() && Unfold < 1.f) { Unfold = 1.f; Fold(FVector::OneVector); }
        return;
    }
    Since += DeltaTime;
    const FVector Mouth = GetActorLocation() - GetActorForwardVector() * 90.f + FVector(0.f, 0.f, 30.f);
    const FVector Feet = Player->GetFeetLocation();
    switch (Stage)
    {
    case EStage::Quiet:
    {
        bool bIn = false;
        for (const FVector& One : AskIn)
        {
            if (FVector::Dist2D(One, Feet) < 62.f)
            {
                bIn = true;
                Ask = One;
            }
        }
        In = bIn ? In + DeltaTime : 0.f;
        if (In > 1.3f)
        {
            Say(TEXT("SW_Q_Paper_Ask"), TEXT("Red paper... or blue?"), 4.5f, Mouth);
            Go(EStage::Asking);
        }
        break;
    }
    case EStage::Asking:
        if (!bAgain && Since > WaitSeconds * 0.5f)
        {
            bAgain = true;
            Say(TEXT("SW_Q_Paper_Again"), TEXT("Red? Or blue?"), 3.5f, Mouth);
        }
        bLeft = FVector::Dist2D(Ask, Feet) > 130.f;
        if (bLeft || Since > WaitSeconds)
        {
            Say(TEXT("SW_Q_Paper_Neither"), TEXT("Neither, then."), 3.f, Mouth);
            Go(EStage::Coming);
        }
        break;
    case EStage::Paying:
        // red cuts, blue chokes
        NextCut -= DeltaTime;
        if (Took == EAHPaperKind::Blue && Since > 1.6f) Player->Hobble(0.25f);
        if (NextCut < 0.f)
        {
            if (Took == EAHPaperKind::Red)
            {
                NextCut = FMath::FRandRange(0.35f, 0.6f);
                UGameplayStatics::ApplyDamage(Player, 6.f, nullptr, this, UDamageType::StaticClass());
                AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, Player->GetActorLocation(), 0.5f, 900.f);
            }
            else
            {
                NextCut = 0.8f;
                UGameplayStatics::ApplyDamage(Player, 9.f, nullptr, nullptr, UDamageType::StaticClass());
                AHRealism::PlayOwn(this, AHRealism::RandomVariant(TEXT("SW_Choir_Gasp"), 2), Player->GetPawnViewLocation(), 0.7f, 1.2f, 700.f);
            }
        }
        if (Since > 5.4f)
        {
            Say(TEXT("SW_Q_Paper_Tip"), TEXT("Don't turn your back on the wardrobes."), 6.f, Mouth, 0.8f);         // he keeps his side of it
            Go(EStage::Done);
        }
        break;
    case EStage::Coming:
        if (Since < 0.9f)
        {
            break;
        }
        // out round the edge of the door, thin as he is
        PutAway(false, true);
        Unfold = 0.f;
        Fold(FVector(0.05f, 1.f, 1.f));
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Q_Rip"), 2), GetActorLocation(), 1.f, 1.f, 2500.f);
        Hunt(bSoaked ? 0.f : 2.f);
        Go(EStage::Out);
        break;
    case EStage::Out:
        if (Unfold < 1.f)
        {
            Unfold = FMath::Min(1.f, Unfold + DeltaTime / 0.8f);
            const float T = TenantEase(Unfold);
            Fold(FVector(FMath::Lerp(0.05f, 1.f, T), 1.f, FMath::Lerp(1.08f, bSoaked ? 0.9f : 1.f, T)));
        }
        break;
    case EStage::Done:
        break;
    }
}

// ------------------------------------------------------------------ the knockers

AAHKnocker::AAHKnocker()
{
    Wearing = TEXT("A_Knocker");
    MaxHealth = 12.f;
    MoveSpeed = 230.f;
    ScreamTime = 0.f;
    bUseNavMesh = false;
    GetCapsuleComponent()->InitCapsuleSize(17.f, 31.f);
    Flame = CreateDefaultSubobject<UPointLightComponent>(TEXT("Flame"));
    Flame->SetupAttachment(GetCapsuleComponent());
    Flame->SetRelativeLocation(FVector(4.f, 0.f, 36.f));
    Flame->SetIntensityUnits(ELightUnits::Lumens);
    Flame->SetIntensity(34.f);
    Flame->SetUseTemperature(true);
    Flame->SetTemperature(1850.f);
    Flame->SetAttenuationRadius(420.f);
    Flame->SetSourceRadius(1.2f);
    Flame->SetCastShadows(true);
}

void AAHKnocker::BeginPlay()
{
    Super::BeginPlay();
    NearEnd = GetActorLocation();
    if (FarEnd.IsNearlyZero()) FarEnd = NearEnd;
    Going = NearEnd;
    FlameSeed = FMath::FRandRange(0.f, 50.f);
    SetTestMode(true, true);
    if (HumanBody) HumanBody->StepScale = 0.34f;
    // people-sized shapes round something this small would only get in the way: it's hit on its capsule, and it doesn't leave a body
    if (USkeletalMeshComponent* Skel = GetMesh()) Skel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

float AAHKnocker::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    if (!bOut)
    {
        // it goes out, like a candle does
        bOut = true;
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Decon_Hiss"), 1), GetActorLocation(), 0.4f, 2.2f, 900.f);
        PutAway(true, true);
        Flame->SetVisibility(false);
        if (AMyFPSPawn* Player = You()) Player->Suggest(TEXT("It was only ever knocking"), 5.f);
    }
    return 0.f;
}

void AAHKnocker::Warn(const UObject* World, int32 Knocks)
{
    const AMyFPSPawn* Player = TenantYou(World);
    if (!Player)
    {
        return;
    }
    const FVector Ear = Player->GetPawnViewLocation();
    AAHKnocker* Best = nullptr;
    for (TActorIterator<AAHKnocker> It(World->GetWorld()); It; ++It)
    {
        if (!It->bOut && (!Best || FVector::DistSquared(It->GetActorLocation(), Ear) < FVector::DistSquared(Best->GetActorLocation(), Ear))) Best = *It;
    }
    if (!Best)
    {
        return;
    }
    // in whichever wall's closest
    FVector Where = Ear + FVector(250.f, 0.f, -40.f);
    float Closest = 900.f;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(KnockWall), false, Player);
    for (int32 i = 0; i < 8; ++i)
    {
        FHitResult Hit;
        const FVector Way = FRotator(0.f, 45.f * i, 0.f).Vector();
        if (World->GetWorld()->LineTraceSingleByChannel(Hit, Ear, Ear + Way * Closest, ECC_WorldStatic, Params))
        {
            Closest = Hit.Distance;
            Where = Hit.ImpactPoint - Way * 6.f - FVector(0.f, 0.f, 70.f);
        }
    }
    Best->KnockAt = Where;
    Best->KnocksLeft = Knocks;
    Best->NextKnock = 0.05f;
}

void AAHKnocker::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (KnocksLeft > 0)
    {
        NextKnock -= DeltaTime;
        if (NextKnock < 0.f)
        {
            --KnocksLeft;
            NextKnock = 0.42f;
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Q_Knock"), 3), KnockAt, 0.85f, FMath::FRandRange(0.97f, 1.03f), 1800.f);
        }
    }
    const AMyFPSPawn* Player = You();
    if (bOut || !Player)
    {
        return;
    }
    const FVector Me = GetActorLocation();
    const float Dist = FVector::Dist(Me, Player->GetActorLocation());
    SetActorHiddenInGame(Dist > 3500.f);
    if (Dist > 3500.f)
    {
        return;
    }
    const float T = Clock() + FlameSeed;
    Flame->SetIntensity(34.f * (0.86f + 0.22f * FMath::PerlinNoise1D(T * 7.f) + 0.12f * FMath::PerlinNoise1D(T * 23.f)) * (bRunning ? 0.7f : 1.f));

    const bool bSeesYou = Dist < 620.f && IsSeen(Me + FVector(0.f, 0.f, 15.f), 180.f);
    if (bSeesYou && !bRunning)
    {
        // whichever end you aren't
        const FVector To = FVector::DistSquared(NearEnd, Player->GetActorLocation()) > FVector::DistSquared(FarEnd, Player->GetActorLocation()) ? NearEnd : FarEnd;
        if (FVector::Dist2D(To, Me) > 60.f)
        {
            Going = To;
            bRunning = true;
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Q_Knock"), 3), Me, 0.5f, 1.5f, 900.f);
        }
        else
        {
            FacePlayer(DeltaTime);          // nowhere left. It holds the candle up to have a look at you
        }
    }
    if (bRunning)
    {
        MoveTowards(Going, DeltaTime, 20.f, 1.f);
        bRunning = FVector::Dist2D(Going, Me) > 45.f;
        return;
    }
    MoveTowards(Me, DeltaTime, 20.f, 0.f);
    NextIdle -= DeltaTime;
    if (NextIdle < 0.f)
    {
        NextIdle = FMath::FRandRange(9.f, 24.f);
        if (!bSeesYou && KnocksLeft == 0)
        {
            KnockAt = Me + GetActorRightVector() * 40.f;       // sounding the wall
            KnocksLeft = 1;
            NextKnock = 0.f;
        }
    }
}

// ------------------------------------------------------------------ the hat man, and what to do about him

AAHWheeledMirror::AAHWheeledMirror()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    InteractRange = 200.f;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    Glass = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Glass"));
    Glass->SetupAttachment(RootComponent);
    Glass->SetMobility(EComponentMobility::Movable);
    Glass->SetCollisionProfileName(TEXT("BlockAll"));
    if (UStaticMesh* Mesh = TenantMesh(TEXT("Quarters/Meshes/"), TEXT("SM_AH_Q_MirrorOnWheels"))) Glass->SetStaticMesh(Mesh);
}

FVector AAHWheeledMirror::Facing() const { return -GetActorRightVector(); }
FString AAHWheeledMirror::GetPrompt(const AMyFPSPawn* User) const { return bTurning ? FString() : FString(TEXT("Turn it")); }

void AAHWheeledMirror::Interact(AMyFPSPawn* User)
{
    if (bTurning)
    {
        return;
    }
    // an eighth of a turn, and it settles square with the room
    ToYaw = FMath::GridSnap(static_cast<float>(GetActorRotation().Yaw) + 45.f, 45.f);
    bTurning = true;
    SetActorTickEnabled(true);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Amb_Creak"), 2), GetActorLocation(), 0.8f, 1.3f, 1800.f);
    AEnemy::ReportNoise(this, GetActorLocation(), 900.f, User);
}

void AAHWheeledMirror::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const FRotator Now = GetActorRotation();
    const FRotator To(0.f, ToYaw, 0.f);
    SetActorRotation(FMath::RInterpConstantTo(Now, To, DeltaTime, 70.f));
    if (GetActorRotation().Equals(To, 0.05f))
    {
        bTurning = false;
        SetActorTickEnabled(false);
    }
}

AAHHatMan::AAHHatMan()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    Him = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Him"));
    Him->SetupAttachment(RootComponent);
    Him->SetMobility(EComponentMobility::Movable);
    Him->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Him->SetCanEverAffectNavigation(false);
    Him->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));         // modelled facing what is +Y in here
    if (UStaticMesh* Mesh = TenantMesh(TEXT("Characters/Quarters/"), TEXT("SM_AH_Q_Hat_Man"))) Him->SetStaticMesh(Mesh);
    SetActorHiddenInGame(true);
}

void AAHHatMan::BeginPlay()
{
    Super::BeginPlay();
    for (TActorIterator<AAHDoor> It(GetWorld()); It; ++It) Doorways.Add(It->GetActorLocation());
}

void AAHHatMan::Leave(float For)
{
    bHere = bCaught = false;
    Rest = For;
    Looked = Ignored = CaughtFor = 0.f;
    SetActorHiddenInGame(true);
}

bool AAHHatMan::Stand(AMyFPSPawn* Player)
{
    // in a doorway you can see, but not the one you're looking at
    const FVector Eye = Player->GetPawnViewLocation();
    const FVector View = Player->GetViewRotation().Vector().GetSafeNormal2D();
    FVector Best = FVector::ZeroVector;
    float BestScore = -1.f;
    for (const FVector& Door : Doorways)
    {
        FVector To = Door - Eye;
        To.Z = 0.f;
        const float Dist = static_cast<float>(To.Size());
        if (Dist < 750.f || Dist > 3000.f) continue;
        const FVector Way = To / Dist;
        const float Front = static_cast<float>(FVector::DotProduct(Way, View));
        const FVector Spot = FVector(Door.X, Door.Y, Door.Z) - Way * 55.f;
        if (Front < 0.1f || Front > 0.985f || !TenantSeen(this, Player, Spot + FVector(0.f, 0.f, 130.f), 89.f, nullptr)) continue;
        const float Score = FMath::FRandRange(0.4f, 1.f) * (1.f - FMath::Abs(Front - 0.8f));
        if (Score > BestScore)
        {
            BestScore = Score;
            Best = Spot;
        }
    }
    if (BestScore < 0.f)
    {
        return false;
    }
    SetActorLocationAndRotation(Best, FRotator(0.f, (Eye - Best).Rotation().Yaw, 0.f));
    SetActorHiddenInGame(false);
    Him->SetRelativeScale3D(FVector::OneVector);
    bHere = true;
    Looked = Ignored = 0.f;
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Choir_Inhale"), 1), Best + FVector(0.f, 0.f, 170.f), 0.35f, 0.6f, 2500.f);
    return true;
}

void AAHHatMan::Appear()
{
    AMyFPSPawn* Player = TenantYou(this);
    if (Player && !bGone && !Stand(Player))
    {
        const FVector At = Player->GetFeetLocation() + Player->GetViewRotation().Vector().GetSafeNormal2D() * 900.f;
        SetActorLocationAndRotation(At, FRotator(0.f, (Player->GetActorLocation() - At).Rotation().Yaw, 0.f));
        SetActorHiddenInGame(false);
        bHere = true;
        Looked = Ignored = 0.f;
    }
}

void AAHHatMan::Step(AMyFPSPawn* Player)
{
    Looked = 0.f;
    FVector Way = Player->GetFeetLocation() - GetActorLocation();
    Way.Z = 0.f;
    const float Dist = static_cast<float>(Way.Size());
    if (Dist < 230.f)
    {
        // that's near enough
        UGameplayStatics::ApplyDamage(Player, Damage, nullptr, this, UDamageType::StaticClass());
        AHRealism::PlayOwn(this, AHRealism::RandomVariant(TEXT("SW_Stinger"), 2), Player->GetPawnViewLocation(), 1.f, 0.7f, 2500.f);
        AHRealism::DullHearing(this, 0.9f);
        Leave(FMath::FRandRange(25.f, 40.f));
        return;
    }
    const float By = FMath::Clamp(Dist * 0.32f, 130.f, 420.f);
    const FVector To = GetActorLocation() + Way / Dist * FMath::Min(By, Dist - 120.f);
    SetActorLocationAndRotation(To, FRotator(0.f, Way.Rotation().Yaw, 0.f));
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Choir_Slide"), 1), To, 0.45f, 0.6f, 2200.f);
    if (IsCaught())
    {
        bCaught = true;
        CaughtFor = 0.f;
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Choir_Hold"), 2), To, 1.f, 0.55f, 4000.f);
    }
}

bool AAHHatMan::IsCaught() const
{
    const FVector Me = GetActorLocation();
    for (TActorIterator<AAHWheeledMirror> It(GetWorld()); It; ++It)
    {
        const FVector From = It->GetActorLocation(), Way = It->Facing().GetSafeNormal2D();
        const FVector Rel = Me - From;
        const float Far = static_cast<float>(FVector::DotProduct(Rel, Way));
        if (Far < 20.f || (Rel - Way * Far).Size2D() > 95.f) continue;
        for (TActorIterator<AActor> Wall(GetWorld()); Wall; ++Wall)
        {
            if (!Wall->ActorHasTag(TagGlass)) continue;
            const FVector Out = -Wall->GetActorRightVector();
            const FVector Rest2 = Wall->GetActorLocation() - From;
            const float Beyond = static_cast<float>(FVector::DotProduct(Rest2, Way));
            if (FVector::DotProduct(Out, Way) < -0.96f && Beyond > Far && Beyond < 1500.f && (Rest2 - Way * Beyond).Size2D() < 130.f) return true;
        }
    }
    return false;
}

void AAHHatMan::TickCaught(float DeltaTime)
{
    // him, and him behind him, and him behind that. Both ways, smaller and smaller
    CaughtFor += DeltaTime;
    constexpr int32 Many = 14;
    if (Again.Num() == 0)
    {
        for (int32 i = 0; i < Many; ++i)
        {
            UStaticMeshComponent* One = NewObject<UStaticMeshComponent>(this);
            One->SetStaticMesh(Him->GetStaticMesh());
            One->SetMobility(EComponentMobility::Movable);
            One->SetupAttachment(RootComponent);
            One->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            One->RegisterComponent();
            Again.Add(One);
        }
        for (TActorIterator<AAHWheeledMirror> It(GetWorld()); It; ++It)
        {
            const FVector Rel = GetActorLocation() - It->GetActorLocation();
            if (FVector::DotProduct(Rel.GetSafeNormal2D(), It->Facing()) > 0.7f) Along = It->Facing().GetSafeNormal2D();
        }
    }
    const float Out = TenantEase(CaughtFor / 1.1f), Back = TenantEase((CaughtFor - 2.f) / 0.9f);
    const float Shiver = CaughtFor > 0.8f ? 2.2f * FMath::Sin(CaughtFor * 71.f) : 0.f;
    float Far = 0.f;
    for (int32 i = 0; i < Many; ++i)
    {
        const int32 Rank = i / 2 + 1;
        const float Size = FMath::Pow(0.8f, static_cast<float>(Rank));
        if (i % 2 == 0) Far += 95.f * Size;
        const FVector At = GetActorLocation() + Along * (i % 2 ? -Far : Far) * Out;
        Again[i]->SetWorldLocationAndRotation(At, FRotator(0.f, static_cast<float>(GetActorRotation().Yaw) - 90.f, 0.f));
        Again[i]->SetWorldScale3D(FVector(FMath::Max(0.001f, Size * Out * (1.f - Back))));
    }
    Him->SetRelativeLocation(FVector(0.f, Shiver, 0.f));
    Him->SetRelativeScale3D(FVector(FMath::Max(0.001f, 1.f - Back)));
    if (CaughtFor > 3.f)
    {
        bGone = true;
        for (UStaticMeshComponent* One : Again) if (One) One->DestroyComponent();
        Again.Reset();
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Glass"), 2), GetActorLocation() + FVector(0.f, 0.f, 120.f), 1.f, 0.7f, 4000.f);
        if (AMyFPSPawn* Player = TenantYou(this)) Player->Suggest(TEXT("He went a long way"), 5.f);
        Leave(1.f);
        SetActorTickEnabled(false);
    }
}

void AAHHatMan::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    AMyFPSPawn* Player = TenantYou(this);
    if (bGone || !Him->GetStaticMesh())
    {
        return;
    }
    if (bCaught)
    {
        TickCaught(DeltaTime);
        return;
    }
    const AAHRoutine* Hours = AAHRoutine::Get(this);
    const bool bDark = !Hours || Hours->IsNight();
    if (!Player)
    {
        return;
    }
    if (!bHere)
    {
        Rest -= DeltaTime;
        if (bDark && Rest < 0.f && !Stand(Player)) Rest = 1.2f;
        return;
    }
    if (!bDark && !TenantSeen(this, Player, GetActorLocation() + FVector(0.f, 0.f, 130.f), 70.f, nullptr))
    {
        Leave(9.f);
        return;
    }
    // he's nearer when you look. So don't
    const bool bLooking = TenantSeen(this, Player, GetActorLocation() + FVector(0.f, 0.f, 125.f), 13.f, nullptr);
    if (bLooking)
    {
        Ignored = 0.f;
        Looked += DeltaTime;
        if (!bHinted)
        {
            bHinted = true;
            Player->Suggest(TEXT("Don't look at him"), 5.f);
        }
        if (Looked > LookSeconds) Step(Player);
    }
    else
    {
        Looked = FMath::Max(0.f, Looked - 0.3f * DeltaTime);
        Ignored += DeltaTime;
        if (Ignored > 8.f) Leave(FMath::FRandRange(12.f, 22.f));
    }
}
