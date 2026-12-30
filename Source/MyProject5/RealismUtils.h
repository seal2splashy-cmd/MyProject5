// RealismUtils.h
// Shared bits for the realism pass:
//  - what a surface is made of (from the hit's material / mesh / actor name), and how a
//    9 mm round, a footstep and a bullet impact behave on it
//  - generated sounds by name (silently nullptr if not imported)
//  - 3D sound with real-world falloff: quieter and duller with distance, muffled through walls,
//    and arriving through the doorway or round the corner when that's the louder way to you
//  - recorded sounds win: anything in /Game/Recorded/Audio with the same name replaces the generated one
//  - layered flesh sounds, and ears that go dull for a moment after something very loud
//  (the echo of the room you're in is AHAcousticsComponent)

#pragma once

#include "CoreMinimal.h"

class USoundBase;
class USoundAttenuation;
class UWorld;
class AActor;
struct FHitResult;

namespace AHRealism
{
    enum class ESurface : uint8
    {
        Concrete,   // default for anything unrecognised
        Metal,
        Wood,
        Dirt,
        Grass,
        Foliage,    // leaves / canopies: bullets pass through
        Glass,
        Flesh,
        Tile,
        Carpet,
        Wet,        // standing water, a couple of centimetres of it
        Debris,     // broken plaster, glass, grit
    };

    struct FSurfaceInfo
    {
        const TCHAR* Name;
        /** Solid thickness a 9 mm pistol round gets through (cm). 0 = stops it. */
        float PenetrationCm;
        /** Glancing hits flatter than this (degrees off the surface) can ricochet. 0 = never. */
        float RicochetMaxAngleDeg;
        /** How far enemies hear a bullet hit it (cm). */
        float ImpactNoiseRange;
        const TCHAR* ImpactSound;   // SW_<this>_01.. ; nullptr = none
        int32 ImpactVariants;
        const TCHAR* FootstepSound; // SW_<this>_01..
        int32 FootstepVariants;
        /** Footstep loudness (x the normal walking noise): metal clangs, grass is soft. */
        float FootstepLoudness;
        const TCHAR* ScuffSound;    // SW_<this>_01..: a foot skidding on it
    };

    /** What the thing in Hit is made of. */
    MYPROJECT5_API ESurface SurfaceFromHit(const FHitResult& Hit);

    /** What's under Location (a short trace straight down). */
    MYPROJECT5_API ESurface SurfaceUnder(UWorld* World, const FVector& Location, float Depth, const AActor* Ignore);

    MYPROJECT5_API const FSurfaceInfo& Info(ESurface Surface);

    /** /Game/Recorded/Audio/<Name> if there is one, else /Game/Generated/Audio/<Name>, else nullptr (checked once, then cached). */
    MYPROJECT5_API USoundBase* GeneratedSound(const FString& Name);

    /** A random one of <Prefix>_01, _02 ... or nullptr. Never the same one twice running. Count is how many
     *  generated ones there are; if there are recorded ones, only those are used, however many there are. */
    MYPROJECT5_API USoundBase* RandomVariant(const TCHAR* Prefix, int32 Count);

    /** What to really play for a generated sound set on a class: the recordings of it if there are any
     *  (<Name>_01, _02 ... or <Name>), else the generated one itself. */
    MYPROJECT5_API USoundBase* Best(const TSoftObjectPtr<USoundBase>& Sound);

    /** Falloff that sounds like the real world: full volume within ~1/10 of Range, quieter and
     *  duller (low-pass) towards Range, muffled when something solid is in between. Cached per range. */
    enum class EHeard : uint8
    {
        World,      // in the world: muffled when something solid is in between
        Doorway,    // already placed at the doorway / corner it reaches you through: no wall muffling
        Own,        // made by you: in your head, not off to one side, but it still echoes in the room
    };
    MYPROJECT5_API USoundAttenuation* Attenuation(float AudibleRange, EHeard Heard = EHeard::World);

    /** PlaySoundAtLocation with Attenuation(AudibleRange). Does nothing if Sound is null.
     *  If a wall is in the way but there's an open way round, you hear it come from there. */
    MYPROJECT5_API void PlayAt(const UObject* WorldContext, USoundBase* Sound, const FVector& Location,
        float Volume = 1.f, float Pitch = 1.f, float AudibleRange = 3000.f);

    /** A sound you make yourself (footsteps, your gun): centred, with the room's echo. */
    MYPROJECT5_API void PlayOwn(const UObject* WorldContext, USoundBase* Sound, const FVector& Location,
        float Volume = 1.f, float Pitch = 1.f, float AudibleRange = 3000.f);

    enum class EFlesh : uint8
    {
        Grab,       // skin and cloth under a hand
        Hit,        // a fist or a wall into meat
        Break,      // bone going, then the meat around it
        Tear,       // meat and tendon parting, then the drip
    };
    /** Several sounds stacked like the real thing (crack, then rip, then wet). Strength 0-1. */
    MYPROJECT5_API void PlayFlesh(const UObject* WorldContext, EFlesh Kind, const FVector& Location,
        float Strength = 1.f, float AudibleRange = 2500.f);

    /** Something very loud next to your ears: quiet sounds are lost for a moment. Amount 0-1. */
    MYPROJECT5_API void DullHearing(const UObject* WorldContext, float Amount);
    /** What's left of your hearing for quiet sounds: 1 = normal. */
    MYPROJECT5_API float Hearing(const UObject* WorldContext);
}
