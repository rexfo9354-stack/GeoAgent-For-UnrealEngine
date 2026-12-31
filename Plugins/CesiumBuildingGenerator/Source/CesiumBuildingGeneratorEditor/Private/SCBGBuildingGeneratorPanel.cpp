#include "SCBGBuildingGeneratorPanel.h"
#include "CBGP1P2Catalog.h"
#include "CBGBuildingGeneratorStyle.h"
#include "CBGBuildingMeshBuilder.h"
#include "CBGMockData.h"
#include "CBGTilesetScanner.h"
#include "Editor.h"
#include "EditorViewportClient.h"
#include "LevelEditorViewport.h"
#include "SceneView.h"
#include "Engine/World.h"
#include "Brushes/SlateColorBrush.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Policies/PrettyJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#define LOCTEXT_NAMESPACE "SCBGBuildingGeneratorPanel"

namespace CBGUI
{
	/** Strict 1:1 palette from building-facade.html :root + component CSS. */
	static FLinearColor Hex(const TCHAR* SRGB)
	{
		return FLinearColor::FromSRGBColor(FColor::FromHex(SRGB));
	}

	static const FLinearColor Bg   = Hex(TEXT("07090D"));
	static const FLinearColor P1   = Hex(TEXT("11141B"));
	static const FLinearColor P2   = Hex(TEXT("171C24"));
	static const FLinearColor P3   = Hex(TEXT("1E2430"));
	static const FLinearColor Line = Hex(TEXT("242B38"));
	static const FLinearColor Line2= Hex(TEXT("333D4E"));
	static const FLinearColor Tx   = Hex(TEXT("E4E9F2"));
	static const FLinearColor Tx2  = Hex(TEXT("9AA5B8"));
	static const FLinearColor Tx3  = Hex(TEXT("68758C"));
	static const FLinearColor Acc  = Hex(TEXT("FF8A3C"));
	static const FLinearColor AccSoft = Hex(TEXT("FFB27A"));
	static const FLinearColor AccHot  = Hex(TEXT("FF9A52"));
	static const FLinearColor Grn  = Hex(TEXT("42D1A6"));
	static const FLinearColor Red  = Hex(TEXT("FF5A6E"));
	static const FLinearColor Blu  = Hex(TEXT("58A6FF"));

	static const FLinearColor TopBarTop = Hex(TEXT("141821"));
	static const FLinearColor TopBarBot = Hex(TEXT("0F1218"));
	static const FLinearColor TopBorder = Hex(TEXT("222937"));
	static const FLinearColor LogoBot   = Hex(TEXT("1A1510"));
	static const FLinearColor LogoTop   = Hex(TEXT("2B2118"));
	static const FLinearColor LogoBorder= Hex(TEXT("B4642A"));
	static const FLinearColor VerBorder = Hex(TEXT("2A3242"));
	static const FLinearColor VerTx     = Hex(TEXT("63708A"));
	static const FLinearColor CrumbTx   = Hex(TEXT("5F6B80"));
	static const FLinearColor BrandTx   = Hex(TEXT("E9EDF5"));
	static const FLinearColor StatLabel = Hex(TEXT("616E85"));
	static const FLinearColor CpillBg   = Hex(TEXT("10201B"));
	static const FLinearColor CpillBrd  = Hex(TEXT("245043"));
	static const FLinearColor CpillTx   = Hex(TEXT("63DCB4"));
	static const FLinearColor TbtnBg    = Hex(TEXT("1B212B"));
	static const FLinearColor TbtnBrd   = Hex(TEXT("2D3543"));
	static const FLinearColor TbtnTx    = Hex(TEXT("B4BECF"));
	static const FLinearColor TbtnHover = Hex(TEXT("222A36"));

	static const FLinearColor SecBorder = Hex(TEXT("1B222D"));
	static const FLinearColor ModeBg    = Hex(TEXT("161B23"));
	static const FLinearColor ModeBrd   = Hex(TEXT("262E3B"));
	static const FLinearColor ModeTx    = Hex(TEXT("8D99AD"));
	static const FLinearColor ModeMs    = Hex(TEXT("4D5869"));
	static const FLinearColor ModeOnTop = Hex(TEXT("2B2017"));
	static const FLinearColor ModeOnBot = Hex(TEXT("1C1813"));
	static const FLinearColor ModeOnBrd = Hex(TEXT("B4642A"));
	static const FLinearColor ModeOnTx  = Hex(TEXT("FFB27A"));
	static const FLinearColor ModeOnMs  = Hex(TEXT("B4642A"));

	static const FLinearColor DsBg     = Hex(TEXT("161B23"));
	static const FLinearColor DsBrd    = Hex(TEXT("28303E"));
	static const FLinearColor DsIcBg   = Hex(TEXT("1D3340"));
	static const FLinearColor DsIcTx   = Hex(TEXT("6CC7E8"));
	static const FLinearColor ChkBox   = Hex(TEXT("173B31"));
	static const FLinearColor ChkMark  = Hex(TEXT("4FD0A8"));
	static const FLinearColor TagOkBg  = Hex(TEXT("122420"));
	static const FLinearColor TagOkBrd = Hex(TEXT("22604F"));
	static const FLinearColor TagOkTx  = Hex(TEXT("4FD0A8"));
	static const FLinearColor PbarBg   = Hex(TEXT("202734"));
	static const FLinearColor PbarFill = Hex(TEXT("42D1A6"));

	static const FLinearColor SearchBg = Hex(TEXT("151A22"));
	static const FLinearColor SearchBr = Hex(TEXT("262E3B"));
	static const FLinearColor ChipBg   = Hex(TEXT("161B23"));
	static const FLinearColor ChipBrd  = Hex(TEXT("242C38"));
	static const FLinearColor ChipTx   = Hex(TEXT("7C8899"));
	static const FLinearColor ChipOnBg = Hex(TEXT("1D2A33"));
	static const FLinearColor ChipOnBr = Hex(TEXT("3A5C6B"));
	static const FLinearColor ChipOnTx = Hex(TEXT("8ED4E4"));

	static const FLinearColor BrowHoverBg = Hex(TEXT("171D26"));
	static const FLinearColor BrowOnBg    = Hex(TEXT("251D14"));
	static const FLinearColor BrowOnBrd   = Hex(TEXT("7A4A24"));
	static const FLinearColor BrowOnTx    = Hex(TEXT("FFC79B"));
	static const FLinearColor BidTx       = Hex(TEXT("63708A"));
	static const FLinearColor BidOnTx     = Hex(TEXT("B4642A"));

	static const FLinearColor SwtOff = Hex(TEXT("242C38"));
	static const FLinearColor SwtOn  = Hex(TEXT("1D5A47"));
	static const FLinearColor SwtKnobOff = Hex(TEXT("6B7688"));
	static const FLinearColor SwtKnobOn  = Hex(TEXT("5AE0B6"));
	static const FLinearColor TipTx  = Hex(TEXT("5E6B80"));
	static const FLinearColor TipB   = Hex(TEXT("7FE8CC"));

	static const FLinearColor TabTx   = Hex(TEXT("68758C"));
	static const FLinearColor TabOnTx = Hex(TEXT("FFB27A"));
	static const FLinearColor ScardBg = Hex(TEXT("161B23"));
	static const FLinearColor ScardBr = Hex(TEXT("242C38"));
	static const FLinearColor ScardOnBg = Hex(TEXT("201A14"));
	static const FLinearColor ScardOnBr = Hex(TEXT("B4642A"));
	static const FLinearColor SnTx    = Hex(TEXT("C3CBD9"));
	static const FLinearColor SnOnTx  = Hex(TEXT("FFC79B"));
	static const FLinearColor SsTx    = Hex(TEXT("4F5B6D"));
	static const FLinearColor ThumbBg = Hex(TEXT("1B212B"));
	static const FLinearColor LibFoot = Hex(TEXT("0F1218"));
	static const FLinearColor ActTop  = Hex(TEXT("C4641F"));
	static const FLinearColor ActBot  = Hex(TEXT("9A4A15"));
	static const FLinearColor ActBrd  = Hex(TEXT("D8802F"));
	static const FLinearColor ActTx   = Hex(TEXT("FFE0C4"));

	static const FLinearColor DockTop = Hex(TEXT("12161D"));
	static const FLinearColor DockBot = Hex(TEXT("0D1015"));
	static const FLinearColor DockSep = Hex(TEXT("1D2430"));
	static const FLinearColor CurTx   = Hex(TEXT("E0E6F0"));
	static const FLinearColor MetaTx  = Hex(TEXT("7C8899"));
	static const FLinearColor Meta2Tx = Hex(TEXT("5F6B80"));
	static const FLinearColor Meta2B  = Hex(TEXT("8ED4E4"));
	static const FLinearColor ParamLb = Hex(TEXT("8D99AD"));
	static const FLinearColor SliderTrack = Hex(TEXT("3A4457"));
	static const FLinearColor BtnBg   = Hex(TEXT("1A202A"));
	static const FLinearColor BtnBrd  = Hex(TEXT("2C3543"));
	static const FLinearColor BtnTx   = Hex(TEXT("B8C2D1"));
	static const FLinearColor BtnHover= Hex(TEXT("202834"));
	static const FLinearColor GhostTx = Hex(TEXT("6E7B90"));

	static const FLinearColor HudBg   = FLinearColor(14.f/255.f, 18.f/255.f, 24.f/255.f, 0.88f);
	static const FLinearColor HudBrd  = FLinearColor(70.f/255.f, 85.f/255.f, 110.f/255.f, 0.40f);
	static const FLinearColor PillOff = FLinearColor(18.f/255.f, 22.f/255.f, 29.f/255.f, 0.82f);
	static const FLinearColor PillOn  = FLinearColor(30.f/255.f, 45.f/255.f, 40.f/255.f, 0.85f);
	static const FLinearColor OpHintBg= FLinearColor(14.f/255.f, 18.f/255.f, 24.f/255.f, 0.70f);

	constexpr float TopBarH = 52.f;
	constexpr float DockH = 118.f;
	constexpr float LeftW = 318.f;
	constexpr float RightW = 320.f;

	static FSlateBrush MakeSolid(const FLinearColor& C)
	{
		FSlateBrush B;
		B.DrawAs = ESlateBrushDrawType::Box;
		B.TintColor = FSlateColor(C);
		B.Margin = FMargin(0.f);
		return B;
	}

	static FButtonStyle BuildBtn(bool bPrimary, bool bGhost)
	{
		FButtonStyle S;
		if (bPrimary)
		{
			S.SetNormal(MakeSolid(ActBot));
			S.SetHovered(MakeSolid(Hex(TEXT("D97227"))));
			S.SetPressed(MakeSolid(ActBot * 0.9f));
		}
		else if (bGhost)
		{
			S.SetNormal(MakeSolid(FLinearColor(0, 0, 0, 0)));
			S.SetHovered(MakeSolid(Hex(TEXT("171D26"))));
			S.SetPressed(MakeSolid(Hex(TEXT("11141B"))));
		}
		else
		{
			S.SetNormal(MakeSolid(BtnBg));
			S.SetHovered(MakeSolid(BtnHover));
			S.SetPressed(MakeSolid(BtnBg * 0.9f));
		}
		S.NormalPadding = FMargin(8.f, 4.f);
		S.PressedPadding = FMargin(8.f, 4.f);
		return S;
	}

	static const FButtonStyle& Flat()
	{
		static const FButtonStyle S = BuildBtn(false, false);
		return S;
	}
	static const FButtonStyle& Primary()
	{
		static const FButtonStyle S = BuildBtn(true, false);
		return S;
	}
	static const FButtonStyle& Ghost()
	{
		static const FButtonStyle S = BuildBtn(false, true);
		return S;
	}
	static const FButtonStyle& Invisible()
	{
		static FButtonStyle S = []()
		{
			FButtonStyle B;
			B.SetNormal(MakeSolid(FLinearColor(0, 0, 0, 0)));
			B.SetHovered(MakeSolid(FLinearColor(0, 0, 0, 0)));
			B.SetPressed(MakeSolid(FLinearColor(0, 0, 0, 0)));
			B.NormalPadding = FMargin(0);
			B.PressedPadding = FMargin(0);
			return B;
		}();
		return S;
	}

	static FCBGBuildingRecord* FindBuilding(TArray<FCBGBuildingRecord>& Arr, const FString& Id)
	{
		return Arr.FindByPredicate([&](const FCBGBuildingRecord& B) { return B.Id == Id; });
	}

	static FLinearColor TypeDot(const FString& Type)
	{
		if (Type == TEXT("住宅")) return Hex(TEXT("6FB3E0"));
		if (Type == TEXT("商业")) return Hex(TEXT("E0B06F"));
		if (Type == TEXT("办公")) return Hex(TEXT("A78BFA"));
		if (Type == TEXT("工业")) return Hex(TEXT("8D9AA5"));
		return FLinearColor::Transparent;
	}

