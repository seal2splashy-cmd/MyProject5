// AHArmForm.cpp

#include "AHArmForm.h"
#include "AEnemy.h"
#include "AHFxComponent.h"
#include "AHLeftover.h"
#include "AHLimbs.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "GameFramework/DamageType.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "MyFPSPawn.h"
#include "OperatorArmsComponent.h"
#include "RealismUtils.h"

namespace
{
    UAHArmFormComponent* YourArm(UWorld* World)
    {
        AMyFPSPawn* You = World ? Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(World, 0)) : nullptr;
        return You ? You->GetArmForm() : nullptr;
    }
    FCollisionObjectQueryParams BoneArmBodies()
    {
        FCollisionObjectQueryParams Bodies;
        Bodies.AddObjectTypesToQuery(ECC_Pawn);
        Bodies.AddObjectTypesToQuery(ECC_PhysicsBody);
        return Bodies;
    }
    /** The gun in your other hand isn't in the way. */
    void IgnoreYours(const AActor* You, FCollisionQueryParams& Params)
    {
        TArray<AActor*> Held;
        You->GetAttachedActors(Held, true, true);
        Params.AddIgnoredActors(Held);
        You->GetAllChildActors(Held, true);
        Params.AddIgnoredActors(Held);
        for (TActorIterator<AActor> It(You->GetWorld()); It; ++It)
        {
            if (It->GetOwner() == You) Params.AddIgnoredActor(*It);
        }
    }
    EAHArmForm FormNamed(const TArray<FString>& Args)
    {
        const FString A = Args.Num() > 0 ? Args[0] : FString();
        return A == TEXT("long") || A == TEXT("leftover") ? EAHArmForm::Long : A == TEXT("spike") || A == TEXT("teke") ? EAHArmForm::Spike : A == TEXT("club") || A == TEXT("bloom") ? EAHArmForm::Club : EAHArmForm::Normal;
    }
    FAutoConsoleCommandWithWorldAndArgs CmdArm(TEXT("ah.Arm"), TEXT("Your left arm is that, now: normal, long, spike, club"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (UAHArmFormComponent* Arm = YourArm(World)) Arm->Set(FormNamed(Args));
        }));
    FAutoConsoleCommandWithWorldAndArgs CmdEat(TEXT("ah.Eat"), TEXT("Eat some: plain, leftover, teke, bloom"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (UAHArmFormComponent* Arm = YourArm(World)) Arm->Swallow(static_cast<EAHMeat>(FormNamed(Args)));
        }));
    FAutoConsoleCommandWithWorldAndArgs CmdUnlockArm(TEXT("ah.UnlockArm"), TEXT("What the skill tree will do: long, spike, club, or nothing for all of them"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            UAHArmFormComponent* Arm = YourArm(World);
            for (int32 i = 1; Arm && i < 4; ++i)
            {
                if (Args.Num() == 0 || FormNamed(Args) == static_cast<EAHArmForm>(i)) Arm->Unlock(static_cast<EAHArmForm>(i));
            }
        }));

    float ArmEase(float X)
    {
        X = FMath::Clamp(X, 0.f, 1.f);
        return X * X * (3.f - 2.f * X);
    }
}

// ------------------------------------------------------------------ what the damage says it was

AMeleeBoneArm::AMeleeBoneArm()
{
    PrimaryActorTick.bCanEverTick = false;
    SetActorHiddenInGame(true);
    SetActorEnableCollision(false);
}

void AMeleeBoneArm::Is(EAHArmForm Form, const FVector& Along, const FVector& Flat)
{
    Sever = Form == EAHArmForm::Spike ? 0.85f : 0.f;
    HandRot = FRotationMatrix::MakeFromXY(Along, Flat).ToQuat();
    SetActorRotation(HandRot);
}

// ------------------------------------------------------------------ what it's going to be

UAHArmFormComponent::UAHArmFormComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
}

AMyFPSPawn* UAHArmFormComponent::GetPawn() const
{
    return Cast<AMyFPSPawn>(GetOwner());
}

void UAHArmFormComponent::BeginPlay()
{
    Super::BeginPlay();
    if (GetWorld() && GetWorld()->GetMapName().Contains(TEXT("TestArena")))
    {
        Unlocked = 0xff;            // it's what the place is for
    }
}

