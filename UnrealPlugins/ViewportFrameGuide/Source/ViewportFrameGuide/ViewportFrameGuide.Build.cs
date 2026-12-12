using UnrealBuildTool;
public class ViewportFrameGuide : ModuleRules
{
    public ViewportFrameGuide(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "UnrealEd", "LevelEditor", "Slate", "SlateCore" });
    }
}
