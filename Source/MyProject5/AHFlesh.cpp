// AHFlesh.cpp

#include "AHFlesh.h"
#include "AHLimbs.h"
#include "Components/SkinnedMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"

namespace
{
    constexpr int32 FleshAround = AHFleshAround;
    const TCHAR* const LimbBones[4][3] = {
        { TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l") }, { TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r") },
        { TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l") }, { TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r") } };

    float FleshEase(float A, float B, float X)
    {
        const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f);
        return T * T * (3.f - 2.f * T);
    }
    float FleshRough(const FVector& P, float Scale, int32 Seed)
    {
        return static_cast<float>(FMath::PerlinNoise3D(P * Scale + FVector(Seed * 3.17f, Seed * 1.31f, Seed * 7.77f)));
    }
}

// ------------------------------------------------------------------ the body as triangles

EAHRegion FAHFlesh::RegionOf(const FVector& P)
{
    // the same lines as cutaway() in Tools/body_parts_ue59.py
    const double Side = FMath::Abs(P.X);
    if (Side > FMath::Clamp(9.5 + (136. - P.Z) * 0.764, 15.5, 36.) && P.Z > 70.)
    {
        return P.X > 0. ? EAHRegion::ArmL : EAHRegion::ArmR;
    }
    if (P.Z < 93.)
    {
        return P.X > 0. ? EAHRegion::LegL : EAHRegion::LegR;
    }
    return EAHRegion::Trunk;
}

EAHRegion FAHFlesh::RegionOfBone(FName Bone)
{
    const FString B = Bone.ToString();
    const bool bLeft = B.Contains(TEXT("_l"));
    for (const TCHAR* K : { TEXT("upperarm"), TEXT("lowerarm"), TEXT("hand"), TEXT("wrist"), TEXT("thumb"), TEXT("index"), TEXT("middle"), TEXT("ring_"), TEXT("pinky") })
    {
        if (B.StartsWith(K)) return bLeft ? EAHRegion::ArmL : EAHRegion::ArmR;
    }
    for (const TCHAR* K : { TEXT("thigh"), TEXT("calf"), TEXT("foot"), TEXT("ball"), TEXT("ankle"), TEXT("bigtoe") })
    {
        if (B.StartsWith(K)) return bLeft ? EAHRegion::LegL : EAHRegion::LegR;
    }
    if (B == TEXT("head")) return EAHRegion::Head;
    return B.StartsWith(TEXT("neck_")) ? EAHRegion::Neck : EAHRegion::Trunk;
}

namespace { TUniquePtr<FAHFlesh> TheFlesh; }

int32 FAHFlesh::Take(const FSkeletalMeshLODRenderData& Lod, const FSkelMeshRenderSection& Section, uint32 Vertex, const TArray<int32>& ToOurs)
{
    if (const int32* Has = Taken.Find(Vertex)) return *Has;
    FVert V;
    V.P = Lod.StaticVertexBuffers.PositionVertexBuffer.VertexPosition(Vertex);
    for (int32 k = 0; k < 6; ++k) { V.B[k] = 0; V.W[k] = 0.f; }
    // the six with the most say in where this bit of skin goes
    const FSkinWeightVertexBuffer* Skin = Lod.GetSkinWeightVertexBuffer();
    float Sum = 0.f;
    for (uint32 k = 0; k < Skin->GetMaxBoneInfluences(); ++k)
    {
        const float W = static_cast<float>(Skin->GetBoneWeight(Vertex, k));
        const int32 In = static_cast<int32>(Skin->GetBoneIndex(Vertex, k));
        const int32 Theirs = Section.BoneMap.IsValidIndex(In) ? Section.BoneMap[In] : 0;
        const int16 Bone = static_cast<int16>(ToOurs.IsValidIndex(Theirs) ? ToOurs[Theirs] : 0);
        if (W <= 0.f) continue;
        int32 At = 5;
        for (int32 j = 0; j < 6; ++j) if (V.W[j] > 0.f && V.B[j] == Bone) { At = j; break; }
        if (V.W[At] > 0.f && V.B[At] == Bone) { V.W[At] += W; }
        else if (W > V.W[5]) { V.W[5] = W; V.B[5] = Bone; At = 5; }
        else continue;
        for (; At > 0 && V.W[At] > V.W[At - 1]; --At) { Swap(V.W[At], V.W[At - 1]); Swap(V.B[At], V.B[At - 1]); }
    }
    for (int32 k = 0; k < 6; ++k) Sum += V.W[k];
    for (int32 k = 0; k < 6; ++k) V.W[k] /= FMath::Max(Sum, 1.f);
    const int32 New = Verts.Add(V);
    Taken.Add(Vertex, New);
    return New;
}

const FAHFlesh* FAHFlesh::Get()
{
    static bool bTried = false;
    if (!bTried && AHLimbs::Parts())
    {
        bTried = true;
        TUniquePtr<FAHFlesh> New = MakeUnique<FAHFlesh>();
        if (New->Read())
        {
            TheFlesh = MoveTemp(New);
        }
    }
    return TheFlesh.Get();
}

bool FAHFlesh::HasNeck(const USkinnedMeshComponent* Head)
{
    if (!Get()) return false;
    if (TheFlesh->Tris[5].Num() == 0 && Head)
    {
        TheFlesh->ReadNeck(Cast<USkeletalMesh>(Head->GetSkinnedAsset()));
    }
    return TheFlesh->Tris[5].Num() > 100;
}

