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
        Head = nullptr;
        TInlineComponentArray<USkeletalMeshComponent*> All(GetOwner());
        for (USkeletalMeshComponent* Other : All)
        {
            if (Other != InBody && Other->GetSkeletalMeshAsset() && Other->GetSkeletalMeshAsset()->GetName().Contains(TEXT("Face"))) Head = Other;
        }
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
        Drawn = Cast<UMaterialInstanceDynamic>(From);       // it may have been given one of its own already (AHCut)
        if (Drawn)
        {
            Was = Drawn->Parent;
        }
        else
        {
            Drawn = UMaterialInstanceDynamic::Create(From, this);
        }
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
    const FTransform Model = At.bExact ? At.Out.Inverse() : ToModel(At.Bone);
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

void UAHWoundsComponent::Close(int32 i)
{
    Opens[i] = FOpen();
    if (Pieces[i])
    {
        Pieces[i]->DestroyComponent();
        Pieces[i] = nullptr;
    }
    AHCut::SetGash(Body.Get(), i, nullptr);
    AHCut::SetGash(Head.Get(), i, nullptr);
}

void UAHWoundsComponent::Shape(int32 i, bool bAlongIt)
{
    USkeletalMeshComponent* Mesh = Body.Get();
    FOpen& O = Opens[i];
    if (bAlongIt)
    {
        O.G.Edge.Reset();       // it's longer now, or it lies differently
    }
    if (!Pieces[i])
    {
        Pieces[i] = UAHFleshPiece::Open(Mesh, O.G, O.Seed);
    }
    else
    {
        Pieces[i]->Reshape(O.G, O.Seed);
    }
    AHCut::SetGash(Mesh, i, Pieces[i] ? &O.G : nullptr);
    AHCut::SetGash(Head.Get(), i, Pieces[i] ? &O.G : nullptr);
}

