// AHMicComponent.h
// The microphone in the camera on his chest. You don't hear the world, you hear what that makes of it. On the player pawn.
//
//  - Its gain rides itself: a bang slams it shut and the room's echo comes back up nearly as loud as the bang.
//  - Gunshots are a dry blast plus the space they're fired in. Tiled closet, room, corridor, hall and open air are separate
//    sounds, blended by what UAHAcousticsComponent finds round your head at that moment, so walking from one into the other
//    while firing changes the shot as you go. An opening nearby lets some of it out, and you hear that outside.
//  - His heels come up through his ribs into the strap. Turning blows air across one side of it or the other.
//  - A hand on the camera is right on top of the microphone: everything else goes dull behind it.
//
// Console: ah.Mic 0 takes it off (the world as it was), ah.ShowShot 1 prints what each shot was made of.
// The sounds come from Tools/bodycam_sound.py; without them the gun falls back to its old single one.

#pragma once

#include "CoreMinimal.h"
#include "AHGunSpec.h"
#include "Components/ActorComponent.h"
#include "AHMicComponent.generated.h"

class UAHAcousticsComponent;
class UAudioComponent;
class USoundBase;
class USubmixEffectDynamicsProcessorPreset;
class USubmixEffectSubmixEQPreset;

UCLASS(ClassGroup = (Audio), meta = (BlueprintSpawnableComponent))
class MYPROJECT5_API UAHMicComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UAHMicComponent();
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

    /** 0 = no microphone, 1 = all of it (the BODYCAM EFFECTS setting). */
    void SetAmount(float In) { Amount = FMath::Clamp(In, 0.f, 1.f); }

    /** The five spaces a shot can be in, and how much of each this is. */
    struct FPart { const TCHAR* Name = nullptr; float Much = 0.f; };
    static void Spaces(const UAHAcousticsComponent& Room, FPart (&Parts)[5]);
    static void Say(const UAHAcousticsComponent& Room, const FPart (&Parts)[5]);

    /** Your own gun, this instant, in this room. False if those sounds aren't there (use the old one). */
    bool Shot(EAHGun Which = EAHGun::Pistol, float Volume = 1.f);
    /** A heel. Hard: running or landing, 0..1. */
    void Step(float Hard);
    /** Fingers on the housing for this long. */
    void Touch(float Seconds);
    /** How it's being carried, every frame: deg/s to the right, cm/s. */
    void Carry(float YawRate, float Speed);

    UPROPERTY(EditAnywhere, Category = "Microphone")
    float ShotVolume = 1.f;
    /** The bang against the room. The bang shuts the gain, so too much of it and there's no room left to hear. */
    UPROPERTY(EditAnywhere, Category = "Microphone")
    float CloseVolume = 0.62f;
    UPROPERTY(EditAnywhere, Category = "Microphone")
    float RoomVolume = 1.f;
    UPROPERTY(EditAnywhere, Category = "Microphone")
    float StepVolume = 0.55f;
    UPROPERTY(EditAnywhere, Category = "Microphone")
    float WindVolume = 0.55f;
    /** What's left of the wind indoors (it's then only the air he moves through himself). */
    UPROPERTY(EditAnywhere, Category = "Microphone", meta = (ClampMin = 0, ClampMax = 1))
    float WindIndoors = 0.38f;
    /** Automatic gain: over this level (dB) it holds back, by this ratio, and lets go again this slowly (ms). */
    UPROPERTY(EditAnywhere, Category = "Microphone")
    float GainThreshold = -21.f;
    UPROPERTY(EditAnywhere, Category = "Microphone")
    float GainRatio = 2.4f;
    UPROPERTY(EditAnywhere, Category = "Microphone")
    float GainRelease = 420.f;
    UPROPERTY(EditAnywhere, Category = "Microphone")
    float GainMakeup = 3.5f;
    /** The next shot takes the last one's echo down to this much of itself. Otherwise five quick shots are five echoes deep. */
    UPROPERTY(EditAnywhere, Category = "Microphone", meta = (ClampMin = 0, ClampMax = 1))
    float EchoUnder = 0.3f;
    /** ...and it sinks to this much of itself in the half second after the shot, by itself, or the next one's got nothing to stand out from. */
    UPROPERTY(EditAnywhere, Category = "Microphone", meta = (ClampMin = 0, ClampMax = 1))
    float EchoSinks = 0.42f;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    void PutOn(bool bWant);
    void Tone();
    UAudioComponent* Loop(const TCHAR* Name);

    UPROPERTY(Transient)
    TObjectPtr<USubmixEffectDynamicsProcessorPreset> Gain;
    UPROPERTY(Transient)
    TObjectPtr<USubmixEffectSubmixEQPreset> Shape;
    UPROPERTY(Transient)
    TObjectPtr<USubmixEffectDynamicsProcessorPreset> Stop;      // nothing gets past this: no digital crackle
    UPROPERTY(Transient)
    TObjectPtr<UAudioComponent> WindL;
    UPROPERTY(Transient)
    TObjectPtr<UAudioComponent> WindR;

    float Amount = 1.f;
    bool bOn = false;
    float Hand = 0.f, HandLeft = 0.f;           // over the microphone: 0..1, and for how much longer
    float ToneHand = -1.f, ToneAmount = -1.f;   // what the effects were last told
    float SureFor = 0.f;                        // the effects take the preset's defaults when they start: tell them again for a moment
    TArray<TWeakObjectPtr<UAudioComponent>> Echoes;
    float Yaw = 0.f, Going = 0.f, Gust = 0.f, BlowL = 0.f, BlowR = 0.f;
};
