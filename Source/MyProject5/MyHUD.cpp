#include "MyHUD.h"
#include "AHArmForm.h"
#include "AHChoir.h"
#include "AHDying.h"
#include "AHMemory.h"
#include "GrappleComponent.h"
#include "MyFPSPawn.h"
#include "AHOpening.h"
#include "AHType.h"
#include "CanvasItem.h"
#include "RenderUtils.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "AGun.h"
#include "BodycamTorchComponent.h"
#include "BodycamLensComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/DateTime.h"
#include "Camera/PlayerCameraManager.h"
#include "FacilityMissionDirector.h"
#include "AHPlayerController.h"

void AMyHUD::DrawHUD()
{
    Super::DrawHUD();

    if (!Canvas) return;

    float ScreenX = Canvas->SizeX * 0.5f;
    float ScreenY = Canvas->SizeY * 0.5f;
    bool bDrawCrosshair = true;
    CrosshairGapPx = 0.f;
    CrosshairAlpha = 1.f;

    // The REC / timestamp burn-in belongs to the bodycam footage look only (Settings > BODYCAM EFFECTS)
    if (bShowBodycamOverlay)
    {
        const APlayerController* OverlayPC = GetOwningPlayerController();
        const AMyFPSPawn* OverlayPawn = OverlayPC ? Cast<AMyFPSPawn>(OverlayPC->GetPawn()) : nullptr;
        const UBodycamLensComponent* OverlayLens = OverlayPawn ? OverlayPawn->GetBodycamLens() : nullptr;
        // (nothing on the glass until something's wrong with the signal: then it's the first you know of it)
        if (OverlayLens && OverlayLens->IsBodycamLook() && OverlayLens->GetSignalLoss() > 0.3f)
        {
            DrawBodycamOverlay();
        }
    }

    // Title / pause / settings take over the screen (the game is paused behind them)
    if (AAHPlayerController* MenuPC = Cast<AAHPlayerController>(GetOwningPlayerController()))
    {
        if (MenuPC->GetMenu() != EAHMenu::None)
        {
            DrawMenu(MenuPC);
            return;
        }
    }

    APlayerController* PC = GetOwningPlayerController();
    if (PC)
    {
        if (AMyFPSPawn* FPSPawn = Cast<AMyFPSPawn>(PC->GetPawn()))
        {
            if (FPSPawn->IsDead())
            {
                DrawDeathScreen(FPSPawn);
                return;
            }

            // Something scripted has the player's head: nothing on screen but eyelids and what to do
            if (FPSPawn->IsInScene())
            {
                {
                    const AAHOpening* Opening = AAHOpening::Running(this);
                    if (Opening)
                    {
                        DrawEyelids(Opening->GetEyesOpen());
                    }
                    const FString Line = Opening ? Opening->GetPrompt() : FPSPawn->GetScenePrompt();
                    float Age = 0.f;
                    const int32 End = Opening ? 0 : FPSPawn->GetEnding(Age);
                    if (End && !Line.IsEmpty())
                    {
                        const float In = FMath::Clamp(Age / 0.9f, 0.f, 1.f) * FMath::Clamp((4.6f - Age) / 0.7f, 0.f, 1.f);
                        const FLinearColor Ink = End == 2 ? FLinearColor(0.045f, 0.028f, 0.020f) : AHType::Bone;
                        AHType::Draw(Canvas, Line, Canvas->SizeX * 0.5f, Canvas->SizeY * 0.47f, 46.f, AHType::EFace::Italic, Ink.CopyWithNewOpacity(In), AHType::EAlign::Middle);
                    }
                    else if (!Line.IsEmpty())
                    {
                        DrawHint(Line, 0.75f + 0.20f * FMath::Sin(static_cast<float>(GetWorld()->GetTimeSeconds()) * 2.6f));
                    }
                }
                return;
            }

            if (const float Awake = FPSPawn->GetWaking(); Awake < 0.999f) DrawEyelids(Awake);

            // No crosshair with melee - you aim with your body, like real life
            bDrawCrosshair = !FPSPawn->IsMeleeEquipped();
            const bool bMeleeOut = !bDrawCrosshair;

            DrawHeld(FPSPawn);

            if (AGun* Gun = FPSPawn->GetCurrentGun())
            {
                if (!bMeleeOut)
                {
                    const FVector AimWorldPoint = Gun->GetMuzzleAimPoint(AimProjectionDistance);

                    FVector2D ScreenPos;
                    if (PC->ProjectWorldLocationToScreen(AimWorldPoint, ScreenPos, true))
                    {
                        // Follow the bodycam lens warp so the crosshair sits on what the gun points at
                        if (const UBodycamLensComponent* Lens = FPSPawn->GetBodycamLens())
                        {
                            ScreenPos = Lens->DistortScreenPoint(ScreenPos, FVector2D(Canvas->SizeX, Canvas->SizeY));
                        }
                        ScreenX = ScreenPos.X;
                        ScreenY = ScreenPos.Y;
                    }

                    // Open the crosshair to the gun's real accuracy cone; fade it out as the sights come up
                    float FOV = 90.f;
                    if (PC->PlayerCameraManager)
                    {
                        FOV = PC->PlayerCameraManager->GetFOVAngle();
                    }
                    const float PxPerDeg = Canvas->SizeX / FMath::Max(FOV, 1.f);
                    CrosshairGapPx = Gun->GetCurrentSpreadDeg() * PxPerDeg;
                    CrosshairAlpha = 1.f - FMath::Clamp((Gun->GetAimAlpha() - 0.5f) * 2.f, 0.f, 1.f);
                }
            }

            DrawBody(FPSPawn);
        }
    }

    // Off by default (weapons are aimed with the sights); Settings > CROSSHAIR turns it on
    const AAHPlayerController* SettingsPC = Cast<AAHPlayerController>(GetOwningPlayerController());
    const bool bCrosshairWanted = SettingsPC ? SettingsPC->ShowCrosshair() : bCrosshairWithoutController;
    if (bCrosshairWanted && bDrawCrosshair && CrosshairAlpha > 0.01f)
    {
        DrawCrosshairAt(ScreenX, ScreenY);
    }

    // What F will do
    const AMyFPSPawn* ViewPawn = PC ? Cast<AMyFPSPawn>(PC->GetPawn()) : nullptr;
    if (ViewPawn && !ViewPawn->IsDead())
    {
        DrawBeat();
        const FString Prompt = ViewPawn->GetInteractPrompt();
        if (!Prompt.IsEmpty())
        {
            DrawHint(TEXT("F    ") + Prompt);
        }
        {
            // what she says, and what you can say back
            float Loud = 0.f, Faint = 0.f;
            const FString& Said = ViewPawn->GetHeard(Loud);
            if (Loud > 0.01f && !Said.IsEmpty())
            {
                AHType::Draw(Canvas, Said, Canvas->SizeX * 0.5f, Canvas->SizeY * 0.735f, 44.f, AHType::EFace::Italic, AHType::Bone.CopyWithNewOpacity(Loud), AHType::EAlign::Middle);
            }
            const FString& Could = ViewPawn->GetSuggestion(Faint);
            if (Faint > 0.01f && !Could.IsEmpty())
            {
                AHType::Draw(Canvas, Could, Canvas->SizeX * 0.5f, Canvas->SizeY * 0.795f, 28.f, AHType::EFace::Regular, AHType::Bone.CopyWithNewOpacity(0.72f * Faint), AHType::EAlign::Middle);
            }
        }
        if (const UAHArmFormComponent* Arm = ViewPawn->GetArmForm())
        {
            float Alpha = 0.f;
            const FString& Note = Arm->GetNote(Alpha);
            if (Alpha > 0.01f && !Note.IsEmpty())
            {
                AHType::Draw(Canvas, Note, Canvas->SizeX * 0.5f, Canvas->SizeY * 0.80f, 34.f, AHType::EFace::Italic, AHType::Bone.CopyWithNewOpacity(0.9f * Alpha), AHType::EAlign::Middle);
            }
        }
        const FString ChoirLine = ViewPawn->GetChoirPrompt();
        if (!ChoirLine.IsEmpty())
        {
            AHType::Draw(Canvas, ChoirLine, Canvas->SizeX * 0.5f, Canvas->SizeY * 0.885f, 27.f, AHType::EFace::Italic, AHType::Bone.CopyWithNewOpacity(0.8f), AHType::EAlign::Middle);
            if (const AAHChoir* On = ViewPawn->GetChoir())
            {
                // how much of it is still on, and shaking the more it's got hold of you
                DrawFlesh(2, 1.f - On->GetTorn01(), 960.f - 100.f, 920.f, 200.f, 22.f, 0.95f, On->GetClutch01(), On->GetClutch01());
            }
        }
        else if (const UGrappleComponent* Hand = ViewPawn->GetGrapple())
        {
            const FString Line = Hand->GetPrompt();
            if (!Line.IsEmpty())
            {
                const float Y = Canvas->SizeY * 0.885f;
                AHType::Draw(Canvas, Line, Canvas->SizeX * 0.5f, Y, 27.f, AHType::EFace::Italic, AHType::Bone.CopyWithNewOpacity(Hand->IsHolding() ? 0.85f : 0.7f), AHType::EAlign::Middle);
                if (Hand->IsHolding())
                {
                    // how solid your grip still is
                    const float Grip = Hand->GetTorn01() > 0.f ? 1.f - Hand->GetTorn01() : Hand->GetGrip01();      // or how much of the arm is still on
                    DrawFlesh(2, Grip, 960.f - 100.f, 920.f, 200.f, 22.f, 0.95f, 0.f, 1.f - Grip);
                }
            }
        }
        if (ViewPawn->IsHealing())
        {
            AHType::Draw(Canvas, TEXT("Closing up"), 62.f * AHType::Scale(Canvas), Canvas->SizeY - 232.f * AHType::Scale(Canvas), 26.f, AHType::EFace::Italic);
        }
    }

    DrawMission();
}

