#include "BodycamTorchComponent.h"
#include "AEnemy.h"
#include "EngineUtils.h"
#include "CollisionQueryParams.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "RealismUtils.h"
#include "Engine/TextureLightProfile.h"
#include "HAL/IConsoleManager.h"
#include "Misc/PackageName.h"

UBodycamTorchComponent::UBodycamTorchComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    // After the pawn has placed the camera for this frame.
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;

    // It moves every frame, so it must be fully dynamic.
    Mobility = EComponentMobility::Movable;

    // Position follows the camera through the attachment; rotation is ours (lagged).
    SetUsingAbsoluteRotation(true);
    SetRelativeLocation(MountOffset);

    // A cool-white LED tactical light. Candelas = peak luminous intensity, physically based with
    // inverse-square falloff. The beam shape (hot spot + spill) comes from the IES profile; the cone only
    // cuts it off at 32 deg (which is also what the AI uses for "the torch is on me", see IsTorchShiningAt).
    IntensityUnits = ELightUnits::Candelas;
    Intensity = 0.f;
    LightColor = FColor::White;
    bUseTemperature = true;
    Temperature = BeamTemperature;
    InnerConeAngle = 26.f;
    OuterConeAngle = 32.f;
    AttenuationRadius = 4000.f;        // 12 kcd is still ~7.5 lux at 40 m
    SourceRadius = 1.2f;               // the LED die behind a 32 mm reflector: slightly soft shadow edges
    SoftSourceRadius = 0.f;
    SourceLength = 0.f;
    bUseInverseSquaredFalloff = true;
    CastShadows = true;
    bAllowMegaLights = true;           // MegaLights shadows it (ray traced) when the project uses MegaLights
    MegaLightsShadowMethod = EMegaLightsShadowMethod::Default;
    VolumetricScatteringIntensity = 1.f;   // physical: the beam shows in volumetric fog / dust
    bUseIESBrightness = false;         // the IES is the shape; OnIntensity is the brightness
    IESBrightnessScale = 1.f;

    BeamProfile = TSoftObjectPtr<UTextureLightProfile>(
        FSoftObjectPath(TEXT("/Game/Generated/Lighting/IES_AH_TacticalTorch.IES_AH_TacticalTorch")));

    ClickSound = TSoftObjectPtr<USoundBase>(
        FSoftObjectPath(TEXT("/Game/Generated/Audio/SW_Torch_Click.SW_Torch_Click")));
}

