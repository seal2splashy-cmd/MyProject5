// AHMirror.cpp

#include "AHMirror.h"
#include "AHMetaHumanSetup.h"
#include "MyFPSPawn.h"
#include "Animation/AnimSequence.h"
#include "OperatorArmsComponent.h"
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

    GlassMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Hospital/M_AH_Mirror.M_AH_Mirror")));
    BodyOverlay = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Characters/Player/MI_AH_PlayerBlood_Body.MI_AH_PlayerBlood_Body")));
    FaceOverlay = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Characters/Player/MI_AH_PlayerBlood_Face.MI_AH_PlayerBlood_Face")));
    TornFace = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Characters/Player/SKM_AH_Player_TornFace.SKM_AH_Player_TornFace")));
}

void AAHMirror::BeginPlay()
{
    Super::BeginPlay();
    Glass->SetRelativeScale3D(FVector(GlassSize.X / 100.f, GlassSize.Y / 100.f, 1.f));

    const int32 Width = FMath::Clamp(FMath::RoundToInt(GlassSize.X * Sharpness), 64, 2048);
    const int32 Height = FMath::Clamp(FMath::RoundToInt(GlassSize.Y * Sharpness), 64, 2048);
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
    Body->SetSkeletalMeshAsset(Mesh);
    Shown->SetSkinnedAssetAndUpdate(Mesh);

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
                Skin->SetSkeletalMeshAsset(Torn);
                Skin->EmptyOverrideMaterials();
                Skin->SetLeaderPoseComponent(Shown, true);
                Skin->SetOverlayMaterial(AHMetaHuman::LoadMaterial(FaceOverlay.ToSoftObjectPath()));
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
    if (Idle)
    {
        Body->PlayAnimation(Idle, true);
    }
}

void AAHMirror::PoseBody(const AMyFPSPawn* Player)
{
    if (!Shown->GetSkinnedAsset())
    {
        return;
    }
    const FRotator View = Player->GetViewRotation();
    const FQuat Facing(FRotator(0.f, View.Yaw - 90.f, 0.f));        // the mesh was modelled looking along its +Y
    Body->SetWorldLocationAndRotation(Player->GetFeetLocation(), Facing);
    Shown->SetWorldLocationAndRotation(Player->GetFeetLocation(), Facing);
    const bool bNow = Player->GetPlanarSpeed() > 25.f;
    if (bNow != bWalking && Walk && Idle)
    {
        bWalking = bNow;
        Body->PlayAnimation(bNow ? Walk : Idle, true);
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

void AAHMirror::Draw(const FVector& Eye)
{
    // Everything in the mirror's own space: x out of the glass, y right, z up
    const FTransform Here(GetActorQuat(), GetActorLocation());
    const FVector E = Here.InverseTransformPositionNoScale(Eye);
    const float Dist = FMath::Max(static_cast<float>(E.X), 2.f);

    // The eye behind the glass, looking straight out through it
    Capture->SetWorldLocationAndRotation(Here.TransformPositionNoScale(FVector(-Dist, E.Y, E.Z)), GetActorQuat());

    // The rectangle of the glass as that eye sees it. The near plane is the glass itself, so the wall it hangs on
    // and whatever is behind it are never drawn.
    const float Near = Dist;
    const float L = static_cast<float>(-GlassSize.X * 0.5 - E.Y), R = static_cast<float>(GlassSize.X * 0.5 - E.Y);
    const float B = static_cast<float>(-GlassSize.Y * 0.5 - E.Z), T = static_cast<float>(GlassSize.Y * 0.5 - E.Z);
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
    const AMyFPSPawn* Player = Cast<AMyFPSPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
    if (!Player || !GlassLook)
    {
        return;
    }
    const FVector Eye = Player->GetPawnViewLocation();
    const FVector To = Eye - GetActorLocation();
    const float Out = static_cast<float>(FVector::DotProduct(To, GetActorForwardVector()));
    const bool bSeen = Out > 3.f && To.SizeSquared() < FMath::Square(WorksWithin)
        && FVector::DotProduct(Player->GetViewRotation().Vector(), To.GetSafeNormal()) < 0.35f;
    Body->SetComponentTickEnabled(bSeen);
    Shown->SetComponentTickEnabled(bSeen);
    if (bSeen)
    {
        PoseBody(Player);
        Draw(Eye);
    }
}
