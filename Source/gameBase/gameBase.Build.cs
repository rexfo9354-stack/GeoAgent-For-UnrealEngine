// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class gameBase : ModuleRules
{
	public gameBase(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"DeveloperSettings",
			"InputCore",
			"EnhancedInput",
			"UMG",
			"Slate",
			"SlateCore",
			"Json",
			"JsonUtilities",
			"PixelStreaming",
			"ImageWrapper",
			"RenderCore",
			"RHI"
		});

		PublicIncludePaths.AddRange(new string[] {
			ModuleDirectory,
			System.IO.Path.Combine(ModuleDirectory, "UDT"),
			System.IO.Path.Combine(ModuleDirectory, "UDT/Handlers"),
			System.IO.Path.Combine(ModuleDirectory, "Path"),
			System.IO.Path.Combine(ModuleDirectory, "Measure")
		});

		if (Target.bBuildEditor)
		{
			// 编辑器视口相机：POI 所见即所得距离缩放
			PrivateDependencyModuleNames.Add("UnrealEd");
		}
	}
}
