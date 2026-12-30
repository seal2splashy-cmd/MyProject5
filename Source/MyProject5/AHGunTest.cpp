// AHGunTest.cpp

#include "AHGunTest.h"
#include "AGun.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "MyFPSPawn.h"
#include "UnrealClient.h"

namespace AHGunTestLocal
{
    FAutoConsoleCommandWithWorldAndArgs CmdGunTest(TEXT("ah.GunTest"), TEXT("Moves the gun about by itself and films it (0 = just the numbers and the sound, in real time)"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            AAHGunTest* Test = World ? World->SpawnActorDeferred<AAHGunTest>(AAHGunTest::StaticClass(), FTransform::Identity) : nullptr;
            if (!Test) return;
            Test->bFilm = !(Args.Num() && Args[0] == TEXT("0"));
            Test->FinishSpawning(FTransform::Identity);
        }));

    // from, to (s), and how far the mouse goes in that time (deg: right, up)
    struct FSwipe { float From, To; FVector2D By; };
    const FSwipe Swipes[] = {
        { 1.0f, 1.7f, FVector2D(5., 0.) },          // inside the zone: only the gun
        { 2.2f, 2.5f, FVector2D(-70., 0.) },        // a snap round, and back
        { 3.7f, 4.0f, FVector2D(70., 0.) },
        { 5.0f, 5.5f, FVector2D(4., 14.) },         // up, and down
        { 5.8f, 6.3f, FVector2D(-4., -14.) },
        { 8.0f, 8.7f, FVector2D(14., 0.) },         // down the sights
        { 8.9f, 9.5f, FVector2D(-14., 0.) },
        { 23.4f, 24.1f, FVector2D(176., 0.) } };    // about face
    const float Shots[] = { 10.0f, 10.6f, 10.9f, 11.2f, 12.6f, 12.95f };
    constexpr float AimFrom = 7.0f, AimTo = 12.0f, WalkAt = 13.6f, RunAt = 15.4f, StopAt = 17.2f, ReloadAt = 18.2f, CheckFrom = 21.0f, CheckTo = 22.4f, KnockAt = 23.9f, BackAt = 24.4f, End = 29.f;

    void Move(float How)
    {
        if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("ah.TestMove"))) Var->Set(How, ECVF_SetByConsole);
    }
}

AAHGunTest::AAHGunTest()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;
}

void AAHGunTest::BeginPlay()
{
    Super::BeginPlay();
    You = Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
    if (!You)
    {
        Destroy();
        return;
    }
    if (!You->HasGun()) You->TakeGun(14);
    for (int32 i = 0; i < 2; ++i) You->TakeMagazine(13);
    You->AddTickPrerequisiteActor(this);
    if (!bFilm)
    {
        // Unreal goes quiet when something else is in front, and a silent recording's no use. Put back in EndPlay
        QuietBefore = FApp::GetUnfocusedVolumeMultiplier();
        FApp::SetUnfocusedVolumeMultiplier(1.f);
    }
    Folder = FPaths::ProjectSavedDir() / TEXT("dev/shots/gun");
    Track = TEXT("t,mouse_x,mouse_y,gun_yaw,gun_pitch,view_yaw,view_pitch,cam_yaw,cam_pitch,aim,x,y,z,off_yaw,off_pitch\n");
    // A steady 60 a second, for this world only. (Not FApp's fixed time step: that belongs to the whole editor, it stayed on
    // afterwards, and everything you played next ran as fast as the frame rate.)
    // Without the pictures it runs in real time and keeps the sound instead: the two go together afterwards.
    if (AWorldSettings* World = GetWorldSettings(); World && bFilm) World->MinUndilatedFrameTime = World->MaxUndilatedFrameTime = 1.f / 60.f;
}

void AAHGunTest::EndPlay(const EEndPlayReason::Type Reason)
{
    using namespace AHGunTestLocal;
    if (You)
    {
        Move(0.f);
        if (AWorldSettings* World = GetWorldSettings())
        {
            const AWorldSettings* Usual = GetDefault<AWorldSettings>();
            World->MinUndilatedFrameTime = Usual->MinUndilatedFrameTime;
            World->MaxUndilatedFrameTime = Usual->MaxUndilatedFrameTime;
        }
        if (!bFilm) FApp::SetUnfocusedVolumeMultiplier(QuietBefore);
        if (!bFilm) UAudioMixerBlueprintLibrary::StopRecordingOutput(this, EAudioRecordingExportType::WavFile, TEXT("gun_sound"), TEXT("dev/shots/gun"));      // (Saved/BouncedWavFiles/dev/shots/gun)
        FFileHelper::SaveStringToFile(Track, *(Folder / TEXT("track.csv")));
        UE_LOG(LogTemp, Display, TEXT("[gun] done: %d frames, %d pictures"), Frame, Shot);
    }
    Super::EndPlay(Reason);
}

void AAHGunTest::Tick(float DeltaTime)
{
    using namespace AHGunTestLocal;
    Super::Tick(DeltaTime);
    if (!You) return;
    const float Was = Clock;
    if (!bFilm && Frame == 0) UAudioMixerBlueprintLibrary::StartRecordingOutput(this, End + 2.f);
    Clock += DeltaTime;
    ++Frame;
    auto Now = [&](float At) { return Was < At && Clock >= At; };

    FVector2D By = FVector2D::ZeroVector;
    for (const FSwipe& S : Swipes)
    {
        // hands start and stop smoothly
        auto Along = [&S](float T) { return FMath::SmoothStep(S.From, S.To, T); };
        By += S.By * (Along(Clock) - Along(Was));
    }
    Mouse += By;
    bool bFire = false;
    for (const float At : Shots) bFire |= Now(At);
    if (Now(WalkAt)) Move(1.f);
    if (Now(RunAt)) Move(2.f);
    if (Now(StopAt)) Move(0.f);
    if (Now(BackAt)) Move(1.f);
    if (Now(KnockAt)) You->TestKnock(9.f);       // the camera's been hit: he'll want to put it straight
    You->TestHands(By, Clock >= AimFrom && Clock < AimTo, bFire, Now(ReloadAt), Clock >= CheckFrom && Clock < CheckTo);

    AGun* Gun = nullptr;
    for (TActorIterator<AGun> It(GetWorld()); It && !Gun; ++It) Gun = *It;
    const UCameraComponent* Cam = You->FindComponentByClass<UCameraComponent>();
    if (Gun && Cam && You->GetController())
    {
        const FRotator G = Gun->GetBarrelDirection().Rotation(), V = You->GetController()->GetControlRotation(), C = Cam->GetComponentRotation();
        const FVector At = Gun->GetPose().GetLocation();
        Track += FString::Printf(TEXT("%.4f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n"), Clock, Mouse.X, Mouse.Y, G.Yaw, FRotator::NormalizeAxis(G.Pitch),
            V.Yaw, FRotator::NormalizeAxis(V.Pitch), C.Yaw, FRotator::NormalizeAxis(C.Pitch), You->GetAimAlpha(),
            At.X, At.Y, At.Z, You->GetGunOffCentre().X, You->GetGunOffCentre().Y);
    }
    if (bFilm && (Frame & 1))
    {
        FScreenshotRequest::RequestScreenshot(Folder / FString::Printf(TEXT("f_%04d.jpg"), Shot++), false, false);
    }
    if (Clock > End) Destroy();
}