void UBodycamTorchComponent::BeginPlay()
{
    Super::BeginPlay();

    ApplyBeamProfile();
    SetRelativeLocation(MountOffset);

    // the world channel only: the first-person meshes (channel 1) get the scaled spill copy below
    SetLightingChannels(true, false, false);
    if (AActor* Owner = GetOwner())
    {
        FirstPersonSpill = NewObject<USpotLightComponent>(Owner, TEXT("TorchFirstPersonSpill"));
        FirstPersonSpill->SetupAttachment(this);
        FirstPersonSpill->SetMobility(EComponentMobility::Movable);
        FirstPersonSpill->SetIntensityUnits(ELightUnits::Candelas);
        FirstPersonSpill->SetIntensity(0.f);
        FirstPersonSpill->SetUseTemperature(true);
        FirstPersonSpill->SetTemperature(Temperature);
        FirstPersonSpill->SetInnerConeAngle(BeamHalfAngle - 6.f);
        FirstPersonSpill->SetOuterConeAngle(BeamHalfAngle);
        FirstPersonSpill->SetAttenuationRadius(400.f);
        FirstPersonSpill->SetSourceRadius(SourceRadius);
        FirstPersonSpill->SetCastShadows(false);         // his own chest would be in the way of it
        FirstPersonSpill->SetVolumetricScatteringIntensity(0.f);
        FirstPersonSpill->SetIESTexture(IESTexture);
        FirstPersonSpill->bUseIESBrightness = false;
        FirstPersonSpill->SetLightingChannels(false, true, false);
        FirstPersonSpill->RegisterComponent();

        MakeDust();

        // eyes get used to the dark: a couple of metres of it, no more, and it throws no shadows
        DarkEyes = NewObject<UPointLightComponent>(Owner, TEXT("DarkEyes"));
        DarkEyes->SetupAttachment(GetAttachParent());
        DarkEyes->SetMobility(EComponentMobility::Movable);
        DarkEyes->SetIntensityUnits(ELightUnits::Candelas);
        DarkEyes->SetIntensity(0.f);
        DarkEyes->SetLightColor(FLinearColor(0.72f, 0.86f, 1.f));
        DarkEyes->SetAttenuationRadius(620.f);
        DarkEyes->SetSourceRadius(25.f);
        DarkEyes->SetCastShadows(false);
        DarkEyes->SetSpecularScale(0.f);
        DarkEyes->SetVolumetricScatteringIntensity(0.f);
        DarkEyes->SetIndirectLightingIntensity(0.f);
        DarkEyes->SetLightingChannels(true, false, false);
        DarkEyes->RegisterComponent();

        Edge = NewObject<UPointLightComponent>(Owner, TEXT("DarkEdge"));
        Edge->SetupAttachment(GetAttachParent());
        Edge->SetUsingAbsoluteLocation(true);
        Edge->SetMobility(EComponentMobility::Movable);
        Edge->SetIntensityUnits(ELightUnits::Candelas);
        Edge->SetIntensity(0.f);
        Edge->SetLightColor(FLinearColor(0.60f, 0.80f, 1.f));
        Edge->SetAttenuationRadius(260.f);
        Edge->SetSourceRadius(14.f);
        Edge->SetCastShadows(false);
        Edge->SetVolumetricScatteringIntensity(0.f);
        Edge->SetIndirectLightingIntensity(0.f);
        Edge->SetLightingChannels(false, false, true);
        Edge->RegisterComponent();

        DarkHands = NewObject<UPointLightComponent>(Owner, TEXT("TorchFirstPersonDark"));
        DarkHands->SetupAttachment(GetAttachParent());
        DarkHands->SetRelativeLocation(DarkHandsFrom);
        DarkHands->SetMobility(EComponentMobility::Movable);
        DarkHands->SetIntensityUnits(ELightUnits::Candelas);
        DarkHands->SetIntensity(0.f);
        DarkHands->SetLightColor(FLinearColor(0.72f, 0.86f, 1.f));
        DarkHands->SetAttenuationRadius(260.f);
        DarkHands->SetSourceRadius(9.f);
        DarkHands->SetCastShadows(true);
        DarkHands->bAllowMegaLights = false;             // r.FirstPerson.SelfShadow is something MegaLights hasn't got: this one's lit the old way
        DarkHands->SetVolumetricScatteringIntensity(0.f);
        DarkHands->SetIndirectLightingIntensity(0.f);
        DarkHands->SetLightingChannels(false, true, false);
        DarkHands->RegisterComponent();

        // arms and gun throw shadows on each other. It's traced on the screen, and only where a light reaches them
        for (const TPair<const TCHAR*, int32>& Set : { TPair<const TCHAR*, int32>(TEXT("r.FirstPerson.SelfShadow"), 1), TPair<const TCHAR*, int32>(TEXT("r.FirstPerson.SelfShadow.LightTypes"), 1) })
        {
            if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Set.Key))
            {
                Var->Set(Set.Value, ECVF_SetByProjectSetting);
            }
        }
    }
    UpdateAim(0.f, /*bSnap*/ true);
    SetTorchOn(bStartOn, /*bPlayClick*/ false);
    PowerAlpha = bTorchOn ? 1.f : 0.f;
}

