// AHChoirBody.cpp: how the Choir moves. Three meshes, no animations; plus what comes off it.

#include "AHChoir.h"
#include "AHChoirData.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MyFPSPawn.h"
#include "RealismUtils.h"
#include "ReferenceSkeleton.h"

namespace
{
    const FString ChoirPath(TEXT("/Game/AnomalyHunter/Characters/Choir/"));

    float ChoirEase(float A, float B, float X)
    {
        const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f);
        return T * T * (3.f - 2.f * T);
    }
    /** Smooth, never the same twice, between -1 and 1. */
    float ChoirDrift(float T, float Seed)
    {
        return 0.6f * FMath::Sin(T + Seed * 2.3f) + 0.4f * FMath::Sin(T * 1.73f + Seed * 5.1f);
    }
    FQuat ChoirDeg(const FVector& Axis, float Degrees)
    {
        return FQuat(Axis.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector), FMath::DegreesToRadians(Degrees));
    }
    FQuat ChoirPart(const FQuat& Q, float Share)
    {
        return FQuat::Slerp(FQuat::Identity, Q, Share);
    }
    /** The turn that takes one direction (and what's beside it) to another. */
    FQuat ChoirSwivel(const FVector& From, const FVector& FromSide, const FVector& To, const FVector& ToSide)
    {
        return FRotationMatrix::MakeFromXZ(To, ToSide).ToQuat() * FRotationMatrix::MakeFromXZ(From, FromSide).ToQuat().Inverse();
    }
}

// ------------------------------------------------------------------ bones

bool FAHChoirBody::Load(UPoseableMeshComponent* Comp, const TCHAR* Path)
{
    USkeletalMesh* Made = LoadObject<USkeletalMesh>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
    if (!Comp || !Made)
    {
        return false;
    }
    Comp->SetSkinnedAssetAndUpdate(Made);
    Mesh = Comp;
    const FReferenceSkeleton& Ref = Made->GetRefSkeleton();
    TArray<FTransform> Whole = Ref.GetRefBonePose();
    const int32 N = Whole.Num();
    Up.SetNum(N);
    for (int32 i = 0; i < N; ++i)
    {
        Up[i] = Ref.GetParentIndex(i);
        if (Up[i] != INDEX_NONE)
        {
            Whole[i] = Whole[i] * Whole[Up[i]];
        }
        Rest.Add(Whole[i].GetTranslation());
        RestTurn.Add(Whole[i].GetRotation());
        Index.Add(Ref.GetBoneName(i), i);
    }
    P = Rest;
    Q.Init(FQuat::Identity, N);
    Begin();
    return true;
}

void FAHChoirBody::Begin()
{
    const int32 N = Rest.Num();
    Shift.Init(FVector::ZeroVector, N);
    Extra.Init(FQuat::Identity, N);
    Size.Init(1.f, N);
    bSet.Init(false, N);
    SetP.SetNum(N);
    SetQ.SetNum(N);
}

void FAHChoirBody::Solve()
{
    for (int32 i = 0; i < Rest.Num(); ++i)
    {
        const int32 p = Up[i];
        if (bSet[i])
        {
            Q[i] = SetQ[i];
            P[i] = SetP[i];
        }
        else if (p == INDEX_NONE)
        {
            Q[i] = Extra[i];
            P[i] = Rest[i] + Shift[i];
        }
        else
        {
            Q[i] = Extra[i] * Q[p];
            P[i] = P[p] + Q[p].RotateVector(Rest[i] - Rest[p]) + Shift[i];
        }
    }
}

void FAHChoirBody::Apply() const
{
    UPoseableMeshComponent* M = Mesh.Get();
    const int32 N = Rest.Num();
    if (!M || M->BoneSpaceTransforms.Num() != N)
    {
        return;
    }
    TArray<FTransform> Bones;
    Bones.SetNum(N);
    for (int32 i = 0; i < N; ++i)
    {
        Bones[i] = FTransform(Q[i] * RestTurn[i], P[i], FVector(FMath::Max(Size[i], 0.004f)));
        M->BoneSpaceTransforms[i] = Up[i] == INDEX_NONE ? Bones[i] : Bones[i].GetRelativeTransform(Bones[Up[i]]);
    }
    M->MarkRefreshTransformDirty();
    M->RefreshBoneTransforms();
}

