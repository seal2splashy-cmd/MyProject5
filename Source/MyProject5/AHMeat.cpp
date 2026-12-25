// AHMeat.cpp
// What's inside, made to measure (UAHFleshPiece, AHFlesh.h): the end of a limb and the inside of a cut.
//
// It's laid out the way a body is. Muscle comes in bellies that run along the limb, each in its own sheath and each drawn back by a different amount
// once it's cut; tendons near the joints, the vessels and nerves where they really run, bone in the middle. The mesh only has the shape: which
// belly this is, the bundles in it and the fibres in those are worked out again by the material (Tools/body_parts_ue59.py, meat()), from the same
// numbers (Cells), out of where each point lies across the fibres and along them.
//
//  UV0 across the fibres (cm from the middle), UV1 along them, what it is (EAHTissue), UV2 the seed
//  colour: R blood, G bone 1 / marrow .5, B how deep (0 skin, .15 fat, .3 - 1 muscle)

#include "AHFlesh.h"
#include "Components/SkinnedMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"

namespace
{
    enum EAHTissue { Tissue_Body = 0, Tissue_Tendon = 1, Tissue_Artery = 2, Tissue_Nerve = 3, Tissue_Gut = 4, Tissue_Lung = 5 };

    float MeatEase(float A, float B, float X)
    {
        const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f);
        return T * T * (3.f - 2.f * T);
    }
    float MeatRough(const FVector& P, float Scale, int32 Seed)
    {
        return static_cast<float>(FMath::PerlinNoise3D(P * Scale + FVector(Seed * 3.17f, Seed * 1.31f, Seed * 7.77f)));
    }

    /** How far out the skin is torn here (cm; P in the plane of the tear). The same in HLSL: jag in cutaway() */
    float Jag(const FVector& P)
    {
        return 0.42f * static_cast<float>(FMath::Sin(P.X * 1.9 + P.Z * 1.1) + FMath::Sin(P.Y * 2.3 - P.Z * 1.4 + 1.) + FMath::Sin(P.X * 4.1 - P.Y * 3.7 + P.Z * 3.3) * 0.7 + FMath::Sin(P.X * -6.3 + P.Y * 7.9 + P.Z * 5.2) * 0.45);
    }

    // ---- the same in HLSL: meat() in Tools/body_parts_ue59.py
    constexpr float BellySize = 2.35f;
    uint32 CellHash(int32 X, int32 Y, uint32 S)
    {
        uint32 H = static_cast<uint32>(X) * 374761393u + static_cast<uint32>(Y) * 668265263u + S * 1274126177u;
        H = (H ^ (H >> 13)) * 1274126177u;
        return H ^ (H >> 16);
    }
    /** Which belly (Tone: a number of its own, 0 - 1), and how far it is to the edge of it (cm). */
    void Belly(const FVector2f& Across, int32 Seed, float& OutTone, float& OutEdge)
    {
        const FVector2f W(Across.X + 0.22f * FMath::Sin(Across.Y * 1.7f + 0.6f), Across.Y + 0.22f * FMath::Sin(Across.X * 1.9f + 2.1f));
        const FVector2f Q(W.X / BellySize, W.Y / BellySize);
        const int32 IX = FMath::FloorToInt32(Q.X), IY = FMath::FloorToInt32(Q.Y);
        float F1 = 9.f, F2 = 9.f;
        uint32 Who = 0;
        for (int32 y = -1; y <= 1; ++y)
        {
            for (int32 x = -1; x <= 1; ++x)
            {
                const uint32 H = CellHash(IX + x, IY + y, static_cast<uint32>(Seed));
                const FVector2f Site(IX + x + 0.15f + 0.7f * (H & 0xffffu) / 65535.f, IY + y + 0.15f + 0.7f * (H >> 16) / 65535.f);
                const float D = FVector2f::Distance(Q, Site);
                if (D < F1) { F2 = F1; F1 = D; Who = H; }
                else if (D < F2) { F2 = D; }
            }
        }
        OutTone = static_cast<float>((Who >> 5) & 0xffu) / 255.f;
        OutEdge = (F2 - F1) * 0.5f * BellySize;
    }
}

/** Collects a mesh. */
struct FAHMeat
{
    TArray<FVector> V, N, Root;         // Root: which bit of skin carries it (a tendon hangs from where it comes out)
    TArray<int32> I;
    TArray<FLinearColor> C;
    TArray<float> Kind, Hang;           // Hang: how far it gives (cm) when something pulls at it