void UAHArmFormComponent::Say(const FString& Line)
{
    Note = Line;
    NoteAt = static_cast<float>(GetWorld()->GetTimeSeconds());
}

const FString& UAHArmFormComponent::GetNote(float& OutAlpha) const
{
    const float Age = static_cast<float>(GetWorld()->GetTimeSeconds()) - NoteAt;
    OutAlpha = FMath::Clamp(Age / 0.4f, 0.f, 1.f) * FMath::Clamp((5.f - Age) / 1.2f, 0.f, 1.f);
    return Note;
}

void UAHArmFormComponent::Unlock(EAHArmForm New)
{
    Unlocked |= 1 << static_cast<int32>(New);
}

void UAHArmFormComponent::Swallow(EAHMeat Meat)
{
    if (Meat == EAHMeat::Hush)
    {
        if (!bQuiet) Say(TEXT("It goes down without a sound. So will you, from now on."));
        bQuiet = true;
        return;
    }
    const EAHArmForm Wants = AHArmForm::From(Meat);
    if (!IsUnlocked(Wants))
    {
        Say(TEXT("Something in it takes. Your body doesn't know what to do with it."));
        return;
    }
    if (Wants != Next)
    {
        const AMyFPSPawn* You = GetPawn();
        const bool bGone = You && !You->HasArm(true) && !HasBone();
        const TCHAR* const When = bGone ? TEXT("Your arm") : TEXT("The next arm you grow");
        switch (Wants)
        {
        case EAHArmForm::Long:  Say(FString::Printf(TEXT("%s won't know when to stop."), When)); break;
        case EAHArmForm::Spike: Say(FString::Printf(TEXT("%s will come in as bone."), When)); break;
        case EAHArmForm::Club:  Say(FString::Printf(TEXT("%s will set hard."), When)); break;
        default:                Say(FString::Printf(TEXT("%s will be an arm."), When)); break;
        }
    }
    Next = Wants;
}

bool UAHArmFormComponent::HasBone() const
{
    const AMyFPSPawn* You = GetPawn();
    return AHArmForm::IsBone(Form) && You && You->GetLimbs() && You->GetLimbs()->GetGrown(EAHLimb::ForearmL) >= 1.f && !You->HasArm(true);
}

void UAHArmFormComponent::Choose()
{
    // It makes up its mind when it starts. Whatever you eat after that is for the next one
    AMyFPSPawn* You = GetPawn();
    UAHLimbsComponent* Limbs = You ? You->GetLimbs() : nullptr;
    if (!Limbs || !Limbs->IsReady() || You->HasArm(true) || Limbs->GetGrown(EAHLimb::ForearmL) > 0.f)
    {
        return;
    }
    Form = IsUnlocked(Next) ? Next : EAHArmForm::Normal;
    Limbs->SetForm(EAHLimb::ForearmL, Form);
}

void UAHArmFormComponent::Lost()
{
    Form = EAHArmForm::Normal;
    Longer = 0.f;
    Phase = -1.f;
    Choose();
}

void UAHArmFormComponent::Grown()
{
    if (AHArmForm::IsBone(Form))
    {
        Say(Form == EAHArmForm::Spike ? TEXT("V: stab") : TEXT("V: swing"));
    }
    Next = EAHArmForm::Normal;      // that's used up
}

void UAHArmFormComponent::Set(EAHArmForm New)
{
    AMyFPSPawn* You = GetPawn();
    UAHLimbsComponent* Limbs = You ? You->GetLimbs() : nullptr;
    if (!Limbs || !Limbs->IsReady())
    {
        return;
    }
    Next = New;
    Unlock(New);
    if (New == EAHArmForm::Normal || New == EAHArmForm::Long)
    {
        Limbs->Restore();
        Form = New;
        Longer = New == EAHArmForm::Long ? 1.f : 0.f;
        Next = EAHArmForm::Normal;
        NoteAt = -100.f;
        return;
    }
    Limbs->Restore();
    Limbs->Lose(EAHLimb::ForearmL);
    Lost();
    Limbs->Finish(EAHLimb::ForearmL);
}

// ------------------------------------------------------------------ hitting things with it

FVector UAHArmFormComponent::SpotNow() const
{
    const AEnemy* Who = Target.Get();
    const USkeletalMeshComponent* Skel = Who ? Who->GetMesh() : nullptr;
    return Skel && !TargetBone.IsNone() ? Skel->GetSocketTransform(TargetBone).TransformPosition(TargetAt) : Who ? Who->GetActorTransform().TransformPosition(TargetAt) : TargetAt;
}

