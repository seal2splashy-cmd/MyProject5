// AHOpening.cpp

#include "AHOpening.h"
#include "AHMemory.h"
#include "AHSelfBody.h"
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
        { 1.55f, TEXT("SW_Light_Pop"),      0.35f, 1.5f },     // the lamp isn't quite finished
        { 2.1f,  TEXT("SW_Bone_Snap"),      0.30f, 1.15f },    // a back that hasn't moved in years
        { 5.70f,  TEXT("SW_Cloth_Grab"),     0.6f,  0.9f },
        { 6.45f, TEXT("SW_Footstep_Concrete"), 1.f, 0.9f },
        { 6.65f, TEXT("SW_Player_Hurt"),    1.f,   0.95f },
        { 6.85f, TEXT("SW_Footstep_Concrete"), 0.8f, 1.f },
    };

    /** The way up: seconds, eyes (cm, in the actor's space), pitch, yaw, roll. The last one is replaced by standing. */
    struct FKeyPose { float T; float X, Y, Z; float Pitch, Yaw, Roll; };
    const FKeyPose Rise[] = {
        { 0.0f, -73.f, 0.f,  98.f,   74.f,  0.f,   0.f },
        { 0.6f, -69.f, 0.f,  103.f,  58.f,  3.f,  -4.f },      // the head comes up first
        { 1.2f, -57.f, -2.f, 119.f,  22.f, -3.f,   3.f },
        { 1.9f, -20.f, -5.f, 147.f, -20.f, -8.f,  -3.f },      // sitting, and looking at what's been done
        { 4.5f, -11.f, -8.f, 149.f, -42.f, -22.f,  6.f },
        { 5.3f,  14.f, -28.f, 148.f, -20.f, -62.f, -5.f },     // legs over the side
        { 6.1f,  30.f, -60.f, 139.f, -30.f, -84.f,  4.f },
        { 6.5f,  33.f, -88.f, 143.f, -36.f, -80.f, -7.f },     // feet on cold tiles
        { 7.0f,  36.f, -93.f, 122.f, -22.f, -70.f,  9.f },     // and the knees go
        { 8.0f,  38.f, -95.f, 138.f, -26.f, -46.f, -5.f },
        { 9.0f,  36.f, -94.f, 146.f, -10.f, -8.f,   2.f },
        { 10.0f,  36.f, -94.f, 148.f,  -2.f, 26.f,   0.f },      // the way out
    };
    constexpr int32 NumRise = UE_ARRAY_COUNT(Rise);
    /** What's left of the lamp once it has gone. */
    constexpr float LampEmber = 0.13f;
    constexpr float RiseSeconds = 10.0f;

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

    /** What the rest of you is doing meanwhile. Your head is at -X, so lying on your back your left is -Y. */
    struct FBodyKey { float T; FVector Up, Front; float Length; FVector AnkleL, AnkleR, Knees, HandL, HandR; float Flat; };
    const FBodyKey BodyKeys[] = {
        // on your back
        { 0.0f, FVector(-1.f, 0.f, -.03f), FVector(0.f, 0.f, 1.f), 69.f, FVector(82.f, -13.f, 84.f), FVector(82.f, 13.f, 84.f), FVector(0.f, 0.f, 1.f), FVector(4.f, -31.f, 83.f), FVector(6.f, 30.f, 84.f), 0.f },
        // up on the right elbow, the left hand coming away from what's left of the strap
        { 1.2f, FVector(-.72f, 0.f, .70f), FVector(.70f, 0.f, .72f), 66.f, FVector(80.f, -12.f, 84.f), FVector(80.f, 13.f, 84.f), FVector(0.f, 0.f, 1.f), FVector(14.f, -28.f, 94.f), FVector(-34.f, 31.f, 86.f), 0.f },
        // sitting. That hand works.
        { 1.9f, FVector(-.14f, 0.f, 1.f), FVector(1.f, 0.f, .12f), 61.f, FVector(76.f, -12.f, 84.f), FVector(78.f, 13.f, 84.f), FVector(0.f, 0.f, 1.f), FVector(24.f, -13.f, 116.f), FVector(-20.f, 32.f, 86.f), 0.f },
        { 4.5f, FVector(-.05f, -.05f, 1.f), FVector(.95f, -.3f, 0.f), 62.f, FVector(74.f, -16.f, 84.f), FVector(76.f, 9.f, 84.f), FVector(0.f, -.1f, 1.f), FVector(22.f, -19.f, 121.f), FVector(16.f, 9.f, 104.f), 0.f },
        // legs over the side
        { 5.3f, FVector(0.f, .05f, 1.f), FVector(.40f, -.92f, 0.f), 62.f, FVector(44.f, -60.f, 50.f), FVector(16.f, -62.f, 48.f), FVector(.30f, -.85f, .45f), FVector(36.f, -20.f, 90.f), FVector(-22.f, -6.f, 88.f), 0.2f },
        { 6.1f, FVector(.05f, -.22f, 1.f), FVector(.10f, -1.f, 0.f), 62.f, FVector(44.f, -72.f, 16.f), FVector(18.f, -72.f, 16.f), FVector(.05f, -.95f, .3f), FVector(48.f, -36.f, 89.f), FVector(6.f, -34.f, 89.f), 0.6f },
        // the floor, and then the knees
        { 6.5f, FVector(.05f, -.36f, .93f), FVector(.10f, -1.f, 0.f), 64.f, FVector(47.f, -80.f, 9.f), FVector(21.f, -82.f, 9.f), FVector(0.f, -1.f, .2f), FVector(54.f, -52.f, 90.f), FVector(6.f, -42.f, 90.f), 1.f },
        { 7.0f, FVector(.05f, -.30f, .93f), FVector(.15f, -1.f, 0.f), 58.f, FVector(48.f, -80.f, 9.f), FVector(22.f, -84.f, 9.f), FVector(0.f, -1.f, .2f), FVector(62.f, -78.f, 78.f), FVector(8.f, -46.f, 90.f), 1.f },
        { 8.0f, FVector(.02f, -.12f, 1.f), FVector(.6f, -.8f, 0.f), 66.f, FVector(48.f, -88.f, 9.f), FVector(23.f, -93.f, 9.f), FVector(.5f, -.9f, .1f), FVector(66.f, -92.f, 92.f), FVector(10.f, -50.f, 91.f), 1.f },
        { 10.0f, FVector(0.f, 0.f, 1.f), FVector(.9f, .4f, 0.f), 69.f, FVector(41.f, -106.f, 9.f), FVector(31.f, -82.f, 9.f), FVector(.9f, .4f, .1f), FVector(50.f, -128.f, 84.f), FVector(20.f, -62.f, 84.f), 1.f },
    };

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
    Body = CreateDefaultSubobject<UAHSelfBodyComponent>(TEXT("Body"));
    Body->SetupAttachment(RootComponent);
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
    if (Body->Wear())
    {
        Body->SetVisibility(true);
    }
}

