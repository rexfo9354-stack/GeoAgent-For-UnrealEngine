#include "POIMarkerWidget.h"

#include "Engine/Texture2D.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

void UPOIMarkerWidget::RebuildBrushFromIcon()
{
	if (!Icon)
	{
		IconBrush.Reset();
		if (IconImage.IsValid())
		{
			IconImage->SetImage(FCoreStyle::Get().GetDefaultBrush());
			IconImage->SetVisibility(EVisibility::Collapsed);
		}
		return;
	}

	if (!IconBrush.IsValid())
	{
		IconBrush = MakeShared<FSlateBrush>();
	}
	IconBrush->SetResourceObject(Icon);
	IconBrush->ImageSize = IconDrawSize;
	IconBrush->DrawAs = ESlateBrushDrawType::Image;
}

FLinearColor UPOIMarkerWidget::ResolveStatusTint() const
{
	switch (Status)
	{
	case EPowerPOIStatus::Alarm:
		return FLinearColor(1.f, 0.72f, 0.15f, 0.95f);
	case EPowerPOIStatus::Fault:
		return FLinearColor(0.95f, 0.25f, 0.2f, 0.95f);
	case EPowerPOIStatus::Maintenance:
		return FLinearColor(0.45f, 0.7f, 1.f, 0.95f);
	case EPowerPOIStatus::Offline:
		return FLinearColor(0.45f, 0.45f, 0.5f, 0.9f);
	case EPowerPOIStatus::Normal:
		return BgColor;
	default:
		return BgColor;
	}
}

FText UPOIMarkerWidget::ArrangeText(const FText& InText, EPOITextDirection Direction)
{
	const FString Raw = InText.ToString();
	if (Raw.IsEmpty() || Direction == EPOITextDirection::Horizontal)
	{
		return InText;
	}

	FString Out;
	Out.Reserve(Raw.Len() * 2);
	for (int32 i = 0; i < Raw.Len(); ++i)
	{
		const TCHAR Ch = Raw[i];
		if (Ch == TEXT('\n') || Ch == TEXT('\r'))
		{
			continue;
		}
		if (Out.Len() > 0)
		{
			Out.AppendChar(TEXT('\n'));
		}
		Out.AppendChar(Ch);
	}
	return FText::FromString(Out);
}

ETextJustify::Type UPOIMarkerWidget::ToJustify(EPOIHorizontalAlign Align)
{
	switch (Align)
	{
	case EPOIHorizontalAlign::Left:
		return ETextJustify::Left;
	case EPOIHorizontalAlign::Right:
		return ETextJustify::Right;
	default:
		return ETextJustify::Center;
	}
}

EHorizontalAlignment UPOIMarkerWidget::ToHAlign(EPOIHorizontalAlign Align)
{
	switch (Align)
	{
	case EPOIHorizontalAlign::Left:
		return HAlign_Left;
	case EPOIHorizontalAlign::Right:
		return HAlign_Right;
	default:
		return HAlign_Center;
	}
}

EVerticalAlignment UPOIMarkerWidget::ToVAlign(EPOIVerticalAlign Align)
{
	switch (Align)
	{
	case EPOIVerticalAlign::Top:
		return VAlign_Top;
	case EPOIVerticalAlign::Bottom:
		return VAlign_Bottom;
	default:
		return VAlign_Center;
	}
}

bool UPOIMarkerWidget::IsSubtitleVisible() const
{
	return bShowLabel && TextStyle.bShowSubtitle && !TextStyle.Subtitle.IsEmpty();
}

