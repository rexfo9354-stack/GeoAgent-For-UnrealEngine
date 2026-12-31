#include "SPOICameraPreviewPanel.h"
#include "POIBoundCameraComponent.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SSlider.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"

namespace
{
	static const FLinearColor GPanelBg(0.08f, 0.08f, 0.09f, 1.f);
	static const FLinearColor GPanelBorder(0.22f, 0.24f, 0.26f, 1.f);
	static const FLinearColor GCyan(0.37f, 0.91f, 0.83f, 1.f);
	static const FLinearColor GMuted(0.55f, 0.58f, 0.62f, 1.f);
	static const FLinearColor GBtnBg(0.14f, 0.15f, 0.16f, 1.f);
	static const FLinearColor GDisabled(0.35f, 0.36f, 0.38f, 1.f);

	static int32 ParsePresetIndexFromLabel(const FString& Label)
	{
		const int32 DashIdx = Label.Find(TEXT(" - "));
		if (DashIdx != INDEX_NONE)
		{
			return FCString::Atoi(*Label.Left(DashIdx).TrimStartAndEnd());
		}
		return FCString::Atoi(*Label);
	}

	static bool IsZoomPayload(EPOIBoundCameraPayload Payload)
	{
		return Payload == EPOIBoundCameraPayload::ZenmuseH20_Zoom
			|| Payload == EPOIBoundCameraPayload::ZenmuseH30_Zoom
			|| Payload == EPOIBoundCameraPayload::Hikvision_RGB_Zoom;
	}
}

void SPOICameraPreviewPanel::Construct(const FArguments& InArgs)
{
	SetCanTick(true);

	PreviewBrush.DrawAs = ESlateBrushDrawType::Image;
	PreviewBrush.TintColor = FSlateColor(FLinearColor::White);
	PreviewBrush.ImageSize = FVector2D(960.f, 540.f);

	PanelBrush = *FAppStyle::GetBrush("WhiteBrush");
	PanelBrush.TintColor = FSlateColor(GPanelBg);
	PreviewSlotBrush = *FAppStyle::GetBrush("WhiteBrush");
	PreviewSlotBrush.TintColor = FSlateColor(FLinearColor(0.02f, 0.02f, 0.025f, 1.f));

	ChildSlot
	[
		SAssignNew(LayoutRoot, SBox)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("\u9009\u4e2d POI \u540e\u663e\u793a\u9884\u89c8")))
			.ColorAndOpacity(FSlateColor(GMuted))
		]
	];

	RebuildLayout();
}

SPOICameraPreviewPanel::~SPOICameraPreviewPanel()
{
	HeldZoomDir = 0.f;
	if (UPOIBoundCameraComponent* Cam = BoundCamera.Get())
	{
		Cam->StopAllNudge();
		Cam->ClearPendingPreviewClick();
#if WITH_EDITOR
		Cam->SetEditorPresetMarkersVisible(false);
		Cam->ReleaseEditorPreviewCapture();
#endif
	}
}

void SPOICameraPreviewPanel::SetBoundCamera(UPOIBoundCameraComponent* InCamera)
{
	HeldZoomDir = 0.f;
	if (UPOIBoundCameraComponent* Old = BoundCamera.Get())
	{
		Old->StopAllNudge();
		Old->ClearPendingPreviewClick();
#if WITH_EDITOR
		Old->SetEditorPresetMarkersVisible(false);
		Old->ReleaseEditorPreviewCapture();
#endif
	}

	BoundCamera = InCamera;
	BuiltForKind.Reset();

	if (UPOIBoundCameraComponent* Cam = BoundCamera.Get())
	{
#if WITH_EDITOR
		Cam->SetEditorPresetMarkersVisible(true);
		Cam->EnsureEditorPreviewCapture();
#endif
	}

	PreviewBrush.SetResourceObject(nullptr);
	if (PreviewImage.IsValid())
	{
		PreviewImage->SetImage(&PreviewBrush);
	}

	RebuildLayout();
	RefreshPresetOptions();
	RefreshHeaderAndStatus();
}

void SPOICameraPreviewPanel::RebuildLayout()
{
	if (!LayoutRoot.IsValid())
	{
		return;
	}

	const UPOIBoundCameraComponent* Cam = BoundCamera.Get();
	const EPOIBoundCameraDeviceKind Kind = Cam ? Cam->DeviceKind : EPOIBoundCameraDeviceKind::Dome;
	BuiltForKind = Kind;

	const bool bGun = (Kind == EPOIBoundCameraDeviceKind::Gun);

	TSharedRef<SWidget> Body = bGun ? BuildGunBody() : BuildDomeBody();

	LayoutRoot->SetContent(
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
		.BorderBackgroundColor(GPanelBg)
		.Padding(10.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[ BuildPreviewCard() ]
			+ SVerticalBox::Slot().AutoHeight()[ Body ]
		]);

	RefreshPresetOptions();
	RefreshHeaderAndStatus();
}

