#include "AHWounds.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"

UAHWoundsComponent::UAHWoundsComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UAHWoundsComponent::Use(USkeletalMeshComponent* InBody, UMaterialInterface* InLook)
{
    if (Body.Get() != InBody)
    {
        Body = InBody;
        Drawn = nullptr;
    }
    Look = InLook;
}

bool UAHWoundsComponent::Draw()
{
    USkeletalMeshComponent* Mesh = Body.Get();
    if (!Mesh || !GetOwner())
    {
        return false;
    }
    if (!Drawn)
    {
        UMaterialInterface* Was = Mesh->GetOverlayMaterial();
        UMaterialInterface* From = Was ? Was : Look.Get();
        if (!From)
        {
            return false;
        }
        Drawn = UMaterialInstanceDynamic::Create(From, this);
        // the head and the clothes are meshes of their own under the same dirt: a cut across the neck is one cut
        TInlineComponentArray<USkeletalMeshComponent*> All(GetOwner());
        for (USkeletalMeshComponent* Other : All)
        {
            if (Other == Mesh || (Was && Other->GetOverlayMaterial() == Was))
            {
                Other->SetOverlayMaterial(Drawn);
            }
        }
    }
    return Drawn != nullptr;
}

FTransform UAHWoundsComponent::ToModel(FName Bone) const
{
    const USkeletalMeshComponent* Mesh = Body.Get();
    const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
    if (!Asset || Mesh->GetBoneIndex(Bone) == INDEX_NONE)
    {
        return FTransform::Identity;
    }
    const FTransform Modelled(Asset->GetComposedRefPoseMatrix(Bone));
    return Mesh->GetSocketTransform(Bone, RTS_World).Inverse() * Modelled;
}

bool UAHWoundsComponent::Find(const FHitResult& Hit, const FVector& Dir, FSpot& Out) const
{
    const USkeletalMeshComponent* Mesh = Body.Get();
    if (!Mesh)
    {
        return false;
    }
    if (Hit.GetComponent() == Mesh && !Hit.BoneName.IsNone())
    {
        Out.Point = Hit.ImpactPoint;
        Out.Normal = Hit.ImpactNormal.GetSafeNormal(UE_SMALL_NUMBER, -Dir);
        Out.Bone = Hit.BoneName;
        return true;
    }
    // Follow it in from where it touched until it's as near to the body as it gets
    const FVector Way = Dir.GetSafeNormal(UE_SMALL_NUMBER, -Hit.ImpactNormal);
    float Best = 30.f;
    for (float In = 0.f; In <= 60.f; In += 5.f)
    {
        FClosestPointOnPhysicsAsset Near;
        const FVector From = Hit.ImpactPoint + Way * In;
        if (!Mesh->GetClosestPointOnPhysicsAsset(From, Near, false))
        {
            return false;
        }
        if (Near.Distance < Best - 0.5f)
        {
            Best = Near.Distance;
            Out.Point = Near.ClosestWorldPosition;
            Out.Normal = Near.Normal.GetSafeNormal(UE_SMALL_NUMBER, -Way);
            Out.Bone = Near.BoneName;
        }
        if (Near.Distance <= 1.f)
        {
            break;
        }
    }
    if (FVector::DotProduct(Out.Normal, Way) > 0.3f)
    {
        Out.Normal = -Way;          // it came out the far side of something thin
    }
    return Best < 30.f && !Out.Bone.IsNone();
}