void UPOIMarkerWidget::ApplyTextBlockStyles()
{
	const int32 TitleSize = FMath::Clamp(FMath::RoundToInt(TextStyle.TitleFontSize), 6, 72);
	const int32 SubSize = FMath::Clamp(FMath::RoundToInt(TextStyle.SubtitleFontSize), 6, 72);
	const FText ArrangedTitle = ArrangeText(Title, TextStyle.Direction);
	const FText ArrangedSubtitle = ArrangeText(TextStyle.Subtitle, TextStyle.Direction);
	const bool bSubVisible = IsSubtitleVisible();

	if (TitleBlock.IsValid())
	{
		TitleBlock->SetText(ArrangedTitle);
		TitleBlock->SetColorAndOpacity(FSlateColor(TextStyle.TitleColor));
		TitleBlock->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", TitleSize));
		TitleBlock->SetJustification(ToJustify(TextStyle.TitleHorizontalAlign));
		TitleBlock->SetLineHeightPercentage(FMath::Clamp(TextStyle.TitleLineHeight, 0.5f, 3.f));
		TitleBlock->SetVisibility(bShowLabel ? EVisibility::Visible : EVisibility::Collapsed);
	}
	if (SubtitleBlock.IsValid())
	{
		SubtitleBlock->SetText(ArrangedSubtitle);
		SubtitleBlock->SetColorAndOpacity(FSlateColor(TextStyle.SubtitleColor));
		SubtitleBlock->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", SubSize));
		SubtitleBlock->SetJustification(ToJustify(TextStyle.SubtitleHorizontalAlign));
		SubtitleBlock->SetLineHeightPercentage(FMath::Clamp(TextStyle.SubtitleLineHeight, 0.5f, 3.f));
		SubtitleBlock->SetVisibility(bSubVisible ? EVisibility::Visible : EVisibility::Collapsed);
	}
	if (IconImage.IsValid())
	{
		if (bShowIcon && IconBrush.IsValid())
		{
			IconImage->SetImage(IconBrush.Get());
			// 状态靠换图表达，图标保持原色，不乘状态色
			IconImage->SetColorAndOpacity(FLinearColor::White);
			IconImage->SetVisibility(EVisibility::Visible);
		}
		else
		{
			IconImage->SetVisibility(EVisibility::Collapsed);
		}
	}
}

void UPOIMarkerWidget::SetVisualScale(float InScale)
{
	VisualScale = FMath::Clamp(InScale, 0.01f, 3.f);
	SetRenderScale(FVector2D(VisualScale, VisualScale));
	SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
}

bool UPOIMarkerWidget::NeedsSlateRebuild(
	UTexture2D* InIcon,
	FVector2D InIconSize,
	bool bInShowLabel,
	bool bInShowIcon,
	const FPOIMarkerTextStyle& InTextStyle) const
{
	if (!RootHost.IsValid() || !GetCachedWidget().IsValid())
	{
		return true;
	}

	const bool bOldHasIcon = bShowIcon && Icon != nullptr;
	const bool bNewHasIcon = bInShowIcon && InIcon != nullptr;
	if (bShowLabel != bInShowLabel
		|| bShowIcon != bInShowIcon
		|| bOldHasIcon != bNewHasIcon
		|| !IconDrawSize.Equals(InIconSize)
		|| TextStyle.Direction != InTextStyle.Direction
		|| TextStyle.bShowSubtitle != InTextStyle.bShowSubtitle
		|| TextStyle.TitleHorizontalAlign != InTextStyle.TitleHorizontalAlign
		|| TextStyle.TitleVerticalAlign != InTextStyle.TitleVerticalAlign
		|| TextStyle.SubtitleHorizontalAlign != InTextStyle.SubtitleHorizontalAlign
		|| TextStyle.SubtitleVerticalAlign != InTextStyle.SubtitleVerticalAlign
		|| TextStyle.TitlePadding != InTextStyle.TitlePadding
		|| TextStyle.SubtitlePadding != InTextStyle.SubtitlePadding)
	{
		return true;
	}

	const bool bOldSub = bShowLabel && TextStyle.bShowSubtitle && !TextStyle.Subtitle.IsEmpty();
	const bool bNewSub = bInShowLabel && InTextStyle.bShowSubtitle && !InTextStyle.Subtitle.IsEmpty();
	return bOldSub != bNewSub;
}

void UPOIMarkerWidget::ApplyLiveVisuals()
{
	RebuildBrushFromIcon();

	const bool bHasIcon = bShowIcon && IconBrush.IsValid();
	if (RootBorder.IsValid())
	{
		// 有图标：底完全透明，去掉半透明白/色底；无图标才用纯色底
		RootBorder->SetBorderBackgroundColor(
			bHasIcon ? FLinearColor(0.f, 0.f, 0.f, 0.f) : ResolveStatusTint());
	}
	ApplyTextBlockStyles();
}

