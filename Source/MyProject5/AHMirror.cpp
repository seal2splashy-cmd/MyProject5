// AHMirror.cpp

#include "AHMirror.h"
#include "AHFaceComponent.h"
#include "AHLimbs.h"
#include "AHMetaHumanSetup.h"
#include "GauntAnimInstance.h"
#include "MyFPSPawn.h"
#include "Animation/AnimSequence.h"
#include "OperatorArmsComponent.h"
#include "RealismUtils.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

AAHMirror::AAHMirror()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;     // after the player's camera has settled for this frame

    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

    Glass = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Glass"));
    Glass->SetupAttachment(RootComponent);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
    if (Plane.Succeeded())
    {
        Glass->SetStaticMesh(Plane.Object);
    }
    Glass->SetRelativeRotation(FRotationMatrix::MakeFromZX(FVector::ForwardVector, FVector::RightVector).Rotator());
    Glass->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
    Glass->SetCastShadow(false);
    Glass->SetHiddenInSceneCapture(true);

    Capture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("Capture"));
    Capture->SetupAttachment(RootComponent);
    Capture->bCaptureEveryFrame = false;
    Capture->bCaptureOnMovement = false;
    Capture->bAlwaysPersistRenderingState = true;       // keeps the lighting history, or it would crawl with noise
    Capture->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDR;    // unexposed light: the main view exposes it
    Capture->bUseCustomProjectionMatrix = true;

    Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
    Body->SetupAttachment(RootComponent);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetVisibility(false);
    Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

    Shown = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Shown"));
    Shown->SetupAttachment(RootComponent);
    Shown->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Shown->SetVisibleInSceneCaptureOnly(true);
    Shown->SetBoundsScale(3.f);

    Limbs = CreateDefaultSubobject<UAHLimbsComponent>(TEXT("Limbs"));

    HeadMesh = CreateDefaultSubobject<UAHFaceComponent>(TEXT("TornHead"));
    HeadMesh->SetupAttachment(Shown);
    HeadMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HeadMesh->SetVisibleInSceneCaptureOnly(true);
    HeadMesh->SetBoundsScale(3.f);
    HeadMesh->SetVisibility(false);

    GlassMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Hospital/M_AH_Mirror.M_AH_Mirror")));
    BodyOverlay = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Characters/Player/MI_AH_PlayerBlood_Body.MI_AH_PlayerBlood_Body")));
    FaceOverlay = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Characters/Player/MI_AH_PlayerBlood_Face.MI_AH_PlayerBlood_Face")));
    TornFace = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Characters/Player/SKM_AH_Player_TornFace.SKM_AH_Player_TornFace")));
}

void AAHMirror::BeginPlay()
{
    Super::BeginPlay();
    Glass->SetRelativeScale3D(FVector(GlassSize.X / 100.f, GlassSize.Y / 100.f, 1.f));

    const int32 Width = Sharpness;
    const int32 Height = FMath::RoundToInt(Sharpness * GlassSize.Y / GlassSize.X);
    InteractRange = 160.f;
    Picture = NewObject<UTextureRenderTarget2D>(this);
    Picture->RenderTargetFormat = RTF_RGBA16f;
    Picture->ClearColor = FLinearColor::Black;
    Picture->InitAutoFormat(Width, Height);
    Picture->UpdateResourceImmediate(true);
    Capture->TextureTarget = Picture;

    if (UMaterialInterface* Look = AHMetaHuman::LoadMaterial(GlassMaterial.ToSoftObjectPath()))
    {
        GlassLook = UMaterialInstanceDynamic::Create(Look, this);
        GlassLook->SetTextureParameterValue(TEXT("Reflection"), Picture);
        // the dirt stays with the glass, the picture with the part of it you can see (Draw)
        GlassLook->SetVectorParameterValue(TEXT("Centre"), FLinearColor(GetActorLocation()));
        // the eye behind the glass looks the way the glass faces, so its right is the actor's right
        GlassLook->SetVectorParameterValue(TEXT("Right"), FLinearColor(GetActorRightVector() / GlassSize.X));
        GlassLook->SetVectorParameterValue(TEXT("Up"), FLinearColor(GetActorUpVector() / GlassSize.Y));
        Glass->SetMaterial(0, GlassLook);
    }
    MakeBody();
}

