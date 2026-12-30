// AHMemory.cpp

#include "AHMemory.h"
#include "AEnemy.h"
#include "AHArchive.h"
#include "AHDoor.h"
#include "AHFarm.h"
#include "AHInteractable.h"
#include "AHLift.h"
#include "AHLockdown.h"
#include "AHQuarters.h"
#include "MeleeWeapon.h"
#include "MyFPSPawn.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

namespace
{
    AMyFPSPawn* MemYou(const UWorld* World)
    {
        return World ? Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(World, 0)) : nullptr;
    }

    /** Things that can be gone by the time you're back: people, what was lying about, papers, keys. */
    bool CanBeGone(const AActor* It)
    {
        return It && It->IsNetStartupActor() && (It->IsA<AEnemy>() || It->IsA<AAHInteractable>()) && !It->IsA<AAHDoor>() && !It->IsA<AAHLift>();
    }

    /** Whatever's running this floor, asked or told. */
    template <typename F> void EachFloor(UWorld* World, F Do)
    {
        if (AAHRoutine* It = AAHRoutine::Get(World)) Do(*It);
        if (AAHFarm* It = AAHFarm::Get(World)) Do(*It);
        if (AAHArchive* It = AAHArchive::Get(World)) Do(*It);
        if (AAHLockdown* It = AAHLockdown::Get(World)) Do(*It);
        for (TActorIterator<AAHFuseBox> It(World); It; ++It) Do(**It);
    }

    FAutoConsoleCommandWithWorldAndArgs CmdMark(TEXT("ah.Mark"), TEXT("Remember it from here: dying brings you back to now"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { UAHMemory::Mark(World); }));

    FAutoConsoleCommandWithWorldAndArgs CmdKit(TEXT("ah.Kit"), TEXT("What's on you, in the log"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
        {
            const AMyFPSPawn* You = MemYou(World);
            if (!You) return;
            FAHKit K;
            You->Pack(K);
            FString Held;
            for (const TSubclassOf<AMeleeWeapon>& One : K.Weapons) Held += GetNameSafe(One) + TEXT(" ");
            UE_LOG(LogTemp, Log, TEXT("[memory] health %.0f, food %.0f, torch %d at %.0f%%, gun %d: %d%s in it and %d magazines, %d fuses, %s"), K.Health, K.Food, K.bTorch ? 1 : 0, K.Battery * 100.f,
                K.bGun ? 1 : 0, K.InGun, K.bRound ? TEXT("+1") : TEXT(""), K.Mags.Num(), K.Fuses, *Held);
        }));
}

UAHMemory* UAHMemory::Get(const UObject* Context)
{
    const UGameInstance* GI = Context ? UGameplayStatics::GetGameInstance(Context) : nullptr;
    return GI ? GI->GetSubsystem<UAHMemory>() : nullptr;
}

void UAHMemory::Mark(const UObject* Context)
{
    UAHMemory* It = Get(Context);
    UWorld* World = Context ? Context->GetWorld() : nullptr;
    if (!It || !World || It->bTaking) return;
    It->bTaking = true;
    World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(It, [It, Weak = TWeakObjectPtr<UWorld>(World)]()
    {
        It->bTaking = false;
        if (UWorld* Here = Weak.Get()) It->Take(Here);
    }));
}

void UAHMemory::Take(UWorld* World)
{
    const AMyFPSPawn* You = MemYou(World);
    if (!You || You->IsDead() || You->IsInScene()) return;
    Level = UGameplayStatics::GetCurrentLevelName(World);
    Trail = Been;
    Trail.Add({ You->GetFeetLocation(), static_cast<float>(You->GetControlRotation().Yaw) });
    You->Pack(Had);
    SoFar.Reset();
    EachFloor(World, [this](auto& Floor) { Floor.Keep(SoFar); });
    There.Reset();
    Unlocked.Reset();
    for (TActorIterator<AActor> It(World); It; ++It)
    {
        if (const AAHDoor* Door = Cast<AAHDoor>(*It))
        {
            if (!Door->IsLocked()) Unlocked.Add(Door->GetFName());
        }
        else if (CanBeGone(*It))
        {
            const AEnemy* Somebody = Cast<AEnemy>(*It);
            if (!Somebody || !Somebody->IsDead()) There.Add(It->GetFName());
        }
    }
    bMark = true;
    MarkedIn = World;
    MarkedAt = World->GetTimeSeconds();
    UE_LOG(LogTemp, Log, TEXT("[memory] %s: %d things so far, %d still there"), *Level, SoFar.Num(), There.Num());
}