bool UAHArmFormComponent::Strike()
{
    AMyFPSPawn* You = GetPawn();
    const UCameraComponent* Cam = You ? You->FindComponentByClass<UCameraComponent>() : nullptr;
    if (!HasBone() || !Cam || Phase >= 0.f || Cooldown > 0.f || You->IsDead() || You->IsGrabbed() || You->IsInScene())
    {
        return false;
    }
    const bool bClub = Form == EAHArmForm::Club;
    const float Cost = static_cast<float>(bClub ? BlowStamina.Y : BlowStamina.X), Reach = static_cast<float>(bClub ? BlowReach.Y : BlowReach.X);
    if (You->GetStamina() < Cost * 0.4f)
    {
        return false;
    }
    You->SpendStamina(Cost);
    Phase = 0.f;
    bLanded = false;
    Sunk = 0.f;
    // what you're looking at, or near enough: it's an arm, not a rifle
    const FVector Eye = Cam->GetComponentLocation(), Fwd = Cam->GetForwardVector();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(BoneArm), false, You);
    IgnoreYours(You, Params);
    AEnemy::SeePastCapsules(GetWorld(), Params);
    Target.Reset();
    TargetBone = NAME_None;
    bTarget = false;
    FHitResult Hit;
    // the wall first, then anybody who's in front of it
    float Far = Reach + 25.f;
    if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Fwd * Far, ECC_Visibility, Params))
    {
        bTarget = true;
        TargetAt = Hit.ImpactPoint;
        Far = Hit.Distance + 12.f;
    }
    for (const float Wide : { 2.f, 9.f, 17.f })
    {
        TArray<FHitResult> All;
        GetWorld()->SweepMultiByObjectType(All, Eye + Fwd * Wide, Eye + Fwd * FMath::Max(Far, Wide + 1.f), FQuat::Identity, BoneArmBodies(), FCollisionShape::MakeSphere(Wide), Params);
        for (const FHitResult& One : All)
        {
            AEnemy* Who = Cast<AEnemy>(One.GetActor());
            if (!Who || One.bStartPenetrating || !One.GetComponent() || !Who->IsFleshThere(One)) continue;
            bTarget = true;
            Target = Who;
            TargetBone = One.BoneName;
            const USkeletalMeshComponent* Skel = Who->GetMesh();
            TargetAt = Skel && !TargetBone.IsNone() ? Skel->GetSocketTransform(TargetBone).InverseTransformPosition(One.ImpactPoint) : Who->GetActorTransform().InverseTransformPosition(One.ImpactPoint);
            break;
        }
        if (Target.IsValid()) break;
    }
    // the ones on the floor are thin, and you look down at them
    if (!Target.IsValid())
    {
        for (TActorIterator<AAHLeftover> It(GetWorld()); It; ++It)
        {
            const FVector P = It->ClosestPoint(Eye + Fwd * 120.f);
            if (!It->IsDead() && FVector::Dist(P, Eye) < 215. && FVector::DotProduct((P - Eye).GetSafeNormal(), Fwd) > 0.93)
            {
                Target = *It;
                TargetAt = It->GetActorTransform().InverseTransformPosition(P);
                bTarget = true;
                You->Stoop(45.f, 0.6f);
                break;
            }
        }
    }
    You->AddArmKick(FVector(-26.f, -8.f, bClub ? 26.f : 4.f), FVector(bClub ? 12.f : -4.f, -6.f, 0.f));
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Melee_Whoosh"), 2), Eye + Fwd * 40.f, bClub ? 0.85f : 0.6f, bClub ? 0.62f : 1.05f, 1200.f);
    return true;
}

