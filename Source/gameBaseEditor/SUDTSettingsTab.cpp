#include "SUDTSettingsTab.h"

#include "UDTEntityComponent.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "Editor.h"
#include "IDetailCustomization.h"
#include "IDetailsView.h"
#include "LevelEditor.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "ScopedTransaction.h"
#include "Selection.h"
#include "Styling/AppStyle.h"
#include "UObject/UnrealType.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "GameFramework/Actor.h"

namespace UDTSettingsTabInternal
{
	/** Force every UDT field into named categories (Chinese titles via unicode escapes = encoding-safe). */
	class FUDTSettingsPanelLayout final : public IDetailCustomization
	{
	public:
		static TSharedRef<IDetailCustomization> MakeInstance()
		{
			return MakeShared<FUDTSettingsPanelLayout>();
		}

		virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override
		{
			static const FName HideCats[] = {
				TEXT("Transform"), TEXT("Rendering"), TEXT("Replication"), TEXT("Collision"),
				TEXT("Physics"), TEXT("Networking"), TEXT("Input"), TEXT("Actor"), TEXT("Tick"),
				TEXT("ComponentTick"), TEXT("ComponentReplication"), TEXT("Tags"), TEXT("Activation"),
				TEXT("Cooking"), TEXT("AssetUserData"), TEXT("Object"), TEXT("Sockets"),
			};
			for (const FName& Cat : HideCats)
			{
				DetailBuilder.HideCategory(Cat);
			}

			auto AddCat = [&DetailBuilder](const TCHAR* CatKey, const FText& Title) -> IDetailCategoryBuilder&
			{
				return DetailBuilder.EditCategory(CatKey, Title, ECategoryPriority::Important);
			};

			// Chinese titles: 业务标识 / 视图飞向 / 场景书签 / 选中设置 / 高亮设置 / 载具
			IDetailCategoryBuilder& Identity = AddCat(
				TEXT("UDT Identity"),
				FText::FromString(FString(TEXT("\u4e1a\u52a1\u6807\u8bc6"))));
			Identity.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UUDTEntityComponent, EntityId)));
			Identity.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UUDTEntityComponent, ElementType)));
			Identity.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UUDTEntityComponent, bAutoRegister)));

			IDetailCategoryBuilder& View = AddCat(
				TEXT("UDT View"),
				FText::FromString(FString(TEXT("\u89c6\u56fe\u98de\u5411"))));
			View.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UUDTEntityComponent, bRegisterAsFlyTarget)));
			View.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UUDTEntityComponent, DefaultFlyDistance)));
			View.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UUDTEntityComponent, FlyToTag)));

			IDetailCategoryBuilder& Bookmark = AddCat(
				TEXT("UDT Bookmark"),
				FText::FromString(FString(TEXT("\u573a\u666f\u4e66\u7b7e"))));
			Bookmark.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UUDTEntityComponent, bRegisterAsBookmark)));
			Bookmark.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UUDTEntityComponent, BookmarkId)));

			IDetailCategoryBuilder& Select = AddCat(
				TEXT("UDT Select"),
				FText::FromString(FString(TEXT("\u9009\u4e2d\u8bbe\u7f6e"))));
			Select.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UUDTEntityComponent, bSelectable)));

			IDetailCategoryBuilder& Highlight = AddCat(
				TEXT("UDT Highlight"),
				FText::FromString(FString(TEXT("\u9ad8\u4eae\u8bbe\u7f6e"))));
			Highlight.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UUDTEntityComponent, bSelectionEvent)));
			Highlight.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UUDTEntityComponent, bHighlightable)));
			Highlight.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UUDTEntityComponent, bEnableCustomDepth)));
			Highlight.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UUDTEntityComponent, DefaultHighlightType)));
			{
				// Hide from default dump, then pin under 高亮设置 (Solid/Emissive/Fresnel/XRay/Pulse)
				TSharedRef<IPropertyHandle> ShaderHandle =
					DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UUDTEntityComponent, DefaultShaderEffect));
				DetailBuilder.HideProperty(ShaderHandle);
				Highlight.AddProperty(ShaderHandle);
			}
			Highlight.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UUDTEntityComponent, DefaultHighlightColor)));

			IDetailCategoryBuilder& Carrier = AddCat(
				TEXT("UDT Carrier"),
				FText::FromString(FString(TEXT("\u8f7d\u5177"))));
			Carrier.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UUDTEntityComponent, bIsCarrier)));
			Carrier.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UUDTEntityComponent, CarrierType)));
		}
	};

	static bool IsOwnedByUDTEntity(const FProperty& Property)
	{
		if (const UStruct* Owner = Property.GetOwnerStruct())
		{
			return Owner == UUDTEntityComponent::StaticClass();
		}
		return false;
	}
}