void FAHFlesh::ReadNeck(const USkeletalMesh* Head)
{
    const FSkeletalMeshRenderData* Data = Head ? Head->GetResourceForRendering() : nullptr;
    if (!Data || Data->LODRenderData.Num() == 0) return;
    const FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
    const FPositionVertexBuffer& Pos = Lod.StaticVertexBuffers.PositionVertexBuffer;
    if (Pos.GetNumVertices() == 0 || !Pos.GetVertexData() || !Lod.MultiSizeIndexContainer.IsIndexBufferValid()) return;
    TArray<uint32> Index;
    Lod.MultiSizeIndexContainer.GetIndexBuffer(Index);
    if (!Lod.GetSkinWeightVertexBuffer() || !Lod.GetSkinWeightVertexBuffer()->GetDataVertexBuffer()) return;
    // the face has hundreds of bones the body hasn't: those go with the one they hang from
    const FReferenceSkeleton& Ref = Head->GetRefSkeleton();
    TArray<int32> ToOurs;
    for (int32 i = 0; i < Ref.GetNum(); ++i)
    {
        int32 Same = INDEX_NONE;
        for (int32 Up = i; Up != INDEX_NONE && Same == INDEX_NONE; Up = Ref.GetParentIndex(Up)) Same = BoneNames.Find(Ref.GetBoneName(Up));
        ToOurs.Add(FMath::Max(Same, 0));
    }
    const FVector Low = Joint[4][0], High = Joint[4][2];
    Taken.Reset();
    const int32 First = Verts.Num();
    TSet<int32> HeadVerts;
    const FSkelMeshRenderSection* Most = nullptr;
    for (const FSkelMeshRenderSection& S : Lod.RenderSections)
    {
        if (!Most || S.NumTriangles > Most->NumTriangles) Most = &S;
    }
    for (const FSkelMeshRenderSection& S : Lod.RenderSections)
    {
        // (eyes, teeth and lashes are in there as well)
        const bool bSkin = &S == Most;
        for (uint32 i = S.BaseIndex; i + 2 < S.BaseIndex + S.NumTriangles * 3; i += 3)
        {
            const FVector P(Pos.VertexPosition(Index[i]));
            if (bSkin && P.Z > High.Z - 2.)
            {
                FTri T;
                for (int32 k = 0; k < 3; ++k) T.V[k] = Take(Lod, S, Index[i + k], ToOurs);
                T.A = Verts[T.V[0]].P;
                T.B = Verts[T.V[1]].P;
                T.C = Verts[T.V[2]].P;
                Tris[6].Add(T);
                HeadVerts.Add(T.V[0]);
                HeadVerts.Add(T.V[1]);
                HeadVerts.Add(T.V[2]);
            }
            if (P.Z < Low.Z - 5. || P.Z > High.Z + 5. || FVector::Dist2D(P, FMath::ClosestPointOnSegment(P, Low, High)) > 10.5) continue;
            FTri T;
            for (int32 k = 0; k < 3; ++k) T.V[k] = Take(Lod, S, Index[i + k], ToOurs);
            T.A = Verts[T.V[0]].P;
            T.B = Verts[T.V[1]].P;
            T.C = Verts[T.V[2]].P;
            Tris[5].Add(T);
        }
    }
    for (int32 i = First; i < Verts.Num(); ++i) Mine[5].Add(i);
    Mine[6] = HeadVerts.Array();
    Taken.Empty();
    UE_LOG(LogTemp, Log, TEXT("[Flesh] neck: %d triangles, head: %d, from %s"), Tris[5].Num(), Tris[6].Num(), *Head->GetName());
}

bool FAHFlesh::Read()
{
    const USkeletalMesh* Mesh = AHLimbs::Parts();
    const FSkeletalMeshRenderData* Data = Mesh ? Mesh->GetResourceForRendering() : nullptr;
    if (!Data || Data->LODRenderData.Num() == 0)
    {
        return false;
    }
    const FSkeletalMeshLODRenderData& Lod = Data->LODRenderData[0];
    const FPositionVertexBuffer& Pos = Lod.StaticVertexBuffers.PositionVertexBuffer;
    const FSkinWeightVertexBuffer* Skin = Lod.GetSkinWeightVertexBuffer();
    if (Pos.GetNumVertices() == 0 || !Pos.GetVertexData() || !Lod.MultiSizeIndexContainer.IsIndexBufferValid() || !Skin || !Skin->GetDataVertexBuffer())
    {
        UE_LOG(LogTemp, Warning, TEXT("[Flesh] can't read the body's triangles: cuts are only painted on"));
        return false;
    }
    TArray<uint32> Index;
    Lod.MultiSizeIndexContainer.GetIndexBuffer(Index);
    const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
    TArray<int32> ToOurs;
    for (int32 i = 0; i < Ref.GetNum(); ++i)
    {
        BoneNames.Add(Ref.GetBoneName(i));
        ToOurs.Add(i);
        Undo.Add(FMatrix44f(Mesh->GetComposedRefPoseMatrix(BoneNames.Last()).Inverse()));
    }
    const TArray<FSkeletalMaterial>& Slots = Mesh->GetMaterials();
    int32 Count = 0;
    for (const FSkelMeshRenderSection& S : Lod.RenderSections)
    {
        if (!Slots.IsValidIndex(S.MaterialIndex) || !Slots[S.MaterialIndex].MaterialSlotName.ToString().StartsWith(TEXT("skin_")))
        {
            continue;
        }
        for (uint32 t = 0; t < S.NumTriangles; ++t)
        {
            FTri T;
            for (int32 k = 0; k < 3; ++k) T.V[k] = Take(Lod, S, Index[S.BaseIndex + t * 3 + k], ToOurs);
            T.A = Verts[T.V[0]].P;
            T.B = Verts[T.V[1]].P;
            T.C = Verts[T.V[2]].P;
            Tris[static_cast<int32>(RegionOf(FVector((T.A + T.B + T.C) / 3.f)))].Add(T);
            ++Count;
        }
    }
    Taken.Empty();
    for (int32 R = 0; R < 5; ++R)
    {
        TBitArray<> Has(false, Verts.Num());
        for (const FTri& T : Tris[R])
        {
            for (const int32 V : T.V)
            {
                if (!Has[V]) { Has[V] = true; Mine[R].Add(V); }
            }
        }
    }
    for (int32 L = 0; L < 4; ++L)
    {
        for (int32 k = 0; k < 3; ++k)
        {
            Joint[L][k] = FVector(Mesh->GetComposedRefPoseMatrix(FName(LimbBones[L][k])).GetOrigin());
        }
    }
    static const TCHAR* const NeckBones[3] = { TEXT("neck_01"), TEXT("neck_02"), TEXT("head") };
    for (int32 k = 0; k < 3; ++k)
    {
        Joint[4][k] = FVector(Mesh->GetComposedRefPoseMatrix(FName(NeckBones[k])).GetOrigin());
    }
    UE_LOG(LogTemp, Log, TEXT("[Flesh] %d triangles: arms %d %d, legs %d %d, trunk %d"), Count, Tris[0].Num(), Tris[1].Num(), Tris[2].Num(), Tris[3].Num(), Tris[4].Num());
    return Count > 1000;
}