UAHWoundsComponent::FWound& UAHWoundsComponent::Take(const FSpot& At, const FVector& Along)
{
    // an empty place, or else the one that matters least by now
    int32 i = 0;
    float Least = BIG_NUMBER;
    for (int32 k = 0; k < Max; ++k)
    {
        const FWound& W = Wounds[k];
        const float Worth = !W.bOn ? -1.f : FMath::Abs(W.Size) * (W.Width < 0.f ? 0.15f : 1.f) / (1.f + W.Age * 0.08f);
        if (Worth < Least)
        {
            Least = Worth;
            i = k;
        }
    }
    FWound& W = Wounds[i];
    W = FWound();
    const FTransform Model = ToModel(At.Bone);
    W.bOn = true;
    W.Bone = At.Bone;
    W.P = Model.TransformPosition(At.Point);
    W.N = Model.TransformVectorNoScale(At.Normal).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
    W.Along = FVector::VectorPlaneProject(Model.TransformVectorNoScale(Along), W.N).GetSafeNormal();
    if (W.Along.IsNearlyZero())
    {
        W.Along = FVector::CrossProduct(W.N, FMath::Abs(W.N.Z) < 0.9f ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
    }
    const FVector Down = Model.TransformVectorNoScale(FVector::DownVector);
    W.Angle = FMath::Atan2(static_cast<float>(FVector::DotProduct(Down, FVector::CrossProduct(W.N, W.Along))), static_cast<float>(FVector::DotProduct(Down, W.Along)));
    W.Seed = FMath::FRandRange(1.f, 9.f);
    UE_LOG(LogTemp, Verbose, TEXT("[Wounds] %s %d on %s at (%.1f %.1f %.1f), out (%.2f %.2f %.2f), drawn with %s"), *GetNameSafe(GetOwner()), i, *At.Bone.ToString(),
        W.P.X, W.P.Y, W.P.Z, W.N.X, W.N.Y, W.N.Z, *GetNameSafe(Body.IsValid() ? Body->GetOverlayMaterial() : nullptr));
    return W;
}

void UAHWoundsComponent::Cut(const FSpot& At, const FVector& Along, float Half, float Width, float Run, float Torn)
{
    if (!Draw()) return;
    FWound& W = Take(At, Along);
    W.Size = FMath::Max(Half, 0.3f);
    W.Width = FMath::Max(Width, 0.06f);
    W.RunTo = Run;
    W.Torn = Torn;
    Show(UE_PTRDIFF_TO_INT32(&W - Wounds));
    SetComponentTickEnabled(true);
}

void UAHWoundsComponent::Hole(const FSpot& At, float Radius, float Run)
{
    if (!Draw()) return;
    FWound& W = Take(At, FVector::ForwardVector);
    W.Size = -FMath::Max(Radius, 0.2f);
    W.Width = Radius;
    W.RunTo = Run;
    W.Torn = 0.5f;
    Show(UE_PTRDIFF_TO_INT32(&W - Wounds));
    SetComponentTickEnabled(true);
}

void UAHWoundsComponent::Bruise(const FSpot& At, float Radius)
{
    if (!Draw()) return;
    FWound& W = Take(At, FVector::ForwardVector);
    W.Size = -FMath::Max(Radius, 1.f);
    W.Width = -0.05f;           // it comes up over the next second or two
    Show(UE_PTRDIFF_TO_INT32(&W - Wounds));
    SetComponentTickEnabled(true);
}

void UAHWoundsComponent::Claw(bool bLeft, const FVector& From, float Hard)
{
    const USkeletalMeshComponent* Mesh = Body.Get();
    if (!Mesh) return;
    const TCHAR* S = bLeft ? TEXT("l") : TEXT("r");
    const FVector Elbow = Mesh->GetSocketLocation(FName(*FString::Printf(TEXT("lowerarm_%s"), S)));
    const FVector Wrist = Mesh->GetSocketLocation(FName(*FString::Printf(TEXT("hand_%s"), S)));
    const FVector Axis = (Wrist - Elbow).GetSafeNormal();
    const float T = FMath::FRandRange(0.38f, 0.72f);
    // the skin half way down turns with its own helper bones, not with the elbow
    FSpot At;
    At.Bone = FName(*FString::Printf(TEXT("lowerarm_twist_0%d_%s"), T < 0.5f ? 2 : 1, S));
    if (Axis.IsNearlyZero() || Mesh->GetBoneIndex(At.Bone) == INDEX_NONE) return;
    const FVector Middle = FMath::Lerp(Elbow, Wrist, T);
    At.Normal = FVector::VectorPlaneProject(From - Middle, Axis).GetSafeNormal().RotateAngleAxis(FMath::FRandRange(-35.f, 35.f), Axis);
    const FVector Over = Axis.RotateAngleAxis(FMath::FRandRange(18.f, 48.f) * (FMath::RandBool() ? 1.f : -1.f), At.Normal);
    const FVector Aside = FVector::CrossProduct(At.Normal, Over);
    const float Thick = FMath::Lerp(4.6f, 3.2f, T);
    for (int32 k = -1; k <= 1; ++k)
    {
        FSpot One = At;
        One.Point = Middle + At.Normal * Thick + Aside * (1.35f * k + FMath::FRandRange(-0.15f, 0.15f)) + Over * FMath::FRandRange(-0.8f, 0.8f);
        Cut(One, Over.RotateAngleAxis(FMath::FRandRange(-5.f, 5.f), At.Normal), FMath::FRandRange(2.4f, 3.6f) * FMath::Lerp(0.8f, 1.3f, Hard) * (k == 0 ? 1.15f : 1.f),
            FMath::FRandRange(0.13f, 0.20f) * FMath::Lerp(0.8f, 1.7f, Hard), FMath::FRandRange(0.8f, 3.6f), 0.6f);
    }
}

void UAHWoundsComponent::Forget(FName Bone)
{
    const USkeletalMeshComponent* Mesh = Body.Get();
    for (int32 i = 0; i < Max; ++i)
    {
        if (Wounds[i].bOn && Mesh && (Wounds[i].Bone == Bone || Mesh->BoneIsChildOf(Wounds[i].Bone, Bone)))
        {
            Wounds[i].bOn = false;
            Show(i);
        }
    }
}

void UAHWoundsComponent::ForgetAll()
{
    for (int32 i = 0; i < Max; ++i)
    {
        Wounds[i].bOn = false;
        Show(i);
    }
}

void UAHWoundsComponent::Show(int32 i)
{
    if (!Drawn) return;
    static const auto Names = []()
    {
        TArray<FName> L;
        for (int32 k = 0; k < Max; ++k)
        {
            for (const TCHAR* P : { TEXT("A"), TEXT("B"), TEXT("C"), TEXT("D") }) L.Add(FName(*FString::Printf(TEXT("Wound%d%s"), k, P)));
        }
        return L;
    }();
    const FWound& W = Wounds[i];
    const float Wet = FMath::Lerp(1.f, 0.35f, FMath::SmoothStep(6.f, 60.f, W.Age));
    Drawn->SetVectorParameterValue(Names[i * 4 + 0], FLinearColor(W.P.X, W.P.Y, W.P.Z, W.Size));
    Drawn->SetVectorParameterValue(Names[i * 4 + 1], FLinearColor(W.Along.X, W.Along.Y, W.Along.Z, W.bOn ? W.Width : 0.f));
    Drawn->SetVectorParameterValue(Names[i * 4 + 2], FLinearColor(W.N.X, W.N.Y, W.N.Z, W.Angle));
    Drawn->SetVectorParameterValue(Names[i * 4 + 3], FLinearColor(W.Run, Wet, W.Seed, W.Torn));
}

void UAHWoundsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    Wait += DeltaTime;
    if (Wait < 0.05f)
    {
        return;
    }
    const float Dt = Wait;
    Wait = 0.f;
    bool bAny = false;
    for (int32 i = 0; i < Max; ++i)
    {
        FWound& W = Wounds[i];
        if (!W.bOn) continue;
        bAny = true;
        W.Age += Dt;
        // fast at first, then a crawl
        W.Run = FMath::FInterpTo(W.Run, W.RunTo, Dt, 0.75f);
        const float Closing = CloseSeconds > 0.f ? CloseRate * Dt / CloseSeconds : 0.f;
        if (W.Width < 0.f)
        {
            const float Full = W.Age < 4.f ? -1.f : W.Width + Closing * 0.7f;
            W.Width = W.Age < 4.f ? FMath::FInterpTo(W.Width, Full, Dt, 1.2f) : FMath::Min(Full, 0.f);
            W.bOn = W.Width < -0.03f;
        }
        else if (Closing > 0.f && W.Age > 3.f)
        {
            // it draws together from the ends, and what ran down dries and flakes off
            const float Was = W.Width;
            W.Width = FMath::Max(0.f, W.Width - Closing * FMath::Max(0.22f, W.Width) * 1.4f);
            if (W.Size > 0.f) W.Size *= 1.f - Closing * 0.6f;
            else if (Was > 0.f) W.Size *= FMath::Max(W.Width / Was, 0.5f);
            W.RunTo = FMath::Max(0.f, W.RunTo - Closing * 14.f);
            W.bOn = W.Width > 0.025f;
        }
        Show(i);
    }
    if (!bAny)
    {
        SetComponentTickEnabled(false);
    }
}