void UAHArmFormComponent::Land()
{
    AMyFPSPawn* You = GetPawn();
    const UCameraComponent* Cam = You ? You->FindComponentByClass<UCameraComponent>() : nullptr;
    bLanded = true;
    if (!Cam)
    {
        return;
    }
    const bool bClub = Form == EAHArmForm::Club;
    const float Reach = static_cast<float>(bClub ? BlowReach.Y : BlowReach.X), Damage = static_cast<float>(bClub ? BlowDamage.Y : BlowDamage.X);
    const FVector Eye = Cam->GetComponentLocation();
    You->AddViewKick(bClub ? 4.5f : 2.6f);
    You->AddBodyDip(bClub ? -55.f : -18.f);
    if (!bTarget)
    {
        return;
    }
    const FVector Spot = SpotNow(), Way = (Spot - Eye).GetSafeNormal();
    AEnemy* Who = Target.Get();
    const bool bLow = Cast<AAHLeftover>(Who) != nullptr;
    if (FVector::Dist(Spot, Eye) > Reach * (bLow ? 1.5f : 1.f))
    {
        return;         // they got out of the way
    }
    // the spike goes the way it points; the club comes down across them from your left
    const FVector Right = Cam->GetRightVector(), Dir = bClub ? (Way * 0.62f + Right * 0.62f - FVector::UpVector * 0.48f).GetSafeNormal() : Way;
    if (AAHLeftover* Arm = Cast<AAHLeftover>(Who))
    {
        if (bClub) Arm->Crush(Spot, Dir, You);
        else UGameplayStatics::ApplyDamage(Arm, Damage, You->GetController(), You, UDamageType::StaticClass());
        Sunk = 1.f;
        AEnemy::ReportNoise(this, Spot, 700.f, You);
        return;
    }
    if (!Who)
    {
        // a wall. It's your bone
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Bone_Snap"), 3), Spot, 0.5f, bClub ? 0.8f : 1.25f, 1500.f);
        You->AddArmKick(FVector(-55.f, -10.f, 8.f), FVector(10.f, -10.f, 6.f));
        AEnemy::ReportNoise(this, Spot, bClub ? 1300.f : 700.f, You);
        FHitResult Hard;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(BoneArmWall), false, You);
        IgnoreYours(You, Params);
        if (GetWorld()->LineTraceSingleByChannel(Hard, Eye, Eye + Way * (Reach + 20.f), ECC_Visibility, Params))
        {
            UPrimitiveComponent* Comp = Hard.GetComponent();
            if (Comp && Comp->IsSimulatingPhysics(Hard.BoneName)) Comp->AddImpulseAtLocation(Dir * (bClub ? 5200.f : 1500.f), Hard.ImpactPoint, Hard.BoneName);
        }
        return;
    }
    // exactly where it is by now
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(BoneArmHit), false, You);
    AEnemy::SeePastCapsules(GetWorld(), Params);
    IgnoreYours(You, Params);
    TArray<FHitResult> All;
    GetWorld()->LineTraceMultiByObjectType(All, Eye, Spot + Way * 22.f, BoneArmBodies(), Params);
    const FHitResult* There = All.FindByPredicate([Who](const FHitResult& One) { return One.GetActor() == Who && !One.bStartPenetrating; });
    if (There)
    {
        Hit = *There;
    }
    else
    {
        Hit = FHitResult(Who, Who->GetMesh(), Spot, -Way);
        Hit.BoneName = TargetBone;
        Hit.ImpactPoint = Spot;
        Hit.ImpactNormal = -Way;
    }
    if (!Blow)
    {
        FActorSpawnParameters Mine;
        Mine.Owner = You;
        Mine.Instigator = You;
        Mine.ObjectFlags |= RF_Transient;
        Blow = GetWorld()->SpawnActor<AMeleeBoneArm>(AMeleeBoneArm::StaticClass(), Eye, FRotator::ZeroRotator, Mine);
    }
    if (!Blow)
    {
        return;
    }
    Blow->Is(Form, Way, Right);
    Sunk = 1.f;
    AHRealism::PlayFlesh(this, bClub ? AHRealism::EFlesh::Break : AHRealism::EFlesh::Tear, Hit.ImpactPoint, 1.f, 2200.f);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, Hit.ImpactPoint, 1.f, 1800.f);
    AEnemy::ReportNoise(this, Hit.ImpactPoint, 800.f, You);
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        if (bClub)
        {
            Fx->Blood(Hit.ImpactPoint, Dir * 260.f + FVector(0.f, 0.f, 70.f), 16, 0.7f);
        }
        else
        {
            Fx->Blood(Hit.ImpactPoint, Hit.ImpactNormal * 170.f + FVector(0.f, 0.f, 50.f), 12, 0.35f);
            Fx->Blood(Hit.ImpactPoint + Way * 24.f, Way * 300.f + FVector(0.f, 0.f, 40.f), 14, 0.3f);        // and out of the other side
        }
    }
    USkeletalMeshComponent* Skel = Who->GetMesh();
    if (Skel && !Hit.BoneName.IsNone() && Skel->IsSimulatingPhysics(Hit.BoneName))
    {
        Skel->AddImpulseAtLocation(Dir * (bClub ? 9000.f : 2600.f), Hit.ImpactPoint, Hit.BoneName);
    }
    UGameplayStatics::ApplyPointDamage(Who, Damage, Dir, Hit, You->GetController(), Blow, UDamageType::StaticClass());
    UE_LOG(LogTemp, Log, TEXT("[Arm] %s into %s, %s"), bClub ? TEXT("club") : TEXT("spike"), *Who->GetName(), *Hit.BoneName.ToString());
}

void UAHArmFormComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    AMyFPSPawn* You = GetPawn();
    if (!You)
    {
        return;
    }
    Clock += DeltaTime;
    Cooldown = FMath::Max(0.f, Cooldown - DeltaTime);
    Choose();

    // It's back. And it goes on
    if (Form == EAHArmForm::Long && You->HasArm(true) && Longer < 1.f)
    {
        Longer = FMath::Min(1.f, Longer + DeltaTime / FMath::Max(LongerSeconds, 0.1f));
        NextCrack -= DeltaTime;
        if (NextCrack < 0.f)
        {
            NextCrack = FMath::FRandRange(0.5f, 1.5f);
            const FVector At = You->GetPawnViewLocation() + You->GetActorForwardVector() * 25.f - FVector(0.f, 0.f, 25.f);
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Bone_Snap"), 3), At, 0.30f, FMath::FRandRange(1.3f, 1.7f), 500.f);
            You->AddArmKick(FVector(FMath::FRandRange(4.f, 14.f), FMath::FRandRange(-6.f, 6.f), FMath::FRandRange(-6.f, 6.f)), FVector(FMath::FRandRange(-5.f, 5.f), 0.f, FMath::FRandRange(-6.f, 6.f)));
        }
        if (Longer >= 1.f) Say(TEXT("It's stopped. It's long."));
    }
    if (UOperatorArmsComponent* Arms = You->GetOperatorArms())
    {
        Arms->SetLonger(ArmEase(Longer));
    }

    // your own arm is drawn over everything, so what's gone into them has to go somewhere: it's a stage knife
    if (UAHLimbsComponent* Limbs = You->GetLimbs())
    {
        const FTimes Q = Times();
        const float In = Phase - Q.Load - Q.Out, Out = In - Q.Stay;
        const float Deep = Form == EAHArmForm::Spike && Sunk > 0.f && In >= 0.f ? FMath::Clamp(In / 0.03f, 0.f, 1.f) * (1.f - FMath::Clamp(Out / 0.12f, 0.f, 1.f)) : 0.f;
        Limbs->SetToolShows(1.f - 0.42f * Deep);
    }
    if (Phase < 0.f)
    {
        return;
    }
    const FTimes T = Times();
    const float Was = Phase, Hit = T.Load + T.Out;
    // it stays in them for a moment
    Phase += DeltaTime * (Sunk > 0.f && Phase > Hit && Phase < Hit + T.Stay ? 0.7f : 1.f);
    if (Was < T.Load && Phase >= T.Load)
    {
        const FVector Fwd = You->GetActorForwardVector().GetSafeNormal2D();
        const float Far = bTarget ? static_cast<float>(FVector::Dist2D(SpotNow(), You->GetActorLocation())) : 90.f;
        You->AddBodyPush(Fwd * FMath::Clamp((Far - 62.f) * 5.5f, 60.f, 330.f));             // you go in behind it
    }
    if (!bLanded && Phase >= Hit)
    {
        Land();
    }
    if (Phase >= Hit + T.Stay + T.Back)
    {
        Phase = -1.f;
        Cooldown = 0.08f;
    }
}