bool AAHChoir::BuildBody()
{
    static const TCHAR* const Names[] = { TEXT("Vestment"), TEXT("Bellows"), TEXT("Listeners") };
    for (int32 i = 0; i < 3; ++i)
    {
        const FString Name = FString(TEXT("SKM_AH_Choir_")) + Names[i];
        if (!Bodies[i].Load(Meshes[i], *(ChoirPath + Name + TEXT(".") + Name)))
        {
            for (FAHChoirBody& B : Bodies) B = FAHChoirBody();
            return false;
        }
        const TArray<FName> Slots = Meshes[i]->GetMaterialSlotNames();
        UMaterialInstanceDynamic* Skin = nullptr;
        if (i == 0) Pieces.SetNumZeroed(8);
        for (int32 m = 0; m < Slots.Num(); ++m)
        {
            UMaterialInstanceDynamic* Own = Meshes[i]->CreateDynamicMaterialInstance(m);
            const FString Slot = Slots[m].ToString();
            int32 k = INDEX_NONE;
            if (i == 0 && Slot.StartsWith(TEXT("piece_"))) k = FCString::Atoi(*Slot.Mid(6));
            if (k >= 0 && k < 8) Pieces[k] = Own;
            else Skin = Own;
        }
        Looks.Add(Skin);
    }
    const auto MakeLeg = [](const FAHChoirBody& B, int32 i)
    {
        FAHChoirLeg L;
        L.A = B.I(FString::Printf(TEXT("leg_%02d_1"), i));
        L.B = B.I(FString::Printf(TEXT("leg_%02d_2"), i));
        L.C = B.I(FString::Printf(TEXT("leg_%02d_3"), i));
        L.Home = L.C != INDEX_NONE ? B.Rest[L.C] : FVector::ZeroVector;
        return L;
    };
    for (int32 i = 1; i <= 12; ++i)
    {
        FAHChoirLeg L;
        L.C = Bodies[0].I(FString::Printf(TEXT("foot_%02d"), i));
        if (L.C == INDEX_NONE) continue;
        L.Home = Bodies[0].Rest[L.C];
        RobeFeet.Add(L);
    }
    for (int32 i = 1; i <= 10; ++i) BellowsLegs.Add(MakeLeg(Bodies[1], i));
    for (int32 i = 1; i <= 7; ++i) ListenerLegs.Add(MakeLeg(Bodies[2], i));
    for (const TArray<FAHChoirLeg>* L : { &BellowsLegs, &ListenerLegs })
    {
        for (const FAHChoirLeg& One : *L)
        {
            if (One.A == INDEX_NONE || One.B == INDEX_NONE || One.C == INDEX_NONE)
            {
                UE_LOG(LogTemp, Error, TEXT("SKM_AH_Choir: a leg's missing"));
                return false;
            }
        }
    }
    for (int32 i = 0; i < 6; ++i) Gaze[i] = AHChoirData::Vestment[i].Fwd;
    for (int32 i = 0; i < 5; ++i) Gaze[6 + i] = AHChoirData::Bellows[i].Fwd;
    for (int32 i = 0; i < 7; ++i) Gaze[11 + i] = AHChoirData::Listeners[i].Fwd;
    for (int32 i = 0; i < 8; ++i)
    {
        const FString Name = FString::Printf(TEXT("SKM_AH_ChoirSkin_%d"), i);
        Kept.Add(LoadObject<USkeletalMesh>(nullptr, *(ChoirPath + Name + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet));
    }
    for (const AHChoirData::FHead& H : AHChoirData::Listeners)
    {
        const FString Name = FString(TEXT("SM_AH_ChoirHead_")) + H.Name;
        Kept.Add(LoadObject<UStaticMesh>(nullptr, *(ChoirPath + Name + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet));
    }
    Push.SetNumZeroed(16);
    PushTo.SetNumZeroed(16);
    PushFor.SetNumZeroed(16);
    Reach01.SetNumZeroed(9);
    return true;
}

float AAHChoir::FloorUnder(const FVector& At) const
{
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(ChoirFloor), false, this);
    return GetWorld()->LineTraceSingleByObjectType(Hit, At, At - FVector(0.f, 0.f, 260.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params)
        ? static_cast<float>(Hit.ImpactPoint.Z) : FloorZ;
}

void AAHChoir::SetGone(int32 Which, float How)
{
    if (!Looks.IsValidIndex(Which) || FMath::Abs(GoneNow[Which] - How) < 0.002f)
    {
        return;
    }
    GoneNow[Which] = How;
    if (Looks[Which]) Looks[Which]->SetScalarParameterValue(TEXT("Gone"), How);
}

// ------------------------------------------------------------------ all three

void AAHChoir::Walk(FAHChoirBody& B, TArray<FAHChoirLeg>& L, float Dt, const FVector& Vel, int32 AtOnce, float Slack, float Lift, bool bWalls)
{
    const FTransform T = B.Mesh->GetComponentTransform();
    const float S = static_cast<float>(T.GetScale3D().X), V = static_cast<float>(Vel.Size2D());
    const FVector Way = V > 10.f ? Vel.GetSafeNormal2D() : FVector::ZeroVector;
    const float Seconds = FMath::Clamp(0.34f - V * 0.00034f, 0.12f, 0.34f);
    TArray<TPair<float, int32>> Late;
    int32 Going = 0;
    for (int32 i = 0; i < L.Num(); ++i)
    {
        FAHChoirLeg& One = L[i];
        if (One.Phase < 1.f)
        {
            ++Going;
            One.Phase = FMath::Min(1.f, One.Phase + Dt / One.Seconds);
            const float A = One.Phase * One.Phase * (3.f - 2.f * One.Phase);
            One.At = FMath::Lerp(One.From, One.To, A) + FVector(0.f, 0.f, One.Lift * FMath::Sin(PI * FMath::Pow(One.Phase, 0.8f)));
            if (One.Phase >= 1.f)
            {
                One.At = One.To;
                if (B.Mesh->IsVisible() && Lift > 6.f)
                {
                    AHRealism::PlayAt(this, AHRealism::RandomVariant(TEXT("SW_Choir_Hand"), 5), One.At, FMath::GetMappedRangeValueClamped(FVector2f(0.f, 600.f), FVector2f(0.22f, 0.8f), V), FMath::FRandRange(0.88f, 1.12f), 2200.f);
                }
            }
            continue;
        }
        FVector HomeW = T.TransformPosition(One.Home);
        HomeW.Z = FloorZ + One.Home.Z * S;
        const float Off = static_cast<float>(FVector::Dist2D(One.At, HomeW)), Behind = static_cast<float>(-FVector::DotProduct(One.At - HomeW, Way));
        if (Off > Slack * 4.f + 130.f)
        {
            One.At = One.From = One.To = HomeW;     // it's been moved, not walked
            continue;
        }
        if (Off > (V > 10.f ? (Behind > 0.f ? Slack : Slack * 1.5f) : Slack * 0.45f) || FMath::Abs(One.At.Z - HomeW.Z) > (bWalls && V > 10.f ? 200.f : 26.f)) Late.Add({ Off, i });
    }
    Late.Sort([](const TPair<float, int32>& X, const TPair<float, int32>& Y) { return X.Key > Y.Key; });
    FCollisionQueryParams Params(SCENE_QUERY_STAT(ChoirFoot), false, this);
    for (const TPair<float, int32>& Next : Late)
    {
        if (Going >= AtOnce) break;
        ++Going;
        FAHChoirLeg& One = L[Next.Value];
        FVector To = T.TransformPosition(One.Home) + Vel * Seconds + Way * Slack * 0.85f;
        To.Z = FloorZ;
        const FVector From(GetActorLocation().X, GetActorLocation().Y, FloorZ + 70.f * S);
        FHitResult Wall;
        if (bWalls && GetWorld()->LineTraceSingleByObjectType(Wall, From, FVector(To.X, To.Y, From.Z), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
        {
            // there's a wall there: that'll do
            To = Wall.ImpactPoint + Wall.ImpactNormal * 5.f;
            To.Z = FloorZ + 45.f + 14.f * (Next.Value % 4);
        }
        else
        {
            const float Floor = FloorUnder(FVector(To.X, To.Y, FloorZ + 60.f));
            To.Z = (FMath::Abs(Floor - FloorZ) < 58.f ? Floor : FloorZ) + One.Home.Z * S;
        }
        One.From = One.At;
        One.To = To;
        One.Phase = 0.f;
        One.Seconds = Seconds * FMath::FRandRange(0.9f, 1.15f);
        One.Lift = Lift * FMath::GetMappedRangeValueClamped(FVector2f(0.f, 500.f), FVector2f(0.7f, 1.3f), V);
    }
}

void AAHChoir::Legs(FAHChoirBody& B, const TArray<FAHChoirLeg>& L)
{
    const FTransform T = B.Mesh->GetComponentTransform();
    for (const FAHChoirLeg& One : L)
    {
        const FVector Hip = B.P[One.A], RA = B.Rest[One.B] - B.Rest[One.A], RB = B.Rest[One.C] - B.Rest[One.B], RWhole = B.Rest[One.C] - B.Rest[One.A];
        const float L1 = static_cast<float>(RA.Size()), L2 = static_cast<float>(RB.Size());
        FVector To = T.InverseTransformPosition(One.At) - Hip;
        const float D = FMath::Clamp(static_cast<float>(To.Size()), FMath::Abs(L1 - L2) + 3.f, L1 + L2 - 0.6f);
        To = To.GetSafeNormal(UE_SMALL_NUMBER, -FVector::UpVector);
        const FVector RDir = RWhole.GetSafeNormal();
        const FVector RPole = (RA - RDir * FVector::DotProduct(RA, RDir)).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
        // knees go up and out, wherever the foot's got to
        const FVector Turned = B.Q[B.Up[One.A]].RotateVector(RPole) + FVector(0.f, 0.f, 0.35f);
        const FVector Bend = (Turned - To * FVector::DotProduct(Turned, To)).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
        const float Cos = FMath::Clamp((L1 * L1 + D * D - L2 * L2) / (2.f * L1 * D), -1.f, 1.f);
        const FVector Knee = Hip + To * (L1 * Cos) + Bend * (L1 * FMath::Sqrt(1.f - Cos * Cos)), End = Hip + To * D;
        B.Put(One.A, ChoirSwivel(RA, RPole, Knee - Hip, Bend), Hip);
        B.Put(One.B, ChoirSwivel(RB, RPole, End - Knee, Bend), Knee);
        const FQuat Shin = B.SetQ[One.B];
        B.Put(One.C, One.Phase < 1.f ? ChoirPart(Shin, 0.45f * FMath::Sin(PI * One.Phase)) : FQuat::Identity, End);
    }
}

void AAHChoir::Look(FAHChoirBody& B, const TCHAR* Letter, const FVector& Fwd, const FVector& Up, int32 Joints, const FVector& ToLocal, float Far, float Tilt, float Jaw, float Rate, int32 Slot, float Dt)
{
    const FString Q(Letter);
    const int32 Head = B.I(TEXT("head_") + Q), Mouth = B.I(TEXT("jaw_") + Q);
    if (Head == INDEX_NONE)
    {
        return;
    }
    FVector Want = (ToLocal - B.P[Head]).GetSafeNormal(UE_SMALL_NUMBER, Fwd);
    const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(Want, Fwd)), -1.f, 1.f)));
    if (Angle > Far)
    {
        FVector Axis = FVector::CrossProduct(Fwd, Want);
        Axis = Axis.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
        Want = ChoirDeg(Axis, Far).RotateVector(Fwd);
    }
    Gaze[Slot] = FMath::VInterpNormalRotationTo(Gaze[Slot].GetSafeNormal(UE_SMALL_NUMBER, Fwd), Want, Dt, Rate);
    const FQuat Whole = FQuat::FindBetweenNormals(Fwd, Gaze[Slot]);
    const float Share = 1.f / (Joints + 1);
    for (int32 j = 1; j <= Joints; ++j)
    {
        const int32 Neck = B.I(Joints == 1 ? TEXT("neck_") + Q : FString::Printf(TEXT("neck_%s_%d"), Letter, j));
        if (Neck != INDEX_NONE) B.Extra[Neck] = ChoirPart(Whole, Share) * B.Extra[Neck];
    }
    B.Turn(Head, ChoirDeg(Gaze[Slot], Tilt) * ChoirPart(Whole, Share));
    if (Mouth != INDEX_NONE)
    {
        JawNow[Slot] = FMath::FInterpTo(JawNow[Slot], Jaw, Dt, 11.f);
        const FVector Hinge = ChoirDeg(Gaze[Slot], Tilt).RotateVector(Whole.RotateVector(-FVector::CrossProduct(Fwd, Up)));
        B.Turn(Mouth, ChoirDeg(Hinge, JawNow[Slot]));
    }
}