	static FLinearColor StatusDot(ECBGBuildingStatus S)
	{
		return CBGBuildingStatusColor(S);
	}

	static const FLinearColor SepV = Hex(TEXT("252C3A"));
	static const FLinearColor DoneStat = Hex(TEXT("5AE0B6"));
}

// Outside CBGUI: shorthand for palette helpers used in panel builders.
#define Hex CBGUI::Hex

void SCBGBuildingGeneratorPanel::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::SelfHitTestInvisible);

	{
		FString LoadErr;
		TArray<FCBGBuildingRecord> P1P2;
		if (FCBGP1P2Catalog::LoadBuildingsWithTemplate(FCBGP1P2Catalog::DefaultCsvPath(), P1P2, LoadErr))
		{
			AllBuildings = MoveTemp(P1P2);
		}
		else
		{
			AllBuildings = FCBGMockData::BuildCity();
		}
	}
	if (AllBuildings.Num() > 0)
	{
		SelectedId = AllBuildings[AllBuildings.Num() / 2].Id;
		if (const FCBGBuildingRecord* Sel = CBGUI::FindBuilding(AllBuildings, SelectedId))
		{
			SelectedStyleIndex = Sel->StyleIndex;
		}
	}
	ApplyFilters();

	ChildSlot
	[
		SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot().VAlign(VAlign_Top).HAlign(HAlign_Fill)
		[
			SNew(SBox).Visibility(EVisibility::Visible)[BuildTopBar()]
		]
		+ SOverlay::Slot().VAlign(VAlign_Fill).HAlign(HAlign_Left)
		.Padding(FMargin(0.f, CBGUI::TopBarH, 0.f, CBGUI::DockH))
		[
			SNew(SBox).Visibility(EVisibility::Visible)[BuildLeftPanel()]
		]
		+ SOverlay::Slot().VAlign(VAlign_Fill).HAlign(HAlign_Right)
		.Padding(FMargin(0.f, CBGUI::TopBarH, 0.f, CBGUI::DockH))
		[
			SNew(SBox).Visibility(EVisibility::Visible)[BuildRightPanel()]
		]
		+ SOverlay::Slot().VAlign(VAlign_Bottom).HAlign(HAlign_Fill)
		[
			SNew(SBox).Visibility(EVisibility::Visible)[BuildDock()]
		]
		+ SOverlay::Slot().VAlign(VAlign_Fill).HAlign(HAlign_Fill)
		.Padding(FMargin(CBGUI::LeftW, CBGUI::TopBarH, CBGUI::RightW, CBGUI::DockH))
		[
			SNew(SBox).Visibility(EVisibility::SelfHitTestInvisible)[BuildViewportHud()]
		]
	];

	RebuildTypeChips();
	RebuildStateChips();
	RebuildBuildingList();
	RebuildStyleGrid();
	RebuildPartList();
	RebuildParamSliders();
	RefreshSelectionUI();
	AppendLog(TEXT("[BFS] chrome loaded"));
	if (AllBuildings.Num() > 0 && !AllBuildings[0].TemplateId.IsEmpty())
	{
		AppendLog(FString::Printf(TEXT("[TIF∩SHP] 启动已载入 %d 栋 — 点「加载TIF区建筑」或「生成预览体」写入关卡"), AllBuildings.Num()));
	}
	else
	{
		AppendLog(TEXT("[BFS] 使用假数据城市；可将 P1P2 CSV 放到 Data/ShushanPCG/p1p2_tif_region/"));
	}

	StabilityTimer = RegisterActiveTimer(
		0.5f,
		FWidgetActiveTimerDelegate::CreateSP(
			this, &SCBGBuildingGeneratorPanel::OnStabilityTick));
}

SCBGBuildingGeneratorPanel::~SCBGBuildingGeneratorPanel()
{
	if (StabilityTimer.IsValid())
	{
		UnRegisterActiveTimer(StabilityTimer.ToSharedRef());
		StabilityTimer.Reset();
	}

	if (GEditor)
	{
		if (UWorld* World = GEditor->GetEditorWorldContext().World())
		{
			PreviewWorld.Clear(World);
		}
	}
}

TSharedRef<SWidget> SCBGBuildingGeneratorPanel::MakeSectionHeader(const FText& Title, const FText& Hint)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(Title)
			.ColorAndOpacity(CBGUI::Tx3)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
		]
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[
			SNew(SSpacer)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(Hint)
			.ColorAndOpacity(CBGUI::ModeMs)
			.Font(FCoreStyle::GetDefaultFontStyle("Mono", 7))
		];
}

TSharedRef<SWidget> SCBGBuildingGeneratorPanel::MakeWorkModeButton(
	EWorkMode Mode, FName IconOff, FName IconOn, const FText& Label, const FText& Code)
{
	return SNew(SBox).Padding(FMargin(0, 0, 0, 6))
	[
		SNew(SBorder)
		.Padding(FMargin(1))
		.BorderImage_Lambda([this, Mode]()
		{
			static FSlateColorBrush OnB(CBGUI::ModeOnBrd);
			static FSlateColorBrush OffB(CBGUI::ModeBrd);
			return WorkMode == Mode ? &OnB : &OffB;
		})
		[
			SNew(SButton)
			.ButtonStyle(&CBGUI::Invisible())
			.ContentPadding(FMargin(0))
			.OnClicked(this, &SCBGBuildingGeneratorPanel::OnSetWorkMode, Mode)
			[
				SNew(SBorder)
				.Padding(FMargin(10, 8))
				.BorderImage_Lambda([this, Mode]()
				{
					static FSlateColorBrush OnB(CBGUI::ModeOnBot);
					static FSlateColorBrush OffB(CBGUI::ModeBg);
					return WorkMode == Mode ? &OnB : &OffB;
				})
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 9, 0)
					[
						SNew(SBox).WidthOverride(16).HeightOverride(16)
						[
							SNew(SImage)
							.Image_Lambda([this, Mode, IconOff, IconOn]() -> const FSlateBrush*
							{
								return FCBGBuildingGeneratorStyle::Get().GetBrush(
									WorkMode == Mode ? IconOn : IconOff);
							})
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(Label)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
						.ColorAndOpacity_Lambda([this, Mode]()
						{
							return WorkMode == Mode ? FSlateColor(CBGUI::ModeOnTx) : FSlateColor(CBGUI::ModeTx);
						})
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(Code)
						.Font(FCoreStyle::GetDefaultFontStyle("Mono", 7))
						.ColorAndOpacity_Lambda([this, Mode]()
						{
							return WorkMode == Mode ? FSlateColor(CBGUI::ModeOnMs) : FSlateColor(CBGUI::ModeMs);
						})
					]
				]
			]
		]
	];
}

TSharedRef<SWidget> SCBGBuildingGeneratorPanel::MakeChip(
	const FString& Key, const FText& Label, bool bTypeChip, const FLinearColor& Dot)
{
	return SNew(SBox).Padding(FMargin(0, 0, 4, 4))
	[
		SNew(SBorder)
		.Padding(FMargin(1))
		.BorderImage_Lambda([this, Key, bTypeChip]()
		{
			static FSlateColorBrush OnB(CBGUI::ChipOnBr);
			static FSlateColorBrush OffB(CBGUI::ChipBrd);
			const bool bOn = bTypeChip ? (TypeFilter == Key) : (StateFilter == Key);
			return bOn ? &OnB : &OffB;
		})
		[
			SNew(SButton)
			.ButtonStyle(&CBGUI::Invisible())
			.ContentPadding(FMargin(0))
			.OnClicked_Lambda([this, Key, bTypeChip]()
			{
				return bTypeChip ? OnSetTypeFilter(Key) : OnSetStateFilter(Key);
			})
			[
				SNew(SBorder)
				.Padding(FMargin(7, 3))
				.BorderImage_Lambda([this, Key, bTypeChip]()
				{
					static FSlateColorBrush OnB(CBGUI::ChipOnBg);
					static FSlateColorBrush OffB(CBGUI::ChipBg);
					const bool bOn = bTypeChip ? (TypeFilter == Key) : (StateFilter == Key);
					return bOn ? &OnB : &OffB;
				})
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)
					[
						SNew(SBox)
						.WidthOverride(5).HeightOverride(5)
						.Visibility(Dot.A > 0.01f ? EVisibility::Visible : EVisibility::Collapsed)
						[
							SNew(SBorder).BorderImage(new FSlateColorBrush(Dot))
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(Label)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
						.ColorAndOpacity_Lambda([this, Key, bTypeChip]()
						{
							const bool bOn = bTypeChip ? (TypeFilter == Key) : (StateFilter == Key);
							return bOn ? FSlateColor(CBGUI::ChipOnTx) : FSlateColor(CBGUI::ChipTx);
						})
					]
				]
			]
		]
	];
}

TSharedRef<SWidget> SCBGBuildingGeneratorPanel::MakeToggleRow(
	const FText& Label, TAttribute<ECheckBoxState> IsChecked, FOnCheckStateChanged OnChanged)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(Label)
			.ColorAndOpacity(CBGUI::Tx2)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SCheckBox)
			.IsChecked(IsChecked)
			.OnCheckStateChanged(OnChanged)
		];
}

TSharedRef<SWidget> SCBGBuildingGeneratorPanel::MakeFlatButton(
	const FText& Label, FOnClicked OnClicked, bool bPrimary, bool bGhost)
{
	const FButtonStyle& Style = bPrimary ? CBGUI::Primary() : (bGhost ? CBGUI::Ghost() : CBGUI::Flat());
	const FLinearColor TxColor = bPrimary ? CBGUI::ActTx : (bGhost ? CBGUI::GhostTx : CBGUI::BtnTx);

	return SNew(SBorder)
		.Padding(FMargin(1))
		.BorderImage(new FSlateColorBrush(bPrimary ? CBGUI::ActBrd : (bGhost ? CBGUI::ChipBrd : CBGUI::BtnBrd)))
		[
			SNew(SBox).HeightOverride(28.f)
			[
				SNew(SButton)
				.ButtonStyle(&Style)
				.ContentPadding(FMargin(8, 0))
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.OnClicked(OnClicked)
				[
					SNew(STextBlock)
					.Text(Label)
					.ColorAndOpacity(TxColor)
					.Font(FCoreStyle::GetDefaultFontStyle(bPrimary ? "Bold" : "Regular", 10))
				]
			]
		];
}

TSharedRef<SWidget> SCBGBuildingGeneratorPanel::MakeParamSlider(
	const FText& Label, float* Value, float Min, float Max, int32 Decimals)
{
	auto FormatValue = [Decimals](float V) -> FText
	{
		if (Decimals <= 0)
		{
			return FText::FromString(FString::Printf(TEXT("%.0f"), V));
		}
		return FText::FromString(FString::Printf(TEXT("%.1f"), V));
	};

	TSharedPtr<STextBlock> ValueText;
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 3)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(STextBlock)
				.Text(Label)
				.ColorAndOpacity(CBGUI::ParamLb)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SAssignNew(ValueText, STextBlock)
				.Text(FormatValue(*Value))
				.ColorAndOpacity(CBGUI::AccSoft)
				.Font(FCoreStyle::GetDefaultFontStyle("Mono", 9))
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SSlider)
			.Value((*Value - Min) / (Max - Min))
			.Style(&FCoreStyle::Get().GetWidgetStyle<FSliderStyle>("Slider"))
			.OnValueChanged_Lambda([Value, Min, Max, Decimals, ValueText, FormatValue](float N)
			{
				*Value = Min + N * (Max - Min);
				if (ValueText.IsValid())
				{
					ValueText->SetText(FormatValue(*Value));
				}
			})
		];
}