TArray<FAHFlesh::FTri> FAHFlesh::Around(EAHRegion Region, const FVector& Where, float Radius) const
{
    const FVector3f P(Where);
    TArray<FTri> Out;
    for (const FTri& T : Tris[static_cast<int32>(Region)])
    {
        if ((T.A - P).SizeSquared() < Radius * Radius) Out.Add(T);
    }
    return Out;
}

bool FAHFlesh::Ray(const FVector& From, const FVector& Dir, float Length, EAHRegion Region, FSpot& Out, bool bBack) const
{
    return Ray(Tris[static_cast<int32>(Region)], From, Dir, Length, Out, bBack);
}

bool FAHFlesh::Ray(const TArray<FTri>& In, const FVector& From, const FVector& Dir, float Length, FSpot& Out, bool bBack, int32* OutIndex) const
{
    const FVector3f O(From), D(Dir);
    float Best = Length;
    const FTri* Hit = nullptr;
    for (const FTri& T : In)
    {
        const FVector3f E1 = T.B - T.A, E2 = T.C - T.A, H = FVector3f::CrossProduct(D, E2);
        const float Det = FVector3f::DotProduct(E1, H);
        if (FMath::Abs(Det) < 1.e-7f) continue;
        const float Inv = 1.f / Det;
        const FVector3f S = O - T.A;
        const float U = Inv * FVector3f::DotProduct(S, H);
        if (U < 0.f || U > 1.f) continue;
        const FVector3f Q = FVector3f::CrossProduct(S, E1);
        const float V = Inv * FVector3f::DotProduct(D, Q);
        if (V < 0.f || U + V > 1.f) continue;
        const float R = Inv * FVector3f::DotProduct(E2, Q);
        if (R > 0.f && R < Best)
        {
            Best = R;
            Hit = &T;
        }
    }
    if (!Hit)
    {
        return false;
    }
    if (OutIndex) *OutIndex = UE_PTRDIFF_TO_INT32(Hit - In.GetData());
    Out.P = From + Dir * Best;
    Out.N = FVector(FVector3f::CrossProduct(Hit->B - Hit->A, Hit->C - Hit->A)).GetSafeNormal(UE_SMALL_NUMBER, -Dir);
    if ((FVector::DotProduct(Out.N, Dir) > 0.) != bBack)
    {
        Out.N = -Out.N;
    }
    Out.Bone = BoneNames[Verts[Hit->V[0]].B[0]];
    return true;
}

