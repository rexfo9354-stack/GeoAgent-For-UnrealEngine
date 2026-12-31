#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateStyle.h"

/** Slate style set for Building Facade Studio — SVG icons from Resources/Icons (HTML 1:1). */
class FCBGBuildingGeneratorStyle
{
public:
	static void Initialize();
	static void Shutdown();
	static const ISlateStyle& Get();
	static FName GetStyleSetName();

	static const FName Logo;
	static const FName ModeSingle;
	static const FName ModeSingleOn;
	static const FName ModeBatch;
	static const FName ModeBatchOn;
	static const FName ModeRule;
	static const FName ModeRuleOn;
	static const FName Search;

private:
	static TSharedRef<FSlateStyleSet> Create();
	static void RegisterSvgBrush(FSlateStyleSet& Style, FName BrushName, const FString& IconDir, const TCHAR* FileName, float DisplaySize);
	static TSharedPtr<FSlateStyleSet> StyleInstance;
};