void AAHOpening::Finish()
{
    if (AMyFPSPawn* Player = Pawn.Get())
    {
        Player->EndScene(GetActorTransform().TransformPosition(StandAt), GetActorRotation().Yaw + Rise[NumRise - 1].Yaw);
    }
    EyesOpen = 1.f;
    Part = EPart::Done;
    Body->SetVisibility(false);         // from here on it's the arms you play with
    UpdateLamp(0.f);
}

void AAHOpening::PoseBody(const FVector& Eyes, float T)
{
    constexpr int32 Num = UE_ARRAY_COUNT(BodyKeys);
    int32 i = 0;
    while (i < Num - 2 && T > BodyKeys[i + 1].T) ++i;
    const FBodyKey& A = BodyKeys[i];
    const FBodyKey& B = BodyKeys[i + 1];
    const float X = FMath::Clamp((T - A.T) / (B.T - A.T), 0.f, 1.f);
    const float S = X * X * (3.f - 2.f * X);
    auto Mix = [S](const FVector& P, const FVector& Q) { return FMath::Lerp(P, Q, S); };

    FAHSelfPose P;
    P.Eyes = Eyes;
    P.Up = Mix(A.Up, B.Up);
    P.Front = Mix(A.Front, B.Front);
    P.Length = FMath::Lerp(A.Length, B.Length, S);
    P.Ankle[0] = Mix(A.AnkleL, B.AnkleL);
    P.Ankle[1] = Mix(A.AnkleR, B.AnkleR);
    P.Knees = Mix(A.Knees, B.Knees);
    P.Hand[0] = Mix(A.HandL, B.HandL);
    P.Hand[1] = Mix(A.HandR, B.HandR);
    P.Flat = FMath::Lerp(A.Flat, B.Flat, S);
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    if (Part != EPart::GettingUp || T <= 0.f)
    {
        // the wrist comes up as far as the strap lets it; everything else in you pulls the other way
        const float Up = Part == EPart::GettingUp ? 9.f : FMath::Clamp(Jerk * 1.6f, -1.f, 5.5f);
        P.Hand[0] += FVector(-0.3f, 0.15f, 1.f) * Up;
        P.Hand[1] += FVector(0.f, 0.f, FMath::Max(0.f, Jerk) * 0.6f);
        P.Ankle[0] += FVector(-1.2f, 0.f, 0.5f) * FMath::Max(0.f, Jerk);
        P.Ankle[1] += FVector(-2.6f, 0.f, 0.8f) * FMath::Max(0.f, Jerk);
    }
    // nothing about you is quite steady
    for (int32 k = 0; k < 2; ++k)
    {
        P.Hand[k] += FVector(FMath::PerlinNoise1D(Now * 7.f + k * 9.f), FMath::PerlinNoise1D(Now * 8.f + 20.f + k * 9.f), FMath::PerlinNoise1D(Now * 9.f + 40.f + k * 9.f)) * 0.45f;
    }
    Body->Pose(P);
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
        // It sputters back up while you look at what they've done to you, and then goes down to a dull ember
        Want = Part == EPart::GettingUp ? 0.f : LampEmber;
        if (Part == EPart::GettingUp && PartTime > 1.5f)
        {
            const float Struggle = FMath::PerlinNoise1D(LampNoise * 11.f + 7.f);
            Want = PartTime < 2.05f ? (Struggle > 0.f ? 0.35f : 0.f)
                : PartTime < 6.5f ? FMath::Clamp(0.55f + 0.5f * Struggle, 0.18f, 0.8f)
                : FMath::Lerp(0.35f, LampEmber, FMath::SmoothStep(6.5f, 9.f, PartTime));
        }
    }
    LampLevel = FMath::FInterpTo(LampLevel, Want, DeltaTime, Want < LampLevel ? 30.f : 12.f);
    Lamp.Set(bLampDead && DeltaTime <= 0.f ? LampEmber : LampLevel);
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
            if (const UAHMemory* Memory = UAHMemory::Get(this); Memory && Memory->HasMark(this))
            {
                // you've done this bit
                for (TActorIterator<AActor> It(GetWorld()); It; ++It) if (It->ActorHasTag(TagLamp)) Lamp.Add(*It);
                bLampDead = true;
                Body->SetVisibility(false);
                EyesOpen = 1.f;
                Part = EPart::Done;
                UpdateLamp(0.f);
                return;
            }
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
        const float Dizzy = FMath::SmoothStep(0.5f, 2.f, T) * (1.f - FMath::SmoothStep(7.4f, RiseSeconds, T));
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

    PoseBody(Eyes, Part == EPart::GettingUp ? FMath::Clamp(PartTime, 0.f, RiseSeconds) : 0.f);

    const FTransform Here = GetActorTransform();
    Player->SetSceneView(Here.TransformPosition(Eyes), (Here.GetRotation() * View.Quaternion()).Rotator(), FocusCm);
}
