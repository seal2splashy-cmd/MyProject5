// RealismUtils.cpp

#include "RealismUtils.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UObject/Package.h"

namespace AHRealism
{
    // Name, pen cm, ricochet deg, impact noise cm, impact sound, n, footstep sound, n, footstep loudness
    static const FSurfaceInfo GSurfaces[] =
    {
        { TEXT("Concrete"), 0.f,   12.f, 1500.f, TEXT("SW_Impact_Concrete"), 3, TEXT("SW_Footstep_Concrete"), 4, 1.0f, TEXT("SW_Foot_Scuff_Concrete") },
        { TEXT("Metal"),    0.8f,  18.f, 2200.f, TEXT("SW_Impact_Metal"),    3, TEXT("SW_Footstep_Metal"),    4, 1.5f, TEXT("SW_Foot_Scuff_Metal") },
        { TEXT("Wood"),     25.f,  0.f,  1200.f, TEXT("SW_Impact_Wood"),     3, TEXT("SW_Footstep_Wood"),     3, 1.1f, TEXT("SW_Foot_Scuff_Wood") },
        { TEXT("Dirt"),     0.f,   0.f,  700.f,  TEXT("SW_Impact_Dirt"),     2, TEXT("SW_Footstep_Dirt"),     3, 0.6f, TEXT("SW_Foot_Scuff_Dirt") },
        { TEXT("Grass"),    0.f,   0.f,  500.f,  TEXT("SW_Impact_Dirt"),     2, TEXT("SW_Footstep_Grass"),    3, 0.45f, TEXT("SW_Foot_Scuff_Dirt") },
        { TEXT("Foliage"),  400.f, 0.f,  250.f,  nullptr,                    0, TEXT("SW_Footstep_Grass"),    3, 0.45f, TEXT("SW_Foot_Scuff_Dirt") },
        { TEXT("Glass"),    3.f,   0.f,  1800.f, TEXT("SW_Impact_Glass"),    2, TEXT("SW_Footstep_Concrete"), 4, 1.0f, TEXT("SW_Foot_Scuff_Tile") },
        { TEXT("Flesh"),    0.f,   0.f,  600.f,  TEXT("SW_Impact_Flesh"),    2, TEXT("SW_Footstep_Concrete"), 4, 1.0f, TEXT("SW_Foot_Scuff_Concrete") },
        { TEXT("Tile"),     0.f,   14.f, 1700.f, TEXT("SW_Impact_Concrete"), 3, TEXT("SW_Footstep_Tile"),     4, 1.05f, TEXT("SW_Foot_Scuff_Tile") },
        { TEXT("Carpet"),   0.f,   0.f,  700.f,  TEXT("SW_Impact_Wood"),     3, TEXT("SW_Footstep_Carpet"),   4, 0.45f, TEXT("SW_Foot_Scuff_Carpet") },
        { TEXT("Wet"),      0.f,   20.f, 1300.f, TEXT("SW_Impact_Concrete"), 3, TEXT("SW_Footstep_Wet"),      4, 1.35f, TEXT("SW_Foot_Scuff_Tile") },
        { TEXT("Debris"),   0.f,   0.f,  1400.f, TEXT("SW_Impact_Concrete"), 3, TEXT("SW_Footstep_Debris"),   4, 1.4f,  TEXT("SW_Foot_Scuff_Concrete") },
    };

    const FSurfaceInfo& Info(ESurface Surface)
    {
        const int32 Index = FMath::Clamp(static_cast<int32>(Surface), 0, static_cast<int32>(UE_ARRAY_COUNT(GSurfaces)) - 1);
        return GSurfaces[Index];
    }

    static bool HasAny(const FString& Key, std::initializer_list<const TCHAR*> Words)
    {
        for (const TCHAR* Word : Words)
        {
            if (Key.Contains(Word))
            {
                return true;
            }
        }
        return false;
    }

