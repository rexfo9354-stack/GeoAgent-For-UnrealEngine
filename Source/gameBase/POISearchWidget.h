#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "POISearchWidget.generated.h"

class APOIActor;
class ABPC_Pawn;
class SEditableTextBox;
class SVerticalBox;
class SScrollBox;
class STextBlock;

/**
 * 场景 POI 搜索面板（纯 C++ Slate，无需再做 WBP）
 * - 顶部搜索框
 * - 下方可滚动列表
 * - 点击条目飞向对应 POI
 */
UCLASS()
class GAMEBASE_API UPOISearchWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "POI")
	void RefreshPOIList();

	UFUNCTION(BlueprintCallable, Category = "POI")
	void SetFilterText(const FString& InFilter);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	void RebuildListSlate();
	void OnFilterTextChanged(const FText& NewText);
	FReply OnPOIButtonClicked(TWeakObjectPtr<APOIActor> POI);
	ABPC_Pawn* FindOrbitPawn() const;
	bool PassesFilter(const APOIActor* POI) const;

	FString FilterText;

	TSharedPtr<SEditableTextBox> SearchBox;
	TSharedPtr<SVerticalBox> ListBox;
	TSharedPtr<STextBlock> StatusText;
};
