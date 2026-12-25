// AHBlastDoor.cpp

#include "AHBlastDoor.h"
#include "AEnemy.h"
#include "AHFxComponent.h"
#include "AHTeke.h"
#include "AI/NavigationSystemBase.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"

namespace
{
    void Dress(UStaticMeshComponent* Part, const TCHAR* Name)
    {
        const TSoftObjectPtr<UStaticMesh> Mesh(FSoftObjectPath(FString::Printf(TEXT("/Game/AnomalyHunter/Hospital/Meshes/%s.%s"), Name, Name)));
        if (UStaticMesh* M = Mesh.LoadSynchronous())
        {
            Part->SetStaticMesh(M);
        }
    }
}

AAHBlastDoor::AAHBlastDoor()
{
    PrimaryActorTick.bCanEverTick = true;
    Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = Root;
    Frame = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Frame"));
    Frame->SetupAttachment(Root);
    Leaf = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Leaf"));
    Leaf->SetupAttachment(Root);
    Leaf->SetMobility(EComponentMobility::Movable);
    Leaf->SetCanEverAffectNavigation(false);
    for (UStaticMeshComponent* Part : { Frame.Get(), Leaf.Get() })
    {
        Part->SetCollisionProfileName(TEXT("BlockAll"));
    }
    for (int32 i = 0; i < 2; ++i)
    {
        Lamps[i] = CreateDefaultSubobject<UPointLightComponent>(i ? TEXT("LampB") : TEXT("LampA"));
        Lamps[i]->SetupAttachment(Root);
        Lamps[i]->SetRelativeLocation(FVector(0.f, i ? 34.f : -34.f, 242.f));
        Lamps[i]->SetIntensityUnits(ELightUnits::Candelas);
        Lamps[i]->SetIntensity(1.6f);
        Lamps[i]->SetLightColor(FLinearColor(1.f, 0.10f, 0.03f));
        Lamps[i]->SetAttenuationRadius(420.f);
        Lamps[i]->SetSourceRadius(5.f);
        Lamps[i]->SetCastShadows(false);
    }
    Fx = CreateDefaultSubobject<UAHFxComponent>(TEXT("Fx"));
}

void AAHBlastDoor::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Dress(Frame, TEXT("SM_AH_BlastDoorFrame"));
    Dress(Leaf, TEXT("SM_AH_BlastDoor"));
    Height = bStartUp ? UpHeight : 0.f;
    Place();
}

void AAHBlastDoor::BeginPlay()
{
    Super::BeginPlay();
    Height = bStartUp ? UpHeight : 0.f;
    Place();
    Leaf->SetCanEverAffectNavigation(!bStartUp);
    FNavigationSystem::UpdateComponentData(*Leaf);
}

void AAHBlastDoor::Place()
{
    Leaf->SetRelativeLocation(FVector(Judder, 0.f, Height));
}

void AAHBlastDoor::Toggle(AActor* By)
{
    if (Going == EGoing::Falling)
    {
        return;
    }
    const FVector At = GetActorLocation() + FVector(0.f, 0.f, 230.f);
    NextNoise = 0.f;
    Done.Reset();
    if (WouldDrop())
    {
        Going = EGoing::Falling;
        Release = ReleaseDelay;
        Speed = 0.f;
        Rest = 0.f;
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Metal"), 4), At, 0.9f, 0.6f, 3500.f);       // the catch letting go
        AEnemy::ReportNoise(this, At, 900.f, this);
    }
    else
    {
        Going = EGoing::Rising;
        Leaf->SetCanEverAffectNavigation(false);
        FNavigationSystem::UpdateComponentData(*Leaf);
        AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_BlastDoor_Motor"), 1), At, 1.f, 1.f, 4500.f);
    }
}