TSharedRef<SWidget> SCBGBuildingGeneratorPanel::BuildTopBar()
{
	return SNew(SBorder)
		.BorderImage(new FSlateColorBrush(CBGUI::TopBarTop))
		.Padding(FMargin(14, 0, 16, 0))
		[
			SNew(SBox).HeightOverride(CBGUI::TopBarH)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 9, 0)
				[
					SNew(SBorder)
					.BorderImage(new FSlateColorBrush(CBGUI::LogoBorder))
					.Padding(FMargin(1))
					[
						SNew(SBorder)
						.BorderImage(new FSlateColorBrush(CBGUI::LogoBot))
						.Padding(FMargin(5))
						[
							SNew(SBox).WidthOverride(15).HeightOverride(15)
							[
								SNew(SImage).Image(FCBGBuildingGeneratorStyle::Get().GetBrush(FCBGBuildingGeneratorStyle::Logo))
							]
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(STextBlock)
						.Text(LOCTEXT("BrandA", "Building"))
						.ColorAndOpacity(CBGUI::BrandTx)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(STextBlock)
						.Text(LOCTEXT("BrandB", "Facade"))
						.ColorAndOpacity(CBGUI::AccHot)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(9, 0, 0, 0)
				[
					SNew(SBorder)
					.BorderImage(new FSlateColorBrush(CBGUI::VerBorder))
					.Padding(FMargin(5, 2))
					[
						SNew(STextBlock)
						.Text(LOCTEXT("Ver", "BFS 1.0"))
						.ColorAndOpacity(CBGUI::VerTx)
						.Font(FCoreStyle::GetDefaultFontStyle("Mono", 7))
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(18, 0)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("Crumb", "CesiumCity_Demo  /  Cesium3DTileset  /  建筑立面生成器"))
					.ColorAndOpacity(CBGUI::CrumbTx)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)
				[
					SNew(SBorder)
					.BorderImage(new FSlateColorBrush(CBGUI::CpillBrd))
					.Padding(FMargin(1))
					[
						SNew(SBorder)
						.BorderImage(new FSlateColorBrush(CBGUI::CpillBg))
						.Padding(FMargin(9, 4))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
							[
								SNew(SBox).WidthOverride(5).HeightOverride(5)
								[
									SNew(SBorder).BorderImage(new FSlateColorBrush(CBGUI::Grn))
								]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								SNew(STextBlock)
								.Text(LOCTEXT("Cpill", "假数据模式"))
								.ColorAndOpacity(CBGUI::CpillTx)
								.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
							]
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
					[
						SAssignNew(CountTotalText, STextBlock)
						.ColorAndOpacity(CBGUI::AccSoft)
						.Font(FCoreStyle::GetDefaultFontStyle("Mono", 12))
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("BuildingsLbl", "BUILDINGS"))
						.ColorAndOpacity(CBGUI::StatLabel)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 7))
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
					[
						SAssignNew(CountDoneText, STextBlock)
						.ColorAndOpacity(CBGUI::DoneStat)
						.Font(FCoreStyle::GetDefaultFontStyle("Mono", 12))
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("GenLbl", "GENERATED"))
						.ColorAndOpacity(CBGUI::StatLabel)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 7))
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)
				[
					SNew(SBox).WidthOverride(1).HeightOverride(26)
					[
						SNew(SBorder).BorderImage(new FSlateColorBrush(CBGUI::SepV))
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
				[
					SNew(SBorder)
					.BorderImage(new FSlateColorBrush(CBGUI::TbtnBrd))
					.Padding(FMargin(1))
					[
						SNew(SBox).HeightOverride(27)
						[
							SNew(SButton)
							.ButtonStyle(&CBGUI::Flat())
							.ContentPadding(FMargin(10, 0))
							.OnClicked(this, &SCBGBuildingGeneratorPanel::OnScanTileset)
							[
								SNew(STextBlock)
								.Text(LOCTEXT("Scan", "扫描 Tileset"))
								.ColorAndOpacity(CBGUI::TbtnTx)
								.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
							]
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0)
				[
					SNew(SBorder)
					.BorderImage(new FSlateColorBrush(CBGUI::TbtnBrd))
					.Padding(FMargin(1))
					[
						SNew(SBox).HeightOverride(27)
						[
							SNew(SButton)
							.ButtonStyle(&CBGUI::Flat())
							.ContentPadding(FMargin(10, 0))
							.OnClicked(this, &SCBGBuildingGeneratorPanel::OnToggleMonitor)
							[
								SAssignNew(MonitorButtonText, STextBlock)
								.Text(LOCTEXT("Monitor", "稳定性监测"))
								.ColorAndOpacity(CBGUI::TbtnTx)
								.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
							]
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBorder)
					.BorderImage(new FSlateColorBrush(CBGUI::TbtnBrd))
					.Padding(FMargin(1))
					[
						SNew(SBox).HeightOverride(27)
						[
							SNew(SButton)
							.ButtonStyle(&CBGUI::Flat())
							.ContentPadding(FMargin(10, 0))
							.OnClicked(this, &SCBGBuildingGeneratorPanel::OnExportReport)
							[
								SNew(STextBlock)
								.Text(LOCTEXT("Export", "导出报告"))
								.ColorAndOpacity(CBGUI::TbtnTx)
								.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
							]
						]
					]
				]
			]
		];
}

TSharedRef<SWidget> SCBGBuildingGeneratorPanel::BuildLeftPanel()
{
	return SNew(SBox).WidthOverride(CBGUI::LeftW)
	[
		SNew(SBorder)
		.BorderImage(new FSlateColorBrush(CBGUI::P1))
		.Padding(0)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				SNew(SVerticalBox)

				// 工作模式
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder)
					.BorderImage(new FSlateColorBrush(CBGUI::SecBorder))
					.Padding(FMargin(14, 12, 14, 14))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 9)
						[
							MakeSectionHeader(LOCTEXT("ModeH", "工作模式"), LOCTEXT("ModeHint", "MODE"))
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							MakeWorkModeButton(EWorkMode::Single,
								FCBGBuildingGeneratorStyle::ModeSingle, FCBGBuildingGeneratorStyle::ModeSingleOn,
								LOCTEXT("ModeSingle", "单栋建筑改造"), LOCTEXT("ModeSingleCode", "SINGLE"))
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							MakeWorkModeButton(EWorkMode::Batch,
								FCBGBuildingGeneratorStyle::ModeBatch, FCBGBuildingGeneratorStyle::ModeBatchOn,
								LOCTEXT("ModeBatch", "城市批量生成"), LOCTEXT("ModeBatchCode", "BATCH"))
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							MakeWorkModeButton(EWorkMode::Rule,
								FCBGBuildingGeneratorStyle::ModeRule, FCBGBuildingGeneratorStyle::ModeRuleOn,
								LOCTEXT("ModeRule", "建筑规则编辑"), LOCTEXT("ModeRuleCode", "RULES"))
						]
					]
				]

				// 数据源
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder)
					.BorderImage(new FSlateColorBrush(CBGUI::SecBorder))
					.Padding(FMargin(14, 12, 14, 14))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 9)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SNew(STextBlock)
								.Text(LOCTEXT("SrcH", "Cesium 数据源"))
								.ColorAndOpacity(CBGUI::Tx3)
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
							]
							+ SHorizontalBox::Slot().FillWidth(1)
							[SNew(SSpacer)]
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SNew(SBorder)
								.BorderImage(new FSlateColorBrush(CBGUI::TagOkBrd))
								.Padding(FMargin(1))
								[
									SNew(SBorder)
									.BorderImage(new FSlateColorBrush(CBGUI::TagOkBg))
									.Padding(FMargin(6, 1))
									[
										SAssignNew(ScanTagText, STextBlock)
										.Text(LOCTEXT("Live", "PHASE2"))
										.ColorAndOpacity(CBGUI::TagOkTx)
										.Font(FCoreStyle::GetDefaultFontStyle("Mono", 7))
									]
								]
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 9)
						[
							SNew(SBorder)
							.BorderImage(new FSlateColorBrush(CBGUI::DsBrd))
							.Padding(FMargin(1))
							[
								SNew(SBorder)
								.BorderImage(new FSlateColorBrush(CBGUI::DsBg))
								.Padding(FMargin(8))
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 9, 0)
									[
										SNew(SBorder)
										.BorderImage(new FSlateColorBrush(CBGUI::DsIcBg))
										.Padding(FMargin(4, 2))
										[
											SNew(STextBlock)
											.Text(FText::FromString(TEXT("◈")))
											.ColorAndOpacity(CBGUI::DsIcTx)
											.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
										]
									]
									+ SHorizontalBox::Slot().FillWidth(1)
									[
										SNew(SVerticalBox)
										+ SVerticalBox::Slot().AutoHeight()
										[
											SAssignNew(ScanTilesetNameText, STextBlock)
											.Text(LOCTEXT("DsN", "未扫描 — 点击「扫描 Tileset」"))
											.ColorAndOpacity(Hex(TEXT("CDD6E3")))
											.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
										]
										+ SVerticalBox::Slot().AutoHeight()
										[
											SAssignNew(ScanSourceText, STextBlock)
											.Text(LOCTEXT("DsS", "Phase2 · 真实 Cesium Feature 验证"))
											.ColorAndOpacity(Hex(TEXT("5A6679")))
											.Font(FCoreStyle::GetDefaultFontStyle("Mono", 8))
										]
									]
								]
							]
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SAssignNew(ScanExtFeaturesText, STextBlock)
							.Text(LOCTEXT("Chk1", "·  EXT_mesh_features          待扫描"))
							.ColorAndOpacity(CBGUI::ModeTx)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)
						[
							SAssignNew(ScanMetadataText, STextBlock)
							.Text(LOCTEXT("Chk2", "·  PropertyTable 链接         待扫描"))
							.ColorAndOpacity(CBGUI::ModeTx)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)
						[
							SAssignNew(ScanFeatureMapText, STextBlock)
							.Text(LOCTEXT("Chk3", "·  Actor 级 Feature 显隐      不支持"))
							.ColorAndOpacity(CBGUI::ModeTx)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 9, 0, 0)
						[
							SNew(SBox).HeightOverride(3)
							[
								SNew(SOverlay)
								+ SOverlay::Slot()
								[SNew(SBorder).BorderImage(new FSlateColorBrush(CBGUI::PbarBg))]
								+ SOverlay::Slot().HAlign(HAlign_Left)
								[
									SNew(SBox).WidthOverride(180)
									[SNew(SBorder).BorderImage(new FSlateColorBrush(CBGUI::PbarFill))]
								]
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 5, 0, 0)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1)
							[
								SNew(STextBlock)
								.Text(LOCTEXT("PbarL", "扫描摘要"))
								.ColorAndOpacity(Hex(TEXT("5F6B80")))
								.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
							]
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SAssignNew(ScanRateText, STextBlock)
								.Text(LOCTEXT("PbarV", "—"))
								.ColorAndOpacity(Hex(TEXT("63DCB4")))
								.Font(FCoreStyle::GetDefaultFontStyle("Mono", 8))
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)
						[
							SNew(SBorder)
							.BorderImage(new FSlateColorBrush(CBGUI::Line))
							.Padding(FMargin(0, 0, 0, 1))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 4)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1)
							[
								SNew(STextBlock)
								.Text(LOCTEXT("Phase2H", "阶段 2 验证清单"))
								.ColorAndOpacity(CBGUI::Tx3)
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
							]
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SNew(STextBlock)
								.Text(LOCTEXT("Phase2H2", "8 POINTS"))
								.ColorAndOpacity(Hex(TEXT("5F6B80")))
								.Font(FCoreStyle::GetDefaultFontStyle("Mono", 7))
							]
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SAssignNew(Phase2ChecklistBox, SVerticalBox)
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
						[
							SAssignNew(StabilityStatusText, STextBlock)
							.Text(LOCTEXT("StabIdle", "稳定性监测未启动"))
							.ColorAndOpacity(Hex(TEXT("5A6679")))
							.Font(FCoreStyle::GetDefaultFontStyle("Mono", 8))
							.AutoWrapText(true)
						]
					]
				]

				// 筛选
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder)
					.BorderImage(new FSlateColorBrush(CBGUI::SecBorder))
					.Padding(FMargin(14, 12, 14, 14))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 9)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SNew(STextBlock)
								.Text(LOCTEXT("FilterH", "建筑筛选"))
								.ColorAndOpacity(CBGUI::Tx3)
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
							]
							+ SHorizontalBox::Slot().FillWidth(1)[SNew(SSpacer)]
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SAssignNew(FilterCountText, STextBlock)
								.ColorAndOpacity(CBGUI::ModeMs)
								.Font(FCoreStyle::GetDefaultFontStyle("Mono", 7))
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
						[
							SNew(SBorder)
							.BorderImage(new FSlateColorBrush(CBGUI::SearchBr))
							.Padding(FMargin(1))
							[
								SNew(SBorder)
								.BorderImage(new FSlateColorBrush(CBGUI::SearchBg))
								.Padding(FMargin(8, 0))
								[
									SNew(SBox).HeightOverride(27)
									[
										SNew(SHorizontalBox)
										+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
										[
											SNew(SBox).WidthOverride(12).HeightOverride(12)
											[
												SNew(SImage).Image(FCBGBuildingGeneratorStyle::Get().GetBrush(FCBGBuildingGeneratorStyle::Search))
											]
										]
										+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
										[
											SNew(SEditableTextBox)
											.HintText(LOCTEXT("SearchHint", "Building ID / 类型"))
											.ForegroundColor(FSlateColor(Hex(TEXT("DFE5EF"))))
											.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
											.OnTextChanged_Lambda([this](const FText& T)
											{
												SearchText = T.ToString();
												ApplyFilters();
												RebuildBuildingList();
												RefreshSelectionUI();
											})
										]
									]
								]
							]
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SAssignNew(TypeChipBox, SWrapBox).UseAllottedSize(true)
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)
						[
							SAssignNew(StateChipBox, SWrapBox).UseAllottedSize(true)
						]
					]
				]

				// 列表
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder)
					.BorderImage(new FSlateColorBrush(CBGUI::SecBorder))
					.Padding(FMargin(14, 12, 14, 10))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 9)
						[
							MakeSectionHeader(LOCTEXT("ListH", "建筑列表"), LOCTEXT("ListHint", "REGISTRY"))
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SBox).MaxDesiredHeight(206)
							[
								SNew(SScrollBox)
								+ SScrollBox::Slot()
								[
									SAssignNew(BuildingListBox, SVerticalBox)
								]
							]
						]
					]
				]

				// 替换策略
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder)
					.Padding(FMargin(14, 12, 14, 14))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 9)
						[
							MakeSectionHeader(LOCTEXT("QueueH", "替换策略"), LOCTEXT("QueueHint", "QUEUE 0"))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
						[
							MakeToggleRow(LOCTEXT("T1", "逐栋替换白膜"),
								TAttribute<ECheckBoxState>::CreateLambda([this]()
								{
									return bReplacePerBuilding ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
								}),
								FOnCheckStateChanged::CreateLambda([this](ECheckBoxState S)
								{
									bReplacePerBuilding = (S == ECheckBoxState::Checked);
								}))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
						[
							MakeToggleRow(LOCTEXT("T2", "失败保留原白膜"),
								TAttribute<ECheckBoxState>::CreateLambda([this]()
								{
									return bKeepRawOnFail ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
								}),
								FOnCheckStateChanged::CreateLambda([this](ECheckBoxState S)
								{
									bKeepRawOnFail = (S == ECheckBoxState::Checked);
								}))
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(LOCTEXT("Tip", "生成成功后才隐藏源 Feature；Cesium 瓦片卸载不影响 BuildingCache。"))
							.ColorAndOpacity(CBGUI::TipTx)
							.AutoWrapText(true)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
						]
					]
				]
			]
		]
	];
}