void AMyHUD::DrawMission()
{
    // Find the level's mission director (once a second until there is one: most maps have none)
    if (!MissionDirector.IsValid())
    {
        const float Now = GetWorld()->GetTimeSeconds();
        if (Now < NextDirectorSearch)
        {
            return;
        }
        NextDirectorSearch = Now + 1.f;
        MissionDirector = AFacilityMissionDirector::Get(this);
    }
    const AFacilityMissionDirector* Director = MissionDirector.Get();
    if (!Director || !Director->ShowsHUD())
    {
        return;
    }

    UFont* Small = GEngine ? GEngine->GetSmallFont() : nullptr;
    UFont* Medium = GEngine ? GEngine->GetMediumFont() : nullptr;
    const float T = GetWorld()->GetTimeSeconds();

    // ---- the end screen
    if (Director->IsMissionComplete())
    {
        DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.62f), 0.f, 0.f, Canvas->SizeX, Canvas->SizeY);
        UFont* Large = GEngine ? GEngine->GetLargeFont() : nullptr;
        const int32 Secs = FMath::FloorToInt(Director->GetMissionTime());
        const FString Title = TEXT("EXTRACTION CONFIRMED");
        const FString Stats = FString::Printf(TEXT("Mission time  %02d:%02d      Checkpoints used  %d"),
            Secs / 60, Secs % 60, Director->GetDeaths());
        float W = 0.f, H = 0.f;
        GetTextSize(Title, W, H, Large, 2.f);
        const float Y = Canvas->SizeY * 0.42f;
        DrawText(Title, FLinearColor(0.4f, 1.f, 0.5f, 1.f), (Canvas->SizeX - W) * 0.5f, Y, Large, 2.f);
        float SW = 0.f, SH = 0.f;
        GetTextSize(Stats, SW, SH, Medium, 1.f);
        DrawText(Stats, FLinearColor(0.9f, 0.9f, 0.88f, 0.95f), (Canvas->SizeX - SW) * 0.5f, Y + H + 18.f, Medium, 1.f);
        const float RestartIn = Director->GetRestartIn();
        if (RestartIn >= 0.f)
        {
            const FString Again = FString::Printf(TEXT("Restarting in %d"), FMath::CeilToInt(RestartIn));
            float AW = 0.f, AH = 0.f;
            GetTextSize(Again, AW, AH, Small, 1.2f);
            DrawText(Again, FLinearColor(0.7f, 0.7f, 0.7f, 0.8f), (Canvas->SizeX - AW) * 0.5f, Y + H + SH + 40.f, Small, 1.2f);
        }
        return;
    }

    // ---- objective, top left, like a bodycam operator's tasking overlay
    {
        const float Age = Director->GetObjectiveAge();
        const bool bFresh = Age < 4.f;
        const float Flash = bFresh ? 0.5f + 0.5f * FMath::Cos(Age * 6.f) : 0.f;
        const FString Head = Director->IsBreached() ? TEXT("OBJECTIVE  //  ALARM") : TEXT("OBJECTIVE");
        const FString Body = Director->GetObjectiveText();
        float HW = 0.f, HH = 0.f, BW = 0.f, BH = 0.f;
        GetTextSize(Head, HW, HH, Small, 1.1f);
        GetTextSize(Body, BW, BH, Small, 1.25f);
        const float X = 28.f;
        const float Y = 24.f;
        DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.38f + 0.2f * Flash), X - 10.f, Y - 6.f, FMath::Max(HW, BW) + 20.f, HH + BH + 16.f);
        DrawRect(Director->IsBreached() ? FLinearColor(0.9f, 0.15f, 0.1f, 0.9f) : FLinearColor(1.f, 0.62f, 0.12f, 0.9f),
            X - 10.f, Y - 6.f, 3.f, HH + BH + 16.f);
        const bool bAlarmBlink = Director->IsBreached() && FMath::Fmod(T, 0.9f) < 0.45f;
        DrawText(Head, bAlarmBlink ? FLinearColor(1.f, 0.3f, 0.25f, 0.95f) : FLinearColor(1.f, 0.7f, 0.25f, 0.85f), X, Y, Small, 1.1f);
        DrawText(Body, FLinearColor(0.95f, 0.95f, 0.92f, 0.8f + 0.2f * Flash), X, Y + HH + 4.f, Small, 1.25f);
    }

    // ---- mission messages, lower middle
    FString MsgText;
    FLinearColor MsgColour = FLinearColor::White;
    float MsgAlpha = 0.f;
    if (Director->GetCurrentMessage(MsgText, MsgColour, MsgAlpha) && MsgAlpha > 0.01f)
    {
        float W = 0.f, H = 0.f;
        GetTextSize(MsgText, W, H, Medium, 1.f);
        const float X = (Canvas->SizeX - W) * 0.5f;
        const float Y = Canvas->SizeY * 0.30f;
        DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.5f * MsgAlpha), X - 14.f, Y - 6.f, W + 28.f, H + 12.f);
        MsgColour.A = MsgAlpha;
        DrawText(MsgText, MsgColour, X, Y, Medium, 1.f);
    }
}