void AAHBlastDoor::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    // a lamp each side: steady while it's up, flashing while it moves
    const bool bLit = Going == EGoing::Still ? true : FMath::Fmod(Now, 0.5f) < 0.28f;
    for (UPointLightComponent* Lamp : Lamps)
    {
        Lamp->SetIntensity(bLit ? (Going == EGoing::Still ? 1.2f : 4.f) : 0.f);
    }
    if (Going == EGoing::Falling)
    {
        Release -= DeltaTime;
        if (Release > 0.f)
        {
            Judder = FMath::FRandRange(-0.4f, 0.4f);
            Place();
            return;
        }
        Judder = 0.f;
        Speed = FMath::Max(Speed, ThrowSpeed);
        Speed += 980.f * 0.92f * DeltaTime;         // the rails take a little of it
        Height -= Speed * DeltaTime;
        Under();
        if (Height <= Rest)
        {
            Height = Rest;
            Land(Speed);
        }
        Place();
    }
    else if (Going == EGoing::Rising)
    {
        Height = FMath::Min(Height + RiseSpeed * DeltaTime, UpHeight);
        Judder = FMath::FRandRange(-0.25f, 0.25f);
        NextNoise -= DeltaTime;
        if (NextNoise < 0.f)
        {
            NextNoise = 0.45f;
            AEnemy::ReportNoise(this, GetActorLocation() + FVector(0.f, 0.f, 60.f), MotorNoiseRange, this);
        }
        if (Height >= UpHeight)
        {
            Going = EGoing::Still;
            Judder = 0.f;
            AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Impact_Metal"), 4), GetActorLocation() + FVector(0.f, 0.f, 230.f), 0.8f, 0.7f, 3000.f);
        }
        Place();
    }
}

/** Whoever the bottom edge has come down on. */
void AAHBlastDoor::Under()
{
    const FTransform Here = GetActorTransform();
    for (TActorIterator<APawn> It(GetWorld()); It; ++It)
    {
        APawn* Pawn = *It;
        if (Done.Contains(Pawn))
        {
            continue;
        }
        if (AAHTeke* Teke = Cast<AAHTeke>(Pawn))
        {
            // she's long and low: is any of her, head to waist and what's behind it, across the threshold?
            const FVector A = Here.InverseTransformPosition(Teke->GetHeadPoint());
            FVector B = Here.InverseTransformPosition(Teke->GetWaistPoint());
            B += (B - A).GetSafeNormal() * 12.f;
            const float T = FMath::IsNearlyEqual(A.Y, B.Y) ? 0.5f : FMath::Clamp(static_cast<float>(A.Y / (A.Y - B.Y)), 0.f, 1.f);
            const FVector C = FMath::Lerp(A, B, T);
            if (FMath::Abs(C.Y) < 14.f && FMath::Abs(C.X) < HalfWidth && Height < C.Z + 11.f && !Teke->IsDead())
            {
                Done.Add(Pawn);
                Rest = 9.f;         // it doesn't quite close
                const FVector At = Here.TransformPosition(FVector(C.X, 0.f, 8.f));
                Teke->Crush(At, GetActorForwardVector());
                Fx->Blood(At, FVector(0.f, 0.f, 150.f) + GetActorRightVector() * 190.f, 26, 0.8f);
                Fx->Blood(At, FVector(0.f, 0.f, 150.f) - GetActorRightVector() * 190.f, 26, 0.8f);
                Fx->Pool(At + GetActorRightVector() * 22.f + FVector(0.f, 0.f, 20.f), 58.f, 14.f);
                Fx->Pool(At - GetActorRightVector() * 26.f + FVector(0.f, 0.f, 20.f), 44.f, 18.f);
            }
            continue;
        }
        const FVector P = Here.InverseTransformPosition(Pawn->GetActorLocation());
        const float Half = Pawn->GetSimpleCollisionHalfHeight(), Radius = Pawn->GetSimpleCollisionRadius();
        if (FMath::Abs(P.X) > HalfWidth || FMath::Abs(P.Y) > Radius * 0.7f || Height > P.Z + Half || Speed < 60.f)
        {
            continue;
        }
        Done.Add(Pawn);
        const FVector At = Pawn->GetActorLocation() + FVector(0.f, 0.f, Half * 0.6f);
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Break, At, 1.f, 3500.f);
        Fx->Blood(At, FVector(0.f, 0.f, -120.f), 24, 0.9f);
        const float Hurt = Cast<AMyFPSPawn>(Pawn) ? 70.f : 1000.f;
        UGameplayStatics::ApplyDamage(Pawn, Hurt, nullptr, this, UDamageType::StaticClass());
        // knocked out from under it, whichever side you were more on
        const FVector Out = GetActorRightVector() * (P.Y >= 0.f ? 1.f : -1.f) * (Radius + 14.f);
        Pawn->AddActorWorldOffset(Out, true);
    }
}