TSharedRef<SWidget> SPOICameraPreviewPanel::BuildPreviewCard()
{
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.05f, 0.05f, 0.06f, 1.f))
		.Padding(FMargin(10.f, 8.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
			[
				SAssignNew(HeaderStatusText, STextBlock)
				.Text(FText::FromString(TEXT("\u8bbe\u5907 \u00b7 \u79bb\u7ebf")))
				.ColorAndOpacity(FSlateColor(FLinearColor(0.9f, 0.92f, 0.95f)))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Fill)
			[
				SAssignNew(PreviewFrameBox, SBox)
				.WidthOverride(640.f)
				.HeightOverride(360.f)
				[
					SNew(SBorder)
					.BorderImage(&PreviewSlotBrush)
					.Padding(0.f)
					.Cursor_Lambda([this]()
					{
						const UPOIBoundCameraComponent* Cam = BoundCamera.Get();
						return (Cam && Cam->SupportsPtzPad()) ? EMouseCursor::Crosshairs : EMouseCursor::Default;
					})
					.OnMouseButtonDown_Lambda([this](const FGeometry& Geo, const FPointerEvent& Ev)
					{
						return OnPreviewClicked(Geo, Ev);
					})
					[
						SNew(SOverlay)
						+ SOverlay::Slot()
						[
							SAssignNew(PreviewImage, SImage)
							.Image(&PreviewBrush)
							.Visibility(EVisibility::HitTestInvisible)
						]
						+ SOverlay::Slot()
						[
							SAssignNew(MarkerCanvas, SConstraintCanvas)
							.Visibility(EVisibility::HitTestInvisible)
						]
						+ SOverlay::Slot()
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Visibility_Lambda([this]()
							{
								return PreviewBrush.GetResourceObject() ? EVisibility::Collapsed : EVisibility::HitTestInvisible;
							})
							.Text(FText::FromString(TEXT("\u5b9e\u65f6\u9884\u89c8\u753b\u9762")))
							.ColorAndOpacity(FSlateColor(GMuted))
						]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
			[
				SAssignNew(PreviewHintText, STextBlock)
				.AutoWrapText(true)
				.ColorAndOpacity(FSlateColor(GCyan))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
				.Text(FText::GetEmpty())
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 4.f, 0.f, 0.f)
			[
				SAssignNew(FooterStatusText, STextBlock)
				.Text(FText::FromString(TEXT("")))
				.ColorAndOpacity(FSlateColor(GMuted))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
			]
		];
}

TSharedRef<SWidget> SPOICameraPreviewPanel::MakePanelCard(const FText& Title, TSharedRef<SWidget> Content, const FText& Footnote)
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(STextBlock)
			.Text(Title)
			.ColorAndOpacity(FSlateColor(GCyan))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Content
		];

	if (!Footnote.IsEmpty())
	{
		Box->AddSlot()
			.AutoHeight()
			.Padding(0.f, 8.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text(Footnote)
				.AutoWrapText(true)
				.ColorAndOpacity(FSlateColor(GMuted))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
			];
	}

	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.11f, 0.11f, 0.12f, 1.f))
		.Padding(10.f)
		[
			Box
		];
}

TSharedRef<SWidget> SPOICameraPreviewPanel::MakeDarkButton(const FText& Label, TFunction<FReply()> OnClick, bool bEnabled, const FLinearColor& /*IconTint*/)
{
	return SNew(SButton)
		.IsEnabled(bEnabled)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.ContentPadding(FMargin(10.f, 8.f))
		.ButtonColorAndOpacity(bEnabled ? FLinearColor(0.18f, 0.19f, 0.2f, 1.f) : FLinearColor(0.12f, 0.12f, 0.13f, 1.f))
		.OnClicked_Lambda([OnClick]() { return OnClick ? OnClick() : FReply::Handled(); })
		[
			SNew(STextBlock)
			.Text(Label)
			.ColorAndOpacity(bEnabled ? FSlateColor(FLinearColor::White) : FSlateColor(GDisabled))
			.Justification(ETextJustify::Center)
		];
}

TSharedRef<SWidget> SPOICameraPreviewPanel::MakeHoldButton(const FText& Label, TFunction<void()> OnPressed, TFunction<void()> OnReleased)
{
	return SNew(SButton)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.ContentPadding(FMargin(12.f, 10.f))
		.ButtonColorAndOpacity(FLinearColor(0.18f, 0.19f, 0.2f, 1.f))
		.ClickMethod(EButtonClickMethod::MouseDown)
		.PressMethod(EButtonPressMethod::ButtonPress)
		.OnPressed_Lambda([OnPressed]() { if (OnPressed) OnPressed(); })
		.OnReleased_Lambda([OnReleased]() { if (OnReleased) OnReleased(); })
		[
			SNew(STextBlock).Text(Label).Justification(ETextJustify::Center)
		];
}

