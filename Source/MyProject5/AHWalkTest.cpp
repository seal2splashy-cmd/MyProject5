// AHWalkTest.cpp

#include "AHWalkTest.h"
#include "AEnemy.h"
#include "AHDoor.h"
#include "AHPickup.h"
#include "MyFPSPawn.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"

namespace AHWalkLocal
{
    FAutoConsoleCommandWithWorld CmdWalkTest(TEXT("ah.WalkTest"), TEXT("Walks the player through every door and into everything, and logs what stops it"),
        FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
        {
            if (World) World->SpawnActor<AAHWalkTest>();
        }));

    void Move(float How)
    {
        if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("ah.TestMove"))) Var->Set(How, ECVF_SetByConsole);
    }
}
using namespace AHWalkLocal;

AAHWalkTest::AAHWalkTest()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;
}

void AAHWalkTest::BeginPlay()
{
    Super::BeginPlay();
    You = Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
    if (!You)
    {
        Destroy();
        return;
    }
    for (TActorIterator<AEnemy> It(GetWorld()); It; ++It) It->Destroy();
}

void AAHWalkTest::Begin()
{
    Collect();
    UE_LOG(LogTemp, Display, TEXT("[walk] %d things to try (the nav mesh took %.0f s)"), Tries.Num(), Waited);
    Now = -1;
    Finish(nullptr, false);
}

void AAHWalkTest::EndPlay(const EEndPlayReason::Type Reason)
{
    Move(0.f);
    Super::EndPlay(Reason);
}

bool AAHWalkTest::OnFloor(const FVector& Near, FVector& Out, float Reach) const
{
    const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    FNavLocation Found;
    if (!Nav || !Nav->ProjectPointToNavigation(Near, Found, FVector(Reach, Reach, 120.f)))
    {
        return false;
    }
    Out = Found.Location;
    return true;
}

void AAHWalkTest::Collect()
{
    // Doors, both ways
    TArray<FVector> Places;
    for (TActorIterator<AAHDoor> It(GetWorld()); It; ++It)
    {
        const FVector Mid = It->GetActorLocation(), Way = It->GetActorForwardVector();
        Places.Add(Mid);
        if (It->IsLocked())
        {
            UE_LOG(LogTemp, Display, TEXT("[walk] %s is locked"), *It->GetActorNameOrLabel());
            continue;
        }
        for (const float Side : { -1.f, 1.f })
        {
            FTry T;
            T.What = FString::Printf(TEXT("door %s %s"), *It->GetActorNameOrLabel(), Side < 0.f ? TEXT("forwards") : TEXT("backwards"));
            T.From = Mid + Way * (Side * 125.f);
            T.To = Mid - Way * (Side * 125.f);
            T.Thing = *It;
            Tries.Add(T);
        }
    }

    // Everywhere worth going, one after the other
    for (TActorIterator<AAHInteractable> It(GetWorld()); It; ++It)
    {
        if (!It->IsA<AAHDoor>()) Places.Add(It->GetActorLocation());
    }
    FVector At = You->GetActorLocation();
    while (Places.Num() > 0)
    {
        int32 Best = 0;
        for (int32 i = 1; i < Places.Num(); ++i) if (FVector::DistSquared(Places[i], At) < FVector::DistSquared(Places[Best], At)) Best = i;
        FTry T;
        T.Kind = 1;
        T.What = FString::Printf(TEXT("route to %.1f %.1f"), Places[Best].X / 100., -Places[Best].Y / 100.);
        if (OnFloor(At, T.From, 200.f) && OnFloor(Places[Best], T.To, 200.f)) Tries.Add(T);
        else UE_LOG(LogTemp, Display, TEXT("[walk] no floor near %.1f %.1f"), Places[Best].X / 100., -Places[Best].Y / 100.);
        At = Places[Best];
        Places.RemoveAtSwap(Best);
    }

    // Two of every kind of low thing, from whichever side has room
    TMap<UStaticMesh*, int32> Had;
    for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
    {
        UStaticMeshComponent* C = It->GetStaticMeshComponent();
        UStaticMesh* Shape = C ? C->GetStaticMesh() : nullptr;
        if (!Shape || C->GetCollisionEnabled() == ECollisionEnabled::NoCollision) continue;
        const FBox Box = C->Bounds.GetBox();
        if (Had.FindRef(Shape) >= 2 || Box.GetSize().Z > 130. || Box.GetSize().Z < 6. || Box.GetSize().GetMax() > 500.) continue;
        const FVector Mid(Box.GetCenter().X, Box.GetCenter().Y, Box.Min.Z);
        for (int32 k = 0; k < 8; ++k)
        {
            const FVector Dir = FRotator(0.f, It->GetActorRotation().Yaw + 90.f * static_cast<float>(k % 4) + (k > 3 ? 45.f : 0.f), 0.f).Vector();
            const double Out = Box.GetExtent().Size2D() + 55.;
            FVector From, To;
            FHitResult Wall;
            if (!OnFloor(Mid + Dir * Out, From, 25.f) || !OnFloor(Mid - Dir * Out, To, 25.f)) continue;
            FCollisionQueryParams Params(SCENE_QUERY_STAT(WalkTest), false, *It);
            Params.AddIgnoredActor(You);
            if (GetWorld()->SweepSingleByChannel(Wall, From + FVector(0., 0., 100.), To + FVector(0., 0., 100.), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(28.f), Params)) continue;
            FTry T;
            T.Kind = 2;
            T.What = FString::Printf(TEXT("%s (%.0f cm)"), *Shape->GetName(), Box.GetSize().Z);
            T.From = From;
            T.To = To;
            T.Thing = *It;
            Tries.Add(T);
            Had.FindOrAdd(Shape)++;
            break;
        }
    }
}

