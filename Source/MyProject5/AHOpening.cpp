// AHOpening.cpp

#include "AHOpening.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

namespace
{
    TAutoConsoleVariable<int32> CVarSkipOpening(TEXT("ah.SkipOpening"), 0,
        TEXT("1 = start standing next to the operating table."));

    const FName TagLamp(TEXT("AH_OpeningLamp"));

    struct FCue { float Time; const TCHAR* Sound; float Volume; float Pitch; };

    const FCue DarkCues[] = {
        { 1.6f, TEXT("SW_Blood_Drip"),   0.7f,  0.9f },
        { 3.0f, TEXT("SW_Player_Hurt"),  0.35f, 0.8f },
        { 4.3f, TEXT("SW_Blood_Drip"),   0.7f,  0.95f },
        { 5.2f, TEXT("SW_Player_Hurt"),  0.7f,  0.86f },
    };
    const FCue RiseCues[] = {
        { 0.35f, TEXT("SW_Player_Hurt"),    0.8f,  0.92f },
        { 1.2f,  TEXT("SW_Flesh_Squeeze"),  0.35f, 0.9f },     // peeling off the vinyl
        { 2.1f,  TEXT("SW_Bone_Snap"),      0.30f, 1.15f },    // a back that hasn't moved in years
        { 4.3f,  TEXT("SW_Cloth_Grab"),     0.6f,  0.9f },
        { 5.05f, TEXT("SW_Footstep_Concrete"), 1.f, 0.9f },
        { 5.25f, TEXT("SW_Player_Hurt"),    1.f,   0.95f },
        { 5.45f, TEXT("SW_Footstep_Concrete"), 0.8f, 1.f },
    };

    /** The way up: seconds, eyes (cm, in the actor's space), pitch, yaw, roll. The last one is replaced by standing. */
    struct FKeyPose { float T; float X, Y, Z; float Pitch, Yaw, Roll; };
    const FKeyPose Rise[] = {
        { 0.0f, -73.f, 0.f,  98.f,   74.f,  0.f,   0.f },
        { 0.6f, -69.f, 0.f,  103.f,  58.f,  3.f,  -4.f },      // the head comes up first
        { 1.2f, -57.f, -2.f, 119.f,  22.f, -3.f,   3.f },
        { 1.9f, -20.f, -5.f, 147.f, -20.f, -8.f,  -3.f },      // sitting, and looking at what's been done
        { 3.1f, -11.f, -8.f, 149.f, -42.f, -22.f,  6.f },
        { 3.9f,  14.f, -28.f, 148.f, -20.f, -62.f, -5.f },     // legs over the side
        { 4.7f,  30.f, -60.f, 139.f, -30.f, -84.f,  4.f },
        { 5.1f,  33.f, -88.f, 143.f, -36.f, -80.f, -7.f },     // feet on cold tiles
        { 5.6f,  36.f, -93.f, 122.f, -22.f, -70.f,  9.f },     // and the knees go
        { 6.6f,  38.f, -95.f, 138.f, -26.f, -46.f, -5.f },
        { 7.6f,  36.f, -94.f, 146.f, -10.f, -8.f,   2.f },
        { 8.6f,  36.f, -94.f, 148.f,  -2.f, 26.f,   0.f },      // the way out
    };
    constexpr int32 NumRise = UE_ARRAY_COUNT(Rise);
    constexpr float RiseSeconds = 8.6f;

    /** A smooth curve through the values, however unevenly they're spaced in time. */
    template <typename FGet>
    float Along(float T, FGet Get)
    {
        int32 i = 0;
        while (i < NumRise - 2 && T > Rise[i + 1].T) ++i;
        const float Span = Rise[i + 1].T - Rise[i].T;
        auto Slope = [&Get](int32 k)
        {
            return k <= 0 || k >= NumRise - 1 ? 0.f : (Get(k + 1) - Get(k - 1)) / (Rise[k + 1].T - Rise[k - 1].T);
        };
        return FMath::CubicInterp(Get(i), Slope(i) * Span, Get(i + 1), Slope(i + 1) * Span, FMath::Clamp((T - Rise[i].T) / Span, 0.f, 1.f));
    }

    /** Eyelids: they fall shut again twice before they stay up. */
    float Lids(float T)
    {
        auto Blink = [T](float Up, float Down, float Height)
        {
            return Height * FMath::SmoothStep(Up, Up + 0.7f, T) * (1.f - FMath::SmoothStep(Down, Down + 0.35f, T));
        };
        return FMath::Max3(Blink(0.f, 0.9f, 0.22f), Blink(1.7f, 3.1f, 0.5f), FMath::SmoothStep(4.0f, 5.6f, T));
    }
}