TSharedRef<SWidget> SCBGBuildingGeneratorPanel::BuildRightPanel()
{
	return SNew(SBox).WidthOverride(CBGUI::RightW)
	[
		SNew(SBorder)
		.BorderImage(new FSlateColorBrush(CBGUI::P1))
		.Padding(0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(new FSlateColorBrush(CBGUI::SecBorder))
				.Padding(0)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1)
					[
						SNew(SButton)
						.ButtonStyle(&CBGUI::Invisible())
						.ContentPadding(FMargin(0, 11, 0, 9))
						.HAlign(HAlign_Center)
						.OnClicked(this, &SCBGBuildingGeneratorPanel::OnSetRightTab, ERightTab::Styles)
						[
							SNew(STextBlock)
							.Text(LOCTEXT("TabStyles", "建筑风格库"))
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
							.ColorAndOpacity_Lambda([this]()
							{
								return RightTab == ERightTab::Styles ? FSlateColor(CBGUI::TabOnTx) : FSlateColor(CBGUI::TabTx);
							})
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1)
					[
						SNew(SButton)
						.ButtonStyle(&CBGUI::Invisible())
						.ContentPadding(FMargin(0, 11, 0, 9))
						.HAlign(HAlign_Center)
						.OnClicked(this, &SCBGBuildingGeneratorPanel::OnSetRightTab, ERightTab::Parts)
						[
							SNew(STextBlock)
							.Text(LOCTEXT("TabParts", "立面构件"))
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
							.ColorAndOpacity_Lambda([this]()
							{
								return RightTab == ERightTab::Parts ? FSlateColor(CBGUI::TabOnTx) : FSlateColor(CBGUI::TabTx);
							})
						]
					]
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot().Padding(FMargin(12, 10))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SAssignNew(StyleGridBox, SWrapBox)
						.UseAllottedSize(true)
						.InnerSlotPadding(FVector2D(7, 7))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SAssignNew(PartListBox, SVerticalBox)
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(new FSlateColorBrush(CBGUI::LibFoot))
				.Padding(FMargin(14, 9))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						MakeFlatButton(LOCTEXT("ApplyStyle", "应用风格到选中建筑"),
							FOnClicked::CreateSP(this, &SCBGBuildingGeneratorPanel::OnApplyStyle), true)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0).HAlign(HAlign_Center)
					[
						SAssignNew(StyleNoteText, STextBlock)
						.ColorAndOpacity(Hex(TEXT("5F6B80")))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
					]
				]
			]
		]
	];
}

TSharedRef<SWidget> SCBGBuildingGeneratorPanel::BuildDock()
{
	return SNew(SBorder)
		.BorderImage(new FSlateColorBrush(CBGUI::DockTop))
		.Padding(FMargin(18, 11, 18, 14))
		[
			SNew(SBox).HeightOverride(CBGUI::DockH - 25.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().MaxWidth(250).Padding(0, 0, 16, 0)
				[
					SNew(SBorder)
					.BorderImage(new FSlateColorBrush(CBGUI::DockSep))
					.Padding(FMargin(0, 0, 16, 0))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
							[
								SNew(SBox).WidthOverride(6).HeightOverride(6)
								[
									SNew(SBorder).BorderImage(new FSlateColorBrush(CBGUI::Acc))
								]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								SAssignNew(SelIdText, STextBlock)
								.ColorAndOpacity(CBGUI::CurTx)
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)
							[
								SNew(SBorder)
								.BorderImage(new FSlateColorBrush(CBGUI::TagOkBrd))
								.Padding(FMargin(1))
								[
									SNew(SBorder)
									.BorderImage(new FSlateColorBrush(CBGUI::TagOkBg))
									.Padding(FMargin(6, 1))
									[
										SAssignNew(SelStateText, STextBlock)
										.Font(FCoreStyle::GetDefaultFontStyle("Regular", 7))
									]
								]
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
						[
							SAssignNew(SelMetaText, STextBlock)
							.ColorAndOpacity(CBGUI::MetaTx)
							.Font(FCoreStyle::GetDefaultFontStyle("Mono", 9))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)
						[
							SAssignNew(SelFeatureText, STextBlock)
							.ColorAndOpacity(CBGUI::Meta2Tx)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
						]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4, 0)
				[
					SAssignNew(ParamBox, SWrapBox)
					.UseAllottedSize(true)
					.InnerSlotPadding(FVector2D(20, 7))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(16, 0, 0, 0)
				[
					SNew(SBox).WidthOverride(236)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 3, 0)
							[
								MakeFlatButton(LOCTEXT("Gen", "生成并替换"),
									FOnClicked::CreateSP(this, &SCBGBuildingGeneratorPanel::OnGenerate), true)
							]
							+ SHorizontalBox::Slot().FillWidth(1).Padding(3, 0, 0, 0)
							[
								MakeFlatButton(LOCTEXT("ApplyB030", "应用B030网格"),
									FOnClicked::CreateSP(this, &SCBGBuildingGeneratorPanel::OnApplyB030Mesh), true)
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 3, 0)
							[
								MakeFlatButton(LOCTEXT("Rollback", "回滚白膜"),
									FOnClicked::CreateSP(this, &SCBGBuildingGeneratorPanel::OnRollback), false)
							]
							+ SHorizontalBox::Slot().FillWidth(1).Padding(3, 0, 0, 0)
							[
								MakeFlatButton(LOCTEXT("Batch", "加入批量"),
									FOnClicked::CreateSP(this, &SCBGBuildingGeneratorPanel::OnBatchAdd), false, true)
							]
						]
					]
				]
			]
		];
}

TSharedRef<SWidget> SCBGBuildingGeneratorPanel::BuildViewportHud()
{
	auto MakePill = [this](int32 Index, const FText& Label) -> TSharedRef<SWidget>
	{
		return SNew(SBox).Padding(FMargin(0, 0, 6, 0))
		[
			SNew(SBorder)
			.Padding(FMargin(1))
			.BorderImage_Lambda([this, Index]()
			{
				static FSlateColorBrush OnB(FLinearColor(66.f/255.f, 209.f/255.f, 166.f/255.f, 0.45f));
				static FSlateColorBrush OffB(FLinearColor(80.f/255.f, 95.f/255.f, 120.f/255.f, 0.35f));
				const bool bOn = (Index == 0 && bViewPick) || (Index == 1 && bViewFacade) || (Index == 2 && bViewWire);
				return bOn ? &OnB : &OffB;
			})
			[
				SNew(SButton)
				.ButtonStyle(&CBGUI::Invisible())
				.ContentPadding(0)
				.OnClicked(this, &SCBGBuildingGeneratorPanel::OnToggleViewPill, Index)
				[
					SNew(SBorder)
					.Padding(FMargin(9, 5))
					.BorderImage_Lambda([this, Index]()
					{
						static FSlateColorBrush OnB(CBGUI::PillOn);
						static FSlateColorBrush OffB(CBGUI::PillOff);
						const bool bOn = (Index == 0 && bViewPick) || (Index == 1 && bViewFacade) || (Index == 2 && bViewWire);
						return bOn ? &OnB : &OffB;
					})
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 5, 0)
						[
							SNew(SBox).WidthOverride(5).HeightOverride(5)
							[
								SNew(SBorder)
								.BorderImage_Lambda([this, Index]()
								{
									static FSlateColorBrush OnB(CBGUI::Grn);
									static FSlateColorBrush OffB(Hex(TEXT("3A4457")));
									const bool bOn = (Index == 0 && bViewPick) || (Index == 1 && bViewFacade) || (Index == 2 && bViewWire);
									return bOn ? &OnB : &OffB;
								})
							]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(Label)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
							.ColorAndOpacity_Lambda([this, Index]()
							{
								const bool bOn = (Index == 0 && bViewPick) || (Index == 1 && bViewFacade) || (Index == 2 && bViewWire);
								return bOn ? FSlateColor(Hex(TEXT("7FE4C4"))) : FSlateColor(CBGUI::ModeTx);
							})
						]
					]
				]
			]
		];
	};

	return SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot().VAlign(VAlign_Top).HAlign(HAlign_Left).Padding(12, 12, 0, 0)
		[
			SNew(SHorizontalBox).Visibility(EVisibility::Visible)
			+ SHorizontalBox::Slot().AutoWidth()[MakePill(0, LOCTEXT("PillPick", "选择"))]
			+ SHorizontalBox::Slot().AutoWidth()[MakePill(1, LOCTEXT("PillFacade", "立面网格"))]
			+ SHorizontalBox::Slot().AutoWidth()[MakePill(2, LOCTEXT("PillWire", "线框"))]
		]
		+ SOverlay::Slot().VAlign(VAlign_Top).HAlign(HAlign_Center).Padding(0, 12, 0, 0)
		[
			SNew(SBorder)
			.Visibility(EVisibility::HitTestInvisible)
			.BorderImage(new FSlateColorBrush(CBGUI::OpHintBg))
			.Padding(FMargin(8, 3))
			[
				SNew(STextBlock)
				.Text(LOCTEXT("Zoom", "PERSPECTIVE · FOV 60° · CITY 640 m"))
				.ColorAndOpacity(Hex(TEXT("5F6B80")))
				.Font(FCoreStyle::GetDefaultFontStyle("Mono", 7))
			]
		]
		+ SOverlay::Slot().VAlign(VAlign_Top).HAlign(HAlign_Right).Padding(0, 12, 12, 0)
		[
			SNew(SBorder)
			.Visibility(EVisibility::HitTestInvisible)
			.BorderImage(new FSlateColorBrush(CBGUI::HudBrd))
			.Padding(FMargin(1))
			[
				SNew(SBorder)
				.BorderImage(new FSlateColorBrush(CBGUI::HudBg))
				.Padding(FMargin(11, 10))
				[
					SNew(SBox).WidthOverride(216)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SAssignNew(HudSelText, STextBlock)
							.ColorAndOpacity(Hex(TEXT("C3CCD9")))
							.Font(FCoreStyle::GetDefaultFontStyle("Mono", 9))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
						[
							SNew(STextBlock)
							.Text(LOCTEXT("HudSub", "MockCity · Phase1 · Shift+4"))
							.ColorAndOpacity(Hex(TEXT("5A6679")))
							.Font(FCoreStyle::GetDefaultFontStyle("Mono", 7))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 7, 0, 0)
						[
							SNew(STextBlock)
							.Text(LOCTEXT("HudR1", "已加载建筑        mock"))
							.ColorAndOpacity(CBGUI::ModeTx)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)
						[
							SNew(STextBlock)
							.Text(LOCTEXT("HudR2", "Feature 读取      假数据"))
							.ColorAndOpacity(CBGUI::ModeTx)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
						]
					]
				]
			]
		]
		+ SOverlay::Slot().VAlign(VAlign_Bottom).HAlign(HAlign_Left).Padding(14, 0, 0, 12)
		[
			SNew(SVerticalBox).Visibility(EVisibility::Visible)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(new FSlateColorBrush(CBGUI::OpHintBg))
				.Padding(FMargin(7, 3))
				[
					SNew(STextBlock)
					.Text(LOCTEXT("Coord", "X 0320.0   Y 0320.0   Z 24.6"))
					.ColorAndOpacity(Hex(TEXT("5A6679")))
					.Font(FCoreStyle::GetDefaultFontStyle("Mono", 8))
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 7, 0, 0)
			[
				SNew(SBorder)
				.BorderImage(new FSlateColorBrush(CBGUI::OpHintBg))
				.Padding(FMargin(8, 4))
				[
					SAssignNew(OpHintText, STextBlock)
					.Text(LOCTEXT("OpHint", "单击列表选中 · 拖动下方参数 · 生成预览体到关卡"))
					.ColorAndOpacity(Hex(TEXT("7C8899")))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
				[
					MakeFlatButton(LOCTEXT("LoadP1P2", "加载TIF区建筑"),
						FOnClicked::CreateSP(this, &SCBGBuildingGeneratorPanel::OnLoadP1P2Catalog), false)
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
				[
					MakeFlatButton(LOCTEXT("Spawn", "生成预览体"),
						FOnClicked::CreateSP(this, &SCBGBuildingGeneratorPanel::OnSpawnPreview), false)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakeFlatButton(LOCTEXT("Focus", "定位视口"),
						FOnClicked::CreateSP(this, &SCBGBuildingGeneratorPanel::OnFocusViewport), false)
				]
			]
		]
		+ SOverlay::Slot().VAlign(VAlign_Bottom).HAlign(HAlign_Right).Padding(0, 0, 14, 12)
		[
			SNew(SBorder)
			.Visibility(EVisibility::HitTestInvisible)
			.BorderImage(new FSlateColorBrush(CBGUI::OpHintBg))
			.Padding(FMargin(9, 5))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)
				[
					SNew(STextBlock).Text(LOCTEXT("L1", "● 白膜")).ColorAndOpacity(Hex(TEXT("7C8899")))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)
				[
					SNew(STextBlock).Text(LOCTEXT("L2", "● 生成中")).ColorAndOpacity(CBGUI::Acc)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)
				[
					SNew(STextBlock).Text(LOCTEXT("L3", "● 已生成")).ColorAndOpacity(CBGUI::Grn)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(STextBlock).Text(LOCTEXT("L4", "● 失败")).ColorAndOpacity(CBGUI::Red)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
				]
			]
		];
}