void AAHWalkTest::Start()
{
    const FTry& T = Tries[Now];
    Age = Stuck = 0.f;
    Leg = 0;
    bClimbed = false;
    Route = { T.From, T.To };
    if (T.Kind == 1)
    {
        // "there" is anywhere you could reach it from. The nearest bit of nav mesh to a thing's as likely as not the top of the cupboard it's in
        const auto Plan = [this](const FVector& A, const FVector& B)
        {
            const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), A, B);
            if (!Path || !Path->IsValid() || Path->IsPartial() || Path->PathPoints.Num() < 2) return false;
            Route = Path->PathPoints;
            return true;
        };
        bool bFound = false;
        for (const FVector& A : { Home, T.From })
        {
            if (bFound || A.IsZero()) continue;
            bFound = Plan(A, T.To);
            for (int32 k = 0; !bFound && k < 36; ++k)
            {
                FVector B;
                bFound = OnFloor(T.To + FRotator(0.f, 30.f * static_cast<float>(k % 12), 0.f).Vector() * (60.f + 45.f * static_cast<float>(k / 12)), B, 30.f) && Plan(A, B);
            }
        }
        if (!bFound)
        {
            Finish(TEXT("no way there"), true);
            return;
        }
    }
    const float Half = You->FindComponentByClass<UCapsuleComponent>()->GetScaledCapsuleHalfHeight();
    if (T.Kind != 1 || FVector::Dist2D(You->GetActorLocation(), Route[0]) > 12.)
    {
        You->SetActorLocation(Route[0] + FVector(0.f, 0.f, Half + 6.f), false, nullptr, ETeleportType::TeleportPhysics);
    }
    if (AAHDoor* Door = Cast<AAHDoor>(T.Thing.Get()))
    {
        if (!Door->IsOpen()) Door->OpenAwayFrom(T.From, false, You);
    }
    Leg = 1;
    Last = You->GetActorLocation();
    StartZ = static_cast<float>(Last.Z);
    Highest = 0.f;
}

FString AAHWalkTest::Blocker(const FVector& Towards) const
{
    const UCapsuleComponent* Body = You->FindComponentByClass<UCapsuleComponent>();
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(WalkBlock), false, You);
    const FVector At = You->GetActorLocation(), Dir = (Towards - At).GetSafeNormal2D();
    if (!GetWorld()->SweepSingleByChannel(Hit, At + FVector(0., 0., 3.), At + Dir * 60. + FVector(0., 0., 3.), FQuat::Identity, ECC_Pawn, Body->GetCollisionShape(-1.f), Params))
    {
        return TEXT("nothing I can see");
    }
    const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Hit.GetComponent());
    const float Feet = static_cast<float>(At.Z) - Body->GetScaledCapsuleHalfHeight();
    return FString::Printf(TEXT("%s [%s], %.0f cm up"), Hit.GetActor() ? *Hit.GetActor()->GetActorNameOrLabel() : TEXT("?"),
        Mesh && Mesh->GetStaticMesh() ? *Mesh->GetStaticMesh()->GetName() : *GetNameSafe(Hit.GetComponent()), Hit.ImpactPoint.Z - Feet);
}

