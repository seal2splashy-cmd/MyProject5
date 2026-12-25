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
    constexpr int32 FleshAround = 72;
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

/** Collects a mesh: colour is blood, bone, how deep (as everywhere, Tools/build_body_parts_blender.py). */
struct FAHMeat
{
    TArray<FVector> V, N;
    TArray<int32> I;
    TArray<FLinearColor> C;
    int32 Add(const FVector& P, float Blood, float Bone, float Deep)
    {
        V.Add(P);
        C.Add(FLinearColor(FMath::Clamp(Blood, 0.f, 1.f), Bone, FMath::Clamp(Deep, 0.f, 1.f), 1.f));
        return V.Num() - 1;
    }
    void Tri(int32 A, int32 B, int32 D) { I.Add(A); I.Add(B); I.Add(D); }
    void Band(int32 A, int32 B, int32 Num, bool bClosed)
    {
        for (int32 k = 0; k < (bClosed ? Num : Num - 1); ++k)
        {
            const int32 Next = (k + 1) % Num;
            Tri(A + k, A + Next, B + Next);
            Tri(A + k, B + Next, B + k);
        }
    }
    /** Facing the side Towards is on: whichever way round the triangles came out. */
    void Finish(const FVector& Towards)
    {
        N.Init(FVector::ZeroVector, V.Num());
        for (int32 i = 0; i + 2 < I.Num(); i += 3)
        {
            const FVector F = FVector::CrossProduct(V[I[i + 2]] - V[I[i]], V[I[i + 1]] - V[I[i]]);
            N[I[i]] += F; N[I[i + 1]] += F; N[I[i + 2]] += F;
        }
        FVector All = FVector::ZeroVector;
        for (const FVector& One : N) All += One;
        if (FVector::DotProduct(All, Towards) < 0.f)
        {
            for (int32 i = 0; i + 2 < I.Num(); i += 3) Swap(I[i + 1], I[i + 2]);
            for (FVector& One : N) One = -One;
        }
        for (FVector& One : N) One = One.GetSafeNormal(UE_SMALL_NUMBER, Towards);
    }
};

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
    for (const FSkelMeshRenderSection& S : Lod.RenderSections)
    {
        for (uint32 i = S.BaseIndex; i + 2 < S.BaseIndex + S.NumTriangles * 3; i += 3)
        {
            const FVector P(Pos.VertexPosition(Index[i]));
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
    Taken.Empty();
    UE_LOG(LogTemp, Log, TEXT("[Flesh] neck: %d triangles from %s"), Tris[5].Num(), *Head->GetName());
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
    if (Region == EAHRegion::Trunk) return 0;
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

void FAHFlesh::Hang(EAHRegion Region, const FVector& Where, float Radius, const TArray<FVector>& Modelled, TArray<FVert>& Out) const
{
    TArray<int32> Near;
    const FVector3f W(Where);
    for (float R = Radius; Near.Num() < 40 && R < 200.f; R *= 1.6f)
    {
        Near.Reset();
        for (const int32 i : Mine[static_cast<int32>(Region)])
        {
            if ((Verts[i].P - W).SizeSquared() < R * R) Near.Add(i);
        }
    }
    Out.SetNum(Modelled.Num());
    TArray<float> Deep;
    Deep.SetNum(Modelled.Num());
    TMap<int16, float> All;
    for (int32 i = 0; i < Modelled.Num(); ++i)
    {
        const FVector3f P(Modelled[i]);
        float Least = 1.e9f;
        int32 Best = Near.Num() > 0 ? Near[0] : 0;
        for (const int32 n : Near)
        {
            const float D = (Verts[n].P - P).SizeSquared();
            if (D < Least)
            {
                Least = D;
                Best = n;
            }
        }
        Out[i] = Verts[Best];
        Out[i].P = P;
        Deep[i] = FMath::Sqrt(Least);
        for (int32 k = 0; k < 6; ++k) if (Out[i].W[k] > 0.f) All.FindOrAdd(Out[i].B[k]) += Out[i].W[k];
    }
    // what's well inside goes with all of the skin round it, not just with the nearest bit: otherwise it creases down the middle
    All.ValueSort([](float A, float B) { return A > B; });
    int16 CoreB[3] = { 0, 0, 0 };
    float CoreW[3] = { 0.f, 0.f, 0.f };
    int32 Num = 0;
    float Sum = 0.f;
    for (const TPair<int16, float>& One : All)
    {
        if (Num >= 3) break;
        CoreB[Num] = One.Key;
        CoreW[Num++] = One.Value;
        Sum += One.Value;
    }
    for (int32 i = 0; i < Out.Num() && Sum > 0.f; ++i)
    {
        const float K = FleshEase(0.8f, 4.f, Deep[i]);
        if (K <= 0.f) continue;
        FVert& V = Out[i];
        for (int32 k = 0; k < 6; ++k) V.W[k] = k < 3 ? V.W[k] * (1.f - K) : 0.f;       // three of its own, and three of everybody's
        const float Left = V.W[0] + V.W[1] + V.W[2];
        for (int32 k = 0; k < 3; ++k)
        {
            V.W[k] *= (1.f - K) / FMath::Max(Left, 1.e-4f);
            V.B[3 + k] = CoreB[k];
            V.W[3 + k] = K * CoreW[k] / Sum;
        }
        for (int32 a = 0; a < 6; ++a)       // the most first: the zeros end the list
        {
            for (int32 b = a; b > 0 && V.W[b] > V.W[b - 1]; --b) { Swap(V.W[b], V.W[b - 1]); Swap(V.B[b], V.B[b - 1]); }
        }
    }
}

FTransform FAHFlesh::At(const USkinnedMeshComponent* Body, EAHRegion Region, const FVector& Modelled) const
{
    if (!Body) return FTransform::Identity;
    TArray<FVert> One;
    Hang(Region, Modelled, 4.f, { Modelled }, One);
    const FMatrix M(FAHPose(Body).Of(One[0]));
    const FQuat Turn = FTransform(M).GetRotation();
    return FTransform(Turn, M.TransformPosition(Modelled) - Turn.RotateVector(Modelled)) * Body->GetComponentTransform();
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
            const TCHAR* const* Names = R == EAHRegion::Neck ? NeckBones : LimbBones[r];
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
    const int32 Which = Region == EAHRegion::Neck ? 4 : static_cast<int32>(Region);
    const bool bLeg = Region == EAHRegion::LegL || Region == EAHRegion::LegR;
    Each(Body, [&](UMaterialInstanceDynamic* M, EKind Kind)
    {
        // the dirt lies on the trousers as well: it can't hang there without them, and a leg that has just grown is clean
        const FAHCut& C = Kind == EKind::Cloth || (Kind == EKind::Dirt && bLeg) ? Cloth : Cut;
        M->SetVectorParameterValue(Names[Which], FLinearColor(C.N.X, C.N.Y, C.N.Z, C.D));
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
        M->SetVectorParameterValue(TEXT("From"), FLinearColor(From.N.X, From.N.Y, From.N.Z, From.D));
    });
}

// ------------------------------------------------------------------ what shows

UAHFleshPiece::UAHFleshPiece(const FObjectInitializer& Init) : Super(Init)
{
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetCanEverAffectNavigation(false);
    SetGenerateOverlapEvents(false);
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;     // after the animation and the ragdoll
}

UAHFleshPiece* UAHFleshPiece::Make(USkinnedMeshComponent* Body, FName Bone, bool bStiff)
{
    const USkeletalMesh* Asset = Body ? Cast<USkeletalMesh>(Body->GetSkinnedAsset()) : nullptr;
    AActor* Owner = Body ? Body->GetOwner() : nullptr;
    if (!Asset || !Owner || Body->GetBoneIndex(Bone) == INDEX_NONE)
    {
        return nullptr;
    }
    static const TSoftObjectPtr<UMaterialInterface> Look(FSoftObjectPath(TEXT("/Game/AnomalyHunter/Characters/Parts/M_AH_CutFlesh.M_AH_CutFlesh")));
    UAHFleshPiece* Piece = NewObject<UAHFleshPiece>(Owner, NAME_None, RF_Transient);
    Piece->On = Body;
    Piece->bBends = !bStiff;
    Piece->SetupAttachment(Body, bStiff ? Bone : NAME_None);
    if (bStiff)
    {
        // its vertices are where they'd be on the body as it was modelled: undo where the bone was then
        Piece->SetRelativeTransform(FTransform(Asset->GetComposedRefPoseMatrix(Bone)).Inverse());
    }
    Piece->SetMaterial(0, Look.LoadSynchronous());
    Piece->SetOnlyOwnerSee(Body->bOnlyOwnerSee);
    Piece->SetVisibleInSceneCaptureOnly(Body->bVisibleInSceneCaptureOnly);
    Piece->SetFirstPersonPrimitiveType(Body->FirstPersonPrimitiveType);
    Piece->LightingChannels = Body->LightingChannels;
    Piece->CastShadow = Body->CastShadow;
    Piece->RegisterComponent();
    Piece->AddTickPrerequisiteComponent(Body);
    Piece->SetComponentTickEnabled(!bStiff);
    return Piece;
}

void UAHFleshPiece::Show(FAHMeat& Meat, EAHRegion Region, float Radius)
{
    // where each bit of it was modelled goes along as texture coordinates: the grain of the meat mustn't swim when it bends
    TArray<FVector2D> UV0, UV1;
    for (const FVector& P : Meat.V)
    {
        UV0.Add(FVector2D(P.X - Middle.X, P.Y - Middle.Y));
        UV1.Add(FVector2D(P.Z - Middle.Z, 0.));
    }
    Normals = Meat.N;
    NowMiddle = Middle;
    NowOut = Out;
    const FAHFlesh* Flesh = FAHFlesh::Get();
    if (bBends && Flesh)
    {
        TArray<FVector> P = Meat.V;
        P.Add(Middle);
        Flesh->Hang(Region, Middle, Radius, P, Hung);
    }
    CreateMeshSection_LinearColor(0, Meat.V, Meat.I, Meat.N, UV0, UV1, TArray<FVector2D>(), TArray<FVector2D>(), Meat.C, TArray<FProcMeshTangent>(), false, false);
    if (bBends) Bend();
}

void UAHFleshPiece::Bend()
{
    const USkinnedMeshComponent* Body = On.Get();
    const int32 Num = Hung.Num() - 1;
    if (!Body || Num <= 0 || Normals.Num() != Num)
    {
        return;
    }
    FAHPose Pose(Body);
    TArray<FVector> V, N;
    V.SetNumUninitialized(Num);
    N.SetNumUninitialized(Num);
    for (int32 i = 0; i < Num; ++i)
    {
        const FMatrix44f M = Pose.Of(Hung[i]);
        V[i] = FVector(FVector3f(M.TransformPosition(Hung[i].P)));
        N[i] = FVector(FVector3f(M.TransformVector(FVector3f(Normals[i])))).GetSafeNormal();
    }
    const FMatrix44f M = Pose.Of(Hung[Num]);
    NowMiddle = FVector(FVector3f(M.TransformPosition(Hung[Num].P)));
    NowOut = FVector(FVector3f(M.TransformVector(FVector3f(Out)))).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
    UpdateMeshSection_LinearColor(0, V, N, TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>());
}

void UAHFleshPiece::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (bBends && On.IsValid() && On->WasRecentlyRendered(0.5f))
    {
        Bend();
    }
}

UAHFleshPiece* UAHFleshPiece::Stump(USkinnedMeshComponent* Body, const FAHCut& Cut, EAHRegion Region, const FVector& Near, bool bFar, int32 Seed)
{
    const FAHFlesh* Flesh = FAHFlesh::Get();
    FVector C, X, Y;
    TArray<float> R;
    FName Bone;
    if (!Flesh || !Flesh->Outline(Cut, Region, Near, C, X, Y, R, Bone))
    {
        return nullptr;
    }
    // (a head by itself isn't posed at all)
    const bool bStiff = bFar && Region == EAHRegion::Neck;
    UAHFleshPiece* Piece = Make(Body, bStiff ? FName(TEXT("head")) : Bone, bStiff);
    if (!Piece)
    {
        return nullptr;
    }
    // out of what's left, or back out of what came off
    const FVector O = bFar ? -Cut.N : Cut.N;
    Piece->Middle = C;
    Piece->Out = O;
    float Mean = 0.f;
    for (const float One : R) Mean += One / FleshAround;
    FRandomStream Rand(Seed);
    const float Size = FMath::Clamp(Mean / 4.5f, 0.6f, 1.6f);

    // bundles of muscle: each stands up by itself, with a dark seam in between
    TArray<FVector2f> Bundle;
    TArray<float> Tall;
    Bundle.Add(FVector2f(0.f, 0.f));
    Tall.Add(0.f);
    const int32 Outer = FMath::Clamp(FMath::RoundToInt(Mean * 1.15f), 4, 9), Inner = FMath::Clamp(FMath::RoundToInt(Mean * 0.45f), 0, 4);
    for (int32 k = 0; k < Outer + Inner; ++k)
    {
        const bool bOut = k < Outer;
        const float A = 2.f * UE_PI * (bOut ? (k + Rand.FRandRange(-0.33f, 0.33f)) / Outer : (k + Rand.FRandRange(-0.3f, 0.3f)) / Inner), Q = bOut ? Rand.FRandRange(0.56f, 0.86f) : Rand.FRandRange(0.28f, 0.42f);
        Bundle.Add(FVector2f(FMath::Cos(A) * Q, FMath::Sin(A) * Q));
        Tall.Add(Rand.FRandRange(-1.f, 1.f));
    }
    // fat isn't the same all the way round, and neither is what the blade left of it
    TArray<float> Thick;
    for (int32 i = 0; i < FleshAround; ++i)
    {
        const float A = 2.f * UE_PI * i / FleshAround;
        const FVector P = C + X * (FMath::Cos(A) * Mean) + Y * (FMath::Sin(A) * Mean);
        Thick.Add(FMath::Clamp(0.62f + 0.75f * FleshRough(P, 0.17f, Seed + 9) + 0.35f * FleshRough(P, 0.7f, Seed + 4), 0.22f, 1.3f) * FMath::Min(1.f, 6.f / FMath::Max(Mean, 1.f)));
    }
    FVector BoneAt[2];
    float BoneR[2];
    const int32 NumBones = Flesh->Bones(Cut, Region, C, BoneAt, BoneR);

    FAHMeat M;
    struct FLayer { float F, H, Deep, Blood; };
    // up the inside of the skin first, so that there's never a gap; then fat, a groove, and the meat
    const FLayer Layers[] = { { 0.80f, -1.7f, 0.05f, 0.5f }, { 0.945f, -0.55f, 0.08f, 0.4f }, { 0.974f, -0.13f, 0.12f, 0.15f }, { 0.950f, 0.05f, 0.15f, 0.08f }, { 0.915f, 0.02f, 0.17f, 0.12f }, { 0.885f, -0.22f, 0.55f, 0.6f },
        { 0.855f, -0.02f, -1.f, 0.f }, { 0.80f, 0.f, -1.f, 0.f }, { 0.73f, 0.f, -1.f, 0.f }, { 0.65f, 0.f, -1.f, 0.f }, { 0.56f, 0.f, -1.f, 0.f }, { 0.47f, 0.f, -1.f, 0.f }, { 0.38f, 0.f, -1.f, 0.f }, { 0.29f, 0.f, -1.f, 0.f },
        { 0.20f, 0.f, -1.f, 0.f }, { 0.11f, 0.f, -1.f, 0.f }, { 0.04f, 0.f, -1.f, 0.f } };
    int32 Prev = INDEX_NONE;
    for (const FLayer& L : Layers)
    {
        const int32 First = M.V.Num();
        for (int32 i = 0; i < FleshAround; ++i)
        {
            const float A = 2.f * UE_PI * i / FleshAround;
            const float Meat = 0.975f - 0.12f * Thick[i];        // where the fat ends
            const float F = L.H < -0.1f && L.F > 0.79f && L.Deep > 0.f && L.Deep < 0.13f ? L.F : L.F > 0.856f ? 0.975f - (0.975f - L.F) * Thick[i] : L.F * Meat / 0.855f;
            const FVector2f U(FMath::Cos(A) * F, FMath::Sin(A) * F);
            FVector P = C + (X * U.X + Y * U.Y) * R[i];
            float H = L.H, Deep = L.Deep, Blood = L.Blood;
            if (Deep < 0.f)
            {
                // they aren't drawn with a compass
                const FVector2f W(U.X + 0.20f * FleshRough(P, 0.42f / Size, Seed + 21) + 0.06f * FleshRough(P, 1.3f, Seed), U.Y + 0.20f * FleshRough(P, 0.42f / Size, Seed + 33) + 0.06f * FleshRough(P, 1.3f, Seed + 5));
                float D1 = 9.f, D2 = 9.f;
                int32 At = 0;
                for (int32 k = 0; k < Bundle.Num(); ++k)
                {
                    const float D = FVector2f::Distance(W, Bundle[k]);
                    if (D < D1) { D2 = D1; D1 = D; At = k; }
                    else if (D < D2) { D2 = D; }
                }
                const float Seam = 1.f - FleshEase(0.f, 0.10f, D2 - D1), Skin = 1.f - FleshEase(0.012f, 0.045f, D2 - D1);
                H += Size * (0.34f * Tall[At] * FleshEase(0.f, 0.20f, D2 - D1) - 0.24f * Seam + 0.42f * FleshRough(P, 0.22f / Size, Seed + 8)) + 0.16f * FleshRough(P, 0.9f, Seed) + 0.09f * FleshRough(P, 3.1f, Seed);
                Deep = 0.50f + 0.30f * Seam + 0.12f * Tall[At] + 0.16f * FleshRough(P, 1.7f, Seed + 2);
                Blood = 0.50f + 0.65f * FleshRough(P, 0.30f, Seed + 3) + 0.25f * FleshRough(P, 1.1f, Seed + 7) + 0.20f * Seam;
                if (Skin > 0.5f && Mean > 3.f && FleshRough(P, 0.5f, Seed + 40) > -0.1f)
                {
                    Deep = 0.235f;          // the white sheath between two of them, where it shows
                    Blood *= 0.7f;
                }
                for (int32 b = 0; b < NumBones; ++b)
                {
                    H -= 0.32f * FMath::Exp(-FMath::Square((static_cast<float>(FVector::Dist(P, BoneAt[b])) - BoneR[b]) / 0.55f));       // it's drawn back a little from the bone
                }
            }
            else if (L.H > -0.5f)
            {
                H += 0.16f * FleshRough(P, 0.8f, Seed) + 0.08f * FleshRough(P, 2.6f, Seed);
                Blood += 0.35f + 0.8f * FleshRough(P, 0.45f, Seed + 12);
            }
            M.Add(P + O * H, Blood, 0.f, Deep);
        }
        if (Prev != INDEX_NONE) M.Band(Prev, First, FleshAround, true);
        Prev = First;
    }
    const int32 Centre = M.Add(C - O * 0.1f, 0.5f, 0.f, 0.6f);
    for (int32 i = 0; i < FleshAround; ++i) M.Tri(Prev + i, Prev + (i + 1) % FleshAround, Centre);

    // bone: chopped most of the way, and then it snapped
    for (int32 b = 0; b < NumBones; ++b)
    {
        constexpr int32 n = 20;
        const float Lean = Rand.FRandRange(0.f, 2.f * UE_PI), Steep = BoneR[b] * Rand.FRandRange(0.12f, 0.45f), Up = Rand.FRandRange(0.10f, 0.40f) * (bFar ? 0.5f : 1.f);
        struct FRing { float Rad, H, Kind, Blood; bool bTop; };
        const FRing Rings[] = { { 1.06f, -1.6f, 1.f, 0.9f, false }, { 1.03f, -0.35f, 1.f, 0.75f, false }, { 1.f, -0.12f, 1.f, 0.35f, true }, { 0.97f, 0.f, 1.f, 0.18f, true }, { 0.74f, -0.03f, 1.f, 0.25f, true }, { 0.60f, -0.10f, 0.72f, 0.5f, true }, { 0.45f, -0.24f, 0.5f, 0.8f, true } };
        int32 Was = INDEX_NONE;
        for (const FRing& Ring : Rings)
        {
            const int32 First = M.V.Num();
            for (int32 k = 0; k < n; ++k)
            {
                const float A = 2.f * UE_PI * k / n;
                const FVector Dir2 = X * FMath::Cos(A) + Y * FMath::Sin(A);
                const float Chip = Up + Steep * FMath::Cos(A - Lean) + 0.16f * FleshRough(Dir2 * 2.f, 1.6f, Seed + b) + 0.07f * FleshRough(Dir2 * 2.f, 5.f, Seed + b);
                M.Add(BoneAt[b] + Dir2 * (Ring.Rad * BoneR[b] * (1.f + 0.07f * FleshRough(Dir2 * 3.f, 0.9f, Seed + b))) + O * (Ring.H + (Ring.bTop ? Chip : FMath::Min(Chip, 0.f))), Ring.Blood, Ring.Kind, Ring.Kind < 0.9f ? 0.85f : 0.2f);
            }
            if (Was != INDEX_NONE) M.Band(Was, First, n, true);
            Was = First;
        }
        const int32 Mid = M.Add(BoneAt[b] + O * (Up - 0.28f), 0.9f, 0.5f, 0.9f);
        for (int32 k = 0; k < n; ++k) M.Tri(Was + k, Was + (k + 1) % n, Mid);
    }
    M.Finish(O);
    Piece->Show(M, Region, Mean * 1.4f + 4.f);
    return Piece;
}

UAHFleshPiece* UAHFleshPiece::Open(USkinnedMeshComponent* Body, FAHGash& Gash, int32 Seed)
{
    UAHFleshPiece* Piece = Make(Body, Gash.Bone, false);
    if (Piece)
    {
        Piece->Reshape(Gash, Seed);
    }
    return Piece;
}

void UAHFleshPiece::Reshape(FAHGash& G, int32 Seed)
{
    constexpr int32 Rows = 27, Columns = 17;
    const FAHFlesh* Flesh = FAHFlesh::Get();
    if (!Flesh)
    {
        return;
    }
    constexpr float Aside = 1.7f;
    if (G.Edge.Num() != Rows * 4)
    {
        // Where the skin is all the way along it and to either side. Past the end of something round there isn't any: it stops at the last there was
        G.Edge.SetNum(Rows * 4);
        const TArray<FAHFlesh::FTri> Here = Flesh->Around(G.Region, G.P, G.Half + 7.f);
        const int32 Mid = Rows / 2;
        for (int32 Step = 0; Step < Rows; ++Step)
        {
            const int32 i = Step % 2 ? Mid + (Step + 1) / 2 : Mid - Step / 2, Last = Step == 0 ? i : i > Mid ? i - 1 : i + 1;
            FAHFlesh::FSpot S;
            const FVector Q = G.P + G.Along * (G.Half * (2.f * i / (Rows - 1) - 1.f)) - G.In * 7.;
            const float Far = 9.f + G.Depth;
            const bool bHere = Flesh->Ray(Here, Q, G.In, Far, S);
            G.Edge[i] = bHere ? S.P : Step == 0 ? G.P : G.Edge[Last];
            G.Edge[Rows * 3 + i] = bHere ? S.N : Step == 0 ? -G.In : G.Edge[Rows * 3 + Last];
            for (int32 Side = 1; Side <= 2; ++Side)
            {
                const FVector To = G.B * (Side == 1 ? -Aside : Aside);
                G.Edge[Rows * Side + i] = bHere && Flesh->Ray(Here, Q + To, G.In, Far, S) && FVector::Dist(S.P, G.Edge[i]) < 4. ? S.P : G.Edge[i] + To;
            }
        }
    }
    auto SkinAt = [&](int32 i, float Off) { return FMath::Lerp(G.Edge[i], G.Edge[(Off < 0.f ? Rows : Rows * 2) + i], FMath::Min(FMath::Abs(Off) / Aside, 1.f)); };
    FAHCut Plane;
    Plane.N = G.B;
    Plane.D = static_cast<float>(FVector::DotProduct(G.B, G.P));
    FVector BoneAt[2];
    float BoneR[2];
    const int32 NumBones = Flesh->Bones(Plane, G.Region, G.P + G.In * G.Depth, BoneAt, BoneR);

    FAHMeat M;
    int32 Prev = INDEX_NONE;
    for (int32 i = 0; i < Rows; ++i)
    {
        const float S = 2.f * i / (Rows - 1) - 1.f;
        const FVector Skin = G.Edge[Rows * 3 + i];
        const float Room = FMath::Max(0.f, 1.f - S * S);
        const float Wide = G.Gape * FMath::Pow(Room, 0.6f), Down = G.Depth * FMath::Pow(Room, 0.55f);
        const int32 First = M.V.Num();
        for (int32 j = 0; j < Columns; ++j)
        {
            const float Q = 2.f * j / (Columns - 1) - 1.f, A = FMath::Abs(Q);
            FVector P;
            float Deep, Blood, Kind = 0.f;
            if (A > 0.93f)
            {
                // under the skin at either side
                P = SkinAt(i, FMath::Sign(Q) * (Wide + 0.32f)) - Skin * 0.30;
                Deep = 0.02f;
                Blood = 0.4f;
            }
            else
            {
                const float K = A / 0.93f;
                P = SkinAt(i, Q / 0.93f * (Wide + 0.10f));
                const float In = Down * FMath::Pow(1.f - FMath::Pow(K, 2.2f), 0.8f);
                // the walls bulge back in: muscle that isn't held any more
                const float Bulge = 0.16f * FleshRough(P + G.In * In * 2.f, 0.55f, Seed) * FMath::Min(1.f, Down * 0.5f);
                P += G.B * (Bulge * (1.f - K)) - Skin * 0.10 + G.In * (In + 0.10f * FleshRough(P + G.B * Q, 2.2f, Seed) * FMath::Min(1.f, In));
                Deep = In < 0.24f ? 0.05f : In < 0.62f ? 0.16f : 0.45f + 0.30f * FMath::Clamp(FleshRough(P, 1.3f, Seed) + 0.3f, 0.f, 1.f);
                Blood = 0.18f + 0.45f * FleshEase(0.4f, 3.5f, In) + 0.35f * FleshRough(P, 0.7f, Seed + 2);
                for (int32 b = 0; b < NumBones; ++b)
                {
                    // the bone runs along the limb: how far is this from the middle of it?
                    const FVector Axis = Flesh->LimbDir(G.Region, G.P);
                    const FVector Off = FVector::VectorPlaneProject(P - BoneAt[b], Axis);
                    const float Far = static_cast<float>(Off.Size());
                    if (Far < BoneR[b] + 0.12f)
                    {
                        // it stops the blade, nearly: a notch in it
                        P += Off.GetSafeNormal(UE_SMALL_NUMBER, -G.In) * FMath::Max(0.f, BoneR[b] * 0.86f - Far);
                        Kind = 1.f;
                        Deep = 0.2f;
                        Blood = 0.35f + 0.4f * FleshRough(P, 2.f, Seed);
                    }
                }
            }
            M.Add(P, Blood, Kind, Deep);
        }
        if (Prev != INDEX_NONE) M.Band(Prev, First, Columns, false);
        Prev = First;
    }
    Middle = G.P;
    Out = -G.In;
    M.Finish(-G.In);
    Show(M, G.Region, G.Half + 4.f);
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
