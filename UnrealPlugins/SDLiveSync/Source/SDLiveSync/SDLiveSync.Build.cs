using UnrealBuildTool;

public class SDLiveSync : ModuleRules
{
	public SDLiveSync(ReadOnlyTargetRules Target) : base(Target)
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
			"AssetDefinition",
			"AssetTools",
			"AssetRegistry",
			"DirectoryWatcher",
			"Json",
			"Projects",
			"Slate",
			"SlateCore",
		});
	}
}
