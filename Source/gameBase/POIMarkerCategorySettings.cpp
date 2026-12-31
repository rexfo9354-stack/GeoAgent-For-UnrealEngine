#include "POIMarkerCategorySettings.h"

UPOIMarkerCategorySettings::UPOIMarkerCategorySettings()
{
	Categories = {
		TEXT("\u89c6\u9891"),
		TEXT("\u52a8\u73af"),
		TEXT("\u6d88\u9632"),
		TEXT("\u5b89\u9632"),
		TEXT("\u5728\u7ebf\u76d1\u6d4b"),
	};
}

#if WITH_EDITOR
FText UPOIMarkerCategorySettings::GetSectionText() const
{
	return FText::FromString(TEXT("POI Business Categories"));
}

FText UPOIMarkerCategorySettings::GetSectionDescription() const
{
	return FText::FromString(TEXT("Manage POI business categories in POI Settings panel"));
}
#endif

UPOIMarkerCategorySettings* UPOIMarkerCategorySettings::Get()
{
	return GetMutableDefault<UPOIMarkerCategorySettings>();
}

TArray<FString> UPOIMarkerCategorySettings::GetCategoryList()
{
	UPOIMarkerCategorySettings* Settings = Get();
	if (!Settings)
	{
		return {};
	}
	Settings->EnsureDefaults();
	return Settings->Categories;
}

void UPOIMarkerCategorySettings::EnsureDefaults()
{
	static const TArray<FString> Defaults = {
		TEXT("\u89c6\u9891"),
		TEXT("\u52a8\u73af"),
		TEXT("\u6d88\u9632"),
		TEXT("\u5b89\u9632"),
		TEXT("\u5728\u7ebf\u76d1\u6d4b"),
	};
	bool bChanged = false;
	for (const FString& Name : Defaults)
	{
		if (!Categories.Contains(Name))
		{
			Categories.Add(Name);
			bChanged = true;
		}
	}
	if (bChanged)
	{
		SaveConfig();
	}
}

bool UPOIMarkerCategorySettings::AddAndSaveCategory(const FString& NewCategory)
{
	const FString Trimmed = NewCategory.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return false;
	}

	UPOIMarkerCategorySettings* Settings = Get();
	if (!Settings)
	{
		return false;
	}

	Settings->EnsureDefaults();
	if (Settings->Categories.Contains(Trimmed))
	{
		return false;
	}

	Settings->Categories.Add(Trimmed);
	Settings->SaveConfig();
	Settings->TryUpdateDefaultConfigFile();
	return true;
}
