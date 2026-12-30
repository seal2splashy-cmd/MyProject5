#include "AHMotion.h"

#include "Animation/AnimSequence.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace AHMotionLocal
{
    static const TCHAR* const MotionNames[FAHMotion::NumBones] =
    {
        TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05"), TEXT("neck_01"), TEXT("neck_02"), TEXT("head"),
        TEXT("clavicle_l"), TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("clavicle_r"), TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"),
        TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("ball_l"), TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), TEXT("ball_r")
    };

    /** The same one on the other side. */
    static int32 MotionAcross(int32 i)
    {
        return i < 9 ? i : i < 13 ? i + 4 : i < 17 ? i - 4 : i < 21 ? i + 4 : i - 4;
    }

    /** All of them, once. A list of its own things, so nobody's pointer goes stale. */
    static const TMap<FName, TUniquePtr<FAHMotion>>& MotionLibrary()
    {
        static TMap<FName, TUniquePtr<FAHMotion>> All;
        static bool bRead = false;
        if (bRead) return All;
        bRead = true;
        const FString File = FPaths::ProjectContentDir() / TEXT("Moves/AH_Moves.bin");
        TArray<uint8> Bytes;
        if (!FFileHelper::LoadFileToArray(Bytes, *File) || Bytes.Num() < 12 || FMemory::Memcmp(Bytes.GetData(), "AHM1", 4) != 0)
        {
            UE_LOG(LogTemp, Warning, TEXT("[AHMotion] no moves in %s: everybody keeps the old walk"), *File);
            return All;
        }
        int64 At = 4;
        const auto Read = [&](void* To, int64 Size)
        {
            if (At + Size > Bytes.Num()) return false;
            FMemory::Memcpy(To, Bytes.GetData() + At, Size);
            At += Size;
            return true;
        };
        uint32 Count = 0, Bones = 0;
        Read(&Count, 4);
        Read(&Bones, 4);
        if (Bones != static_cast<uint32>(FAHMotion::NumBones))
        {
            UE_LOG(LogTemp, Warning, TEXT("[AHMotion] %s is for a different body"), *File);
            return All;
        }
        for (uint32 i = 0; i < Count; ++i)
        {
            ANSICHAR Name[25] = {};
            uint32 Num = 0, Flags = 0;
            TUniquePtr<FAHMotion> M = MakeUnique<FAHMotion>();
            if (!Read(Name, 24) || !Read(&M->Fps, 4) || !Read(&Num, 4) || !Read(&Flags, 4) || !Read(&M->CmS, 4) || !Read(&M->Leg, 4) || !Read(M->Marks, 16)) break;
            M->Name = FName(ANSI_TO_TCHAR(Name));
            M->Frames = static_cast<int32>(Num);
            M->bLoop = (Flags & 1u) != 0;
            M->bFours = (Flags & 2u) != 0;
            M->Data.SetNumUninitialized(M->Frames * FAHMotion::Stride);
            if (M->Frames < 2 || !Read(M->Data.GetData(), static_cast<int64>(M->Data.Num()) * 2)) break;
            double Over = 0.;
            for (int32 f = 0; f < M->Frames; ++f)
            {
                const int16* q = M->Data.GetData() + f * FAHMotion::Stride + 5 * 4;            // spine_05
                const FVector Up = FQuat(q[0] / 32767., q[1] / 32767., q[2] / 32767., q[3] / 32767.).GetNormalized().GetUpVector();
                Over += FMath::RadiansToDegrees(FMath::Atan2(Up.Y, FMath::Max(Up.Z, 0.05)));
            }
            M->Stoop = static_cast<float>(Over / M->Frames);
            const FName Key = M->Name;
            All.Add(Key, MoveTemp(M));
        }
        UE_LOG(LogTemp, Log, TEXT("[AHMotion] %d moves"), All.Num());
        return All;
    }

    /** Which two frames, and how far between them. */
    static float MotionBetween(const FAHMotion& M, float Seconds, const int16*& A, const int16*& B)
    {
        float F = Seconds * M.Fps;
        int32 i, j;
        if (M.bLoop)
        {
            F = FMath::Fmod(F, static_cast<float>(M.Frames));
            if (F < 0.f) F += static_cast<float>(M.Frames);
            i = FMath::Clamp(FMath::FloorToInt32(F), 0, M.Frames - 1);
            j = (i + 1) % M.Frames;
        }
        else
        {
            F = FMath::Clamp(F, 0.f, static_cast<float>(M.Frames - 1));
            i = FMath::Clamp(FMath::FloorToInt32(F), 0, M.Frames - 1);
            j = FMath::Min(i + 1, M.Frames - 1);
        }
        A = M.Data.GetData() + i * FAHMotion::Stride;
        B = M.Data.GetData() + j * FAHMotion::Stride;
        return FMath::Clamp(F - static_cast<float>(i), 0.f, 1.f);
    }
}
using namespace AHMotionLocal;

float FAHMove::Length() const
{
    return Motion ? Motion->Length() : Clip ? Clip->GetPlayLength() : 0.f;
}

float FAHMotion::SpeedAt(float Seconds) const
{
    if (Frames < 2) return CmS;
    const int16* A = nullptr;
    const int16* B = nullptr;
    const float T = MotionBetween(*this, Seconds, A, B);
    return FMath::Lerp(static_cast<float>(A[NumBones * 4 + 3]), static_cast<float>(B[NumBones * 4 + 3]), T);
}

const FAHMotion* AHMotion::Find(FName Name)
{
    check(IsInGameThread());
    const TUniquePtr<FAHMotion>* It = MotionLibrary().Find(Name);
    return It ? It->Get() : nullptr;
}

const TCHAR* AHMotion::BoneName(int32 Index)
{
    return MotionNames[FMath::Clamp(Index, 0, FAHMotion::NumBones - 1)];
}

void AHMotion::Sample(const FAHMotion& Motion, float Seconds, bool bMirror, FAHMotionPose& Out)
{
    const int16* A = nullptr;
    const int16* B = nullptr;
    const float T = MotionBetween(Motion, Seconds, A, B);
    constexpr double One = 1. / 32767.;
    for (int32 i = 0; i < FAHMotion::NumBones; ++i)
    {
        const int16* a = A + i * 4;
        const int16* b = B + i * 4;
        const FQuat Qa(a[0] * One, a[1] * One, a[2] * One, a[3] * One), Qb(b[0] * One, b[1] * One, b[2] * One, b[3] * One);
        FQuat Q = FQuat::FastLerp(Qa, Qb, static_cast<double>(T)).GetNormalized();
        if (bMirror) Q = FQuat(Q.X, -Q.Y, -Q.Z, Q.W);
        Out.Turn[bMirror ? MotionAcross(i) : i] = Q;
    }
    const int16* x = A + FAHMotion::NumBones * 4;
    const int16* y = B + FAHMotion::NumBones * 4;
    const auto Mm = [&](int32 k) { return FMath::Lerp(static_cast<float>(x[k]), static_cast<float>(y[k]), T) * 0.1f; };
    Out.Sway = FVector2D(bMirror ? -Mm(0) : Mm(0), Mm(1));
    Out.Low = Mm(2);
    Out.HandZ[bMirror ? 1 : 0] = Mm(4);
    Out.HandZ[bMirror ? 0 : 1] = Mm(5);
}
