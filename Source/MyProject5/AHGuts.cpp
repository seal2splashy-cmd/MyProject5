// AHGuts.cpp

#include "AHGuts.h"
#include "AHFlesh.h"
#include "AHFxComponent.h"
#include "AHLimbs.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"

namespace
{
    constexpr int32 GutPoints = 30, GutSides = 9;
    constexpr float GutStep = 1.f / 90.f;
}

UAHGutsComponent::UAHGutsComponent(const FObjectInitializer& Init) : Super(Init)
{
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetCanEverAffectNavigation(false);
    SetGenerateOverlapEvents(false);
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
    SetUsingAbsoluteLocation(true);
    SetUsingAbsoluteRotation(true);
    SetUsingAbsoluteScale(true);
}

UAHGutsComponent* UAHGutsComponent::Spill(USkeletalMeshComponent* InBody, UAHFleshPiece* From, const FVector& Along, float HalfLength)
{
    AActor* Owner = InBody ? InBody->GetOwner() : nullptr;
    if (!Owner || !From)
    {
        return nullptr;
    }
    UAHGutsComponent* G = NewObject<UAHGutsComponent>(Owner, NAME_None, RF_Transient);
    G->SetupAttachment(InBody);
    G->Body = InBody;
    G->Hole = From;
    G->SetMaterial(0, From->GetMaterial(0));
    G->CastShadow = InBody->CastShadow;
    G->LightingChannels = InBody->LightingChannels;
    G->RegisterComponent();
    G->SetWorldTransform(FTransform::Identity);
    G->AddTickPrerequisiteComponent(From);
    G->AlongLocal = InBody->GetComponentTransform().InverseTransformVectorNoScale(Along).GetSafeNormal();
    const FVector Start = From->GetMiddle(), Out = From->GetOut();
    const int32 Num = HalfLength > 6.5f ? 3 : 2;
    for (int32 i = 0; i < Num; ++i)
    {
        FLoop& L = G->Loops.AddDefaulted_GetRef();
        L.Seed = FMath::FRandRange(0.f, 40.f);
        L.Most = FMath::FRandRange(46.f, 105.f);
        L.Out = FMath::FRandRange(5.f, 11.f);
        L.Thick = FMath::FRandRange(1.10f, 1.45f);
        L.Apart = (Num == 1 ? 0.f : (i / (Num - 1.f) * 2.f - 1.f)) * FMath::Max(HalfLength * 0.45f, 1.f);
        L.Points.SetNum(GutPoints);
        for (int32 k = 0; k < GutPoints; ++k)
        {
            const float T = static_cast<float>(k) / (GutPoints - 1);
            FPoint& P = L.Points[k];
            P.P = Start + Along * (L.Apart + (T - 0.5f) * 1.6f) + Out * (L.Out * 0.45f * FMath::Sin(T * UE_PI)) + FMath::VRand() * 0.1f;
            P.Was = P.P - Out * (70.f * GutStep * FMath::Sin(T * UE_PI));
        }
    }
    G->Draw();
    return G;
}