    int32 Add(const FVector& P, float Blood, float Bone, float Deep, float What = 0.f)
    {
        V.Add(P);
        N.Add(FVector::ZeroVector);
        Root.Add(P);
        C.Add(FLinearColor(FMath::Clamp(Blood, 0.f, 1.f), Bone, FMath::Clamp(Deep, 0.f, 1.f), 1.f));
        Kind.Add(What);
        Hang.Add(0.f);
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
    /** Everything so far faces the side Towards is on, whichever way round the triangles came out. */
    void Finish(const FVector& Towards)
    {
        for (int32 i = 0; i + 2 < I.Num(); i += 3)
        {
            const FVector F = FVector::CrossProduct(V[I[i + 2]] - V[I[i]], V[I[i + 1]] - V[I[i]]);
            N[I[i]] += F; N[I[i + 1]] += F; N[I[i + 2]] += F;
        }
        FVector All = FVector::ZeroVector;
        for (const FVector& One : N) All += One;
        if (FVector::DotProduct(All, Towards) < 0.)
        {
            for (int32 i = 0; i + 2 < I.Num(); i += 3) Swap(I[i + 1], I[i + 2]);
            for (FVector& One : N) One = -One;
        }
        for (FVector& One : N) One = One.GetSafeNormal(UE_SMALL_NUMBER, Towards);
    }
    /** After Finish. Something round along Path, this thick, Flat 1 round to 0 a ribbon. Hollow: you can look into the end of it. */
    void Tube(const TArray<FVector>& Path, const TArray<float>& Radius, float Flat, EAHTissue What, float Blood, bool bHollow, float Give = 0.f)
    {
        constexpr int32 Sides = 7;
        const int32 Num = Path.Num();
        if (Num < 2) return;
        FVector U = FVector::CrossProduct(Path[1] - Path[0], FMath::Abs((Path[1] - Path[0]).GetSafeNormal().Z) < 0.8 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
        int32 Was = INDEX_NONE;
        auto Ring = [&](const FVector& At, const FVector& Way, float R, float Wet, float Far, bool bIn)
        {
            U = FVector::VectorPlaneProject(U, Way).GetSafeNormal(UE_SMALL_NUMBER, U);
            const FVector W = FVector::CrossProduct(Way, U);
            const int32 First = V.Num();
            for (int32 k = 0; k < Sides; ++k)
            {
                const float A = 2.f * UE_PI * k / Sides;
                const FVector D = U * FMath::Cos(A) + W * (FMath::Sin(A) * Flat);
                const int32 n = Add(At + D * R, Wet, 0.f, 0.5f, static_cast<float>(What));
                N[n] = (bIn ? -D : D).GetSafeNormal(UE_SMALL_NUMBER, Way);
                Root[n] = Path[0];
                Hang[n] = Give * Far * Far;
            }
            if (Was != INDEX_NONE)
            {
                for (int32 k = 0; k < Sides; ++k)
                {
                    const int32 Next = (k + 1) % Sides;
                    const int32 Quad[2][3] = { { Was + k, Was + Next, First + Next }, { Was + k, First + Next, First + k } };
                    for (const int32 (&T)[3] : Quad)
                    {
                        const FVector F = FVector::CrossProduct(V[T[2]] - V[T[0]], V[T[1]] - V[T[0]]);
                        if (FVector::DotProduct(F, N[T[0]] + N[T[1]] + N[T[2]]) >= 0.) Tri(T[0], T[1], T[2]);
                        else Tri(T[0], T[2], T[1]);
                    }
                }
            }
            Was = First;
        };
        for (int32 i = 0; i < Num; ++i)
        {
            const FVector Way = (Path[FMath::Min(i + 1, Num - 1)] - Path[FMath::Max(i - 1, 0)]).GetSafeNormal();
            Ring(Path[i], Way, Radius[i], Blood, static_cast<float>(i) / (Num - 1), false);
        }
        const FVector End = (Path[Num - 1] - Path[Num - 2]).GetSafeNormal();
        if (bHollow)
        {
            Ring(Path[Num - 1] + End * (Radius[Num - 1] * 0.12f), End, Radius[Num - 1] * 0.80f, Blood, 1.f, true);
            Ring(Path[Num - 1] - End * (Radius[Num - 1] * 0.25f), End, Radius[Num - 1] * 0.62f, 1.f, 1.f, true);
            Ring(Path[Num - 1] - End * (Radius[Num - 1] * 1.6f), End, Radius[Num - 1] * 0.45f, 1.f, 1.f, true);
        }
        else
        {
            Ring(Path[Num - 1] + End * (Radius[Num - 1] * 0.5f), End, Radius[Num - 1] * 0.1f, Blood, 1.f, false);
        }
    }
};

// ------------------------------------------------------------------ a piece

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

void UAHFleshPiece::Frame(const FVector& Along)
{
    Fibre = Along.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
    AcrossX = FVector::VectorPlaneProject(FMath::Abs(Fibre.Y) < 0.9 ? FVector::RightVector : FVector::UpVector, Fibre).GetSafeNormal();
    AcrossY = FVector::CrossProduct(Fibre, AcrossX);
}

FVector2f UAHFleshPiece::Across(const FVector& P) const
{
    const FVector D = P - Middle;
    return FVector2f(static_cast<float>(FVector::DotProduct(D, AcrossX)), static_cast<float>(FVector::DotProduct(D, AcrossY)));
}

void UAHFleshPiece::Show(FAHMeat& Meat, EAHRegion Region, float Radius, int32 Seed)
{
    // Where each bit of it lies among the fibres goes along as texture coordinates: the grain of the meat mustn't swim when it bends
    TArray<FVector2D> UV0, UV1, UV2;
    for (int32 i = 0; i < Meat.V.Num(); ++i)
    {
        const FVector2f A = Across(Meat.V[i]);
        UV0.Add(FVector2D(A.X, A.Y));
        UV1.Add(FVector2D(FVector::DotProduct(Meat.V[i] - Middle, Fibre), Meat.Kind[i]));
        UV2.Add(FVector2D(Seed, 0.));
    }
    Normals = Meat.N;
    Loose = Meat.Hang;
    NowMiddle = Middle;
    NowOut = Out;
    const FAHFlesh* Flesh = FAHFlesh::Get();
    if (bBends && Flesh)
    {
        TArray<FVector> P = Meat.V, Root = Meat.Root;
        P.Add(Middle);
        Root.Add(Middle);
        for (const FVector& One : Vessels)
        {
            P.Add(One);
            Root.Add(One);
        }
        Flesh->Pin(Region, Middle, Radius, Root, P, Hung);
    }
    NowVessels = Vessels;
    CreateMeshSection_LinearColor(0, Meat.V, Meat.I, Meat.N, UV0, UV1, UV2, TArray<FVector2D>(), Meat.C, TArray<FProcMeshTangent>(), false, false);
    if (bBends) Bend(0.f);
}

void UAHFleshPiece::Bend(float DeltaTime)
{
    const USkinnedMeshComponent* Body = On.Get();
    const int32 Num = Normals.Num();
    if (!Body || Num == 0 || Hung.All.Num() != Num + 1 + Vessels.Num())
    {
        return;
    }
    TArray<FVector> Ways = Normals, V, N;
    Ways.Add(Out);
    for (int32 k = 0; k < Vessels.Num(); ++k) Ways.Add(Out);
    FAHPose(Body).Put(Hung, Ways, V, N);
    const FTransform Comp = GetComponentTransform();
    // What hangs out of it: pulled down, and left behind when the rest of it moves
    const FVector Where = Comp.TransformPosition(V[Num]);
    if (DeltaTime > 1.e-4f && bSwings)
    {
        const FVector Vel = ((Where - LastWhere) / DeltaTime).GetClampedToMaxSize(900.);
        const float H = FMath::Min(DeltaTime, 0.033f);
        SwingVel += ((Vel - LastVel) * -0.022 - Swing * 190. * H - SwingVel * 7.5 * H);
        Swing = (Swing + SwingVel * H).GetClampedToMaxSize(1.5);
        LastVel = Vel;
    }
    LastWhere = Where;
    bSwings = true;
    const FVector Pull = Comp.InverseTransformVectorNoScale(FVector(0., 0., -1.) + Swing);
    for (int32 i = 0; i < Num; ++i)
    {
        if (Loose[i] > 0.f) V[i] += Pull * Loose[i];
    }
    NowMiddle = V[Num];
    NowOut = N[Num];
    for (int32 k = 0; k < Vessels.Num(); ++k) NowVessels[k] = V[Num + 1 + k];
    V.SetNum(Num);
    N.SetNum(Num);
    UpdateMeshSection_LinearColor(0, V, N, TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>());
}

void UAHFleshPiece::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (bBends && On.IsValid() && On->WasRecentlyRendered(0.5f))
    {
        Bend(DeltaTime);
    }
}

FVector UAHFleshPiece::GetVessel(int32 i) const
{
    return NowVessels.Num() == 0 ? GetMiddle() : GetComponentTransform().TransformPosition(NowVessels[i % NowVessels.Num()]);
}

// ------------------------------------------------------------------ the end of a limb

UAHFleshPiece* UAHFleshPiece::Stump(USkinnedMeshComponent* Body, const FAHCut& Cut, EAHRegion Region, const FVector& Near, bool bFar, int32 Seed)
{
    constexpr int32 Round = AHFleshAround;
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
    Piece->Frame(Flesh->LimbDir(Region, C));
    float Mean = 0.f;
    for (const float One : R) Mean += One / Round;
    FRandomStream Rand(Seed * 31 + (bFar ? 17 : 0));
    const float Size = FMath::Clamp(Mean / 4.5f, 0.55f, 1.7f), Rag = Cut.Rag;
    const float Along = Flesh->AlongLimb(Region, C);
    const bool bArm = Region == EAHRegion::ArmL || Region == EAHRegion::ArmR, bNeck = Region == EAHRegion::Neck, bUpper = Along < 1.f;

    // fat isn't the same all the way round, and neither is what the blade left of it
    TArray<float> Thick;
    for (int32 i = 0; i < Round; ++i)
    {
        const float A = 2.f * UE_PI * i / Round;
        const FVector P = C + X * (FMath::Cos(A) * Mean) + Y * (FMath::Sin(A) * Mean);
        const float Cm = (bArm ? 0.34f : bNeck ? 0.30f : 0.62f) * (bUpper ? 1.f : 0.72f) * FMath::Clamp(1.f + 1.0f * MeatRough(P, 0.17f, Seed + 9) + 0.5f * MeatRough(P, 0.7f, Seed + 4), 0.35f, 1.9f);
        Thick.Add(FMath::Clamp(Cm / FMath::Max(R[i], 1.f), 0.03f, 0.17f));
    }
    FVector BoneAt[2];
    float BoneR[2];
    const int32 NumBones = Flesh->Bones(Cut, Region, C, BoneAt, BoneR);

    // How far this point of the meat has drawn back from the cut (cm, negative is in)
    auto Drawn = [&](const FVector& P, float& Tone, float& Edge)
    {
        Belly(Piece->Across(P), Seed, Tone, Edge);
        const float Back = FMath::Lerp(0.06f, 1.0f, Tone * Tone) * 0.62f * Size;
        float H = -Back * MeatEase(0.f, 0.10f, Edge) - 0.20f * Size * (1.f - MeatEase(0.02f, 0.16f, Edge)) + 0.16f * Size * MeatEase(0.05f, 0.55f, Edge);
        H += 0.30f * Size * MeatRough(P, 0.22f / Size, Seed + 8) + 0.07f * MeatRough(P, 2.4f, Seed);
        H += Rag * (2.6f * MeatRough(P, 0.42f, Seed + 50) + 1.3f * MeatRough(P, 1.5f, Seed + 51) - 0.35f) * Size;
        return H;
    };

    FAHMeat M;
    struct FLayer { float F, H, Deep, Blood; };
    // up the inside of the skin first, so that there's never a gap; the skin's own edge, fat, a groove. F: -1 is where the fat ends
    const FLayer Layers[] = { { 0.80f, -1.7f, 0.05f, 0.5f }, { 0.945f, -0.55f, 0.08f, 0.4f }, { 0.978f, -0.13f, 0.02f, 0.2f }, { 0.968f, 0.f, 0.04f, 0.2f }, { 0.955f, 0.02f, 0.15f, 0.3f } };
    const float Rings[] = { 0.985f, 0.93f, 0.87f, 0.81f, 0.75f, 0.69f, 0.63f, 0.57f, 0.51f, 0.45f, 0.39f, 0.33f, 0.27f, 0.21f, 0.15f, 0.09f, 0.04f };
    int32 Prev = INDEX_NONE;
    auto Circle = [&](TFunctionRef<void(int32, const FVector&)> One)
    {
        const int32 First = M.V.Num();
        for (int32 i = 0; i < Round; ++i)
        {
            const float A = 2.f * UE_PI * i / Round;
            One(i, X * FMath::Cos(A) + Y * FMath::Sin(A));
        }
        if (Prev != INDEX_NONE) M.Band(Prev, First, Round, true);
        Prev = First;
    };
    for (const FLayer& L : Layers)
    {
        Circle([&](int32 i, const FVector& D)
        {
            const FVector P = C + D * (R[i] * L.F);
            const float H = L.H + (L.H > -0.5f ? 0.10f * MeatRough(P, 0.8f, Seed) + 0.05f * MeatRough(P, 2.6f, Seed) - Rag * 0.15f : 0.f) + (bFar ? -1.f : 1.f) * Rag * FMath::Max(Jag(C + D * R[i]), L.H > -0.5f ? -9.f : -1.f);
            M.Add(P + O * H, L.Blood + 0.5f * MeatRough(P, 0.45f, Seed + 12), 0.f, L.Deep);
        });
    }
    for (int32 k = 0; k < 2; ++k)           // the fat, to where it ends, and down the side of it
    {
        Circle([&](int32 i, const FVector& D)
        {
            const FVector P = C + D * (R[i] * (0.955f - Thick[i] * (k == 0 ? 0.92f : 1.f)));
            M.Add(P + O * ((k == 0 ? 0.05f * MeatRough(P, 1.4f, Seed) - 0.02f : -0.30f * Size) + (bFar ? -0.7f : 0.7f) * Rag * Jag(C + D * R[i])), 0.35f + 0.8f * MeatRough(P, 0.45f, Seed + 12), 0.f, k == 0 ? 0.16f : 0.30f);
        });
    }
    for (const float F : Rings)
    {
        Circle([&](int32 i, const FVector& D)
        {
            const FVector P = C + D * (R[i] * F * (0.955f - Thick[i]));
            float Tone, Edge;
            float H = Drawn(P, Tone, Edge);
            for (int32 b = 0; b < NumBones; ++b)
            {
                H -= 0.30f * FMath::Exp(-FMath::Square((static_cast<float>(FVector::Dist(P, BoneAt[b])) - BoneR[b]) / 0.5f));
            }
            // it stands in the hollows
            const float Blood = 0.34f + 0.55f * MeatRough(P, 0.30f, Seed + 3) + 0.25f * MeatRough(P, 1.1f, Seed + 7) - 0.35f * H / Size;
            M.Add(P + O * H, Blood, 0.f, 0.52f + 0.36f * (1.f - MeatEase(0.f, 0.14f, Edge)) + 0.10f * MeatRough(P, 1.7f, Seed + 2));
        });
    }
    const int32 Centre = M.Add(C - O * (0.2f * Size), 0.5f, 0.f, 0.6f);
    for (int32 i = 0; i < Round; ++i) M.Tri(Prev + i, Prev + (i + 1) % Round, Centre);

    // bone: chopped most of the way, and then it snapped. It doesn't draw back, so it's what stands out
    for (int32 b = 0; b < NumBones; ++b)
    {
        constexpr int32 n = 24;
        const bool bPipe = bNeck && b == 1;         // the windpipe: rings of gristle, and nothing in it
        const float Lean = Rand.FRandRange(0.f, 2.f * UE_PI), Steep = BoneR[b] * Rand.FRandRange(0.12f, 0.45f) * (1.f + 3.2f * Rag), Up = Rand.FRandRange(0.12f, 0.42f) * (bFar ? 0.5f : 1.f) + Rag * Rand.FRandRange(0.5f, 1.9f);
        struct FRing { float Rad, H, Kind, Blood; bool bTop; };
        const FRing Shape[] = { { 1.06f, -2.0f, 1.f, 0.9f, false }, { 1.03f, -0.5f, 1.f, 0.6f, false }, { 1.f, -0.10f, 1.f, 0.30f, true }, { 0.97f, 0.f, 1.f, 0.15f, true }, { bPipe ? 0.84f : 0.72f, -0.02f, 1.f, 0.2f, true },
            { bPipe ? 0.80f : 0.62f, bPipe ? -0.5f : -0.10f, bPipe ? 0.98f : 0.62f, 0.45f, true }, { bPipe ? 0.76f : 0.45f, bPipe ? -2.2f : -0.24f, 0.5f, 0.8f, true } };
        int32 Was = INDEX_NONE;
        for (const FRing& Ring : Shape)
        {
            const int32 First = M.V.Num();
            for (int32 k = 0; k < n; ++k)
            {
                const float A = 2.f * UE_PI * k / n;
                const FVector Dir2 = X * FMath::Cos(A) + Y * FMath::Sin(A);
                const float Chip = Up + Steep * FMath::Cos(A - Lean) + 0.16f * MeatRough(Dir2 * 2.f, 1.6f, Seed + b) + (0.07f + 1.3f * Rag) * MeatRough(Dir2 * 2.f, 2.3f, Seed + b);
                M.Add(BoneAt[b] + Dir2 * (Ring.Rad * BoneR[b] * (1.f + 0.08f * MeatRough(Dir2 * 3.f, 0.9f, Seed + b))) + O * (Ring.H + (Ring.bTop ? Chip : FMath::Min(Chip, 0.f))), Ring.Blood, Ring.Kind, Ring.Kind < 0.9f ? 0.85f : 0.2f);
            }
            if (Was != INDEX_NONE) M.Band(Was, First, n, true);
            Was = First;
        }
        const int32 Mid = M.Add(BoneAt[b] + O * (Up - (bPipe ? 3.f : 0.28f)), 0.95f, 0.5f, 0.95f);
        for (int32 k = 0; k < n; ++k) M.Tri(Was + k, Was + (k + 1) % n, Mid);
    }
    M.Finish(O);

    // ---- what runs through it. Front, and away from the body's middle (cm from the bone)
    const float Side = C.X > 0. ? 1.f : -1.f;
    const FVector Front = FVector::VectorPlaneProject(FVector::RightVector, Cut.N).GetSafeNormal(), Outer = FVector::VectorPlaneProject(FVector::ForwardVector * Side, Cut.N).GetSafeNormal();
    const FVector Core = NumBones > 1 && !bNeck ? (BoneAt[0] + BoneAt[1]) * 0.5 : NumBones > 0 ? BoneAt[0] : C;
    auto Place = [&](float F, float Q, float Margin)
    {
        // no further out than there's meat
        FVector D = Core + Front * F + Outer * Q - C;
        const float A = FMath::Atan2(static_cast<float>(FVector::DotProduct(D, Y)), static_cast<float>(FVector::DotProduct(D, X)));
        const int32 i = ((FMath::RoundToInt(A / (2.f * UE_PI) * Round) % Round) + Round) % Round;
        const float Room = R[i] * (0.955f - Thick[i]) - Margin;
        return C + D.GetClampedToMaxSize(FMath::Max(Room, 0.5f));
    };
    auto Level = [&](const FVector& P) { float T, E; return P + O * (Drawn(P, T, E) - 0.25f); };
    auto Pipe = [&](const FVector& At, float Rad, EAHTissue What, float Flat, bool bOpen)
    {
        const FVector From = Level(At) - O * 0.6f;
        const float Long = 0.6f + Rand.FRandRange(0.35f, 0.95f) * FMath::Sqrt(Rad / 0.25f) + 0.25f;
        const FVector Lean = (X * Rand.FRandRange(-1.f, 1.f) + Y * Rand.FRandRange(-1.f, 1.f)) * 0.35;
        TArray<FVector> Path;
        TArray<float> Rs;
        for (int32 k = 0; k < 5; ++k)
        {
            const float T = k / 4.f;
            Path.Add(From + O * (Long * T) + Lean * (Long * T * T));
            Rs.Add(Rad * (1.f + 0.10f * MeatRough(Path.Last(), 3.f, Seed)));
        }
        M.Tube(Path, Rs, Flat, What, bOpen ? 0.35f : 0.25f, bOpen, What == Tissue_Artery ? 0.05f : 0.25f);
        if (What == Tissue_Artery) Piece->Vessels.Add(Path.Last());
    };
    auto Strand = [&](const FVector& At, float Long, float Rad, EAHTissue What, float Flat, float Blood)
    {
        const FVector From = Level(At) - O * 0.35f;
        FVector Way = (O + (X * Rand.FRandRange(-1.f, 1.f) + Y * Rand.FRandRange(-1.f, 1.f)) * 0.55).GetSafeNormal(), P = From;
        const FVector Curl = X * Rand.FRandRange(-1.f, 1.f) + Y * Rand.FRandRange(-1.f, 1.f);
        TArray<FVector> Path;
        TArray<float> Rs;
        const int32 Num = FMath::Clamp(FMath::CeilToInt(Long / 0.45f) + 2, 4, 10);
        for (int32 k = 0; k < Num; ++k)
        {
            const float T = static_cast<float>(k) / (Num - 1);
            Path.Add(P);
            Rs.Add(Rad * FMath::Lerp(1.f, What == Tissue_Body ? 0.22f : 0.65f, T) * (1.f + 0.25f * MeatRough(P, 2.2f, Seed + k)));
            Way = (Way + (Curl * 1.5 + X * (0.6f * MeatRough(P, 1.3f, Seed + 60)) + Y * (0.6f * MeatRough(P, 1.3f, Seed + 61))) * (0.9f / Num)).GetSafeNormal();
            P += Way * (Long / (Num - 1));
        }
        M.Tube(Path, Rs, Flat, What, Blood, false, Long * 0.55f);
    };
    const float K = FMath::Clamp(Mean / (bArm ? (bUpper ? 5.2f : 4.2f) : bNeck ? 6.f : bUpper ? 8.6f : 5.6f), 0.55f, 1.3f);
    if (bNeck)
    {
        for (const float S : { -1.f, 1.f })
        {
            Pipe(Place(2.0f, 2.7f * S, 0.5f), 0.33f, Tissue_Artery, 1.f, true);
            Pipe(Place(2.2f, 3.6f * S, 0.6f), 0.44f, Tissue_Nerve, 0.45f, true);           // (a vein has no wall to speak of: it falls in)
            Pipe(Place(1.7f, 3.1f * S, 0.4f), 0.16f, Tissue_Nerve, 1.f, false);
        }
        Pipe(Place(2.4f, 0.2f, 0.6f), 0.62f, Tissue_Tendon, 0.35f, true);                  // and what you swallow with
    }
    else if (bArm && bUpper)
    {
        Pipe(Place(-0.2f * K, -2.1f * K, 0.5f), 0.23f, Tissue_Artery, 1.f, true);
        Pipe(Place(-0.7f * K, -2.4f * K, 0.5f), 0.22f, Tissue_Nerve, 0.5f, true);
        Pipe(Place(0.3f * K, -2.5f * K, 0.4f), 0.17f, Tissue_Nerve, 1.f, false);
        Pipe(Place(-1.7f * K, 0.7f * K, 0.4f), 0.16f, Tissue_Nerve, 1.f, false);
    }
    else if (bArm)
    {
        Pipe(Place(1.5f * K, 1.5f * K, 0.4f), 0.16f, Tissue_Artery, 1.f, true);
        Pipe(Place(1.2f * K, -1.6f * K, 0.4f), 0.17f, Tissue_Artery, 1.f, true);
        Pipe(Place(1.3f * K, 0.f, 0.4f), 0.16f, Tissue_Nerve, 1.f, false);
    }
    else if (bUpper)
    {
        Pipe(Place(1.4f * K, -3.4f * K, 0.7f), 0.38f, Tissue_Artery, 1.f, true);
        Pipe(Place(0.7f * K, -3.9f * K, 0.7f), 0.44f, Tissue_Nerve, 0.5f, true);
        Pipe(Place(-4.0f * K, 0.3f * K, 0.8f), 0.46f, Tissue_Nerve, 0.6f, false);
    }
    else
    {
        Pipe(Place(-2.0f * K, -0.8f * K, 0.5f), 0.19f, Tissue_Artery, 1.f, true);
        Pipe(Place(0.6f * K, 1.6f * K, 0.4f), 0.15f, Tissue_Artery, 1.f, true);
        Pipe(Place(-2.3f * K, -0.3f * K, 0.5f), 0.20f, Tissue_Nerve, 1.f, false);
        if (Along > 1.45f) Pipe(Place(-9.f, 0.f, 0.45f), 0.52f, Tissue_Tendon, 0.55f, false);      // the one at the back of the heel
    }
    // tendons where the muscles come together, shreds of muscle anywhere
    const float Joint = FMath::Max(1.f - FMath::Abs(Along - 1.f) / 0.24f, bNeck ? 0.f : MeatEase(1.45f, 1.8f, Along));
    const int32 Cords = FMath::RoundToInt(FMath::Lerp(1.6f, 8.f, FMath::Clamp(Joint, 0.f, 1.f)) * (1.f + 1.6f * Rag)), Shreds = FMath::RoundToInt((3.f + 3.2f * Size) * (1.f + 2.2f * Rag));
    for (int32 k = 0; k < Cords; ++k)
    {
        const float A = Rand.FRandRange(0.f, 2.f * UE_PI), Q = Mean * Rand.FRandRange(0.40f, 0.72f);
        Strand(Place(FMath::Cos(A) * Q, FMath::Sin(A) * Q, 0.4f), Rand.FRandRange(0.5f, 1.9f) * (1.f + 0.7f * Rag), Rand.FRandRange(0.10f, 0.24f) * FMath::Sqrt(Size), Tissue_Tendon, 0.5f, Rand.FRandRange(0.1f, 0.6f));
    }
    for (int32 k = 0; k < Shreds; ++k)
    {
        const float A = Rand.FRandRange(0.f, 2.f * UE_PI), Q = Mean * Rand.FRandRange(0.35f, 0.88f);
        Strand(Place(FMath::Cos(A) * Q, FMath::Sin(A) * Q, 0.25f), Rand.FRandRange(0.35f, 1.3f) * (1.f + 1.5f * Rag), Rand.FRandRange(0.10f, 0.26f) * (1.f + 0.9f * Rag) * FMath::Sqrt(Size), Tissue_Body, 0.6f, Rand.FRandRange(0.3f, 0.8f));
    }
    Piece->Show(M, Region, Mean * 1.4f + 4.f, Seed);
    return Piece;
}

// ------------------------------------------------------------------ the inside of a cut

UAHFleshPiece* UAHFleshPiece::Open(USkinnedMeshComponent* Body, FAHGash& Gash, int32 Seed)
{
    UAHFleshPiece* Piece = Make(Body, Gash.Bone, false);
    if (Piece)
    {
        Piece->Reshape(Gash, Seed);
    }
    return Piece;
}

float FAHGash::RibAt(const FVector& P)
{
    // They come round from the back, lower and lower towards the front, and turn up again to the breastbone
    const double Aside = FMath::Abs(P.X);
    const double Slope = P.Z + 0.42 * Aside * MeatEase(2.f, 12.f, static_cast<float>(Aside)) + 0.30 * P.Y - 0.10 * Aside;
    if (P.Z < 113. + 0.55 * FMath::Max(0., 11. - Aside) || P.Z > 142.) return 9.f;
    const double K = Slope / 3.3;
    return static_cast<float>(FMath::Abs(K - FMath::RoundToDouble(K)) * 3.3);
}

bool FAHGash::IsBelly(const FVector& P)
{
    return P.Z > 90. && P.Z < 113. + 0.55 * FMath::Max(0., 11. - FMath::Abs(P.X)) && P.Y > -4. && FMath::Abs(P.X) < 14.;
}

void UAHFleshPiece::Reshape(FAHGash& G, int32 Seed)
{
    constexpr int32 Rows = 35, Columns = 27, Steps = 3;
    const FAHFlesh* Flesh = FAHFlesh::Get();
    if (!Flesh)
    {
        return;
    }
    constexpr float Aside[Steps] = { 0.7f, 1.6f, 3.4f };        // how far to either side
    constexpr int32 Lines = 1 + 2 * Steps;
    if (G.Edge.Num() != Rows * (Lines + 1))
    {
        // Where the skin is all the way along it and to either side. Past the end of something round there isn't any: it stops at the last there was
        G.Edge.SetNum(Rows * (Lines + 1));
        const TArray<FAHFlesh::FTri> Here = Flesh->Around(G.Region, G.P, G.Half + 7.f);
        const int32 Mid = Rows / 2;
        for (int32 Step = 0; Step < Rows; ++Step)
        {
            const int32 i = Step % 2 ? Mid + (Step + 1) / 2 : Mid - Step / 2, Last = Step == 0 ? i : i > Mid ? i - 1 : i + 1;
            FAHFlesh::FSpot S;
            const FVector Q = G.P + G.Along * (G.Half * (2.f * i / (Rows - 1) - 1.f)) - G.In * 7.;
            const float Far = 12.5f + G.Depth;
            const bool bHere = Flesh->Ray(Here, Q, G.In, Far, S);
            G.Edge[i] = bHere ? S.P : Step == 0 ? G.P : G.Edge[Last];
            G.Edge[Rows * Lines + i] = bHere ? S.N : Step == 0 ? -G.In : G.Edge[Rows * Lines + Last];
            for (int32 Side = 0; Side < 2; ++Side)
            {
                FVector Was = G.Edge[i];
                for (int32 n = 0; n < Steps; ++n)
                {
                    const float Off = Side == 0 ? -Aside[n] : Aside[n], Step2 = Aside[n] - (n > 0 ? Aside[n - 1] : 0.f);
                    // (round the edge of something it can go in a long way: under the breast, say)
                    const bool bOn = bHere && Flesh->Ray(Here, Q + G.B * Off, G.In, Far, S) && FVector::Dist(S.P, Was) < Step2 * 3.f + 1.f;
                    Was = bOn ? S.P : Was + G.B * (Side == 0 ? -Step2 : Step2);
                    G.Edge[Rows * (1 + Side * Steps + n) + i] = Was;
                }
            }
        }
    }
    auto SkinAt = [&](int32 i, float Off)
    {
        const float A = FMath::Min(FMath::Abs(Off), Aside[Steps - 1]);
        int32 n = 0;
        while (n < Steps - 1 && A > Aside[n]) ++n;
        const float From = n > 0 ? Aside[n - 1] : 0.f;
        const int32 First = 1 + (Off < 0.f ? 0 : Steps);
        return FMath::Lerp(n > 0 ? G.Edge[Rows * (First + n - 1) + i] : G.Edge[i], G.Edge[Rows * (First + n) + i], (A - From) / (Aside[n] - From));
    };
    FAHCut Plane;
    Plane.N = G.B;
    Plane.D = static_cast<float>(FVector::DotProduct(G.B, G.P));
    FVector BoneAt[2];
    float BoneR[2];
    const int32 NumBones = Flesh->Bones(Plane, G.Region, G.P + G.In * G.Depth, BoneAt, BoneR);
    const bool bTrunk = G.Region == EAHRegion::Trunk, bSkull = G.Region == EAHRegion::Head, bBelly = bTrunk && FAHGash::IsBelly(G.P);
    const FVector Axis = Flesh->LimbDir(G.Region, G.P);
    Middle = G.P;
    Out = -G.In;
    Frame(!bTrunk ? Axis : bBelly ? FVector(FMath::Abs(G.P.X) > 6. ? (G.P.X > 0. ? -0.55 : 0.55) : 0.05, 0., 1.) : FVector(G.P.X > 0. ? 0.9 : -0.9, 0., 0.42));
    // how thick the fat is here
    const float Fat = (bSkull ? 0.16f : bBelly ? 1.05f : bTrunk ? 0.62f : G.Region == EAHRegion::LegL || G.Region == EAHRegion::LegR ? 0.55f : 0.34f);

    FAHMeat M;
    int32 Prev = INDEX_NONE;
    for (int32 i = 0; i < Rows; ++i)
    {
        const float S = 2.f * i / (Rows - 1) - 1.f;
        const FVector Skin = G.Edge[Rows * Lines + i];
        // (under a fold the skin faces down: straight in is what's behind it)
        const FVector Under = bTrunk ? (G.In * 0.75 - Skin * 0.25).GetSafeNormal() : -Skin;
        const float Room = FMath::Max(0.f, 1.f - S * S);
        const float Wide = G.Gape * FMath::Pow(Room, 0.6f), Down = G.Depth * FMath::Pow(Room, 0.55f);
        const int32 First = M.V.Num();
        for (int32 j = 0; j < Columns; ++j)
        {
            const bool bSkirt = j == 0 || j == Columns - 1;
            const float Q = FMath::Clamp(2.f * (j - 1) / (Columns - 3) - 1.f, -1.f, 1.f), A = FMath::Abs(Q);
            FVector P;
            float Deep, Blood, Kind = 0.f, What = 0.f;
            if (bSkirt)
            {
                // and on under it, so that there's something behind the edge from wherever you look
                P = SkinAt(i, FMath::Sign(Q) * (Wide + (bTrunk ? 1.5f : 1.0f))) + Under * FMath::Min(1.1f, 0.4f + Down * 0.5f);
                Deep = 0.5f;
                Blood = 0.6f;
            }
            else if (A > 0.95f)
            {
                // under the skin at either side
                P = SkinAt(i, FMath::Sign(Q) * (Wide + 0.32f)) + Under * 0.30;
                Deep = 0.02f;
                Blood = 0.4f;
            }
            else
            {
                const float K = A / 0.95f;
                P = SkinAt(i, Q / 0.95f * (Wide + 0.10f));
                const float In = Down * FMath::Pow(1.f - FMath::Pow(K, 2.6f), 0.8f);
                const float Lard = FMath::Min(Fat * (1.f + 0.5f * MeatRough(P, 0.35f, Seed + 5)), G.Depth * 0.45f);
                Deep = In < 0.17f ? 0.02f : In < 0.17f + Lard ? 0.15f : 0.52f;
                Blood = 0.10f + 0.40f * MeatEase(0.4f, 3.5f, In) + 0.45f * MeatRough(P + G.In * In, 0.6f, Seed + 2);
                // the walls bulge back in: muscle that isn't held any more, each belly by itself
                float Tone = 0.5f, Edge = 1.f;
                const FVector Wall = P + G.In * In;
                Belly(Across(Wall), Seed, Tone, Edge);
                const float Meat = MeatEase(0.17f + Lard, 0.5f + Lard, In);
                const float Bulge = Meat * (0.34f * (Tone - 0.35f) + 0.22f * MeatEase(0.f, 0.4f, Edge) - 0.16f) - (1.f - Meat) * 0.05f * MeatRough(P, 1.6f, Seed);
                P = Wall + G.B * (-FMath::Sign(Q) * Bulge * FMath::Min(1.f, 3.f * (1.f - K)) * FMath::Min(1.f, Wide * 1.6f)) - Skin * 0.10 + G.In * (0.10f * MeatRough(Wall, 2.2f, Seed) * FMath::Min(1.f, In));
                if (Meat > 0.5f) Deep = 0.52f + 0.30f * (1.f - MeatEase(0.f, 0.12f, Edge));
                for (int32 b = 0; b < NumBones; ++b)
                {
                    // the bone runs along the limb: how far is this from the middle of it?
                    const FVector Off = FVector::VectorPlaneProject(P - BoneAt[b], Axis);
                    const float Far = static_cast<float>(Off.Size());
                    if (Far < BoneR[b] + 0.12f)
                    {
                        // it stops the blade, nearly: a notch in it
                        P += Off.GetSafeNormal(UE_SMALL_NUMBER, -G.In) * FMath::Max(0.f, BoneR[b] * 0.86f - Far);
                        Kind = 1.f;
                        Deep = 0.2f;
                        Blood = 0.25f + 0.4f * MeatRough(P, 2.f, Seed);
                    }
                }
                if (bSkull && In > 0.45f)
                {
                    // through the bone, and it's dark in there
                    Kind = In < 1.15f ? 1.f : 0.5f;
                    Deep = In < 1.15f ? 0.2f : 0.95f;
                    Blood = In < 1.15f ? 0.35f + 0.5f * MeatRough(P, 2.f, Seed) : 1.f;
                }
                if (bTrunk && !bBelly && In > Lard + 0.55f)
                {
                    const float Rib = FAHGash::RibAt(P), Top = Lard + 0.85f;
                    if (Rib < 0.68f)
                    {
                        // over it, not through it
                        const float Over = Top + 0.55f * FMath::Square(Rib / 0.68f);
                        if (In > Over)
                        {
                            P -= G.In * (In - Over);
                            Kind = 1.f;
                            Deep = 0.2f;
                            Blood = 0.18f + 0.5f * MeatRough(P, 1.1f, Seed);
                        }
                    }
                    else if (In > Top + 1.0f)
                    {
                        What = Tissue_Lung;
                        Blood = 0.25f + 0.4f * MeatRough(P, 0.8f, Seed);
                    }
                }
                if (bBelly && In > Lard + 1.7f)
                {
                    // through the wall: loops of gut, one lying against the next
                    What = Tissue_Gut;
                    const FVector2f At = Across(P);
                    const float Line = At.Y / 2.3f + 0.35f * FMath::Sin(At.X * 0.8f + Seed), Frac = Line - FMath::RoundToFloat(Line);
                    P -= G.In * (0.95f * FMath::Sqrt(FMath::Max(0.f, 1.f - 4.f * Frac * Frac)));
                    Blood = 0.15f + 0.8f * FMath::Square(2.f * Frac) + 0.3f * MeatRough(P, 0.7f, Seed);
                }
            }
            if (G.Half < 0.8f)
            {
                Blood += 0.55f;         // a bullet hole fills up at once
            }
            M.Add(P, Blood, Kind, Deep, What);
        }
        if (Prev != INDEX_NONE) M.Band(Prev, First, Columns, false);
        Prev = First;
    }
    M.Finish(-G.In);

    // a few threads still go across from one side to the other
    FRandomStream Rand(Seed);
    const int32 Threads = G.Depth > 1.2f ? FMath::Clamp(FMath::RoundToInt(G.Half * 0.7f), 1, 7) : 0;
    for (int32 k = 0; k < Threads; ++k)
    {
        const int32 i = FMath::Clamp(FMath::RoundToInt(Rand.FRandRange(0.12f, 0.88f) * (Rows - 1)), 1, Rows - 2);
        const float S = 2.f * i / (Rows - 1) - 1.f, Room = FMath::Max(0.f, 1.f - S * S);
        const float Wide = G.Gape * FMath::Pow(Room, 0.6f) + 0.12f, In = FMath::Min(G.Depth * Room * Rand.FRandRange(0.25f, 0.7f), 2.2f);
        const bool bAcross = Rand.FRand() < 0.55f;
        const FVector A = SkinAt(i, -Wide) + G.In * In, B = SkinAt(FMath::Clamp(i + (Rand.FRand() < 0.5f ? 1 : -1), 0, Rows - 1), bAcross ? Wide : Wide * Rand.FRandRange(-0.4f, 0.3f)) + G.In * (In - (bAcross ? 0.f : 0.5f));
        TArray<FVector> Path;
        TArray<float> Rs;
        const float Rad = Rand.FRandRange(0.035f, 0.10f);
        for (int32 q = 0; q < 6; ++q)
        {
            const float T = q / 5.f;
            Path.Add(FMath::Lerp(A, B, T) + G.In * (0.25f * FMath::Sin(T * UE_PI)));
            Rs.Add(Rad * (1.f - 0.55f * FMath::Sin(T * UE_PI)));
        }
        M.Tube(Path, Rs, 0.6f, Rand.FRand() < 0.4f ? Tissue_Tendon : Tissue_Body, Rand.FRandRange(0.2f, 0.7f), false, bAcross ? 0.f : 0.3f);
    }
    Vessels.Reset();
    Vessels.Add(G.P + G.In * (G.Depth * 0.5f));
    Show(M, G.Region, G.Half + 4.f, Seed);
}