void UBodycamTorchComponent::ApplyBeamProfile()
{
    SetUseTemperature(true);
    SetTemperature(BeamTemperature);

    UTextureLightProfile* Profile = nullptr;
    if (!BeamProfile.IsNull())
    {
        Profile = BeamProfile.Get();
        const FString Package = BeamProfile.ToSoftObjectPath().GetLongPackageName();
        if (!Profile && !Package.IsEmpty() && FPackageName::DoesPackageExist(Package))
        {
            Profile = BeamProfile.LoadSynchronous();
        }
    }

    if (Profile)
    {
        SetIESTexture(Profile);
        IntensityScale = 1.f;
        // the profile rolls off by itself: the beam's gone by ~31 deg, and what comes straight off the LED by ~54. The cone only has to be wider
        SetInnerConeAngle(54.f);
        SetOuterConeAngle(58.f);
    }
    else
    {
        // Plain cone: a hot centre out to 10 deg fading to the 32 deg edge, at about the same lumens.
        SetIESTexture(nullptr);
        IntensityScale = NoProfileIntensityScale;
        SetInnerConeAngle(10.f);
        SetOuterConeAngle(BeamHalfAngle);
        UE_LOG(LogTemp, Log, TEXT("Torch: no beam profile at %s (run Tools/setup_realistic_lighting_ue59.py), using a plain cone"),
            *BeamProfile.ToString());
    }
}

bool UBodycamTorchComponent::AddBattery(float Amount)
{
    if (!CanAddBattery() || Amount <= 0.f)
    {
        return false;
    }
    Battery = FMath::Min(1.f, Battery + Amount);
    return true;
}

void UBodycamTorchComponent::Toggle()
{
    SetTorchOn(!bTorchOn);
}

void UBodycamTorchComponent::SetTorchOn(bool bOn, bool bPlayClick)
{
    if (bOn && bUseBattery && Battery < MinBatteryToSwitchOn)
    {
        bOn = false;   // flat: the switch clicks but nothing happens
    }

    const bool bChanged = (bOn != bTorchOn);
    bTorchOn = bOn;

    if (bTorchOn)
    {
        SetVisibility(true);
    }

    if (bPlayClick)
    {
        if (USoundBase* Snd = AHRealism::Best(ClickSound))
        {
            UGameplayStatics::PlaySound2D(this, Snd, ClickVolume, bChanged ? 1.f : 0.85f);
        }
    }
}

void UBodycamTorchComponent::UpdateAim(float DeltaTime, bool bSnap)
{
    const USceneComponent* Cam = GetAttachParent();
    if (!Cam)
    {
        return;
    }

    const FVector CamLoc = Cam->GetComponentLocation();
    const FVector CamFwd = Cam->GetForwardVector();
    const FTransform CamT = Cam->GetComponentTransform();

    // Keep the chest-mounted spotlight from poking inside a wall when standing close to it.
    FVector SafeLocal = MountOffset;
    if (const UWorld* World = GetWorld())
    {
        const FVector DesiredWorld = CamT.TransformPosition(MountOffset);
        FCollisionQueryParams Params(SCENE_QUERY_STAT(TorchClearance), false, GetOwner());
        FHitResult Hit;
        if (World->LineTraceSingleByChannel(Hit, CamLoc, DesiredWorld, ECC_Visibility, Params))
        {
            const FVector PullBack = Hit.ImpactPoint - (DesiredWorld - CamLoc).GetSafeNormal() * 4.f;
            SafeLocal = CamT.InverseTransformPosition(PullBack);
        }
    }
    SetRelativeLocation(SafeLocal);

    const FVector AimPoint = CamLoc + CamFwd * AimDistance;
    const FVector Dir = (AimPoint - GetComponentLocation()).GetSafeNormal(UE_SMALL_NUMBER, CamFwd);

    // Keep the camera's roll so the beam leans with the body when you tilt.
    const FQuat Target = FRotationMatrix::MakeFromXZ(Dir, Cam->GetUpVector()).ToQuat();

    AimRotation = bSnap ? Target : FMath::QInterpTo(AimRotation, Target, DeltaTime, FollowSpeed);
    SetWorldRotation(AimRotation);
}