bool FAHFlesh::Outline(const FAHCut& Cut, EAHRegion Region, const FVector& Near, FVector& Middle, FVector& X, FVector& Y, TArray<float>& Radius, FName& Bone) const
{
    if (Region == EAHRegion::Trunk)
    {
        return false;
    }
    struct FLine { FVector A, B; };
    TArray<FLine> Lines;
    TMap<int32, int32> Votes;
    FVector Sum = FVector::ZeroVector;
    double Long = 0.;
    for (const FTri& T : Tris[static_cast<int32>(Region)])
    {
        const FVector P[3] = { FVector(T.A), FVector(T.B), FVector(T.C) };
        if (FVector::DistSquared(P[0], Near) > 900.) continue;      // a slanting plane goes on into the other leg
        const double S[3] = { FVector::DotProduct(P[0], Cut.N) - Cut.D, FVector::DotProduct(P[1], Cut.N) - Cut.D, FVector::DotProduct(P[2], Cut.N) - Cut.D };
        FVector E[2];
        int32 n = 0;
        for (int32 k = 0; k < 3 && n < 2; ++k)
        {
            const int32 j = (k + 1) % 3;
            if ((S[k] < 0.) != (S[j] < 0.))
            {
                E[n++] = FMath::Lerp(P[k], P[j], S[k] / (S[k] - S[j]));
            }
        }
        if (n == 2)
        {
            const double L = FVector::Dist(E[0], E[1]);
            Lines.Add({ E[0], E[1] });
            Sum += (E[0] + E[1]) * 0.5 * L;
            Long += L;
            ++Votes.FindOrAdd(Verts[T.V[0]].B[0]);
        }
    }
    if (Lines.Num() < 8 || Long < 4.)
    {
        return false;
    }
    Middle = Sum / Long;
    X = FVector::VectorPlaneProject(FMath::Abs(Cut.N.X) < 0.8 ? FVector::ForwardVector : FVector::UpVector, Cut.N).GetSafeNormal();
    Y = FVector::CrossProduct(Cut.N, X).GetSafeNormal();
    Radius.Init(0.f, FleshAround);
    const float Step = 2.f * UE_PI / FleshAround;
    for (const FLine& L : Lines)
    {
        const FVector2D A(FVector::DotProduct(L.A - Middle, X), FVector::DotProduct(L.A - Middle, Y)), B(FVector::DotProduct(L.B - Middle, X), FVector::DotProduct(L.B - Middle, Y));
        // every direction this bit of the outline covers
        const float a0 = static_cast<float>(FMath::Atan2(A.Y, A.X));
        const float Sweep = FMath::FindDeltaAngleRadians(a0, static_cast<float>(FMath::Atan2(B.Y, B.X)));
        const int32 n = FMath::CeilToInt(FMath::Abs(Sweep) / Step * 2.f) + 1;
        for (int32 k = 0; k <= n; ++k)
        {
            const FVector2D Q = FMath::Lerp(A, B, static_cast<double>(k) / n);
            const int32 i = ((FMath::RoundToInt(static_cast<float>(FMath::Atan2(Q.Y, Q.X)) / Step) % FleshAround) + FleshAround) % FleshAround;
            Radius[i] = FMath::Max(Radius[i], static_cast<float>(Q.Size()));
        }
    }
    // the odd gap: from its neighbours
    for (int32 Pass = 0; Pass < FleshAround; ++Pass)
    {
        bool bGap = false;
        for (int32 i = 0; i < FleshAround; ++i)
        {
            if (Radius[i] <= 0.f)
            {
                const float a = Radius[(i + 1) % FleshAround], b = Radius[(i + FleshAround - 1) % FleshAround];
                Radius[i] = a > 0.f && b > 0.f ? (a + b) * 0.5f : FMath::Max(a, b);
                bGap |= Radius[i] <= 0.f;
            }
        }
        if (!bGap) break;
    }
    int32 Most = 0;
    for (const TPair<int32, int32>& V : Votes)
    {
        if (V.Value > Most && BoneNames.IsValidIndex(V.Key))
        {
            Most = V.Value;
            Bone = BoneNames[V.Key];
        }
    }
    if (Region == EAHRegion::Neck)
    {
        Bone = AlongLimb(Region, Middle) < 1.f ? TEXT("neck_01") : TEXT("neck_02");
    }
    return true;
}

float FAHFlesh::AlongLimb(EAHRegion Region, const FVector& P) const
{
    if (Region == EAHRegion::Trunk) return -1.f;
    const FVector* J = Joint[JointsOf(Region)];
    const FVector A = J[1] - J[0], B = J[2] - J[1];
    const double a = FVector::DotProduct(P - J[0], A) / A.SizeSquared(), b = FVector::DotProduct(P - J[1], B) / B.SizeSquared();
    return static_cast<float>(b > 0. ? 1. + b : FMath::Min(a, 1.));
}

FVector FAHFlesh::OnLimb(EAHRegion Region, float Along) const
{
    if (Region == EAHRegion::Trunk) return FVector::ZeroVector;
    const FVector* J = Joint[JointsOf(Region)];
    return Along < 1.f ? FMath::Lerp(J[0], J[1], static_cast<double>(Along)) : J[1] + (J[2] - J[1]) * (Along - 1.);
}

FVector FAHFlesh::LimbDir(EAHRegion Region, const FVector& P) const
{
    if (Region == EAHRegion::Trunk) return FVector::DownVector;
    const FVector* J = Joint[JointsOf(Region)];
    const float T = AlongLimb(Region, P);
    return FMath::Lerp((J[1] - J[0]).GetSafeNormal(), (J[2] - J[1]).GetSafeNormal(), FleshEase(0.85f, 1.15f, T)).GetSafeNormal();
}

int32 FAHFlesh::Bones(const FAHCut& Cut, EAHRegion Region, const FVector& Middle, FVector OutAt[2], float OutRadius[2]) const
{
    if (Region == EAHRegion::Trunk || Region == EAHRegion::Head) return 0;
    const FVector* J = Joint[JointsOf(Region)];
    const bool bArm = Region == EAHRegion::ArmL || Region == EAHRegion::ArmR, bUpper = AlongLimb(Region, Middle) < 1.f;
    const FVector A = bUpper ? J[0] : J[1], B = bUpper ? J[1] : J[2], Dir = (B - A).GetSafeNormal();
    const double Slope = FVector::DotProduct(Dir, Cut.N);
    FVector C = FMath::Abs(Slope) > 0.15 ? A + Dir * ((Cut.D - FVector::DotProduct(A, Cut.N)) / Slope) : FVector::PointPlaneProject(Middle, FVector::ZeroVector + Cut.N * Cut.D, Cut.N);
    C = FMath::Lerp(C, Middle, FVector::Dist(C, Middle) > 5. ? 0.8 : 0.35);
    const FVector Side = FVector::VectorPlaneProject(FVector::ForwardVector * (Middle.X > 0. ? 1. : -1.), Cut.N).GetSafeNormal(), Front = FVector::VectorPlaneProject(FVector::RightVector, Cut.N).GetSafeNormal();
    if (Region == EAHRegion::Neck)
    {
        OutAt[0] = Middle - Front * 1.3;        // the spine, and the windpipe in front of it
        OutAt[1] = Middle + Front * 2.6;
        OutRadius[0] = 1.55f;
        OutRadius[1] = 0.95f;
        return 2;
    }
    if (bUpper)
    {
        OutAt[0] = C;
        OutRadius[0] = bArm ? 1.15f : 1.55f;
        return 1;
    }
    OutAt[0] = C + (bArm ? Side * -1.15 : Side * -0.5 + Front * 1.0);
    OutAt[1] = C + (bArm ? Side * 1.15 : Side * 1.9 - Front * 1.3);
    OutRadius[0] = bArm ? 0.70f : 1.35f;
    OutRadius[1] = bArm ? 0.78f : 0.64f;
    return 2;
}