void AMyHUD::DrawBodycamOverlay()
{
    // What real body-worn cameras burn into the corner of their footage
    UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;
    const UBodycamLensComponent* Lens = nullptr;
    if (const APlayerController* OwnerPC = GetOwningPlayerController())
    {
        if (const AMyFPSPawn* P = Cast<AMyFPSPawn>(OwnerPC->GetPawn()))
        {
            Lens = P->GetBodycamLens();
        }
    }
    const bool bHeld = Lens && Lens->IsFrameHeld();
    const float SignalLoss = Lens ? Lens->GetSignalLoss() : 0.f;

    const FDateTime Now = FDateTime::Now();
    if (!bHeld || LastStamp.IsEmpty())
    {
        LastStamp = FString::Printf(TEXT("%04d-%02d-%02d  %02d:%02d:%02d"),
            Now.GetYear(), Now.GetMonth(), Now.GetDay(), Now.GetHour(), Now.GetMinute(), Now.GetSecond());
    }
    const FString Stamp = LastStamp;     // frozen while frames are being dropped

    const float Right = Canvas->SizeX - 24.f;
    float W = 0.f, H = 0.f;
    GetTextSize(Stamp, W, H, Font, 1.2f);
    const float X = Right - W;
    const float Y = 22.f;

    const FLinearColor Text(0.95f, 0.95f, 0.92f, 0.85f);
    DrawText(Stamp, Text, X, Y, Font, 1.2f);
    DrawText(CameraUnitId, Text, X, Y + H + 2.f, Font, 1.2f);

    // REC with a blinking red dot - or, when the signal is breaking up, NO SIGNAL flickering in
    const double Time = GetWorld()->GetRealTimeSeconds();
    const bool bOn = FMath::Fmod(Time, 1.0) < 0.6;
    const bool bNoSignal = SignalLoss > 0.55f && FMath::FRand() < SignalLoss * 0.8f;
    const FString Rec = bNoSignal ? FString(TEXT("NO SIGNAL")) : FString(TEXT("REC"));
    float RW = 0.f, RH = 0.f;
    GetTextSize(Rec, RW, RH, Font, 1.2f);
    const float RecX = X - RW - 26.f;
    if (bOn && !bHeld && !bNoSignal)
    {
        DrawRect(FLinearColor(0.9f, 0.05f, 0.05f, 0.9f), RecX - 14.f, Y + RH * 0.5f - 4.f, 8.f, 8.f);
    }
    DrawText(Rec, bNoSignal ? FLinearColor(1.f, 0.2f, 0.15f, 0.95f) : Text, RecX, Y, Font, 1.2f);
}