void AAHBlastDoor::Land(float At)
{
    Going = EGoing::Still;
    Speed = 0.f;
    const FVector Foot = GetActorLocation();
    USoundBase* Slam = AHRealism::RandomVariant(TEXT("SW_BlastDoor_Slam"), 2);
    AHRealism::PlayAt(this, Slam ? Slam : AHRealism::RandomVariant(TEXT("SW_Door_Slam"), 1), Foot + FVector(0.f, 0.f, 30.f), 1.f, Slam ? 1.f : 0.6f, 6000.f);
    AEnemy::ReportNoise(this, Foot, SlamNoiseRange, this);
    for (int32 i = 0; i < 16; ++i)
    {
        const float Side = i % 2 ? 1.f : -1.f;
        const FVector P = Foot + GetActorForwardVector() * FMath::FRandRange(-HalfWidth, HalfWidth) + GetActorRightVector() * Side * 10.f + FVector(0.f, 0.f, 4.f);
        Fx->Puff(P, GetActorRightVector() * Side * FMath::FRandRange(40.f, 130.f) + FVector(0.f, 0.f, FMath::FRandRange(5.f, 30.f)), 8.f, FMath::FRandRange(38.f, 70.f), FMath::FRandRange(0.8f, 1.9f), 0.22f, FLinearColor(0.42f, 0.40f, 0.36f));
    }
    if (Rest < 1.f)
    {
        Fx->Sparks(Foot + GetActorForwardVector() * FMath::FRandRange(-60.f, 60.f) + FVector(0.f, 0.f, 2.f), FVector::UpVector, 14, 420.f);
    }
    if (AMyFPSPawn* You = Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(this, 0)))
    {
        const float Far = static_cast<float>(FVector::Dist(You->GetActorLocation(), Foot));
        You->AddViewKick(FMath::Clamp(1.f - Far / 1400.f, 0.f, 1.f) * 7.f * FMath::Clamp(At / 500.f, 0.3f, 1.f));
    }
    Leaf->SetCanEverAffectNavigation(true);
    FNavigationSystem::UpdateComponentData(*Leaf);
}

// ------------------------------------------------------------------ the button

AAHBlastPanel::AAHBlastPanel()
{
    Box = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Box"));
    RootComponent = Box;
    Box->SetCollisionProfileName(TEXT("BlockAll"));
    Box->SetCanEverAffectNavigation(false);
    InteractRange = 190.f;
}

void AAHBlastPanel::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Dress(Box, TEXT("SM_AH_BlastPanel"));
}

FString AAHBlastPanel::GetPrompt(const AMyFPSPawn* User) const
{
    if (!Door)
    {
        return TEXT("Nothing happens");
    }
    return Door->IsFalling() ? FString() : Door->WouldDrop() ? TEXT("Drop the door") : TEXT("Raise the door");
}

void AAHBlastPanel::Interact(AMyFPSPawn* User)
{
    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Torch_Click"), 1), GetActorLocation(), 1.f, 0.6f, 900.f);
    if (Door)
    {
        Door->Toggle(User);
    }
}
