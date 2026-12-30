// AHMicComponent.cpp

#include "AHMicComponent.h"
#include "AHAcousticsComponent.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "RealismUtils.h"
#include "Sound/SoundBase.h"
#include "SubmixEffects/AudioMixerSubmixEffectDynamicsProcessor.h"
#include "SubmixEffects/AudioMixerSubmixEffectEQ.h"

namespace AHMicLocal
{
    TAutoConsoleVariable<int32> CVarMic(TEXT("ah.Mic"), 1, TEXT("0 = without the camera's microphone in between"));
    TAutoConsoleVariable<int32> CVarShowShot(TEXT("ah.ShowShot"), 0, TEXT("1 = print what each gunshot was made of"));
    FAutoConsoleCommandWithWorld CmdWhatRoom(TEXT("ah.WhatRoom"), TEXT("Prints what a shot would sound like fired from here"),
        FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
        {
            const APawn* You = UGameplayStatics::GetPlayerPawn(World, 0);
            const UAHAcousticsComponent* Room = You ? You->FindComponentByClass<UAHAcousticsComponent>() : nullptr;
            if (!Room) return;
            UAHMicComponent::FPart Parts[5];
            UAHMicComponent::Spaces(*Room, Parts);
            UAHMicComponent::Say(*Room, Parts);
        }));
}
using namespace AHMicLocal;

UAHMicComponent::UAHMicComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
}

void UAHMicComponent::BeginPlay()
{
    Super::BeginPlay();
    Gain = NewObject<USubmixEffectDynamicsProcessorPreset>(this);
    Shape = NewObject<USubmixEffectSubmixEQPreset>(this);
    Stop = NewObject<USubmixEffectDynamicsProcessorPreset>(this);
    FSubmixEffectDynamicsProcessorSettings S;
    S.DynamicsProcessorType = ESubmixEffectDynamicsProcessorType::Limiter;
    S.PeakMode = ESubmixEffectDynamicsPeakMode::Peak;
    S.LookAheadMsec = 4.f;
    S.AttackTimeMsec = 1.f;
    S.ReleaseTimeMsec = 70.f;
    S.ThresholdDb = -3.f;
    S.Ratio = 20.f;
    S.KneeBandwidthDb = 0.f;
    S.InputGainDb = S.OutputGainDb = 0.f;
    Stop->Settings = S;
    Stop->SetSettings(S);
}

void UAHMicComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    PutOn(false);
    Super::EndPlay(Reason);
}

void UAHMicComponent::PutOn(bool bWant)
{
    if (bOn == bWant || !Gain || !Shape) return;
    bOn = bWant;
    if (bOn)
    {
        ToneHand = ToneAmount = -1.f;
        Tone();
        UAudioMixerBlueprintLibrary::AddMasterSubmixEffect(this, Shape);     // the hole in the case first,
        UAudioMixerBlueprintLibrary::AddMasterSubmixEffect(this, Gain);      // then the electronics
        UAudioMixerBlueprintLibrary::AddMasterSubmixEffect(this, Stop);
        SureFor = 1.f;
    }
    else
    {
        UAudioMixerBlueprintLibrary::RemoveMasterSubmixEffect(this, Shape);
        UAudioMixerBlueprintLibrary::RemoveMasterSubmixEffect(this, Gain);
        UAudioMixerBlueprintLibrary::RemoveMasterSubmixEffect(this, Stop);
        if (WindL) WindL->Stop();
        if (WindR) WindR->Stop();
    }
}

void UAHMicComponent::Tone()
{
    if (SureFor <= 0.f && FMath::Abs(ToneHand - Hand) < 0.03f && FMath::Abs(ToneAmount - Amount) < 0.01f) return;
    ToneHand = Hand;
    ToneAmount = Amount;

    // A small capsule behind a grille: thin at the very bottom, a push in the middle, not much at the top. Fingers over it take
    // everything over a few hundred cycles and leave a lump underneath.
    FSubmixEffectSubmixEQSettings Q;
    auto Band = [&Q](float Hz, float Width, float Db)
    {
        FSubmixEffectEQBand B;
        B.Frequency = Hz;
        B.Bandwidth = Width;
        B.GainDb = Db;
        B.bEnabled = true;
        Q.EQBands.Add(B);
    };
    const float A = Amount;
    Band(45.f, 1.2f, FMath::Lerp(-3.f * A, -2.f, Hand));
    Band(170.f, 1.6f, 5.f * Hand);
    Band(1700.f, 1.5f, FMath::Lerp(1.8f * A, -11.f, Hand));
    Band(4200.f, 1.4f, FMath::Lerp(-0.5f * A, -20.f, Hand));
    Band(8500.f, 1.3f, FMath::Lerp(-4.5f * A, -26.f, Hand));
    Band(14500.f, 1.2f, FMath::Lerp(-9.f * A, -30.f, Hand));
    Shape->Settings = Q;
    Shape->SetSettings(Q);

    FSubmixEffectDynamicsProcessorSettings D;
    D.DynamicsProcessorType = ESubmixEffectDynamicsProcessorType::Compressor;
    D.PeakMode = ESubmixEffectDynamicsPeakMode::Peak;
    D.LookAheadMsec = 1.f;
    D.AttackTimeMsec = 11.f;         // it's slower than a gunshot: the crack gets by, and then it shuts. Any quicker and every shot after the first drowns in the last one's echo
    D.ReleaseTimeMsec = GainRelease;
    D.ThresholdDb = GainThreshold;
    D.Ratio = FMath::Lerp(1.f, GainRatio, A);
    D.KneeBandwidthDb = 9.f;
    D.InputGainDb = 0.f;
    D.OutputGainDb = GainMakeup * A;
    Gain->Settings = D;
    Gain->SetSettings(D);
}

