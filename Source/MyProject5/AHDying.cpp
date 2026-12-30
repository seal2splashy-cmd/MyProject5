// AHDying.cpp

#include "AHDying.h"
#include "AEnemy.h"
#include "AHFxComponent.h"
#include "AHLimbs.h"
#include "BodycamLensComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"

namespace
{
    /** 0..1 between two moments, eased at both ends. */
    float DyingEase(float From, float To, float T)
    {
        return FMath::SmoothStep(From, FMath::Max(To, From + 0.001f), T);
    }
}

// ------------------------------------------------------------------ what was in your hand

AAHDropped::AAHDropped()
{
    PrimaryActorTick.bCanEverTick = false;
    Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
    SetRootComponent(Box);
    Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Box->SetCollisionObjectType(ECC_PhysicsBody);
    Box->SetCollisionResponseToAllChannels(ECR_Ignore);
    Box->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
    Box->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
    Box->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
    Box->SetGenerateOverlapEvents(false);
    Box->SetNotifyRigidBodyCollision(true);
    Box->BodyInstance.bUseCCD = true;
    Box->SetLinearDamping(0.05f);
    Box->SetAngularDamping(0.6f);
}

AAHDropped* AAHDropped::Let(AActor* Held, const FVector& From, const FVector& Speed, const FVector& SpinDegrees, float Kilos)
{
    UWorld* World = Held ? Held->GetWorld() : nullptr;
    if (!World)
    {
        return nullptr;
    }
    // copies of everything it's made of, about their own middle
    TArray<UStaticMeshComponent*> Seen;
    Held->GetComponents(Seen);
    FTransform Frame = FTransform::Identity;
    FBox All(ForceInit);
    TArray<UStaticMeshComponent*> Parts;
    for (UStaticMeshComponent* Part : Seen)
    {
        if (!Part || !Part->IsVisible() || !Part->GetStaticMesh()) continue;
        if (Parts.Num() == 0)
        {
            Frame = FTransform(Part->GetComponentQuat(), Part->GetComponentLocation());
        }
        const FBox Its = Part->GetStaticMesh()->GetBoundingBox().TransformBy(Part->GetComponentTransform().GetRelativeTransform(Frame));
        if (Parts.Num() > 0 && Its.ComputeSquaredDistanceToPoint(All.GetCenter()) > FMath::Square(70.)) continue;       // (a spent case, somewhere on the floor)
        All += Its;
        Parts.Add(Part);
    }
    if (Parts.Num() == 0)
    {
        return nullptr;
    }
    FVector At = Frame.TransformPosition(All.GetCenter());
    FCollisionQueryParams Params(SCENE_QUERY_STAT(Dropped), false, Held);
    Params.AddIgnoredActor(Held->GetOwner());
    FHitResult Wall;
    if (World->SweepSingleByChannel(Wall, From, At, FQuat::Identity, ECC_WorldStatic, FCollisionShape::MakeSphere(6.f), Params))
    {
        At = Wall.Location;
    }
    FActorSpawnParameters How;
    How.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AAHDropped* Thing = World->SpawnActor<AAHDropped>(At, Frame.Rotator(), How);
    if (!Thing)
    {
        return nullptr;
    }
    Thing->Box->SetBoxExtent(All.GetExtent().ComponentMax(FVector(1.2)), false);
    for (const UStaticMeshComponent* Part : Parts)
    {
        UStaticMeshComponent* Copy = NewObject<UStaticMeshComponent>(Thing);
        Copy->SetStaticMesh(Part->GetStaticMesh());
        for (int32 i = 0; i < Part->GetNumMaterials(); ++i) Copy->SetMaterial(i, Part->GetMaterial(i));
        Copy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Copy->SetGenerateOverlapEvents(false);
        Copy->SetupAttachment(Thing->Box);
        Copy->RegisterComponent();
        FTransform Rel = Part->GetComponentTransform().GetRelativeTransform(Frame);
        Rel.AddToTranslation(-All.GetCenter());
        Copy->SetRelativeTransform(Rel);
    }
    Thing->Weight = FMath::Max(Kilos, 0.2f);
    Thing->Box->SetSimulatePhysics(true);
    Thing->Box->SetMassOverrideInKg(NAME_None, Thing->Weight, true);
    Thing->Box->SetPhysicsLinearVelocity(Speed);
    Thing->Box->SetPhysicsAngularVelocityInDegrees(SpinDegrees);
    Thing->Box->OnComponentHit.AddDynamic(Thing, &AAHDropped::OnLand);
    return Thing;
}