void SCBGBuildingGeneratorPanel::RebuildTypeChips()
{
	if (!TypeChipBox.IsValid()) return;
	TypeChipBox->ClearChildren();
	const TArray<TPair<FString, FText>> Items = {
		{TEXT("全部"), LOCTEXT("TAll", "全部")},
		{TEXT("住宅"), LOCTEXT("TRes", "住宅")},
		{TEXT("商业"), LOCTEXT("TCom", "商业")},
		{TEXT("办公"), LOCTEXT("TOff", "办公")},
		{TEXT("工业"), LOCTEXT("TInd", "工业")},
	};
	for (const auto& It : Items)
	{
		TypeChipBox->AddSlot()
		[
			MakeChip(It.Key, It.Value, true, CBGUI::TypeDot(It.Key))
		];
	}
}

void SCBGBuildingGeneratorPanel::RebuildStateChips()
{
	if (!StateChipBox.IsValid()) return;
	StateChipBox->ClearChildren();
	const TArray<TPair<FString, FText>> Items = {
		{TEXT("all"), LOCTEXT("SAll", "全部状态")},
		{TEXT("raw"), LOCTEXT("SRaw", "白膜")},
		{TEXT("done"), LOCTEXT("SDone", "已生成")},
		{TEXT("fail"), LOCTEXT("SFail", "失败")},
	};
	for (const auto& It : Items)
	{
		FLinearColor Dot = FLinearColor::Transparent;
		if (It.Key == TEXT("raw")) Dot = CBGBuildingStatusColor(ECBGBuildingStatus::Raw);
		if (It.Key == TEXT("done")) Dot = CBGBuildingStatusColor(ECBGBuildingStatus::Done);
		if (It.Key == TEXT("fail")) Dot = CBGBuildingStatusColor(ECBGBuildingStatus::Fail);
		StateChipBox->AddSlot()
		[
			MakeChip(It.Key, It.Value, false, Dot)
		];
	}
}

void SCBGBuildingGeneratorPanel::AppendLog(const FString& Line)
{
	LogLines.Add(Line);
	if (LogLines.Num() > 40) LogLines.RemoveAt(0, LogLines.Num() - 40);
	if (OpHintText.IsValid() && LogLines.Num() > 0)
	{
		OpHintText->SetText(FText::FromString(LogLines.Last()));
	}
}

void SCBGBuildingGeneratorPanel::ApplyFilters()
{
	FilteredBuildings.Reset();
	for (const FCBGBuildingRecord& B : AllBuildings)
	{
		if (TypeFilter != TEXT("全部") && CBGBuildingTypeLabel(B.Type) != TypeFilter) continue;
		if (StateFilter == TEXT("raw") && B.Status != ECBGBuildingStatus::Raw) continue;
		if (StateFilter == TEXT("done") && B.Status != ECBGBuildingStatus::Done) continue;
		if (StateFilter == TEXT("fail") && B.Status != ECBGBuildingStatus::Fail) continue;
		if (!SearchText.IsEmpty())
		{
			if (!B.Id.Contains(SearchText) && !B.FeatureId.Contains(SearchText)
				&& !B.TemplateId.Contains(SearchText)
				&& !CBGBuildingTypeLabel(B.Type).Contains(SearchText))
			{
				continue;
			}
		}
		FilteredBuildings.Add(B);
	}
}

void SCBGBuildingGeneratorPanel::RebuildBuildingList()
{
	if (!BuildingListBox.IsValid()) return;
	BuildingListBox->ClearChildren();
	for (const FCBGBuildingRecord& B : FilteredBuildings)
	{
		const FString Id = B.Id;
		const bool bSel = Id == SelectedId;
		const FLinearColor Dot = B.TemplateId.IsEmpty()
			? CBGUI::StatusDot(B.Status)
			: CBGTemplateColor(B.TemplateId);
		BuildingListBox->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(SBorder)
			.Padding(FMargin(1))
			.BorderImage_Lambda([this, Id]()
			{
				static FSlateColorBrush OnB(CBGUI::BrowOnBrd);
				static FSlateColorBrush OffB(FLinearColor(0, 0, 0, 0));
				return SelectedId == Id ? &OnB : &OffB;
			})
			[
				SNew(SButton)
				.ButtonStyle(&CBGUI::Invisible())
				.ContentPadding(0)
				.OnClicked(this, &SCBGBuildingGeneratorPanel::OnSelectBuilding, Id)
				[
					SNew(SBorder)
					.Padding(FMargin(6, 5))
					.BorderImage_Lambda([this, Id]()
					{
						static FSlateColorBrush OnB(CBGUI::BrowOnBg);
						static FSlateColorBrush OffB(FLinearColor(0, 0, 0, 0));
						return SelectedId == Id ? &OnB : &OffB;
					})
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 7, 0)
						[
							SNew(SBox).WidthOverride(5).HeightOverride(5)
							[SNew(SBorder).BorderImage(new FSlateColorBrush(Dot))]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 7, 0)
						[
							SNew(SBox).WidthOverride(72)
							[
								SNew(STextBlock)
								.Text(FText::FromString(Id))
								.Font(FCoreStyle::GetDefaultFontStyle("Mono", 7))
								.ColorAndOpacity(bSel ? CBGUI::BidOnTx : CBGUI::BidTx)
							]
						]
						+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(
								B.TemplateId.IsEmpty()
									? FString::Printf(TEXT("%s  %dF"), *CBGBuildingTypeLabel(B.Type), B.Floors)
									: FString::Printf(TEXT("%s  %.0f×%.0f×%.0f"),
										*B.TemplateId, B.W, B.D,
										B.HeightM > 0.f ? B.HeightM : B.Floors * 3.6f)))
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
							.ColorAndOpacity(bSel ? CBGUI::BrowOnTx : CBGUI::Tx2)
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(
								B.TemplateId.IsEmpty() ? CBGBuildingStatusLabel(B.Status) : B.TemplateId))
							.Font(FCoreStyle::GetDefaultFontStyle("Mono", 7))
							.ColorAndOpacity(B.TemplateId.IsEmpty() ? Hex(TEXT("5A6679")) : Dot)
						]
					]
				]
			]
		];
	}
	if (FilterCountText.IsValid())
	{
		FilterCountText->SetText(FText::FromString(
			FString::Printf(TEXT("%d / %d"), FilteredBuildings.Num(), AllBuildings.Num())));
	}
}

void SCBGBuildingGeneratorPanel::RebuildStyleGrid()
{
	if (!StyleGridBox.IsValid()) return;
	StyleGridBox->ClearChildren();
	if (PartListBox.IsValid())
	{
		PartListBox->SetVisibility(RightTab == ERightTab::Parts ? EVisibility::Visible : EVisibility::Collapsed);
	}
	StyleGridBox->SetVisibility(RightTab == ERightTab::Styles ? EVisibility::Visible : EVisibility::Collapsed);

	const TArray<FCBGStyleDef>& Styles = FCBGMockData::GetStyles();
	for (int32 i = 0; i < Styles.Num(); ++i)
	{
		const bool bSel = i == SelectedStyleIndex;
		const FLinearColor Wall = Styles[i].WallColor;
		StyleGridBox->AddSlot()
		[
			SNew(SBox).WidthOverride(140)
			[
				SNew(SBorder)
				.Padding(FMargin(1))
				.BorderImage_Lambda([this, i]()
				{
					static FSlateColorBrush OnB(CBGUI::ScardOnBr);
					static FSlateColorBrush OffB(CBGUI::ScardBr);
					return SelectedStyleIndex == i ? &OnB : &OffB;
				})
				[
					SNew(SButton)
					.ButtonStyle(&CBGUI::Invisible())
					.ContentPadding(0)
					.OnClicked(this, &SCBGBuildingGeneratorPanel::OnSelectStyle, i)
					[
						SNew(SBorder)
						.BorderImage_Lambda([this, i]()
						{
							static FSlateColorBrush OnB(CBGUI::ScardOnBg);
							static FSlateColorBrush OffB(CBGUI::ScardBg);
							return SelectedStyleIndex == i ? &OnB : &OffB;
						})
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(SBox).HeightOverride(52)
								[
									SNew(SBorder)
									.BorderImage(new FSlateColorBrush(CBGUI::ThumbBg))
									.HAlign(HAlign_Center).VAlign(VAlign_Center)
									[
										SNew(SBox).WidthOverride(36).HeightOverride(28)
										[
											SNew(SBorder).BorderImage(new FSlateColorBrush(Wall))
										]
									]
								]
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(7, 5, 7, 6)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(STextBlock)
									.Text(FText::FromString(Styles[i].NameCN))
									.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
									.ColorAndOpacity(bSel ? CBGUI::SnOnTx : CBGUI::SnTx)
								]
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(STextBlock)
									.Text(FText::FromString(Styles[i].NameEN))
									.Font(FCoreStyle::GetDefaultFontStyle("Mono", 7))
									.ColorAndOpacity(CBGUI::SsTx)
								]
							]
						]
					]
				]
			]
		];
	}
}

void SCBGBuildingGeneratorPanel::RebuildPartList()
{
	if (!PartListBox.IsValid()) return;
	PartListBox->ClearChildren();
	FString LastCat;
	for (const FCBGPartDef& P : FCBGMockData::GetParts())
	{
		if (P.Category != LastCat)
		{
			LastCat = P.Category;
			PartListBox->AddSlot().AutoHeight().Padding(0, 8, 0, 2)
			[
				SNew(STextBlock)
				.Text(FText::FromString(P.Category.ToUpper()))
				.ColorAndOpacity(Hex(TEXT("5A6679")))
				.Font(FCoreStyle::GetDefaultFontStyle("Mono", 7))
			];
		}
		PartListBox->AddSlot().AutoHeight().Padding(0, 0, 0, 5)
		[
			SNew(SBorder)
			.BorderImage(new FSlateColorBrush(Hex(TEXT("222A36"))))
			.Padding(FMargin(1))
			[
				SNew(SBorder)
				.BorderImage(new FSlateColorBrush(CBGUI::ScardBg))
				.Padding(FMargin(7, 6))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
					[
						SNew(SBox).WidthOverride(26).HeightOverride(26)
						[
							SNew(SBorder).BorderImage(new FSlateColorBrush(Hex(TEXT("1B222C"))))
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(P.AssetName))
							.ColorAndOpacity(Hex(TEXT("B8C2D1")))
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(P.Category))
							.ColorAndOpacity(CBGUI::SsTx)
							.Font(FCoreStyle::GetDefaultFontStyle("Mono", 7))
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBorder)
						.BorderImage(new FSlateColorBrush(CBGUI::TagOkBrd))
						.Padding(FMargin(1))
						[
							SNew(SBorder)
							.BorderImage(new FSlateColorBrush(CBGUI::TagOkBg))
							.Padding(FMargin(5, 1))
							[
								SNew(STextBlock)
								.Text(LOCTEXT("Use", "USE"))
								.ColorAndOpacity(CBGUI::TagOkTx)
								.Font(FCoreStyle::GetDefaultFontStyle("Mono", 7))
							]
						]
					]
				]
			]
		];
	}
}