    ESurface SurfaceFromHit(const FHitResult& Hit)
    {
        const AActor* HitActor = Hit.GetActor();
        if (HitActor && HitActor->IsA<APawn>())
        {
            return ESurface::Flesh;
        }

        // There are no physical-material surface types set up in this project, so read it off the
        // names: the material (M_FR_Steel, M_RustMetal_World, M_FR_Bark ...), the mesh
        // (SM_FR_Generator ...) and the actor label (FR_Tree_03_CanopyLow ...).
        FString Key;
        if (const UPhysicalMaterial* PhysMat = Hit.PhysMaterial.Get())
        {
            Key += PhysMat->GetName();
        }
        if (const UPrimitiveComponent* Comp = Hit.GetComponent())
        {
            if (const UMaterialInterface* Mat = Comp->GetMaterial(0))
            {
                Key += TEXT(" ") + Mat->GetName();
            }
            if (const UStaticMeshComponent* SMC = Cast<UStaticMeshComponent>(Comp))
            {
                if (const UStaticMesh* Mesh = SMC->GetStaticMesh())
                {
                    Key += TEXT(" ") + Mesh->GetName();
                }
            }
        }
        if (HitActor)
        {
            Key += TEXT(" ") + HitActor->GetActorNameOrLabel();
        }
        Key = Key.ToLower();

        // Order matters: "outdoor" contains "door", "storagecrate" is a metal ammo can, ...
        if (HasAny(Key, { TEXT("canopy"), TEXT("pine"), TEXT("foliage"), TEXT("leaf"), TEXT("leaves"), TEXT("bush"), TEXT("hedge") }))
            return ESurface::Foliage;
        if (HasAny(Key, { TEXT("glass"), TEXT("window"), TEXT("display"), TEXT("screen"), TEXT("lightpanel") }))
            return ESurface::Glass;
        if (HasAny(Key, { TEXT("soil"), TEXT("dirt"), TEXT("mud"), TEXT("ground"), TEXT("gravel") }))
            return ESurface::Dirt;
        if (HasAny(Key, { TEXT("grass"), TEXT("moss"), TEXT("lawn") }))
            return ESurface::Grass;
        if (HasAny(Key, { TEXT("metal"), TEXT("steel"), TEXT("rust"), TEXT("oxide"), TEXT("iron"), TEXT("grate"),
                          TEXT("pipe"), TEXT("generator"), TEXT("shelf"), TEXT("shelving"), TEXT("door"), TEXT("duct"),
                          TEXT("barrel"), TEXT("locker"), TEXT("rack"), TEXT("cabinet"), TEXT("brace"), TEXT("tray"),
                          TEXT("fence"), TEXT("storagecrate"), TEXT("crateband"), TEXT("safetyyellow"), TEXT("sign"),
                          TEXT("fixture"), TEXT("hanginglight") }))
            return ESurface::Metal;
        if (HasAny(Key, { TEXT("wood"), TEXT("bark"), TEXT("trunk"), TEXT("plank"), TEXT("pallet"), TEXT("crate") }))
            return ESurface::Wood;
        if (HasAny(Key, { TEXT("carpet"), TEXT("rug"), TEXT("matting") }))
            return ESurface::Carpet;
        if (HasAny(Key, { TEXT("tile"), TEXT("lino"), TEXT("terrazzo"), TEXT("ceramic"), TEXT("porcelain") }))
            return ESurface::Tile;
        if (HasAny(Key, { TEXT("rubble"), TEXT("debris"), TEXT("litter") }))
            return ESurface::Debris;
        return ESurface::Concrete;
    }

