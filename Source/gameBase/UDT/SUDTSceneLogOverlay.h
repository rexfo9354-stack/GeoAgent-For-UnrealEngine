#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBorder.h"
#include "Styling/CoreStyle.h"

/** 挂在 GameViewport 左上角的通信日志（Pixel Streaming 会捕获） */
class SUDTSceneLogOverlay : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SUDTSceneLogOverlay) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		ChildSlot
		[
			SNew(SBorder)
			.Visibility(EVisibility::HitTestInvisible)
			.Padding(FMargin(12.f))
			.BorderImage(FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox")))
			.BorderBackgroundColor(FLinearColor(0.02f, 0.05f, 0.09f, 0.82f))
			.HAlign(HAlign_Left)
			.VAlign(VAlign_Top)
			[
				SAssignNew(TextBlock, STextBlock)
				.Visibility(EVisibility::HitTestInvisible)
				.AutoWrapText(true)
				.ColorAndOpacity(FLinearColor(0.9f, 0.95f, 1.f, 1.f))
				.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 14))
				.Text(FText::FromString(TEXT("UDT 场景通信日志\n等待 Web 指令…")))
			]
		];
		SetVisibility(EVisibility::HitTestInvisible);
	}

	void SetLogText(const FString& InText)
	{
		if (TextBlock.IsValid())
		{
			TextBlock->SetText(FText::FromString(InText));
		}
	}

private:
	TSharedPtr<STextBlock> TextBlock;
};