void AAHDropped::OnLand(UPrimitiveComponent* /*Mine*/, AActor* /*Other*/, UPrimitiveComponent* /*Theirs*/, FVector Impulse, const FHitResult& Hit)
{
    const double Now = GetWorld()->GetTimeSeconds();
    const float Hard = static_cast<float>(Impulse.Size()) / Weight;         // cm/s of it, stopped
    if (Now < LastHeard + 0.11 || Hard < 45.f)
    {
        return;
    }
    LastHeard = Now;
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Metal"), 3), Hit.ImpactPoint, FMath::Clamp(Hard / 420.f, 0.08f, 0.85f),
        FMath::FRandRange(1.05f, 1.2f) * (Weight < 1.3f ? 1.25f : 0.95f), 2600.f);
}

// ------------------------------------------------------------------ you

UAHDyingComponent::UAHDyingComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

FCollisionQueryParams UAHDyingComponent::Ignoring() const
{
    FCollisionQueryParams Params(SCENE_QUERY_STAT(Dying), false, GetOwner());
    for (TActorIterator<AEnemy> It(GetWorld()); It; ++It) Params.AddIgnoredActor(*It);
    for (TActorIterator<AAHDropped> It(GetWorld()); It; ++It) Params.AddIgnoredActor(*It);
    return Params;
}

float UAHDyingComponent::FloorUnder(const FVector& At) const
{
    FHitResult Hit;
    const FVector Top = At + FVector(0.f, 0.f, 4.f);
    return GetWorld()->LineTraceSingleByChannel(Hit, Top, Top - FVector(0.f, 0.f, 900.f), ECC_Visibility, Ignoring()) ? static_cast<float>(Hit.ImpactPoint.Z) : static_cast<float>(At.Z) - 900.f;
}

float UAHDyingComponent::Room(const FVector& From, const FVector& To) const
{
    constexpr float Want = 108.f;
    FHitResult Hit;
    // over at head height, and down at the end of it
    if (GetWorld()->SweepSingleByChannel(Hit, From, From + To * Want, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(13.f), Ignoring()))
    {
        return static_cast<float>(Hit.Distance);
    }
    const FVector End = From + To * 92.f;
    const float Under = FloorUnder(End);
    return FMath::Abs(Under - Floor) < 30.f ? Want : 55.f;       // off an edge, or onto a table
}

void UAHDyingComponent::ChooseSide()
{
    const FVector Low(Eye.X, Eye.Y, Floor + FMath::Min(High, Kneeling));
    // round towards whoever it was, as far as you'd go
    float Wanted = YawFrom;
    if (Who.IsValid())
    {
        const float To = static_cast<float>((Who->GetActorLocation() - Eye).Rotation().Yaw);
        Wanted = YawFrom + FMath::Clamp(FMath::FindDeltaAngleDegrees(YawFrom, To), -80.f, 80.f);
    }
    const float Sent = Drift.IsNearlyZero(5.) ? 0.f : static_cast<float>(FVector::DotProduct(Drift.GetSafeNormal2D(), FRotationMatrix(FRotator(0.f, Wanted, 0.f)).GetUnitAxis(EAxis::Y)));
    const float Likes = FMath::Abs(Sent) > 0.25f ? FMath::Sign(Sent) : (FMath::RandBool() ? 1.f : -1.f);
    float Best = -1.e6f;
    for (const float Off : { 0.f, 30.f, -30.f, 60.f, -60.f, 90.f, -90.f })
    {
        for (const float S : { 1.f, -1.f })
        {
            const FVector To = FRotationMatrix(FRotator(0.f, Wanted + Off, 0.f)).GetUnitAxis(EAxis::Y) * S;
            const float Score = Room(Low, To) - 0.45f * FMath::Abs(Off) - (S * Likes < 0.f ? 14.f : 0.f);
            if (Score > Best)
            {
                Best = Score;
                Side = S;
                Way = To;
                YawTo = Wanted + Off;
            }
        }
    }
}

void UAHDyingComponent::Begin(AActor* By, float Rising)
{
    AMyFPSPawn* You = Cast<AMyFPSPawn>(GetOwner());
    Eyes = You ? You->FindComponentByClass<UCameraComponent>() : nullptr;
    if (!Eyes || Stage != EStage::No)
    {
        return;
    }
    Who = By == You ? nullptr : By;
    Eye = Eyes->GetComponentLocation();
    const FRotator Now = Eyes->GetComponentRotation();
    YawFrom = Now.Yaw;
    Pitch = FRotator::NormalizeAxis(Now.Pitch);
    Roll = FRotator::NormalizeAxis(Now.Roll);
    Ahead = Now.Vector();
    KeepZ = static_cast<float>(You->GetActorLocation().Z);
    Floor = FloorUnder(Eye);
    High = static_cast<float>(Eye.Z) - Floor;
    bStood = You->IsOnGround() && High < 230.f;
    Fall = bStood ? -30.f : FMath::Clamp(Rising, -1800.f, 200.f);
    Drift = You->GetPlanarVelocity().GetClampedToMaxSize(260.);
    if (Who.IsValid()) Drift += (You->GetActorLocation() - Who->GetActorLocation()).GetSafeNormal2D() * 45.;
    ChooseSide();
    RollEnd = FMath::FRandRange(87.f, 98.f);
    RollFrom = Roll;
    Stage = EStage::Knees;
}

