#include "AHDamp.h"
#include "Components/DecalComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RealismUtils.h"

namespace AHDamp
{
    static constexpr float Near = 1700.f, Gravity = 981.f;
    static TArray<TWeakObjectPtr<AAHCold>> Colds;
    static UMaterialInterface* Look(const TCHAR* Name)
    {
        return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/AnomalyHunter/Surfaces/Air/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
    }
}

AAHDrip::AAHDrip()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent->SetMobility(EComponentMobility::Static);
}

UStaticMeshComponent* AAHDrip::Bead()
{
    UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
    C->SetMobility(EComponentMobility::Movable);
    C->SetUsingAbsoluteLocation(true);
    C->SetUsingAbsoluteRotation(true);
    C->SetUsingAbsoluteScale(true);
    C->SetStaticMesh(Ball);
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->SetCastShadow(false);
    C->bAffectDistanceFieldLighting = false;
    C->bVisibleInRayTracing = false;
    if (UMaterialInterface* Water = AHDamp::Look(TEXT("M_AH_Drop"))) C->SetMaterial(0, Water);
    C->SetupAttachment(RootComponent);
    C->RegisterComponent();
    C->SetVisibility(false);
    return C;
}

UDecalComponent* AAHDrip::Mark(const TCHAR* Name, const FVector& At, bool bCeiling, float Radius, int32 Order, TObjectPtr<UMaterialInstanceDynamic>& Out)
{
    UMaterialInterface* Mat = AHDamp::Look(Name);
    if (!Mat) return nullptr;
    Out = UMaterialInstanceDynamic::Create(Mat, this);
    Out->SetScalarParameterValue(TEXT("Radius"), Radius);
    Out->SetScalarParameterValue(TEXT("Seed"), Look);
    UDecalComponent* D = UGameplayStatics::SpawnDecalAtLocation(this, Out, FVector(6.f, Radius, Radius), At,
        FVector(0.f, 0.f, bCeiling ? 1.f : -1.f).Rotation() + FRotator(0.f, 0.f, FMath::Fmod(Look * 77.f, 360.f)), 0.f);
    if (D)
    {
        D->SetSortOrder(Order);
        D->SetFadeScreenSize(0.002f);
    }
    return D;
}

void AAHDrip::BeginPlay()
{
    Super::BeginPlay();
    FRandomStream R(GetTypeHash(GetActorLocation()));
    Look = R.FRandRange(0.f, 40.f);
    Wait = R.FRandRange(0.2f, Every);

    const FVector Here = GetActorLocation();
    FCollisionQueryParams Q(SCENE_QUERY_STAT(AHDrip), true, this);
    FHitResult Up, Down;
    const FVector Mid = Here - FVector(0.f, 0.f, 60.f);
    if (!GetWorld()->LineTraceSingleByChannel(Down, Mid, Mid - FVector(0.f, 0.f, 1600.f), ECC_Visibility, Q))
    {
        UE_LOG(LogTemp, Warning, TEXT("%s: nothing under it"), *GetName());
        SetActorTickEnabled(false);
        return;
    }
    From = GetWorld()->LineTraceSingleByChannel(Up, Mid, Mid + FVector(0.f, 0.f, 200.f), ECC_Visibility, Q) ? Up.ImpactPoint : Here;
    To = Down.ImpactPoint;
    Mark(TEXT("M_AH_Wet"), To, false, Puddle * 1.7f, -90, Stain);
    if (!bSoft) Mark(TEXT("M_AH_Rings"), To, false, Puddle, -80, Rings);
    Mark(TEXT("M_AH_Wet"), From, true, FMath::Min(Puddle * 0.9f, 45.f), -90, Above);
    Drop = Bead();
    for (int32 i = 0; i < 4; ++i) Spray.Add(Bead());
    SprayAt.SetNumZeroed(Spray.Num());
    SprayVel.SetNumZeroed(Spray.Num());
    bReady = true;
    UE_LOG(LogTemp, Log, TEXT("%s: %.0f cm onto %s, wet %d, rings %d"), *GetName(), From.Z - To.Z, *GetNameSafe(Down.GetActor()), Stain != nullptr, Rings != nullptr);
}

bool AAHDrip::IsWet(const UWorld* World, const FVector& Foot)
{
    for (TActorIterator<AAHDrip> It(World); It; ++It)
    {
        const FVector To = It->GetActorLocation() - Foot;
        if (!It->bSoft && FMath::Abs(To.Z) < 600. && To.SizeSquared2D() < FMath::Square(It->Puddle * 0.8f)) return true;
    }
    return false;
}