UAudioComponent* UAHMicComponent::Loop(const TCHAR* Name)
{
    USoundBase* Sound = AHRealism::GeneratedSound(Name);
    return Sound ? UGameplayStatics::SpawnSound2D(this, Sound, 0.001f, 1.f, FMath::FRandRange(0.f, 6.f), nullptr, false, false) : nullptr;
}

void UAHMicComponent::Carry(float YawRate, float Speed)
{
    Yaw = YawRate;
    Going = Speed;
}

void UAHMicComponent::Touch(float Seconds)
{
    if (!bOn) return;
    HandLeft = FMath::Max(HandLeft, Seconds);
    if (USoundBase* Rub = AHRealism::RandomVariant(TEXT("SW_Mic_Rub"), 5)) UGameplayStatics::PlaySound2D(this, Rub, 0.8f * Amount, FMath::FRandRange(0.92f, 1.08f));
}

void UAHMicComponent::Step(float Hard)
{
    if (!bOn) return;
    const bool bHard = Hard > 0.45f;
    if (USoundBase* Knock = AHRealism::RandomVariant(bHard ? TEXT("SW_Mic_Thump") : TEXT("SW_Mic_Step"), 8))
    {
        UGameplayStatics::PlaySound2D(this, Knock, StepVolume * Amount * FMath::Lerp(0.45f, 1.f, FMath::Clamp(Hard, 0.f, 1.f)), FMath::FRandRange(0.9f, 1.12f));
    }
}

void UAHMicComponent::Spaces(const UAHAcousticsComponent& Room, FPart (&Parts)[5])
{
    // What it's fired in. By size, in steps of the ear's: 12, 95 and 1500 cubic metres are a closet, a room and a hall.
    const float Size = FMath::Loge(FMath::Max(Room.GetVolume(), 4.f));
    const float Tiny = 1.f - FMath::SmoothStep(FMath::Loge(16.f), FMath::Loge(70.f), Size);
    const float Hall = FMath::SmoothStep(FMath::Loge(220.f), FMath::Loge(1300.f), Size);
    const float Out = FMath::SmoothStep(0.06f, 0.55f, Room.GetOpenness());
    const float Long = Room.GetCorridor() * (1.f - 0.6f * Hall);
    const float In = 1.f - 0.92f * FMath::SmoothStep(0.35f, 0.8f, Room.GetOpenness());
    const float Hardness = FMath::Lerp(1.12f, 0.55f, FMath::Clamp((Room.GetAbsorption() - 0.1f) / 0.4f, 0.f, 1.f));   // tile throws it all back, soil doesn't
    const FPart Got[5] = {
        { TEXT("SW_Shot_Tiny"), Tiny * (1.f - Long) * In * Hardness * 1.1f },
        { TEXT("SW_Shot_Room"), (1.f - Tiny) * (1.f - Hall) * (1.f - Long) * In * Hardness },
        { TEXT("SW_Shot_Corridor"), Long * In * Hardness },
        { TEXT("SW_Shot_Hall"), Hall * (1.f - Long) * In * Hardness },
        { TEXT("SW_Shot_Out"), Out } };
    for (int32 i = 0; i < 5; ++i) Parts[i] = Got[i];
}

