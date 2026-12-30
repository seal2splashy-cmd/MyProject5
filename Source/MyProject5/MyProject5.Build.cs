using UnrealBuildTool;

public class MyProject5 : ModuleRules
{
    public MyProject5(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        PublicDependencyModuleNames.AddRange(new string[] {
            "Core", "CoreUObject", "Engine",
            "InputCore", "EnhancedInput",
            "ProceduralMeshComponent" });       // what's inside a cut (AHFlesh.h)

        PrivateDependencyModuleNames.AddRange(new string[] {
            "AudioMixer",                      // the camera's microphone (AHMicComponent)
            "SlateCore",                       // the lettering on the HUD
            "RenderCore", "RHI",               // keeping the arms' skin texture tiles loaded
            "Json", "NavigationSystem",        // NavigationSystem: AEnemy path following
            "PhysicsCore", "AIModule" });      // PhysicsCore: UPhysicalMaterial; AIModule: nav/perception helpers
    }
}