void AAHDrip::Land()
{
    RingAge[NextRing] = 0.f;
    NextRing ^= 1;
    for (int32 i = 0; i < Spray.Num(); ++i)
    {
        const float A = FMath::FRandRange(0.f, UE_TWO_PI), Out = FMath::FRandRange(18.f, 55.f);
        SprayAt[i] = To + FVector(0.f, 0.f, 0.3f);
        SprayVel[i] = FVector(FMath::Cos(A) * Out, FMath::Sin(A) * Out, FMath::FRandRange(50.f, 125.f)) * (bSoft ? 0.4f : 1.f);
        const float S = FMath::FRandRange(0.0010f, 0.0022f);
        Spray[i]->SetWorldScale3D(FVector(S));
        Spray[i]->SetVisibility(true);
    }
    const float Hard = FMath::Clamp(Speed / 800.f, 0.4f, 1.1f);
    AHRealism::PlayAt(this, AHRealism::RandomVariant(bSoft ? TEXT("SW_Drip_Soft") : TEXT("SW_Drip_Water"), bSoft ? 2 : 5), To, (bSoft ? 0.22f : 0.34f) * Hard, FMath::FRandRange(0.93f, 1.07f), bSoft ? 900.f : 1700.f);
}

void AAHDrip::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (!bReady) { SetActorTickEnabled(false); return; }
    const APawn* You = UGameplayStatics::GetPlayerPawn(this, 0);
    const bool bWas = bNear;
    bNear = You && FVector::DistSquared(You->GetActorLocation(), To) < FMath::Square(AHDamp::Near);
    if (bNear != bWas) SetActorTickInterval(bNear ? 0.f : 0.6f);
    if (!bNear)
    {
        if (bWas) { Drop->SetVisibility(false); for (UStaticMeshComponent* S : Spray) S->SetVisibility(false); bFalling = false; }
        return;
    }
    DeltaTime = FMath::Min(DeltaTime, 0.05f);

    if (bFalling)
    {
        Speed += AHDamp::Gravity * DeltaTime;
        Fallen += Speed * DeltaTime;
        const float Far = static_cast<float>(From.Z - To.Z);
        if (Fallen >= Far)
        {
            bFalling = false;
            Drop->SetVisibility(false);
            Wait = Every * FMath::FRandRange(0.93f, 1.07f);     // a leak's got a pulse of its own, and it's nearly regular
            Land();
        }
        else
        {
            // as long as the eye would smear it
            const float Long = FMath::Clamp(Speed * 0.011f, 0.5f, 7.f);
            Drop->SetWorldLocation(From - FVector(0.f, 0.f, Fallen));
            Drop->SetWorldScale3D(FVector(0.0030f, 0.0030f, Long * 0.01f));
        }
    }
    else
    {
        Wait -= DeltaTime;
        if (Wait <= 0.f)
        {
            bFalling = true;
            Fallen = Speed = 0.f;
        }
        else if (Wait < 1.4f)
        {
            // it gathers, and then its own weight starts to pull it out of shape
            const float A = 1.f - Wait / 1.4f, Fat = 0.0020f + 0.0032f * A, Tall = Fat * (0.55f + 0.75f * A * A * A);
            Drop->SetWorldLocation(From - FVector(0.f, 0.f, Tall * 42.f));
            Drop->SetWorldScale3D(FVector(Fat, Fat, Tall));
            if (!Drop->GetVisibleFlag()) Drop->SetVisibility(true);
        }
    }

    for (int32 i = 0; i < Spray.Num(); ++i)
    {
        if (!Spray[i]->GetVisibleFlag()) continue;
        SprayVel[i].Z -= AHDamp::Gravity * DeltaTime;
        SprayAt[i] += SprayVel[i] * DeltaTime;
        if (SprayAt[i].Z < To.Z) Spray[i]->SetVisibility(false);
        else Spray[i]->SetWorldLocation(SprayAt[i]);
    }

    if (Rings && FMath::Min(RingAge[0], RingAge[1]) < 4.f)
    {
        RingAge[0] += DeltaTime;
        RingAge[1] += DeltaTime;
        Rings->SetScalarParameterValue(TEXT("AgeA"), RingAge[0]);
        Rings->SetScalarParameterValue(TEXT("AgeB"), RingAge[1]);
    }
}

AAHCold::AAHCold()
{
    PrimaryActorTick.bCanEverTick = false;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent->SetMobility(EComponentMobility::Static);
}

void AAHCold::BeginPlay()
{
    Super::BeginPlay();
    AHDamp::Colds.RemoveAll([](const TWeakObjectPtr<AAHCold>& C) { return !C.IsValid(); });
    AHDamp::Colds.Add(this);
}

void AAHCold::EndPlay(const EEndPlayReason::Type Reason)
{
    AHDamp::Colds.Remove(this);
    Super::EndPlay(Reason);
}

float AAHCold::At(const UWorld* World, const FVector& Where)
{
    float Most = 0.f;
    for (const TWeakObjectPtr<AAHCold>& W : AHDamp::Colds)
    {
        const AAHCold* C = W.Get();
        if (!C || C->GetWorld() != World) continue;
        const FVector In = C->Half - (Where - C->GetActorLocation()).GetAbs();
        Most = FMath::Max(Most, C->Cold * FMath::Clamp(static_cast<float>(In.GetMin()) / 150.f + 0.35f, 0.f, 1.f));
    }
    return Most;
}
