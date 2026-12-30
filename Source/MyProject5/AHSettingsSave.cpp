// AHSettingsSave.cpp

#include "AHSettingsSave.h"
#include "Kismet/GameplayStatics.h"

namespace
{
    const TCHAR* SlotName = TEXT("AHSettings");
}

UAHSettingsSave* UAHSettingsSave::LoadOrCreate()
{
    if (UGameplayStatics::DoesSaveGameExist(SlotName, 0))
    {
        if (UAHSettingsSave* Loaded = Cast<UAHSettingsSave>(UGameplayStatics::LoadGameFromSlot(SlotName, 0)))
        {
            if (Loaded->SettingsVersion < 2)
            {
                // Photoreal pass: the bodycam filter and the crosshair are now opt-in. Everyone starts
                // from the clean camera once; they can switch either back on in Settings.
                Loaded->BodycamEffects = 0;
                Loaded->bShowCrosshair = false;
            }
            if (Loaded->SettingsVersion < 3)
            {
                Loaded->BodycamEffects = 2;     // it's what the game's meant to look and sound like now
            }
            if (Loaded->SettingsVersion < CurrentVersion)
            {
                Loaded->SettingsVersion = CurrentVersion;
                Loaded->Save();
            }
            return Loaded;
        }
    }
    UAHSettingsSave* Fresh = Cast<UAHSettingsSave>(UGameplayStatics::CreateSaveGameObject(UAHSettingsSave::StaticClass()));
    if (Fresh)
    {
        Fresh->SettingsVersion = CurrentVersion;
    }
    return Fresh;
}

void UAHSettingsSave::Save()
{
    UGameplayStatics::SaveGameToSlot(this, SlotName, 0);
}