void AAHMirror::MakeBody()
{
    FAHMetaHumanProfile Profile;
    if (!AHMetaHuman::FindProfile(BodyProfile, Profile))
    {
        UE_LOG(LogTemp, Warning, TEXT("[Mirror] no '%s' body: the mirror will be empty"), *BodyProfile);
        return;
    }
    USkeletalMesh* Mesh = AHMetaHuman::LoadSkeletalMesh(Profile.Body);
    if (!Mesh)
    {
        return;
    }
    UMaterialInterface* OwnSkin = Mesh->GetMaterials().Num() > 0 ? Mesh->GetMaterials()[0].MaterialInterface : nullptr;
    USkeletalMesh* Parts = AHLimbs::Parts();
    const bool bParts = Parts && AHMetaHuman::SkeletonsCompatible(Parts->GetSkeleton(), Mesh->GetSkeleton());
    if (bParts)
    {
        Mesh = Parts;           // the soldier's build, the trousers, and arms that come off
    }
    Body->SetSkeletalMeshAsset(Mesh);
    Shown->SetSkinnedAssetAndUpdate(Mesh);
    if (bParts)
    {
        Limbs->Use(Shown, OwnSkin);
    }

    // Where the eyes sit on the head bone, from the pose it was modelled in
    const FReferenceSkeleton& Bones = Mesh->GetRefSkeleton();
    FTransform Head = FTransform::Identity;
    for (int32 Bone = Bones.FindBoneIndex(TEXT("head")); Bone != INDEX_NONE; Bone = Bones.GetParentIndex(Bone))
    {
        Head = Head * Bones.GetRefBonePose()[Bone];
    }
    HeadRest = Head.GetRotation();
    EyesFromHead = Head.InverseTransformPosition(EyesInMesh);

    TArray<USceneComponent*> Made;
    AHMetaHuman::FFollowerOptions Options;
    Options.ForcedLOD = 1;
    AHMetaHuman::AddFollowers(this, Shown, Profile, Options, Made);
    UMaterialInterface* Overlay = AHMetaHuman::LoadMaterial(BodyOverlay.ToSoftObjectPath());
    USkeletalMesh* Torn = AHMetaHuman::LoadSkeletalMesh(TornFace.ToSoftObjectPath());
    Shown->SetOverlayMaterial(Overlay);
    for (USceneComponent* Part : Made)
    {
        BodyParts.Add(Part);
        if (UPrimitiveComponent* Drawn = Cast<UPrimitiveComponent>(Part))
        {
            Drawn->SetVisibleInSceneCaptureOnly(true);
        }
        USkeletalMeshComponent* Skin = Cast<USkeletalMeshComponent>(Part);
        if (Skin && Skin->GetSkeletalMeshAsset() && Skin->GetSkeletalMeshAsset()->GetName().Contains(TEXT("Face")))
        {
            if (Torn)
            {
                Skin->SetVisibility(false);
                HeadMesh->SetSkeletalMeshAsset(Torn);
                HeadMesh->SetLeaderPoseComponent(Shown, true);
                HeadMesh->SetVisibility(true);
                if (UMaterialInterface* Blood = AHMetaHuman::LoadMaterial(FaceOverlay.ToSoftObjectPath()))
                {
                    HeadBlood = UMaterialInstanceDynamic::Create(Blood, this);
                    HeadMesh->SetOverlayMaterial(HeadBlood);
                }
            }
            else
            {
                Skin->SetOverlayMaterial(Overlay);
            }
        }
    }

    auto Clip = [Mesh](const FSoftObjectPath& Own, const TCHAR* Fallback)
    {
        UAnimSequence* A = AHMetaHuman::LoadCompatibleSequence(Own, Mesh);
        return A ? A : AHMetaHuman::LoadCompatibleSequence(FSoftObjectPath(Fallback), Mesh);
    };
    Idle = Clip(Profile.IdleAnim, TEXT("/Game/AnomalyHunter/Characters/Zombie/MetaHuman/A_Husk_IdleStill.A_Husk_IdleStill"));
    Walk = Clip(Profile.WalkAnim, TEXT("/Game/AnomalyHunter/Characters/Zombie/MetaHuman/A_Husk_WalkShort.A_Husk_WalkShort"));
    // it knows how long your arms are; the clips don't
    Body->SetAnimInstanceClass(UGauntAnimInstance::StaticClass());
    if (UGauntAnimInstance* Mixer = Idle ? Cast<UGauntAnimInstance>(Body->GetAnimInstance()) : nullptr)
    {
        Mixer->RequestClip(Idle, true, 1.f, 0.05f, true);
    }
}

