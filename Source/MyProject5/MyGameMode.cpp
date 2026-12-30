#include "MyGameMode.h"
#include "MyFPSPawn.h"
#include "MyHUD.h"
#include "AHPlayerController.h"
#include "AHBadLights.h"

AMyGameMode::AMyGameMode()
{
    DefaultPawnClass = AMyFPSPawn::StaticClass();
    HUDClass = AMyHUD::StaticClass();
    PlayerControllerClass = AAHPlayerController::StaticClass();   // pause / title / settings
}

void AMyGameMode::StartPlay()
{
    AHLights::Chill(GetWorld());                // before anything's woken up and written down how bright its lamps are
    Super::StartPlay();
}