void AAHWalkTest::Finish(const TCHAR* How, bool bBad)
{
    if (How && Tries.IsValidIndex(Now))
    {
        const FVector At = You->GetActorLocation();
        const FTry& T = Tries[Now];
        ++Done;
        if (bBad) ++Bad;
        else if (T.Kind == 1 && Route.Num() > 0) Home = Route.Last();
        if (bBad || T.Kind == 2)
        {
            UE_LOG(LogTemp, Display, TEXT("[walk] %s %s: %s, %.1f s, at %.2f %.2f, up %.0f%s%s"), bBad ? TEXT("BAD ") : TEXT("ok  "), *T.What, How, Age,
                At.X / 100., -At.Y / 100., Highest, bBad ? TEXT(" <- ") : TEXT(""), bBad && Route.IsValidIndex(Leg) ? *Blocker(Route[Leg]) : TEXT(""));
        }
        if (AAHDoor* Door = Cast<AAHDoor>(T.Thing.Get()); Door && T.What.EndsWith(TEXT("backwards")) && !bBad) Door->Close(You);
    }
    ++Now;
    if (Tries.IsValidIndex(Now))
    {
        Start();
        return;
    }
    UE_LOG(LogTemp, Display, TEXT("[walk] finished: %d tried, %d bad"), Done, Bad);
    Destroy();
}

void AAHWalkTest::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (!bBegun)
    {
        UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
        Waited += DeltaTime;
        if (You && Waited > 1.f && (!Nav || !Nav->IsNavigationBuildInProgress() || Waited > 400.f))
        {
            bBegun = true;
            Begin();
        }
        return;
    }
    if (!You || !Tries.IsValidIndex(Now) || !Route.IsValidIndex(Leg))
    {
        return;
    }
    Age += DeltaTime;
    const FVector At = You->GetActorLocation();
    Highest = FMath::Max(Highest, static_cast<float>(At.Z) - StartZ);
    if (Age < 0.9f && Tries[Now].Kind == 0)
    {
        Move(0.f);                  // the door's still swinging
        Last = At;
        return;
    }
    const FVector Aim = Route[Leg];
    if (FVector::Dist2D(At, Aim) < (Leg == Route.Num() - 1 ? 45.f : 12.f))
    {
        if (++Leg >= Route.Num())
        {
            Move(0.f);
            Finish(bClimbed ? TEXT("got over it") : TEXT("got there"), false);
        }
        return;
    }
    if (AController* Hands = You->GetController())
    {
        const FRotator Way((Aim - At).GetSafeNormal2D().Rotation());
        Hands->SetControlRotation(Way);
        You->SetActorRotation(Way);
    }
    Move(1.f);
    bClimbed |= You->IsClambering();
    // a shut door on the way: open it, as you would
    if (Tries[Now].Kind == 1)
    {
        for (TActorIterator<AAHDoor> It(GetWorld()); It; ++It)
        {
            if (!It->IsOpen() && !It->IsLocked() && FVector::Dist2D(It->GetActorLocation(), At) < 190.) It->OpenAwayFrom(At, false, You);
        }
    }
    Stuck = FVector::Dist2D(At, Last) > 14. || You->IsClambering() ? 0.f : Stuck + DeltaTime;
    if (Stuck == 0.f) Last = At;
    if (Tries[Now].Kind == 2 && Stuck > 0.5f && Stuck - DeltaTime <= 0.5f)
    {
        You->PressJump();
    }
    if (Stuck > 1.6f || Age > 90.f)
    {
        Move(0.f);
        Finish(Stuck > 1.6f ? TEXT("STUCK") : TEXT("took too long"), true);
    }
}