void UAHGutsComponent::Step(float H)
{
    const USkeletalMeshComponent* Skel = Body.Get();
    const UAHFleshPiece* From = Hole.Get();
    UWorld* World = GetWorld();
    if (!Skel || !World)
    {
        return;
    }
    const FVector Along = Skel->GetComponentTransform().TransformVectorNoScale(AlongLocal);
    const FVector Mouth = From ? From->GetMiddle() : Skel->GetSocketLocation(TEXT("spine_02")), Out = From ? From->GetOut() : Along;
    // the body itself, roughly: it slides off it, not into it
    struct FBall { FVector A, B; float R; };
    auto At = [Skel](const TCHAR* Bone) { return Skel->GetSocketLocation(Bone); };
    const FBall Balls[] = { { At(TEXT("pelvis")), At(TEXT("spine_03")), 10.5f }, { At(TEXT("thigh_l")), At(TEXT("calf_l")), 8.f }, { At(TEXT("thigh_r")), At(TEXT("calf_r")), 8.f } };
    FCollisionQueryParams Params(SCENE_QUERY_STAT(Guts), false, GetOwner());
    const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
    for (FLoop& L : Loops)
    {
        const FVector Ends[2] = { Mouth + Along * (L.Apart - 0.8f) - Out * 0.8, Mouth + Along * (L.Apart + 0.8f) - Out * 0.8 };
        // how hard it's being pulled at: more of it follows
        const double Taut = (FVector::Dist(L.Points[0].P, L.Points[3].P) + FVector::Dist(L.Points[GutPoints - 1].P, L.Points[GutPoints - 4].P)) / (6. * L.Out / (GutPoints - 1));
        const float Slip = Age < 2.4f ? FMath::Lerp(20.f, 5.f, Age / 2.4f) : 0.6f;
        L.Out = FMath::Min(L.Most, L.Out + H * (Slip + 70.f * static_cast<float>(FMath::Max(0., Taut - 1.04))));
        const double Rest = L.Out / (GutPoints - 1);
        for (int32 k = 1; k < GutPoints - 1; ++k)
        {
            FPoint& P = L.Points[k];
            const FVector V = (P.P - P.Was) * 0.985;
            P.Was = P.P;
            P.P += V.GetClampedToMaxSize(12.) + FVector(0., 0., -980. * H * H);
        }
        for (int32 Pass = 0; Pass < 9; ++Pass)
        {
            L.Points[0].P = Ends[0];
            L.Points[GutPoints - 1].P = Ends[1];
            for (int32 k = 0; k + 1 < GutPoints; ++k)
            {
                FVector& A = L.Points[k].P;
                FVector& B = L.Points[k + 1].P;
                const FVector D = B - A;
                const double Long = FMath::Max(D.Size(), 1.e-3);
                const FVector Fix = D * ((Long - Rest) / Long * 0.5);
                A += Fix;
                B -= Fix;
            }
            // it doesn't fold sharper than it's thick
            for (int32 k = 0; k + 3 < GutPoints; ++k)
            {
                FVector& A = L.Points[k].P;
                FVector& B = L.Points[k + 3].P;
                const FVector D = B - A;
                const double Long = FMath::Max(D.Size(), 1.e-3), Least = FMath::Min(L.Thick * 1.7, Rest * 2.4);
                if (Long < Least)
                {
                    const FVector Fix = D * ((Long - Least) / Long * 0.3);
                    A += Fix;
                    B -= Fix;
                }
            }
        }
        for (int32 k = 2; k < GutPoints - 2; ++k)
        {
            FPoint& P = L.Points[k];
            for (const FBall& Ball : Balls)
            {
                const FVector On = FMath::ClosestPointOnSegment(P.P, Ball.A, Ball.B), D = P.P - On;
                const double Far = D.Size(), Need = Ball.R + L.Thick;
                if (Far < Need && Far > 0.1)
                {
                    P.P = On + D * (Need / Far);
                    P.Was = FMath::Lerp(P.Was, P.P, 0.35);
                }
            }
        }
    }
    // the floor: every other point, every other time
    Left += 1.f;
    for (FLoop& L : Loops)
    {
        for (int32 k = 1 + (static_cast<int32>(Left) & 1); k < GutPoints - 1; k += 2)
        {
            FPoint& P = L.Points[k];
            FHitResult Hit;
            if (World->LineTraceSingleByObjectType(Hit, P.P + FVector(0., 0., 14.), P.P - FVector(0., 0., L.Thick), Solid, Params) && !Hit.bStartPenetrating)
            {
                for (int32 n = k; n < FMath::Min(k + 2, GutPoints - 1); ++n)
                {
                    FPoint& On = L.Points[n];
                    const double Lie = Hit.ImpactPoint.Z + L.Thick * 0.82;
                    if (On.P.Z < Lie)
                    {
                        // it's wet, but it's heavy
                        On.P.Z = Lie;
                        On.Was = FVector(FMath::Lerp(On.Was.X, On.P.X, 0.22), FMath::Lerp(On.Was.Y, On.P.Y, 0.22), On.P.Z);
                    }
                }
            }
        }
    }
}