void AAHChoir::Animate(float Dt)
{
    Clock += Dt;
    const FVector Me = GetActorLocation();
    const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const FVector Foot = Me - FVector(0.f, 0.f, Half);
    const float Yaw = static_cast<float>(GetActorRotation().Yaw);
    const bool bNew = !bPlaced;
    if (bNew)
    {
        FloorZ = FloorUnder(Me);
        FacingYaw = Yaw;
        bPlaced = true;
    }
    // over a chair it goes up a bit, not onto it
    const UCharacterMovementComponent* Move = GetCharacterMovement();
    const float Under = Stage == 3 || !Move || Mood == EAHChoirMood::Finished ? static_cast<float>(Foot.Z) : FMath::Min(static_cast<float>(Foot.Z), static_cast<float>(Room.Z) - 95.f + 14.f);
    if (Mood != EAHChoirMood::Finished) FloorZ = FMath::FInterpTo(FloorZ, FMath::Max(Under, FloorZ - 60.f), Dt, 9.f);
    FacingYaw += FMath::FindDeltaAngleDegrees(FacingYaw, Yaw) * FMath::Min(1.f, Dt * 9.f);
    Knock = FMath::VInterpTo(Knock, FVector::ZeroVector, Dt, 4.5f);
    Flinch = FMath::FInterpTo(Flinch, 0.f, Dt, 2.2f);
    const FVector Vel(GetVelocity().X, GetVelocity().Y, 0.f);
    Lag = FMath::VInterpTo(Lag, Vel, Dt, 3.f);

    const float T = MoodTime();
    const FQuat Faces = FRotator(0.f, FacingYaw - 90.f, 0.f).Quaternion();
    const FVector Ground(Foot.X, Foot.Y, FloorZ);
    const bool bUnveil = Mood == EAHChoirMood::Unveiling, bFall = Mood == EAHChoirMood::Collapsing;

    if (Stage == 1)
    {
        Meshes[0]->SetWorldTransform(FTransform(Faces, Ground, FVector::OneVector));
        // what's inside, once there's a hole to see it through
        const float Grow = bUnveil ? ChoirEase(0.7f, MoodFor - 0.1f, T) : 0.f;
        bool bHole = bUnveil;
        for (int32 k = 0; k < 8; ++k) bHole |= Torn[k] > 0.02f;
        Meshes[1]->SetVisibility(bHole);
        if (bHole) Meshes[1]->SetWorldTransform(FTransform(Faces, Ground + FVector(0.f, 0.f, 48.f * (1.f - Grow)), FVector(FMath::Lerp(0.60f, 1.f, Grow))));
        if (bNew)
        {
            for (FAHChoirLeg& L : RobeFeet) { L.At = L.From = L.To = Meshes[0]->GetComponentTransform().TransformPosition(L.Home); L.Phase = 1.f; }
        }
        PoseRobe(Dt);
        if (bHole) PoseBellows(Dt);
    }
    else if (Stage == 2)
    {
        Meshes[1]->SetWorldTransform(FTransform(Faces, Ground, FVector::OneVector));
        PoseBellows(Dt);
        if (bFall && T > 1.0f)
        {
            // it was folded up in there
            Meshes[2]->SetVisibility(true);
            Meshes[2]->SetWorldTransform(FTransform(Faces, Ground, FVector(FMath::Lerp(0.62f, 1.f, ChoirEase(1.0f, MoodFor, T)))));
            PoseListeners(Dt);
        }
    }
    else
    {
        Meshes[2]->SetWorldTransform(FTransform(Faces, Ground, FVector::OneVector));
        PoseListeners(Dt);
    }

    // ---- where it can be hit
    const FTransform Now = Meshes[Stage - 1]->GetComponentTransform();
    if (Stage == 1)
    {
        for (int32 i = 0; i < 3; ++i) Hits[i]->SetWorldLocation(Now.TransformPosition(FVector(0.f, 0.f, 60.f + 66.f * i)));
        Hits[3]->SetWorldLocation(Now.TransformPosition(FVector(0.f, 0.f, 224.f)));
    }
    else if (Stage == 2)
    {
        const FAHChoirBody& B = Bodies[1];
        const int32 At[] = { B.I(TEXT("lung_l")), B.I(TEXT("lung_r")), B.I(TEXT("cage")), B.I(TEXT("cage_top")), B.I(TEXT("neck_C_3")) };
        for (int32 i = 0; i < 5; ++i) if (At[i] != INDEX_NONE) Hits[i]->SetWorldLocation(Now.TransformPosition(B.P[At[i]]));
    }
    else
    {
        for (int32 i = 0; i < 7; ++i) Hits[i]->SetWorldLocation(bLost[i] ? Now.TransformPosition(FVector(0.f, 0.f, 90.f)) : HeadPoint(i));
        const FAHChoirBody& B = Bodies[2];
        const int32 At[] = { B.I(TEXT("spine_02")), B.I(TEXT("spine_04")) };
        for (int32 i = 0; i < 2; ++i) if (At[i] != INDEX_NONE) Hits[7 + i]->SetWorldLocation(Now.TransformPosition(B.P[At[i]]));
    }
}

// ------------------------------------------------------------------ 1. the Vestment

