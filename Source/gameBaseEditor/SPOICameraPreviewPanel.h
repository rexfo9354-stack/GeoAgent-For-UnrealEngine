#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Input/SComboBox.h"
#include "Styling/SlateBrush.h"
#include "POIBoundCameraComponent.h"

class UPOIBoundCameraComponent;
class SBox;
class SImage;
class STextBlock;
class SBorder;
class SConstraintCanvas;

/**
 * POI \u8bbe\u7f6e\u53f3\u4fa7\u9884\u89c8\u9762\u677f\uff1a
 * \u7403\u673a = \u4e91\u53f0/\u9884\u7f6e\u4f4d\u9ad8\u4fdd\u771f\u5e03\u5c40\uff1b\u67aa\u673a = \u53d8\u7126+\u753b\u8d28\u8865\u5149\u5e03\u5c40\uff08\u65e0\u4e91\u53f0\uff09\u3002
 */
class SPOICameraPreviewPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPOICameraPreviewPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SPOICameraPreviewPanel() override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	void SetBoundCamera(UPOIBoundCameraComponent* InCamera);
	UPOIBoundCameraComponent* GetBoundCamera() const { return BoundCamera.Get(); }

private:
	void RebuildLayout();
	TSharedRef<SWidget> BuildPreviewCard();
	TSharedRef<SWidget> BuildDomeBody();
	TSharedRef<SWidget> BuildGunBody();
	TSharedRef<SWidget> BuildPtzPad();
	TSharedRef<SWidget> BuildGunZoomPanel();
	TSharedRef<SWidget> BuildDomeZoomPanel();
	TSharedRef<SWidget> BuildImageQualityPanel();
	TSharedRef<SWidget> BuildPresetBlock();
	TSharedRef<SWidget> BuildCruiseBlock();
	TSharedRef<SWidget> BuildShortcutBar(bool bGunMode);
	TSharedRef<SWidget> MakePanelCard(const FText& Title, TSharedRef<SWidget> Content, const FText& Footnote = FText::GetEmpty());
	TSharedRef<SWidget> MakeDarkButton(const FText& Label, TFunction<FReply()> OnClick, bool bEnabled = true, const FLinearColor& IconTint = FLinearColor::White);
	TSharedRef<SWidget> MakeHoldButton(const FText& Label, TFunction<void()> OnPressed, TFunction<void()> OnReleased);

	FReply OnNudgePressed(float YawDir, float PitchDir);
	FReply OnNudgeReleased();
	FReply OnZoomPressed(float ZoomDir);
	FReply OnZoomReleased();
	FReply OnPreviewClicked(const FGeometry& Geo, const FPointerEvent& MouseEvent);
	void RefreshPresetOptions();
	void RefreshHeaderAndStatus();
	void RefreshPresetMarkers();
	void UpdatePreviewFrameSize(float AvailableWidth);
	void TickHeldZoom(float DeltaTime);

	bool SupportsMotorZoom() const;
	bool SupportsFillLight() const;
	bool SupportsAudio() const;
	float GetZoomAlpha() const;
	void SetZoomAlpha(float Alpha);

	TWeakObjectPtr<UPOIBoundCameraComponent> BoundCamera;
	TOptional<EPOIBoundCameraDeviceKind> BuiltForKind;

	/** 按住变焦：+1 放大 / -1 缩小 / 0 未按住（由面板 Tick 持续驱动） */
	float HeldZoomDir = 0.f;

	TSharedPtr<SBox> LayoutRoot;
	TSharedPtr<SBox> PreviewFrameBox;
	TSharedPtr<SImage> PreviewImage;
	TSharedPtr<SConstraintCanvas> MarkerCanvas;
	TSharedPtr<STextBlock> HeaderStatusText;
	TSharedPtr<STextBlock> FooterStatusText;
	TSharedPtr<STextBlock> PreviewHintText;
	TSharedPtr<STextBlock> CruiseStatusText;
	TSharedPtr<SComboBox<TSharedPtr<FString>>> PresetCombo;
	TArray<TSharedPtr<FString>> PresetOptions;
	TSharedPtr<FString> SelectedPresetOption;

	FSlateBrush PreviewBrush;
	FSlateBrush PanelBrush;
	FSlateBrush PreviewSlotBrush;

	bool bFillLightOn = false;
	bool bNightMode = false;
	bool bMainStream = true;
	bool bAudioOn = true;
	bool bRecording = false;
};
