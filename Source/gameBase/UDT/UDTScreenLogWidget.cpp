#include "UDTScreenLogWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Styling/CoreStyle.h"

bool UUDTScreenLogWidget::Initialize()
{
	const bool bOk = Super::Initialize();
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildUI();
	}
	return bOk;
}

void UUDTScreenLogWidget::BuildUI()
{
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("UDTLogRoot"));
	WidgetTree->RootWidget = Root;

	UBorder* Border = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("UDTLogBorder"));
	Border->SetPadding(FMargin(12.f));
	Border->SetBrushColor(FLinearColor(0.02f, 0.05f, 0.09f, 0.78f));

	LogText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("UDTLogText"));
	LogText->SetAutoWrapText(true);
	LogText->SetColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.92f, 1.f, 1.f)));
	FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 13);
	LogText->SetFont(Font);
	LogText->SetText(FText::FromString(TEXT("UDT 场景通信日志\n等待 Web 指令…")));

	Border->SetContent(LogText);

	UCanvasPanelSlot* CanvasSlot = Root->AddChildToCanvas(Border);
	CanvasSlot->SetAnchors(FAnchors(0.f, 0.f, 0.f, 0.f));
	CanvasSlot->SetAlignment(FVector2D(0.f, 0.f));
	CanvasSlot->SetPosition(FVector2D(16.f, 16.f));
	CanvasSlot->SetAutoSize(true);
	CanvasSlot->SetZOrder(100);
}

void UUDTScreenLogWidget::PushLine(const FString& Prefix, const FString& Body, FLinearColor Color)
{
	const FString Time = FDateTime::Now().ToString(TEXT("HH:mm:ss"));
	FString Compact = Body;
	Compact.ReplaceInline(TEXT("\r"), TEXT(""));
	Compact.ReplaceInline(TEXT("\n"), TEXT(" "));
	if (Compact.Len() > 420)
	{
		Compact = Compact.Left(420) + TEXT("…");
	}

	const FString Line = FString::Printf(TEXT("[%s] %s %s"), *Time, *Prefix, *Compact);
	Lines.Insert(Line, 0);
	while (Lines.Num() > MaxLines)
	{
		Lines.RemoveAt(Lines.Num() - 1);
	}

	if (LogText)
	{
		LogText->SetColorAndOpacity(FSlateColor(Color));
	}
	RefreshText();
}

void UUDTScreenLogWidget::RefreshText()
{
	if (!LogText)
	{
		return;
	}

	FString Combined = TEXT("UDT 场景通信日志\n");
	for (const FString& Line : Lines)
	{
		Combined += Line;
		Combined += TEXT("\n");
	}
	LogText->SetText(FText::FromString(Combined));
}
