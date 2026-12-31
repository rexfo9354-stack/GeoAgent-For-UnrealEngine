#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "CBGBuildingTypes.h"
#include "CBGPreviewWorld.h"
#include "CBGTilesetScanTypes.h"

class SEditableTextBox;
class SScrollBox;
class STextBlock;
class SVerticalBox;
class SHorizontalBox;
class SWrapBox;

/**
 * Building Facade Studio chrome — 1:1 Slate of building-facade.html
 * (top / left / right / dock / viewport HUD). Center stays SelfHitTestInvisible.
 */
class SCBGBuildingGeneratorPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SCBGBuildingGeneratorPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SCBGBuildingGeneratorPanel() override;

	/** Called by the editor module when a viewport click should pick a Cesium feature. */
	bool TryViewportFeaturePick();

private:
	enum class EWorkMode : uint8 { Single, Batch, Rule };
	enum class ERightTab : uint8 { Styles, Parts };

	TSharedRef<SWidget> BuildTopBar();
	TSharedRef<SWidget> BuildLeftPanel();
	TSharedRef<SWidget> BuildRightPanel();
	TSharedRef<SWidget> BuildDock();
	TSharedRef<SWidget> BuildViewportHud();

	TSharedRef<SWidget> MakeSectionHeader(const FText& Title, const FText& Hint);
	TSharedRef<SWidget> MakeWorkModeButton(EWorkMode Mode, FName IconOff, FName IconOn, const FText& Label, const FText& Code);
	TSharedRef<SWidget> MakeChip(const FString& Key, const FText& Label, bool bTypeChip, const FLinearColor& Dot = FLinearColor::Transparent);
	TSharedRef<SWidget> MakeToggleRow(const FText& Label, TAttribute<ECheckBoxState> IsChecked, FOnCheckStateChanged OnChanged);
	TSharedRef<SWidget> MakeFlatButton(const FText& Label, FOnClicked OnClicked, bool bPrimary, bool bGhost = false);
	TSharedRef<SWidget> MakeParamSlider(const FText& Label, float* Value, float Min, float Max, int32 Decimals);

	void RebuildBuildingList();
	void RebuildStyleGrid();
	void RebuildPartList();
	void RebuildParamSliders();
	void RebuildTypeChips();
	void RebuildStateChips();
	void RefreshSelectionUI();
	void AppendLog(const FString& Line);
	void ApplyFilters();
	void EnsurePreviewInLevel();
	void FocusSelectedInViewport();
	/** Generate the dynamic <Id>_Base shell and attach it to the record's preview actor. */
	bool ApplyGeneratedMeshToRecord(FCBGBuildingRecord& Record);
	void ApplyScanReport(const FCBGTilesetScanReport& Report);
	void RefreshScanUI();
	void RebuildPhase2Checklist();
	void AppendNewMonitorLogs();
	void AppendNewScanLogs();
	FString BuildScanReportJson() const;
	EActiveTimerReturnType OnStabilityTick(double InCurrentTime, float InDeltaTime);

	FReply OnSelectBuilding(FString BuildingId);
	FReply OnSelectStyle(int32 StyleIndex);
	FReply OnApplyStyle();
	FReply OnGenerate();
	FReply OnApplyB030Mesh();
	FReply OnRollback();
	FReply OnBatchAdd();
	FReply OnScanTileset();
	FReply OnExportReport();
	FReply OnToggleMonitor();
	FReply OnFocusViewport();
	FReply OnSpawnPreview();
	FReply OnLoadP1P2Catalog();
	bool LoadP1P2CatalogIntoPanel(bool bSpawnPreview);
	FReply OnSetWorkMode(EWorkMode Mode);
	FReply OnSetRightTab(ERightTab Tab);
	FReply OnSetTypeFilter(FString Type);
	FReply OnSetStateFilter(FString State);
	FReply OnToggleViewPill(int32 PillIndex);

	TArray<FCBGBuildingRecord> AllBuildings;
	TArray<FCBGBuildingRecord> FilteredBuildings;
	FCBGFacadeParams Params;
	FString SelectedId;
	int32 SelectedStyleIndex = 0;
	EWorkMode WorkMode = EWorkMode::Single;
	ERightTab RightTab = ERightTab::Styles;
	FString TypeFilter = TEXT("全部");
	FString StateFilter = TEXT("all");
	FString SearchText;

	bool bReplacePerBuilding = true;
	bool bKeepRawOnFail = true;
	bool bViewPick = true;
	bool bViewFacade = true;
	bool bViewWire = false;

	FCBGPreviewWorld PreviewWorld;
	FCBGTilesetScanReport LastScan;
	FCBGStabilityMonitor Stability;
	int32 MonitorLogCursor = 0;
	int32 ScanLogCursor = 0;
	TSharedPtr<FActiveTimerHandle> StabilityTimer;
	TArray<FString> LogLines;

	TSharedPtr<STextBlock> ScanTilesetNameText;
	TSharedPtr<STextBlock> ScanSourceText;
	TSharedPtr<STextBlock> ScanExtFeaturesText;
	TSharedPtr<STextBlock> ScanMetadataText;
	TSharedPtr<STextBlock> ScanFeatureMapText;
	TSharedPtr<STextBlock> ScanRateText;
	TSharedPtr<STextBlock> ScanTagText;
	TSharedPtr<STextBlock> MonitorButtonText;
	TSharedPtr<STextBlock> StabilityStatusText;
	TSharedPtr<SVerticalBox> Phase2ChecklistBox;

	TSharedPtr<SVerticalBox> BuildingListBox;
	TSharedPtr<SWrapBox> StyleGridBox;
	TSharedPtr<SVerticalBox> PartListBox;
	TSharedPtr<SWrapBox> ParamBox;
	TSharedPtr<SWrapBox> TypeChipBox;
	TSharedPtr<SWrapBox> StateChipBox;
	TSharedPtr<SVerticalBox> LogBox;
	TSharedPtr<STextBlock> SelIdText;
	TSharedPtr<STextBlock> SelStateText;
	TSharedPtr<STextBlock> SelMetaText;
	TSharedPtr<STextBlock> SelFeatureText;
	TSharedPtr<STextBlock> StyleNoteText;
	TSharedPtr<STextBlock> HudSelText;
	TSharedPtr<STextBlock> CountTotalText;
	TSharedPtr<STextBlock> CountDoneText;
	TSharedPtr<STextBlock> FilterCountText;
	TSharedPtr<STextBlock> OpHintText;
	TSharedPtr<SWidget> StylePaneHost;
	TSharedPtr<SWidget> PartsPaneHost;
};
