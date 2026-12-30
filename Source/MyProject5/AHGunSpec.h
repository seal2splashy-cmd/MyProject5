// AHGunSpec.h
// One gun, written down. Everything that makes a gun that gun is in here; AGun does the rest (AGun::Become).
//
// The kick isn't a number somebody liked: it's worked out from what leaves the barrel and what's holding it back.
//   Momentum   bullet (or shot) mass x speed, plus the gas that follows it out (N s)
//   MassKg     loaded
//   BoreAbove  how far the barrel's line is above whatever it turns about: the wrists, or the shoulder if there's a stock (m)
//   Inertia    how hard it is to turn about that (kg m2)
// AGun::KickBack turns those into a push and a turn, in the order they happen: the bullet going, the slide hitting the back
// of its travel, the slide coming home (which pulls the nose down). A pump or a revolver has only the first: all of it at once.

#pragma once

#include "CoreMinimal.h"

enum class EAHGun : uint8 { Pistol, Revolver, Pump, SMG, Sawn, Carbine, Count };
enum class EAHAction : uint8
{
    Slide,      // it reloads itself: slide or bolt
    Pump,       // you do it
    Cylinder,   // six holes going round
    Break,      // two barrels on a hinge
};

struct FAHGunKick
{
    float Momentum = 4.3f;
    float MassKg = 1.0f;
    float BoreAbove = 0.085f;
    float Inertia = 0.030f;
    /** 0 = held out in the hands, 1 = a stock in the shoulder. */
    float Shoulder = 0.f;
    /** One cycle of the slide or bolt (s). 0 = nothing goes back and forward. */
    float Cycle = 0.062f;
    /** How much of the turn is left when a man's got hold of it. */
    float Held = 0.475f;
    /** How the hands catch it (Hz, damping). */
    float Hz = 4.2f, Damping = 0.45f;
    /** The view goes up this much a shot (deg), and how much of that he brings back by himself. */
    float Climb = 1.15f, Recover = 0.55f;
    /** It wanders sideways this much (deg, either way), and this much always to the right. */
    float Side = 0.45f, Right = 0.15f;
};

struct FAHGunSpec
{
    const TCHAR* Name = TEXT("");
    EAHAction Action = EAHAction::Slide;
    FAHGunKick Kick;

    /** Our own models: /Game/AnomalyHunter/Weapons/Guns/SM_AH_<Mesh>_<Part>. Empty = the pistol, which finds its own. */
    const TCHAR* Mesh = TEXT("");
    /** What it shoots, as he'd say it. */
    const TCHAR* Rounds = TEXT("rounds");

    // ---- what it does
    int32 Holds = 12;
    /** Loaded one at a time (or all at once by hand): what's carried for it is loose, not in magazines. */
    bool bLoose = false;
    int32 MostSpare = 6;            // magazines, or loose rounds
    float Rate = 4.f;               // a second
    bool bAuto = false;
    int32 Pellets = 1;
    float Damage = 28.f, Speed = 36000.f;
    float Hip = 0.5f, Aimed = 0.15f, Scatter = 0.f;         // deg: the gun's own, and what the shot spreads to
    float Reload = 1.6f, ReloadEmpty = 2.2f;                // s. Loose ones: for each round (Pump), for the lot (Cylinder, Break)
    float Heard = 4500.f;
    float Flash = 1.f;                                      // how much burns outside the barrel
    float Tires = 0.085f;

    // ---- where things are on it (cm from its origin: forward, right, up; Tools/build_guns_blender.py measures them)
    FVector Muzzle = FVector(12.59, 0., -0.47), Port = FVector(0.6, 0.9, 0.5), TriggerFace = FVector(0.971, 0., -4.375);
    float SightZ = 1.54f;
    /** The left hand's own place on it. Zero = it wraps the right hand, like on a pistol. */
    FVector Support = FVector::ZeroVector;
    FVector2D SupportHalf = FVector2D(1.5, 1.7);            // half width, half height (a foregrip: half width, half depth)
    bool bForegrip = false;                                 // it stands up like a handle
    float Travel = 3.26f;                                   // slide, bolt or fore-end
    FVector Mouth = FVector::ZeroVector;                    // where the magazine or the shell goes in
    FVector MagAxis = FVector(0.37, 0., 0.929);             // the way it goes in
    FVector2D MagHalf = FVector2D(1.0, 1.9);
    float MagLong = 12.f;
    /** The handle or catch the left hand works after an empty magazine. Zero = none. */
    FVector Handle = FVector::ZeroVector;
    float FrontX = 0.f;                                     // the front post, if it has a night sight in it
    float Bore = 0.5f;                                      // half the calibre, for what it throws out
    FVector2D Case = FVector2D(1.2, 2.3);                   // the brass: across, long
    float Barrels = 0.f;                                    // side by side: half the distance between them

    // ---- how it's held, from the eye
    FVector HeldAt = FVector(38., 9., -11.);
    float AimedAt = 32.f;
};

namespace AHGuns
{
    MYPROJECT5_API const FAHGunSpec& Get(EAHGun Which);
    /** Where a moving part's own origin is on the gun (AHGunParts.h, written by Tools/build_guns_blender.py). */
    MYPROJECT5_API bool Pivot(EAHGun Which, const TCHAR* Part, FVector& Out);
    /** The six on the side of the shotgun, front one last: brass down, so the hand that pulls one has it the right way round for the gate. */
    inline constexpr int32 SideShells = 6;
    MYPROJECT5_API FTransform SideShell(int32 i);
    MYPROJECT5_API const TCHAR* SideName(int32 i);
}