TSharedRef<SWidget> SPOICameraPreviewPanel::BuildGunZoomPanel()
{
	TSharedRef<SWidget> Inner =
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
			[
				MakeHoldButton(FText::FromString(TEXT("+ \u653e\u5927")),
					[this]() { OnZoomPressed(1.f); },
					[this]() { OnZoomReleased(); })
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				MakeHoldButton(FText::FromString(TEXT("\u2014 \u7f29\u5c0f")),
					[this]() { OnZoomPressed(-1.f); },
					[this]() { OnZoomReleased(); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[ SNew(STextBlock).Text(FText::FromString(TEXT("\u5e7f\u89d2 2.8mm"))).ColorAndOpacity(FSlateColor(GMuted)).Font(FCoreStyle::GetDefaultFontStyle("Regular", 8)) ]
				+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Center)
				[ SNew(STextBlock).Text(FText::FromString(TEXT("6.0mm"))).ColorAndOpacity(FSlateColor(GMuted)).Font(FCoreStyle::GetDefaultFontStyle("Regular", 8)) ]
				+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right)
				[ SNew(STextBlock).Text(FText::FromString(TEXT("12mm"))).ColorAndOpacity(FSlateColor(GMuted)).Font(FCoreStyle::GetDefaultFontStyle("Regular", 8)) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
			[
				SNew(SSlider)
				.MinValue(0.f)
				.MaxValue(1.f)
				.Value_Lambda([this]() { return GetZoomAlpha(); })
				.OnValueChanged_Lambda([this](float V) { SetZoomAlpha(V); })
			]
		];

	return SNew(SBox)
		[
			MakePanelCard(
				FText::FromString(TEXT("\u53d8\u7126\u63a7\u5236 (\u4ec5\u7535\u52a8\u53d8\u7126\u67aa\u673a\u663e\u793a)")),
				Inner,
				FText::FromString(TEXT("\u5b9a\u7126\u67aa\u673a\uff1a\u6b64\u533a\u5757\u9690\u85cf\uff0c\u4ec5\u663e\u793a\u9884\u89c8")))
		];
}

TSharedRef<SWidget> SPOICameraPreviewPanel::BuildDomeZoomPanel()
{
	float MaxZ = 20.f;
	if (const UPOIBoundCameraComponent* Cam = BoundCamera.Get())
	{
		MaxZ = FMath::Max(Cam->ZoomMaxFactor, 1.f);
	}

	TSharedRef<SWidget> Inner =
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
			[
				MakeHoldButton(FText::FromString(TEXT("+ \u653e\u5927")),
					[this]() { OnZoomPressed(1.f); },
					[this]() { OnZoomReleased(); })
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				MakeHoldButton(FText::FromString(TEXT("\u2014 \u7f29\u5c0f")),
					[this]() { OnZoomPressed(-1.f); },
					[this]() { OnZoomReleased(); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SSlider)
			.MinValue(1.f)
			.MaxValue(MaxZ)
			.Value_Lambda([this]()
			{
				if (const UPOIBoundCameraComponent* Cam = BoundCamera.Get())
				{
					return Cam->GetZoomFactor();
				}
				return 1.f;
			})
			.OnValueChanged_Lambda([this](float NewValue)
			{
				if (UPOIBoundCameraComponent* Cam = BoundCamera.Get())
				{
					Cam->SetZoomFactor(NewValue);
				}
			})
		];

	return MakePanelCard(FText::FromString(TEXT("\u53d8\u7126\u63a7\u5236")), Inner);
}

TSharedRef<SWidget> SPOICameraPreviewPanel::BuildImageQualityPanel()
{
	auto ToggleBtn = [this](const FText& Label, bool& Flag, TFunction<bool()> VisiblePred) -> TSharedRef<SWidget>
	{
		return SNew(SBox)
			.Visibility_Lambda([VisiblePred]()
			{
				return (!VisiblePred || VisiblePred()) ? EVisibility::Visible : EVisibility::Collapsed;
			})
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.ContentPadding(FMargin(8.f, 10.f))
				.ButtonColorAndOpacity_Lambda([&Flag]()
				{
					return Flag ? FLinearColor(0.16f, 0.28f, 0.3f, 1.f) : FLinearColor(0.18f, 0.19f, 0.2f, 1.f);
				})
				.OnClicked_Lambda([&Flag]()
				{
					Flag = !Flag;
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text(Label).Justification(ETextJustify::Center)
				]
			];
	};

	TSharedRef<SWidget> Grid =
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
			[ ToggleBtn(FText::FromString(TEXT("\u8865\u5149\u5f00\u5173")), bFillLightOn, [this]() { return SupportsFillLight(); }) ]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[ ToggleBtn(FText::FromString(TEXT("\u65e5\u591c\u5207\u6362")), bNightMode, nullptr) ]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.ContentPadding(FMargin(8.f, 10.f))
				.ButtonColorAndOpacity(FLinearColor(0.18f, 0.19f, 0.2f, 1.f))
				.OnClicked_Lambda([this]()
				{
					bMainStream = !bMainStream;
					RefreshHeaderAndStatus();
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text_Lambda([this]()
					{
						return FText::FromString(bMainStream
							? TEXT("\u7801\u6d41\u5207\u6362 (\u4e3b)")
							: TEXT("\u7801\u6d41\u5207\u6362 (\u5b50)"));
					})
					.Justification(ETextJustify::Center)
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[ ToggleBtn(FText::FromString(TEXT("\u58f0\u97f3\u5f00\u5173")), bAudioOn, [this]() { return SupportsAudio(); }) ]
		];

	return MakePanelCard(
		FText::FromString(TEXT("\u753b\u8d28\u4e0e\u8865\u5149")),
		Grid,
		FText::FromString(TEXT("\u6309\u76f8\u673a\u8d1f\u8f7d\u80fd\u529b\u81ea\u52a8\u663e\u9690\uff1a\u5168\u5f69\u67aa\u673a\u624d\u663e\u793a\u8865\u5149\uff1b\u65e0\u58f0\u67aa\u673a\u9690\u85cf\u58f0\u97f3")));
}

TSharedRef<SWidget> SPOICameraPreviewPanel::BuildPtzPad()
{
	auto MakeNudgeBtn = [this](const FText& Label, float YawDir, float PitchDir) -> TSharedRef<SWidget>
	{
		return MakeHoldButton(Label,
			[this, YawDir, PitchDir]() { OnNudgePressed(YawDir, PitchDir); },
			[this]() { OnNudgeReleased(); });
	};

	TSharedRef<SWidget> Pad =
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f)[ MakeNudgeBtn(FText::FromString(TEXT("\u2196")), -1.f, 1.f) ]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f)[ MakeNudgeBtn(FText::FromString(TEXT("\u2191")), 0.f, 1.f) ]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f)[ MakeNudgeBtn(FText::FromString(TEXT("\u2197")), 1.f, 1.f) ]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f)[ MakeNudgeBtn(FText::FromString(TEXT("\u2190")), -1.f, 0.f) ]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f)
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.ContentPadding(FMargin(12.f, 10.f))
				.ButtonColorAndOpacity(FLinearColor(0.12f, 0.13f, 0.14f, 1.f))
				.OnPressed_Lambda([this]() { OnNudgeReleased(); })
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("\u00b7"))).Justification(ETextJustify::Center)
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f)[ MakeNudgeBtn(FText::FromString(TEXT("\u2192")), 1.f, 0.f) ]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f)[ MakeNudgeBtn(FText::FromString(TEXT("\u2199")), -1.f, -1.f) ]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f)[ MakeNudgeBtn(FText::FromString(TEXT("\u2193")), 0.f, -1.f) ]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f)[ MakeNudgeBtn(FText::FromString(TEXT("\u2198")), 1.f, -1.f) ]
		];

	return MakePanelCard(FText::FromString(TEXT("\u65b9\u5411\u63a7\u5236")), Pad);
}

