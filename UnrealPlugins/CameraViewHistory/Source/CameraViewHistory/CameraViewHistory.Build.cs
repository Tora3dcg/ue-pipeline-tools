using UnrealBuildTool;
public class CameraViewHistory : ModuleRules
{
    public CameraViewHistory(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "UnrealEd", "Slate", "SlateCore", "InputCore", "LevelSequenceEditor" });
    }
}