void AAHChoir::PoseRobe(float Dt)
{
    FAHChoirBody& B = Bodies[0];
    const FTransform T = Meshes[0]->GetComponentTransform();
    const float Since = MoodTime();
    const AMyFPSPawn* You = Cast<AMyFPSPawn>(PlayerPawn);
    const FVector Eye = You ? T.InverseTransformPosition(You->GetPawnViewLocation()) : FVector(0.f, 300.f, 160.f), Chest = Eye - FVector(0.f, 0.f, 35.f);
    const float Far = static_cast<float>(Eye.Size2D());
    const FVector LagIn = T.InverseTransformVectorNoScale(Lag), KnockIn = T.InverseTransformVectorNoScale(Knock);
    const float Awake = Heard01, Close = 1.f - ChoirEase(120.f, 330.f, Far);
    const bool bHolds = Mood == EAHChoirMood::Holding;
    const float Un = Mood == EAHChoirMood::Unveiling ? Since / MoodFor : 0.f;

    Walk(B, RobeFeet, Dt, GetVelocity(), 5, 7.f, 5.f, false);
    B.Begin();

    // the whole of it leans after itself, and breathes
    const FVector Tip = FVector::CrossProduct(FVector::UpVector, LagIn);
    const FVector KnockTip = FVector::CrossProduct(FVector::UpVector, KnockIn);
    static const TCHAR* const Robe[] = { TEXT("robe_01"), TEXT("robe_02"), TEXT("robe_03"), TEXT("robe_04") };
    for (int32 i = 0; i < 4; ++i)
    {
        FQuat R = ChoirDeg(FVector::ForwardVector, 1.1f * ChoirDrift(Clock * 0.55f - 0.5f * i, 1.f)) * ChoirDeg(FVector::RightVector, 1.4f * ChoirDrift(Clock * 0.47f - 0.5f * i, 4.f));
        R = ChoirDeg(Tip, FMath::Min(3.f, static_cast<float>(LagIn.Size2D()) * 0.018f)) * R;
        if (!KnockTip.IsNearlyZero(0.01)) R = ChoirDeg(KnockTip, FMath::Min(5.f, static_cast<float>(KnockIn.Size2D()) * 0.40f)) * R;
        if (bHolds && i > 0) R = ChoirDeg(FVector::ForwardVector, -9.f * ChoirEase(0.f, 0.4f, Since) * (1.f - ChoirEase(1.4f, 1.8f, Since))) * R;      // over you
        B.Turn(B.I(Robe[i]), R);
    }
    if (Un > 0.f)
    {
        B.Move(0, FVector(0.f, 0.f, -26.f * ChoirEase(0.1f, 0.9f, Un)));
        for (int32 i = 1; i < 4; ++i) B.Move(B.I(Robe[i]), FVector(0.f, 0.f, -24.f * ChoirEase(0.15f, 0.95f, Un)));
    }

    // skirts drag behind
    for (int32 k = 0; k < 10; ++k)
    {
        for (int32 j = 1; j <= 3; ++j)
        {
            const int32 i = B.I(FString::Printf(TEXT("skirt_%02d_%d"), k, j));
            if (i == INDEX_NONE) continue;
            const FVector Out = FVector(B.Rest[i].X, B.Rest[i].Y, 0.f).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
            const FVector Axis = FVector::CrossProduct(FVector::UpVector, Out);
            float Lift = 2.2f * ChoirDrift(Clock * 0.9f - 0.7f * j, 1.3f * k) + 3.f * Un * j;
            FQuat R = ChoirDeg(Axis, -Lift);
            R = ChoirDeg(Tip, FMath::Min(8.f, static_cast<float>(LagIn.Size2D()) * 0.055f)) * R;
            B.Turn(i, R);
        }
    }
    for (const FAHChoirLeg& L : RobeFeet)
    {
        const FVector At = T.InverseTransformPosition(L.At) - L.Home;
        B.Move(L.C, FVector(At.X, At.Y, FMath::Clamp(static_cast<float>(At.Z), 0.f, 8.f)).GetClampedToMaxSize(18.f));
    }

    // faces come up under it, and go down again. More of them, the nearer you are
    const bool bGrip = IsGripped();
    for (int32 i = 0; i < 16; ++i)
    {
        PushFor[i] -= Dt;
        if (PushFor[i] < 0.f)
        {
            const bool bUp = PushTo[i] < 0.1f && FMath::FRand() < 0.35f + 0.5f * Close + (bGrip || bHolds ? 0.3f : 0.f);
            PushTo[i] = bUp ? FMath::FRandRange(0.55f, 1.f) : 0.f;
            PushFor[i] = bUp ? FMath::FRandRange(0.9f, 2.6f) : FMath::FRandRange(0.5f, 2.8f) * (1.f - 0.5f * Close);
        }
        Push[i] = FMath::FInterpTo(Push[i], PushTo[i], Dt, PushTo[i] > Push[i] ? 2.6f : 1.6f);
        const float Shiver = Push[i] * 0.6f * FMath::Sin(Clock * 19.f + 3.f * i);
        B.Move(B.I(FString::Printf(TEXT("face_%02d"), i + 1)), AHChoirData::FaceOut[i] * (Push[i] * 9.f + Shiver) * (1.f - Un));
    }

    // hands come out at you
    for (int32 i = 0; i < 9; ++i)
    {
        const int32 Hand = B.I(FString::Printf(TEXT("hand_%02d"), i + 1)), Arm = B.I(FString::Printf(TEXT("arm_%02d"), i + 1));
        if (Hand == INDEX_NONE) continue;
        const FVector To = Chest - AHChoirData::HandTip[i];
        const float Side = static_cast<float>(FVector::DotProduct(To.GetSafeNormal2D(), AHChoirData::HandTip[i].GetSafeNormal2D()));
        float Want = Awake * (0.25f + 0.75f * Close) * ChoirEase(-0.5f, 0.3f, Side) * (0.65f + 0.35f * ChoirDrift(Clock * 1.7f, static_cast<float>(i)));
        if (bGrip) Want = FMath::Max(Want, 0.3f + 0.7f * Clutch);
        if (bHolds) Want = 1.f;
        Reach01[i] = FMath::FInterpTo(Reach01[i], Want * (1.f - Un), Dt, bHolds ? 12.f : 3.2f);
        const FVector Go = (To.GetSafeNormal() * 0.8f + AHChoirData::HandTip[i].GetSafeNormal2D() * 0.35f) * Reach01[i];
        const FVector Idle(0.9f * ChoirDrift(Clock * 1.1f, i * 1.7f), 0.9f * ChoirDrift(Clock * 1.3f, i * 2.9f), 1.1f * ChoirDrift(Clock * 0.9f, i * 0.7f));
        B.Move(Arm, Go * 7.f);
        B.Move(Hand, Go * (Arm != INDEX_NONE ? 8.f : 12.f) + Idle);
        B.Turn(Hand, ChoirDeg(FVector(ChoirDrift(Clock * 1.9f, i * 1.1f), 0.3f, ChoirDrift(Clock * 1.5f, i * 2.1f)), 7.f * (0.3f + Reach01[i])));
    }

    // where you've got hold of it
    if (bGrip && GripBone != INDEX_NONE)
    {
        const FVector Go = T.InverseTransformVectorNoScale(PullDir);
        B.Move(GripBone, Go.GetClampedToMaxSize(15.f));
        for (const TCHAR* Name : AHChoirData::Sheets[Gripped].Bones)
        {
            const int32 i = B.I(Name);
            if (i == INDEX_NONE || i == GripBone || FString(Name).StartsWith(TEXT("robe"))) continue;
            const float Near = 1.f - ChoirEase(12.f, 55.f, static_cast<float>(FVector::Dist(B.Rest[i], GripLocal)));
            B.Move(i, Go.GetClampedToMaxSize(9.f) * Near * 0.6f);
        }
    }
    B.Solve();

    // ---- the heads. One at a time they find you
    for (int32 i = 0; i < 6; ++i)
    {
        const AHChoirData::FHead& H = AHChoirData::Vestment[i];
        const float Found = ChoirEase(i * 0.14f, i * 0.14f + 0.1f, Awake);
        const FVector Idle = B.Rest[B.I(FString(TEXT("head_")) + H.Name)] + H.Fwd * 200.f + FVector(60.f * ChoirDrift(Clock * 0.3f, i * 3.f), 30.f * ChoirDrift(Clock * 0.27f, i * 1.7f), -40.f + 45.f * ChoirDrift(Clock * 0.23f, i * 2.2f));
        const FVector At = FMath::Lerp(Idle, Eye, Found);
        // vowels: each to its own time, wider for the loud ones
        const float Open = Voices.IsValidIndex(i) ? Loud[i] : 0.f;
        float Jaw = 3.f + 11.f * Open * (0.55f + 0.45f * ChoirDrift(Clock * 1.25f, i * 1.9f));
        if (Mood == EAHChoirMood::Recoiling) Jaw = 17.f * (1.f - ChoirEase(0.6f, 1.6f, Since)) + 3.f;
        if (bHolds || Un > 0.f) Jaw = 16.f + 2.f * FMath::Sin(Clock * 23.f + i);
        Look(B, H.Name, H.Fwd, H.Up, 1, At, 42.f, 7.f * ChoirDrift(Clock * 0.4f, i * 4.1f) + (Found > 0.5f ? (i % 2 ? 11.f : -9.f) : 0.f), Jaw, 46.f, i, Dt);
        const int32 Neck = B.I(FString(TEXT("neck_")) + H.Name);
        if (Un > 0.f && Neck != INDEX_NONE)
        {
            const float Down = ChoirEase(0.05f + 0.05f * i, 0.6f + 0.05f * i, Un);
            B.Move(Neck, FVector(-B.Rest[Neck].X * 0.7f, -B.Rest[Neck].Y * 0.7f, -52.f) * Down);
        }
    }
    B.Solve();
    B.Apply();
    FaceAt = T.TransformPosition(B.P[B.I(TEXT("head_B"))] + FVector(0.f, 8.f, 0.f));

    SetGone(0, ChoirEase(0.25f, 0.92f, Un));
    for (int32 k = 0; k < 8; ++k)
    {
        if (!bOff[k] && Pieces.IsValidIndex(k) && Pieces[k]) Pieces[k]->SetScalarParameterValue(TEXT("Torn"), Torn[k]);
    }
}

