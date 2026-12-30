#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "MyHUD.generated.h"

class AFacilityMissionDirector;
class AAHPlayerController;
class AMyFPSPawn;
class UMaterialInstanceDynamic;
class UTexture2D;

/**
 * Minimal HUD:
 *  - bodycam look only (Settings > BODYCAM EFFECTS reduced/full): the body camera's own burn-in, top right:
 *    blinking REC, date/time, unit number
 *  - optional (Settings > CROSSHAIR, off by default) dynamic crosshair that follows the gun muzzle's projected
 *    aim point (screen centre fallback), opening up with the gun's current spread and fading out when you aim
 *  - your body, bottom left: a strip of muscle (health) and a nerve (stamina). They fade when nothing is wrong with them
 *  - what's in your hands, bottom right; what F would do, bottom centre; death screen; menus on a wall of flesh
 *  - A-07 mission (AFacilityMissionDirector in the level): objective top left, mission messages,
 *    the "extraction confirmed" screen
 */
UCLASS()
class MYPROJECT5_API AMyHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void DrawHUD() override;

private:
    UPROPERTY(EditAnywhere, Category = "Crosshair")
    float LineGap = 6.f;

    UPROPERTY(EditAnywhere, Category = "Crosshair")
    float LineLength = 10.f;

    UPROPERTY(EditAnywhere, Category = "Crosshair")
    float LineThickness = 1.5f;

    UPROPERTY(EditAnywhere, Category = "Crosshair")
    float DotRadius = 1.5f;

    UPROPERTY(EditAnywhere, Category = "Crosshair")
    float AimProjectionDistance = 8000.f;

    UPROPERTY(EditAnywhere, Category = "Crosshair")
    FLinearColor CrosshairColor = FLinearColor(1.f, 1.f, 1.f, 0.85f);

    UPROPERTY(EditAnywhere, Category = "Crosshair")
    FLinearColor OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.5f);

    UPROPERTY(EditAnywhere, Category = "Crosshair")
    float OutlineThickness = 3.5f;

    /** The timestamp / REC overlay real body cameras burn into their footage. */
    UPROPERTY(EditAnywhere, Category = "Bodycam")
    bool bShowBodycamOverlay = true;

    /** Crosshair when there's no AAHPlayerController to ask (other game modes / tests). */
    UPROPERTY(EditAnywhere, Category = "Crosshair")
    bool bCrosshairWithoutController = false;

    UPROPERTY(EditAnywhere, Category = "Bodycam")
    FString CameraUnitId = TEXT("AH-BC 0417");

    float CrosshairGapPx = 0.f;     // extra gap from the gun's spread, this frame
    float CrosshairAlpha = 1.f;

    void DrawCrosshairAt(float ScreenX, float ScreenY);
    void FindFlesh();
    void DrawBody(const AMyFPSPawn* Pawn);
    /** A strip of living tissue, X, Y, W, H on a 1080-line screen. What's been lost is black and dry. */
    void DrawFlesh(int32 Which, float Level, float X, float Y, float W, float H, float Alpha, float Pulse, float Hurt);
    void DrawHeld(const AMyFPSPawn* Pawn);
    void DrawWall(float Alpha, float Reach);
    /** What to press, bottom centre. */
    void DrawHint(const FString& Line, float Alpha = 0.95f);
    /** Top right, one heartbeat: that's as far as you've got, and dying brings you back to it (AHMemory.h). */
    void DrawBeat();
    void DrawEyelids(float Open);
    void DrawDeathScreen(const class AMyFPSPawn* You);
    void DrawBodycamOverlay();
    void DrawMission();
    void DrawMenu(AAHPlayerController* PC);

    TWeakObjectPtr<AFacilityMissionDirector> MissionDirector;
    FString LastStamp;          // the timestamp freezes while the recorder drops frames
    float NextDirectorSearch = 0.f;

    // ---- flesh
    UPROPERTY(Transient)
    TArray<TObjectPtr<UMaterialInstanceDynamic>> FleshLooks;       // muscle, nerve, nerve
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> Wall;
    bool bLookedForFlesh = false;
    float ShownHealth = 1.f, ShownStamina = 1.f, ShownFood = 0.8f, FoodAlpha = 0.f;                // easing after the real ones
    float HurtFlash = 0.f;
    float BodyAlpha = 0.f, BodyHold = 6.f; float WindAlpha = 0.f;
    float HeldAlpha = 0.f, HeldHold = 0.f;
    FString LastHeld, LastNote;
};