void SUDTSettingsTab::Construct(const FArguments& InArgs)
{
	FPropertyEditorModule& PropModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");

	FDetailsViewArgs Args;
	Args.bAllowSearch = true;
	Args.bHideSelectionTip = true;
	Args.bLockable = false;
	Args.NameAreaSettings = FDetailsViewArgs::ObjectsUseNameArea;
	Args.bShowOptions = false;
	Args.bShowPropertyMatrixButton = false;
	Args.bShowScrollBar = true;

	DetailsView = PropModule.CreateDetailView(Args);
	// Show every property that belongs to UUDTEntityComponent (no Chinese category string matching).
	DetailsView->SetIsPropertyVisibleDelegate(
		FIsPropertyVisible::CreateStatic(&SUDTSettingsTab::IsUDTSettingsProperty));
	DetailsView->SetGenericLayoutDetailsDelegate(
		FOnGetDetailCustomizationInstance::CreateStatic(
			&UDTSettingsTabInternal::FUDTSettingsPanelLayout::MakeInstance));
	DetailsView->OnFinishedChangingProperties().AddSP(
		this, &SUDTSettingsTab::HandleFinishedChangingProperties);

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(4.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(4.f, 4.f, 4.f, 6.f)
			[
				SAssignNew(HintText, STextBlock)
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(4.f, 0.f, 4.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				.Padding(0.f, 0.f, 4.f, 0.f)
				[
					SNew(SButton)
					.HAlign(HAlign_Center)
					.Text(FText::FromString(TEXT("添加 UDT 业务组件")))
					.ToolTipText(FText::FromString(TEXT("给当前选中的 Actor 添加 UDTEntityComponent")))
					.OnClicked(this, &SUDTSettingsTab::OnAddComponentClicked)
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				.Padding(4.f, 0.f, 0.f, 0.f)
				[
					SNew(SButton)
					.HAlign(HAlign_Center)
					.Text(FText::FromString(TEXT("删除 UDT 业务组件")))
					.ToolTipText(FText::FromString(TEXT("从当前选中的 Actor 上移除 UDTEntityComponent（可 Ctrl+Z 撤销）")))
					.OnClicked(this, &SUDTSettingsTab::OnRemoveComponentClicked)
				]
			]
			+ SVerticalBox::Slot()
			.FillHeight(1.f)
			[
				DetailsView.ToSharedRef()
			]
		]
	];

	if (GEditor)
	{
		SelectionChangedHandle = USelection::SelectionChangedEvent.AddSP(
			this, &SUDTSettingsTab::HandleEditorSelectionChanged);
		SelectObjectHandle = USelection::SelectObjectEvent.AddSP(
			this, &SUDTSettingsTab::HandleEditorSelectionChanged);
	}

	if (FModuleManager::Get().IsModuleLoaded(TEXT("LevelEditor")))
	{
		FLevelEditorModule& LevelEditor = FModuleManager::GetModuleChecked<FLevelEditorModule>(TEXT("LevelEditor"));
		LevelActorSelectionHandle = LevelEditor.OnActorSelectionChanged().AddSP(
			this, &SUDTSettingsTab::HandleLevelActorSelectionChanged);
	}

	SetCanTick(true);
	RefreshFromEditorSelection();
}

SUDTSettingsTab::~SUDTSettingsTab()
{
	if (SelectionChangedHandle.IsValid())
	{
		USelection::SelectionChangedEvent.Remove(SelectionChangedHandle);
		SelectionChangedHandle.Reset();
	}
	if (SelectObjectHandle.IsValid())
	{
		USelection::SelectObjectEvent.Remove(SelectObjectHandle);
		SelectObjectHandle.Reset();
	}
	if (LevelActorSelectionHandle.IsValid() && FModuleManager::Get().IsModuleLoaded(TEXT("LevelEditor")))
	{
		FLevelEditorModule& LevelEditor = FModuleManager::GetModuleChecked<FLevelEditorModule>(TEXT("LevelEditor"));
		LevelEditor.OnActorSelectionChanged().Remove(LevelActorSelectionHandle);
		LevelActorSelectionHandle.Reset();
	}
}

void SUDTSettingsTab::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (bPendingSelectionRefresh)
	{
		bPendingSelectionRefresh = false;
		RefreshFromEditorSelection();
	}
}

