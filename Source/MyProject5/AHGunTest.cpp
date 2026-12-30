// AHGunTest.cpp

#include "AHGunTest.h"
#include "AGun.h"
#include "AudioMixerBlueprintLibrary.h"
#include "BodycamLensComponent.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "OperatorArmsComponent.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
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
            Test->bClose = Args.Num() && Args[0] == TEXT("2");
            Test->Which = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0;
            Test->bJustFilm = Args.Num() && Args[0] == TEXT("3");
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

    // the same again for the close look
    const float CloseShots[] = { 1.0f, 2.5f, 4.0f, 5.5f, 11.1f, 12.6f, 14.1f };
    constexpr float CloseReloadAt = 6.2f, CloseAimFrom = 10.0f, CloseEnd = 14.8f;
    struct FView { float Until; FVector From, At; };         // from the gun, which is held about (38, 9, -11) out from the eye
    const FView Views[] = {
        { 1.5f, FVector(-4., -34., 4.), FVector(-2., 0., -5.) }, { 3.0f, FVector(-4., 36., 2.), FVector(-2., 0., -5.) },
        { 4.5f, FVector(34., -7., -4.), FVector(-2., 0., -6.) }, { 6.0f, FVector(4., -12., -40.), FVector(-2., 0., -6.) },
        { 10.f, FVector(8., -44., -4.), FVector(-4., -5., -10.) },
        { 11.6f, FVector(-4., -34., 4.), FVector(-2., 0., -5.) }, { 13.1f, FVector(-26., -13., 12.), FVector(-2., 0., -4.) }, { 99.f, FVector(34., -7., -4.), FVector(-2., 0., -6.) } };

    void Move(float How)
    {
        if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("ah.TestMove"))) Var->Set(How, ECVF_SetByConsole);
    }
}

void UAHGunLook::ModifyCamera(float DeltaTime, FVector ViewLocation, FRotator ViewRotation, float FOV, FVector& NewViewLocation, FRotator& NewViewRotation, float& NewFOV)
{
    const FTransform Eye(ViewRotation, ViewLocation);
    NewViewLocation = Eye.TransformPosition(From);
    NewViewRotation = (Eye.TransformPosition(At) - NewViewLocation).Rotation();
    NewFOV = Wide;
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
    if (bJustFilm) {}
    else if (!You->HasGunOf(Which)) You->TakeGun(Which ? 30 : 14, Which);
    for (int32 i = 0; i < 2 && !bJustFilm; ++i) You->TakeAmmo(Which, Which ? 28 : 13);
    You->AddTickPrerequisiteActor(this);
    // (Unreal goes silent behind another window: Editor Preferences > Allow Background Audio, or keep it in front)
    Folder = FPaths::ProjectSavedDir() / TEXT("dev/shots/gun");
    Track = TEXT("t,mouse_x,mouse_y,gun_yaw,gun_pitch,view_yaw,view_pitch,cam_yaw,cam_pitch,aim,x,y,z,off_yaw,off_pitch,miss_r,miss_l,r_middle,r_ring,r_pinky,l_index,l_middle,l_ring,l_pinky\n");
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
        if (Look) if (APlayerController* PC = Cast<APlayerController>(You->GetController()); PC && PC->PlayerCameraManager) PC->PlayerCameraManager->RemoveCameraModifier(Look);
        Move(0.f);
        if (AWorldSettings* World = GetWorldSettings())
        {
            const AWorldSettings* Usual = GetDefault<AWorldSettings>();
            World->MinUndilatedFrameTime = Usual->MinUndilatedFrameTime;
            World->MaxUndilatedFrameTime = Usual->MaxUndilatedFrameTime;
        }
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
    if (bJustFilm) {}
    else if (bClose)
    {
        By = FVector2D::ZeroVector;
        for (const float At : CloseShots) bFire |= Now(At);
        You->TestHands(By, Clock >= CloseAimFrom, bFire, Now(CloseReloadAt), false);
    }
    else
    {
    if (const AGun* Held = You->GetCurrentGun(); Held && Held->GetSpec().bAuto)
    {
        // one that goes on for as long as it's held: a long one down the sights, a short one from the hip
        You->TestHold((Clock >= 10.f && Clock < 11.4f) || (Clock >= 12.5f && Clock < 13.1f));
    }
    else for (const float At : Shots) bFire |= Now(At);
    const bool bWhole = !bClose && !bJustFilm;
    if (bWhole && Now(WalkAt)) Move(1.f);
    if (bWhole && Now(RunAt)) Move(2.f);
    if (bWhole && Now(StopAt)) Move(0.f);
    if (bWhole && Now(BackAt)) Move(1.f);
    if (bWhole && Now(KnockAt)) You->TestKnock(9.f);       // the camera's been hit: he'll want to put it straight
    You->TestHands(By, Clock >= AimFrom && Clock < AimTo, bFire, Now(ReloadAt), Clock >= CheckFrom && Clock < CheckTo);
    }

    AGun* Gun = nullptr;
    Gun = You->GetCurrentGun();
    const UCameraComponent* Cam = You->FindComponentByClass<UCameraComponent>();
    if (Gun && Cam && You->GetController())
    {
        const FRotator G = Gun->GetBarrelDirection().Rotation(), V = You->GetController()->GetControlRotation(), C = Cam->GetComponentRotation();
        const FVector At = Gun->GetPose().GetLocation();
        const UOperatorArmsComponent* Arms = You->FindComponentByClass<UOperatorArmsComponent>();
        auto Pad = [Arms](int32 Side, int32 Finger) { return Arms ? Arms->GetPadGap(Side, Finger) : 0.f; };
        if (bClose)
        {
            if (!Look)
            {
                if (APlayerController* PC = Cast<APlayerController>(You->GetController()); PC && PC->PlayerCameraManager)
                    Look = Cast<UAHGunLook>(PC->PlayerCameraManager->AddNewCameraModifier(UAHGunLook::StaticClass()));
                if (UBodycamLensComponent* Lens = You->FindComponentByClass<UBodycamLensComponent>()) Lens->SetBodycamLook(false);
            }
            for (const FView& One : Views)
            {
                if (Clock > One.Until) continue;
                const FVector Mid = Cam->GetComponentTransform().InverseTransformPosition(Gun->GetActorLocation());
                if (Look) { Look->From = Mid + One.From; Look->At = Mid + One.At; }
                break;
            }
        }
        Track += FString::Printf(TEXT("%.4f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.1f,%.1f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f\n"), Clock, Mouse.X, Mouse.Y, G.Yaw, FRotator::NormalizeAxis(G.Pitch),
            V.Yaw, FRotator::NormalizeAxis(V.Pitch), C.Yaw, FRotator::NormalizeAxis(C.Pitch), You->GetAimAlpha(),
            At.X, At.Y, At.Z, You->GetGunOffCentre().X, You->GetGunOffCentre().Y,
            Arms ? Arms->GetWristMiss(0) : 0.f, Arms ? Arms->GetWristMiss(1) : 0.f, Pad(0, 1), Pad(0, 2), Pad(0, 3), Pad(1, 0), Pad(1, 1), Pad(1, 2), Pad(1, 3));
    }
    if (bFilm && (bClose || (Frame & 1)))
    {
        FScreenshotRequest::RequestScreenshot(Folder / FString::Printf(TEXT("f_%04d.jpg"), Shot++), false, false);
    }
    if (Clock > (bJustFilm ? static_cast<float>(FMath::Max(Which, 1)) : bClose ? CloseEnd : End)) Destroy();
}