void AAHMirror::PoseBody(const AMyFPSPawn* Player)
{
    if (!Shown->GetSkinnedAsset())
    {
        return;
    }
    const FRotator View = Player->GetEyeRotation();
    const FQuat Facing(FRotator(0.f, View.Yaw - 90.f, 0.f));        // the mesh was modelled looking along its +Y
    Body->SetWorldLocationAndRotation(Player->GetFeetLocation(), Facing);
    Shown->SetWorldLocationAndRotation(Player->GetFeetLocation(), Facing);
    const bool bNow = Player->GetPlanarSpeed() > 25.f;
    if (bNow != bWalking && Walk && Idle)
    {
        bWalking = bNow;
        if (UGauntAnimInstance* Mixer = Cast<UGauntAnimInstance>(Body->GetAnimInstance())) Mixer->RequestClip(bNow ? Walk : Idle, true, 1.f, 0.2f, true);
    }
    Shown->CopyPoseFromSkeletalComponent(Body);

    // Your own arms, bone for bone
    const UOperatorArmsComponent* Arms = Player->GetOperatorArms();
    if (Arms && Arms->GetSkinnedAsset() && Arms->IsVisible())
    {
        const FReferenceSkeleton& Mine = Shown->GetSkinnedAsset()->GetRefSkeleton();
        const FReferenceSkeleton& Theirs = Arms->GetSkinnedAsset()->GetRefSkeleton();
        const FName Shoulders[] = { TEXT("upperarm_l"), TEXT("upperarm_r") };
        if (ArmBonesFor.Get() != Arms->GetSkinnedAsset())
        {
            ArmBonesFor = Arms->GetSkinnedAsset();
            ArmBones.Reset();
            for (int32 Bone = 0; Bone < Mine.GetNum(); ++Bone)
            {
                for (int32 Up = Mine.GetParentIndex(Bone); Up != INDEX_NONE; Up = Mine.GetParentIndex(Up))
                {
                    if (Mine.GetBoneName(Up) == Shoulders[0] || Mine.GetBoneName(Up) == Shoulders[1])
                    {
                        const int32 Other = Theirs.FindBoneIndex(Mine.GetBoneName(Bone));
                        if (Other != INDEX_NONE)
                        {
                            ArmBones.Add(FIntPoint(Bone, Other));
                        }
                        break;
                    }
                }
            }
        }
        const TArray<FTransform>& From = Arms->GetBoneSpaceTransforms();
        for (const FIntPoint& Pair : ArmBones)
        {
            if (Shown->BoneSpaceTransforms.IsValidIndex(Pair.X) && From.IsValidIndex(Pair.Y))
            {
                Shown->BoneSpaceTransforms[Pair.X] = From[Pair.Y];
            }
        }
        Shown->MarkRefreshTransformDirty();
        for (const FName& Shoulder : Shoulders)
        {
            Shown->SetBoneRotationByName(Shoulder, Arms->GetSocketRotation(Shoulder), EBoneSpaces::WorldSpace);
        }
    }

    // It looks where you look, and its eyes are where yours are
    const FName HeadBone(TEXT("head"));
    const FQuat Nod = View.Quaternion() * FQuat(FRotator(0.f, View.Yaw, 0.f)).Inverse();
    const FQuat Head = Nod * Facing * HeadRest;
    Shown->SetBoneRotationByName(HeadBone, Head.Rotator(), EBoneSpaces::WorldSpace);
    const FVector Eyes = Shown->GetBoneLocationByName(HeadBone, EBoneSpaces::WorldSpace) + Head.RotateVector(EyesFromHead);
    Shown->AddWorldOffset(Player->GetPawnViewLocation() - Eyes);
    Shown->RefreshBoneTransforms();
}