FTransform FAHFlesh::ToModel(const USkinnedMeshComponent* Body, FName Bone)
{
    const USkeletalMesh* Asset = Body ? Cast<USkeletalMesh>(Body->GetSkinnedAsset()) : nullptr;
    if (!Asset || Body->GetBoneIndex(Bone) == INDEX_NONE)
    {
        return FTransform::Identity;
    }
    return Body->GetSocketTransform(Bone, RTS_World).Inverse() * FTransform(Asset->GetComposedRefPoseMatrix(Bone));
}

FMatrix44f FAHPose::Of(const FAHFlesh::FVert& V)
{
    FMatrix44f Sum(ForceInitToZero);
    for (int32 k = 0; k < 6 && V.W[k] > 0.f; ++k)
    {
        FMatrix44f* M = Has.Find(V.B[k]);
        if (!M)
        {
            M = &Has.Add(V.B[k], Flesh->Undo[V.B[k]] * FMatrix44f(Body->GetSocketTransform(Flesh->BoneNames[V.B[k]], RTS_Component).ToMatrixWithScale()));
        }
        for (int32 r = 0; r < 4; ++r)
        {
            for (int32 c = 0; c < 4; ++c) Sum.M[r][c] += M->M[r][c] * V.W[k];
        }
    }
    return Sum;
}

void FAHPose::Put(const FAHFlesh::FPins& Pins, const TArray<FVector>& N, TArray<FVector>& OutP, TArray<FVector>& OutN)
{
    // the skin that's needed, once
    TArray<FMatrix44f> M;
    TArray<FVector3f> S;
    M.SetNumUninitialized(Pins.Skin.Num());
    S.SetNumUninitialized(Pins.Skin.Num());
    for (int32 j = 0; j < Pins.Skin.Num(); ++j)
    {
        const FAHFlesh::FVert& V = Flesh->Verts[Pins.Skin[j]];
        M[j] = Of(V);
        S[j] = FVector3f(M[j].TransformPosition(V.P));
    }
    const FMatrix44f Middle = Of(Pins.Middle);
    OutP.SetNumUninitialized(Pins.All.Num());
    OutN.SetNumUninitialized(Pins.All.Num());
    for (int32 i = 0; i < Pins.All.Num(); ++i)
    {
        const FAHFlesh::FPins::FPin& One = Pins.All[i];
        const FVector3f Way(N[i]);
        FVector3f P = FVector3f::ZeroVector, Turned = FVector3f::ZeroVector;
        for (int32 k = 0; k < 3; ++k)
        {
            if (One.B[k] <= 0.f) continue;
            const FMatrix44f& T = M[One.V[k]];
            P += (S[One.V[k]] + FVector3f(T.TransformVector(One.Off))) * One.B[k];
            Turned += FVector3f(T.TransformVector(Way)) * One.B[k];
        }
        if (One.Core > 0.f)
        {
            P = FMath::Lerp(P, FVector3f(Middle.TransformPosition(One.P)), One.Core);
            Turned = FMath::Lerp(Turned, FVector3f(Middle.TransformVector(Way)), One.Core);
        }
        OutP[i] = FVector(P);
        OutN[i] = FVector(Turned).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
    }
}