// ------------------------------------------------------------------ 2. the Bellows

void AAHChoir::PoseBellows(float Dt)
{
    FAHChoirBody& B = Bodies[1];
    const FTransform T = Meshes[1]->GetComponentTransform();
    const float Since = MoodTime();
    const AMyFPSPawn* You = Cast<AMyFPSPawn>(PlayerPawn);
    const FVector Eye = You ? T.InverseTransformPosition(You->GetPawnViewLocation()) : FVector(0.f, 300.f, 160.f);
    const FVector LagIn = T.InverseTransformVectorNoScale(Lag), KnockIn = T.InverseTransformVectorNoScale(Knock);
    const bool bInside = Stage == 1, bScream = Mood == EAHChoirMood::Screaming;
    const float Fall = Mood == EAHChoirMood::Collapsing && Stage == 2 ? Since : 0.f;
    const float Emerge = bInside ? (Mood == EAHChoirMood::Unveiling ? ChoirEase(0.5f, 0.95f, Since / MoodFor) : 0.f) : 1.f;

    // on its own feet only when it's out
    if (bInside && Emerge < 0.02f)
    {
        for (FAHChoirLeg& L : BellowsLegs) { L.At = L.From = L.To = T.TransformPosition(L.Home + FVector(0.f, 0.f, 3.f * ChoirDrift(Clock * 2.f, static_cast<float>(L.C)))); L.Phase = 1.f; }
    }
    else
    {
        for (FAHChoirLeg& L : BellowsLegs) if (L.At.IsZero()) { L.At = L.From = L.To = T.TransformPosition(L.Home); L.Phase = 1.f; }
        Walk(B, BellowsLegs, Dt, GetVelocity(), 4, 17.f, 13.f, false);
    }
    B.Begin();
    const float Shake = bScream ? 1.f - 0.4f * Since / ScreamSeconds : 0.f;
    const float Breath = bInside ? 0.5f + 0.5f * FMath::Sin(Clock * 2.1f) : 0.35f + 0.35f * FMath::Sin(Clock * 1.6f);
    const float Full = FMath::Max(Fill, Fill < 0.05f && !bScream ? 0.30f * Breath : 0.f);

    const int32 Cage = B.I(TEXT("cage"));
    FVector Bob(1.8f * ChoirDrift(Clock * 0.7f, 2.f), 1.8f * ChoirDrift(Clock * 0.6f, 6.f), 1.6f * FMath::Sin(Clock * 1.6f) + 9.f * Fill - 11.f * Shake);
    Bob += FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f)) * 1.1f * Shake;
    if (Fall > 0.f)
    {
        // legs go first, then it folds
        const float Down = ChoirEase(0.1f, 0.85f, Fall);
        Bob.Z -= 58.f * Down;
    }
    B.Move(Cage, Bob + KnockIn * 0.5f);
    FQuat Lean = ChoirDeg(FVector::ForwardVector, 1.5f * ChoirDrift(Clock * 0.5f, 3.f) + 5.f * Fill - 13.f * Shake) * ChoirDeg(FVector::RightVector, 1.8f * ChoirDrift(Clock * 0.43f, 8.f));
    Lean = ChoirDeg(FVector::CrossProduct(FVector::UpVector, LagIn), FMath::Min(5.f, static_cast<float>(LagIn.Size2D()) * 0.05f)) * Lean;
    if (Flinch > 0.02f) Lean = ChoirDeg(FVector(ChoirDrift(Clock * 13.f, 1.f), ChoirDrift(Clock * 11.f, 2.f), 0.2f), 8.f * Flinch) * Lean;
    if (Fall > 0.f) Lean = ChoirDeg(FVector(0.75f, 0.4f, 0.f), -17.f * ChoirEase(0.2f, 1.1f, Fall)) * Lean;
    B.Turn(Cage, Lean);
    const float Flat = ChoirEase(0.7f, 1.5f, Fall);
    for (int32 k = 0; k < 2; ++k)
    {
        float S = FMath::Lerp(0.90f, 1.17f, FMath::Pow(Full, 0.8f)) + 0.012f * Shake * FMath::Sin(Clock * 60.f + k);
        if (bBurst[k]) S = 0.52f + 0.03f * FMath::Sin(Clock * 9.f + k);
        S = FMath::Lerp(S, 0.35f, Flat);
        const int32 Lung = B.I(k == 0 ? TEXT("lung_l") : TEXT("lung_r"));
        LungNow[k] = FMath::FInterpTo(LungNow[k], S, Dt, bBurst[k] ? 9.f : 14.f);
        B.Scale(Lung, LungNow[k]);
        B.Scale(B.I(k == 0 ? TEXT("cage_l") : TEXT("cage_r")), FMath::Lerp(1.f + 0.07f * Full * (bBurst[k] ? 0.3f : 1.f), 0.7f, Flat));
    }
    B.Scale(B.I(TEXT("cage_top")), FMath::Lerp(1.f, 0.72f, Flat));

    // five necks. They go back as it fills, and then they all come at you
    for (int32 i = 0; i < 5; ++i)
    {
        const FVector Side = FVector(1.f, 0.f, 0.f), Ahead = FVector(0.f, 1.f, 0.f);
        for (int32 j = 1; j <= 4; ++j)
        {
            const int32 Neck = B.I(FString::Printf(TEXT("neck_%s_%d"), AHChoirData::Bellows[i].Name, j));
            if (Neck == INDEX_NONE) continue;
            float Pitch = 2.6f * ChoirDrift(Clock * 0.8f - 0.5f * j, i * 2.f) + 6.5f * Fill - 9.f * Shake;
            float Roll = 3.f * ChoirDrift(Clock * 0.7f - 0.5f * j, i * 3.7f);
            if (Fall > 0.f) { Pitch -= 17.f * ChoirEase(0.15f + 0.08f * i, 0.8f + 0.08f * i, Fall); Roll += (i - 2) * 6.f * ChoirEase(0.2f, 0.9f, Fall); }
            if (bInside) { Pitch *= 0.5f; Roll *= 0.5f; }
            B.Turn(Neck, ChoirDeg(Side, Pitch) * ChoirDeg(Ahead, Roll));
        }
    }
    B.Solve();
    for (int32 i = 0; i < 5; ++i)
    {
        const AHChoirData::FHead& H = AHChoirData::Bellows[i];
        float Jaw = 3.f + 9.f * Loud[i] * (0.6f + 0.4f * ChoirDrift(Clock * 1.4f, i * 2.3f));
        if (Mood == EAHChoirMood::Inhaling) Jaw = 7.f + 8.f * Fill;
        if (bScream) Jaw = 17.f + 1.6f * FMath::Sin(Clock * 47.f + 2.f * i);
        if (Fall > 0.f) Jaw = 13.f;
        const FVector At = Fall > 0.f || bInside ? B.P[B.I(FString(TEXT("head_")) + H.Name)] + H.Fwd * 100.f - FVector(0.f, 0.f, 40.f) : Eye;
        Look(B, H.Name, H.Fwd, H.Up, 4, At, 55.f, 10.f * ChoirDrift(Clock * 0.5f, i * 2.9f), Jaw, bScream ? 160.f : 70.f, 6 + i, Dt);
    }
    B.Solve();
    Legs(B, BellowsLegs);
    B.Solve();
    B.Apply();
    if (!bInside) FaceAt = T.TransformPosition(B.P[B.I(TEXT("head_C"))] + FVector(0.f, 8.f, 0.f));
    if (Looks.IsValidIndex(1) && Looks[1]) Looks[1]->SetScalarParameterValue(TEXT("Full"), Full);
    SetGone(1, Stage == 2 ? ChoirEase(1.25f, 2.7f, Fall) : 0.f);
}

