#pragma once

#include "CoreMinimal.h"
#include "POIMarkerWidget.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"

class APOIActor;
class IDetailsView;
class SBox;
class SButton;
class SPOICameraPreviewPanel;
class STextBlock;
class UPOIBoundCameraComponent;
struct FPropertyAndParent;

enum class EPOISettingsPreviewMode : uint8
{
	Marker,
	Camera
};

/** 关卡编辑器「POI设置」：左 POI 属性 + 右侧所见即所得预览 */
class SPOISettingsTab : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPOISettingsTab) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SPOISettingsTab() override;

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	void HandleEditorSelectionChanged(UObject* NewSelection);
	void HandleLevelActorSelectionChanged(const TArray<UObject*>& NewSelection, bool bForceRefresh);
	void RequestSelectionRefresh();
	void RefreshFromEditorSelection();
	void HandleFinishedChangingProperties(const FPropertyChangedEvent& PropertyChangedEvent);
	void HandleObjectPropertyChanged(UObject* Object, FPropertyChangedEvent& PropertyChangedEvent);
	void EnsurePreviewWidget();
	void RefreshPreview(bool bForceContentReplace = false);
	void DestroyPreviewWidget();
	void UpdateLocateButtonVisibility();
	FReply OnLocateAssociatedModelClicked();
	bool IsSelectedPOI(const UObject* Object) const;
	bool IsCacheMatchingEditorSelection() const;
	static void GatherSelectionContext(
		TArray<TWeakObjectPtr<APOIActor>>& OutPOIs,
		UPOIBoundCameraComponent*& OutBoundCamera,
		EPOISettingsPreviewMode& OutMode);
	static APOIActor* FindPOIForAssociatedModel(AActor* Model);
	static bool IsDisplayOrTextProperty(const FPropertyChangedEvent& PropertyChangedEvent);
	static FString MakeAppearanceSignature(const APOIActor* POI);
	static bool IsPOISettingsProperty(const FPropertyAndParent& PropertyAndParent);
	static bool IsBoundCameraRefreshProperty(const FPropertyChangedEvent& PropertyChangedEvent);

	TSharedPtr<IDetailsView> DetailsView;
	TSharedPtr<STextBlock> HintText;
	TSharedPtr<STextBlock> PreviewHintText;
	TSharedPtr<SBox> LocateButtonHost;
	TSharedPtr<SButton> LocateButton;
	TSharedPtr<SBox> PreviewHost;
	TStrongObjectPtr<UPOIMarkerWidget> PreviewMarker;
	TSharedPtr<SPOICameraPreviewPanel> CameraPreviewPanel;
	TArray<TWeakObjectPtr<APOIActor>> SelectedPOIs;
	TWeakObjectPtr<APOIActor> PreviewBoundPOI;
	TWeakObjectPtr<UPOIBoundCameraComponent> PreviewBoundCamera;
	EPOISettingsPreviewMode PreviewMode = EPOISettingsPreviewMode::Marker;

	FString LastPreviewSignature;
	bool bPreviewContentBound = false;
	bool bPendingSelectionRefresh = false;
	bool bIsRefreshingPreview = false;

	FDelegateHandle SelectionChangedHandle;
	FDelegateHandle SelectObjectHandle;
	FDelegateHandle LevelActorSelectionHandle;
	FDelegateHandle PropertyChangedHandle;
};
