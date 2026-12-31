#include "CBGBuildingGeneratorStyle.h"
#include "Brushes/SlateImageBrush.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Styling/SlateStyleRegistry.h"

TSharedPtr<FSlateStyleSet> FCBGBuildingGeneratorStyle::StyleInstance;

const FName FCBGBuildingGeneratorStyle::Logo(TEXT("CBG.Logo"));
const FName FCBGBuildingGeneratorStyle::ModeSingle(TEXT("CBG.ModeSingle"));
const FName FCBGBuildingGeneratorStyle::ModeSingleOn(TEXT("CBG.ModeSingleOn"));
const FName FCBGBuildingGeneratorStyle::ModeBatch(TEXT("CBG.ModeBatch"));
const FName FCBGBuildingGeneratorStyle::ModeBatchOn(TEXT("CBG.ModeBatchOn"));
const FName FCBGBuildingGeneratorStyle::ModeRule(TEXT("CBG.ModeRule"));
const FName FCBGBuildingGeneratorStyle::ModeRuleOn(TEXT("CBG.ModeRuleOn"));
const FName FCBGBuildingGeneratorStyle::Search(TEXT("CBG.Search"));

FName FCBGBuildingGeneratorStyle::GetStyleSetName()
{
	static FName Name(TEXT("CBGBuildingGeneratorStyle"));
	return Name;
}

const ISlateStyle& FCBGBuildingGeneratorStyle::Get()
{
	return *StyleInstance;
}

void FCBGBuildingGeneratorStyle::Initialize()
{
	if (!StyleInstance.IsValid())
	{
		StyleInstance = Create();
		FSlateStyleRegistry::RegisterSlateStyle(*StyleInstance);
	}
}

void FCBGBuildingGeneratorStyle::Shutdown()
{
	if (StyleInstance.IsValid())
	{
		FSlateStyleRegistry::UnRegisterSlateStyle(*StyleInstance);
		ensure(StyleInstance.IsUnique());
		StyleInstance.Reset();
	}
}

void FCBGBuildingGeneratorStyle::RegisterSvgBrush(
	FSlateStyleSet& Style,
	FName BrushName,
	const FString& IconDir,
	const TCHAR* FileName,
	float DisplaySize)
{
	const FString FullPath = FPaths::Combine(IconDir, FileName);
	if (!FPaths::FileExists(FullPath))
	{
		UE_LOG(LogTemp, Warning, TEXT("[BuildingFacade] Missing SVG: %s"), *FullPath);
		return;
	}
	const FVector2D BrushSize(DisplaySize, DisplaySize);
	Style.Set(BrushName, new FSlateVectorImageBrush(FullPath, BrushSize));
}

TSharedRef<FSlateStyleSet> FCBGBuildingGeneratorStyle::Create()
{
	TSharedRef<FSlateStyleSet> Style = MakeShareable(new FSlateStyleSet(GetStyleSetName()));

	FString IconDir;
	if (TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("CesiumBuildingGenerator")))
	{
		IconDir = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Resources/Icons"));
	}
	else
	{
		IconDir = FPaths::Combine(FPaths::ProjectPluginsDir(), TEXT("CesiumBuildingGenerator/Resources/Icons"));
	}
	Style->SetContentRoot(IconDir);

	RegisterSvgBrush(*Style, Logo, IconDir, TEXT("logo.svg"), 15.0f);
	RegisterSvgBrush(*Style, ModeSingle, IconDir, TEXT("mode_single.svg"), 16.0f);
	RegisterSvgBrush(*Style, ModeSingleOn, IconDir, TEXT("mode_single_on.svg"), 16.0f);
	RegisterSvgBrush(*Style, ModeBatch, IconDir, TEXT("mode_batch.svg"), 16.0f);
	RegisterSvgBrush(*Style, ModeBatchOn, IconDir, TEXT("mode_batch_on.svg"), 16.0f);
	RegisterSvgBrush(*Style, ModeRule, IconDir, TEXT("mode_rule.svg"), 16.0f);
	RegisterSvgBrush(*Style, ModeRuleOn, IconDir, TEXT("mode_rule_on.svg"), 16.0f);
	RegisterSvgBrush(*Style, Search, IconDir, TEXT("search.svg"), 12.0f);

	UE_LOG(LogTemp, Log, TEXT("[BuildingFacade] Style registered. Icons=%s"), *IconDir);
	return Style;
}