void FAHFlesh::Pin(EAHRegion Region, const FVector& Where, float Radius, const TArray<FVector>& Roots, const TArray<FVector>& P, FPins& Out) const
{
    Out = FPins();
    const TArray<FTri>& From = Tris[static_cast<int32>(Region)];
    TArray<int32> Near;
    const FVector3f W(Where);
    for (float R = Radius; Near.Num() < 60 && R < 200.f; R *= 1.6f)
    {
        Near.Reset();
        for (int32 i = 0; i < From.Num(); ++i)
        {
            if (((From[i].A + From[i].B + From[i].C) / 3.f - W).SizeSquared() < R * R) Near.Add(i);
        }
    }
    // Corners, by where they are: the same place on either side of a seam in the texture is two vertices
    struct FCorner { FVector3f P; TArray<int32> In; };
    TArray<FCorner> Corners;
    TMap<FIntVector, int32> At;
    for (const int32 t : Near)
    {
        for (const FVector3f& C : { From[t].A, From[t].B, From[t].C })
        {
            const FIntVector Key(FMath::RoundToInt32(C.X * 100.f), FMath::RoundToInt32(C.Y * 100.f), FMath::RoundToInt32(C.Z * 100.f));
            int32* Has = At.Find(Key);
            if (!Has)
            {
                Has = &At.Add(Key, Corners.Num());
                Corners.AddDefaulted_GetRef().P = C;
            }
            Corners[*Has].In.AddUnique(t);
        }
    }
    TMap<int32, int32> Mine2;
    auto Use = [&](int32 V)
    {
        if (const int32* Has = Mine2.Find(V)) return *Has;
        const int32 New = Out.Skin.Add(V);
        Mine2.Add(V, New);
        return New;
    };
    TMap<int16, float> Bones;
    Out.All.SetNum(P.Num());
    for (int32 i = 0; i < P.Num(); ++i)
    {
        FPins::FPin& One = Out.All[i];
        One.P = FVector3f(P[i]);
        One.Off = FVector3f::ZeroVector;
        One.Core = 0.f;
        for (int32 k = 0; k < 3; ++k) { One.V[k] = 0; One.B[k] = 0.f; }
        if (i > 0 && Roots[i] == Roots[i - 1])          // (all of one tendon)
        {
            const FPins::FPin& Last = Out.All[i - 1];
            for (int32 k = 0; k < 3; ++k) { One.V[k] = Last.V[k]; One.B[k] = Last.B[k]; }
            One.Core = Last.Core;
            One.Off = One.P - (Last.P - Last.Off);
            continue;
        }
        const FVector3f Root(Roots[i]);
        // the nearest corners, then the nearest place on any triangle that meets there
        int32 Best[3] = { INDEX_NONE, INDEX_NONE, INDEX_NONE };
        float Far[3] = { 1.e9f, 1.e9f, 1.e9f };
        for (int32 c = 0; c < Corners.Num(); ++c)
        {
            const float D = (Corners[c].P - Root).SizeSquared();
            for (int32 k = 0; k < 3; ++k)
            {
                if (D < Far[k])
                {
                    for (int32 n = 2; n > k; --n) { Far[n] = Far[n - 1]; Best[n] = Best[n - 1]; }
                    Far[k] = D;
                    Best[k] = c;
                    break;
                }
            }
        }
        float Least = 1.e9f;
        for (const int32 c : Best)
        {
            if (c == INDEX_NONE) continue;
            for (const int32 t : Corners[c].In)
            {
                const FTri& T = From[t];
                const FVector On = FMath::ClosestPointOnTriangleToPoint(FVector(Root), FVector(T.A), FVector(T.B), FVector(T.C));
                const float D = static_cast<float>(FVector::DistSquared(On, FVector(Root)));
                if (D >= Least - 1.e-6f) continue;
                Least = D;
                const FVector3f Q(On), E1 = T.B - T.A, E2 = T.C - T.A, E3 = Q - T.A;
                const float D11 = FVector3f::DotProduct(E1, E1), D12 = FVector3f::DotProduct(E1, E2), D22 = FVector3f::DotProduct(E2, E2), D31 = FVector3f::DotProduct(E3, E1), D32 = FVector3f::DotProduct(E3, E2);
                const float Det = D11 * D22 - D12 * D12;
                One.B[1] = Det > 1.e-9f ? FMath::Clamp((D22 * D31 - D12 * D32) / Det, 0.f, 1.f) : 0.f;
                One.B[2] = Det > 1.e-9f ? FMath::Clamp((D11 * D32 - D12 * D31) / Det, 0.f, 1.f - One.B[1]) : 0.f;
                One.B[0] = 1.f - One.B[1] - One.B[2];
                for (int32 k = 0; k < 3; ++k) One.V[k] = T.V[k];
                One.Off = One.P - Q;
            }
        }
        if (Least > 1.e8f) continue;
        One.Core = FleshEase(0.9f, 4.f, FMath::Sqrt(Least));
        for (int32 k = 0; k < 3; ++k)
        {
            const FVert& V = Verts[One.V[k]];
            for (int32 b = 0; b < 6 && V.W[b] > 0.f; ++b) Bones.FindOrAdd(V.B[b]) += V.W[b] * One.B[k];
            One.V[k] = Use(One.V[k]);
        }
    }
    // what's well inside goes with all of the skin round it, not just with the nearest bit: otherwise it creases down the middle
    Bones.ValueSort([](float A, float B) { return A > B; });
    Out.Middle.P = W;
    for (int32 k = 0; k < 6; ++k) { Out.Middle.B[k] = 0; Out.Middle.W[k] = 0.f; }
    int32 Num = 0;
    float Sum = 0.f;
    for (const TPair<int16, float>& Bone : Bones)
    {
        if (Num >= 4) break;
        Out.Middle.B[Num] = Bone.Key;
        Out.Middle.W[Num++] = Bone.Value;
        Sum += Bone.Value;
    }
    for (int32 k = 0; k < Num; ++k) Out.Middle.W[k] /= FMath::Max(Sum, 1.e-6f);
}

FTransform FAHFlesh::At(const USkinnedMeshComponent* Body, EAHRegion Region, const FVector& Modelled) const
{
    if (!Body) return FTransform::Identity;
    FPins One;
    Pin(Region, Modelled, 6.f, { Modelled, Modelled, Modelled }, { Modelled, Modelled, Modelled }, One);
    if (One.Skin.Num() == 0) return Body->GetComponentTransform();
    TArray<FVector> P, N;
    FAHPose(Body).Put(One, { FVector::ForwardVector, FVector::RightVector, FVector::UpVector }, P, N);
    const FQuat Turn = FRotationMatrix::MakeFromZX(N[2], N[0]).ToQuat();
    return FTransform(Turn, P[0] - Turn.RotateVector(Modelled)) * Body->GetComponentTransform();
}