bool UAHDyingComponent::GetFall(float& OutSide, float& OutOver, float& OutHigh, float& OutSince) const
{
    OutSide = Side;
    OutHigh = High;
    OutSince = Since;
    OutOver = Stage == EStage::Down || Stage == EStage::Sliding ? 1.f : Stage == EStage::Over ? FMath::Clamp((Angle - Begun) / (1.44f - Begun), 0.f, 1.f) : 0.f;
    return Stage != EStage::No;
}

float UAHDyingComponent::GetEyes() const
{
    if (Stage != EStage::Down)
    {
        return 1.f;
    }
    if (Since < 0.07f)
    {
        return 1.f - Since / 0.07f;                                          // that hurt
    }
    float Open = 0.84f * DyingEase(0.10f, 0.50f, Since);
    const float Slow = (Since - 1.45f) / 1.05f;
    if (Slow > 0.f && Slow < 1.f) Open *= 1.f - 0.93f * FMath::Pow(FMath::Sin(UE_PI * Slow), 0.8f);
    const float Going = ShutAfter - 1.0f;
    return Open * (1.f - DyingEase(Going, ShutAfter, Since));
}

bool UAHDyingComponent::GetLying(FVector& OutEye, FVector& OutAhead) const
{
    OutEye = Eye;
    OutAhead = FRotator(0.f, YawTo, 0.f).Vector();
    return Stage == EStage::Down;
}

void UAHDyingComponent::Land(float Speed)
{
    AMyFPSPawn* You = CastChecked<AMyFPSPawn>(GetOwner());
    const float Hard = FMath::Clamp(Speed / 420.f, 0.25f, 1.f);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, Eye, Hard, 2200.f);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Dirt"), 2), FVector(Eye.X, Eye.Y, Floor), Hard, FMath::FRandRange(0.55f, 0.65f), 2600.f);
    if (UBodycamLensComponent* Lens = You->GetBodycamLens()) Lens->ForceGlitch(0.9f * Hard, true);
    BounceSpeed = 46.f * Hard;
    RockSpeed = -Side * 95.f * Hard;
    if (UAHFxComponent* Fx = AHLimbs::Fx(this))
    {
        const FVector Mouth = Eye + Ahead.GetSafeNormal2D() * 11. + FVector(0.f, 0.f, 4.f);
        Fx->Blood(Mouth, Ahead.GetSafeNormal2D() * 90. + FVector(0.f, 0.f, 30.f), 9, 0.7f);
        Fx->Pool(Mouth, FMath::FRandRange(30.f, 38.f), 6.5f);
    }
    const AEnemy* Them = Cast<AEnemy>(Who.Get());
    ShutAfter = Them && !Them->IsDead() && FVector::Dist2D(Them->GetActorLocation(), Eye) < 330. ? EyesShutAfterThem : EyesShutAfter;
    Stage = EStage::Down;
    Since = 0.f;
}

