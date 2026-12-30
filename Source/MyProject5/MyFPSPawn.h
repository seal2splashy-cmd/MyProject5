#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "MyFPSPawn.generated.h"

class UCapsuleComponent;
class UCameraComponent;
class USkeletalMeshComponent;
class USkeletalMesh;
class UAnimationAsset;
class UMeleeCombatComponent;
class UGrappleComponent;
class UAHLimbsComponent;
class UAHWoundsComponent;
class UOperatorArmsComponent;
class UBodycamLensComponent;
class UAHAcousticsComponent;
class UAHMicComponent;
class UAHAmbienceComponent;
class UBodycamTorchComponent;
class UAudioComponent;
class USoundBase;
class AGun;
class AAHInteractable;
class AEnemy;

/** What became of something that was coming at you. */
enum class EAHMet : uint8
{
    No,         // nothing in the way
    Blocked,    // you stopped it, and it hurt your arms
    Parried,    // you turned it away, and whoever's behind it is off balance
    Caught,     // you've got hold of it
    Broken      // you had something in the way, and it came through it
};

/**
 * The player. Manual movement (no CharacterMovement), stamina, bodycam camera, FP arms, weapons.
 * Nov 2026 realism pass (Docs/REALISM.md): real-world walking/sprinting speeds with momentum,
 * footstep-paced head bob, per-surface footsteps that enemies hear, fall damage, breathing that
 * gets heavier as you tire, lean that stops at walls, ADS that raises the gun, and a visibility
 * value (light you're standing in + your torch) that enemies' eyes use.
 */
UCLASS()
class MYPROJECT5_API AMyFPSPawn : public APawn
{
    GENERATED_BODY()

public:
    AMyFPSPawn();

    AGun* GetCurrentGun() const { return CurrentGun; }
    UBodycamTorchComponent* GetTorch() const { return bHasTorch ? Torch : nullptr; }
    UAHAmbienceComponent* GetAmbience() const { return Ambience; }
    UOperatorArmsComponent* GetOperatorArms() const { return OperatorArms; }
    /** Picked one up. */
    void GiveTorch();
    UBodycamLensComponent* GetBodycamLens() const { return BodycamLens; }

    // HUD accessors
    float GetHealth() const     { return CurrentHealth; }
    float GetMaxHealth() const  { return MaxHealth; }
    float GetStamina() const    { return Stamina; }
    float GetMaxStamina() const { return MaxStamina; }
    bool  IsDead() const        { return bIsDead; }
    float GetDeathTime() const  { return DeathTime; }
    /** How you go down, and what you see of it (AHDying.h). */
    class UAHDyingComponent* GetDying() const { return Dying; }
    AActor* GetKiller() const { return KilledBy.Get(); }
    /** You've just come round: your eyes open. */
    void Waken();
    /** 1: they're open. */
    float GetWaking() const;
    bool  IsMeleeEquipped() const;
    FString GetMeleeWeaponName() const;

    /** How easy you are to see: 0 = in the dark, torch off; 1 = lit up. Crouching lowers it. */
    float GetVisibility01() const { return Visibility; }
    /** True if the torch is on and Point is inside its beam (the beam itself gives you away). */
    bool IsTorchShiningAt(const FVector& Point) const;

    // ---- Interaction (F): doors, pickups
    /** "[F] ..." text for the HUD, empty when you're not looking at anything usable. */
    FString GetInteractPrompt() const;
    float GetPlanarSpeed() const { return static_cast<float>(PlanarVelocity.Size()); }

    /** Something has hold of you (the Gaunt): no moving or looking, your view is dragged to its face. */
    void Grab(AActor* By, float Seconds);

    // ---- Scripted moments (AHOpening): something else moves your head, you can only look and click
    void BeginScene();
    /** FocusCm > 0: that's the distance you can see sharply. FOV 0: your usual one. */
    void SetSceneView(const FVector& Eyes, const FRotator& View, float FocusCm = 0.f, float FOV = 0.f);
    float GetBaseFOV() const { return BaseFOV; }
    /** Hands back control, standing at Feet. */
    void EndScene(const FVector& Feet, float Yaw);
    bool IsInScene() const { return bInScene; }
    bool IsClambering() const { return bClambering; }
    bool IsPlanted() const { return bIsOnGround; }
    /** As if Space had been pressed (AAHWalkTest). */
    void PressJump() { StartJump(); }
    /** A line at the bottom of the screen while a scene has you. */
    void SetScenePrompt(const FString& Line) { ScenePrompt = Line; }
    const FString& GetScenePrompt() const { return ScenePrompt; }
    /** One line of an ending, on its own in the middle of the screen. On white, or on black. */
    void SetEndingLine(const FString& Line, bool bOnWhite) { ScenePrompt = Line; Ending = bOnWhite ? 2 : 1; EndingAt = GetWorld()->GetTimeSeconds(); }
    /** 0: not an ending, 1: on black, 2: on white. */
    int32 GetEnding(float& Age) const { Age = static_cast<float>(GetWorld()->GetTimeSeconds() - EndingAt); return Ending; }
    FVector2D TakeSceneLook() { const FVector2D Was = SceneLook; SceneLook = FVector2D::ZeroVector; return Was; }
    int32 TakeSceneClicks() { const int32 Was = SceneClicks; SceneClicks = 0; return Was; }
    /** Bare hands and nothing else, until a gun is found (GiveGun). */
    void StartUnarmed();
    void GiveGun() { bHasGun = true; bHasPistol = true; }
    /** One you found: it's in your hands, with that much in it. False if you've got one. */
    bool TakeGun(int32 Rounds, int32 Which = 0);
    /** Has he got that one (EAHGun)? */
    bool HasGunOf(int32 Which) const { return Which == 0 ? bHasPistol && bHasGun : GunOf(Which) != nullptr; }
    AGun* GunOf(int32 Which) const;
    bool CanTakeAmmo(int32 Which) const;
    bool TakeAmmo(int32 Which, int32 Rounds);
    bool HasGun() const { return bHasGun; }
    /** Something to hit with. False if you've got one. */
    bool TakeWeapon(TSubclassOf<class AMeleeWeapon> Kind);
    bool HasWeapon(TSubclassOf<class AMeleeWeapon> Kind) const;
    /** What's on you, for taking up the lift and for coming back to (AHMemory.h). */
    void Pack(struct FAHKit& Kit) const;
    void Unpack(const FAHKit& Kit);
    /** There, on your feet, looking that way. */
    void StandAt(const FVector& Feet, float Yaw);
    float GetStandingEyeHeight() const { return StandingHalfHeight + 60.f; }
    FVector GetFeetLocation() const;

    /** A short pitch jolt of the view (degrees), e.g. a melee impact through the arms. Respects camera-shake settings. */
    void AddViewKick(float Degrees) { LandingShakeImpulse = FMath::Max(LandingShakeImpulse, Degrees); }
    bool IsGrabbed() const { return bGrabbed; }

    // ---- Free hand / grappling (UGrappleComponent, Docs/GRAPPLE.md)
    UGrappleComponent* GetGrapple() const { return Grapple; }

    // ---- Your body is disposable (AHLimbs.h)
    const UAHLimbsComponent* GetLimbs() const { return Limbs; }
    UAHLimbsComponent* GetLimbs() { return Limbs; }
    /** What your left arm is (AHArmForm.h). */
    class UAHArmFormComponent* GetArmForm() const { return ArmForm; }
    /** A body worth eating from, right in front of you. */
    class AEnemy* FindCarcass() const;
    void EatFrom(class AEnemy* Body);
    /** That arm is there, all of it. (Only the left one comes off so far.) */
    bool HasArm(bool bLeft) const;
    /** Your left forearm. It leaves at that speed (cm/s). False if it's already gone. */
    UFUNCTION(BlueprintCallable, Category = "Body")
    bool LoseArm(const FVector& Leaving, AActor* By);
    /** 1 = full, 0 = nothing left to heal with. */
    UFUNCTION(BlueprintPure, Category = "Body")
    float GetHunger01() const { return FMath::Clamp(Food / 100.f, 0.f, 1.f); }
    void Eat(float Amount) { Food = FMath::Min(100.f, Food + Amount); }
    /** 0..1 while you're pulling your own arm off. */
    float GetOwnTear01() const { return OwnTear; }
    UMeleeCombatComponent* GetMelee() const { return Melee; }