bool FAHFlesh::Locate(const USkinnedMeshComponent* Body, const FHitResult& Hit, const FVector& Dir, FSpot& Model, EAHRegion& Region, FTransform& Out) const
{
    if (!Body || Hit.BoneName.IsNone() || Body->GetBoneIndex(Hit.BoneName) == INDEX_NONE)
    {
        return false;
    }
    // The shape that was hit is a rough one: follow the blow in to the skin itself, the way it's stretched at this moment
    const FTransform Comp = Body->GetComponentTransform();
    const FVector P = Comp.InverseTransformPosition(Hit.ImpactPoint);
    const FVector D = Comp.InverseTransformVectorNoScale(Dir.GetSafeNormal(UE_SMALL_NUMBER, -Hit.ImpactNormal));
    FAHPose Pose(Body);
    const EAHRegion First = RegionOfBone(Hit.BoneName);
    TArray<EAHRegion> Try = { First };
    if (First == EAHRegion::Head) Try = { EAHRegion::Neck, EAHRegion::Head };
    if (First == EAHRegion::Trunk) Try.Append({ EAHRegion::ArmL, EAHRegion::ArmR, EAHRegion::LegL, EAHRegion::LegR, EAHRegion::Neck });
    else Try.Add(EAHRegion::Trunk);
    TArray<FVector3f> Now;
    Now.SetNumUninitialized(Verts.Num());
    for (const EAHRegion R : Try)
    {
        const int32 r = static_cast<int32>(R);
        if (Tris[r].Num() == 0) continue;
        for (const int32 i : Mine[r]) Now[i] = FVector3f(FVector4f(Pose.Of(Verts[i]).TransformPosition(Verts[i].P)));
        TArray<FTri> Posed = Tris[r];
        for (FTri& T : Posed)
        {
            T.A = Now[T.V[0]];
            T.B = Now[T.V[1]];
            T.C = Now[T.V[2]];
        }
        FSpot S;
        int32 Which = INDEX_NONE;
        bool bHere = Ray(Posed, P - D * 14., D, 40.f, S, false, &Which) && FVector::Dist(S.P, P) < (R == First ? 26. : 10.);
        if (!bHere && R == First && R != EAHRegion::Trunk)
        {
            // it went past, by a finger's breadth: bend it in towards the middle of the limb
            const TCHAR* const NeckBones[3] = { TEXT("neck_01"), TEXT("neck_02"), TEXT("head") };
            const TCHAR* const* Names = R >= EAHRegion::Neck ? NeckBones : LimbBones[r];
            FVector J[3];
            for (int32 k = 0; k < 3; ++k) J[k] = Body->GetSocketTransform(FName(Names[k]), RTS_Component).GetLocation();
            const FVector A = FMath::ClosestPointOnSegment(P, J[0], J[1]), B = FMath::ClosestPointOnSegment(P, J[1], J[1] + (J[2] - J[1]) * 1.35);
            const FVector Axis = FVector::DistSquared(P, A) < FVector::DistSquared(P, B) ? A : B;
            const FVector To = (Axis - P).GetSafeNormal(UE_SMALL_NUMBER, D);
            bHere = Ray(Posed, Axis - To * 16., To, 18.f, S, false, &Which);
        }
        if (!bHere) continue;
        const FTri& Was = Tris[r][Which];
        const FTri& Is = Posed[Which];
        const FVector Part = FMath::ComputeBaryCentric2D(S.P, FVector(Is.A), FVector(Is.B), FVector(Is.C));
        Model.P = FVector(Was.A) * Part.X + FVector(Was.B) * Part.Y + FVector(Was.C) * Part.Z;
        const double Side = FVector::DotProduct(FVector(FVector3f::CrossProduct(Is.B - Is.A, Is.C - Is.A)), S.N) < 0. ? -1. : 1.;
        Model.N = (FVector(FVector3f::CrossProduct(Was.B - Was.A, Was.C - Was.A)) * Side).GetSafeNormal(UE_SMALL_NUMBER, S.N);
        Model.Bone = S.Bone;
        Region = R;
        const FMatrix M(Pose.Of(Verts[Was.V[0]]));
        const FQuat Turn = FTransform(M).GetRotation();
        Out = FTransform(Turn, S.P - Turn.RotateVector(Model.P)) * Comp;
        return true;
    }
    return false;
}

// ------------------------------------------------------------------ the shader's half of it

bool AHCut::CanCut(const USkinnedMeshComponent* Body)
{
    if (!Body || !FAHFlesh::Get()) return false;
    const int32 Num = Body->GetNumMaterials();
    for (int32 i = 0; i < Num; ++i)
    {
        const UMaterialInterface* Skin = Body->GetMaterial(i);
        float Is = 0.f;
        if (Skin && Skin->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Only")), Is)
            && !Body->GetMaterialSlotNames()[i].ToString().StartsWith(TEXT("cloth_"))) return true;
    }
    return false;
}

void AHCut::Copy(USkinnedMeshComponent* To, const USkinnedMeshComponent* From)
{
    if (!To || !From) return;
    TMap<UMaterialInterface*, UMaterialInterface*> Done;
    auto Own = [&](UMaterialInterface* Is) -> UMaterialInterface*
    {
        UMaterialInstanceDynamic* Theirs = Cast<UMaterialInstanceDynamic>(Is);
        if (!Theirs) return Is;
        if (UMaterialInterface** Has = Done.Find(Is)) return *Has;
        UMaterialInstanceDynamic* Mine = UMaterialInstanceDynamic::Create(Theirs->Parent, To);
        Mine->CopyParameterOverrides(Theirs);
        Done.Add(Is, Mine);
        return Mine;
    };
    const int32 Num = FMath::Min(To->GetNumMaterials(), From->GetNumMaterials());
    for (int32 i = 0; i < Num; ++i)
    {
        To->SetMaterial(i, Own(From->GetMaterial(i)));
    }
    To->SetOverlayMaterial(Own(From->GetOverlayMaterial()));
}