void UPOIMarkerWidget::ReplaceMarkerContent()
{
	if (!RootHost.IsValid())
	{
		return;
	}

	const bool bVerticalLayout = TextStyle.Direction == EPOITextDirection::Vertical;
	const float BoxW = FMath::Max(IconDrawSize.X, bVerticalLayout ? 48.f : 72.f);
	const float BoxH = FMath::Max(IconDrawSize.Y, bVerticalLayout ? 96.f : 72.f);
	RootHost->SetWidthOverride(BoxW);
	RootHost->SetHeightOverride(BoxH);
	RootHost->SetContent(BuildMarkerContent());
}

void UPOIMarkerWidget::InvalidateAppearanceSlate()
{
	// 仅在已从父级卸下后调用
	if (GetCachedWidget().IsValid())
	{
		ReleaseSlateResources(false);
	}
	RootHost.Reset();
	RootBorder.Reset();
	TitleBlock.Reset();
	SubtitleBlock.Reset();
	IconImage.Reset();
	IconBrush.Reset();
}

bool UPOIMarkerWidget::ApplyAppearance(
	const FText& InTitle,
	UTexture2D* InIcon,
	FLinearColor InBgColor,
	FVector2D InIconSize,
	bool bInShowLabel,
	bool bInShowIcon,
	EPowerPOIStatus InStatus,
	const FPOIMarkerTextStyle& InTextStyle,
	bool bForceRebuild)
{
	const bool bRebuild = bForceRebuild
		|| NeedsSlateRebuild(InIcon, InIconSize, bInShowLabel, bInShowIcon, InTextStyle);

	Title = InTitle;
	Icon = InIcon;
	BgColor = InBgColor;
	IconDrawSize = InIconSize;
	bShowLabel = bInShowLabel;
	bShowIcon = bInShowIcon;
	Status = InStatus;
	TextStyle = InTextStyle;

	if (!GetCachedWidget().IsValid())
	{
		TakeWidget();
		SetVisualScale(VisualScale);
		return true;
	}

	if (bRebuild)
	{
		// 禁止 ReleaseSlateResources：控件可能仍在预览面板 / WidgetComponent 树中
		if (!RootHost.IsValid())
		{
			TakeWidget();
		}
		else
		{
			ReplaceMarkerContent();
		}
	}
	else
	{
		ApplyLiveVisuals();
	}

	ApplyTextBlockStyles();
	SetVisualScale(VisualScale);
	return bRebuild;
}

TSharedRef<SWidget> UPOIMarkerWidget::RebuildWidget()
{
	const bool bVerticalLayout = TextStyle.Direction == EPOITextDirection::Vertical;
	const float BoxW = FMath::Max(IconDrawSize.X, bVerticalLayout ? 48.f : 72.f);
	const float BoxH = FMath::Max(IconDrawSize.Y, bVerticalLayout ? 96.f : 72.f);

	SAssignNew(RootHost, SBox)
		.WidthOverride(BoxW)
		.HeightOverride(BoxH)
		[
			BuildMarkerContent()
		];

	return RootHost.ToSharedRef();
}