bool SUDTSettingsTab::IsUDTSettingsProperty(const FPropertyAndParent& PropertyAndParent)
{
	if (UDTSettingsTabInternal::IsOwnedByUDTEntity(PropertyAndParent.Property))
	{
		return true;
	}
	for (const FProperty* ParentProp : PropertyAndParent.ParentProperties)
	{
		if (ParentProp && UDTSettingsTabInternal::IsOwnedByUDTEntity(*ParentProp))
		{
			return true;
		}
	}
	return false;
}

void SUDTSettingsTab::HandleEditorSelectionChanged(UObject*)
{
	RequestSelectionRefresh();
}

void SUDTSettingsTab::HandleLevelActorSelectionChanged(const TArray<UObject*>&, bool)
{
	RequestSelectionRefresh();
}

void SUDTSettingsTab::RequestSelectionRefresh()
{
	bPendingSelectionRefresh = true;
}

void SUDTSettingsTab::GatherSelectedActors(TArray<TWeakObjectPtr<AActor>>& OutActors)
{
	OutActors.Reset();
	if (!GEditor)
	{
		return;
	}
	if (USelection* Selection = GEditor->GetSelectedActors())
	{
		for (FSelectionIterator It(*Selection); It; ++It)
		{
			if (AActor* Actor = Cast<AActor>(*It))
			{
				OutActors.Add(Actor);
			}
		}
	}
}

void SUDTSettingsTab::GatherSelectedEntities(TArray<TWeakObjectPtr<UUDTEntityComponent>>& OutComps)
{
	OutComps.Reset();
	TArray<TWeakObjectPtr<AActor>> Actors;
	GatherSelectedActors(Actors);
	for (const TWeakObjectPtr<AActor>& Weak : Actors)
	{
		if (AActor* Actor = Weak.Get())
		{
			if (UUDTEntityComponent* Comp = Actor->FindComponentByClass<UUDTEntityComponent>())
			{
				OutComps.Add(Comp);
			}
		}
	}
}

FReply SUDTSettingsTab::OnAddComponentClicked()
{
	GatherSelectedActors(SelectedActors);
	if (SelectedActors.Num() == 0)
	{
		if (HintText.IsValid())
		{
			HintText->SetText(FText::FromString(TEXT("Select a StaticMeshActor (or any Actor) in the level first.")));
		}
		return FReply::Handled();
	}

	const FScopedTransaction Transaction(FText::FromString(TEXT("Add UDT Business Entity")));
	int32 Added = 0;
	for (const TWeakObjectPtr<AActor>& Weak : SelectedActors)
	{
		AActor* Actor = Weak.Get();
		if (!Actor || Actor->FindComponentByClass<UUDTEntityComponent>())
		{
			continue;
		}

		Actor->Modify();
		UUDTEntityComponent* Comp = NewObject<UUDTEntityComponent>(
			Actor, UUDTEntityComponent::StaticClass(), TEXT("UDTBusinessEntity"), RF_Transactional);
		if (!Comp)
		{
			continue;
		}
		Actor->AddInstanceComponent(Comp);
		Comp->OnComponentCreated();
		Comp->RegisterComponent();
		if (Comp->EntityId.IsEmpty())
		{
			Comp->EntityId = Actor->GetActorLabel();
		}
		Actor->MarkPackageDirty();
		++Added;
	}

	RefreshFromEditorSelection();
	if (HintText.IsValid())
	{
		HintText->SetText(FText::FromString(FString::Printf(
			TEXT("Added to %d Actor(s). Scroll details: category [UDT Highlight] / Chinese title. Fields: Highlightable, EnableCustomDepth, DefaultHighlightType, DefaultHighlightColor."),
			Added)));
	}
	return FReply::Handled();
}