void AMyHUD::DrawCrosshairAt(float X, float Y)
{
    if (!Canvas) return;

    const float Inner = LineGap + CrosshairGapPx;
    const float Outer = Inner + LineLength;
    const FLinearColor OutlineColorNow(OutlineColor.R, OutlineColor.G, OutlineColor.B, OutlineColor.A * CrosshairAlpha);
    const FLinearColor CrosshairColorNow(CrosshairColor.R, CrosshairColor.G, CrosshairColor.B, CrosshairColor.A * CrosshairAlpha);

    // Outline pass
    DrawLine(X - Outer, Y, X - Inner, Y, OutlineColorNow, OutlineThickness);
    DrawLine(X + Inner, Y, X + Outer, Y, OutlineColorNow, OutlineThickness);
    DrawLine(X, Y - Outer, X, Y - Inner, OutlineColorNow, OutlineThickness);
    DrawLine(X, Y + Inner, X, Y + Outer, OutlineColorNow, OutlineThickness);

    // Fill pass
    DrawLine(X - Outer, Y, X - Inner, Y, CrosshairColorNow, LineThickness);
    DrawLine(X + Inner, Y, X + Outer, Y, CrosshairColorNow, LineThickness);
    DrawLine(X, Y - Outer, X, Y - Inner, CrosshairColorNow, LineThickness);
    DrawLine(X, Y + Inner, X, Y + Outer, CrosshairColorNow, LineThickness);

    // Centre dot outline
    DrawRect(OutlineColorNow,
        X - DotRadius - 1.f, Y - DotRadius - 1.f,
        (DotRadius + 1.f) * 2.f, (DotRadius + 1.f) * 2.f);
    // Centre dot fill
    DrawRect(CrosshairColorNow,
        X - DotRadius, Y - DotRadius,
        DotRadius * 2.f, DotRadius * 2.f);
}

// ------------------------------------------------------------------ flesh

void AMyHUD::FindFlesh()
{
    if (bLookedForFlesh)
    {
        return;
    }
    bLookedForFlesh = true;
    // the third is the nerve again: two of them can be on screen at different levels, and one material can only show one
    for (const TCHAR* Path : { TEXT("/Game/AnomalyHunter/UI/MI_AH_UI_Muscle.MI_AH_UI_Muscle"), TEXT("/Game/AnomalyHunter/UI/MI_AH_UI_Nerve.MI_AH_UI_Nerve"),
        TEXT("/Game/AnomalyHunter/UI/MI_AH_UI_Nerve.MI_AH_UI_Nerve"), TEXT("/Game/AnomalyHunter/UI/MI_AH_UI_Gut.MI_AH_UI_Gut") })
    {
        UMaterialInterface* Look = Cast<UMaterialInterface>(FSoftObjectPath(Path).TryLoad());
        FleshLooks.Add(Look ? UMaterialInstanceDynamic::Create(Look, this) : nullptr);
    }
    UMaterialInterface* Behind = Cast<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/AnomalyHunter/UI/M_AH_UI_FleshWall.M_AH_UI_FleshWall")).TryLoad());
    Wall = Behind ? UMaterialInstanceDynamic::Create(Behind, this) : nullptr;
}

