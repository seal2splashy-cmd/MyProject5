// AHSettingsSave.h
// The player's settings, saved to Saved/SaveGames/AHSettings.sav (survives restarts and builds).
// AAHPlayerController loads them, applies them to the pawn / lens / audio / renderer, and saves on every change.
//
// Versions: 0 = before the photoreal pass (bodycam filter on by default). 2 = Dec 2026: the bodycam filter
// is OFF by default and the crosshair is off by default; LoadOrCreate migrates older saves once.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "AHSettingsSave.generated.h"

UCLASS()
class MYPROJECT5_API UAHSettingsSave : public USaveGame
{
    GENERATED_BODY()

public:
    /** Bumped when a default changes in a way old saves must pick up (see LoadOrCreate). */
    static constexpr int32 CurrentVersion = 3;

    /** Stays 0 in the class defaults on purpose: an old save without the field then reads as version 0. */
    UPROPERTY()
    int32 SettingsVersion = 0;

    UPROPERTY()
    float MouseSensitivity = 1.f;

    UPROPERTY()
    bool bInvertY = false;

    UPROPERTY()
    float FieldOfView = 100.f;

    /** 0..1 */
    UPROPERTY()
    float MasterVolume = 1.f;

    /** Exposure compensation (EV stops) on top of the realistic auto exposure. */
    UPROPERTY()
    float Brightness = 0.f;

    /** 0 off (a clean camera and your own ears), 1 reduced, 2 full: the bodycam's glass, strap and microphone (default). */
    UPROPERTY()
    int32 BodycamEffects = 2;

    /** How much the view moves with your body: 1 = as tuned, 0 = none, 2 = double. */
    UPROPERTY()
    float HeadMotion = 1.f;

    UPROPERTY()
    bool bMotionBlur = true;

    /** Weapons are aimed with their sights; the crosshair is an option. */
    UPROPERTY()
    bool bShowCrosshair = false;

    /** Render resolution in percent of the window, upscaled by TSR. 0 = AUTO (engine default for the display). */
    UPROPERTY()
    int32 RenderScale = 0;

    static UAHSettingsSave* LoadOrCreate();
    void Save();
};