bool UAHWoundsComponent::Slash(FSlash& Blow, FAHCut& OutCut, FVector& OutNear)
{
    USkeletalMeshComponent* Mesh = Body.Get();
    const FAHFlesh* Flesh = FAHFlesh::Get();
    if (!Mesh || !Flesh || !AHCut::CanCut(Mesh))
    {
        return false;
    }
    Draw();
    const bool bLimb = Blow.Region != EAHRegion::Trunk && Blow.Region != EAHRegion::Head;
    const FVector Along = Flesh->LimbDir(Blow.Region, Blow.At.P);
    FVector B = Blow.N.GetSafeNormal(UE_SMALL_NUMBER, Along);
    if (FVector::DotProduct(B, Along) < 0.) B = -B;
    const bool bAcross = bLimb && !Blow.bHole && FVector::DotProduct(B, Along) > 0.45;
    // Into it: partly the way the blade was going, partly just towards the middle
    FVector In = FVector::VectorPlaneProject(Blow.Dir.GetSafeNormal() * 0.55 - Blow.At.N * 0.75, B).GetSafeNormal();
    if (In.IsNearlyZero()) In = -Blow.At.N;
    const bool bArm = Blow.Region == EAHRegion::ArmL || Blow.Region == EAHRegion::ArmR;
    float Through = bArm ? 11.f : Blow.Region == EAHRegion::Neck ? 12.f : 17.f;         // if there's no telling: up by the shoulder, the far side of it is the body
    FAHFlesh::FSpot Far;
    if (bAcross && Flesh->Ray(Blow.At.P + In * 0.3, In, 34.f, Blow.Region, Far, true))
    {
        Through = FMath::Clamp(static_cast<float>(FVector::Dist(Blow.At.P, Far.P)), 3.f, Through * 1.35f);
    }
    const bool bBelly = !bLimb && FAHGash::IsBelly(Blow.At.P);
    const float Most = bAcross ? Through * 0.80f : bLimb ? 2.4f : bBelly ? 5.6f : 4.6f;
    // a body is a lot more to get into than an arm is, and there are ribs in front of half of it
    const float Deep = bLimb || Blow.bHole ? Blow.Depth : Blow.Depth * (bBelly ? 0.60f : 0.45f);

    // The same cut again? Then it goes in further
    int32 At = INDEX_NONE;
    for (int32 i = 0; i < Max && !Blow.bHole; ++i)
    {
        const FAHGash& G = Opens[i].G;
        if (Opens[i].bOn && G.Region == Blow.Region && FMath::Abs(FVector::DotProduct(G.B, B)) > 0.80 && FVector::DotProduct(G.In, In) > 0.1
            && FMath::Abs(FVector::DotProduct(Blow.At.P - G.P, G.B)) < 4.5 && FVector::Dist(Blow.At.P, G.P) < G.Half + 5.f)
        {
            At = i;
            break;
        }
    }
    const bool bNew = At == INDEX_NONE;
    if (bNew)
    {
        float Least = BIG_NUMBER;
        for (int32 i = 0; i < Max; ++i)
        {
            const float Worth = Opens[i].bOn ? Opens[i].G.Depth * Opens[i].G.Half * (Opens[i].G.bSpilled ? 50.f : 1.f) / (1.f + 0.03f * Opens[i].Age) : -1.f;
            if (Worth < Least)
            {
                Least = Worth;
                At = i;
            }
        }
        Close(At);
        FOpen& O = Opens[At];
        O.bOn = true;
        O.Seed = FMath::Rand() % 1000;
        O.G.P = Blow.At.P;
        O.G.B = B;
        O.G.In = In;
        O.G.Region = Blow.Region;
        O.G.Bone = Blow.At.Bone;
    }
    FOpen& O = Opens[At];
    FAHGash& G = O.G;
    if (!bNew)
    {
        // it widens towards the new one
        const FVector To = FVector::DotProduct(G.B, B) < 0. ? -B : B;
        G.B = FMath::Lerp(G.B, To, 0.3).GetSafeNormal();
        G.In = FVector::VectorPlaneProject(FMath::Lerp(G.In, In, 0.35), G.B).GetSafeNormal();
        O.Age = 0.f;
    }
    G.Along = FVector::CrossProduct(G.B, G.In);
    G.Depth = FMath::Min(G.Depth + Deep, Most);
    if (Blow.bHole)
    {
        G.Half = Blow.Half;
        G.Gape = Blow.Half * 0.92f;
        G.Depth = Blow.Depth;
    }
    else if (bAcross)
    {
        // as long as a straight cut that deep into something round would be
        const float R = Through * 0.5f;
        G.Half = FMath::Clamp(FMath::Sqrt(FMath::Max(0.f, 2.f * R * G.Depth - G.Depth * G.Depth)) + 0.35f, 1.2f, R * 1.04f);
        G.Gape = FMath::Clamp(0.34f + 0.115f * G.Depth, 0.3f, 1.35f);
    }
    else
    {
        G.Half = FMath::Clamp(FMath::Max(G.Half, Blow.Half), 1.5f, 12.f);
        G.Gape = FMath::Clamp(0.24f + 0.26f * G.Depth, 0.25f, 1.45f) * FMath::Clamp(G.Half / 5.f, 0.5f, 1.f);
        if (bBelly && G.Depth > 3.4f && G.Half > 4.f)
        {
            // it's all that was holding it in
            G.Half = FMath::Max(G.Half, 6.f);
            G.Gape = FMath::Clamp(0.85f + 0.30f * G.Depth, 1.7f, 2.3f);
            Blow.bSpilled = !G.bSpilled;
            G.bSpilled = true;
        }
    }
    Shape(At, true);
    Blow.Which = At;
    Blow.Along = G.Along;
    Blow.Half = G.Half;
    Blow.Gape = G.Gape;
    SetComponentTickEnabled(true);
    UE_LOG(LogTemp, Log, TEXT("[Flesh] %s: %s cut on %s, %.1f cm deep of %.1f, %.1f long, across %d"), *GetNameSafe(GetOwner()), bNew ? TEXT("new") : TEXT("deeper"), *G.Bone.ToString(), G.Depth, Through, G.Half * 2.f, bAcross ? 1 : 0);
    if (!bAcross)
    {
        return false;
    }
    // everything that's been cut there, from whichever side
    O.Total = (bNew ? 0.f : O.Total) + Blow.Depth;
    float Sum = O.Total;
    for (int32 i = 0; i < Max; ++i)
    {
        if (i != At && Opens[i].bOn && Opens[i].G.Region == G.Region && FMath::Abs(FVector::DotProduct(Opens[i].G.P - G.P, Along)) < 4.f)
        {
            Sum += Opens[i].G.Depth * 0.8f;
        }
    }
    if (Sum < Through * 0.74f)
    {
        return false;
    }
    // Through. Not so slanting that it would come off like a slice of bread, nor so high that it takes the shoulder with it
    const EAHRegion Region = G.Region;
    FVector Mid = G.P + G.In * (Through * 0.5f);
    float Up = Flesh->AlongLimb(Region, Mid);
    const float Top = Region == EAHRegion::Neck ? 0.35f : Region == EAHRegion::ArmL || Region == EAHRegion::ArmR ? 0.30f : 0.27f;
    const float Keep = FMath::Clamp(Up, Top, Region == EAHRegion::Neck ? 1.55f : 2.02f);
    if (!FMath::IsNearlyEqual(Up, Keep))
    {
        Mid += Flesh->OnLimb(Region, Keep) - Flesh->OnLimb(Region, Up);
    }
    const FVector Dir = Flesh->LimbDir(Region, Mid);
    const double Lean = FVector::DotProduct(G.B, Dir);
    OutCut.N = (Lean < 0.72 ? G.B + Dir * (0.72 - Lean) * 1.6 : G.B).GetSafeNormal();
    OutCut.D = static_cast<float>(FVector::DotProduct(OutCut.N, Mid));
    OutNear = Mid;
    Close(At);
    return true;
}

