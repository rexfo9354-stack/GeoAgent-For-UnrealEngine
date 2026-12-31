#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "POIMarkerCategorySettings.generated.h"

/**
 * Project-wide POI business category library.
 * Saved to DefaultGame.ini; shared by editor combo and Save Category.
 */
UCLASS(config = Game, defaultconfig, meta = (DisplayName = "POI Business Categories"))
class GAMEBASE_API UPOIMarkerCategorySettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPOIMarkerCategorySettings();

	virtual FName GetCategoryName() const override { return FName(TEXT("Game")); }
	virtual FName GetSectionName() const override { return FName(TEXT("POIMarkerCategories")); }

#if WITH_EDITOR
	virtual FText GetSectionText() const override;
	virtual FText GetSectionDescription() const override;
#endif

	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "Categories", meta = (DisplayName = "Category List"))
	TArray<FString> Categories;

	UFUNCTION(BlueprintPure, Category = "POI")
	static UPOIMarkerCategorySettings* Get();

	UFUNCTION(BlueprintPure, Category = "POI")
	static TArray<FString> GetCategoryList();

	/** Add category and save config; returns false if empty or already exists */
	UFUNCTION(BlueprintCallable, Category = "POI")
	static bool AddAndSaveCategory(const FString& NewCategory);

	/** Ensure default five categories exist (does not remove user entries) */
	void EnsureDefaults();
};