void AMyHUD::DrawFlesh(int32 Which, float Level, float X, float Y, float W, float H, float Alpha, float Pulse, float Hurt)
{
    FindFlesh();
    const float S = AHType::Scale(Canvas);
    const float Left = X * S + (Canvas->SizeX - 1920.f * S) * (X > 480.f ? 0.5f : 0.f);      // centred things stay centred on any shape of screen
    const float Top = Canvas->SizeY - (1080.f - Y) * S;
    UMaterialInstanceDynamic* Look = FleshLooks.IsValidIndex(Which) ? FleshLooks[Which] : nullptr;
    if (!Look)
    {
        // not imported yet
        DrawRect(FLinearColor(0.02f, 0.012f, 0.01f, 0.7f * Alpha), Left, Top + H * S * 0.25f, W * S, H * S * 0.5f);
        DrawRect(FLinearColor(Which == 0 ? 0.42f : 0.55f, Which == 0 ? 0.03f : 0.42f, Which == 0 ? 0.025f : 0.24f, Alpha), Left, Top + H * S * 0.25f, W * S * Level, H * S * 0.5f);
        return;
    }
    Look->SetScalarParameterValue(TEXT("Level"), Level);
    Look->SetScalarParameterValue(TEXT("Alpha"), Alpha);
    Look->SetScalarParameterValue(TEXT("Pulse"), Pulse);
    Look->SetScalarParameterValue(TEXT("Hurt"), Hurt);
    DrawMaterialSimple(Look, Left, Top, W * S, H * S);
}

void AMyHUD::DrawBody(const AMyFPSPawn* Pawn)
{
    const float Delta = FMath::Min(static_cast<float>(GetWorld()->GetDeltaSeconds()), 0.1f);
    const float Health = FMath::Clamp(Pawn->GetHealth() / FMath::Max(Pawn->GetMaxHealth(), 1.f), 0.f, 1.f);
    const float Stamina = FMath::Clamp(Pawn->GetStamina() / FMath::Max(Pawn->GetMaxStamina(), 1.f), 0.f, 1.f);

    if (Health < ShownHealth - 0.01f)
    {
        HurtFlash = 1.f;
    }
    HurtFlash = FMath::FInterpTo(HurtFlash, 0.f, Delta, 2.2f);
    ShownHealth = FMath::FInterpTo(ShownHealth, Health, Delta, Health < ShownHealth ? 9.f : 2.5f);     // it chars at once and grows back slowly
    ShownStamina = FMath::FInterpTo(ShownStamina, Stamina, Delta, 10.f);

    // Only there while it has something to say
    const float Food = Pawn->GetHunger01();
    ShownFood = FMath::FInterpTo(ShownFood, Food, Delta, 3.f);
    const bool bHungry = Food < 0.35f || !Pawn->HasArm(true) || FMath::Abs(ShownFood - Food) > 0.004f;
    FoodAlpha = FMath::FInterpTo(FoodAlpha, bHungry ? 1.f : 0.f, Delta, bHungry ? 5.f : 0.7f);
    // (Seal, 30 December: only when he's hurt or out of breath. Nothing's drawn over the picture for a scratch he had a minute ago)
    const bool bNews = bHungry || Health < 0.4f || HurtFlash > 0.05f;
    BodyHold = bNews ? 2.f : BodyHold - Delta;
    BodyAlpha = FMath::FInterpTo(BodyAlpha, BodyHold > 0.f ? 1.f : 0.f, Delta, BodyHold > 0.f ? 6.f : 1.2f);
    WindAlpha = FMath::FInterpTo(WindAlpha, FMath::GetMappedRangeValueClamped(FVector2f(0.52f, 0.36f), FVector2f(0.f, 1.f), Stamina), Delta, 3.5f);
    if (BodyAlpha < 0.01f && WindAlpha < 0.01f)
    {
        return;
    }
    // beats harder the less there is of it
    const float Beat = FMath::Pow(0.5f + 0.5f * FMath::Sin(static_cast<float>(GetWorld()->GetTimeSeconds()) * FMath::Lerp(12.f, 6.5f, ShownHealth)), 6.f);
    const float Swell = Beat * FMath::Lerp(5.f, 1.f, ShownHealth);
    DrawFlesh(0, ShownHealth, 52.f - Swell * 0.5f, 912.f - Swell * 0.5f, 400.f + Swell, 50.f + Swell, BodyAlpha, Beat, HurtFlash);
    DrawFlesh(1, ShownStamina, 52.f, 968.f, 292.f, 27.f, WindAlpha, 0.f, FMath::Clamp(0.25f - ShownStamina, 0.f, 0.25f) * 4.f);

    if (FoodAlpha > 0.02f)
    {
        // it knots when there's nothing in it
        const float Knot = Food < 0.2f ? FMath::Pow(0.5f + 0.5f * FMath::Sin(static_cast<float>(GetWorld()->GetTimeSeconds()) * 1.9f), 3.f) : 0.f;
        DrawFlesh(3, ShownFood, 52.f, 998.f, 262.f, 34.f, BodyAlpha * FoodAlpha, Knot, FMath::Clamp(0.2f - Food, 0.f, 0.2f) * 4.f);
        if (Food <= 0.f && (Health < 0.99f || !Pawn->HasArm(true)))
        {
            AHType::Draw(Canvas, TEXT("Nothing left to heal with"), 330.f * AHType::Scale(Canvas), Canvas->SizeY - 78.f * AHType::Scale(Canvas), 25.f, AHType::EFace::Italic, AHType::Bone.CopyWithNewOpacity(0.8f * BodyAlpha));
        }
    }
    if (Pawn->GetMouthTear01() > 0.f)
    {
        DrawFlesh(2, 1.f - Pawn->GetMouthTear01(), 960.f - 150.f, 920.f, 300.f, 26.f, 0.95f, 0.f, Pawn->GetMouthTear01());
    }
    if (Pawn->GetOwnTear01() > 0.f)
    {
        DrawFlesh(2, 1.f - Pawn->GetOwnTear01(), 960.f - 100.f, 920.f, 200.f, 22.f, 0.95f, 0.f, Pawn->GetOwnTear01());
    }

    if (const UBodycamTorchComponent* Torch = Pawn->GetTorch())
    {
        if (Torch->IsBatteryLow() && Torch->IsTorchOn())
        {
            const float S = AHType::Scale(Canvas);
            AHType::Draw(Canvas, TEXT("The torch is dying"), 62.f * S, Canvas->SizeY - 74.f * S, 25.f, AHType::EFace::Italic, AHType::Bone.CopyWithNewOpacity(0.7f));
        }
    }
}