void AAHMirror::Draw(const AMyFPSPawn* Player, const FVector& Eye)
{
    // Everything in the mirror's own space: x out of the glass, y right, z up
    const FTransform Here(GetActorQuat(), GetActorLocation());
    const FVector E = Here.InverseTransformPositionNoScale(Eye);
    const float Dist = FMath::Max(static_cast<float>(E.X), 2.f);

    // The eye behind the glass, looking straight out through it
    Capture->SetWorldLocationAndRotation(Here.TransformPositionNoScale(FVector(-Dist, E.Y, E.Z)), GetActorQuat());

    // Only the part of the glass that's on screen, so that close up all the pixels go where you're looking
    FBox2D Seen(ForceInit);
    const APlayerController* PC = Cast<APlayerController>(Player->GetController());
    if (PC && PC->PlayerCameraManager)
    {
        const FQuat View = GetActorQuat().Inverse() * Player->GetEyeRotation().Quaternion();
        const float Side = FMath::Tan(FMath::DegreesToRadians(PC->PlayerCameraManager->GetFOVAngle() * 0.5f)) * 1.12f;
        const float Tall = Side * 0.66f;
        bool bAll = false;
        for (int32 k = 0; k < 4; ++k)
        {
            const FVector Ray = View.RotateVector(FVector(1.f, k & 1 ? Side : -Side, k & 2 ? Tall : -Tall));
            if (Ray.X > -0.12)
            {
                bAll = true;        // this corner of the screen looks past the glass's plane
                break;
            }
            Seen += FVector2D(E.Y - Ray.Y * E.X / Ray.X, E.Z - Ray.Z * E.X / Ray.X);
        }
        if (bAll)
        {
            Seen = FBox2D(-GlassSize * 0.5, GlassSize * 0.5);
        }
    }
    const FVector2D Low(FMath::Clamp(Seen.Min.X, -GlassSize.X * 0.5, GlassSize.X * 0.5 - 8.0), FMath::Clamp(Seen.Min.Y, -GlassSize.Y * 0.5, GlassSize.Y * 0.5 - 8.0));
    const FVector2D High(FMath::Clamp(Seen.Max.X, Low.X + 8.0, GlassSize.X * 0.5), FMath::Clamp(Seen.Max.Y, Low.Y + 8.0, GlassSize.Y * 0.5));
    const FVector2D Mid = (Low + High) * 0.5, Size = High - Low;
    GlassLook->SetVectorParameterValue(TEXT("PicCentre"), FLinearColor(Here.TransformPositionNoScale(FVector(0.0, Mid.X, Mid.Y))));
    GlassLook->SetVectorParameterValue(TEXT("PicRight"), FLinearColor(GetActorRightVector() / Size.X));
    GlassLook->SetVectorParameterValue(TEXT("PicUp"), FLinearColor(GetActorUpVector() / Size.Y));

    // As many pixels as it's given on the screen, and a few over: across the room it's a quarter of what it wants when you lean in
    if (Picture)
    {
        int32 ScreenX = 1920, ScreenY = 1080;
        float Half = 1.2f;
        if (PC)
        {
            PC->GetViewportSize(ScreenX, ScreenY);
            if (PC->PlayerCameraManager) Half = FMath::Tan(FMath::DegreesToRadians(PC->PlayerCameraManager->GetFOVAngle() * 0.5f));
        }
        const float Wants = 1.35f * ScreenX * static_cast<float>(Size.X) / (2.f * Half * Dist);
        const int32 Best = Leaning != ELean::No ? Sharpness : Wants < 900.f ? Sharpness / 2 : Wants < 1350.f ? Sharpness * 3 / 4 : Sharpness;
        // up at once, down only when it's well clear: every change starts the light in it settling again
        if (Best > Picture->SizeX || (Best < Picture->SizeX && Wants < 0.8f * Picture->SizeX && ++Smaller > 40))
        {
            Smaller = 0;
            Picture->ResizeTarget(Best, FMath::RoundToInt(Best * GlassSize.Y / GlassSize.X));
        }
        else if (Best == Picture->SizeX) Smaller = 0;
    }

    // That rectangle as the eye behind sees it. The near plane is the glass itself, so the wall it hangs on
    // and whatever is behind it are never drawn.
    const float Near = Dist;
    const float L = static_cast<float>(Low.X - E.Y), R = static_cast<float>(High.X - E.Y);
    const float B = static_cast<float>(Low.Y - E.Z), T = static_cast<float>(High.Y - E.Z);
    FMatrix P(ForceInitToZero);
    P.M[0][0] = 2.f * Near / (R - L);
    P.M[1][1] = 2.f * Near / (T - B);
    P.M[2][0] = -(R + L) / (R - L);
    P.M[2][1] = -(T + B) / (T - B);
    P.M[2][2] = 0.f;            // reversed depth, no far plane
    P.M[2][3] = 1.f;
    P.M[3][2] = Near;
    Capture->CustomProjectionMatrix = P;
    Capture->CaptureSceneDeferred();
}