bool UAHDyingComponent::Drive(float DeltaTime)
{
    AMyFPSPawn* You = Cast<AMyFPSPawn>(GetOwner());
    if (!You || !Eyes || Stage == EStage::No)
    {
        return true;
    }
    const float Dt = FMath::Clamp(DeltaTime, 0.f, 0.05f);
    Age += Dt;
    constexpr float G = 981.f;
    const FCollisionQueryParams Params = Ignoring();
    const FCollisionShape Skull = FCollisionShape::MakeSphere(8.f);
    FHitResult Hit;
    switch (Stage)
    {
    case EStage::Knees:
    {
        // the legs don't stop all at once: they give
        Fall -= G * (bStood ? 0.62f : 1.f) * Dt;
        if (bStood) Drift *= FMath::Exp(-2.2f * Dt);
        FVector Next = Eye + Drift * Dt + FVector(0.f, 0.f, Fall * Dt);
        if (GetWorld()->SweepSingleByChannel(Hit, Eye, FVector(Next.X, Next.Y, Eye.Z), FQuat::Identity, ECC_Visibility, Skull, Params))
        {
            Next.X = Eye.X;
            Next.Y = Eye.Y;
            Drift = FVector::ZeroVector;
        }
        Eye = Next;
        Floor = FloorUnder(Eye);
        High = static_cast<float>(Eye.Z) - Floor;
        Pitch = FMath::FInterpTo(Pitch, FMath::Min(Pitch, -16.f), Dt, 5.f);         // the chin comes down
        Roll = FMath::FInterpTo(Roll, Side * 7.f, Dt, 6.f);
        if (High <= Kneeling)
        {
            if (High < Lying + 20.f)
            {
                // you were on the floor already
                Land(-Fall);
                break;
            }
            Begun = Angle = 0.15f;
            Length = High / FMath::Cos(Angle);
            Turn = 0.9f + 0.10f * FMath::Clamp(static_cast<float>(FVector::DotProduct(Drift, Way)) / 20.f, 0.f, 6.f);
            Hinge = FVector(Eye.X, Eye.Y, Floor) - Way * (Length * FMath::Sin(Angle));
            RollFrom = Roll;
            Stage = EStage::Over;
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Dirt"), 2), Hinge, 0.6f, FMath::FRandRange(0.8f, 0.9f), 1800.f);
            You->AddViewKick(2.f);
        }
        break;
    }
    case EStage::Over:
    {
        // a pole on a hinge. There's nothing holding it up but how straight it is
        Turn += 1.25f * (G / Length) * FMath::Sin(Angle) * Dt;
        Angle += Turn * Dt;
        FVector Next = Hinge + Way * (Length * FMath::Sin(Angle)) + FVector(0.f, 0.f, Length * FMath::Cos(Angle));
        const float Far = FMath::Clamp((Angle - Begun) / (1.44f - Begun), 0.f, 1.f);
        Roll = FMath::Lerp(RollFrom, Side * RollEnd, FMath::Pow(Far, 0.92f));       // the neck's behind the shoulders, till it isn't
        Pitch = FMath::Lerp(-16.f, 7.f, DyingEase(0.2f, 1.f, Far));
        Floor = FloorUnder(FVector(Next.X, Next.Y, FMath::Max(Next.Z, Eye.Z)));
        if (GetWorld()->SweepSingleByChannel(Hit, Eye, Next, FQuat::Identity, ECC_Visibility, Skull, Params) && Hit.ImpactNormal.Z < 0.6)
        {
            // there's a wall. You go down it
            Fall = -Turn * Length * FMath::Sin(Angle);
            Eye = Hit.Location;
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, Eye, 0.6f, 1800.f);
            RockSpeed = -Side * 60.f;
            RollEnd = 64.f;
            bSat = true;
            Stage = EStage::Sliding;
            break;
        }
        High = static_cast<float>(Next.Z) - Floor;
        if (High <= Lying)
        {
            Next.Z = Floor + Lying;
            High = Lying;
            Eye = Next;
            Land(Turn * Length);
            break;
        }
        Eye = Next;
        break;
    }
    case EStage::Sliding:
    {
        Fall = FMath::Max(Fall - G * 0.4f * Dt, -190.f);
        Eye.Z += Fall * Dt;
        Floor = FloorUnder(Eye);
        High = static_cast<float>(Eye.Z) - Floor;
        Roll = FMath::FInterpTo(Roll, Side * RollEnd, Dt, 3.f);
        Pitch = FMath::FInterpTo(Pitch, -4.f, Dt, 3.f);
        if (High <= 27.f)
        {
            High = 27.f;
            Eye.Z = Floor + High;
            Land(-0.5f * Fall);
        }
        break;
    }
    case EStage::Down:
        Since += Dt;
        Roll = FMath::FInterpTo(Roll, Side * RollEnd, Dt, 5.f);
        Pitch = FMath::FInterpTo(Pitch, bSat ? -4.f : 7.f, Dt, 4.f);
        {
            const float When[5] = { 0.30f, 1.02f, 1.92f, 3.05f, ShutAfter + 0.45f };
            if (Beats < 5 && Since > When[Beats])
            {
                // it doesn't know yet
                if (USoundBase* Heart = AHRealism::GeneratedSound(TEXT("SW_F_Heart_02"))) UGameplayStatics::PlaySound2D(this, Heart, 0.95f - 0.13f * static_cast<float>(Beats), 0.92f - 0.045f * static_cast<float>(Beats));
                ++Beats;
            }
        }
        break;
    default:
        break;
    }

    // what's loose goes on moving for a bit: a head weighs five kilos
    {
        constexpr float K = 2.f * UE_PI * 2.6f;
        RockSpeed += (-Rock * K * K - RockSpeed * 0.9f * K) * Dt;
        Rock += RockSpeed * Dt;
        BounceSpeed -= G * 0.5f * Dt;
        Bounce = Stage == EStage::Down ? Bounce + BounceSpeed * Dt : 0.f;
        if (Bounce <= 0.f)
        {
            Bounce = 0.f;
            BounceSpeed = BounceSpeed < -14.f ? -0.3f * BounceSpeed : 0.f;
        }
    }

    // where you're facing
    const float Yaw = YawFrom + FMath::FindDeltaAngleDegrees(YawFrom, YawTo) * DyingEase(0.05f, 0.95f, Age);
    const FQuat Usual = FRotator(Pitch, Yaw, Roll + Rock).Quaternion();
    // two or three breaths, further apart
    const float Breath = Stage == EStage::Down ? FMath::Exp(-0.9f * Since) * FMath::Sin(Since * (5.2f - 0.7f * Since)) : 0.f;
    const FVector Now = Eye + FVector(0.f, 0.f, Bounce + 0.55f * Breath);
    if (Stage != EStage::Down)
    {
        Ahead = Usual.GetForwardVector();
    }
    else
    {
        // at whoever it was, and then at what's nearest: your own hand. Or them, if that's them
        const FVector Front = Usual.GetForwardVector();
        FVector Want = Front;
        if (Who.IsValid())
        {
            const AEnemy* Them = Cast<AEnemy>(Who.Get());
            const FVector Face = Them ? Them->GetFaceAt() : Who->GetActorLocation() + FVector(0.f, 0.f, 35.f);
            const bool bOver = Them && !Them->IsDead() && FVector::Dist2D(Them->GetActorLocation(), Now) < 150.;
            Near = FMath::FInterpTo(Near, bOver ? 1.f : 0.f, Dt, 2.4f);
            FaceFar = static_cast<float>(FVector::Dist(Face, Now));
            const FVector To = (FMath::Lerp(Who->GetActorLocation() + FVector(0.f, 0.f, 35.f), Face, Near) - Now).GetSafeNormal();
            const float Off = static_cast<float>(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(To, Front), -1., 1.))));
            Want = FMath::Lerp(Front, To, FMath::Clamp(FMath::Lerp(26.f, 38.f, Near) / FMath::Max(Off, 1.f), 0.f, 1.f)).GetSafeNormal();
        }
        const FVector Hand = (Front.GetSafeNormal2D() * 40. - FVector(0.f, 0.f, High * 0.5f)).GetSafeNormal();
        Want = FMath::Lerp(Want, Hand, DyingEase(1.75f, 2.7f, Since) * (1.f - Near)).GetSafeNormal();
        Ahead = FMath::VInterpNormalRotationTo(Ahead, Want, Dt, 26.f);
    }
    const FQuat View = Stage == EStage::Down ? FRotationMatrix::MakeFromXZ(Ahead, Usual.GetUpVector()).ToQuat() : Usual;

    // everything else that's you comes along: they stand over your head, not over where your feet were
    You->SetActorLocation(FVector(Now.X, Now.Y, KeepZ), false, nullptr, ETeleportType::TeleportPhysics);
    Eyes->SetWorldLocationAndRotation(Now, View);

    Look(You, Dt);
    return Stage == EStage::Down ? Since > ShutAfter + DarkFor : Age > 6.f;
}

void UAHDyingComponent::Look(AMyFPSPawn* You, float Dt)
{
    if (UBodycamLensComponent* Lens = Stage == EStage::Down ? You->GetBodycamLens() : nullptr)
    {
        // sharp on whoever it is; then on your hand; then on nothing. And the colour goes first
        const float Them = Who.IsValid() ? FMath::Clamp(FMath::Lerp(static_cast<float>(FVector::Dist(Who->GetActorLocation(), Eye)), FaceFar, Near), 45.f, 900.f) : 220.f;
        const float At = FMath::Lerp(FMath::Lerp(Them, 42.f, DyingEase(1.7f, 2.5f, Since) * (1.f - Near)), 16.f, DyingEase(ShutAfter - 0.8f, ShutAfter + 0.1f, Since));
        Lens->SetLast(At, FMath::Lerp(1.f, 0.22f, DyingEase(0.4f, 3.2f, Since)));
    }
    // and then you can't hear it either
    NextDull -= Dt;
    if (NextDull <= 0.f)
    {
        NextDull = 0.2f;
        AHRealism::DullHearing(this, Stage == EStage::Down ? FMath::Lerp(0.35f, 0.95f, DyingEase(0.f, 3.f, Since)) : 0.3f);
    }
}