void AMyHUD::DrawHeld(const AMyFPSPawn* Pawn)
{
    FString Name, Note;
    const AGun* Gun = Pawn->GetCurrentGun();
    if (Pawn->IsMeleeEquipped())
    {
        Name = AHType::Sentence(Pawn->GetMeleeWeaponName());
        if (Name.Contains(TEXT("fist")))
        {
            Name = TEXT("Bare hands");
        }
    }
    else if (Gun)
    {
        // Nobody's counting for you: hold R and he feels the weight of it. (With the crosshair switched on in the settings, the number too.)
        const int32 Mags = Gun->GetSpareMagCount();
        const AAHPlayerController* Menu = Cast<AAHPlayerController>(GetOwningPlayerController());
        if (Menu && Menu->ShowCrosshair())
        {
            Name = Gun->IsReloading() ? FString(TEXT("Reloading")) : FString::Printf(TEXT("%d"), Gun->GetAmmoInMag());
            Note = Gun->GetSpec().bLoose ? FString::Printf(TEXT("%d spare"), Gun->GetLoose()) : Mags == 0 ? FString(TEXT("nothing spare")) : FString::Printf(TEXT("%d spare, %d magazine%s"), Gun->GetReserveAmmo(), Mags, Mags == 1 ? TEXT("") : TEXT("s"));
        }
        else if (Gun->IsChecked())
        {
            Name = Gun->Feel();
            Note = Gun->GetSpec().bLoose ? (Gun->GetLoose() ? FString::Printf(TEXT("%d more %s"), Gun->GetLoose(), Gun->GetSpec().Rounds) : FString::Printf(TEXT("no more %s"), Gun->GetSpec().Rounds)) : Mags == 0 ? FString(TEXT("no more magazines")) : FString::Printf(TEXT("%d more magazine%s"), Mags, Mags == 1 ? TEXT("") : TEXT("s"));
            HeldHold = FMath::Max(HeldHold, 0.8f);
        }
        else if (!LastHeld.IsEmpty())
        {
            HeldHold = FMath::Min(HeldHold, 0.8f);      // what he said last, going
            Name = LastHeld;
            Note = LastNote;
        }
    }
    const float Delta = FMath::Min(static_cast<float>(GetWorld()->GetDeltaSeconds()), 0.1f);
    if (Name != LastHeld)
    {
        LastHeld = Name;
        HeldHold = Name.IsEmpty() ? 0.f : 3.5f;
    }
    LastNote = Note;
    HeldHold -= Delta;
    HeldAlpha = FMath::FInterpTo(HeldAlpha, HeldHold > 0.f ? 1.f : 0.f, Delta, HeldHold > 0.f ? 8.f : 1.5f);
    if (HeldAlpha < 0.01f && HeldHold <= 0.f && !Pawn->IsMeleeEquipped()) LastHeld.Reset();
    const float S = AHType::Scale(Canvas);
    const float Right = Canvas->SizeX - 60.f * S;
    AHType::Draw(Canvas, Name, Right, Canvas->SizeY - 112.f * S, 40.f, AHType::EFace::SemiBold, AHType::Bone.CopyWithNewOpacity(HeldAlpha), AHType::EAlign::Right);
    AHType::Draw(Canvas, Note, Right, Canvas->SizeY - 64.f * S, 26.f, AHType::EFace::Italic, AHType::Dim.CopyWithNewOpacity(HeldAlpha), AHType::EAlign::Right);
}

