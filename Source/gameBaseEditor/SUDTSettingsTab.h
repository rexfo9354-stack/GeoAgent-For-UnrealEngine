#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class AActor;
class IDetailsView;
class STextBlock;
class SButton;
class UUDTEntityComponent;
struct FPropertyAndParent;

class SUDTSettingsTab : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SUDTSettingsTab) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SUDTSettingsTab() override;

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	void HandleEditorSelectionChanged(UObject* NewSelection);
	void HandleLevelActorSelectionChanged(const TArray<UObject*>& NewSelection, bool bForceRefresh);
	void RequestSelectionRefresh();
	void RefreshFromEditorSelection();
	void HandleFinishedChangingProperties(const FPropertyChangedEvent& PropertyChangedEvent);
	FReply OnAddComponentClicked();
	FReply OnRemoveComponentClicked();
	static bool IsUDTSettingsProperty(const FPropertyAndParent& PropertyAndParent);
	static void GatherSelectedActors(TArray<TWeakObjectPtr<AActor>>& OutActors);
	static void GatherSelectedEntities(TArray<TWeakObjectPtr<UUDTEntityComponent>>& OutComps);

	TSharedPtr<IDetailsView> DetailsView;
	TSharedPtr<STextBlock> HintText;
	TArray<TWeakObjectPtr<UUDTEntityComponent>> SelectedEntities;
	TArray<TWeakObjectPtr<AActor>> SelectedActors;
	bool bPendingSelectionRefresh = false;

	FDelegateHandle SelectionChangedHandle;
	FDelegateHandle SelectObjectHandle;
	FDelegateHandle LevelActorSelectionHandle;
};