float UBodycamTorchComponent::ComputeBrightness(float DeltaTime)
{
    // Battery
    if (bUseBattery)
    {
        if (bTorchOn)
        {
            Battery = FMath::Max(0.f, Battery - DeltaTime / BatteryLifeSeconds);
            if (Battery <= 0.f)
            {
                SetTorchOn(false, /*bPlayClick*/ false);   // died on its own
            }
        }
        else
        {
            Battery = FMath::Min(1.f, Battery + DeltaTime / RechargeSeconds);
        }
    }

    // Quick fade so switching on/off isn't a hard pop (about 60 ms).
    PowerAlpha = FMath::FInterpConstantTo(PowerAlpha, bTorchOn ? 1.f : 0.f, DeltaTime, 16.f);

    // Shimmer
    ShimmerTime += DeltaTime;
    float Level = 1.f + Shimmer * FMath::PerlinNoise1D(ShimmerTime * 7.f);

    // Low battery: dimmer, and random stuttering dropouts that get worse as it empties.
    if (bUseBattery && Battery < LowBatteryLevel && LowBatteryLevel > 0.f)
    {
        const float Low = 1.f - Battery / LowBatteryLevel;   // 0 at the threshold, 1 when empty
        Level *= FMath::Lerp(1.f, 0.35f, Low);

        if (StutterTimer > 0.f)
        {
            StutterTimer -= DeltaTime;
            Level *= StutterLevel;
        }
        else if (bTorchOn && FMath::FRand() < Low * 1.5f * DeltaTime)
        {
            StutterTimer = FMath::FRandRange(0.05f, 0.25f);
            StutterLevel = FMath::FRandRange(0.f, 0.4f);
        }
    }
    else
    {
        StutterTimer = 0.f;
    }

    return OnIntensity * IntensityScale * Level * PowerAlpha;
}

void UBodycamTorchComponent::MakeDust()
{
    const FString Package(TEXT("/Game/AnomalyHunter/Surfaces/Air/SM_AH_Motes"));
    if (!GetOwner() || !FPackageName::DoesPackageExist(Package))
    {
        return;
    }
    UStaticMesh* Specks = LoadObject<UStaticMesh>(nullptr, *(Package + TEXT(".SM_AH_Motes")));
    if (!Specks || !Specks->GetMaterial(0))
    {
        return;
    }
    Dust = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("TorchDust"), RF_Transient);
    Dust->SetupAttachment(this);
    Dust->SetUsingAbsoluteLocation(true);
    Dust->SetUsingAbsoluteRotation(true);
    Dust->SetUsingAbsoluteScale(true);
    Dust->SetMobility(EComponentMobility::Movable);
    Dust->SetStaticMesh(Specks);
    Dust->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Dust->SetCanEverAffectNavigation(false);
    Dust->SetCastShadow(false);
    Dust->SetReceivesDecals(false);
    Dust->SetVisibleInRayTracing(false);
    Dust->SetBoundsScale(1.5f);
    DustLook = UMaterialInstanceDynamic::Create(Specks->GetMaterial(0), Dust);
    Dust->SetMaterial(0, DustLook);
    Dust->RegisterComponent();
    Dust->SetVisibility(false);
}

float UBodycamTorchComponent::LuxAt(const FVector& Where) const
{
    if (!IsVisible() || Intensity < 1.f) return 0.f;
    const FVector D = (Where - GetComponentLocation()) * 0.01;
    const float M2 = FMath::Max(static_cast<float>(D.SizeSquared()), 0.06f);
    const float A = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(D.GetSafeNormal(), GetForwardVector())), -1.f, 1.f)));
    const float Beam = FMath::Exp(-A * A / 32.f) * 0.94f + 0.057f * (1.f - FMath::SmoothStep(12.f, 31.f, A)) + 0.0027f * (1.f - FMath::SmoothStep(38.f, 54.f, A));
    return Intensity * Beam / M2;
}