void AMyHUD::DrawBeat()
{
    const UAHMemory* Memory = UAHMemory::Get(this);
    const float Age = Memory ? Memory->GetMarkAge(GetWorld()) : 1000.f;
    if (Age > 3.2f) return;
    const float S = AHType::Scale(Canvas), Wide = 210.f * S, High = 48.f * S, X = Canvas->SizeX - 60.f * S - Wide, Y = 96.f * S;
    const float Pen = FMath::Clamp(Age / 1.15f, 0.f, 1.f), Fade = FMath::Clamp((3.2f - Age) / 1.3f, 0.f, 1.f);
    // P, Q, R, S, T
    const auto Trace = [](float T)
    {
        const auto Bump = [T](float At, float Width) { return FMath::Exp(-FMath::Square((T - At) / Width)); };
        return 0.12f * Bump(0.22f, 0.035f) - 0.13f * Bump(0.352f, 0.011f) + Bump(0.385f, 0.013f) - 0.30f * Bump(0.421f, 0.012f) + 0.24f * Bump(0.62f, 0.05f);
    };
    constexpr int32 Bits = 110;
    for (int32 i = 0; i < Bits; ++i)
    {
        const float A = static_cast<float>(i) / Bits, B = FMath::Min(static_cast<float>(i + 1) / Bits, Pen);
        if (A >= Pen) break;
        const float Fresh = FMath::Clamp(1.f - (Pen - A) / 0.2f, 0.f, 1.f) * (Pen < 1.f ? 1.f : FMath::Clamp(1.f - (Age - 1.15f) / 0.3f, 0.f, 1.f));
        FCanvasLineItem Line(FVector2D(X + Wide * A, Y - High * Trace(A)), FVector2D(X + Wide * B, Y - High * Trace(B)));
        Line.SetColor(FMath::Lerp(FLinearColor(0.42f, 0.022f, 0.016f), FLinearColor(1.f, 0.42f, 0.30f), Fresh).CopyWithNewOpacity(0.92f * Fade));
        Line.LineThickness = 2.6f * S;
        Line.BlendMode = SE_BLEND_Translucent;
        Canvas->DrawItem(Line);
    }
}

void AMyHUD::DrawHint(const FString& Line, float Alpha)
{
    AHType::Draw(Canvas, Line, Canvas->SizeX * 0.5f, Canvas->SizeY * 0.925f, 30.f, AHType::EFace::Italic, AHType::Bone.CopyWithNewOpacity(Alpha), AHType::EAlign::Middle);
}

void AMyHUD::DrawWall(float Alpha, float Reach)
{
    FindFlesh();
    if (!Wall)
    {
        DrawRect(FLinearColor(0.012f, 0.004f, 0.004f, 0.9f * Alpha), 0.f, 0.f, Canvas->SizeX, Canvas->SizeY);
        return;
    }
    Wall->SetScalarParameterValue(TEXT("Alpha"), Alpha);
    Wall->SetScalarParameterValue(TEXT("Reach"), Reach);
    DrawMaterialSimple(Wall, 0.f, 0.f, Canvas->SizeX, Canvas->SizeY);
}

void AMyHUD::DrawEyelids(float Open)
{
    // Two lids meeting along a shallow curve a little below the middle, lashes making the edge soft
    if (Open >= 0.999f)
    {
        return;
    }
    const float W = Canvas->SizeX, H = Canvas->SizeY;
    constexpr int32 Strips = 80;
    const float Soft = H * FMath::Lerp(0.025f, 0.10f, FMath::Clamp(Open * 2.f, 0.f, 1.f));
    static const float Down[4] = { 0.f, 0.32f, 0.66f, 1.f }, Dark[4] = { 1.f, 0.66f, 0.22f, 0.f };      // how far into the edge, and how much of it's lid
    TArray<FCanvasUVTri> Tris;
    Tris.Reserve(Strips * 16);
    const auto Quad = [&Tris](const FVector2D& A, const FVector2D& B, float Ink, const FVector2D& C, const FVector2D& D, float Under)
    {
        FCanvasUVTri T;
        const FLinearColor One(0.f, 0.f, 0.f, Ink), Two(0.f, 0.f, 0.f, Under);
        T.V0_Pos = A; T.V0_Color = One;
        T.V1_Pos = B; T.V1_Color = One;
        T.V2_Pos = C; T.V2_Color = Two;
        Tris.Add(T);
        T.V0_Pos = B; T.V0_Color = One;
        T.V1_Pos = D; T.V1_Color = Two;
        T.V2_Pos = C; T.V2_Color = Two;
        Tris.Add(T);
    };
    const auto Edges = [Open, H](float X, float& Top, float& Bottom)
    {
        const float U = X * 2.f - 1.f, Arch = 1.f - 0.55f * U * U, Meet = H * (0.56f + 0.03f * U * U);
        Top = Meet - Open * Arch * H * 1.25f;
        Bottom = Meet + Open * Arch * H * 0.95f;
    };
    for (int32 i = 0; i < Strips; ++i)
    {
        const float X0 = W * i / Strips, X1 = W * (i + 1) / Strips;
        float T0, B0, T1, B1;
        Edges(static_cast<float>(i) / Strips, T0, B0);
        Edges(static_cast<float>(i + 1) / Strips, T1, B1);
        if (FMath::Max(T0, T1) > -Soft)
        {
            Quad(FVector2D(X0, FMath::Min(0.f, T0)), FVector2D(X1, FMath::Min(0.f, T1)), 1.f, FVector2D(X0, T0), FVector2D(X1, T1), 1.f);
            for (int32 s = 0; s < 3; ++s) Quad(FVector2D(X0, T0 + Soft * Down[s]), FVector2D(X1, T1 + Soft * Down[s]), Dark[s], FVector2D(X0, T0 + Soft * Down[s + 1]), FVector2D(X1, T1 + Soft * Down[s + 1]), Dark[s + 1]);
        }
        if (FMath::Min(B0, B1) < H + Soft)
        {
            Quad(FVector2D(X0, B0), FVector2D(X1, B1), 1.f, FVector2D(X0, FMath::Max(H, B0)), FVector2D(X1, FMath::Max(H, B1)), 1.f);
            for (int32 s = 0; s < 3; ++s) Quad(FVector2D(X0, B0 - Soft * Down[s + 1]), FVector2D(X1, B1 - Soft * Down[s + 1]), Dark[s + 1], FVector2D(X0, B0 - Soft * Down[s]), FVector2D(X1, B1 - Soft * Down[s]), Dark[s]);
        }
    }
    if (Tris.Num() > 0)
    {
        FCanvasTriangleItem Lids(Tris, GWhiteTexture);
        Lids.BlendMode = SE_BLEND_Translucent;
        Canvas->DrawItem(Lids);
    }
}