// ------------------------------------------------------------------ 3. the Listeners

void AAHChoir::PoseListeners(float Dt)
{
    FAHChoirBody& B = Bodies[2];
    const FTransform T = Meshes[2]->GetComponentTransform();
    const float Since = MoodTime(), Now = static_cast<float>(GetWorld()->GetTimeSeconds());
    const FVector Vel = GetVelocity(), VelIn = T.InverseTransformVectorNoScale(Lag), KnockIn = T.InverseTransformVectorNoScale(Knock);
    const float V = static_cast<float>(Vel.Size2D());
    const bool bRising = Stage == 2, bOver = Mood == EAHChoirMood::Finished, bHush = Mood == EAHChoirMood::Listening;
    const float Rise = bRising ? ChoirEase(1.2f, MoodFor, Since) : 1.f, Dying = bOver ? ChoirEase(0.05f, 1.5f, Since) : 0.f;

    for (FAHChoirLeg& L : ListenerLegs)
    {
        if (L.At.IsZero()) { L.At = L.From = L.To = T.TransformPosition(L.Home); L.Phase = 1.f; }
    }
    if (bOver)
    {
        // they slide out from under it
        for (int32 i = 0; i < ListenerLegs.Num(); ++i)
        {
            FAHChoirLeg& L = ListenerLegs[i];
            FVector To = T.TransformPosition(L.Home * FVector(1.14f, 1.14f, 1.f));
            To.Z = FloorZ + 5.f;
            L.At = FMath::VInterpTo(L.At, To, Dt, 1.6f + 0.3f * i);
            L.Phase = 1.f;
        }
    }
    else
    {
        Walk(B, ListenerLegs, Dt, Vel, V > 300.f ? 4 : 3, FMath::GetMappedRangeValueClamped(FVector2f(0.f, 600.f), FVector2f(20.f, 46.f), V), 17.f, true);
    }

    // how high it carries itself: up on its fingers to listen, flat out when it runs
    float HighTo = bHush ? 7.f : Mood == EAHChoirMood::Feeling ? -13.f : -FMath::GetMappedRangeValueClamped(FVector2f(100.f, 600.f), FVector2f(2.f, 25.f), V);
    if (Mood == EAHChoirMood::Reeling) HighTo = IsGripped() ? -9.f : 3.f;
    if (bRising) HighTo = FMath::Lerp(-55.f, 0.f, Rise);
    if (bOver) HighTo = -78.f;
    High = bRising ? HighTo : FMath::FInterpTo(High, HighTo, Dt, bOver ? 3.2f : 5.f);
    B.Begin();
    const float Still = bHush ? 0.25f : 1.f, Alive = 1.f - Dying;
    const float Stride = FMath::GetMappedRangeValueClamped(FVector2f(40.f, 500.f), FVector2f(0.f, 1.f), V);
    B.Move(B.I(TEXT("body")), FVector(1.6f * ChoirDrift(Clock * 0.6f, 1.f) * Still, 0.f, High + 1.3f * FMath::Sin(Clock * 1.5f) * Still * Alive + 4.f * Stride * FMath::Sin(Clock * 21.f)) + KnockIn * 0.8f);
    FQuat Lean = ChoirDeg(FVector::RightVector, 2.5f * ChoirDrift(Clock * 0.5f, 5.f) * Still * Alive + 5.f * Stride * FMath::Sin(Clock * 10.5f) + 9.f * Dying) * ChoirDeg(FVector::ForwardVector, 2.f * ChoirDrift(Clock * 0.45f, 2.f) * Still * Alive - 4.f * Stride);
    if (Flinch > 0.02f) Lean = ChoirDeg(FVector(ChoirDrift(Clock * 14.f, 3.f), ChoirDrift(Clock * 12.f, 5.f), 0.3f), 9.f * Flinch * Alive) * Lean;
    B.Turn(B.I(TEXT("body")), Lean);
    // the spine works like something that shouldn't have one that long
    for (int32 i = 1; i <= 5; ++i)
    {
        const float Wave = (1.8f + 3.2f * Stride) * FMath::Sin(Clock * FMath::Lerp(1.2f, 10.5f, Stride) - 0.8f * i) * Still * Alive;
        B.Turn(B.I(FString::Printf(TEXT("spine_%02d"), i)), ChoirDeg(FVector::UpVector, Wave) * ChoirDeg(FVector::ForwardVector, i >= 4 ? (bHush ? 5.f : -3.f * Stride) - 5.f * Dying : 0.f));
    }

    // ---- necks
    const FVector EarTo = T.InverseTransformPosition(HeardAt + FVector(0.f, 0.f, 60.f));
    const bool bKnows = Now - HeardTime < 5.f || Mood == EAHChoirMood::Hunting;
    for (int32 i = 0; i < 7; ++i)
    {
        const AHChoirData::FHead& H = AHChoirData::Listeners[i];
        const float Limp = bLost[i] ? ChoirEase(0.f, 0.7f, Now - LostAt[i]) : Dying;
        for (int32 j = 1; j <= 3; ++j)
        {
            const int32 Neck = B.I(FString::Printf(TEXT("neck_%s_%d"), H.Name, j));
            if (Neck == INDEX_NONE) continue;
            float Pitch = 7.f * ChoirDrift(Clock * 0.9f - 0.6f * j, i * 2.1f) * Still * Alive + (bHush ? 5.f : 0.f) + 4.f * Stride * FMath::Sin(Clock * 10.5f - 0.7f * j + i);
            float Aside = 9.f * ChoirDrift(Clock * 0.8f - 0.6f * j, i * 3.3f) * Still * Alive;
            if (bLost[i])
            {
                // what's left of it hangs, and jerks
                const float Jerk = FMath::Max(0.f, 1.f - (Now - LostAt[i]) / 2.5f) * FMath::Sin(Clock * 31.f + i);
                Pitch = -24.f * Limp + 13.f * Jerk + 3.f * ChoirDrift(Clock * 1.3f, static_cast<float>(i));
                Aside = 9.f * Jerk;
            }
            Pitch -= 9.f * Dying;
            B.Turn(Neck, ChoirDeg(FVector::UpVector, Aside) * ChoirDeg(FVector::ForwardVector, Pitch));
        }
        if (bLost[i])
        {
            B.Scale(B.I(FString(TEXT("head_")) + H.Name), 0.02f);
            B.Scale(B.I(FString(TEXT("jaw_")) + H.Name), 0.02f);
        }
        if (IsGripped() && Gripped == i && Stage == 3)
        {
            const FVector Go = T.InverseTransformVectorNoScale(PullDir).GetClampedToMaxSize(52.f);
            for (int32 j = 2; j <= 3; ++j) B.Move(B.I(FString::Printf(TEXT("neck_%s_%d"), H.Name, j)), Go * 0.30f);
            B.Move(GripBone != INDEX_NONE ? GripBone : B.I(FString(TEXT("head_")) + H.Name), Go * 0.4f);
        }
    }
    B.Solve();
    for (int32 i = 0; i < 7; ++i)
    {
        if (bLost[i]) continue;
        const AHChoirData::FHead& H = AHChoirData::Listeners[i];
        const FVector At0 = B.P[B.I(FString(TEXT("head_")) + H.Name)];
        // an ear at it, not a face
        FVector At = At0 + H.Fwd * 100.f + FVector(90.f * ChoirDrift(Clock * 0.5f, i * 3.f), 0.f, 50.f * ChoirDrift(Clock * 0.43f, i * 5.f));
        float Tilt = 14.f * ChoirDrift(Clock * 0.5f, i * 1.9f);
        if (bKnows && !bOver)
        {
            At = EarTo;
            Tilt = bHush ? (i % 2 ? 34.f : -34.f) : Tilt * 0.6f;
        }
        const float Snap = Mood == EAHChoirMood::Hunting ? 0.f : FMath::Pow(FMath::Max(0.f, FMath::Sin(Clock * 0.7f + i * 2.4f)), 12.f);
        float Jaw = 2.f + 11.f * Loud[i] * (0.6f + 0.4f * ChoirDrift(Clock * 1.6f, i * 2.7f));
        if (Mood == EAHChoirMood::Hunting) Jaw = 11.f + 3.f * FMath::Sin(Clock * 13.f + i);
        if (Mood == EAHChoirMood::Reeling || Now - StruckAt < 0.5f) Jaw = 15.f;
        if (bHush) Jaw = 1.f;
        if (bOver) Jaw = 9.f;
        Look(B, H.Name, H.Fwd, H.Up, 3, At, 62.f, Tilt + 25.f * Snap * Still, Jaw, bKnows ? 210.f : 80.f, 11 + i, Dt);
    }
    B.Solve();
    Legs(B, ListenerLegs);
    B.Solve();
    B.Apply();
    const int32 Front = B.I(TEXT("spine_05"));
    FaceAt = T.TransformPosition(B.P[Front] + FVector(0.f, 25.f, 0.f));
    SetGone(2, bRising ? 1.f - ChoirEase(1.05f, 2.3f, Since) : 0.f);
}