AAHOpening::AAHOpening()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

AAHOpening* AAHOpening::Running(const UObject* WorldContext)
{
    UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
    if (World)
    {
        for (TActorIterator<AAHOpening> It(World); It; ++It)
        {
            if (It->Part != EPart::Waiting && It->Part != EPart::Done)
            {
                return *It;
            }
        }
    }
    return nullptr;
}

void AAHOpening::Say(const TCHAR* Sound, float Volume, float Pitch) const
{
    if (const AMyFPSPawn* Player = Pawn.Get())
    {
        AHRealism::PlayOwn(this, AHRealism::RandomVariant(Sound, 4), Player->GetPawnViewLocation(), Volume,
            Pitch * FMath::FRandRange(0.97f, 1.03f));
    }
}

void AAHOpening::Begin(AMyFPSPawn* Player)
{
    Pawn = Player;
    if (bStartUnarmed)
    {
        Player->StartUnarmed();
    }
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        if (It->ActorHasTag(TagLamp))
        {
            Lamp.Add(*It);
        }
    }
    Player->BeginScene();
    if (CVarSkipOpening.GetValueOnGameThread() != 0)
    {
        bLampDead = true;
        Finish();
        return;
    }
    Part = EPart::Dark;
    PartTime = 0.f;
}

void AAHOpening::Finish()
{
    if (AMyFPSPawn* Player = Pawn.Get())
    {
        Player->EndScene(GetActorTransform().TransformPosition(StandAt), GetActorRotation().Yaw + Rise[NumRise - 1].Yaw);
    }
    EyesOpen = 1.f;
    Part = EPart::Done;
    UpdateLamp(0.f);
}

FString AAHOpening::GetPrompt() const
{
    if (Part == EPart::Strapped && PartTime > 1.2f)
    {
        return Pulls == 0 ? TEXT("Click to pull your arm free") : (Pulls < PullsNeeded ? TEXT("Harder") : FString());
    }
    return FString();
}

void AAHOpening::Pull()
{
    AMyFPSPawn* Player = Pawn.Get();
    if (!Player || PartTime - LastPull < 0.32f)
    {
        return;     // an arm can only be thrown at it so fast
    }
    LastPull = PartTime;
    ++Pulls;
    const float Effort = static_cast<float>(Pulls) / PullsNeeded;
    JerkVel += FMath::Lerp(26.f, 48.f, Effort);
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Grab, Player->GetPawnViewLocation(), Effort, 900.f);
    Say(TEXT("SW_Door_Locked"), 0.35f, 1.35f);      // the buckle
    if (Pulls % 2 == 0)
    {
        Say(TEXT("SW_Player_Hurt"), FMath::Lerp(0.45f, 1.f, Effort), 0.95f);
    }
    if (Pulls >= PullsNeeded)
    {
        Say(TEXT("SW_Flesh_Tear"), 0.8f, 1.2f);
        Say(TEXT("SW_Light_Pop"), 1.f, 0.9f);       // and the lamp goes with it
        bLampDead = true;
        Part = EPart::GettingUp;
        PartTime = -0.9f;                           // a moment of lying there in the dark
        Cue = 0;
    }
}

void AAHOpening::UpdateLamp(float DeltaTime)
{
    // A failing lamp: mostly nearly there, with drops, and the odd moment of nothing
    LampNoise += DeltaTime;
    float Want = 0.75f + 0.25f * FMath::PerlinNoise1D(LampNoise * 7.f);
    if (FMath::PerlinNoise1D(LampNoise * 2.3f + 40.f) > 0.32f)
    {
        Want *= FMath::PerlinNoise1D(LampNoise * 23.f) > 0.f ? 0.15f : 0.9f;
    }
    if (bLampDead)
    {
        Want = 0.f;
    }
    LampLevel = FMath::FInterpTo(LampLevel, Want, DeltaTime, Want < LampLevel ? 30.f : 12.f);
    Lamp.Set(bLampDead && DeltaTime <= 0.f ? 0.f : LampLevel);
}