void UBodycamTorchComponent::TickEdge(float DeltaTime)
{
    if (!Edge || !GetWorld()) return;
    const USceneComponent* Head = GetAttachParent();
    const FVector Eye = Head ? Head->GetComponentLocation() : GetComponentLocation();
    AEnemy* Near = nullptr;
    double Least = FMath::Square(620.);
    for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
    {
        const double D = FVector::DistSquared(It->GetActorLocation(), Eye) * (*It == Edged.Get() ? 0.7 : 1.);
        if (It->IsDead() || D > Least) continue;
        Least = D;
        Near = *It;
    }
    if (Near != Edged.Get() && EdgeNow > 0.02f)
    {
        EdgeNow = FMath::FInterpTo(EdgeNow, 0.f, DeltaTime, 7.f);           // off the last one before it's on the next
        Edge->SetIntensity(EdgeCandelas * EdgeNow);
        return;
    }
    if (Near != Edged.Get())
    {
        Edged = Near;
        if (Near)
        {
            TInlineComponentArray<UPrimitiveComponent*> All(Near);
            for (UPrimitiveComponent* One : All) if (One && !One->LightingChannels.bChannel2) One->SetLightingChannels(One->LightingChannels.bChannel0, One->LightingChannels.bChannel1, true);
        }
    }
    const float Want = Near ? FMath::GetMappedRangeValueClamped(FVector2f(620.f, 230.f), FVector2f(0.f, 1.f), static_cast<float>(FVector::Dist(Near->GetActorLocation(), Eye))) : 0.f;
    EdgeNow = FMath::FInterpTo(EdgeNow, Want, DeltaTime, 3.5f);
    Edge->SetIntensity(EdgeCandelas * EdgeNow);
    if (!Near) return;
    const FVector Face = Near->GetFaceAt(), Out = (Face - Eye).GetSafeNormal2D(), Across = FVector::CrossProduct(FVector::UpVector, Out);
    // behind its shoulder, on whichever side of the picture's got less of the torch
    const float Side = FVector::DotProduct(Face - GetComponentLocation(), Across) > FVector::DotProduct(AimRotation.GetForwardVector(), Across) * FVector::Dist2D(Face, Eye) ? 1.f : -1.f;
    EdgeSide = FMath::FInterpTo(EdgeSide, Side, DeltaTime, 1.2f);
    Edge->SetWorldLocation(Face + Out * 62.f + Across * (EdgeSide * 48.f) + FVector(0.f, 0.f, 26.f));
}

void UBodycamTorchComponent::TickDust(float Candelas)
{
    if (!Dust || !DustLook)
    {
        return;
    }
    const bool bShow = DustBright > 0.f && Candelas > 20.f && IsVisible();
    if (Dust->IsVisible() != bShow)
    {
        Dust->SetVisibility(bShow);
    }
    if (!bShow)
    {
        return;
    }
    // the box of it goes where you go; the material keeps every speck where it is in the room
    const USceneComponent* Eye = GetAttachParent();
    const FVector At = Eye ? Eye->GetComponentLocation() : GetComponentLocation();
    Dust->SetWorldLocationAndRotation(At, FQuat::Identity);
    const FVector From = GetComponentLocation() - At, Way = GetForwardVector();
    DustLook->SetVectorParameterValue(TEXT("At"), FLinearColor(static_cast<float>(At.X), static_cast<float>(At.Y), static_cast<float>(At.Z), 0.f));
    DustLook->SetVectorParameterValue(TEXT("From"), FLinearColor(static_cast<float>(From.X), static_cast<float>(From.Y), static_cast<float>(From.Z), 0.f));
    DustLook->SetVectorParameterValue(TEXT("Way"), FLinearColor(static_cast<float>(Way.X), static_cast<float>(Way.Y), static_cast<float>(Way.Z), Candelas));
    DustLook->SetScalarParameterValue(TEXT("Bright"), DustBright);
}