void SCBGBuildingGeneratorPanel::RebuildParamSliders()
{
	if (!ParamBox.IsValid()) return;
	ParamBox->ClearChildren();

	struct FBind { FText Label; float* V; float Min; float Max; int32 Decimals; };
	TArray<FBind> Binds = {
		{LOCTEXT("PFloor", "层高 m"), &Params.FloorH, 2.8f, 5.0f, 1},
		{LOCTEXT("PWinW", "窗宽 m"), &Params.WinW, 0.8f, 3.0f, 1},
		{LOCTEXT("PWinH", "窗高 m"), &Params.WinH, 1.0f, 3.5f, 1},
		{LOCTEXT("PGap", "间距 m"), &Params.GapX, 0.2f, 2.0f, 1},
		{LOCTEXT("PBal", "阳台 m"), &Params.Bal, 0.0f, 2.5f, 1},
		{LOCTEXT("PGlass", "玻璃 %"), &Params.Glass, 10.f, 95.f, 0},
	};
	for (FBind& B : Binds)
	{
		ParamBox->AddSlot()
		[
			SNew(SBox).WidthOverride(140)
			[
				MakeParamSlider(B.Label, B.V, B.Min, B.Max, B.Decimals)
			]
		];
	}
}

void SCBGBuildingGeneratorPanel::RefreshSelectionUI()
{
	int32 Done = 0;
	for (const FCBGBuildingRecord& B : AllBuildings)
	{
		if (B.Status == ECBGBuildingStatus::Done) ++Done;
	}
	if (CountTotalText.IsValid())
	{
		CountTotalText->SetText(FText::AsNumber(AllBuildings.Num()));
	}
	if (CountDoneText.IsValid())
	{
		CountDoneText->SetText(FText::AsNumber(Done));
	}
	if (FilterCountText.IsValid())
	{
		FilterCountText->SetText(FText::FromString(
			FString::Printf(TEXT("%d / %d"), FilteredBuildings.Num(), AllBuildings.Num())));
	}

	const FCBGBuildingRecord* Sel = CBGUI::FindBuilding(AllBuildings, SelectedId);
	const TArray<FCBGStyleDef>& Styles = FCBGMockData::GetStyles();
	const FString StyleName = Styles.IsValidIndex(SelectedStyleIndex) ? Styles[SelectedStyleIndex].NameCN : TEXT("-");

	if (Sel)
	{
		if (SelIdText.IsValid()) SelIdText->SetText(FText::FromString(Sel->Id));
		if (SelStateText.IsValid())
		{
			SelStateText->SetText(FText::FromString(CBGBuildingStatusLabel(Sel->Status)));
			SelStateText->SetColorAndOpacity(CBGBuildingStatusColor(Sel->Status));
		}
		if (SelMetaText.IsValid())
		{
			{
				const float Hm = Sel->HeightM > 0.f ? Sel->HeightM : Sel->Floors * Params.FloorH;
				if (Sel->TemplateId.IsEmpty())
				{
					SelMetaText->SetText(FText::FromString(FString::Printf(
						TEXT("%s · %dF · %.0f×%.0f×%.0f m"),
						*CBGBuildingTypeLabel(Sel->Type), Sel->Floors, Sel->W, Sel->D, Hm)));
				}
				else
				{
					SelMetaText->SetText(FText::FromString(FString::Printf(
						TEXT("%s · %s · %.1f×%.1f×%.1f m"),
						*Sel->TemplateId, *CBGBuildingTypeLabel(Sel->Type), Sel->W, Sel->D, Hm)));
				}
			}
		}
		if (SelFeatureText.IsValid())
		{
			SelFeatureText->SetText(FText::FromString(FString::Printf(
				TEXT("Feature ID %s · Primitive %s · LOD %d"),
				*Sel->FeatureId, *Sel->Primitive, Sel->Lod)));
		}
		if (HudSelText.IsValid())
		{
			HudSelText->SetText(FText::FromString(FString::Printf(
				TEXT("●  %s · %s"), *Sel->Id,
				*(Sel->TemplateId.IsEmpty() ? StyleName : Sel->TemplateId))));
		}
		if (StyleNoteText.IsValid())
		{
			StyleNoteText->SetText(FText::FromString(FString::Printf(TEXT("当前：%s · %s"), *Sel->Id, *StyleName)));
		}
	}
}

void SCBGBuildingGeneratorPanel::EnsurePreviewInLevel()
{
	if (!GEditor) return;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World) return;
	PreviewWorld.EnsurePreviewActors(World, AllBuildings, Params.FloorH);
	AppendLog(FString::Printf(TEXT("已生成预览体 %d 栋（World Outliner: CBG_P1P2_Preview / CBG_Phase1_Preview）"), AllBuildings.Num()));
}

void SCBGBuildingGeneratorPanel::FocusSelectedInViewport()
{
	if (!GEditor) return;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World) return;
	PreviewWorld.EnsurePreviewActors(World, AllBuildings, Params.FloorH);
	PreviewWorld.FocusBuilding(World, SelectedId);
	AppendLog(FString::Printf(TEXT("关卡视口定位到 %s"), *SelectedId));
}

FReply SCBGBuildingGeneratorPanel::OnSelectBuilding(FString BuildingId)
{
	SelectedId = BuildingId;
	if (const FCBGBuildingRecord* Sel = CBGUI::FindBuilding(AllBuildings, SelectedId))
	{
		SelectedStyleIndex = Sel->StyleIndex;
	}
	RebuildBuildingList();
	RebuildStyleGrid();
	RefreshSelectionUI();
	AppendLog(FString::Printf(TEXT("选中建筑 %s"), *BuildingId));
	return FReply::Handled();
}

FReply SCBGBuildingGeneratorPanel::OnSelectStyle(int32 StyleIndex)
{
	SelectedStyleIndex = StyleIndex;
	RebuildStyleGrid();
	RefreshSelectionUI();
	return FReply::Handled();
}

FReply SCBGBuildingGeneratorPanel::OnApplyStyle()
{
	if (FCBGBuildingRecord* Sel = CBGUI::FindBuilding(AllBuildings, SelectedId))
	{
		Sel->StyleIndex = SelectedStyleIndex;
		const TArray<FCBGStyleDef>& Styles = FCBGMockData::GetStyles();
		const FString Name = Styles.IsValidIndex(SelectedStyleIndex) ? Styles[SelectedStyleIndex].NameCN : TEXT("?");
		AppendLog(FString::Printf(TEXT("应用风格「%s」→ %s"), *Name, *SelectedId));
		RefreshSelectionUI();
		RebuildBuildingList();
	}
	return FReply::Handled();
}

bool SCBGBuildingGeneratorPanel::ApplyGeneratedMeshToRecord(FCBGBuildingRecord& Record)
{
	if (!GEditor)
	{
		AppendLog(TEXT("[Mesh] 无 GEditor，无法应用动态网格"));
		return false;
	}

	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World)
	{
		AppendLog(TEXT("[Mesh] 无法获取编辑器 World"));
		return false;
	}

	PreviewWorld.EnsurePreviewActors(World, AllBuildings, Params.FloorH);
	AActor* Actor = PreviewWorld.FindActor(Record.Id);
	if (!Actor)
	{
		AppendLog(FString::Printf(
			TEXT("[Mesh] 未找到 %s 的预览 Actor，请先点击「生成预览体」"), *Record.Id));
		return false;
	}

	const FCBGBuildingMeshStats Stats =
		FCBGBuildingMeshBuilder::ApplyToActor(Actor, Record, Params.FloorH);
	if (!Stats.bSuccess)
	{
		AppendLog(FString::Printf(TEXT("[Mesh] %s 生成失败：%s"), *Record.Id, *Stats.Message));
		return false;
	}

	AppendLog(FString::Printf(
		TEXT("[Mesh] %s 动态网格已应用 · %.1f×%.1f×%.1f m · %d verts / %d tris · %s"),
		*Record.Id,
		Stats.SizeMeters.X,
		Stats.SizeMeters.Y,
		Stats.SizeMeters.Z,
		Stats.VertexCount,
		Stats.TriangleCount,
		*Stats.ComponentName));
	return true;
}

FReply SCBGBuildingGeneratorPanel::OnGenerate()
{
	if (FCBGBuildingRecord* Sel = CBGUI::FindBuilding(AllBuildings, SelectedId))
	{
		Sel->Status = ECBGBuildingStatus::Generating;
		RefreshSelectionUI();
		RebuildBuildingList();
		AppendLog(FString::Printf(TEXT("开始生成 %s …"), *SelectedId));

		Sel->StyleIndex = SelectedStyleIndex;
		const bool bApplied = ApplyGeneratedMeshToRecord(*Sel);
		Sel->Status = bApplied ? ECBGBuildingStatus::Done : ECBGBuildingStatus::Fail;

		AppendLog(FString::Printf(
			TEXT("生成%s %s → %s"),
			bApplied ? TEXT("完成") : TEXT("失败"),
			*SelectedId,
			bApplied ? TEXT("Done") : TEXT("Fail")));
		RefreshSelectionUI();
		RebuildBuildingList();
	}
	return FReply::Handled();
}

FReply SCBGBuildingGeneratorPanel::OnApplyB030Mesh()
{
	const FString TargetId = TEXT("B030");
	FCBGBuildingRecord* Record = CBGUI::FindBuilding(AllBuildings, TargetId);
	if (!Record)
	{
		AppendLog(TEXT("[B030] 未找到 B030 记录（当前 mock 数据不含该建筑）"));
		return FReply::Handled();
	}

	SelectedId = TargetId;
	SelectedStyleIndex = Record->StyleIndex;
	const bool bApplied = ApplyGeneratedMeshToRecord(*Record);
	Record->Status = bApplied ? ECBGBuildingStatus::Done : ECBGBuildingStatus::Fail;
	RefreshSelectionUI();
	RebuildBuildingList();
	return FReply::Handled();
}

FReply SCBGBuildingGeneratorPanel::OnRollback()
{
	if (FCBGBuildingRecord* Sel = CBGUI::FindBuilding(AllBuildings, SelectedId))
	{
		if (GEditor)
		{
			if (UWorld* World = GEditor->GetEditorWorldContext().World())
			{
				if (AActor* Actor = PreviewWorld.FindActor(Sel->Id))
				{
					FCBGBuildingMeshBuilder::RestoreRawPreview(Actor);
				}
			}
		}

		Sel->Status = ECBGBuildingStatus::Raw;
		AppendLog(FString::Printf(TEXT("回滚 %s → 白膜（已恢复原始预览）"), *SelectedId));
		RefreshSelectionUI();
		RebuildBuildingList();
	}
	return FReply::Handled();
}

FReply SCBGBuildingGeneratorPanel::OnBatchAdd()
{
	AppendLog(FString::Printf(TEXT("已将 %s 加入批量队列"), *SelectedId));
	return FReply::Handled();
}

void SCBGBuildingGeneratorPanel::ApplyScanReport(const FCBGTilesetScanReport& Report)
{
	LastScan = Report;
	ScanLogCursor = LastScan.LogLines.Num();
	for (const FString& Line : Report.LogLines)
	{
		AppendLog(Line);
	}
	RefreshScanUI();
}

void SCBGBuildingGeneratorPanel::AppendNewScanLogs()
{
	const int32 Count = LastScan.LogLines.Num();
	if (ScanLogCursor > Count)
	{
		ScanLogCursor = 0;
	}
	for (int32 Index = ScanLogCursor; Index < Count; ++Index)
	{
		AppendLog(LastScan.LogLines[Index]);
	}
	ScanLogCursor = Count;
}

void SCBGBuildingGeneratorPanel::AppendNewMonitorLogs()
{
	const int32 Count = Stability.Report.LogLines.Num();
	if (MonitorLogCursor > Count)
	{
		MonitorLogCursor = 0;
	}
	for (int32 Index = MonitorLogCursor; Index < Count; ++Index)
	{
		AppendLog(Stability.Report.LogLines[Index]);
	}
	MonitorLogCursor = Count;
}