bool UAHMicComponent::Shot(EAHGun Which, float Volume)
{
    // its own bang if it's got one; if not the pistol's, made bigger or smaller. The room does the same to all of them, lower down for the big ones.
    static const TCHAR* const Own[] = { TEXT("SW_Shot_Close"), TEXT("SW_Shot_Revolver"), TEXT("SW_Shot_Pump"), TEXT("SW_Shot_SMG"), TEXT("SW_Shot_Sawn"), TEXT("SW_Shot_Carbine") };
    static const float Deep[] = { 1.f, 0.90f, 0.72f, 1.10f, 0.66f, 0.95f }, Loud[] = { 1.f, 1.12f, 1.25f, 0.85f, 1.35f, 1.15f };
    const int32 Gun = FMath::Clamp(static_cast<int32>(Which), 0, 5);
    USoundBase* Close = Gun ? AHRealism::RandomVariant(Own[Gun], 6) : nullptr;
    const float Pitch = Close ? 1.f : Deep[Gun], Tail = FMath::Lerp(1.f, Deep[Gun], 0.7f);
    if (!Close) Close = AHRealism::RandomVariant(Own[0], 8);
    Volume *= Loud[Gun];
    const UAHAcousticsComponent* Room = GetOwner() ? GetOwner()->FindComponentByClass<UAHAcousticsComponent>() : nullptr;
    if (!Close || !Room) return false;
    const float V = Volume * ShotVolume;
    UGameplayStatics::PlaySound2D(this, Close, V * CloseVolume, Pitch * FMath::FRandRange(0.97f, 1.03f));

    FPart Parts[5];
    Spaces(*Room, Parts);
    for (const TWeakObjectPtr<UAudioComponent>& Echo : Echoes) if (Echo.IsValid()) Echo->AdjustVolume(0.1f, FMath::Max(EchoUnder * EchoSinks, 0.001f));
    Echoes.Reset();
    for (const FPart& P : Parts)
    {
        // equal power: two halves are as loud as one whole
        if (const float Much = FMath::Sqrt(FMath::Clamp(P.Much, 0.f, 1.3f)); Much > 0.18f)
        {
            Echoes.Add(UGameplayStatics::SpawnSound2D(this, AHRealism::RandomVariant(P.Name, 4), V * RoomVolume * Much, Tail * FMath::FRandRange(0.96f, 1.04f)));
            if (UAudioComponent* Echo = Echoes.Last().Get()) Echo->AdjustVolume(0.55f, EchoSinks);
        }
    }
    if (CVarShowShot.GetValueOnGameThread()) Say(*Room, Parts);
    return true;
}

void UAHMicComponent::Say(const UAHAcousticsComponent& Room, const FPart (&Parts)[5])
{
    UE_LOG(LogTemp, Display, TEXT("[shot] %.0f m3, %.0f%% open, corridor %.2f, soaks %.2f: closet %.2f room %.2f corridor %.2f hall %.2f outside %.2f"), Room.GetVolume(), Room.GetOpenness() * 100.f,
        Room.GetCorridor(), Room.GetAbsorption(), Parts[0].Much, Parts[1].Much, Parts[2].Much, Parts[3].Much, Parts[4].Much);
}

void UAHMicComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    PutOn(Amount > 0.01f && CVarMic.GetValueOnGameThread() != 0);
    if (!bOn) return;

    SureFor -= DeltaTime;
    HandLeft -= DeltaTime;
    Hand = FMath::FInterpTo(Hand, HandLeft > 0.f ? 1.f : 0.f, DeltaTime, HandLeft > 0.f ? 22.f : 9.f);
    Tone();

    // Air: a bit from going forwards, a lot from whipping round, more on the side that's leading. Outdoors there's a wind as well.
    const UAHAcousticsComponent* Room = GetOwner() ? GetOwner()->FindComponentByClass<UAHAcousticsComponent>() : nullptr;
    const float Open = Room ? FMath::SmoothStep(0.15f, 0.6f, Room->GetOpenness()) : 0.f;
    Gust = FMath::FInterpTo(Gust, FMath::FRandRange(-1.f, 1.f), DeltaTime, 1.2f);
    const float Turn = FMath::Clamp(Yaw / 260.f, -1.5f, 1.5f);
    const float Ahead = FMath::Square(FMath::Clamp(Going / 510.f, 0.f, 1.2f)) * 0.75f;
    const float Weather = Open * (0.34f + 0.9f * Gust);
    const float Much = WindVolume * Amount * FMath::Lerp(WindIndoors, 1.f, Open);
    const float L = FMath::Max(0.f, Ahead + Weather + FMath::Max(0.f, -Turn) + 0.12f * FMath::Abs(Turn));
    const float R = FMath::Max(0.f, Ahead + Weather * 0.8f + FMath::Max(0.f, Turn) + 0.12f * FMath::Abs(Turn));
    BlowL = FMath::FInterpTo(BlowL, L, DeltaTime, L > BlowL ? 16.f : 5.f);
    BlowR = FMath::FInterpTo(BlowR, R, DeltaTime, R > BlowR ? 16.f : 5.f);
    if (!WindL) WindL = Loop(TEXT("SW_Mic_WindL_Loop"));
    if (!WindR) WindR = Loop(TEXT("SW_Mic_WindR_Loop"));
    if (WindL) { if (!WindL->IsPlaying()) WindL->Play(); WindL->SetVolumeMultiplier(FMath::Clamp(BlowL, 0.f, 1.5f) * Much + 0.0005f); WindL->SetPitchMultiplier(0.85f + 0.3f * FMath::Min(BlowL, 1.f)); }
    if (WindR) { if (!WindR->IsPlaying()) WindR->Play(); WindR->SetVolumeMultiplier(FMath::Clamp(BlowR, 0.f, 1.5f) * Much + 0.0005f); WindR->SetPitchMultiplier(0.85f + 0.3f * FMath::Min(BlowR, 1.f)); }
}