    // ---- The smiling woman (AHSmile.h): what you say to her, and what you show her
    /** Something's said to you: the words, for this long. */
    void Hear(const FString& Line, float Seconds);
    /** What you could do about it, small, underneath. */
    void Suggest(const FString& Line, float Seconds);
    const FString& GetHeard(float& OutAlpha) const;
    const FString& GetSuggestion(float& OutAlpha) const;
    /** Watch for a nod or a shake of the head from now on (or stop). */
    void ListenToHead(bool bListen);
    /** 1 = you nodded, -1 = you shook it, 0 = neither yet. */
    int32 TakeHeadAnswer() { const int32 Was = HeadAnswer; HeadAnswer = 0; return Was; }
    /** Call it every frame somebody's there to see: X pulls your mouth open instead of your arm off. */
    void OfferMouth(AActor* To);
    /** 0..1 while you're pulling it; 1 = all the way. */
    UFUNCTION(BlueprintPure, Category = "Body")
    float GetMouthTear01() const { return MouthTear; }
    bool IsTearingMouth() const { return bTearingMouth; }
    /** How far open it's stayed (mirrors show it). Closes slowly, and never quite. */
    float GetMouthOpen() const { return MouthOpen; }
    UFUNCTION(BlueprintCallable, Category = "Body")
    void TearMouth(float HowFar);
    /** For testing: as if X was held. */
    UFUNCTION(BlueprintCallable, Category = "Body")
    void PullMouth(bool bPull) { bTearingMouth = bPull; }
    // ---- both mouse buttons, with the Choir in front of you (AHChoir.h)
    /** Something of it, off, and in your hands: it stays there till you let a button go. */
    void TakeFromChoir(class AAHChoirSkin* Sheet, class AAHChoirHead* Head);
    /** It isn't in your hands any more. */
    void LostChoir() { bOnChoir = false; }
    /** Bare hands. With something in the right one, only the left's any use. */
    bool HasBothHands() const;
    // ---- one thing in your left hand: a lantern, a bucket, a bell (AHArchive.h)
    bool TakeLure(class AAHLure* It);
    void DropLure(bool bThrow);
    class AAHLure* GetLure() const { return Lure.Get(); }
    /** Where that hand has to be. False if there's nothing in it. */
    bool GetLureHand(FVector& Out) const;
    /** Where your hands are if they're on it, or on a bit of it (world). Kind: 0 skin, 1 a head. */
    bool GetChoirHands(FVector& L, FVector& R, int32& Kind) const;
    FString GetChoirPrompt() const;
    class AAHChoir* GetChoir() const { return bOnChoir ? Choir.Get() : nullptr; }
    /** For testing: as if both buttons were down, and the mouse going this way. */
    UFUNCTION(BlueprintCallable, Category = "Choir")
    void HoldChoir(bool bDown, const FVector2D& Mouse);
    // ---- being hit (MyFPSPawnHurt.cpp, Docs/ATTACKS.md)
    /** Somebody's blow has just got to you: is there anything in the way of it? Weight: the damage it'd do. Stopping it costs you. */
    EAHMet Meet(AEnemy* From, const FVector& At, float Weight, bool bThrough);
    /** Which way it was going, and where it got you: 0 your head, 1 your chest, 2 your gut, 3 your legs. */
    void FeelBlow(const FVector& Way, const FVector& At, float Strength, int32 Zone);
    /** Your hands, up in front of your face before you've thought about it. False: they aren't. From: which side it's coming from (-1 left, 1 right). */
    bool IsShielding(float& From) const;
    /** Hit it often enough and it goes dead: it hangs there for a couple of seconds. */
    void HurtArm(bool bLeft, float Strength);
    bool IsArmDead(bool bLeft) const;
    /** It's there, and it does what it's told. */
    bool ArmWorks(bool bLeft) const { return HasArm(bLeft) && !IsArmDead(bLeft); }
    /** 1: it's hanging. Eases back. */
    float GetArmLimp(bool bLeft) const { return ArmLimp[bLeft ? 1 : 0]; }
    /** Your shoulders go after your head does. Whoever draws them takes it, once. */
    FVector TakeShoulderShove() { const FVector Shove = ShoulderShove; ShoulderShove = FVector::ZeroVector; return Shove; }
    /** Your legs have gone from under you. */
    void Trip(float Seconds);
    /** There goes your breath. */
    void Wind(float Seconds);
    /** It isn't holding you any more (null: nobody is). */
    void LetLoose(const AActor* From);
    AActor* GetGrabber() const { return bGrabbed ? GrabbedBy.Get() : nullptr; }
    /** It's got you by the arms, but you've got it too: turn, and it comes round with you. Left and right shakes it off sooner. */
    void Wrestle(AActor* By, float Seconds);
    bool IsWrestling() const { return bGrabbed && bWrestling; }
    bool IsTripped() const;
    void TeachGuard();
    /** A shove to the whole body (cm/s, horizontal). */
    void AddBodyPush(const FVector& Push) { PlanarVelocity += FVector(Push.X, Push.Y, 0.f); }
    /** Knees: negative = drop (cm/s into the leg spring). */
    void AddBodyDip(float CmPerSec) { BodyDipVel += CmPerSec; }
    /** Bend at the waist: head and shoulders go this far down (cm) and a bit forward for this long, then come back up. */
    /** Something has your foot: this much of your speed is left. Call it every frame it does. */
    void Hobble(float Left) { HobbleLeft = FMath::Min(HobbleLeft, Left); }
    class UAHStampComponent* GetStamp() const { return Stamp; }
    /** What F would use. */
    AAHInteractable* GetFocused() const { return Focused.Get(); }
    void Stoop(float Cm, float Seconds) { StoopWanted = FMath::Clamp(Cm, 0.f, 60.f); StoopLeft = Seconds; }
    /** A jolt through the arms: camera-space cm/s, and pitch/yaw/roll deg/s. */
    void AddArmKick(const FVector& Loc, const FVector& Rot) { SwayLocVel += Loc; SwayRotVel += Rot; }
    void SpendStamina(float Amount);
    /** The body going with a swing: extra yaw, pitch, roll of the view (degrees). Call every frame it applies; it
     *  eases in, and back out by itself. */
    void SetMeleeLean(const FVector& YawPitchRoll) { MeleeLeanWanted = YawPitchRoll; }
    /** How whatever is held in the hands sways right now (steps, breath, turning, kicks), camera space. */
    void GetCarrySway(FVector& OutLoc, FRotator& OutRot) const { OutLoc = SwayCurrentLoc; OutRot = SwayCurrentRot; }
    /** Draw arms and weapons where they really are instead of shrunk towards the eye (holding somebody). */
    void SetHandsAtRealDepth(bool bReal);
    /** Just took hold of somebody: no sprinting, no aiming. */
    void OnGrabbedEnemy();
    /** Two steps = 2 pi. */
    float GetStridePhase() const { return HeadBobTimer * 0.5f; }
    /** Speed on the measured-people scale (m/s, AHGaitData.h): this game's walk is their brisk walk, its sprint a
     *  hard run. 0..1 of it is being used right now (GetGaitAlpha), and this stride's arm swing (people vary ~13%). */
    float GetGaitSpeed() const { return GaitSpeed; }
    float GetGaitAlpha() const { return GaitAlpha; }
    float GetArmSwingScale() const { return ArmSwingScale; }
    /** How the view itself is being turned by the stride right now (yaw, pitch, roll in degrees): the shoulders are posed against it. */
    FVector GetGaitViewTurn() const { return GaitView; }
    bool IsSprinting() const { return bIsRunning && bIsOnGround && PlanarVelocity.SizeSquared() > 160000.f; }
    bool IsOnGround() const { return bIsOnGround; }
    bool IsCrouched() const { return bIsCrouching; }
    FVector GetPlanarVelocity() const { return PlanarVelocity; }

    // ---- Settings (AAHPlayerController applies the saved ones)
    void SetLookSensitivity(float Scale) { LookSensitivity = FMath::Clamp(Scale, 0.05f, 5.f); }
    void SetInvertY(bool bInvert) { bInvertLookY = bInvert; }
    /** All the head movement (steps, leaning, rolling, idling) x this. 1 = as tuned, 0 = a steadicam. */
    void SetHeadMotion(float Scale) { HeadMotion = FMath::Clamp(Scale, 0.f, 2.f); }
    void SetBaseFOV(float FOV);
    float GetWalkSpeed() const { return WalkSpeed; }
    /** True while a bandage is still working. */
    bool IsHealing() const { return PendingHeal > 0.f; }

    bool CanTakeMagazine() const;
    bool TakeMagazine(int32 Rounds);
    /** For the lift (AHLift.h). */
    UFUNCTION(BlueprintPure, Category = "Pickup")
    int32 GetFuses() const { return Fuses; }
    UFUNCTION(BlueprintCallable, Category = "Pickup")
    void TakeFuse() { ++Fuses; }
    bool UseFuse() { return Fuses > 0 && Fuses-- > 0; }
    bool CanUseBandage() const;
    bool UseBandage(float Amount);
    bool CanTakeBattery() const;
    bool TakeBattery(float Amount);