void UBodycamTorchComponent::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    // Lets MountOffset be tweaked live in PIE.
    if (!GetRelativeLocation().Equals(MountOffset, 0.01))
    {
        SetRelativeLocation(MountOffset);
    }

    UpdateAim(DeltaTime, /*bSnap*/ false);

    // twelve thousand candelas two metres from somebody's face is a white hole in the picture. You'd squint; this does it for you
    if (bTorchOn && GetWorld())
    {
        FCollisionQueryParams Params(SCENE_QUERY_STAT(TorchNear), false, GetOwner());
        AEnemy::SeePastCapsules(GetWorld(), Params);
        const FVector From = GetComponentLocation();
        // the middle of the beam, and round it: somebody's face doesn't have to be dead centre to go white. The edges are dimmer to begin with
        float Far = 450.f;
        for (int32 i = 0; i < 9; ++i)
        {
            const float Off = i == 0 ? 0.f : i < 5 ? 6.f : 13.f, Round = 90.f * i + (i < 5 ? 0.f : 45.f);
            const FVector Way = AimRotation.RotateVector(FRotator(Off * FMath::Sin(FMath::DegreesToRadians(Round)), Off * FMath::Cos(FMath::DegreesToRadians(Round)), 0.f).Vector());
            FHitResult Hit;
            if (GetWorld()->LineTraceSingleByChannel(Hit, From, From + Way * 450.f, ECC_Visibility, Params))
            {
                Far = FMath::Min(Far, Hit.Distance * (i == 0 ? 1.f : i < 5 ? 1.15f : 1.7f));
            }
        }
        // and anybody's face that's in it at all, however small a part of the beam it is: that's the one thing he's looking at
        for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
        {
            if (FVector::DistSquared(It->GetActorLocation(), From) > FMath::Square(480.)) continue;
            // ...and his hands, which get here before he does
            static const FName Hands[] = { TEXT("hand_l"), TEXT("hand_r"), TEXT("spine_04"), TEXT("pelvis"), TEXT("lowerarm_l"), TEXT("lowerarm_r"), TEXT("thigh_l"), TEXT("thigh_r") };
            const USkeletalMeshComponent* Skin = It->GetMesh();
            for (int32 k = 0; k <= static_cast<int32>(UE_ARRAY_COUNT(Hands)); ++k)
            {
                if (k && (!Skin || !Skin->DoesSocketExist(Hands[k - 1]))) continue;
                const FVector To = (k ? Skin->GetSocketLocation(Hands[k - 1]) : It->GetFaceAt()) - From;
                const float Off = static_cast<float>(To.Size());
                if (Off > 420.f || Off < 5.f) continue;
                const float Mid = static_cast<float>(FVector::DotProduct(To / Off, AimRotation.GetForwardVector()));
                if (Mid > 0.82f) Far = FMath::Min(Far, Off * FMath::GetMappedRangeValueClamped(FVector2f(0.97f, 0.82f), FVector2f(k == 0 ? 0.76f : k < 3 ? 1.05f : 0.92f, 1.8f), Mid));
            }
        }
        // no more light on it close to than there'd be at three and a half metres, near enough
        NearDim = FMath::FInterpTo(NearDim, FMath::Clamp(FMath::Pow(Far / 350.f, 1.8f), 0.004f, 1.f), DeltaTime, Far < 200.f ? 12.f : 6.f);
    }
    const float Brightness = ComputeBrightness(DeltaTime) * NearDim;
    SetIntensity(Brightness);
    if (FirstPersonSpill)
    {
        FirstPersonSpill->SetIntensity(Brightness * FirstPersonSpillScale);
        FirstPersonSpill->SetVisibility(IsVisible() && Brightness > 1.f);
    }

    TickDust(Brightness);
    TickEdge(DeltaTime);

    if (DarkEyes)
    {
        // slow to come, quick to go: that's the way round it is with eyes
        const float Want = bTorchOn ? 0.35f : 1.f;
        DarkSeen = FMath::FInterpTo(DarkSeen, Want, DeltaTime, Want > DarkSeen ? 0.35f : 6.f);
        DarkEyes->SetIntensity(DarkEyesCandelas * DarkSeen);
        if (DarkHands)
        {
            // with the torch on it's what comes back off the walls, and there's more of that, and it isn't blue
            const float Back = bTorchOn ? 1.f : 0.f;
            BackLit = FMath::FInterpTo(BackLit, Back, DeltaTime, 7.f);
            DarkHands->SetIntensity(DarkHandsCandelas * FMath::Lerp(1.5f * DarkSeen, 38.f, BackLit));
            DarkHands->SetLightColor(FMath::Lerp(FLinearColor(0.72f, 0.86f, 1.f), FLinearColor(1.f, 0.93f, 0.84f), BackLit));
        }
    }

    // Fully off: hide it so it costs nothing (no shadow pass).
    if (!bTorchOn && PowerAlpha <= 0.f && IsVisible())
    {
        SetVisibility(false);
    }
}