void AAHMirror::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (Leaning != ELean::No)
    {
        Lean(DeltaTime);
    }
    const AMyFPSPawn* Player = Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
    if (!Player || !GlassLook)
    {
        return;
    }
    if (Player->GetLimbs() && !bFollows)
    {
        bFollows = true;
        Limbs->Follow(Player->GetLimbs());
    }
    const FVector Eye = Player->GetPawnViewLocation();
    const FVector To = Eye - GetActorLocation();
    const float Out = static_cast<float>(FVector::DotProduct(To, GetActorForwardVector()));
    const bool bSeen = Out > 3.f && To.SizeSquared() < FMath::Square(WorksWithin)
        && FVector::DotProduct(Player->GetEyeRotation().Vector(), To.GetSafeNormal()) < 0.35f;
    Body->SetComponentTickEnabled(bSeen);
    Shown->SetComponentTickEnabled(bSeen);
    if (bSeen)
    {
        PoseBody(Player);
        const float Now = Player->GetMouthTear01() > 0.f ? FMath::Max(Player->GetMouthOpen(), Player->GetMouthTear01()) : Player->GetMouthOpen();
        if (Leaning == ELean::No && !FMath::IsNearlyEqual(Now, Yours, 0.004f))
        {
            Yours = Now;
            PushFace();
        }
        Draw(Player, Eye);
    }
}

// ------------------------------------------------------------------ leaning in

FString AAHMirror::GetPrompt(const AMyFPSPawn* User) const
{
    return Leaning == ELean::No && bLookCloser ? TEXT("Look closer") : FString();
}

void AAHMirror::Interact(AMyFPSPawn* User)
{
    if (!User || !bLookCloser || Leaning != ELean::No || User->IsInScene() || User->IsDead())
    {
        return;
    }
    Leaner = User;
    FromEyes = User->GetPawnViewLocation();
    FromFeet = User->GetFeetLocation();
    FromView = User->GetViewRotation();
    FromFOV = User->GetBaseFOV();
    Gaze = FVector2D::ZeroVector;
    LeanTime = 0.f;
    Leaning = ELean::In;
    User->BeginScene();
    AHRealism::PlayOwn(this, AHRealism::RandomVariant(TEXT("SW_Cloth_Grab"), 2), FromEyes, 0.35f, 0.85f);
}

void AAHMirror::PushFace()
{
    HeadMesh->Pull(TEXT("Scream"), FMath::Max(Jaw, 0.28f * Yours));         // it doesn't quite shut any more
    HeadMesh->Pull(TEXT("Wider"), FMath::Max(Tear, Yours));
    HeadMesh->UpdateFollowerComponent();
    if (HeadBlood)
    {
        HeadBlood->SetScalarParameterValue(TEXT("Fresh"), FMath::Max(Tear, Yours));
    }
}