    /** The eyes are the camera (so leaning and crouching move where enemies can see you). */
    virtual FVector GetPawnViewLocation() const override;
    /** Where the camera really points, sway and all. */
    FRotator GetEyeRotation() const;

    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent,
        class AController* EventInstigator, AActor* DamageCauser) override;

protected:
    virtual void BeginPlay() override;

public:
    virtual void Tick(float DeltaTime) override;
    virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

private:
    // Health / death
    void OnDeath();
    void Respawn();
    /** You've seen enough of that. True if there was anything to get on with. */
    bool SkipDying();
    void EaseHandsDepth(float DeltaTime);

    UPROPERTY(EditAnywhere, Category = "Health")
    float MaxHealth = 100.f;

    UPROPERTY(VisibleInstanceOnly, Category = "Health")
    float CurrentHealth = 100.f;

    UPROPERTY(EditAnywhere, Category = "Health")
    float RespawnDelay = 4.f;

    /** Landing faster than this hurts (~4 m drop)... */
    UPROPERTY(EditAnywhere, Category = "Health|Falling")
    float SafeFallSpeed = 900.f;

    /** ...and this kills (~15 m drop). */
    UPROPERTY(EditAnywhere, Category = "Health|Falling")
    float LethalFallSpeed = 1750.f;

    bool  bIsDead = false;
    float DeathTime = -1.f;
    float WokeAt = -100.f;
    bool bRespawning = false;
    TWeakObjectPtr<AActor> KilledBy;
    UPROPERTY(VisibleAnywhere, Category = "Health")
    class UAHDyingComponent* Dying;
    FTimerHandle TimerHandle_Respawn;

    // First-person arms.
    // Preferred: OperatorArms (IK onto the gun / melee grip). Fallback if that mesh isn't
    // imported: the old Mixamo ArmsMesh glued to the gun mesh.
    void SetupArms();
    void UpdateArmsAnimation();

    UPROPERTY(VisibleAnywhere, Category = "Arms")
    UOperatorArmsComponent* OperatorArms;

    bool bUsingOperatorArms = false;

    UPROPERTY(VisibleAnywhere, Category = "Arms")
    USkeletalMeshComponent* ArmsMesh;

    UPROPERTY(EditAnywhere, Category = "Arms")
    TSoftObjectPtr<USkeletalMesh> ArmsMeshAsset;

    UPROPERTY(EditAnywhere, Category = "Arms")
    TSoftObjectPtr<UAnimationAsset> ArmsIdleAnim;

    UPROPERTY(EditAnywhere, Category = "Arms")
    TSoftObjectPtr<UAnimationAsset> ArmsWalkAnim;

    /** Tweak in the editor until the hands sit on the grip. */
    UPROPERTY(EditAnywhere, Category = "Arms")
    FVector ArmsOffset = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, Category = "Arms")
    FRotator ArmsRotation = FRotator::ZeroRotator;

    UPROPERTY(EditAnywhere, Category = "Arms")
    float ArmsScale = 1.f;

    int32 ArmsAnimState = -1; // 0 idle, 1 walk

    /** UE 5.9 first-person rendering for the arms + weapons: they're drawn scaled towards the eye
     *  by FirstPersonScale, so they never poke through walls. Only the scale is used (not a separate
     *  first-person FOV), so the projection - and where the sights point - is unchanged. */
    UPROPERTY(EditAnywhere, Category = "Arms|First Person")
    bool bFirstPersonRendering = true;

    /** 0.5 = arms/weapon drawn at half their distance from the eye (the ~65 cm reach becomes ~32 cm,
     *  inside the 44 cm capsule, so they can't reach a wall). Lower clips less but lights near the
     *  camera (torch) light them as if that close; too small and they cross the 1 cm near clip plane. */
    UPROPERTY(EditAnywhere, Category = "Arms|First Person", meta = (ClampMin = 0.1, ClampMax = 1.0))
    float FirstPersonScale = 0.5f;

    void SetupFirstPersonRendering();
    bool bHandsReal = false;         // holding somebody: hands drawn at their real distance...
    float HandsReal = 0.f;           // ...eased, so the light on them doesn't pop (0..1)

    // Melee (key 2) / gun (key 1)
    UFUNCTION(BlueprintCallable, Category = "Weapon", meta = (AllowPrivateAccess = "true"))
    void EquipGun();

    /** Press again to cycle pipe / crowbar / machete / axe. */
    UFUNCTION(BlueprintCallable, Category = "Weapon", meta = (AllowPrivateAccess = "true"))
    void EquipMelee();

    UPROPERTY(VisibleAnywhere, Category = "Melee")
    UMeleeCombatComponent* Melee;

    /** The free hand: grabbing, holding and throwing enemies (GrappleComponent.h). */
    UPROPERTY(VisibleAnywhere, Category = "Melee")
    UGrappleComponent* Grapple;

    /** Your heel (AHStampComponent.h). */
    UPROPERTY(VisibleAnywhere, Category = "Melee")
    class UAHStampComponent* Stamp;
    float HobbleLeft = 1.f;

    UPROPERTY(VisibleAnywhere, Category = "Limbs")
    class UAHArmFormComponent* ArmForm;
    float NextBite = 0.f;
    int32 Fuses = 0;
    void SnapBone();

    // Bodycam look: lens post-process on the camera + chest torch (T)
    UPROPERTY(VisibleAnywhere, Category = "Bodycam")
    UBodycamLensComponent* BodycamLens;

    /** The building's sounds reacting to your fear (AHAmbienceComponent.h). */
    UPROPERTY(VisibleAnywhere, Category = "Audio")
    UAHAmbienceComponent* Ambience;

    /** Measures the room you're in and sets its echo (AHAcousticsComponent.h). */
    UPROPERTY(VisibleAnywhere, Category = "Components")
    UAHAcousticsComponent* Acoustics;

    /** What the camera's microphone makes of it all (AHMicComponent.h). */
    UPROPERTY(VisibleAnywhere)
    UAHMicComponent* Mic;

    UPROPERTY(VisibleAnywhere, Category = "Bodycam")
    UBodycamTorchComponent* Torch;

    void ToggleTorch();

    // ---- Interaction
    void UpdateFocus();
    UFUNCTION(BlueprintCallable, Category = "Body")
    void Interact();

    /** What the camera is pointed at, if it's usable and close enough. */
    TWeakObjectPtr<AAHInteractable> Focused;

    /** You close up by yourself, a while after the last time you were hurt: health per second... */
    UPROPERTY(EditAnywhere, Category = "Health|Body", meta = (ClampMin = 0))
    float SelfHealRate = 1.4f;
    UPROPERTY(EditAnywhere, Category = "Health|Body", meta = (ClampMin = 0))
    float SelfHealDelay = 7.f;
    /** ...and what it takes out of you: food per point of health, for a whole forearm, and just for being alive (per minute). */
    UPROPERTY(EditAnywhere, Category = "Health|Body", meta = (ClampMin = 0))
    float FoodPerHealth = 0.35f;
    UPROPERTY(EditAnywhere, Category = "Health|Body", meta = (ClampMin = 0))
    float FoodPerArm = 24.f;
    UPROPERTY(EditAnywhere, Category = "Health|Body", meta = (ClampMin = 0))
    float FoodPerMinute = 2.2f;
    /** Below this much of your health, a hard enough blow can take your arm with it (this often). */
    UPROPERTY(EditAnywhere, Category = "Health|Body", meta = (ClampMin = 0, ClampMax = 1))
    float ArmLossHealth = 0.45f;
    UPROPERTY(EditAnywhere, Category = "Health|Body", meta = (ClampMin = 0, ClampMax = 1))
    float ArmLossChance = 0.3f;

    UPROPERTY(VisibleAnywhere, Category = "Health|Body")
    UAHLimbsComponent* Limbs;
    /** What they do to your arms (AHWounds.h). */
    UPROPERTY(VisibleAnywhere, Category = "Health|Body")
    UAHWoundsComponent* Wounds;

    float Food = 80.f;
    float LastHurt = -100.f;
    float OwnTear = 0.f;
    int32 OwnTearStage = 0;
    bool bTearingOwn = false;
    void UpdateMouth(float DeltaTime);
    bool TryChoir();
    void UpdateChoir(float DeltaTime);
    void DropFromChoir();
    void UpdateLure();
    bool bHeldALure = false;
    TWeakObjectPtr<class AAHLure> Lure;
    TWeakObjectPtr<class AAHChoir> Choir;
    TWeakObjectPtr<class AAHChoirSkin> ChoirSheet;
    TWeakObjectPtr<class AAHChoirHead> ChoirHead;
    bool bOnChoir = false, bMouseL = false, bMouseR = false, bCouldChoir = false;
    float NextLookForChoir = 0.f;
    FVector2D ChoirMouse = FVector2D::ZeroVector;
    void UpdateHead(float DeltaTime);
    TWeakObjectPtr<AActor> MouthFor;
    float MouthOffered = -10.f, MouthTear = 0.f, MouthOpen = 0.f, NextRip = 0.f, MouthDrip = 0.f;
    bool bTearingMouth = false;
    struct FHeadTurn { double Edge = 0.0; int32 Way = 0, Turns = 0; float Last = -10.f; };
    FHeadTurn Nodding, Shaking;
    bool bListening = false;
    int32 HeadAnswer = 0;
    FString Heard, Suggestion;
    float HeardAt = -100.f, HeardFor = 0.f, SuggestedAt = -100.f, SuggestedFor = 0.f;
    void OwnArmPressed();
    void OwnArmReleased();
    void UpdateFlesh(float DeltaTime);

    /** Health per second while a bandage works. */
    UPROPERTY(EditAnywhere, Category = "Health", meta = (ClampMin = 1))
    float BandageHealRate = 6.f;

    float PendingHeal = 0.f;

    uint64 LastFireFrame = 0;

    // ---- Visibility (what enemies' eyes use) ----
    void UpdateVisibility(float DeltaTime);

    /** How visible you are with no light on you (moonlight, glow from screens...). */
    UPROPERTY(EditAnywhere, Category = "Stealth", meta = (ClampMin = 0, ClampMax = 1))
    float AmbientVisibility = 0.12f;

    /** Added while your torch is on (the glow around you; the beam itself is IsTorchShiningAt). */
    UPROPERTY(EditAnywhere, Category = "Stealth", meta = (ClampMin = 0, ClampMax = 1))
    float TorchVisibility = 0.3f;

    /** How much standing right under a lamp counts. */
    UPROPERTY(EditAnywhere, Category = "Stealth", meta = (ClampMin = 0, ClampMax = 2))
    float LampVisibility = 0.9f;

    float Visibility = 1.f;
    float VisibilityTimer = 0.f;

    // ---- Noise you make (cm enemies hear it from; see AEnemy::ReportNoise) ----
    UPROPERTY(EditAnywhere, Category = "Stealth|Noise")
    float WalkNoiseRange = 450.f;

    UPROPERTY(EditAnywhere, Category = "Stealth|Noise")
    float SprintNoiseRange = 1100.f;

    /** 0 = sneaking is silent. */
    UPROPERTY(EditAnywhere, Category = "Stealth|Noise")
    float CrouchNoiseRange = 0.f;

    UPROPERTY(EditAnywhere, Category = "Stealth|Noise")
    float LandNoiseRange = 900.f;

    /** Panting when out of breath carries this far at its worst. */
    UPROPERTY(EditAnywhere, Category = "Stealth|Noise")
    float BreathNoiseRange = 350.f;

    // ---- Fear: being hunted, the Gaunt close, darkness, being badly hurt.
    //      Heart pounds, hands shake (aim wobble + spread), breathing quickens, the picture narrows.
    void UpdateFear(float DeltaTime);

    /** A hunting enemy closer than this starts to scare you (cm). */
    UPROPERTY(EditAnywhere, Category = "Fear")
    float FearEnemyRange = 2500.f;

    /** How fast fear builds / fades (per second). */
    UPROPERTY(EditAnywhere, Category = "Fear")
    float FearRiseRate = 1.2f;

    UPROPERTY(EditAnywhere, Category = "Fear")
    float FearFallRate = 0.12f;

    /** Shaking hands at full fear (degrees of extra aim wobble). */
    UPROPERTY(EditAnywhere, Category = "Fear")
    float FearAimWobbleDeg = 1.1f;

    UPROPERTY(EditAnywhere, Category = "Fear")
    TSoftObjectPtr<USoundBase> HeartbeatSound;

    UPROPERTY(EditAnywhere, Category = "Fear")
    float HeartbeatVolume = 0.32f;

    UPROPERTY(Transient)
    UAudioComponent* HeartbeatComponent = nullptr;

    float Fear = 0.f;           // 0..1, smoothed
    float FearTarget = 0.f;
    float FearScanTimer = 0.f;
    float FearWobbleTime = 0.f;