TSharedRef<SWidget> UPOIMarkerWidget::BuildMarkerContent()
{
	RebuildBrushFromIcon();

	const FLinearColor Tint = ResolveStatusTint();
	const bool bHasIcon = bShowIcon && IconBrush.IsValid();
	const bool bVerticalLayout = TextStyle.Direction == EPOITextDirection::Vertical;
	const bool bSubVisible = IsSubtitleVisible();
	const FText ArrangedTitle = ArrangeText(Title, TextStyle.Direction);
	const FText ArrangedSubtitle = ArrangeText(TextStyle.Subtitle, TextStyle.Direction);
	const int32 TitleSize = FMath::Clamp(FMath::RoundToInt(TextStyle.TitleFontSize), 6, 72);
	const int32 SubSize = FMath::Clamp(FMath::RoundToInt(TextStyle.SubtitleFontSize), 6, 72);

	const EHorizontalAlignment TitleH = ToHAlign(TextStyle.TitleHorizontalAlign);
	const EHorizontalAlignment SubH = ToHAlign(TextStyle.SubtitleHorizontalAlign);
	const EVerticalAlignment TitleV = ToVAlign(TextStyle.TitleVerticalAlign);
	const EVerticalAlignment SubV = ToVAlign(TextStyle.SubtitleVerticalAlign);
	const FMargin TitlePad = TextStyle.TitlePadding;
	const FMargin SubPad = TextStyle.SubtitlePadding;

	TitleBlock = SNew(STextBlock)
		.Text(ArrangedTitle)
		.Justification(ToJustify(TextStyle.TitleHorizontalAlign))
		.ColorAndOpacity(FSlateColor(TextStyle.TitleColor))
		.ShadowOffset(FVector2D(1.f, 1.f))
		.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.75f))
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", TitleSize))
		.LineHeightPercentage(FMath::Clamp(TextStyle.TitleLineHeight, 0.5f, 3.f))
		.Visibility(bShowLabel ? EVisibility::Visible : EVisibility::Collapsed);

	SubtitleBlock = SNew(STextBlock)
		.Text(ArrangedSubtitle)
		.Justification(ToJustify(TextStyle.SubtitleHorizontalAlign))
		.ColorAndOpacity(FSlateColor(TextStyle.SubtitleColor))
		.ShadowOffset(FVector2D(1.f, 1.f))
		.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.7f))
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", SubSize))
		.LineHeightPercentage(FMath::Clamp(TextStyle.SubtitleLineHeight, 0.5f, 3.f))
		.Visibility(bSubVisible ? EVisibility::Visible : EVisibility::Collapsed);

	IconImage = SNew(SImage)
		.Image(bHasIcon ? IconBrush.Get() : FCoreStyle::Get().GetDefaultBrush())
		.ColorAndOpacity(FLinearColor::White)
		.Visibility(bHasIcon ? EVisibility::Visible : EVisibility::Collapsed);

	const TSharedRef<SWidget> TitleCell =
		SNew(SBox)
		.HAlign(TitleH)
		.VAlign(TitleV)
		.Padding(TitlePad)
		[
			TitleBlock.ToSharedRef()
		];

	const TSharedRef<SWidget> SubCell =
		SNew(SBox)
		.HAlign(SubH)
		.VAlign(SubV)
		.Padding(SubPad)
		[
			SubtitleBlock.ToSharedRef()
		];

	TSharedRef<SWidget> LabelPanel = SNew(SBox);

	if (bVerticalLayout)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		if (bSubVisible)
		{
			Row->AddSlot()
				.AutoWidth()
				.HAlign(SubH)
				.VAlign(SubV)
				[
					SubCell
				];
			Row->AddSlot()
				.FillWidth(1.f)
				.HAlign(TitleH)
				.VAlign(TitleV)
				[
					TitleCell
				];
		}
		else
		{
			Row->AddSlot()
				.FillWidth(1.f)
				.HAlign(TitleH)
				.VAlign(TitleV)
				[
					TitleCell
				];
		}
		LabelPanel = Row;
	}
	else
	{
		TSharedRef<SVerticalBox> Col = SNew(SVerticalBox);
		if (bSubVisible)
		{
			Col->AddSlot()
				.AutoHeight()
				.HAlign(TitleH)
				.VAlign(TitleV)
				[
					TitleCell
				];
			Col->AddSlot()
				.AutoHeight()
				.HAlign(SubH)
				.VAlign(SubV)
				[
					SubCell
				];
		}
		else
		{
			Col->AddSlot()
				.FillHeight(1.f)
				.HAlign(TitleH)
				.VAlign(TitleV)
				[
					TitleCell
				];
		}
		LabelPanel = Col;
	}

	const FLinearColor PanelTint = bHasIcon
		? FLinearColor(0.f, 0.f, 0.f, 0.f)
		: Tint;

	IconImage->SetColorAndOpacity(FLinearColor::White);

	return SNew(SOverlay)
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Fill)
		[
			SAssignNew(RootBorder, SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(PanelTint)
			.Padding(FMargin(4.f))
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				.HAlign(HAlign_Fill)
				.VAlign(VAlign_Fill)
				[
					IconImage.ToSharedRef()
				]
				+ SOverlay::Slot()
				.HAlign(HAlign_Fill)
				.VAlign(VAlign_Fill)
				[
					LabelPanel
				]
			]
		];
}