bool UAHArmFormComponent::GetHand(FVector& OutHand, FVector& OutFwd, FVector& OutThumb, FVector& OutElbow) const
{
    const AMyFPSPawn* You = GetPawn();
    const UCameraComponent* Cam = You ? You->FindComponentByClass<UCameraComponent>() : nullptr;
    if (!Cam || !AHArmForm::IsBone(Form) || You->HasArm(true) || !You->GetLimbs() || You->GetLimbs()->GetGrown(EAHLimb::ForearmL) < 0.35f)
    {
        return false;
    }
    const bool bClub = Form == EAHArmForm::Club;
    const float Walk = FMath::Clamp(You->GetPlanarSpeed() / 300.f, 0.f, 1.6f), Stride = You->GetStridePhase();
    // carried low and to the side: it's heavy, and it doesn't fold up
    const FVector Idle = (bClub ? FVector(37.f, -15.5f, -16.5f) : FVector(38.f, -14.5f, -15.5f))
        + FVector(1.6f * FMath::Sin(Stride), 1.f * FMath::Cos(Stride), 1.2f * FMath::Abs(FMath::Sin(Stride))) * Walk
        + FVector(0.f, 0.f, 0.45f * FMath::Sin(Clock * 1.5f)) + FVector(-6.f, -3.f, -8.f) * FMath::Clamp(You->GetPlanarSpeed() / 480.f - 0.7f, 0.f, 1.f);
    OutHand = Idle;
    OutFwd = bClub ? FVector(0.80f, 0.22f, 0.52f) : FVector(0.90f, 0.20f, 0.36f);
    OutThumb = FVector(-0.25f, 0.45f, 0.85f);
    OutElbow = FVector(-0.30f, -0.65f, -0.70f);
    if (Phase < 0.f)
    {
        return true;
    }
    const FTimes T = Times();
    const float Hit = T.Load + T.Out;
    FVector Aim(60.f, -3.f, -6.f);
    if (bTarget)
    {
        // the point has to get there, and the point is a good way past where the hand would be
        const FVector S = Cam->GetComponentTransform().InverseTransformPosition(SpotNow());
        Aim = S - S.GetSafeNormal() * (bClub ? 8.f : 14.f);
    }
    const FVector Root(-6.f, -19.f, -22.f);
    Aim = Root + (Aim - Root).GetClampedToMaxSize(bClub ? 50.f : 54.f);
    const FVector Load = bClub ? FVector(8.f, -34.f, 9.f) : FVector(13.f, -25.f, -15.f);
    if (Phase < T.Load)
    {
        const float K = ArmEase(Phase / T.Load);
        OutHand = FMath::Lerp(Idle, Load, static_cast<double>(K));
        OutElbow = FMath::Lerp(OutElbow, bClub ? FVector(-0.1f, -0.9f, 0.1f) : FVector(-0.6f, -0.5f, -0.5f), static_cast<double>(K));
        return true;
    }
    const FVector End = bClub ? Aim + FVector(-6.f, 12.f, -15.f) : Aim;
    if (Phase < Hit)
    {
        const float X = (Phase - T.Load) / T.Out, K = X * X * (2.f - X);
        // the club comes over the top; the spike goes straight
        const FVector Over = (Load + Aim) * 0.5 + FVector(bClub ? 10.f : 0.f, bClub ? -6.f : 0.f, bClub ? 14.f : 0.f);
        OutHand = FMath::Lerp(FMath::Lerp(Load, Over, static_cast<double>(K)), FMath::Lerp(Over, Aim, static_cast<double>(K)), static_cast<double>(K));
        OutElbow = bClub ? FVector(-0.1f, -0.9f, 0.1f) : FVector(-0.6f, -0.5f, -0.5f);
    }
    else if (Phase < Hit + T.Stay)
    {
        const float K = ArmEase((Phase - Hit) / T.Stay);
        OutHand = FMath::Lerp(Aim, End, static_cast<double>(K)) + (Sunk > 0.f && !bClub ? FVector(0.f, 0.7f * FMath::Sin(Clock * 60.f), 0.7f * FMath::Sin(Clock * 47.f)) * (1.f - K) : FVector::ZeroVector);
        OutElbow = bClub ? FVector(-0.1f, -0.8f, -0.2f) : FVector(-0.6f, -0.5f, -0.5f);
    }
    else
    {
        const float K = ArmEase((Phase - Hit - T.Stay) / T.Back);
        OutHand = FMath::Lerp(End, Idle, static_cast<double>(K));
        OutElbow = FMath::Lerp(bClub ? FVector(-0.1f, -0.8f, -0.2f) : FVector(-0.6f, -0.5f, -0.5f), OutElbow, static_cast<double>(K));
    }
    return true;
}