public:
    float GetFear01() const { return Fear; }
    /** His chest: -1 empty, 1 full. */
    float GetBreath() const { return BreathNow; }
    /** How hard he's breathing: 0 at rest, 1 blown. */
    float GetBreathLevel() const { return BreathLevel; }
    /** For AAHGunTest: moves the mouse this many degrees, and holds or lets go of the aim. */
    void TestHands(const FVector2D& Degrees, bool bAim, bool bFire, bool bReload, bool bCheck);
    void TestHold(bool bDown);
    FVector2D GetGunOffCentre() const { return FreeAim; }
    float GetAimAlpha() const { return AimAlpha; }
    void TestKnock(float Degrees) { KnockCamera(Degrees); CrookedTo = FVector(0.6f, -0.2f, 0.15f) * Degrees; }

private:
    // Audio (generated by Tools/generate_assets.py; silently skipped if not imported)
    void UpdateFootsteps();
    void PlayFootstep(float Volume, bool bLanding = false);
    void UpdateBreathing(float DeltaTime);

    /** Fallback footsteps if the per-surface ones aren't imported. */
    UPROPERTY(EditAnywhere, Category = "Audio")
    TArray<TSoftObjectPtr<USoundBase>> FootstepSounds;

    UPROPERTY(EditAnywhere, Category = "Audio")
    TSoftObjectPtr<USoundBase> HurtSound;

    UPROPERTY(EditAnywhere, Category = "Audio")
    TSoftObjectPtr<USoundBase> AmbienceSound;

    /** Looping heavy breathing, faded in as you tire or get hurt. */
    UPROPERTY(EditAnywhere, Category = "Audio")
    TSoftObjectPtr<USoundBase> BreathSound;

    UPROPERTY(EditAnywhere, Category = "Audio")
    float AmbienceVolume = 0.35f;

    UPROPERTY(EditAnywhere, Category = "Audio")
    float FootstepVolume = 0.6f;

    UPROPERTY(EditAnywhere, Category = "Audio")
    float BreathVolume = 0.75f;

    UPROPERTY(Transient)
    UAudioComponent* AmbienceComponent = nullptr;

    UPROPERTY(Transient)
    UAudioComponent* BreathComponent = nullptr;

    /** The bodycam mic's auto-gain: a gunshot ducks the background hiss, which then creeps back. */
    float AmbienceDuck = 1.f;
    float BreathLevel = 0.f;

    // One chest. The head, the gun, the shoulders, what you hear and what you can see in the cold all go by this.
    /** How many breaths a second there are in the recording: when it can be heard, he breathes with it. */
    UPROPERTY(EditAnywhere, Category = "Audio", meta = (ClampMin = 0.1))
    float HeardBreathsPerSecond = 1.f;
    float BreathPhase = 0.f, HeardPhase = 0.f, BreathRate = 0.24f, BreathNow = -1.f, BreathOut = 0.f, NextMist = 0.f, ColdNow = 0.f, ColdCheck = 0.f;
    float BreathNoiseTimer = 0.f;

    /** How thick your breath is at its thickest, in a freezer. */
    UPROPERTY(EditAnywhere, Category = "Audio", meta = (ClampMin = 0, ClampMax = 1))
    float MistOpacity = 0.95f;
    UPROPERTY(EditAnywhere, Category = "Audio", meta = (ClampMin = 0, ClampMax = 1))
    float MistInTorch = 0.35f;
    UPROPERTY(Transient)
    TObjectPtr<class UAHFxComponent> BreathFx;

    int32 LastStepIndex = 0;
    void MoveForward(float Value);
    void MoveRight(float Value);
    void Turn(float Value);
    void LookUp(float Value);

    void StartJump();
    void StopJump();
    void StartRun();
    void StopRun();
    void ToggleCrouch();
    void StartSlide();
    void StopSlide();

    void LeanLeftPressed();
    void LeanLeftReleased();
    void LeanRightPressed();
    void LeanRightReleased();

    void GrabPressed();
    void GrabReleased();
    void TiltLeftPressed();
    void TiltLeftReleased();
    void TiltRightPressed();
    void TiltRightReleased();

    void OnFirePressed();
    void OnFireReleased();
    /** R: let go of it quickly and he reloads; hold it and he turns the gun over to feel what's left. */
    void OnReloadPressed();
    void OnReloadReleased();
    void Reload();
    bool bReloadHeld = false;
    float ReloadHeldFor = 0.f;
    void OnAimPressed();
    void OnAimReleased();

    bool CanStandUp() const;
    void UpdateGunSway(float DeltaTime);
    /** How far the camera can lean (cm, signed) before the head would go into a wall. */
    float LeanClearance(float WantedOffset) const;

    // Components
    UPROPERTY(VisibleAnywhere)
    UCapsuleComponent* CapsuleComponent;

    UPROPERTY(VisibleAnywhere)
    UCameraComponent* CameraComponent;

    FVector MovementInput;

    // Movement (cm/s). People walk at 1.3 m/s and hurry at 1.7; he's in more of a hurry than that. If these change, so does AEnemy::WorldPace:
    // who can catch whom is set by the difference
    UPROPERTY(EditAnywhere, Category = "Movement")
    float WalkSpeed = 230.f;

    UPROPERTY(EditAnywhere, Category = "Movement")
    float RunSpeed = 510.f;

    UPROPERTY(EditAnywhere, Category = "Movement")
    float CrouchSpeed = 125.f;

    UPROPERTY(EditAnywhere, Category = "Movement")
    float SlideSpeedBoost = 610.f;

    /** Walking speed x this while aiming down sights. */
    UPROPERTY(EditAnywhere, Category = "Movement", meta = (ClampMin = 0.1, ClampMax = 1))
    float AimMoveScale = 0.6f;

    /** How quickly you get up to speed on the ground (higher = snappier). */
    UPROPERTY(EditAnywhere, Category = "Movement")
    float GroundAcceleration = 9.f;

    /** How quickly you stop. */
    UPROPERTY(EditAnywhere, Category = "Movement")
    float GroundBraking = 11.f;

    // ---- Real locomotion (Docs/GRAPPLE.md has the sources) ----
    /** Off = the old constant-rate easing. */
    UPROPERTY(EditAnywhere, Category = "Movement|Real")
    bool bRealLocomotion = true;

    /** People speed up exponentially: a(v) = (V0 - v) / tau. Measured sprints: tau ~1.2 s, V0 ~8 m/s. A bit
     *  quicker than that here (he isn't quite human, and nobody likes waiting). */
    UPROPERTY(EditAnywhere, Category = "Movement|Real", meta = (ClampMin = 0.2, ClampMax = 2))
    float SprintTau = 0.95f;

    UPROPERTY(EditAnywhere, Category = "Movement|Real")
    float TopSpeedV0 = 600.f;

    /** Stopping and cutting are limited by shoes on floor: about 0.9 g and 0.8 g. */
    UPROPERTY(EditAnywhere, Category = "Movement|Real")
    float BrakeAccel = 760.f;

    UPROPERTY(EditAnywhere, Category = "Movement|Real")
    float TurnAccel = 640.f;

    /** Backwards ~70% of forwards, sideways in between; and you can only sprint forwards. */
    UPROPERTY(EditAnywhere, Category = "Movement|Real", meta = (ClampMin = 0.3, ClampMax = 1))
    float BackwardSpeedScale = 0.7f;

    UPROPERTY(EditAnywhere, Category = "Movement|Real", meta = (ClampMin = 0.3, ClampMax = 1))
    float StrafeSpeedScale = 0.82f;

    /** The body surges forward off each push and slows as each heel lands (fraction of speed). */
    UPROPERTY(EditAnywhere, Category = "Movement|Real", meta = (ClampMin = 0, ClampMax = 0.3))
    float StepSurge = 0.05f;

    /** Below this health you limp: slower, and every other step is short. */
    UPROPERTY(EditAnywhere, Category = "Movement|Real", meta = (ClampMin = 0, ClampMax = 1))
    float LimpHealth = 0.35f;

    /** The body leans into speeding up, stopping and cutting (degrees per 10 m/s^2), eyes mostly level. */
    UPROPERTY(EditAnywhere, Category = "Movement|Real")
    float AccelLeanDeg = 3.2f;

    float LastWallHitTime = -10.f;
    FVector LeanAccel = FVector::ZeroVector;
    void StepVelocity(const FVector& WishVel, float DeltaTime);

    /** Steering in the air (you mostly keep the momentum you jumped with). */
    UPROPERTY(EditAnywhere, Category = "Movement")
    float AirControl = 0.6f;

    /** Tallest ledge you walk straight up without jumping: stair risers, kerbs, door sills (cm). */
    UPROPERTY(EditAnywhere, Category = "Movement", meta = (ClampMin = 0, ClampMax = 80))
    float MaxStepHeight = 55.f;

    /** Walk into something up to this tall (a crate) and you get up on it by yourself (cm). */
    UPROPERTY(EditAnywhere, Category = "Movement", meta = (ClampMin = 0, ClampMax = 140))
    float AutoClimbHeight = 72.f;

    /** ...and with Space, up to this: tables, fences, two crates (cm). */
    UPROPERTY(EditAnywhere, Category = "Movement", meta = (ClampMin = 0, ClampMax = 160))
    float ClimbHeight = 136.f;

    /** Steepest ground you can walk on, as the floor normal's Z (0.71 = 45 degrees). Ramps up to
     *  this are walked up; steeper is a wall. Walking down slopes/stairs keeps you on them
     *  (no little falls every step). */
    UPROPERTY(EditAnywhere, Category = "Movement", meta = (ClampMin = 0.1, ClampMax = 1))
    float WalkableFloorZ = 0.71f;

    /** Step up onto a ledge up to MaxStepHeight while moving by Remaining. False (and nothing moved) if it can't. */
    bool TryStepUp(const FVector& Remaining);
    /** The top of whatever is Ahead cm in front, if it's no more than High above your feet. */
    bool ProbeTop(const FVector& Dir, float Ahead, float High, FHitResult& Out) const;
    /** Something light (tagged Loose) you've walked into: push it along. */
    void ShoveLoose(class UPrimitiveComponent* Thing, const FHitResult& Hit);
    void MoveBody(float DeltaTime);
    /** Up onto, or over, what's in front of you. False if there's nothing, or no room. */
    bool TryClamber(const FVector& Way, float MaxHigh);
    bool TickClamber(float DeltaTime);
    bool bClambering = false, bClamberOnTop = true;
    FVector ClamberFrom = FVector::ZeroVector, ClamberTo = FVector::ZeroVector;
    float ClamberAge = 0.f, ClamberTime = 0.5f, ClamberSide = 1.f, ClamberPush = 0.f, LastShoveTime = -10.f;
    float StepEase = 0.f;       // how far the eyes are behind the feet, up a step (cm)

    /** How hard a hit from an enemy shoves you (cm/s at full damage). */
    UPROPERTY(EditAnywhere, Category = "Health", meta = (ClampMin = 0))
    float HitKnockback = 420.f;

    bool bGrabbed = false;
    TWeakObjectPtr<AActor> GrabbedBy;
    float GrabEndTime = 0.f;
    float LookSensitivity = 1.f;
    bool bInvertLookY = false;
    void UpdateGrab(float DeltaTime);

    float CurrentSpeed = 230.f;
    float DesiredSpeed = 230.f;
    FVector PlanarVelocity = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, Category = "Movement")
    float SpeedInterp = 8.f;

    // Gravity & Jump
    FVector Velocity;

    UPROPERTY(EditAnywhere, Category = "Jump")
    float Gravity = -980.f;

    UPROPERTY(EditAnywhere, Category = "Jump")
    float TerminalVelocity = -4000.f;

    UPROPERTY(EditAnywhere, Category = "Jump")
    float JumpVelocity = 350.f;

    bool bIsOnGround  = true;
    bool bWasOnGround = true;
    bool bIsJumping   = false;

    // Crouch
    bool bIsCrouching = false;

    UPROPERTY(EditAnywhere, Category = "Crouch")
    float StandingHalfHeight = 88.f;

    UPROPERTY(EditAnywhere, Category = "Crouch")
    float CrouchingHalfHeight = 44.f;

    UPROPERTY(EditAnywhere, Category = "Crouch")
    float CrouchInterpSpeed = 10.f;

    UPROPERTY(EditAnywhere, Category = "Crouch")
    float CameraLerpSpeed = 10.f;

    float TargetCapsuleHalfHeight = 88.f;
    float TargetCameraZ = 60.f;
    float CameraBaseZ = 60.f;

    // Slide
    bool bIsSliding = false;

    UPROPERTY(EditAnywhere, Category = "Slide")
    float SlideDuration = 0.7f;

    float SlideTimer = 0.f;

    // Stamina
    UPROPERTY(EditAnywhere, Category = "Stamina")
    float MaxStamina = 100.f;

    UPROPERTY(EditAnywhere, Category = "Stamina")
    float SprintDrainRate = 22.f;

    UPROPERTY(EditAnywhere, Category = "Stamina")
    float SlideDrainRate = 40.f;

    UPROPERTY(EditAnywhere, Category = "Stamina")
    float JumpCost = 15.f;

    UPROPERTY(EditAnywhere, Category = "Stamina")
    float RegenRate = 20.f;

    UPROPERTY(EditAnywhere, Category = "Stamina")
    float RegenDelay = 0.7f;

    UPROPERTY(EditAnywhere, Category = "Stamina")
    float MinSprintStamina = 10.f;

    UPROPERTY(EditAnywhere, Category = "Stamina")
    float MinSlideStamina = 20.f;

    float Stamina = 100.f;
    float TimeSinceStaminaUse = 0.f;
    bool  bOutOfStamina = false;
    bool  bIsRunning    = false;

    // Camera
    FRotator SmoothedCameraRotation;

    UPROPERTY(EditAnywhere, Category = "Camera")
    float CameraSmoothingSpeed = 8.f;

    float TargetRoll  = 0.f;
    float CurrentRoll = 0.f;

    /** Roll when turning fast (25 was a cartoon). */
    UPROPERTY(EditAnywhere, Category = "Camera|Roll")
    float TurnRollMax = 4.5f;

    UPROPERTY(EditAnywhere, Category = "Camera|Roll")
    float StrafeRollMax = 2.6f;

    UPROPERTY(EditAnywhere, Category = "Camera|Roll")
    float RollInterpSpeed = 6.f;

    float CurrentTurnInput = 0.f;
    float CurrentLookInput = 0.f;
    float PreviousControlYaw = 0.f;
    float PreviousControlPitch = 0.f;

    UPROPERTY(EditAnywhere, Category = "Camera|Roll")
    float YawSpeedForFullTilt = 200.f;

    // Headbob: one bob per footstep, footsteps paced by distance walked
    UPROPERTY(EditAnywhere, Category = "Camera|Headbob")
    bool bEnableHeadBob = true;

    /** Vertical bob walking (cm). */
    UPROPERTY(EditAnywhere, Category = "Camera|Headbob")
    float HeadBobAmplitude = 1.1f;

    /** Vertical bob sprinting (cm). */
    UPROPERTY(EditAnywhere, Category = "Camera|Headbob")
    float HeadBobRunAmplitude = 2.6f;

    /** Step length walking / sprinting / crouched (cm). Sets the cadence. */
    UPROPERTY(EditAnywhere, Category = "Camera|Headbob")
    float WalkStepLength = 110.f;

    UPROPERTY(EditAnywhere, Category = "Camera|Headbob")
    float RunStepLength = 165.f;

    UPROPERTY(EditAnywhere, Category = "Camera|Headbob")
    float CrouchStepLength = 70.f;

    float HeadBobTimer = 0.f;
    float BobAmount = 0.f;
    double FallTopZ = 0.0;           // highest point since your feet left the floor: falls hurt by the drop, not by a number that ran away
    bool bInScene = false;
    FString ScenePrompt;
    int32 Ending = 0;
    double EndingAt = 0.;
    bool bHasGun = true, bHasPistol = true, bTriggerDown = false;
    bool bHasTorch = true;
    FVector2D SceneLook = FVector2D::ZeroVector;
    int32 SceneClicks = 0;
    float StoopWanted = 0.f, StoopLeft = 0.f, StoopNow = 0.f;

    // ---- Head on a neck: the eyes sit in front of and above the neck joint, so looking up/down swings them on a
    // small arc (forward and down to look at your feet) and turning moves them round instead of spinning in place.
    UPROPERTY(EditAnywhere, Category = "Camera|Head", meta = (ClampMin = 0, ClampMax = 30))
    float NeckPivotDown = 11.f;
    UPROPERTY(EditAnywhere, Category = "Camera|Head", meta = (ClampMin = 0, ClampMax = 20))
    float EyeForward = 9.f;
    /** How much of the look pitch the neck does (1 = all of it). 0 = eyes rotate in place (old camera). */
    UPROPERTY(EditAnywhere, Category = "Camera|Head", meta = (ClampMin = 0, ClampMax = 1))
    float NeckPitchFraction = 1.f;
    /** The head stays fairly level while walking (the neck counter-rotates), but a little shoulder twist leaks through. */
    UPROPERTY(EditAnywhere, Category = "Camera|Head")
    float HeadTwistWalkDeg = 0.35f;
    UPROPERTY(EditAnywhere, Category = "Camera|Head")
    float HeadTwistRunDeg = 0.9f;

    // ---- Real people's movement (AHGaitData.h, Tools/mocap, Docs/REAL_MOTION.md) ----
    /** Head, shoulders, gun and free arm follow motion-captured walking and running instead of sine waves. */
    UPROPERTY(EditAnywhere, Category = "Camera|Real Gait")
    bool bRealGait = true;
    /** How much of the measured head path the camera gets (1 = life size: about 3 cm up/down walking, 7-9 running).
     *  A screen is a small window without the feeling in your legs, so life size looks like gliding: this is above it. */
    UPROPERTY(EditAnywhere, Category = "Camera|Real Gait", meta = (ClampMin = 0, ClampMax = 3))
    float GaitHeadPath = 1.5f;
    /** How much of the head's turning with each step (your eyes cancel most of it; a camera on your head wouldn't). */
    UPROPERTY(EditAnywhere, Category = "Camera|Real Gait", meta = (ClampMin = 0, ClampMax = 3))
    float GaitHeadTurn = 1.3f;
    /** ...and how much of the chest's (walking, sprinting), which is what a body-worn camera shows: it turns 3-4 degrees
     *  a stride walking and 26 running, so running needs far less of it. */
    UPROPERTY(EditAnywhere, Category = "Camera|Real Gait")
    FVector2D GaitChestTurn = FVector2D(0.35f, 0.12f);
    /** Every heel that lands sends a knock up the spine: nod (deg), roll towards that foot (deg), drop (cm), walking. */
    UPROPERTY(EditAnywhere, Category = "Camera|Real Gait")
    FVector StepKnock = FVector(0.55f, 0.35f, 0.6f);
    UPROPERTY(EditAnywhere, Category = "Camera|Real Gait", meta = (ClampMin = 1, ClampMax = 5))
    float StepKnockRun = 2.4f;
    UPROPERTY(EditAnywhere, Category = "Camera|Real Gait", meta = (ClampMin = 1, ClampMax = 20))
    float StepKnockHz = 6.5f;
    UPROPERTY(EditAnywhere, Category = "Camera|Real Gait", meta = (ClampMin = 0.1, ClampMax = 1))
    float StepKnockDamping = 0.42f;
    /** Nobody stands still: the view drifts this much (deg) and the head this far (cm) when you're not moving. */
    UPROPERTY(EditAnywhere, Category = "Camera|Real Gait")
    FVector2D IdleSway = FVector2D(0.45f, 0.6f);
    /** Aiming: people bend their knees and glide. What's left of both. */
    UPROPERTY(EditAnywhere, Category = "Camera|Real Gait", meta = (ClampMin = 0, ClampMax = 1))
    float GaitAimScale = 0.45f;
    /** How much the gun is carried round by the chest twisting with each stride (arms soak up the rest). */
    UPROPERTY(EditAnywhere, Category = "Camera|Real Gait", meta = (ClampMin = 0, ClampMax = 1))
    float GunFollowsChest = 0.45f;
    /** The arms hold the gun steady in the world, so as the head bobs up the gun drops in view (0..1). */
    UPROPERTY(EditAnywhere, Category = "Camera|Real Gait", meta = (ClampMin = 0, ClampMax = 1))
    float GunSteadiness = 0.5f;
    /** No two steps alike: spread of step length and arm swing (measured: 3.2% and 13%). */
    UPROPERTY(EditAnywhere, Category = "Camera|Real Gait", meta = (ClampMin = 0, ClampMax = 0.3))
    float StepTimingSpread = 0.032f;
    UPROPERTY(EditAnywhere, Category = "Camera|Real Gait", meta = (ClampMin = 0, ClampMax = 0.5))
    float ArmSwingSpread = 0.13f;

    float GaitSpeed = 0.f, GaitAlpha = 0.f;
    float StepTiming = 1.f, ArmSwingScale = 1.f, ArmSwingWanted = 1.f;
    FVector GaitHead = FVector::ZeroVector;        // this frame's head offset, view-yaw frame (cm)
    FVector GaitView = FVector::ZeroVector;        // this frame's turn of the view by the stride (yaw, pitch, roll)
    FVector GunHead = FVector::ZeroVector;         // the head movement the gun is steadied against (life size, not the camera's)
    FVector GunView = FVector::ZeroVector;
    FVector Knock = FVector::ZeroVector, KnockVel = FVector::ZeroVector;   // heel strikes: nod, roll, drop
    /** Where a blow's sent your head: yaw, pitch, roll (degrees), and forward, right, up (cm). */
    FVector HurtRot = FVector::ZeroVector, HurtRotVel = FVector::ZeroVector, HurtLoc = FVector::ZeroVector, HurtLocVel = FVector::ZeroVector;
    float TripUntil = -1.f, WindUntil = -1.f, WriggleWas = 0.f;
    bool bWrestling = false, bToldGuard = false, bToldWriggle = false, bToldDead[2] = {};
    /** It doesn't all get there at once: your head first, your shoulders 45 ms later, then your arms, and your legs last. */
    struct FHurtStep { float At = 0.f; int32 What = 0; FVector Way = FVector::ZeroVector; float Strength = 0.f; };
    TArray<FHurtStep, TInlineAllocator<8>> HurtSteps;
    FVector ShoulderShove = FVector::ZeroVector;
    float ShieldFrom = -1.f, ShieldUntil = -1.f, ShieldSide = 0.f, ArmHurt[2] = {}, ArmDeadUntil[2] = { -1.f, -1.f }, ArmLimp[2] = {};       // arms: right, left
    void Wriggle(float Way);
    void TickHurt(float DeltaTime);
    float HeadMotion = 1.f;                        // the player's own setting
    void KnockHead(bool bRightFoot);
    FVector MeleeLeanWanted = FVector::ZeroVector, MeleeLean = FVector::ZeroVector;
    void UpdateGait(float PlanarSpeed, bool bStepping, float DeltaTime);
    FVector HeadClearance(const FVector& WantedRel) const;

    // ---- Body physics on the camera ----
    /** The legs soak up landings: the head drops and springs back (cm/s of dip per unit of landing hardness). */
    UPROPERTY(EditAnywhere, Category = "Camera|Body")
    float LandDipCmPerSec = 70.f;
    UPROPERTY(EditAnywhere, Category = "Camera|Body")
    float LandDipSpringHz = 3.2f;
    UPROPERTY(EditAnywhere, Category = "Camera|Body")
    float LandDipDamping = 0.55f;
    /** Pushing off for a jump: the head dips a touch as the legs extend under you, the gun lags downwards. */
    UPROPERTY(EditAnywhere, Category = "Camera|Body")
    float JumpPushCmPerSec = 25.f;
    UPROPERTY(EditAnywhere, Category = "Camera|Body")
    float JumpGunLagCmPerSec = 30.f;
    /** Out of breath: the whole head rises and falls with each breath (cm and deg at zero stamina). */
    UPROPERTY(EditAnywhere, Category = "Camera|Body")
    float BreathHeadCm = 0.7f;
    UPROPERTY(EditAnywhere, Category = "Camera|Body")
    float BreathHeadDeg = 0.35f;
    /** Crouching sinks the head past the crouch height and back (cm/s into the leg spring); standing overshoots by half. */
    UPROPERTY(EditAnywhere, Category = "Camera|Body")
    float CrouchSettleCmPerSec = 35.f;
    /** Turning on the spot this far (deg) makes the feet shuffle round: a quiet step, a small dip. */
    UPROPERTY(EditAnywhere, Category = "Camera|Body")
    float TurnShuffleDegrees = 55.f;
    float ShuffleYawAccum = 0.f;
    float LastShuffleYaw = 0.f;
    bool bHasShuffleYaw = false;
    float BodyDipZ = 0.f;
    float BodyDipVel = 0.f;

    // FOV. A bodycam lens doesn't zoom when you sprint, so these are small.
    UPROPERTY(EditAnywhere, Category = "Camera|FOV")
    float BaseFOV = 100.f;

    UPROPERTY(EditAnywhere, Category = "Camera|FOV")
    float SprintFOVAdd = 3.f;

    UPROPERTY(EditAnywhere, Category = "Camera|FOV")
    float SlideFOVAdd = 4.f;

    UPROPERTY(EditAnywhere, Category = "Camera|FOV")
    float FOVInterpSpeed = 6.f;

    // Slide pitch tilt
    float CurrentSlidePitch = 0.f;

    UPROPERTY(EditAnywhere, Category = "Camera|Slide")
    float SlideTiltPitch = -10.f;

    UPROPERTY(EditAnywhere, Category = "Camera|Slide")
    float SlideTiltInterpSpeed = 8.f;

    // Camera shake
    UPROPERTY(EditAnywhere, Category = "Camera|Shake")
    bool bEnableCameraShake = true;

    UPROPERTY(EditAnywhere, Category = "Camera|Shake")
    float RunShakeAmplitudeDeg = 0.6f;

    UPROPERTY(EditAnywhere, Category = "Camera|Shake")
    float RunShakeFrequency = 12.f;

    UPROPERTY(EditAnywhere, Category = "Camera|Shake")
    float LandingShakeAmountDeg = 6.f;

    UPROPERTY(EditAnywhere, Category = "Camera|Shake")
    float ShakeDecaySpeed = 10.f;

    UPROPERTY(EditAnywhere, Category = "Camera|Shake")
    float PosJitterAmplitude = 0.6f;

    float ShakeNoiseTime      = 0.f;
    float LandingShakeImpulse = 0.f;

    // Lean
    bool  bLeanLeftHeld  = false;
    bool  bLeanRightHeld = false;
    float LeanTarget = 0.f;
    float LeanAmount = 0.f;

    UPROPERTY(EditAnywhere, Category = "Camera|Lean")
    float LeanOffset = 22.f;

    UPROPERTY(EditAnywhere, Category = "Camera|Lean")
    float LeanRoll = 8.f;

    UPROPERTY(EditAnywhere, Category = "Camera|Lean")
    float LeanYaw = 2.5f;

    UPROPERTY(EditAnywhere, Category = "Camera|Lean")
    float LeanInterpSpeed = 10.f;

    /** Head radius for the lean collision check. */
    UPROPERTY(EditAnywhere, Category = "Camera|Lean")
    float LeanProbeRadius = 12.f;

    // Head tilt (Q/E)
    bool  bTiltLeftHeld  = false;
    bool  bTiltRightHeld = false;
    float TiltTarget  = 0.f;
    float TiltCurrent = 0.f;

    UPROPERTY(EditAnywhere, Category = "Camera|Tilt")
    float TiltMaxAngle = 20.f;

    UPROPERTY(EditAnywhere, Category = "Camera|Tilt")
    float TiltInterpSpeed = 6.f;

    // Weapon
    UPROPERTY(EditAnywhere, Category = "Weapon")
    TSubclassOf<AGun> GunClass;

    AGun* CurrentGun = nullptr;

    /** All of them: the pistol first, then whatever he's picked up, in the order he found it. Key 1 goes round them. */
    UPROPERTY()
    TArray<TObjectPtr<AGun>> Guns;
    AGun* MakeGun(int32 Which);
    void HoldGun(AGun* Next);
    void PullTrigger();

    UPROPERTY(EditAnywhere, Category = "Weapon|ADS")
    float AimFOVAdd = 8.f;         // eyes don't zoom

    /** Up to the eye / back down: seconds to settle, near enough. */
    UPROPERTY(EditAnywhere, Category = "Weapon|ADS")
    FVector2D AimSeconds = FVector2D(0.27f, 0.36f);
    float AimRate = 0.f;

    bool bIsAiming = false;
    float AimAlpha = 0.f;

    FRotator RecoilCurrent = FRotator::ZeroRotator;

    UPROPERTY(EditAnywhere, Category = "Weapon|Recoil")
    float RecoilRecoverSpeed = 8.f;


    /** How much of the kick gets to the head (the gun takes the rest). */
    UPROPERTY(EditAnywhere, Category = "Weapon|Recoil", meta = (ClampMin = 0, ClampMax = 1))
    float RecoilToHead = 0.6f;
    /** And it's never quite straight: the head's knocked over this much, either way (deg). */

    float FOVAdd = 0.f;

    UPROPERTY(EditAnywhere, Category = "Weapon|Recoil")
    float FOVRecoverSpeed = 6.f;

    // Bodycam sway
    UPROPERTY(EditAnywhere, Category = "Weapon|Sway")
    float SwayPosScale = 6.f;      // the gun leads the turn (free aim); this is only the drag of the arms

    UPROPERTY(EditAnywhere, Category = "Weapon|Sway")
    float SwayMaxOffset = 35.f;

    UPROPERTY(EditAnywhere, Category = "Weapon|Sway")
    float SwayRotScalePitch = 1.f;

    UPROPERTY(EditAnywhere, Category = "Weapon|Sway")
    float SwayRotScaleYaw = 0.f;

    UPROPERTY(EditAnywhere, Category = "Weapon|Sway")
    float SwayRotScaleRoll = 5.f;

    UPROPERTY(EditAnywhere, Category = "Weapon|Sway")
    float SwayFollowSpeed = 4.f;

    UPROPERTY(EditAnywhere, Category = "Weapon|Sway")
    float SwayReturnSpeed = 3.f;

    UPROPERTY(EditAnywhere, Category = "Weapon|Sway")
    float SwayVelocitySmoothing = 5.f;

    UPROPERTY(EditAnywhere, Category = "Weapon|Sway")
    float SwayStrideAmplitude = 3.5f;

    /** Sway x this when fully aimed. */
    UPROPERTY(EditAnywhere, Category = "Weapon|Sway", meta = (ClampMin = 0, ClampMax = 1))
    float AimSwayScale = 0.35f;

    // ---- Weapon inertia: the gun is a mass held by muscles (spring-damper), not a smoothed offset ----
    /** How stiffly the arms hold the gun's position (Hz) and how much it overshoots (damping ratio; 1 = none). */
    UPROPERTY(EditAnywhere, Category = "Weapon|Sway|Inertia", meta = (ClampMin = 1, ClampMax = 20))
    float SwaySpringHz = 1.7f;
    UPROPERTY(EditAnywhere, Category = "Weapon|Sway|Inertia", meta = (ClampMin = 0.2, ClampMax = 1.5))
    float SwaySpringDamping = 0.85f;
    /** Same for the gun's angle (wrists are stiffer than shoulders). */
    UPROPERTY(EditAnywhere, Category = "Weapon|Sway|Inertia", meta = (ClampMin = 1, ClampMax = 20))
    float SwayRotSpringHz = 2.1f;
    UPROPERTY(EditAnywhere, Category = "Weapon|Sway|Inertia", meta = (ClampMin = 0.2, ClampMax = 1.5))
    float SwayRotSpringDamping = 0.8f;
    /** The gun lags behind the body when you speed up / slow down / strafe: cm per (cm/s^2), clamped. */
    UPROPERTY(EditAnywhere, Category = "Weapon|Sway|Inertia")
    float AccelSwayScale = 0.0022f;
    UPROPERTY(EditAnywhere, Category = "Weapon|Sway|Inertia")
    float AccelSwayMaxCm = 4.5f;
    /** Each heel strike jolts the gun down (cm/s and deg/s into the spring); landings scale it up. */
    UPROPERTY(EditAnywhere, Category = "Weapon|Sway|Inertia")
    float StepKickCmPerSec = 6.f;
    UPROPERTY(EditAnywhere, Category = "Weapon|Sway|Inertia")
    float StepKickDegPerSec = 5.f;
    UPROPERTY(EditAnywhere, Category = "Weapon|Sway|Inertia")
    float LandKickScale = 5.f;
    /** Physiological tremor: everyone's hands shake ~8-12 Hz, a few hundredths of a degree; tired/scared more. */
    UPROPERTY(EditAnywhere, Category = "Weapon|Sway|Inertia")
    float TremorDegrees = 0.035f;
    /** The other half of a real aiming wobble: a slow 1-4 Hz wander on top of the 8-12 Hz shiver (degrees). */
    UPROPERTY(EditAnywhere, Category = "Gun|Sway")
    float WanderDegrees = 0.16f;
    /** One hand holds worse than two: both wobbles x this while the other hand is busy. */
    UPROPERTY(EditAnywhere, Category = "Gun|Sway")
    float OneHandedWobble = 1.8f;

    /** Fast turns drop the gun (cm) and tip the muzzle down (deg) per unit of smoothed turn speed - Bodycam lowers on whips. */
    UPROPERTY(EditAnywhere, Category = "Weapon|Sway|Inertia")
    float TurnLowerCm = 5.f;
    UPROPERTY(EditAnywhere, Category = "Weapon|Sway|Inertia")
    float TurnLowerDeg = 4.f;
    /** After sprinting the arms are tired: all sway is multiplied by up to 1 + this. */
    UPROPERTY(EditAnywhere, Category = "Weapon|Sway|Inertia")
    float FatigueSwayBoost = 0.9f;

    // ---- Free aim (Bodycam): the mouse moves the gun, all of it, always. Inside a zone in the middle that's all that
    // happens. Past it the head comes round after the gun: slowly at first, faster the further it's got to go, and it
    // arrives late. Only at the outer edge is the view dragged along.
    UPROPERTY(EditAnywhere, Category = "Weapon|FreeAim")
    bool bFreeAim = true;
    /** Deadzone half-size from the hip (deg): how far the gun can point off the screen centre before the view turns. */
    UPROPERTY(EditAnywhere, Category = "Weapon|FreeAim", meta = (ClampMin = 0, ClampMax = 20))
    float FreeAimYawDeg = 6.f;
    UPROPERTY(EditAnywhere, Category = "Weapon|FreeAim", meta = (ClampMin = 0, ClampMax = 15))
    float FreeAimPitchDeg = 3.8f;
    /** The furthest the gun gets from the middle of the view (yaw, pitch, deg). */
    UPROPERTY(EditAnywhere, Category = "Weapon|FreeAim")
    FVector2D FreeAimEdgeDeg = FVector2D(16.f, 9.5f);
    /** How hard the head turns after the gun once it's past the zone: deg/s for each degree. */
    UPROPERTY(EditAnywhere, Category = "Weapon|FreeAim")
    float ViewChase = 6.5f;
    /** How quickly it gets going and stops (1/s). */
    UPROPERTY(EditAnywhere, Category = "Weapon|FreeAim")
    float ViewChaseEase = 11.f;
    /** The camera's own smoothing with a gun up (1/s). */
    UPROPERTY(EditAnywhere, Category = "Weapon|FreeAim")
    float GunViewSmoothing = 12.f;
    FVector2D ViewRate = FVector2D::ZeroVector;
    /** Deadzone size when fully aimed (fraction of the hip size). */
    UPROPERTY(EditAnywhere, Category = "Weapon|FreeAim", meta = (ClampMin = 0, ClampMax = 1))
    float FreeAimAimedScale = 0.35f;
    /** Degrees of view rotation per unit of Turn/LookUp input (UE's legacy input scale). */
    UPROPERTY(EditAnywhere, Category = "Weapon|FreeAim")
    float FreeAimInputToDeg = 2.5f;
    /** While moving, the body slowly brings the view round to where the gun points (deg/s; 0 = never). */
    UPROPERTY(EditAnywhere, Category = "Weapon|FreeAim")
    float FreeAimMoveRecentre = 3.f;
    FVector2D FreeAim = FVector2D::ZeroVector;   // yaw (right +), pitch (up +), deg
    bool FreeAimActive() const;
    // ---- The camera's a thing, strapped on: running and being hit knock it crooked, and it hangs its way straight again.
    // Only with the bodycam look on.
    UPROPERTY(EditAnywhere, Category = "Camera|Strap")
    float CrookedMost = 6.f;
    /** How much of a degree each running heel, and each point of damage, moves it. */
    UPROPERTY(EditAnywhere, Category = "Camera|Strap")
    float CrookedPerStep = 0.16f;
    UPROPERTY(EditAnywhere, Category = "Camera|Strap")
    float CrookedPerHurt = 0.13f;
    FVector Crooked = FVector::ZeroVector, CrookedTo = FVector::ZeroVector;       // roll, pitch, yaw (deg)
    FVector StrapVel = FVector::ZeroVector, Strap = FVector::ZeroVector;            // and what it's shaking by
    void KnockCamera(float Degrees);
    void TickStrap(float DeltaTime);
    /** Feet skidding: he's changed his mind about where he's going. */
    void TickScuffs(float DeltaTime);
    FVector ScuffWay = FVector::ZeroVector;
    float ScuffWait = 0.f;
    bool bBodycamLook() const;

    // ---- Shooting walks the view up; he brings part of it back (AHGunSpec.h: Climb, Recover)
    FVector2D ClimbLeft = FVector2D::ZeroVector, ClimbOwed = FVector2D::ZeroVector;
    void TickClimb(float DeltaTime);
    /** The buzz of the metal, as felt in the skull. */
    UPROPERTY(EditAnywhere, Category = "Weapon|Recoil", meta = (ClampMin = 0, ClampMax = 2))
    float RecoilBuzzToHead = 0.35f;

    void FollowGun(float DeltaTime);
    void UpdateFreeAim();
    /** Feeds mouse into the deadzone; returns the part (in input units) that should turn the view. */
    float ConsumeFreeAim(float InputValue, bool bYaw);

    FVector SwayLocVel = FVector::ZeroVector;
    FVector SwayRotVal = FVector::ZeroVector;     // pitch, yaw, roll (deg) - spring state
    FVector SwayRotVel = FVector::ZeroVector;
    FVector PrevLocalPlanarVel = FVector::ZeroVector;
    FVector SmoothedAccel = FVector::ZeroVector;
    bool bHasPrevPlanarVel = false;
    float TremorTime = 0.f;
    int32 StepSide = 0;
    void KickGun(float Strength, bool bLanding);

    FVector  SwayVelocity   = FVector::ZeroVector;
    FVector  SwayTargetLoc  = FVector::ZeroVector;
    FVector  SwayCurrentLoc = FVector::ZeroVector;
    FRotator SwayTargetRot  = FRotator::ZeroRotator;
    FRotator SwayCurrentRot = FRotator::ZeroRotator;

    float IdleSwayTime = 0.f;

    void AddRecoil(float PitchDegrees, float YawDegrees);
    void AddFOVKick(float Amount);
};