// ------------------------------------------------------------------ a sheet of it

AAHChoirSkin::AAHChoirSkin()
{
    PrimaryActorTick.bCanEverTick = true;
    Mesh = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Mesh"));
    RootComponent = Mesh;
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetBoundsScale(2.f);
}

bool AAHChoirSkin::Take(int32 Which, const FAHChoirBody& From, const FTransform& Where, const FVector& Going)
{
    const FString Name = FString::Printf(TEXT("SKM_AH_ChoirSkin_%d"), Which);
    if (!Body.Load(Mesh, *(ChoirPath + Name + TEXT(".") + Name)))
    {
        return false;
    }
    if (UMaterialInstanceDynamic* Look = Mesh->CreateDynamicMaterialInstance(0)) Look->SetScalarParameterValue(TEXT("Torn"), 1.f);
    const AHChoirData::FSheet& Sheet = AHChoirData::Sheets[Which];
    const FVector Out = Sheet.Middle.GetSafeNormal2D();
    for (const TCHAR* Bone : Sheet.Bones)
    {
        FPoint Pt;
        Pt.Bone = Body.I(Bone);
        const int32 Its = From.I(Bone);
        if (Pt.Bone == INDEX_NONE || Its == INDEX_NONE) continue;
        Pt.Rest = Body.Rest[Pt.Bone];
        // the big bones run up the middle of it: the sheet's out here
        if (FString(Bone).StartsWith(TEXT("robe"))) Pt.Rest += Out * 42.f;
        Pt.Q = Where.GetRotation() * From.Q[Its];
        Pt.At = Where.TransformPosition(From.P[Its] + From.Q[Its].RotateVector(Pt.Rest - From.Rest[Its]));
        Pt.Was = Pt.At - Going / 60.f;
        Points.Add(Pt);
    }
    if (Points.Num() < 3)
    {
        return false;
    }
    for (int32 i = 0; i < Points.Num(); ++i)
    {
        TArray<int32> Order;
        for (int32 k = 0; k < Points.Num(); ++k) if (k != i) Order.Add(k);
        Order.Sort([&](int32 A, int32 B) { return FVector::DistSquared(Points[A].Rest, Points[i].Rest) < FVector::DistSquared(Points[B].Rest, Points[i].Rest); });
        Order.SetNum(FMath::Min(5, Order.Num()));
        Points[i].Near = Order;
    }
    Follows.Init(0, Body.Rest.Num());
    for (int32 b = 0; b < Body.Rest.Num(); ++b)
    {
        float Best = 1.e12f;
        for (int32 i = 0; i < Points.Num(); ++i)
        {
            const float D = static_cast<float>(FVector::DistSquared(Points[i].Rest, Body.Rest[b])) - (Points[i].Bone == b ? 1.e9f : 0.f);
            if (D < Best) { Best = D; Follows[b] = i; }
        }
    }
    FHitResult Hit;
    const FVector Mid = Where.TransformPosition(Sheet.Middle);
    Floor = GetWorld()->LineTraceSingleByObjectType(Hit, Mid, Mid - FVector(0.f, 0.f, 400.f), FCollisionObjectQueryParams(ECC_WorldStatic)) ? static_cast<float>(Hit.ImpactPoint.Z) : static_cast<float>(Where.GetLocation().Z);
    return true;
}

