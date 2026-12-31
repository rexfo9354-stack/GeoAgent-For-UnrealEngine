using UnrealBuildTool;

public class CesiumBuildingGeneratorEditor : ModuleRules
{
	public CesiumBuildingGeneratorEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"InputCore",
				"Slate",
				"SlateCore",
				"ApplicationCore",
				"UnrealEd",
				"EditorFramework",
				"LevelEditor",
				"ToolMenus",
				"WorkspaceMenuStructure",
				"Projects",
				"Json",
				"ProceduralMeshComponent",
				"CesiumRuntime",
				"CesiumBuildingGenerator"
			}
		);
	}
}
