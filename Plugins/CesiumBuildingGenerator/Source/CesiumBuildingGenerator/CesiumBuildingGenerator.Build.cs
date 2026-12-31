using UnrealBuildTool;

public class CesiumBuildingGenerator : ModuleRules
{
	public CesiumBuildingGenerator(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Cesium for Unreal public headers require C++20.
		CppStandard = CppStandardVersion.Cpp20;
		bEnableExceptions = true;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"CesiumRuntime"
			}
		);
	}
}
