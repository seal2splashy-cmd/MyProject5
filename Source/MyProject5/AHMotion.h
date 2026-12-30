#pragma once

#include "CoreMinimal.h"

/**
 * How somebody moved, once: a walk, a wait, a blow. Cut out of motion capture by Tools/mocap/make_moves.py into Content/Moves/AH_Moves.bin.
 * What's kept is how far each bone had TURNED from where it rests, so it fits anybody on the MetaHuman skeleton, however tall; and how fast
 * the floor was going by at every moment, so whoever's wearing it can be moved like that and their feet don't slide.
 */
struct MYPROJECT5_API FAHMotion
{
    static constexpr int32 NumBones = 25;
    static constexpr int32 Stride = NumBones * 4 + 6;

    FName Name;
    float Fps = 30.f;
    int32 Frames = 0;
    bool bLoop = false;
    /** Hands are on the floor as well. */
    bool bFours = false;
    /** How fast it goes on the whole, for somebody with legs this long (cm/s, cm). */
    float CmS = 0.f, Leg = 84.f;
    /** How far over it is already, on the whole (degrees forward at the shoulders). */
    float Stoop = 0.f;
    /** A blow: cocked, let go, there, back on its feet (seconds). */
    float Marks[4] = { 0.f, 0.f, 0.f, 0.f };
    TArray<int16> Data;

    float Length() const { return static_cast<float>(Frames) / FMath::Max(Fps, 1.f); }
    /** How fast the floor's going by just then (cm/s). */
    float SpeedAt(float Seconds) const;
};

/** One moment of it. Component space of the mesh (X its left, Y the way it faces, Z up), cm. */
struct FAHMotionPose
{
    FQuat Turn[FAHMotion::NumBones];
    FVector2D Sway = FVector2D::ZeroVector;
    /** How far its lowest foot is off the floor, and each wrist. */
    float Low = 0.f, HandZ[2] = { 0.f, 0.f };
};

/** Something to play: an animation asset, or one of these. */
struct FAHMove
{
    class UAnimSequence* Clip = nullptr;
    const FAHMotion* Motion = nullptr;
    /** The other way round: limps on the other leg, hits with the other hand. */
    bool bMirror = false;
    /** Ground speed at its own pace, on this body (cm/s). */
    float CmS = 0.f;

    bool IsSet() const { return Clip || Motion; }
    float Length() const;
    bool operator==(const FAHMove& O) const { return Clip == O.Clip && Motion == O.Motion && bMirror == O.bMirror; }
    bool operator!=(const FAHMove& O) const { return !(*this == O); }
};

namespace AHMotion
{
    /** By name (Walk_Creep...). Null: there isn't one. Game thread; they stay where they are for good. */
    MYPROJECT5_API const FAHMotion* Find(FName Name);
    /** The bones, parents first. */
    MYPROJECT5_API const TCHAR* BoneName(int32 Index);
    /** Any thread. */
    void Sample(const FAHMotion& Motion, float Seconds, bool bMirror, FAHMotionPose& Out);
}
