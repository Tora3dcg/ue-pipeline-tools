using UnrealBuildTool;

public class CutSequenceAutoOpen : ModuleRules
{
	public CutSequenceAutoOpen(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"DeveloperSettings",
		});
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"UnrealEd",
			"AssetRegistry",
			"LevelSequence",
			"LevelSequenceEditor",
			"Slate",
			"SlateCore",
			"InputCore",
			"ToolMenus",
			"PropertyEditor",
		});
	}
}
