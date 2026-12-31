using UnrealBuildTool;

public class gameBaseEditor : ModuleRules
{
	public gameBaseEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"gameBase",
			"Slate",
			"SlateCore",
			"InputCore",
			"UMG",
			"UnrealEd",
			"LevelEditor",
			"PropertyEditor",
			"EditorFramework",
			"WorkspaceMenuStructure",
			"ToolMenus",
			"AppFramework",
			"AssetTools",
			"AssetRegistry",
			"MaterialEditor",
			"LiveCoding"
		});
	}
}