void SCBGBuildingGeneratorPanel::RebuildPhase2Checklist()
{
	if (!Phase2ChecklistBox.IsValid())
	{
		return;
	}

	Phase2ChecklistBox->ClearChildren();
	for (const FCBGChecklistItem& Item : LastScan.Checklist)
	{
		const FString Prefix = Item.bPending
			? TEXT("…")
			: (Item.bPassed ? TEXT("✓") : TEXT("✕"));
		const FLinearColor Color = Item.bPending
			? CBGUI::Tx3
			: (Item.bPassed ? CBGUI::Grn : CBGUI::Red);

		Phase2ChecklistBox->AddSlot()
		.AutoHeight()
		.Padding(0, 1)
		[
			SNew(STextBlock)
			.Text(FText::FromString(FString::Printf(
				TEXT("%s %s  ·  %s"), *Prefix, *Item.Label, *Item.Detail)))
			.ColorAndOpacity(Color)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
			.AutoWrapText(true)
		];
	}

	if (LastScan.Checklist.Num() == 0)
	{
		Phase2ChecklistBox->AddSlot()
		.AutoHeight()
		[
			SNew(STextBlock)
			.Text(LOCTEXT("NoChecklist", "点击「扫描 Tileset」生成验证清单"))
			.ColorAndOpacity(CBGUI::Tx3)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
		];
	}
}

void SCBGBuildingGeneratorPanel::RefreshScanUI()
{
	if (ScanTilesetNameText.IsValid())
	{
		if (LastScan.Status == ECBGScanStatus::NotScanned)
		{
			ScanTilesetNameText->SetText(LOCTEXT("DsWait", "未扫描 — 点击「扫描 Tileset」"));
		}
		else if (LastScan.Status == ECBGScanStatus::NoTileset)
		{
			ScanTilesetNameText->SetText(LOCTEXT("DsNone", "未找到 ACesium3DTileset"));
		}
		else
		{
			ScanTilesetNameText->SetText(FText::FromString(LastScan.TilesetName));
		}
	}
	if (ScanSourceText.IsValid())
	{
		ScanSourceText->SetText(FText::FromString(
			LastScan.SourceHint.IsEmpty()
				? TEXT("Phase2 · 真实 Cesium Feature 验证")
				: LastScan.SourceHint));
	}
	if (ScanExtFeaturesText.IsValid())
	{
		ScanExtFeaturesText->SetText(FText::FromString(FString::Printf(
			TEXT("%s  EXT_mesh_features          %s"),
			LastScan.bHasExtMeshFeatures ? TEXT("✓") : TEXT("·"),
			LastScan.bHasExtMeshFeatures
				? *FString::Printf(
					TEXT("%d tile / %d prim / %lld feat"),
					LastScan.LoadedTileCount,
					LastScan.PrimitivesWithFeatures,
					LastScan.TotalFeatureIdsReported)
				: TEXT("未检测到"))));
	}
	if (ScanMetadataText.IsValid())
	{
		ScanMetadataText->SetText(FText::FromString(FString::Printf(
			TEXT("%s  EXT_structural_metadata    %s"),
			LastScan.PropertyTableCount > 0 ? TEXT("✓") : TEXT("·"),
			LastScan.PropertyTableCount > 0
				? *FString::Printf(
					TEXT("%d 表 / %d 属性%s"),
					LastScan.PropertyTableCount,
					LastScan.PropertyCount,
					LastScan.bBuildingIdChecked
						? *FString::Printf(
							TEXT(" · ID%s"),
							LastScan.bBuildingIdsUnique ? TEXT("唯一") : TEXT("重复"))
						: TEXT(""))
				: (LastScan.bHasPropertyTableLink ? TEXT("有链接 / 未读到表") : TEXT("未检测到")))));
	}
	if (ScanFeatureMapText.IsValid())
	{
		ScanFeatureMapText->SetText(FText::FromString(FString::Printf(
			TEXT("%s  Feature 级显隐              %s"),
			LastScan.bFeatureHideVerified ? TEXT("✓") : TEXT("·"),
			LastScan.bSupportsActorFeatureHide
				? TEXT("支持")
				: TEXT("无 API（材质遮罩/离线拆分）"))));
	}
	if (ScanRateText.IsValid())
	{
		if (Stability.bActive)
		{
			ScanRateText->SetText(FText::FromString(FString::Printf(
				TEXT("监测中 %d 样本"), Stability.Report.SampleIndex)));
		}
		else if (LastScan.bHasLastPick)
		{
			ScanRateText->SetText(FText::FromString(FString::Printf(
				TEXT("Pick %lld"), LastScan.LastPickedFeatureId)));
		}
		else
		{
			ScanRateText->SetText(FText::FromString(FString::Printf(
				TEXT("feat≈%lld"), LastScan.TotalFeatureIdsReported)));
		}
	}
	if (ScanTagText.IsValid())
	{
		FText ScanTag = LOCTEXT("TagP2", "PHASE2");
		if (LastScan.Status == ECBGScanStatus::ScannedWithFeatures || LastScan.Status == ECBGScanStatus::PickReady)
		{
			ScanTag = LOCTEXT("TagLive", "LIVE");
		}
		else if (LastScan.Status == ECBGScanStatus::NoTileset)
		{
			ScanTag = LOCTEXT("TagMiss", "NONE");
		}
		ScanTagText->SetText(ScanTag);
	}
	if (MonitorButtonText.IsValid())
	{
		MonitorButtonText->SetText(FText::FromString(
			Stability.bActive ? TEXT("停止监测") : TEXT("稳定性监测")));
	}
	if (StabilityStatusText.IsValid())
	{
		const FCBGStabilityReport& StabilityReport = Stability.Report;
		if (StabilityReport.SampleIndex == 0)
		{
			StabilityStatusText->SetText(LOCTEXT("StabIdle", "稳定性监测未启动"));
			StabilityStatusText->SetColorAndOpacity(FSlateColor(Hex(TEXT("5A6679"))));
		}
		else
		{
			const bool bStable = StabilityReport.bReloadStable && LastScan.PickMismatches == 0;
			StabilityStatusText->SetText(FText::FromString(FString::Printf(
				TEXT("%s %.1fs · %d 样本 · Tile %d/峰值 %d · 载入 %d 卸载 %d 变化 %d · 重载 %d/%d · 拾取复核 %d/%d"),
				Stability.bActive ? TEXT("●") : TEXT("■"),
				StabilityReport.ElapsedSeconds,
				StabilityReport.SampleIndex,
				StabilityReport.LoadedNow,
				StabilityReport.PeakLoaded,
				StabilityReport.LoadedEvents,
				StabilityReport.UnloadedEvents,
				StabilityReport.ChangedEvents,
				StabilityReport.ReloadMatched,
				StabilityReport.ReloadMismatched,
				LastScan.PickRevalidations,
				LastScan.PickMismatches)));
			StabilityStatusText->SetColorAndOpacity(
				FSlateColor(bStable ? CBGUI::Grn : CBGUI::Red));
		}
	}

	RebuildPhase2Checklist();
}

FString SCBGBuildingGeneratorPanel::BuildScanReportJson() const
{
	const TCHAR* StatusText = TEXT("NotScanned");
	switch (LastScan.Status)
	{
	case ECBGScanStatus::NoTileset: StatusText = TEXT("NoTileset"); break;
	case ECBGScanStatus::ScannedEmptyFeatures: StatusText = TEXT("ScannedEmptyFeatures"); break;
	case ECBGScanStatus::ScannedWithFeatures: StatusText = TEXT("ScannedWithFeatures"); break;
	case ECBGScanStatus::PickReady: StatusText = TEXT("PickReady"); break;
	default: break;
	}

	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("generatedAt"), FDateTime::Now().ToIso8601());
	Root->SetStringField(TEXT("phase"), TEXT("CesiumBuildingGenerator Phase 2"));
	Root->SetStringField(TEXT("status"), StatusText);
	Root->SetStringField(TEXT("tileset"), LastScan.TilesetName);
	Root->SetNumberField(TEXT("tilesetCount"), LastScan.TilesetCount);
	Root->SetNumberField(TEXT("loadedTiles"), LastScan.LoadedTileCount);
	Root->SetNumberField(TEXT("tilesWithContent"), LastScan.TilesWithContent);
	Root->SetNumberField(TEXT("primitiveComponents"), LastScan.PrimitiveComponentCount);
	Root->SetNumberField(TEXT("primitivesWithFeatures"), LastScan.PrimitivesWithFeatures);
	Root->SetNumberField(TEXT("totalFeatureIds"), static_cast<double>(LastScan.TotalFeatureIdsReported));
	Root->SetBoolField(TEXT("hasExtMeshFeatures"), LastScan.bHasExtMeshFeatures);
	Root->SetBoolField(TEXT("hasPropertyTableLink"), LastScan.bHasPropertyTableLink);
	Root->SetNumberField(TEXT("propertyTables"), LastScan.PropertyTableCount);
	Root->SetNumberField(TEXT("properties"), LastScan.PropertyCount);
	Root->SetStringField(TEXT("buildingIdCandidate"), LastScan.BuildingIdCandidate);
	Root->SetBoolField(TEXT("buildingIdChecked"), LastScan.bBuildingIdChecked);
	Root->SetBoolField(TEXT("buildingIdsUnique"), LastScan.bBuildingIdsUnique);
	Root->SetNumberField(TEXT("duplicateBuildingIds"), LastScan.DuplicateBuildingIds);
	Root->SetNumberField(TEXT("multiFeatureTiles"), LastScan.MultiFeatureTileCount);
	Root->SetNumberField(TEXT("multiBuildingTiles"), LastScan.MultiBuildingTileCount);
	Root->SetNumberField(TEXT("maxPrimitivesPerTile"), LastScan.MaxPrimitivesPerTile);
	Root->SetNumberField(TEXT("maxFeaturesPerTile"), static_cast<double>(LastScan.MaxFeaturesPerTile));

	TSharedRef<FJsonObject> Capability = MakeShared<FJsonObject>();
	Capability->SetBoolField(TEXT("actorFeatureHide"), LastScan.bSupportsActorFeatureHide);
	Capability->SetBoolField(TEXT("primitiveHide"), LastScan.bSupportsPrimitiveHide);
	Capability->SetBoolField(TEXT("materialMasking"), LastScan.bSupportsMaterialMasking);
	Capability->SetBoolField(TEXT("offlineSplit"), LastScan.bSupportsOfflineSplit);
	Capability->SetBoolField(TEXT("shellOcclusion"), LastScan.bSupportsShellOcclusion);
	Capability->SetBoolField(TEXT("verified"), LastScan.bFeatureHideVerified);
	Capability->SetStringField(TEXT("recommendedFallback"), LastScan.RecommendedFallback);
	Capability->SetStringField(TEXT("note"), LastScan.CapabilityNote);
	Root->SetObjectField(TEXT("capability"), Capability);

	TArray<TSharedPtr<FJsonValue>> ChecklistValues;
	for (const FCBGChecklistItem& Item : LastScan.Checklist)
	{
		TSharedRef<FJsonObject> ItemObject = MakeShared<FJsonObject>();
		ItemObject->SetStringField(TEXT("key"), Item.Key);
		ItemObject->SetStringField(TEXT("label"), Item.Label);
		ItemObject->SetBoolField(TEXT("passed"), Item.bPassed);
		ItemObject->SetBoolField(TEXT("pending"), Item.bPending);
		ItemObject->SetStringField(TEXT("detail"), Item.Detail);
		ChecklistValues.Add(MakeShared<FJsonValueObject>(ItemObject));
	}
	Root->SetArrayField(TEXT("checklist"), ChecklistValues);

	TArray<TSharedPtr<FJsonValue>> TileValues;
	for (const FCBGTileScanInfo& Tile : LastScan.Tiles)
	{
		TSharedRef<FJsonObject> TileObject = MakeShared<FJsonObject>();
		TileObject->SetStringField(TEXT("id"), Tile.TileId);
		TileObject->SetNumberField(TEXT("level"), Tile.Level);
		TileObject->SetNumberField(TEXT("geometricError"), Tile.GeometricError);
		TileObject->SetStringField(TEXT("state"), Tile.StateName);
		TileObject->SetNumberField(TEXT("primitives"), Tile.PrimitiveCount);
		TileObject->SetNumberField(TEXT("primitivesWithFeatures"), Tile.PrimitivesWithFeatures);
		TileObject->SetNumberField(TEXT("featureIdSets"), static_cast<double>(Tile.FeatureIdSetCount));
		TileObject->SetNumberField(TEXT("featureCount"), static_cast<double>(Tile.FeatureCountSum));
		TileObject->SetNumberField(TEXT("propertyTables"), Tile.PropertyTableCount);
		TileObject->SetBoolField(TEXT("multiFeature"), Tile.bMultiFeature);
		TileObject->SetBoolField(TEXT("multiBuilding"), Tile.bMultiBuilding);

		TArray<TSharedPtr<FJsonValue>> TableValues;
		for (const FCBGPropertyTableScanInfo& Table : Tile.PropertyTables)
		{
			TSharedRef<FJsonObject> TableObject = MakeShared<FJsonObject>();
			TableObject->SetStringField(TEXT("name"), Table.Name);
			TableObject->SetStringField(TEXT("className"), Table.ClassName);
			TableObject->SetNumberField(TEXT("featureCount"), static_cast<double>(Table.FeatureCount));
			TableObject->SetNumberField(TEXT("propertyCount"), Table.PropertyCount);
			TableObject->SetStringField(TEXT("idProperty"), Table.CandidateIdProperty);
			TableObject->SetBoolField(TEXT("idChecked"), Table.bIdChecked);
			TableObject->SetBoolField(TEXT("idsUnique"), Table.bIdsUnique);
			TableObject->SetNumberField(TEXT("sampledFeatures"), Table.SampledFeatures);
			TableObject->SetNumberField(TEXT("uniqueIds"), Table.UniqueIds);
			TableObject->SetNumberField(TEXT("duplicateIds"), Table.DuplicateIds);

			TArray<TSharedPtr<FJsonValue>> PropertyValues;
			for (const FCBGPropertyInfo& Property : Table.Properties)
			{
				TSharedRef<FJsonObject> PropertyObject = MakeShared<FJsonObject>();
				PropertyObject->SetStringField(TEXT("name"), Property.Name);
				PropertyObject->SetStringField(TEXT("type"), Property.TypeName);
				PropertyObject->SetNumberField(TEXT("components"), static_cast<double>(Property.ComponentCount));
				PropertyObject->SetBoolField(TEXT("array"), Property.bIsArray);
				PropertyValues.Add(MakeShared<FJsonValueObject>(PropertyObject));
			}
			TableObject->SetArrayField(TEXT("properties"), PropertyValues);
			TableValues.Add(MakeShared<FJsonValueObject>(TableObject));
		}
		TileObject->SetArrayField(TEXT("propertyTables"), TableValues);
		TileValues.Add(MakeShared<FJsonValueObject>(TileObject));
	}
	Root->SetArrayField(TEXT("tiles"), TileValues);

	TSharedRef<FJsonObject> StabilityObject = MakeShared<FJsonObject>();
	StabilityObject->SetBoolField(TEXT("active"), Stability.bActive);
	StabilityObject->SetNumberField(TEXT("samples"), Stability.Report.SampleIndex);
	StabilityObject->SetNumberField(TEXT("elapsedSeconds"), Stability.Report.ElapsedSeconds);
	StabilityObject->SetNumberField(TEXT("peakLoadedTiles"), Stability.Report.PeakLoaded);
	StabilityObject->SetNumberField(TEXT("loadedEvents"), Stability.Report.LoadedEvents);
	StabilityObject->SetNumberField(TEXT("unloadedEvents"), Stability.Report.UnloadedEvents);
	StabilityObject->SetNumberField(TEXT("changedEvents"), Stability.Report.ChangedEvents);
	StabilityObject->SetNumberField(TEXT("reloadMatched"), Stability.Report.ReloadMatched);
	StabilityObject->SetNumberField(TEXT("reloadMismatched"), Stability.Report.ReloadMismatched);
	StabilityObject->SetBoolField(TEXT("reloadStable"), Stability.Report.bReloadStable);
	Root->SetObjectField(TEXT("stability"), StabilityObject);

	TSharedRef<FJsonObject> PickObject = MakeShared<FJsonObject>();
	PickObject->SetBoolField(TEXT("valid"), LastScan.bHasLastPick);
	PickObject->SetNumberField(TEXT("featureId"), static_cast<double>(LastScan.LastPickedFeatureId));
	PickObject->SetStringField(TEXT("component"), LastScan.LastPickedComponent);
	PickObject->SetStringField(TEXT("tile"), LastScan.LastPickedTileId);
	PickObject->SetNumberField(TEXT("revalidations"), LastScan.PickRevalidations);
	PickObject->SetNumberField(TEXT("mismatches"), LastScan.PickMismatches);
	Root->SetObjectField(TEXT("lastPick"), PickObject);

	FString Output;
	const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Output);
	FJsonSerializer::Serialize(Root, Writer);
	return Output;
}

