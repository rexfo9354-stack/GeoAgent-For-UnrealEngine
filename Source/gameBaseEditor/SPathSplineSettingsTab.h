#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class APathSplineActor;
class UPathFollowerComponent;
class IDetailsView;
class STextBlock;
class SWidgetSwitcher;
struct FPropertyAndParent;

/** Level editor tab "样条线": sub-tabs SplineComponent + PathFollowerComponent. */
class SPathSplineSettingsTab : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPathSplineSettingsTab) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SPathSplineSettingsTab() override;

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	void HandleEditorSelectionChanged(UObject* NewSelection);
	void HandleLevelActorSelectionChanged(const TArray<UObject*>& NewSelection, bool bForceRefresh);
	void RequestSelectionRefresh();
	void RefreshFromEditorSelection();
	void HandleSplinePropsChanged(const FPropertyChangedEvent& PropertyChangedEvent);
	void HandleFollowerPropsChanged(const FPropertyChangedEvent& PropertyChangedEvent);
	FReply OnSubTabSpline();
	FReply OnSubTabFollower();
	FReply OnAddFollowerClicked();
	void SetSubTabIndex(int32 Index);

	static bool IsPathSplineSettingsProperty(const FPropertyAndParent& PropertyAndParent);
	static bool IsPathFollowerSettingsProperty(const FPropertyAndParent& PropertyAndParent);
	static void GatherSelectedPathSplines(TArray<TWeakObjectPtr<APathSplineActor>>& OutActors);
	static void GatherSelectedFollowers(TArray<TWeakObjectPtr<UPathFollowerComponent>>& OutComps);

	TSharedPtr<IDetailsView> SplineDetailsView;
	TSharedPtr<IDetailsView> FollowerDetailsView;
	TSharedPtr<SWidgetSwitcher> SubTabSwitcher;
	TSharedPtr<STextBlock> HintText;
	TArray<TWeakObjectPtr<APathSplineActor>> SelectedPathSplines;
	TArray<TWeakObjectPtr<UPathFollowerComponent>> SelectedFollowers;
	int32 ActiveSubTab = 0;
	bool bPendingSelectionRefresh = false;

	FDelegateHandle SelectionChangedHandle;
	FDelegateHandle SelectObjectHandle;
	FDelegateHandle LevelActorSelectionHandle;
};