void AAHMirror::Lean(float DeltaTime)
{
    AMyFPSPawn* Player = Leaner.Get();
    if (!Player || Player->IsDead())
    {
        Leaning = ELean::No;
        return;
    }
    LeanTime += DeltaTime;
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    const FVector2D Turn = Player->TakeSceneLook();
    const int32 Clicks = Player->TakeSceneClicks();
    Gaze.X = FMath::Clamp(Gaze.X + Turn.X * 0.5, -34.0, 34.0);
    Gaze.Y = FMath::Clamp(Gaze.Y + Turn.Y * 0.5, -20.0, 20.0);

    // Hands on the edge of the sink, swaying a little, breathing on the glass
    const FVector Close = GetActorTransform().TransformPosition(FVector(LeanTo, 0.f, -8.f)) + FVector(0.f, 0.f, 0.35f * FMath::Sin(Now * 1.9f))
        + GetActorRightVector() * (0.5f * FMath::Sin(Now * 0.7f));
    const FRotator Facing = (-GetActorForwardVector()).Rotation();
    const FRotator CloseView(Gaze.Y + 0.4f * FMath::Sin(Now * 1.9f + 0.6f), Facing.Yaw + Gaze.X, 1.2f * FMath::Sin(Now * 0.5f));
    float In = 1.f;
    FVector Shake = FVector::ZeroVector;
    FString Prompt;
    auto Voice = [this, &Close](const TCHAR* Sound, float Volume, float Pitch)
    {
        AHRealism::PlayOwn(this, AHRealism::RandomVariant(Sound, 4), Close, Volume, Pitch);
    };
    auto Go = [this](ELean To)
    {
        Leaning = To;
        LeanTime = 0.f;
    };

    switch (Leaning)
    {
    case ELean::In:
        In = FMath::SmoothStep(0.f, 1.5f, LeanTime);
        if (LeanTime > 1.5f)
        {
            Go(ELean::Looking);
        }
        break;

    case ELean::Looking:
        if (!bHasScreamed)
        {
            // a while to take it in, and the lip starts to go
            Jaw = 0.05f * FMath::SmoothStep(2.2f, 4.2f, LeanTime) * (0.6f + 0.4f * FMath::Sin(Now * 23.f));
            if (LeanTime > 4.4f)
            {
                Voice(TEXT("SW_Player_Hurt"), 1.f, 0.82f);
                Voice(TEXT("SW_Enemy_Alert"), 0.55f, 0.72f);
                bHasScreamed = true;
                bTorn = false;
                Go(ELean::Scream);
            }
        }
        else
        {
            Prompt = TEXT("Click to step back");
            if (Clicks > 0)
            {
                Go(ELean::Out);
            }
        }
        break;

    case ELean::Scream:
    {
        const float Open = FMath::SmoothStep(0.f, 0.22f, LeanTime) * (1.f - FMath::SmoothStep(1.75f, 2.35f, LeanTime));
        Jaw = Open * (0.92f + 0.08f * FMath::PerlinNoise1D(Now * 17.f));
        Tear = FMath::Max(Tear, FMath::SmoothStep(0.12f, 0.55f, LeanTime));
        if (!bTorn && LeanTime > 0.14f)
        {
            bTorn = true;
            AHRealism::PlayFlesh(this, AHRealism::EFlesh::Tear, Close, 1.f, 1500.f);
            Voice(TEXT("SW_Flesh_Tear"), 1.f, 0.9f);
        }
        const float Rattle = Open * 0.55f;
        Shake = FVector(FMath::PerlinNoise1D(Now * 19.f), FMath::PerlinNoise1D(Now * 21.f + 7.f), FMath::PerlinNoise1D(Now * 17.f + 19.f)) * Rattle;
        if (LeanTime > 2.6f)
        {
            Voice(TEXT("SW_Player_Hurt"), 0.6f, 0.95f);
            Voice(TEXT("SW_Flesh_Squeeze"), 0.5f, 0.8f);      // it's already closing
            Go(ELean::After);
        }
        break;
    }

    case ELean::After:
        // it closes, but not as far as it had been
        Jaw = 0.10f * FMath::Exp(-LeanTime * 0.8f) * (0.7f + 0.3f * FMath::Sin(Now * 14.f));
        Tear = FMath::Lerp(1.f, 0.55f, FMath::SmoothStep(0.5f, 4.5f, LeanTime));
        if (LeanTime > 2.2f)
        {
            Prompt = TEXT("Click to step back");
        }
        if ((LeanTime > 2.2f && Clicks > 0) || LeanTime > 14.f)
        {
            Go(ELean::Out);
        }
        break;

    case ELean::Out:
        In = 1.f - FMath::SmoothStep(0.f, 1.1f, LeanTime);
        break;

    default:
        break;
    }

    PushFace();
    Player->SetScenePrompt(Prompt);
    if (Leaning == ELean::Out && LeanTime >= 1.1f)
    {
        Leaning = ELean::No;
        Player->EndScene(FromFeet, FromView.Yaw);
        return;
    }
    // over the edge of the sink, not through it: up first, then forward
    FVector Eyes = FMath::Lerp(FromEyes, Close, In) + FVector(0.f, 0.f, 5.f * FMath::Sin(In * PI)) + Shake;
    FRotator View = FMath::Lerp(FromView, CloseView, In);
    View.Roll += static_cast<float>(Shake.Y) * 2.f;
    Player->SetSceneView(Eyes, View, 0.f, FMath::Lerp(FromFOV, LeanFOV, In));
}