void AAHChoirSkin::Hold(const FVector& L, const FVector& R)
{
    if (!bHeld)
    {
        // by whichever bits are nearest
        for (int32 h = 0; h < 2; ++h)
        {
            float Best = 1.e12f;
            for (int32 i = 0; i < Points.Num(); ++i)
            {
                const float D = static_cast<float>(FVector::DistSquared(Points[i].At, h == 0 ? L : R));
                if (D < Best && !(h == 1 && Pins[0] == i)) { Best = D; Pins[h] = i; }
            }
        }
    }
    bHeld = true;
    Hands[0] = L;
    Hands[1] = R;
    Still = 0.f;
}

void AAHChoirSkin::Drop(const FVector& Vel)
{
    bHeld = false;
    for (FPoint& Pt : Points) Pt.Was = Pt.At - Vel / 60.f;
}

void AAHChoirSkin::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (Points.Num() == 0 || DeltaTime <= 0.f)
    {
        return;
    }
    Age += DeltaTime;
    const int32 Steps = FMath::Clamp(FMath::RoundToInt(FMath::Min(DeltaTime, 0.05f) * 120.f), 1, 5);
    const float Dt = FMath::Min(DeltaTime, 0.05f) / Steps;
    float Moved = 0.f;
    bool bDown = false;
    for (int32 s = 0; s < Steps; ++s)
    {
        for (FPoint& Pt : Points)
        {
            const FVector Go = (Pt.At - Pt.Was) * 0.985f;
            Pt.Was = Pt.At;
            Pt.At += Go.GetClampedToMaxSize(9.f) + FVector(0.f, 0.f, -900.f * Dt * Dt);
            Moved += static_cast<float>(Go.Size());
        }
        for (int32 Pass = 0; Pass < 4; ++Pass)
        {
            if (bHeld)
            {
                for (int32 h = 0; h < 2; ++h) if (Points.IsValidIndex(Pins[h])) Points[Pins[h]].At = FMath::Lerp(Points[Pins[h]].At, Hands[h] - FVector(0.f, 0.f, 6.f), 0.5f);
            }
            for (int32 i = 0; i < Points.Num(); ++i)
            {
                for (const int32 k : Points[i].Near)
                {
                    // it folds up easily and doesn't stretch
                    const float Long = static_cast<float>(FVector::Dist(Points[i].Rest, Points[k].Rest));
                    FVector D = Points[k].At - Points[i].At;
                    const float Is = FMath::Max(static_cast<float>(D.Size()), 0.01f), Want = FMath::Clamp(Is, Long * 0.55f, Long * 1.03f);
                    D *= 0.5f * 0.7f * (Is - Want) / Is;
                    Points[i].At += D;
                    Points[k].At -= D;
                }
            }
            for (int32 i = 0; i < Points.Num(); ++i)
            {
                FPoint& Pt = Points[i];
                const float Low = Floor + 2.5f + 1.7f * (i % 4);
                if (Pt.At.Z < Low)
                {
                    bDown = true;
                    Pt.At.Z = Low;
                    Pt.Was = FMath::Lerp(Pt.Was, FVector(Pt.At.X, Pt.At.Y, Low), 0.35f);
                }
            }
        }
    }
    if (bDown && !bLanded)
    {
        bLanded = true;
        AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, FVector(Points[0].At.X, Points[0].At.Y, Floor), 0.7f, 1800.f);
    }

    // which way up each bit of it is: whatever turn best takes its neighbours from where they were to where they are
    FVector Mid = FVector::ZeroVector;
    for (const FPoint& Pt : Points) Mid += Pt.At / Points.Num();
    for (FPoint& Pt : Points)
    {
        FVector A[3] = { FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector };
        for (const int32 k : Pt.Near)
        {
            const FVector R = Points[k].Rest - Pt.Rest, D = Points[k].At - Pt.At;
            A[0] += D * R.X;
            A[1] += D * R.Y;
            A[2] += D * R.Z;
        }
        for (int32 Turnings = 0; Turnings < 5; ++Turnings)
        {
            const FVector X = Pt.Q.GetAxisX(), Y = Pt.Q.GetAxisY(), Z = Pt.Q.GetAxisZ();
            const FVector W = (FVector::CrossProduct(X, A[0]) + FVector::CrossProduct(Y, A[1]) + FVector::CrossProduct(Z, A[2]))
                / (FMath::Abs(FVector::DotProduct(X, A[0]) + FVector::DotProduct(Y, A[1]) + FVector::DotProduct(Z, A[2])) + 1.0);
            const double Angle = W.Size();
            if (Angle < 1.e-4) break;
            Pt.Q = (FQuat(W / Angle, FMath::Min(Angle, 0.6)) * Pt.Q).GetNormalized();
        }
    }
    SetActorLocationAndRotation(Mid, FQuat::Identity);
    for (int32 b = 0; b < Body.Rest.Num(); ++b)
    {
        const FPoint& Pt = Points[Follows[b]];
        Body.Q[b] = Pt.Q;
        Body.P[b] = Pt.At + Pt.Q.RotateVector(Body.Rest[b] - Pt.Rest) - Mid;
    }
    Body.Apply();
    Still = Moved / Steps / Points.Num() < 0.05f && bLanded && !bHeld ? Still + DeltaTime : 0.f;
    if (Still > 1.2f || (Age > 14.f && !bHeld))
    {
        SetActorTickEnabled(false);
    }
}

// ------------------------------------------------------------------ a head

AAHChoirHead::AAHChoirHead()
{
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    RootComponent = Mesh;
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetCollisionProfileName(TEXT("PhysicsActor"));
    Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetNotifyRigidBodyCollision(true);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->OnComponentHit.AddDynamic(this, &AAHChoirHead::OnHit);
}

bool AAHChoirHead::Take(int32 Which)
{
    const FString Name = FString(TEXT("SM_AH_ChoirHead_")) + AHChoirData::Listeners[FMath::Clamp(Which, 0, 6)].Name;
    UStaticMesh* Made = LoadObject<UStaticMesh>(nullptr, *(ChoirPath + Name + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
    if (!Made)
    {
        return false;
    }
    Mesh->SetStaticMesh(Made);
    return true;
}

void AAHChoirHead::Hold(const FVector& At, const FQuat& Turned)
{
    SetActorLocationAndRotation(At, Turned);
}

void AAHChoirHead::Throw(const FVector& Vel, AActor* By)
{
    Thrower = By;
    Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Mesh->SetSimulatePhysics(true);
    Mesh->SetMassOverrideInKg(NAME_None, 4.6f, true);
    Mesh->SetLinearDamping(0.1f);
    Mesh->SetAngularDamping(1.2f);
    Mesh->SetPhysicsLinearVelocity(Vel);
    Mesh->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * 260.f);
}

void AAHChoirHead::OnHit(UPrimitiveComponent* Comp, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit)
{
    const float Now = static_cast<float>(GetWorld()->GetTimeSeconds()), Hard = static_cast<float>(Impulse.Size()) / 4.6f;
    if (Hard < 90.f || Now - LastNoise < 0.18f || Noises > 5)
    {
        return;
    }
    LastNoise = Now;
    ++Noises;
    AHRealism::PlayFlesh(this, AHRealism::EFlesh::Hit, Hit.ImpactPoint, FMath::Clamp(Hard / 600.f, 0.25f, 1.f), 2200.f);
    AEnemy::ReportNoise(this, Hit.ImpactPoint, FMath::Clamp(Hard * 3.2f, 300.f, 1700.f), Thrower.Get());        // they'll go for their own
}