TSharedRef<SWidget> SPOICameraPreviewPanel::BuildPresetBlock()
{
	TSharedRef<SWidget> Row =
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SAssignNew(PresetCombo, SComboBox<TSharedPtr<FString>>)
				.OptionsSource(&PresetOptions)
				.InitiallySelectedItem(SelectedPresetOption)
				.OnGenerateWidget_Lambda([](TSharedPtr<FString> Item)
				{
					return SNew(STextBlock).Text(FText::FromString(Item.IsValid() ? *Item : FString()));
				})
				.OnSelectionChanged_Lambda([this](TSharedPtr<FString> Item, ESelectInfo::Type)
				{
					SelectedPresetOption = Item;
					if (Item.IsValid())
					{
						if (UPOIBoundCameraComponent* Cam = BoundCamera.Get())
						{
							Cam->ActivePresetIndex = ParsePresetIndexFromLabel(*Item);
						}
					}
					RefreshPresetMarkers();
				})
				[
					SNew(STextBlock)
					.Text_Lambda([this]()
					{
						return FText::FromString(SelectedPresetOption.IsValid() ? *SelectedPresetOption : FString());
					})
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
			[
				MakeDarkButton(FText::FromString(TEXT("\u65b0\u589e")), [this]()
				{
					if (UPOIBoundCameraComponent* Cam = BoundCamera.Get())
					{
						Cam->AddPresetIndex();
						RefreshPresetOptions();
						RefreshPresetMarkers();
					}
					return FReply::Handled();
				})
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
			[
				MakeDarkButton(FText::FromString(TEXT("\u5220\u9664")), [this]()
				{
					if (UPOIBoundCameraComponent* Cam = BoundCamera.Get())
					{
						if (SelectedPresetOption.IsValid())
						{
							Cam->ActivePresetIndex = ParsePresetIndexFromLabel(*SelectedPresetOption);
						}
						Cam->DeleteActivePreset();
						RefreshPresetOptions();
						RefreshPresetMarkers();
					}
					return FReply::Handled();
				})
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
			[
				MakeDarkButton(FText::FromString(TEXT("\u4fdd\u5b58")), [this]()
				{
					if (UPOIBoundCameraComponent* Cam = BoundCamera.Get())
					{
						if (!Cam->HasPendingPreviewClick() && SelectedPresetOption.IsValid())
						{
							Cam->ActivePresetIndex = ParsePresetIndexFromLabel(*SelectedPresetOption);
						}
						Cam->SavePresetFromUI(FString());
						RefreshPresetOptions();
						RefreshPresetMarkers();
						RefreshHeaderAndStatus();
					}
					return FReply::Handled();
				})
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				MakeDarkButton(FText::FromString(TEXT("\u8c03\u7528")), [this]()
				{
					if (UPOIBoundCameraComponent* Cam = BoundCamera.Get())
					{
						if (SelectedPresetOption.IsValid())
						{
							Cam->ActivePresetIndex = ParsePresetIndexFromLabel(*SelectedPresetOption);
						}
						Cam->GotoActivePreset(true);
						RefreshHeaderAndStatus();
						RefreshPresetMarkers();
					}
					return FReply::Handled();
				})
			]
		];

	return MakePanelCard(
		FText::FromString(TEXT("\u9884\u7f6e\u4f4d")),
		Row,
		FText::FromString(TEXT("\u70b9\u51fb\u53f3\u4fa7\u9884\u89c8\u753b\u9762\u6253\u70b9\u65b0\u589e\uff1b\u5217\u8868\u53ef\u65b0\u589e/\u5220\u9664\u7d22\u5f15\uff1b\u4fdd\u5b58\u540e\u53ef\u9009\u62e9\u8c03\u7528\u5b9a\u4f4d\u4e91\u53f0\u3002")));
}

TSharedRef<SWidget> SPOICameraPreviewPanel::BuildCruiseBlock()
{
	TSharedRef<SWidget> Inner =
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("\u505c\u7559(s)")))
				.ColorAndOpacity(FSlateColor(GMuted))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SSlider)
				.MinValue(0.5f)
				.MaxValue(30.f)
				.Value_Lambda([this]()
				{
					if (const UPOIBoundCameraComponent* Cam = BoundCamera.Get())
					{
						return Cam->CruiseDwellSeconds;
					}
					return 3.f;
				})
				.OnValueChanged_Lambda([this](float V)
				{
					if (UPOIBoundCameraComponent* Cam = BoundCamera.Get())
					{
						Cam->SetCruiseDwellSeconds(V);
					}
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.MinDesiredWidth(36.f)
				.Text_Lambda([this]()
				{
					if (const UPOIBoundCameraComponent* Cam = BoundCamera.Get())
					{
						return FText::FromString(FString::Printf(TEXT("%.1f"), Cam->CruiseDwellSeconds));
					}
					return FText::FromString(TEXT("3.0"));
				})
				.ColorAndOpacity(FSlateColor(GCyan))
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
			[
				MakeDarkButton(FText::FromString(TEXT("\u542f\u52a8\u5de1\u822a")), [this]()
				{
					if (UPOIBoundCameraComponent* Cam = BoundCamera.Get())
					{
						Cam->StartCruise();
						RefreshHeaderAndStatus();
					}
					return FReply::Handled();
				})
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				MakeDarkButton(FText::FromString(TEXT("\u505c\u6b62\u5de1\u822a")), [this]()
				{
					if (UPOIBoundCameraComponent* Cam = BoundCamera.Get())
					{
						Cam->StopCruise();
						RefreshHeaderAndStatus();
					}
					return FReply::Handled();
				})
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SAssignNew(CruiseStatusText, STextBlock)
			.AutoWrapText(true)
			.ColorAndOpacity(FSlateColor(GCyan))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
			.Text(FText::FromString(TEXT("\u5de1\u822a\u505c\u6b62")))
		];

	return MakePanelCard(
		FText::FromString(TEXT("\u9884\u7f6e\u4f4d\u5de1\u822a")),
		Inner,
		FText::FromString(TEXT("\u6309\u9884\u7f6e\u4f4d\u7f16\u53f7\u987a\u5e8f\u8f6e\u6d41\uff1a\u8f6c\u5230\u2192\u505c\u7559\u2192\u4e0b\u4e00\u4e2a\uff1b\u8d70\u5b8c\u5faa\u73af\u3002\u624b\u52a8\u4e91\u53f0/\u53d8\u7126\u4f1a\u4e2d\u65ad\u5de1\u822a\u3002")));
}

TSharedRef<SWidget> SPOICameraPreviewPanel::BuildShortcutBar(bool bGunMode)
{
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.11f, 0.11f, 0.12f, 1.f))
		.Padding(10.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("\u5feb\u6377:")))
					.ColorAndOpacity(FSlateColor(GCyan))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
				[
					MakeDarkButton(FText::FromString(TEXT("\u6293\u62cd")), []() { return FReply::Handled(); })
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
				[
					MakeDarkButton(FText::FromString(TEXT("\u5f55\u50cf")), [this]()
					{
						bRecording = !bRecording;
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
				[
					MakeDarkButton(
						FText::FromString(bGunMode ? TEXT("\u590d\u4f4d (\u7981\u7528)") : TEXT("\u590d\u4f4d")),
						[this, bGunMode]()
						{
							if (!bGunMode)
							{
								if (UPOIBoundCameraComponent* Cam = BoundCamera.Get())
								{
									Cam->ResetToFactoryHome();
								}
							}
							return FReply::Handled();
						},
						!bGunMode)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakeDarkButton(
						FText::FromString(bGunMode ? TEXT("3D\u5b9a\u4f4d (\u7981\u7528)") : TEXT("3D\u5b9a\u4f4d")),
						[]() { return FReply::Handled(); },
						!bGunMode)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.ColorAndOpacity(FSlateColor(GMuted))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
				.Text(FText::FromString(bGunMode
					? TEXT("\u6ce8\uff1a\u65b9\u5411\u63a7\u5236 / \u9884\u7f6e\u4f4d / \u5de1\u822a / 3D\u5b9a\u4f4d / \u590d\u4f4d\u5bf9\u67aa\u673a\u5168\u90e8\u9690\u85cf\u6216\u7f6e\u7070\uff0c\u56e0\u4e3a\u67aa\u673a\u56fa\u5b9a\u673a\u4f4d\u3001\u65e0\u4e91\u53f0\u3002")
					: TEXT("\u6ce8\uff1a\u7403\u673a\u652f\u6301\u4e91\u53f0\u65b9\u5411\u3001\u9884\u7f6e\u4f4d\u4e0e\u590d\u4f4d\uff1b3D\u5b9a\u4f4d\u4e3a\u7f16\u8f91\u5668\u9884\u7559\u5165\u53e3\u3002")))
			]
		];
}

TSharedRef<SWidget> SPOICameraPreviewPanel::BuildGunBody()
{
	TSharedRef<SVerticalBox> Root = SNew(SVerticalBox);

	Root->AddSlot()
		.AutoHeight()
		.Padding(0.f, 0.f, 0.f, 10.f)
		[
			SNew(SBox)
			.Visibility_Lambda([this]()
			{
				return SupportsMotorZoom() ? EVisibility::Visible : EVisibility::Collapsed;
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
				[
					BuildGunZoomPanel()
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					BuildImageQualityPanel()
				]
			]
		];

	Root->AddSlot()
		.AutoHeight()
		.Padding(0.f, 0.f, 0.f, 10.f)
		[
			SNew(SBox)
			.Visibility_Lambda([this]()
			{
				return SupportsMotorZoom() ? EVisibility::Collapsed : EVisibility::Visible;
			})
			[
				BuildImageQualityPanel()
			]
		];

	Root->AddSlot()
		.AutoHeight()
		[
			BuildShortcutBar(true)
		];

	return Root;
}

TSharedRef<SWidget> SPOICameraPreviewPanel::BuildDomeBody()
{
	// \u622a\u56fe1\u98ce\u683c\uff1a\u9884\u89c8\u4e0b\u4e24\u680f\uff08\u65b9\u5411 + \u53d8\u7126\uff09\uff0c\u518d\u9884\u7f6e\u4f4d\u4e0e\u5feb\u6377
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
			[
				BuildPtzPad()
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				BuildDomeZoomPanel()
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
		[
			BuildPresetBlock()
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
		[
			BuildCruiseBlock()
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			BuildShortcutBar(false)
		];
}

void SPOICameraPreviewPanel::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

	UpdatePreviewFrameSize(AllottedGeometry.GetLocalSize().X - 20.f);
	TickHeldZoom(InDeltaTime);

	UPOIBoundCameraComponent* Cam = BoundCamera.Get();
	if (Cam)
	{
		if (Cam->IsCruiseActive() && !Cam->IsSelfCheckActive())
		{
			Cam->TickCruise(InDeltaTime);
		}
		if (CruiseStatusText.IsValid())
		{
			CruiseStatusText->SetText(FText::FromString(Cam->GetCruiseStatusText()));
		}
		if (!BuiltForKind.IsSet() || BuiltForKind.GetValue() != Cam->DeviceKind)
		{
			RebuildLayout();
			RefreshPresetOptions();
		}
	}

	if (!Cam)
	{
		if (PreviewBrush.GetResourceObject() != nullptr)
		{
			PreviewBrush.SetResourceObject(nullptr);
			if (PreviewImage.IsValid())
			{
				PreviewImage->SetImage(&PreviewBrush);
			}
		}
		RefreshHeaderAndStatus();
		return;
	}

#if WITH_EDITOR
	Cam->UpdateEditorPreviewCapture();
	UTextureRenderTarget2D* RT = Cam->GetEditorPreviewRT();
	if (PreviewBrush.GetResourceObject() != RT)
	{
		PreviewBrush.SetResourceObject(RT);
		if (RT)
		{
			PreviewBrush.ImageSize = FVector2D(RT->SizeX, RT->SizeY);
		}
		if (PreviewImage.IsValid())
		{
			PreviewImage->SetImage(&PreviewBrush);
		}
	}
#endif

	RefreshHeaderAndStatus();
	RefreshPresetMarkers();
}

FReply SPOICameraPreviewPanel::OnNudgePressed(float YawDir, float PitchDir)
{
	if (UPOIBoundCameraComponent* Cam = BoundCamera.Get())
	{
		Cam->SetPanTiltNudge(YawDir, PitchDir);
	}
	return FReply::Handled();
}

FReply SPOICameraPreviewPanel::OnNudgeReleased()
{
	if (UPOIBoundCameraComponent* Cam = BoundCamera.Get())
	{
		Cam->SetPanTiltNudge(0.f, 0.f);
	}
	return FReply::Handled();
}

FReply SPOICameraPreviewPanel::OnZoomPressed(float ZoomDir)
{
	HeldZoomDir = FMath::Clamp(ZoomDir, -1.f, 1.f);
	return FReply::Handled();
}

FReply SPOICameraPreviewPanel::OnZoomReleased()
{
	HeldZoomDir = 0.f;
	return FReply::Handled();
}

void SPOICameraPreviewPanel::TickHeldZoom(float DeltaTime)
{
	if (FMath::IsNearlyZero(HeldZoomDir) || DeltaTime <= 0.f)
	{
		return;
	}

	// 鼠标已松开但未收到 OnReleased 时，停止持续变焦
	if (FSlateApplication::IsInitialized())
	{
		const TSet<FKey>& Pressed = FSlateApplication::Get().GetPressedMouseButtons();
		if (!Pressed.Contains(EKeys::LeftMouseButton))
		{
			HeldZoomDir = 0.f;
			return;
		}
	}

	if (UPOIBoundCameraComponent* Cam = BoundCamera.Get())
	{
		Cam->ApplyZoomNudgeDelta(HeldZoomDir, DeltaTime);
	}
}

FReply SPOICameraPreviewPanel::OnPreviewClicked(const FGeometry& Geo, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}

	UPOIBoundCameraComponent* Cam = BoundCamera.Get();
	if (!Cam || !Cam->SupportsPtzPad())
	{
		return FReply::Unhandled();
	}

	const FVector2D Local = Geo.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	const FVector2D Size = Geo.GetLocalSize();
	if (Size.X < 1.f || Size.Y < 1.f)
	{
		return FReply::Handled();
	}

	const float U01 = FMath::Clamp(Local.X / Size.X, 0.f, 1.f);
	const float V01 = FMath::Clamp(Local.Y / Size.Y, 0.f, 1.f);
	// Click only sets a pending marker; Save commits it as a preset.
	if (Cam->SetPendingPreviewClick(U01, V01))
	{
		RefreshPresetMarkers();
		RefreshHeaderAndStatus();
	}
	return FReply::Handled();
}

void SPOICameraPreviewPanel::RefreshPresetMarkers()
{
	if (!MarkerCanvas.IsValid())
	{
		return;
	}

	MarkerCanvas->ClearChildren();
	UPOIBoundCameraComponent* Cam = BoundCamera.Get();
	if (!Cam || !Cam->SupportsPtzPad())
	{
		return;
	}

	auto AddPin = [this](float NdcX, float NdcY, const FString& PinText, const FLinearColor& PinColor, bool bInView)
	{
		const float U = FMath::Clamp(0.5f * (NdcX + 1.f), 0.04f, 0.96f);
		const float V = FMath::Clamp(0.5f * (1.f - NdcY), 0.04f, 0.96f);
		FLinearColor Color = PinColor;
		if (!bInView)
		{
			Color = Color * 0.7f;
			Color.A = 0.85f;
		}

		MarkerCanvas->AddSlot()
			.Anchors(FAnchors(U, V))
			.Alignment(FVector2D(0.5f, 0.5f))
			.AutoSize(true)
			.Offset(FMargin(0.f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
				.BorderBackgroundColor(Color)
				.Padding(FMargin(7.f, 3.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(PinText))
					.ColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.08f, 1.f)))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
				]
			];
	};

	const float MaxZ = FMath::Max(Cam->ZoomMaxFactor, 1.f);
	for (const FPOICameraPreset& P : Cam->Presets)
	{
		if (!P.bValid)
		{
			continue;
		}

		float NdcX = 0.f;
		float NdcY = 0.f;
		if (!Cam->ProjectPresetToPreviewNdc(P.Index, NdcX, NdcY))
		{
			continue;
		}

		const bool bInView = FMath::Abs(NdcX) <= 1.f && FMath::Abs(NdcY) <= 1.f;
		const bool bActive = (P.Index == Cam->ActivePresetIndex);
		const FLinearColor PinColor = bActive ? FLinearColor(1.f, 0.35f, 0.2f, 1.f) : GCyan;
		const float Zf = FMath::Lerp(1.f, MaxZ, FMath::Clamp(P.ZoomAlpha, 0.f, 1.f));
		const FString BaseName = P.DisplayName.IsEmpty()
			? FString::Printf(TEXT("POI-%d"), P.Index)
			: P.DisplayName;
		AddPin(NdcX, NdcY, FString::Printf(TEXT("%s x%.1f"), *BaseName, Zf), PinColor, bInView);
	}

	float PendingU = 0.f;
	float PendingV = 0.f;
	FVector PendingWorld = FVector::ZeroVector;
	if (Cam->GetPendingPreviewClick(PendingU, PendingV, PendingWorld))
	{
		float NdcX = 0.f;
		float NdcY = 0.f;
		if (Cam->ProjectWorldToPreviewNdc(PendingWorld, NdcX, NdcY))
		{
			const bool bInView = FMath::Abs(NdcX) <= 1.f && FMath::Abs(NdcY) <= 1.f;
			AddPin(NdcX, NdcY, TEXT("\u5f85\u4fdd\u5b58"), FLinearColor(1.f, 0.82f, 0.2f, 1.f), bInView);
		}
		else
		{
			const float NdcXFromUv = PendingU * 2.f - 1.f;
			const float NdcYFromUv = 1.f - PendingV * 2.f;
			AddPin(NdcXFromUv, NdcYFromUv, TEXT("\u5f85\u4fdd\u5b58"), FLinearColor(1.f, 0.82f, 0.2f, 1.f), true);
		}
	}
}

bool SPOICameraPreviewPanel::SupportsMotorZoom() const
{
	const UPOIBoundCameraComponent* Cam = BoundCamera.Get();
	return Cam && Cam->DeviceKind == EPOIBoundCameraDeviceKind::Gun && IsZoomPayload(Cam->CameraPayload);
}

bool SPOICameraPreviewPanel::SupportsFillLight() const
{
	const UPOIBoundCameraComponent* Cam = BoundCamera.Get();
	return Cam && (Cam->CameraPayload == EPOIBoundCameraPayload::Hikvision_RGB_Zoom
		|| Cam->CameraPayload == EPOIBoundCameraPayload::Custom);
}

bool SPOICameraPreviewPanel::SupportsAudio() const
{
	const UPOIBoundCameraComponent* Cam = BoundCamera.Get();
	return Cam != nullptr;
}

float SPOICameraPreviewPanel::GetZoomAlpha() const
{
	if (const UPOIBoundCameraComponent* Cam = BoundCamera.Get())
	{
		return Cam->CameraZoomAlpha;
	}
	return 0.f;
}

void SPOICameraPreviewPanel::SetZoomAlpha(float Alpha)
{
	if (UPOIBoundCameraComponent* Cam = BoundCamera.Get())
	{
		Cam->CameraZoomAlpha = FMath::Clamp(Alpha, 0.f, 1.f);
		Cam->ApplyFovToOwnerCamera();
	}
}

void SPOICameraPreviewPanel::RefreshPresetOptions()
{
	PresetOptions.Reset();
	SelectedPresetOption.Reset();

	UPOIBoundCameraComponent* Cam = BoundCamera.Get();
	if (!Cam)
	{
		if (PresetCombo.IsValid())
		{
			PresetCombo->RefreshOptions();
			PresetCombo->ClearSelection();
		}
		return;
	}

	const TArray<FString> Labels = Cam->GetPresetOptionLabels();
	for (const FString& Label : Labels)
	{
		PresetOptions.Add(MakeShared<FString>(Label));
	}

	TSharedPtr<FString> Match;
	for (const TSharedPtr<FString>& Opt : PresetOptions)
	{
		if (Opt.IsValid() && ParsePresetIndexFromLabel(*Opt) == Cam->ActivePresetIndex)
		{
			Match = Opt;
			break;
		}
	}
	if (!Match.IsValid() && PresetOptions.Num() > 0)
	{
		Match = PresetOptions[0];
	}
	SelectedPresetOption = Match;

	if (PresetCombo.IsValid())
	{
		PresetCombo->RefreshOptions();
		PresetCombo->SetSelectedItem(SelectedPresetOption);
	}
	RefreshPresetMarkers();
}

void SPOICameraPreviewPanel::UpdatePreviewFrameSize(float AvailableWidth)
{
	if (!PreviewFrameBox.IsValid())
	{
		return;
	}
	const float W = FMath::Clamp(AvailableWidth, 280.f, 960.f);
	const float H = W * 9.f / 16.f;
	PreviewFrameBox->SetWidthOverride(W);
	PreviewFrameBox->SetHeightOverride(H);
	PreviewBrush.ImageSize = FVector2D(W, H);
}

void SPOICameraPreviewPanel::RefreshHeaderAndStatus()
{
	const UPOIBoundCameraComponent* Cam = BoundCamera.Get();
	if (!HeaderStatusText.IsValid() || !FooterStatusText.IsValid())
	{
		return;
	}
	if (!Cam)
	{
		HeaderStatusText->SetText(FText::FromString(TEXT("\u672a\u7ed1\u5b9a\u8bbe\u5907")));
		FooterStatusText->SetText(FText::GetEmpty());
		if (PreviewHintText.IsValid())
		{
			PreviewHintText->SetText(FText::GetEmpty());
		}
		return;
	}

	const TCHAR* KindName = TEXT("\u8bbe\u5907");
	switch (Cam->DeviceKind)
	{
	case EPOIBoundCameraDeviceKind::Gun: KindName = TEXT("\u67aa\u673a"); break;
	case EPOIBoundCameraDeviceKind::Dome: KindName = TEXT("\u7403\u673a"); break;
	case EPOIBoundCameraDeviceKind::Panorama: KindName = TEXT("\u5168\u666f"); break;
	case EPOIBoundCameraDeviceKind::Drone: KindName = TEXT("\u65e0\u4eba\u673a"); break;
	default: break;
	}

	const FString Name = Cam->DeviceDisplayName.IsEmpty() ? FString(KindName) : Cam->DeviceDisplayName;
	const FString Stream = bMainStream ? TEXT("\u4e3b\u7801\u6d41") : TEXT("\u5b50\u7801\u6d41");
	HeaderStatusText->SetText(FText::FromString(FString::Printf(
		TEXT("%s \u00b7 %s \u00b7 1080P \u00b7 %s"),
		*Name,
		Cam->bDeviceOnline ? TEXT("\u5728\u7ebf") : TEXT("\u79bb\u7ebf"),
		*Stream)));

	if (Cam->DeviceKind == EPOIBoundCameraDeviceKind::Gun)
	{
		FooterStatusText->SetText(FText::FromString(TEXT("\u56fa\u5b9a\u673a\u4f4d \u00b7 \u65e0\u4e91\u53f0")));
		if (PreviewHintText.IsValid())
		{
			PreviewHintText->SetText(FText::GetEmpty());
		}
	}
	else if (Cam->DeviceKind == EPOIBoundCameraDeviceKind::Dome)
	{
		FooterStatusText->SetText(FText::FromString(FString::Printf(
			TEXT("\u4e91\u53f0\u53ef\u63a7 \u00b7 Yaw %.1f  Pitch %.1f  Zoom x%.2f%s"),
			Cam->GimbalYaw,
			Cam->GimbalPitch,
			Cam->GetZoomFactor(),
			Cam->IsCruiseActive() ? TEXT("  \u00b7 \u5de1\u822a\u4e2d") : TEXT(""))));
		if (PreviewHintText.IsValid())
		{
			PreviewHintText->SetText(FText::FromString(
				TEXT("\u70b9\u51fb\u9884\u89c8\uff1a\u89c6\u9525\u8f6c\u5411\u70b9\u51fb\u4f4d\u7f6e\u5e76\u6253\u300c\u5f85\u4fdd\u5b58\u300d\u70b9\uff1b\u518d\u70b9\u300c\u4fdd\u5b58\u300d\u5199\u5165\u9884\u7f6e\u4f4d\uff08\u6d4b\u8ddd\u540c\u6b3e TextRender \u6807\u7b7e\uff09")));
		}
	}
	else
	{
		FooterStatusText->SetText(FText::FromString(KindName));
		if (PreviewHintText.IsValid())
		{
			PreviewHintText->SetText(FText::GetEmpty());
		}
	}
}