void UAHGutsComponent::Draw()
{
    TArray<FVector> V, N;
    TArray<int32> I;
    TArray<FVector2D> UV0, UV1, UV2;
    TArray<FLinearColor> C;
    Lowest = FVector(0., 0., 1.e9);
    for (const FLoop& L : Loops)
    {
        const int32 First = V.Num();
        FVector U = FVector::UpVector;
        double Far = 0.;
        const FVector Last = L.Points[GutPoints - 1].P;
        for (int32 k = 0; k < GutPoints; ++k)
        {
            const FVector P = L.Points[k].P;
            if (P.Z < Lowest.Z) Lowest = P;
            const FVector Way = (L.Points[FMath::Min(k + 1, GutPoints - 1)].P - L.Points[FMath::Max(k - 1, 0)].P).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
            U = FVector::VectorPlaneProject(U, Way).GetSafeNormal(UE_SMALL_NUMBER, FVector::CrossProduct(Way, FVector::RightVector).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector));
            const FVector W = FVector::CrossProduct(Way, U);
            if (k > 0) Far += FVector::Dist(P, L.Points[k - 1].P);
            // drawn in and blown up along its length, and it moves, slowly, for a while
            const float T = static_cast<float>(Far) * 0.42f + L.Seed;
            const float Alive = FMath::Exp(-Age / 14.f);
            const float R = L.Thick * (1.f + 0.17f * FMath::PerlinNoise1D(T * 1.4f) + 0.13f * FMath::Sin(T * 2.6f + Age * 0.9f * Alive) * (0.5f + 0.5f * Alive)) * (k == 0 || k == GutPoints - 1 ? 0.7f : 1.f);
            for (int32 s = 0; s <= GutSides; ++s)
            {
                const float A = 2.f * UE_PI * s / GutSides;
                const FVector D = U * FMath::Cos(A) + W * FMath::Sin(A);
                V.Add(P + D * R);
                N.Add(D);
                if (!bMade)
                {
                    UV0.Add(FVector2D(FMath::Cos(A) * 1.3f, FMath::Sin(A) * 1.3f));
                    UV1.Add(FVector2D(k * 1.6f, 4.));
                    UV2.Add(FVector2D(FMath::FloorToFloat(L.Seed), 0.));
                    C.Add(FLinearColor(0.42f + 0.35f * FMath::PerlinNoise1D(T * 0.8f + 9.f), 0.f, 0.5f, 1.f));
                }
            }
        }
        if (!bMade)
        {
            for (int32 k = 0; k + 1 < GutPoints; ++k)
            {
                for (int32 s = 0; s < GutSides; ++s)
                {
                    const int32 a = First + k * (GutSides + 1) + s, b = a + GutSides + 1;
                    // (turned the way Finish turns the rest of the meat: front is where the normals are)
                    I.Append({ a, a + 1, b + 1, a, b + 1, b });
                }
            }
        }
    }
    if (!bMade)
    {
        const FVector F = FVector::CrossProduct(V[I[2]] - V[I[0]], V[I[1]] - V[I[0]]);
        if (FVector::DotProduct(F, N[I[0]]) < 0.)
        {
            for (int32 i = 0; i + 2 < I.Num(); i += 3) Swap(I[i + 1], I[i + 2]);
        }
        CreateMeshSection_LinearColor(0, V, I, N, UV0, UV1, UV2, TArray<FVector2D>(), C, TArray<FProcMeshTangent>(), false, false);
        bMade = true;
    }
    else
    {
        UpdateMeshSection_LinearColor(0, V, N, TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>());
    }
}

void UAHGutsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    Age += DeltaTime;
    const USkeletalMeshComponent* Skel = Body.Get();
    if (!Skel || Loops.Num() == 0)
    {
        return;
    }
    if (!Skel->WasRecentlyRendered(0.5f) && !WasRecentlyRendered(0.5f))
    {
        return;
    }
    Still += FMath::Min(DeltaTime, 0.05f);
    int32 Steps = 0;
    while (Still >= GutStep && Steps++ < 5)
    {
        Still -= GutStep;
        Step(GutStep);
    }
    if (Steps > 0) Draw();
    NextDrip -= DeltaTime;
    if (NextDrip <= 0.f && Age < 40.f)
    {
        NextDrip = FMath::FRandRange(0.25f, 0.9f) * (1.f + Age * 0.06f);
        const FLoop& L = Loops[FMath::RandRange(0, Loops.Num() - 1)];
        if (UAHFxComponent* Fx = AHLimbs::Fx(this))
        {
            Fx->Blood(L.Points[FMath::RandRange(3, GutPoints - 4)].P - FVector(0., 0., L.Thick), FVector(0., 0., -15.), 1, 0.3f);
        }
    }
}