    ESurface SurfaceUnder(UWorld* World, const FVector& Location, float Depth, const AActor* Ignore)
    {
        if (!World)
        {
            return ESurface::Concrete;
        }
        FHitResult Hit;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(AHSurfaceUnder), false, Ignore);
        Params.bReturnPhysicalMaterial = true;
        if (World->LineTraceSingleByChannel(Hit, Location + FVector(0.f, 0.f, 5.f), Location - FVector(0.f, 0.f, Depth),
                ECC_Visibility, Params))
        {
            return SurfaceFromHit(Hit);
        }
        return ESurface::Concrete;
    }

    // DoesPackageExist hits the disk, so remember the answer per package.
    static bool SoundExists(const FString& Package)
    {
        static TMap<FString, bool> Exists;
        const bool* Known = Exists.Find(Package);
        return Known ? *Known : Exists.Add(Package, FPackageName::DoesPackageExist(Package));
    }

    static const TCHAR* RecordedFolder = TEXT("/Game/Recorded/Audio/");
    static const TCHAR* GeneratedFolder = TEXT("/Game/Generated/Audio/");

    static USoundBase* SoundIn(const TCHAR* Folder, const FString& Name)
    {
        const FString Package = Folder + Name;
        return SoundExists(Package) ? Cast<USoundBase>(FSoftObjectPath(Package + TEXT(".") + Name).TryLoad()) : nullptr;
    }

    USoundBase* GeneratedSound(const FString& Name)
    {
        USoundBase* Recorded = SoundIn(RecordedFolder, Name);
        return Recorded ? Recorded : SoundIn(GeneratedFolder, Name);
    }

    USoundBase* RandomVariant(const TCHAR* Prefix, int32 Count)
    {
        if (!Prefix)
        {
            return nullptr;
        }
        // Which ones there are, worked out once: every recorded one, or the generated ones if there are none
        struct FVariants
        {
            const TCHAR* Folder = nullptr;
            TArray<int32> Numbers;
            int32 Last = INDEX_NONE;
        };
        static TMap<FString, FVariants> Known;
        // (asked for with Count 0 = recorded ones only, kept apart from the full list)
        const FString Key = Count > 0 ? FString(Prefix) : FString(Prefix) + TEXT("*");
        FVariants* Set = Known.Find(Key);
        if (!Set)
        {
            Set = &Known.Add(Key);
            for (const TCHAR* Folder : { RecordedFolder, GeneratedFolder })
            {
                const int32 Most = Folder == RecordedFolder ? 32 : Count;
                for (int32 V = 1; V <= Most; ++V)
                {
                    if (SoundExists(FString::Printf(TEXT("%s%s_%02d"), Folder, Prefix, V)))
                    {
                        Set->Numbers.Add(V);
                    }
                }
                if (Set->Numbers.Num() > 0)
                {
                    Set->Folder = Folder;
                    break;
                }
            }
        }
        const int32 Num = Set->Numbers.Num();
        if (Num == 0)
        {
            return nullptr;
        }
        // The same recording twice in a row is what gives a game away, so step past the last one
        int32 Pick = FMath::RandRange(0, Num - 1);
        if (Num > 1 && Pick == Set->Last)
        {
            Pick = (Pick + FMath::RandRange(1, Num - 1)) % Num;
        }
        Set->Last = Pick;
        return SoundIn(Set->Folder, FString::Printf(TEXT("%s_%02d"), Prefix, Set->Numbers[Pick]));
    }

    USoundBase* Best(const TSoftObjectPtr<USoundBase>& Sound)
    {
        if (Sound.IsNull())
        {
            return nullptr;
        }
        FString Name = Sound.GetAssetName();
        if (Sound.GetLongPackageName().StartsWith(GeneratedFolder))
        {
            const int32 Len = Name.Len();
            const bool bNumbered = Len > 3 && Name[Len - 3] == TEXT('_') && FChar::IsDigit(Name[Len - 2]) && FChar::IsDigit(Name[Len - 1]);
            const FString Stem = bNumbered ? Name.LeftChop(3) : Name;
            if (USoundBase* Recorded = RandomVariant(*Stem, 0))
            {
                return Recorded;
            }
            return GeneratedSound(Name);
        }
        return Sound.LoadSynchronous();
    }

    USoundAttenuation* Attenuation(float AudibleRange, EHeard Heard)
    {
        // A handful of buckets is plenty; keep them alive for the whole session.
        // (AddToRoot keeps them from being garbage collected, so plain pointers are fine)
        static TMap<int32, USoundAttenuation*> Cache;
        const int32 Bucket = FMath::Clamp(FMath::RoundToInt(AudibleRange / 250.f), 1, 400);
        const int32 Key = Bucket * 4 + static_cast<int32>(Heard);
        if (USoundAttenuation** Found = Cache.Find(Key))
        {
            return *Found;
        }

        const float Range = Bucket * 250.f;
        USoundAttenuation* Att = NewObject<USoundAttenuation>(GetTransientPackage());
        Att->AddToRoot();
        FSoundAttenuationSettings& S = Att->Attenuation;
        S.bAttenuate = true;
        S.bSpatialize = Heard != EHeard::Own;
        S.AttenuationShape = EAttenuationShape::Sphere;
        S.AttenuationShapeExtents = FVector(Range * 0.08f, 0.f, 0.f);   // full volume this close
        S.FalloffDistance = Range * 0.92f;
        S.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;  // like air: -60 dB at the edge
        // air soaks up the highs over distance
        S.bAttenuateWithLPF = true;
        S.LPFRadiusMin = Range * 0.15f;
        S.LPFRadiusMax = Range;
        S.LPFFrequencyAtMin = 20000.f;
        S.LPFFrequencyAtMax = 1800.f;
        // through a wall: quieter and muffled
        S.bEnableOcclusion = Heard == EHeard::World;
        S.OcclusionTraceChannel = ECC_Visibility;
        S.OcclusionLowPassFilterFrequency = 900.f;
        S.OcclusionVolumeAttenuation = 0.35f;
        S.OcclusionInterpolationTime = 0.1f;
        // The room's echo stays about as loud wherever the sound is, so the further away it is the
        // more of what you hear is echo. That's most of how you judge distance indoors.
        S.bEnableReverbSend = true;
        S.ReverbSendMethod = EReverbSendMethod::Linear;
        S.ReverbWetLevelMin = Heard == EHeard::Own ? 0.75f : 0.45f;
        S.ReverbWetLevelMax = 1.f;
        S.ReverbDistanceMin = 100.f;
        S.ReverbDistanceMax = FMath::Min(Range, 2500.f);

        Cache.Add(Key, Att);
        return Att;
    }

    // ------------------------------------------------------------------ round corners

    static bool HearsStraight(UWorld* World, const FVector& Ear, const FVector& Where, const AActor* Listener)
    {
        FCollisionQueryParams Params(SCENE_QUERY_STAT(AHSoundPath), false, Listener);
        FHitResult Hit;
        if (!World->LineTraceSingleByChannel(Hit, Ear, Where, ECC_Visibility, Params))
        {
            return true;
        }
        // the surface that made the sound, or somebody's body, isn't a wall in the way
        return FVector::Dist(Hit.ImpactPoint, Where) < 60.f || (Hit.GetActor() && Hit.GetActor()->IsA<APawn>());
    }

    /** If the loudest way for the sound to reach you is an open route (a doorway, round a corner) rather
     *  than through the wall, moves Where to that opening - as far off as the walk really is - and turns
     *  the volume down a little per corner. Shut doors cut the nav mesh, so they block it like they should. */
    static bool RouteRoundCorners(UWorld* World, FVector& Where, float& Volume, float Range)
    {
        const APlayerController* PC = World->GetFirstPlayerController();
        APawn* Listener = PC ? PC->GetPawn() : nullptr;
        if (!Listener || !PC->PlayerCameraManager)
        {
            return false;
        }
        const FVector Ear = PC->PlayerCameraManager->GetCameraLocation();
        const float Straight = static_cast<float>(FVector::Dist(Ear, Where));
        if (Straight < 100.f || Straight >= Range || HearsStraight(World, Ear, Where, Listener))
        {
            return false;
        }
        UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
        FNavLocation From, To;
        const FVector Reach(150.f, 150.f, 300.f);
        if (!Nav || !Nav->ProjectPointToNavigation(Listener->GetActorLocation(), From, Reach)
            || !Nav->ProjectPointToNavigation(Where, To, Reach))
        {
            return false;
        }
        const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World, From.Location, To.Location, Listener);
        if (!Path || !Path->IsValid() || Path->IsPartial() || Path->PathPoints.Num() < 3)
        {
            return false;
        }
        const TArray<FVector>& P = Path->PathPoints;
        const float Length = static_cast<float>(Path->GetPathLength());
        const int32 Corners = P.Num() - 2;
        // Falloff is about -60 dB over the range. Through the wall costs another 9 dB, each corner about 2.5.
        const float ThroughWall = -60.f * Straight / Range - 9.f;
        const float AroundIt = -60.f * Length / Range - 2.5f * Corners;
        if (Length >= Range || AroundIt <= ThroughWall)
        {
            return false;
        }
        // The furthest point of the route you can still see is where it seems to come from
        const FVector HeadUp(0.f, 0.f, 120.f);
        int32 Seen = 1;
        for (int32 i = 2; i < P.Num() - 1 && HearsStraight(World, Ear, P[i] + HeadUp, Listener); ++i)
        {
            Seen = i;
        }
        Where = Ear + (P[Seen] + HeadUp - Ear).GetSafeNormal() * Length;
        Volume *= FMath::Pow(10.f, -2.5f * Corners / 20.f);
        return true;
    }

    void PlayAt(const UObject* WorldContext, USoundBase* Sound, const FVector& Location,
        float Volume, float Pitch, float AudibleRange)
    {
        UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
        if (!Sound || !World)
        {
            return;
        }
        FVector Where = Location;
        Volume *= FMath::Lerp(0.35f, 1.f, Hearing(WorldContext));
        const bool bRound = RouteRoundCorners(World, Where, Volume, AudibleRange);
        UGameplayStatics::PlaySoundAtLocation(WorldContext, Sound, Where, FRotator::ZeroRotator,
            Volume, Pitch, 0.f, Attenuation(AudibleRange, bRound ? EHeard::Doorway : EHeard::World));
    }

    void PlayOwn(const UObject* WorldContext, USoundBase* Sound, const FVector& Location,
        float Volume, float Pitch, float AudibleRange)
    {
        if (Sound && WorldContext)
        {
            UGameplayStatics::PlaySoundAtLocation(WorldContext, Sound, Location, FRotator::ZeroRotator,
                Volume, Pitch, 0.f, Attenuation(AudibleRange, EHeard::Own));
        }
    }

    // ------------------------------------------------------------------ flesh

    struct FFleshLayer
    {
        const TCHAR* Prefix;
        float Delay;            // seconds after the first
        float Volume;
        float PitchLow;         // at full strength (bigger pieces sound lower)
        float PitchHigh;        // at none
        const TCHAR* Instead;   // used if there's no such sound yet
        int32 InsteadCount;
    };

    void PlayFlesh(const UObject* WorldContext, EFlesh Kind, const FVector& Location, float Strength, float AudibleRange)
    {
        static const TCHAR* Meat = TEXT("SW_Melee_HitFlesh");
        static const TArray<FFleshLayer> Layers[] =
        {
            /* Grab  */ { { TEXT("SW_Flesh_Squeeze"), 0.f,   0.45f, 1.1f,  1.25f, Meat, 3 },
                          { TEXT("SW_Cloth_Grab"),    0.f,   0.5f,  0.95f, 1.05f, nullptr, 0 } },
            /* Hit   */ { { TEXT("SW_Flesh_Hit"),     0.f,   1.f,   0.72f, 0.95f, Meat, 3 },
                          { TEXT("SW_Flesh_Splat"),   0.03f, 0.5f,  0.9f,  1.1f,  nullptr, 0 } },
            /* Break */ { { TEXT("SW_Bone_Snap"),     0.f,   1.f,   0.85f, 1.05f, Meat, 3 },
                          { TEXT("SW_Flesh_Hit"),     0.02f, 0.7f,  0.75f, 0.95f, nullptr, 0 },
                          { TEXT("SW_Flesh_Squeeze"), 0.12f, 0.4f,  0.8f,  1.f,   nullptr, 0 } },
            /* Tear  */ { { TEXT("SW_Flesh_Tear"),    0.f,   1.f,   0.8f,  1.f,   Meat, 3 },
                          { TEXT("SW_Bone_Snap"),     0.09f, 0.8f,  0.85f, 1.05f, nullptr, 0 },
                          { TEXT("SW_Flesh_Splat"),   0.35f, 0.7f,  0.8f,  1.f,   nullptr, 0 },
                          { TEXT("SW_Blood_Drip"),    0.8f,  0.5f,  0.9f,  1.1f,  nullptr, 0 } },
        };
        UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
        if (!World)
        {
            return;
        }
        Strength = FMath::Clamp(Strength, 0.f, 1.f);
        for (const FFleshLayer& L : Layers[static_cast<int32>(Kind)])
        {
            USoundBase* Sound = RandomVariant(L.Prefix, 8);
            if (!Sound)
            {
                Sound = RandomVariant(L.Instead, L.InsteadCount);
            }
            if (!Sound)
            {
                continue;
            }
            const float Volume = L.Volume * FMath::Lerp(0.5f, 1.f, Strength);
            const float Pitch = FMath::Lerp(L.PitchHigh, L.PitchLow, Strength) * FMath::FRandRange(0.95f, 1.05f);
            if (L.Delay <= 0.f)
            {
                PlayAt(World, Sound, Location, Volume, Pitch, AudibleRange);
                continue;
            }
            // the sound asset is held weakly: it stays loaded as long as anything uses it
            FTimerHandle Timer;
            World->GetTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(World,
                [World, Held = TWeakObjectPtr<USoundBase>(Sound), Location, Volume, Pitch, AudibleRange]()
                {
                    PlayAt(World, Held.Get(), Location, Volume, Pitch, AudibleRange);
                }), L.Delay * FMath::FRandRange(0.8f, 1.25f), false);
        }
    }

    // ------------------------------------------------------------------ ears

    static TWeakObjectPtr<UWorld> DulledWorld;
    static float DulledAmount = 0.f;
    static double DulledAt = 0.0;

    float Hearing(const UObject* WorldContext)
    {
        const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
        if (!World || DulledWorld.Get() != World)
        {
            return 1.f;
        }
        // most of it comes back within a couple of seconds
        const float Since = static_cast<float>(World->GetTimeSeconds() - DulledAt);
        return 1.f - DulledAmount * FMath::Exp(-FMath::Max(Since, 0.f) / 1.1f);
    }

    void DullHearing(const UObject* WorldContext, float Amount)
    {
        UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
        if (!World)
        {
            return;
        }
        const float Already = 1.f - Hearing(WorldContext);
        DulledAmount = FMath::Clamp(FMath::Max(Amount, Already + 0.3f * Amount), 0.f, 0.95f);
        DulledWorld = World;
        DulledAt = World->GetTimeSeconds();
    }
}