void AAHOpening::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (!bEnabled || Part == EPart::Done)
    {
        return;
    }
    if (Part == EPart::Waiting)
    {
        if (AMyFPSPawn* Player = Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(this, 0)))
        {
            Begin(Player);
        }
        return;
    }
    AMyFPSPawn* Player = Pawn.Get();
    if (!Player || Player->IsDead())
    {
        Part = EPart::Done;
        return;
    }

    PartTime += DeltaTime;
    UpdateLamp(DeltaTime);

    auto PlayCues = [this](const FCue* Cues, int32 Num)
    {
        while (Cue < Num && PartTime >= Cues[Cue].Time)
        {
            Say(Cues[Cue].Sound, Cues[Cue].Volume, Cues[Cue].Pitch);
            ++Cue;
        }
    };

    // Looking about a little, as far as a neck goes with the back of the head on a pad
    const FVector2D Turn = Player->TakeSceneLook();
    Look.X = FMath::Clamp(Look.X + static_cast<float>(Turn.X) * 0.45f, -38.0, 38.0);
    Look.Y = FMath::Clamp(Look.Y + static_cast<float>(Turn.Y) * 0.45f, -26.0, 10.0);
    const int32 Clicks = Player->TakeSceneClicks();

    // The strain in the body: a spring that rings once
    JerkVel += (-Jerk * 210.f - JerkVel * 15.f) * FMath::Min(DeltaTime, 0.05f);
    Jerk += JerkVel * FMath::Min(DeltaTime, 0.05f);

    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    const float Breath = FMath::Sin(Now * 2.3f);
    FVector Eyes = EyesLying + FVector(0.f, 0.f, 0.5f * Breath);
    FRotator View(Rise[0].Pitch + Look.Y + 0.5f * Breath, Look.X, 0.f);
    float FocusCm = 0.f;        // 0 = sharp

    switch (Part)
    {
    case EPart::Dark:
        PlayCues(DarkCues, UE_ARRAY_COUNT(DarkCues));
        EyesOpen = 0.f;
        if (PartTime > 6.f)
        {
            Part = EPart::Opening;
            PartTime = 0.f;
            Cue = 0;
        }
        break;

    case EPart::Opening:
        EyesOpen = Lids(PartTime);
        FocusCm = FMath::Lerp(14.f, 130.f, FMath::SmoothStep(3.8f, 7.5f, PartTime));
        if (PartTime > 7.5f)
        {
            Part = EPart::Strapped;
            PartTime = 0.f;
        }
        break;

    case EPart::Strapped:
    {
        // slow blinks: still coming round
        const float Blink = FMath::Fmod(PartTime + 1.5f, 5.3f);
        EyesOpen = 1.f - 0.9f * FMath::Max(0.f, 1.f - FMath::Abs(Blink - 0.16f) / 0.16f);
        if (Clicks > 0)
        {
            Pull();
        }
        break;
    }

    case EPart::GettingUp:
    {
        PlayCues(RiseCues, UE_ARRAY_COUNT(RiseCues));
        EyesOpen = 1.f;
        const float T = FMath::Clamp(PartTime, 0.f, RiseSeconds);
        const FVector Standing = StandAt + FVector(0.f, 0.f, Player->GetStandingEyeHeight());
        const float Last = FMath::SmoothStep(Rise[NumRise - 2].T, RiseSeconds, T);
        FVector Path(Along(T, [](int32 k) { return Rise[k].X; }), Along(T, [](int32 k) { return Rise[k].Y; }),
            Along(T, [](int32 k) { return Rise[k].Z; }));
        Path = FMath::Lerp(Path, Standing, Last);
        // what you were looking at when it broke eases out as the head comes up
        const float Keep = 1.f - FMath::SmoothStep(0.f, 1.2f, T);
        Eyes = FMath::Lerp(Path, Eyes, Keep * (T <= 0.f ? 1.f : 0.f));
        View = FRotator(Along(T, [](int32 k) { return Rise[k].Pitch; }) + Look.Y * Keep,
            Along(T, [](int32 k) { return Rise[k].Yaw; }) + Look.X * Keep, Along(T, [](int32 k) { return Rise[k].Roll; }));
        // swimming a bit until you're steady on your feet
        const float Dizzy = FMath::SmoothStep(0.5f, 2.f, T) * (1.f - FMath::SmoothStep(6.f, RiseSeconds, T));
        View.Roll += 1.6f * Dizzy * FMath::Sin(Now * 1.3f);
        View.Yaw += 1.3f * Dizzy * FMath::Sin(Now * 0.9f + 1.f);
        if (PartTime >= RiseSeconds)
        {
            Finish();
            return;
        }
        break;
    }

    default:
        break;
    }

    // Straining: the head comes up off the pad, twists towards the strap and drops back
    Eyes += FVector(0.9f, -0.7f, 0.8f) * Jerk;
    View.Pitch -= 1.5f * Jerk;
    View.Yaw -= 1.1f * Jerk;
    View.Roll += 1.4f * Jerk;

    const FTransform Here = GetActorTransform();
    Player->SetSceneView(Here.TransformPosition(Eyes), (Here.GetRotation() * View.Quaternion()).Rotator(), FocusCm);
}