void AMyHUD::DrawDeathScreen(const AMyFPSPawn* You)
{
    // your own eyes shut on it (AHDying.h). If you never got as far as falling over, it just goes dark
    const UAHDyingComponent* End = You->GetDying();
    const bool bGoing = End && End->IsGoing();
    const float Since = bGoing ? End->GetSinceShut() + 0.2f : static_cast<float>(GetWorld()->GetTimeSeconds()) - You->GetDeathTime() - 0.6f;
    if (bGoing) DrawEyelids(End->GetEyes());
    else DrawRect(FLinearColor(0.f, 0.f, 0.f, FMath::Clamp((Since + 0.6f) / 1.5f, 0.f, 0.9f)), 0.f, 0.f, Canvas->SizeX, Canvas->SizeY);

    if (Since > 0.f)
    {
        const float S = AHType::Scale(Canvas);
        const float In = FMath::SmoothStep(0.f, bGoing ? 0.8f : 1.6f, Since);
        AHType::Draw(Canvas, TEXT("You stopped healing"), Canvas->SizeX * 0.5f, Canvas->SizeY * 0.5f - 50.f * S, 76.f, AHType::EFace::SemiBold,
            FLinearColor(0.50f, 0.035f, 0.025f, In), AHType::EAlign::Middle);
    }
}

void AMyHUD::DrawMenu(AAHPlayerController* MenuPC)
{
    const float W = Canvas->SizeX, H = Canvas->SizeY;
    const float S = AHType::Scale(Canvas);
    const EAHMenu Which = MenuPC->GetMenu();

    // The wall covers the title; paused, it has only grown in from the side
    DrawRect(FLinearColor(0.f, 0.f, 0.f, Which == EAHMenu::Title ? 0.80f : 0.45f), 0.f, 0.f, W, H);
    DrawWall(1.f, Which == EAHMenu::Title ? 1.f : 0.62f);

    const float Left = 170.f * S;
    float Y = 210.f * S;
    if (Which == EAHMenu::Title)
    {
        AHType::Draw(Canvas, TEXT("Subject 19"), Left - 6.f * S, Y, 138.f, AHType::EFace::SemiBold);
        AHType::Draw(Canvas, TEXT("Leave it. It closes on its own."), Left, Y + 158.f * S, 36.f, AHType::EFace::Italic, AHType::Dim);
        Y += 300.f * S;
    }
    else
    {
        AHType::Draw(Canvas, Which == EAHMenu::Pause ? TEXT("Held still") : TEXT("Settings"), Left - 4.f * S, Y - 30.f * S, 84.f, AHType::EFace::SemiBold);
        Y += 120.f * S;
    }

    TArray<FAHMenuLine> Lines;
    MenuPC->GetMenuLines(Lines);
    TArray<FBox2D> Rects;
    const float RowW = 760.f * S;
    const float RowH = FMath::Min(62.f * S, (H - Y - 130.f * S) / FMath::Max(Lines.Num(), 1));
    const float Px = FMath::Min(42.f, RowH / S * 0.70f);
    for (int32 i = 0; i < Lines.Num(); ++i)
    {
        const bool bSel = i == MenuPC->GetSelected();
        const float RowY = Y + i * RowH;
        const FLinearColor Ink = bSel ? AHType::Bone : AHType::Dim;
        const float LabelW = AHType::Draw(Canvas, AHType::Sentence(Lines[i].Label), Left + (bSel ? 16.f * S : 0.f), RowY, Px, bSel ? AHType::EFace::SemiBold : AHType::EFace::Regular, Ink);
        if (bSel)
        {
            // a live nerve under what you're on
            const float Under = Lines[i].Value.IsEmpty() ? LabelW / S + 34.f : RowW / S;
            const float NerveY = 1080.f - (H - (RowY + Px * S * 1.12f)) / S;
            DrawFlesh(1, 1.f, Left / S, NerveY, Under, 13.f, 0.95f, 0.5f + 0.5f * FMath::Sin(static_cast<float>(GetWorld()->GetRealTimeSeconds()) * 4.f), 0.f);
        }
        if (!Lines[i].Value.IsEmpty())
        {
            AHType::Draw(Canvas, AHType::Sentence(Lines[i].Value), Left + RowW, RowY, Px, AHType::EFace::Italic, Ink, AHType::EAlign::Right);
        }
        Rects.Add(FBox2D(FVector2D(Left - 14.f * S, RowY), FVector2D(Left + RowW, RowY + RowH)));
    }
    MenuPC->SetMenuRects(Rects);

    const TCHAR* Hint = Which == EAHMenu::Settings
        ? TEXT("Left and right to change, Esc to go back")
        : (Which == EAHMenu::Pause ? TEXT("Enter or click, Esc to go on (P in the editor)") : TEXT("Enter or click"));
    AHType::Draw(Canvas, Hint, Left, H - 96.f * S, 27.f, AHType::EFace::Italic, AHType::Dim);
}