bool SCBGBuildingGeneratorPanel::TryViewportFeaturePick()
{
	if (!bViewPick || !GEditor)
	{
		return false;
	}

	FEditorViewportClient* Client = static_cast<FEditorViewportClient*>(GCurrentLevelEditingViewportClient);
	if (!Client)
	{
		for (FEditorViewportClient* Candidate : GEditor->GetAllViewportClients())
		{
			if (Candidate && Candidate->IsPerspective())
			{
				Client = Candidate;
				break;
			}
		}
	}
	if (!Client || !Client->Viewport)
	{
		return false;
	}

	FViewport* Viewport = Client->Viewport;
	FSceneViewFamilyContext Family(
		FSceneViewFamily::ConstructionValues(Viewport, Client->GetScene(), Client->EngineShowFlags));
	FSceneView* View = Client->CalcSceneView(&Family);
	if (!View)
	{
		return false;
	}

	FVector Origin, Dir;
	View->DeprojectFVector2D(
		FVector2D(static_cast<float>(Viewport->GetMouseX()), static_cast<float>(Viewport->GetMouseY())),
		Origin,
		Dir);

	const bool bOk = FCBGTilesetScanner::TryPickFeature(Client->GetWorld(), Origin, Dir, LastScan);
	FCBGTilesetScanner::BuildChecklist(LastScan, &Stability);
	AppendNewScanLogs();
	RefreshScanUI();
	return bOk;
}

FReply SCBGBuildingGeneratorPanel::OnScanTileset()
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	ApplyScanReport(FCBGTilesetScanner::ScanWorld(World, &Stability));
	AppendLog(TEXT("[Phase2] 扫描完成。飞到已加载白膜附近再扫一次；点视口可选 Feature；可启动稳定性监测验证卸载/重载/LOD。"));
	return FReply::Handled();
}

FReply SCBGBuildingGeneratorPanel::OnToggleMonitor()
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World)
	{
		AppendLog(TEXT("[Monitor] 无法获取编辑器 World"));
		return FReply::Handled();
	}

	if (Stability.bActive)
	{
		FCBGTilesetScanner::StopStabilityMonitor(Stability);
	}
	else
	{
		FCBGTilesetScanner::BeginStabilityMonitor(Stability);
		MonitorLogCursor = 0;
	}

	AppendNewMonitorLogs();
	RefreshScanUI();
	return FReply::Handled();
}

EActiveTimerReturnType SCBGBuildingGeneratorPanel::OnStabilityTick(
	double InCurrentTime,
	float InDeltaTime)
{
	if (!Stability.bActive)
	{
		return EActiveTimerReturnType::Continue;
	}

	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World)
	{
		return EActiveTimerReturnType::Continue;
	}

	FCBGTilesetScanner::UpdateStabilityMonitor(Stability, World, InDeltaTime);
	FCBGTilesetScanner::RevalidateLastPick(World, LastScan);
	FCBGTilesetScanner::BuildChecklist(LastScan, &Stability);

	AppendNewScanLogs();
	AppendNewMonitorLogs();
	RefreshScanUI();
	return EActiveTimerReturnType::Continue;
}

FReply SCBGBuildingGeneratorPanel::OnExportReport()
{
	if (LastScan.Status == ECBGScanStatus::NotScanned)
	{
		AppendLog(TEXT("[Export] 尚无扫描结果，请先点击「扫描 Tileset」"));
		return FReply::Handled();
	}

	FCBGTilesetScanner::BuildChecklist(LastScan, &Stability);
	const FString Json = BuildScanReportJson();

	const FString Directory = FPaths::Combine(
		FPaths::ProjectSavedDir(), TEXT("CesiumBuildingGenerator"));
	IFileManager::Get().MakeDirectory(*Directory, true);

	const FString FilePath = FPaths::Combine(
		Directory,
		FString::Printf(
			TEXT("Phase2Report_%s.json"),
			*FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"))));

	if (FFileHelper::SaveStringToFile(Json, *FilePath))
	{
		AppendLog(FString::Printf(TEXT("[Export] Phase2 JSON 报告已导出：%s"), *FilePath));
		AppendLog(FString::Printf(
			TEXT("[Export] tiles=%d · prim=%d · feat≈%lld · 表=%d · 属性=%d · ID唯一=%s"),
			LastScan.LoadedTileCount,
			LastScan.PrimitiveComponentCount,
			LastScan.TotalFeatureIdsReported,
			LastScan.PropertyTableCount,
			LastScan.PropertyCount,
			LastScan.bBuildingIdChecked
				? (LastScan.bBuildingIdsUnique ? TEXT("YES") : TEXT("NO"))
				: TEXT("N/A")));
	}
	else
	{
		AppendLog(FString::Printf(TEXT("[Export] 写入失败：%s"), *FilePath));
	}

	return FReply::Handled();
}

FReply SCBGBuildingGeneratorPanel::OnFocusViewport()
{
	FocusSelectedInViewport();
	return FReply::Handled();
}

bool SCBGBuildingGeneratorPanel::LoadP1P2CatalogIntoPanel(bool bSpawnPreview)
{
	FString Err;
	TArray<FCBGBuildingRecord> Loaded;
	const FString Path = FCBGP1P2Catalog::DefaultCsvPath();
	if (!FCBGP1P2Catalog::LoadBuildingsWithTemplate(Path, Loaded, Err))
	{
		AppendLog(FString::Printf(TEXT("[P1P2] 加载失败: %s"), *Err));
		return false;
	}

	if (GEditor)
	{
		if (UWorld* World = GEditor->GetEditorWorldContext().World())
		{
			PreviewWorld.Clear(World);
		}
	}

	AllBuildings = MoveTemp(Loaded);
	SelectedId = AllBuildings.Num() > 0 ? AllBuildings[0].Id : FString();
	if (const FCBGBuildingRecord* Sel = CBGUI::FindBuilding(AllBuildings, SelectedId))
	{
		SelectedStyleIndex = Sel->StyleIndex;
	}
	ApplyFilters();
	RebuildBuildingList();
	RefreshSelectionUI();
	AppendLog(FString::Printf(TEXT("[TIF∩SHP] 已加载 %d 栋到列表 · %s"), AllBuildings.Num(), *Path));

	TMap<FString, int32> Hist;
	for (const FCBGBuildingRecord& B : AllBuildings)
	{
		Hist.FindOrAdd(B.TemplateId)++;
	}
	for (const TPair<FString, int32>& Pair : Hist)
	{
		AppendLog(FString::Printf(TEXT("[P1P2]   %s = %d"), *Pair.Key, Pair.Value));
	}

	if (bSpawnPreview)
	{
		EnsurePreviewInLevel();
		FocusSelectedInViewport();
	}
	return true;
}

FReply SCBGBuildingGeneratorPanel::OnLoadP1P2Catalog()
{
	LoadP1P2CatalogIntoPanel(true);
	return FReply::Handled();
}

FReply SCBGBuildingGeneratorPanel::OnSpawnPreview()
{
	EnsurePreviewInLevel();
	return FReply::Handled();
}

FReply SCBGBuildingGeneratorPanel::OnSetWorkMode(EWorkMode Mode)
{
	WorkMode = Mode;
	const TCHAR* Name = Mode == EWorkMode::Single ? TEXT("单栋建筑改造")
		: Mode == EWorkMode::Batch ? TEXT("城市批量生成") : TEXT("建筑规则编辑");
	AppendLog(FString::Printf(TEXT("工作模式 → %s"), Name));
	return FReply::Handled();
}

FReply SCBGBuildingGeneratorPanel::OnSetRightTab(ERightTab Tab)
{
	RightTab = Tab;
	RebuildStyleGrid();
	return FReply::Handled();
}

FReply SCBGBuildingGeneratorPanel::OnSetTypeFilter(FString Type)
{
	TypeFilter = Type;
	ApplyFilters();
	RebuildTypeChips();
	RebuildBuildingList();
	RefreshSelectionUI();
	return FReply::Handled();
}

FReply SCBGBuildingGeneratorPanel::OnSetStateFilter(FString State)
{
	StateFilter = State;
	ApplyFilters();
	RebuildStateChips();
	RebuildBuildingList();
	RefreshSelectionUI();
	return FReply::Handled();
}

FReply SCBGBuildingGeneratorPanel::OnToggleViewPill(int32 PillIndex)
{
	if (PillIndex == 0) bViewPick = !bViewPick;
	else if (PillIndex == 1) bViewFacade = !bViewFacade;
	else if (PillIndex == 2) bViewWire = !bViewWire;
	return FReply::Handled();
}

#undef Hex
#undef LOCTEXT_NAMESPACE
