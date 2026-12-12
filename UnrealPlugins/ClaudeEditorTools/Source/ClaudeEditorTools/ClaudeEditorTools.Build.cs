using UnrealBuildTool;

public class ClaudeEditorTools : ModuleRules
{
	public ClaudeEditorTools(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.Add("Core");
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"CoreUObject",
			"Engine",
			"UnrealEd",
			"ToolsetRegistry",
			"Niagara",
			"NiagaraCore",
			"NiagaraEditor",
			"Slate",
			"SlateCore",
			"InputCore",
			"ApplicationCore",
			"LevelEditor",
			"RenderCore",
			"ImageCore",
			"LevelSequence",
			"LevelSequenceEditor",
			"Sequencer",
			"MovieScene",
			"UVEditor",
			"Constraints",
			"MovieSceneTools",
			"ControlRig",
			"ControlRigEditor",
		});
	}
}