void UAHWoundsComponent::Give(USkinnedMeshComponent* To, EAHRegion Region, const FAHCut& Cut)
{
    for (int32 i = 0; i < Max; ++i)
    {
        FAHGash& G = Opens[i].G;
        if (Opens[i].bOn && (G.Region == Region || (Region == EAHRegion::Neck && G.Region == EAHRegion::Head)) && FVector::DotProduct(G.P, Cut.N) > Cut.D - 0.5)
        {
            if (To)
            {
                UAHFleshPiece::Open(To, G, Opens[i].Seed);
            }
            Close(i);
        }
    }
}

void UAHWoundsComponent::Forget(FName Bone)
{
    for (int32 i = 0; i < Max; ++i)
    {
        if (Opens[i].bOn && Body.IsValid() && (Opens[i].G.Bone == Bone || Body->BoneIsChildOf(Opens[i].G.Bone, Bone))) Close(i);
    }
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
        if (Opens[i].bOn) Close(i);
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
    for (int32 i = 0; i < Max; ++i)
    {
        FOpen& O = Opens[i];
        if (!O.bOn) continue;
        bAny = true;
        O.Age += Dt;
        O.Rest += Dt;
        if (O.Age < 5.f || O.Rest < 0.3f || CloseSeconds <= 0.f || CloseRate <= 0.f || O.G.bSpilled)
        {
            continue;
        }
        // from the bottom up, and the lips draw together
        const float K = CloseRate * O.Rest / CloseSeconds;
        O.Rest = 0.f;
        O.G.Depth -= K * FMath::Max(O.G.Depth, 2.f) * 1.5f;
        O.G.Gape -= K * FMath::Max(O.G.Gape, 0.5f) * 1.1f;
        O.Total = FMath::Min(O.Total, O.G.Depth);
        if (O.G.Depth < 0.25f || O.G.Gape < 0.05f)
        {
            Close(i);
        }
        else
        {
            Shape(i, false);
        }
    }
    if (!bAny)
    {
        SetComponentTickEnabled(false);
    }
}