FReply SUDTSettingsTab::OnRemoveComponentClicked()
{
	GatherSelectedEntities(SelectedEntities);
	if (SelectedEntities.Num() == 0)
	{
		if (HintText.IsValid())
		{
			HintText->SetText(FText::FromString(TEXT(
				"当前选中 Actor 上没有 UDT 业务组件，无需删除。\n"
				"请先在 Outliner/视口选中带 UDTEntityComponent 的 Actor。")));
		}
		return FReply::Handled();
	}

	const FScopedTransaction Transaction(FText::FromString(TEXT("删除 UDT 业务组件")));
	int32 Removed = 0;
	for (const TWeakObjectPtr<UUDTEntityComponent>& Weak : SelectedEntities)
	{
		UUDTEntityComponent* Comp = Weak.Get();
		if (!IsValid(Comp))
		{
			continue;
		}

		AActor* Actor = Comp->GetOwner();
		if (!IsValid(Actor))
		{
			continue;
		}

		Actor->Modify();
		Comp->Modify();
		Comp->UnregisterFromUDT();
		Actor->RemoveInstanceComponent(Comp);
		Comp->DestroyComponent(/*bPromoteChildren=*/false);
		Actor->MarkPackageDirty();
		++Removed;
	}

	SelectedEntities.Reset();
	RefreshFromEditorSelection();
	if (HintText.IsValid())
	{
		HintText->SetText(FText::FromString(FString::Printf(
			TEXT("已从 %d 个 Actor 上删除 UDT 业务组件。\n可 Ctrl+Z 撤销。"),
			Removed)));
	}
	return FReply::Handled();
}

void SUDTSettingsTab::RefreshFromEditorSelection()
{
	GatherSelectedActors(SelectedActors);
	GatherSelectedEntities(SelectedEntities);

	TArray<UObject*> Objects;
	for (const TWeakObjectPtr<UUDTEntityComponent>& Weak : SelectedEntities)
	{
		if (UUDTEntityComponent* Comp = Weak.Get())
		{
			Objects.Add(Comp);
		}
	}

	if (DetailsView.IsValid())
	{
		DetailsView->SetObjects(Objects);
		DetailsView->ForceRefresh();
	}

	if (!HintText.IsValid())
	{
		return;
	}

	if (SelectedActors.Num() == 0)
	{
		HintText->SetText(FText::FromString(TEXT(
			"未选中 Actor。\n"
			"1) 在视口/Outliner 选中 StaticMeshActor\n"
			"2) 点击「添加 UDT 业务组件」\n"
			"3) 不需要时点击「删除 UDT 业务组件」")));
	}
	else if (Objects.Num() == 0)
	{
		AActor* Actor = SelectedActors[0].Get();
		HintText->SetText(FText::FromString(FString::Printf(
			TEXT("已选中: %s\n尚无 UDT 业务组件 — 点击下方「添加」。\n若组件多余可在有组件时点「删除」。"),
			Actor ? *Actor->GetActorLabel() : TEXT("?"))));
	}
	else if (Objects.Num() == 1)
	{
		const UUDTEntityComponent* Comp = Cast<UUDTEntityComponent>(Objects[0]);
		const AActor* Owner = Comp ? Comp->GetOwner() : nullptr;
		const UClass* Cls = Comp ? Comp->GetClass() : nullptr;
		const FProperty* ShaderProp = Cls
			? Cls->FindPropertyByName(GET_MEMBER_NAME_CHECKED(UUDTEntityComponent, DefaultShaderEffect))
			: nullptr;
		HintText->SetText(FText::FromString(FString::Printf(
			TEXT("OK: %s | EntityId=%s\n下方可编辑业务字段；不需要此组件时点「删除 UDT 业务组件」。\nReflection ShaderEffect: %s"),
			Owner ? *Owner->GetActorLabel() : TEXT("?"),
			Comp && !Comp->EntityId.IsEmpty() ? *Comp->EntityId : TEXT("(empty)"),
			ShaderProp ? TEXT("FOUND") : TEXT("MISSING — old binary"))));
	}
	else
	{
		HintText->SetText(FText::FromString(
			FString::Printf(TEXT("已选中 %d 个 UDT 组件 — 可批量编辑，或点「删除」一并移除。"), Objects.Num())));
	}
}

void SUDTSettingsTab::HandleFinishedChangingProperties(const FPropertyChangedEvent&)
{
	RefreshFromEditorSelection();
}