bool UAHMemory::HasMark(const UObject* Context) const
{
    return bMark && Level == UGameplayStatics::GetCurrentLevelName(Context);
}

void UAHMemory::Forget()
{
    bMark = bBrought = bTaking = false;
    SoFar.Reset();
    There.Reset();
    Unlocked.Reset();
}

void UAHMemory::Leave(const AMyFPSPawn* You)
{
    if (!You) return;
    Forget();
    You->Pack(Brought);
    bBrought = true;
}

float UAHMemory::GetMarkAge(const UWorld* World) const
{
    return World && MarkedIn.Get() == World ? static_cast<float>(World->GetTimeSeconds() - MarkedAt) : 1000.f;
}

void UAHMemory::Passing(const AMyFPSPawn* You)
{
    if (!You || You->IsDead() || You->IsInScene() || You->IsGrabbed() || You->IsClambering() || !You->IsPlanted()) return;
    const FVector Feet = You->GetFeetLocation();
    if (Been.Num() && FVector::Dist(Been.Last().Feet, Feet) < 380.) return;
    if (Been.Num() >= 40) Been.RemoveAt(0);
    Been.Add({ Feet, static_cast<float>(You->GetControlRotation().Yaw) });
}

bool UAHMemory::IsClear(const AMyFPSPawn* You, const FPlace& At) const
{
    const FVector Eyes = At.Feet + FVector(0.f, 0.f, 155.f);
    for (TActorIterator<AEnemy> It(You->GetWorld()); It; ++It)
    {
        if (It->IsDead() || It->IsHidden() || It->IsActorBeingDestroyed()) continue;
        const double Far = FVector::Dist(It->GetActorLocation(), At.Feet);
        if (Far > 900.) continue;
        if (Far < 330.) return false;
        FHitResult Hit;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(MemoryClear), false, *It);
        Params.AddIgnoredActor(You);
        if (!You->GetWorld()->LineTraceSingleByChannel(Hit, It->GetPawnViewLocation(), Eyes, ECC_Visibility, Params)) return false;
    }
    return true;
}

void UAHMemory::Wake(AMyFPSPawn* You)
{
    bTaking = false;
    Been.Reset();
    if (!You || (!HasMark(You) && !bBrought)) return;
    You->GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, Who = TWeakObjectPtr<AMyFPSPawn>(You)]()
    {
        if (AMyFPSPawn* It = Who.Get()) Restore(It);
    }));
    if (HasMark(You)) You->Waken();
}

void UAHMemory::Restore(AMyFPSPawn* You)
{
    UWorld* World = You->GetWorld();
    if (!HasMark(You))
    {
        // up the lift with what you had. It's a long way up: you've had time to see to the worst of it
        FAHKit Kit = Brought;
        Kit.Health = FMath::Max(Kit.Health, 65.f);
        Kit.Battery = FMath::Max(Kit.Battery, 0.5f);
        Kit.Fuses = 0;
        if (Kit.bGun && Kit.InGun + (Kit.bRound ? 1 : 0) < 6 && Kit.Mags.Num() == 0) Kit.Mags.Add(8);
        You->Unpack(Kit);
        return;
    }
    for (TActorIterator<AActor> It(World); It; ++It)
    {
        if (AAHDoor* Door = Cast<AAHDoor>(*It))
        {
            if (Door->IsLocked() && Unlocked.Contains(Door->GetFName())) Door->SetLocked(false);
        }
        else if (CanBeGone(*It) && !There.Contains(It->GetFName()))
        {
            It->Destroy();
        }
    }
    EachFloor(World, [this](auto& Floor) { Floor.Back(SoFar); });
    FAHKit Kit = Had;
    Kit.Health = FMath::Max(Kit.Health, 55.f);
    You->Unpack(Kit);
    // where you were, unless that's somebody's. Then back the way you came, till it isn't
    int32 Which = Trail.Num() - 1;
    while (Which >= 0 && !IsClear(You, Trail[Which])) --Which;
    if (Which >= 0) You->StandAt(Trail[Which].Feet, Trail[Which].Yaw);
    if (const APlayerController* PC = Cast<APlayerController>(You->GetController()); PC && PC->PlayerCameraManager)
    {
        PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, 1.8f, FLinearColor::Black);
    }
    UE_LOG(LogTemp, Log, TEXT("[memory] back on %s, %s"), *Level, Which < 0 ? TEXT("by the way in") : Which == Trail.Num() - 1 ? TEXT("where you were") : *FString::Printf(TEXT("%.0f m back"), FVector::Dist(Trail[Which].Feet, Trail.Last().Feet) / 100.));
}
