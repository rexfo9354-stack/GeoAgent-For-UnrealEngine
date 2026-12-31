#include "POISearchWidget.h"

#include "BPC_Pawn.h"
#include "EngineUtils.h"
#include "POIActor.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

void UPOISearchWidget::NativeConstruct()
{
	Super::NativeConstruct();
	RefreshPOIList();
}

void UPOISearchWidget::NativeDestruct()
{
	SearchBox.Reset();
	ListBox.Reset();
	StatusText.Reset();
	Super::NativeDestruct();
}

void UPOISearchWidget::SetFilterText(const FString& InFilter)
{
	FilterText = InFilter;
	if (SearchBox.IsValid())
	{
		SearchBox->SetText(FText::FromString(FilterText));
	}
	RebuildListSlate();
}

void UPOISearchWidget::RefreshPOIList()
{
	RebuildListSlate();
}

void UPOISearchWidget::OnFilterTextChanged(const FText& NewText)
{
	FilterText = NewText.ToString();
	RebuildListSlate();
}

ABPC_Pawn* UPOISearchWidget::FindOrbitPawn() const
{
	if (APlayerController* PC = GetOwningPlayer())
	{
		return Cast<ABPC_Pawn>(PC->GetPawn());
	}
	return nullptr;
}

bool UPOISearchWidget::PassesFilter(const APOIActor* POI) const
{
	if (!POI)
	{
		return false;
	}

	const FString Needle = FilterText.TrimStartAndEnd();
	if (Needle.IsEmpty())
	{
		return true;
	}

	return POI->BuildSearchBlob().Contains(Needle, ESearchCase::IgnoreCase);
}

FReply UPOISearchWidget::OnPOIButtonClicked(TWeakObjectPtr<APOIActor> POI)
{
	if (APOIActor* Target = POI.Get())
	{
		if (ABPC_Pawn* OrbitPawn = FindOrbitPawn())
		{
			OrbitPawn->FlyToActor(Target);
		}
	}
	return FReply::Handled();
}

void UPOISearchWidget::RebuildListSlate()
{
	if (!ListBox.IsValid())
	{
		return;
	}

	ListBox->ClearChildren();

	UWorld* World = GetWorld();
	if (!World)
	{
		if (StatusText.IsValid())
		{
			StatusText->SetText(FText::FromString(TEXT("无世界")));
		}
		return;
	}

	TArray<APOIActor*> Matched;
	for (TActorIterator<APOIActor> It(World); It; ++It)
	{
		APOIActor* POI = *It;
		if (IsValid(POI) && PassesFilter(POI))
		{
			Matched.Add(POI);
		}
	}

	Matched.Sort([](const APOIActor& A, const APOIActor& B)
	{
		return A.Display.DisplayName.ToString() < B.Display.DisplayName.ToString();
	});

	if (StatusText.IsValid())
	{
		StatusText->SetText(FText::FromString(
			FString::Printf(TEXT("共 %d 个 POI"), Matched.Num())));
	}

	for (APOIActor* POI : Matched)
	{
		const FString Title = POI->Display.DisplayName.ToString();
		const FString Sub = POI->BuildSubtitleLine();

		TWeakObjectPtr<APOIActor> WeakPOI(POI);

		ListBox->AddSlot()
			.AutoHeight()
			.Padding(0.f, 0.f, 0.f, 6.f)
			[
				SNew(SButton)
				.ButtonColorAndOpacity(FLinearColor(0.12f, 0.14f, 0.18f, 0.95f))
				.OnClicked_UObject(this, &UPOISearchWidget::OnPOIButtonClicked, WeakPOI)
				.ContentPadding(FMargin(10.f, 8.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(Title))
						.ColorAndOpacity(FSlateColor(FLinearColor::White))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.f, 2.f, 0.f, 0.f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(Sub))
						.ColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.75f, 0.8f)))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
					]
				]
			];
	}

	if (Matched.Num() == 0)
	{
		ListBox->AddSlot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Text(FText::FromString(
					FilterText.IsEmpty()
						? TEXT("场景中还没有 POIActor，请先放置几个。")
						: TEXT("没有匹配的 POI")))
				.ColorAndOpacity(FSlateColor(FLinearColor(0.8f, 0.8f, 0.8f)))
				.AutoWrapText(true)
			];
	}
}

TSharedRef<SWidget> UPOISearchWidget::RebuildWidget()
{
	SearchBox = SNew(SEditableTextBox)
		.HintText(FText::FromString(TEXT("搜索 POI 名称 / 关键字…")))
		.OnTextChanged_UObject(this, &UPOISearchWidget::OnFilterTextChanged);

	StatusText = SNew(STextBlock)
		.Text(FText::FromString(TEXT("共 0 个 POI")))
		.ColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.8f, 0.85f)))
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9));

	ListBox = SNew(SVerticalBox);

	return SNew(SBox)
		.WidthOverride(320.f)
		.HeightOverride(420.f)
		.Padding(FMargin(16.f))
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.06f, 0.07f, 0.09f, 0.92f))
			.Padding(FMargin(14.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("POI 场景搜索")))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
					.ColorAndOpacity(FSlateColor(FLinearColor::White))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 10.f, 0.f, 0.f)
				[
					SearchBox.ToSharedRef()
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 8.f, 0.f, 8.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.VAlign(VAlign_Center)
					[
						StatusText.ToSharedRef()
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SButton)
						.Text(FText::FromString(TEXT("刷新")))
						.OnClicked_Lambda([this]()
						{
							RefreshPOIList();
							return FReply::Handled();
						})
					]
				]
				+ SVerticalBox::Slot()
				.FillHeight(1.f)
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						ListBox.ToSharedRef()
					]
				]
			]
		];
}