void AHCut::Each(USkinnedMeshComponent* Body, TFunctionRef<void(UMaterialInstanceDynamic*, EKind)> Do)
{
    if (!Body)
    {
        return;
    }
    const TArray<FName> Slots = Body->GetMaterialSlotNames();
    TMap<UMaterialInterface*, UMaterialInstanceDynamic*> Done;
    for (int32 i = 0; i < Slots.Num(); ++i)
    {
        UMaterialInterface* Is = Body->GetMaterial(i);
        float Knows = 0.f;
        if (!Is || !Is->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Only")), Knows))
        {
            continue;
        }
        UMaterialInstanceDynamic** Has = Done.Find(Is);
        UMaterialInstanceDynamic* Own = Has ? *Has : Cast<UMaterialInstanceDynamic>(Is);
        if (!Own)
        {
            Own = UMaterialInstanceDynamic::Create(Is, Body);
        }
        if (Own != Is)
        {
            Body->SetMaterial(i, Own);
        }
        if (!Has)
        {
            Done.Add(Is, Own);
            Do(Own, Slots[i].ToString().StartsWith(TEXT("cloth_")) ? EKind::Cloth : EKind::Skin);
        }
    }
    if (UMaterialInterface* Over = Body->GetOverlayMaterial())
    {
        UMaterialInstanceDynamic* Mine = Cast<UMaterialInstanceDynamic>(Over);
        if (!Mine)
        {
            Mine = UMaterialInstanceDynamic::Create(Over, Body);
            Body->SetOverlayMaterial(Mine);
        }
        Do(Mine, EKind::Dirt);
    }
}

void AHCut::SetCut(USkinnedMeshComponent* Body, EAHRegion Region, const FAHCut& Cut, const FAHCut& Cloth)
{
    if (Region == EAHRegion::Trunk) return;
    static const FName Names[5] = { TEXT("Cut0"), TEXT("Cut1"), TEXT("Cut2"), TEXT("Cut3"), TEXT("Cut4") };
    const int32 Which = Region >= EAHRegion::Neck ? 4 : static_cast<int32>(Region);
    const bool bLeg = Region == EAHRegion::LegL || Region == EAHRegion::LegR;
    Each(Body, [&](UMaterialInstanceDynamic* M, EKind Kind)
    {
        // the dirt lies on the trousers as well: it can't hang there without them, and a leg that has just grown is clean
        const FAHCut& C = Kind == EKind::Cloth || (Kind == EKind::Dirt && bLeg) ? Cloth : Cut;
        const FVector N = C.N * (1. + C.Rag);       // how torn it is goes along as how long the normal is
        M->SetVectorParameterValue(Names[Which], FLinearColor(N.X, N.Y, N.Z, C.D));
    });
}

void AHCut::SetGash(USkinnedMeshComponent* Body, int32 i, const FAHGash* G)
{
    static const auto Names = []()
    {
        TArray<FName> L;
        for (int32 k = 0; k < 8; ++k)
        {
            for (const TCHAR* P : { TEXT("A"), TEXT("B"), TEXT("C") }) L.Add(FName(*FString::Printf(TEXT("Gash%d%s"), k, P)));
        }
        return L;
    }();
    if (i < 0 || i >= 8) return;
    Each(Body, [&](UMaterialInstanceDynamic* M, EKind Kind)
    {
        const bool bCloth = Kind == EKind::Cloth;
        M->SetVectorParameterValue(Names[i * 3 + 0], G ? FLinearColor(G->P.X, G->P.Y, G->P.Z, G->Half) : FLinearColor(0.f, 0.f, 0.f, 0.f));
        M->SetVectorParameterValue(Names[i * 3 + 1], G ? FLinearColor(G->B.X, G->B.Y, G->B.Z, G->Gape * (bCloth ? 1.35f : 1.f)) : FLinearColor(0.f, 0.f, 0.f, 0.f));
        M->SetVectorParameterValue(Names[i * 3 + 2], G ? FLinearColor(G->Along.X, G->Along.Y, G->Along.Z, G->Depth) : FLinearColor(0.f, 0.f, 0.f, 0.f));
    });
}

void AHCut::SetOnly(USkinnedMeshComponent* Body, EAHRegion Region, const FAHCut& From)
{
    Each(Body, [&](UMaterialInstanceDynamic* M, EKind)
    {
        M->SetScalarParameterValue(TEXT("Only"), Region == EAHRegion::Neck ? 4.f : static_cast<float>(Region));
        const FVector N = From.N * (1. + From.Rag);
        M->SetVectorParameterValue(TEXT("From"), FLinearColor(N.X, N.Y, N.Z, From.D));
    });
}

void AHCut::OnlySkin(USkinnedMeshComponent* Head)
{
    const USkeletalMesh* Asset = Head ? Cast<USkeletalMesh>(Head->GetSkinnedAsset()) : nullptr;
    const FSkeletalMeshRenderData* Data = Asset ? Asset->GetResourceForRendering() : nullptr;
    for (int32 Lod = 0; Data && Lod < Data->LODRenderData.Num(); ++Lod)
    {
        const FSkeletalMeshLODInfo* Info = Asset->GetLODInfo(Lod);
        const int32 Num = Data->LODRenderData[Lod].RenderSections.Num();
        for (int32 s = 0; s < Num; ++s)
        {
            int32 i = Data->LODRenderData[Lod].RenderSections[s].MaterialIndex;
            if (Info && Info->LODMaterialMap.IsValidIndex(s) && Info->LODMaterialMap[s] != INDEX_NONE) i = Info->LODMaterialMap[s];
            const UMaterialInterface* Look = Head->GetMaterial(i);
            float Is = 0.f;
            if (!Look || !Look->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Only")), Is)) Head->ShowMaterialSection(i, s, false, Lod);
        }
    }
}
