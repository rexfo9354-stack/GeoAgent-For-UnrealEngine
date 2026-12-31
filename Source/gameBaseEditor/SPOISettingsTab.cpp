#include "SPOISettingsTab.h"

#include "POIActor.h"
#include "POIBoundCameraComponent.h"
#include "SPOICameraPreviewPanel.h"
#include "POIBoundCameraEditorLayouts.h"
#include "POIMarkerCategorySettings.h"
#include "POIMarkerWidget.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "IDetailCustomization.h"
#include "IDetailsView.h"
#include "LevelEditor.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorDelegates.h"
#include "PropertyEditorModule.h"
#include "PropertyHandle.h"
#include "Selection.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SNullWidget.h"
#include "Blueprint/UserWidget.h"

namespace POISettingsTabInternal
{
	static TWeakPtr<IDetailsView> GDetailsViewForRefresh;

	void SetDetailsViewForRefresh(const TSharedPtr<IDetailsView>& View)
	{
		GDetailsViewForRefresh = View;
	}

	void RequestDetailsRefresh()
	{
		if (const TSharedPtr<IDetailsView> View = GDetailsViewForRefresh.Pin())
		{
			View->ForceRefresh();
		}
	}

	/** 仅作用于本页签 DetailsView，不影响主「细节」面板 */
	class FPOISettingsPanelLayout final : public IDetailCustomization
	{
	public:
		static TSharedRef<IDetailCustomization> MakeInstance()
		{
			return MakeShared<FPOISettingsPanelLayout>();
		}

		virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override
		{
			static const FName CategoriesToHide[] = {
				TEXT("Transform"),
				TEXT("Rendering"),
				TEXT("Replication"),
				TEXT("Collision"),
				TEXT("Physics"),
				TEXT("Networking"),
				TEXT("Input"),
				TEXT("Actor"),
				TEXT("Tick"),
				TEXT("LOD"),
				TEXT("HLOD"),
				TEXT("Cooking"),
				TEXT("Material"),
				TEXT("Materials"),
				TEXT("Lighting"),
				TEXT("Mobile"),
				TEXT("RayTracing"),
				TEXT("Tags"),
				TEXT("Activation"),
				TEXT("Navigation"),
				TEXT("ComponentTick"),
				TEXT("ComponentReplication"),
				TEXT("POI组件"),
				TEXT("Sprite"),
				TEXT("Shape"),
				TEXT("Mesh"),
				TEXT("StaticMesh"),
				TEXT("Materials"),
				TEXT("WorldPartition"),
				TEXT("DataLayers"),
				TEXT("LevelInstance"),
				TEXT("AssetUserData"),
				TEXT("Object"),
			};

			for (const FName& Cat : CategoriesToHide)
			{
				DetailBuilder.HideCategory(Cat);
			}

			IDetailCategoryBuilder& PoiCat = DetailBuilder.EditCategory(
				TEXT("POI设置"),
				FText::FromString(TEXT("POI设置")),
				ECategoryPriority::Important);

			TArray<TWeakObjectPtr<UObject>> Objects;
			DetailBuilder.GetObjectsBeingCustomized(Objects);
			BoundActors.Reset();
			for (const TWeakObjectPtr<UObject>& Obj : Objects)
			{
				if (APOIActor* POI = Cast<APOIActor>(Obj.Get()))
				{
					BoundActors.Add(POI);
				}
			}

			// 业务类别：只用自定义下拉，隐藏默认属性避免重复
			CategoryHandle = DetailBuilder.GetProperty(
				GET_MEMBER_NAME_CHECKED(APOIActor, MarkerCategory));
			if (CategoryHandle->IsValidHandle())
			{
				DetailBuilder.HideProperty(CategoryHandle.ToSharedRef());
			}

			// 先隐藏后续要按顺序重挂的属性，保证「绑定相机」在 POI显示 上方
			TSharedRef<IPropertyHandle> MarkerKindHandle = DetailBuilder.GetProperty(
				GET_MEMBER_NAME_CHECKED(APOIActor, MarkerKind));
			TSharedRef<IPropertyHandle> DisplayHandle = DetailBuilder.GetProperty(
				GET_MEMBER_NAME_CHECKED(APOIActor, Display));
			TSharedRef<IPropertyHandle> TextStyleHandle = DetailBuilder.GetProperty(
				GET_MEMBER_NAME_CHECKED(APOIActor, TextStyle));
			TSharedRef<IPropertyHandle> CameraHandle = DetailBuilder.GetProperty(
				GET_MEMBER_NAME_CHECKED(APOIActor, Camera));
			TSharedRef<IPropertyHandle> StatusHandle = DetailBuilder.GetProperty(
				GET_MEMBER_NAME_CHECKED(APOIActor, StatusIcons));
			TSharedRef<IPropertyHandle> PowerHandle = DetailBuilder.GetProperty(
				GET_MEMBER_NAME_CHECKED(APOIActor, Power));

			DetailBuilder.HideProperty(MarkerKindHandle);
			DetailBuilder.HideProperty(DisplayHandle);
			DetailBuilder.HideProperty(TextStyleHandle);
			DetailBuilder.HideProperty(CameraHandle);
			DetailBuilder.HideProperty(StatusHandle);
			DetailBuilder.HideProperty(PowerHandle);

			RebuildCategoryOptions();
			SyncSelectionFromActors();

			PoiCat.AddCustomRow(FText::FromString(TEXT("业务类别")))
				.NameContent()
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("业务类别")))
					.Font(IDetailLayoutBuilder::GetDetailFont())
				]
				.ValueContent()
				.MinDesiredWidth(280.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.f, 0.f, 0.f, 4.f)
					[
						SAssignNew(CategoryCombo, SComboBox<TSharedPtr<FString>>)
						.OptionsSource(&CategoryOptions)
						.InitiallySelectedItem(SelectedCategory)
						.OnGenerateWidget_Lambda([](TSharedPtr<FString> Item)
						{
							return SNew(STextBlock)
								.Text(FText::FromString(Item.IsValid() ? *Item : FString()))
								.Font(IDetailLayoutBuilder::GetDetailFont());
						})
						.OnSelectionChanged_Lambda([this](TSharedPtr<FString> NewValue, ESelectInfo::Type)
						{
							SelectedCategory = NewValue;
							ApplyCategoryToActors(NewValue.IsValid() ? *NewValue : FString());
						})
						[
							SNew(STextBlock)
							.Text_Lambda([this]()
							{
								return FText::FromString(
									SelectedCategory.IsValid() ? *SelectedCategory : TEXT("（未选择）"));
							})
							.Font(IDetailLayoutBuilder::GetDetailFont())
						]
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.FillWidth(1.f)
						.Padding(0.f, 0.f, 6.f, 0.f)
						[
							SAssignNew(NewCategoryEdit, SEditableTextBox)
							.HintText(FText::FromString(TEXT("输入新类别名，如：电缆")))
							.Font(IDetailLayoutBuilder::GetDetailFont())
						]
						+ SHorizontalBox::Slot()
						.AutoWidth()
						[
							SNew(SButton)
							.Text(FText::FromString(TEXT("保存类别")))
							.ToolTipText(FText::FromString(TEXT("将新类别写入工程配置，之后所有 POI 都可下拉选择")))
							.OnClicked_Lambda([this]()
							{
								return HandleSaveCategoryClicked();
							})
						]
					]
				];

			PoiCat.AddProperty(MarkerKindHandle);

			// 视频 + 关联模型上有 UPOIBoundCameraComponent 时，在 POI显示 上方挂「绑定相机」
			if (POIBoundCameraEditorLayouts::ShouldShowBoundCameraForPOIs(BoundActors))
			{
				TArray<UObject*> CameraObjects;
				POIBoundCameraEditorLayouts::GatherBoundCamerasForPOIs(BoundActors, CameraObjects);
				if (CameraObjects.Num() > 0)
				{
					PoiCat.AddCustomRow(FText::FromString(TEXT("绑定相机")))
						.NameContent()
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("绑定相机")))
						]
						.ValueContent()
						.MaxDesiredWidth(280.f)
						[
							SNew(SButton)
							.Text(FText::FromString(TEXT("删除绑定相机")))
							.ToolTipText(FText::FromString(TEXT("从关联模型上移除 UPOIBoundCameraComponent（POI Bound Camera）")))
							.OnClicked_Lambda([this]()
							{
								if (BoundActors.Num() > 0)
								{
									POIBoundCameraEditorLayouts::RemoveBoundCameraFromAssociatedModel(BoundActors[0].Get());
									RequestDetailsRefresh();
								}
								return FReply::Handled();
							})
						];
					POIBoundCameraEditorLayouts::AddBoundCameraProperties(PoiCat, CameraObjects);
				}
				else if (BoundActors.Num() > 0 && BoundActors[0].IsValid() && BoundActors[0]->GetAssociatedModel())
				{
					PoiCat.AddCustomRow(FText::FromString(TEXT("绑定相机")))
						.NameContent()
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("绑定相机")))
						]
						.ValueContent()
						.MaxDesiredWidth(280.f)
						[
							SNew(SButton)
							.Text(FText::FromString(TEXT("添加绑定相机")))
							.ToolTipText(FText::FromString(TEXT("在关联模型上添加 UPOIBoundCameraComponent（POI Bound Camera）")))
							.OnClicked_Lambda([this]()
							{
								if (BoundActors.Num() > 0)
								{
									POIBoundCameraEditorLayouts::AddBoundCameraToAssociatedModel(BoundActors[0].Get());
									RequestDetailsRefresh();
								}
								return FReply::Handled();
							})
						];
				}
				else
				{
					PoiCat.AddCustomRow(FText::FromString(TEXT("绑定相机")))
						.WholeRowContent()
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("请先设置关联模型，再添加绑定相机组件。")))
							.AutoWrapText(true)
							.ColorAndOpacity(FSlateColor::UseSubduedForeground())
						];
				}
			}

			PoiCat.AddProperty(DisplayHandle);
			PoiCat.AddProperty(TextStyleHandle);
			PoiCat.AddProperty(CameraHandle);
			PoiCat.AddProperty(StatusHandle);
			PoiCat.AddProperty(PowerHandle);
		}

	private:
		void RebuildCategoryOptions()
		{
			CategoryOptions.Reset();
			const TArray<FString> List = UPOIMarkerCategorySettings::GetCategoryList();
			for (const FString& Name : List)
			{
				CategoryOptions.Add(MakeShared<FString>(Name));
			}
		}

		void SyncSelectionFromActors()
		{
			SelectedCategory.Reset();
			FString Common;
			bool bFirst = true;
			bool bSame = true;
			for (const TWeakObjectPtr<APOIActor>& Weak : BoundActors)
			{
				APOIActor* POI = Weak.Get();
				if (!POI)
				{
					continue;
				}
				const FString Cat = POI->MarkerCategory.TrimStartAndEnd();
				if (bFirst)
				{
					Common = Cat;
					bFirst = false;
				}
				else if (!Common.Equals(Cat))
				{
					bSame = false;
					break;
				}
			}
			if (bSame && !Common.IsEmpty())
			{
				for (const TSharedPtr<FString>& Opt : CategoryOptions)
				{
					if (Opt.IsValid() && Opt->Equals(Common))
					{
						SelectedCategory = Opt;
						break;
					}
				}
				if (!SelectedCategory.IsValid())
				{
					SelectedCategory = MakeShared<FString>(Common);
					CategoryOptions.Add(SelectedCategory);
				}
			}
		}

		void ApplyCategoryToActors(const FString& NewCategory)
		{
			const FString Trimmed = NewCategory.TrimStartAndEnd();
			for (const TWeakObjectPtr<APOIActor>& Weak : BoundActors)
			{
				if (APOIActor* POI = Weak.Get())
				{
					POI->Modify();
					POI->MarkerCategory = Trimmed;
					if (CategoryHandle.IsValid() && CategoryHandle->IsValidHandle())
					{
						CategoryHandle->NotifyPostChange(EPropertyChangeType::ValueSet);
					}
					POI->MarkPackageDirty();
				}
			}
			RequestDetailsRefresh();
		}

		FReply HandleSaveCategoryClicked()
		{
			if (!NewCategoryEdit.IsValid())
			{
				return FReply::Handled();
			}
			const FString NewName = NewCategoryEdit->GetText().ToString().TrimStartAndEnd();
			if (NewName.IsEmpty())
			{
				return FReply::Handled();
			}

			const bool bAdded = UPOIMarkerCategorySettings::AddAndSaveCategory(NewName);
			RebuildCategoryOptions();
			if (CategoryCombo.IsValid())
			{
				CategoryCombo->RefreshOptions();
			}

			SelectedCategory.Reset();
			for (const TSharedPtr<FString>& Opt : CategoryOptions)
			{
				if (Opt.IsValid() && Opt->Equals(NewName))
				{
					SelectedCategory = Opt;
					break;
				}
			}
			if (!SelectedCategory.IsValid())
			{
				SelectedCategory = MakeShared<FString>(NewName);
				CategoryOptions.Add(SelectedCategory);
				if (CategoryCombo.IsValid())
				{
					CategoryCombo->RefreshOptions();
				}
			}
			if (CategoryCombo.IsValid())
			{
				CategoryCombo->SetSelectedItem(SelectedCategory);
			}
			ApplyCategoryToActors(NewName);
			NewCategoryEdit->SetText(FText::GetEmpty());

			if (!bAdded)
			{
				UE_LOG(LogTemp, Display, TEXT("[POI] 业务类别已存在，已选中：%s"), *NewName);
			}
			else
			{
				UE_LOG(LogTemp, Display, TEXT("[POI] 已保存业务类别：%s"), *NewName);
			}
			return FReply::Handled();
		}

		TArray<TWeakObjectPtr<APOIActor>> BoundActors;
		TArray<TSharedPtr<FString>> CategoryOptions;
		TSharedPtr<FString> SelectedCategory;
		TSharedPtr<IPropertyHandle> CategoryHandle;
		TSharedPtr<SComboBox<TSharedPtr<FString>>> CategoryCombo;
		TSharedPtr<SEditableTextBox> NewCategoryEdit;
	};

	bool IsPOISettingsRootProperty(const FProperty* Prop)
	{
		if (!Prop)
		{
			return false;
		}
		const FName Name = Prop->GetFName();
		// MarkerCategory 由自定义下拉独占，不走默认可见性，避免重复
		return Name == GET_MEMBER_NAME_CHECKED(APOIActor, Display)
			|| Name == GET_MEMBER_NAME_CHECKED(APOIActor, TextStyle)
			|| Name == GET_MEMBER_NAME_CHECKED(APOIActor, Camera)
			|| Name == GET_MEMBER_NAME_CHECKED(APOIActor, StatusIcons)
			|| Name == GET_MEMBER_NAME_CHECKED(APOIActor, Power)
			|| Name == GET_MEMBER_NAME_CHECKED(APOIActor, MarkerKind);
	}
}

void SPOISettingsTab::Construct(const FArguments& InArgs)
{
	FPropertyEditorModule& PropModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");

	FDetailsViewArgs Args;
	Args.bAllowSearch = true;
	Args.bHideSelectionTip = true;
	Args.bLockable = false;
	Args.NameAreaSettings = FDetailsViewArgs::HideNameArea;
	Args.bShowOptions = false;
	Args.bShowPropertyMatrixButton = false;
	Args.bShowScrollBar = true;

	DetailsView = PropModule.CreateDetailView(Args);
	POISettingsTabInternal::SetDetailsViewForRefresh(DetailsView);
	DetailsView->SetIsPropertyVisibleDelegate(
		FIsPropertyVisible::CreateStatic(&SPOISettingsTab::IsPOISettingsProperty));
	DetailsView->SetGenericLayoutDetailsDelegate(
		FOnGetDetailCustomizationInstance::CreateStatic(
			&POISettingsTabInternal::FPOISettingsPanelLayout::MakeInstance));
	DetailsView->OnFinishedChangingProperties().AddSP(
		this, &SPOISettingsTab::HandleFinishedChangingProperties);

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(4.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(4.f, 4.f, 4.f, 8.f)
			[
				SAssignNew(HintText, STextBlock)
				.Text(FText::FromString(TEXT("请选中场景中的 POI / BP_POI")))
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot()
			.FillHeight(1.f)
			[
				SNew(SSplitter)
				.Orientation(Orient_Horizontal)
				.PhysicalSplitterHandleSize(4.f)

				+ SSplitter::Slot()
				.Value(0.52f)
				[
					DetailsView.ToSharedRef()
				]

				+ SSplitter::Slot()
				.Value(0.48f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
					.Padding(8.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(0.f, 0.f, 0.f, 6.f)
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("所见即所得预览")))
							.Font(FAppStyle::GetFontStyle("DetailsView.CategoryFontStyle"))
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(0.f, 0.f, 0.f, 8.f)
						[
							SAssignNew(PreviewHintText, STextBlock)
							.Text(FText::FromString(TEXT("与运行时标签外观一致（图标 / 标题 / 副标题 / 状态色）")))
							.AutoWrapText(true)
							.ColorAndOpacity(FSlateColor::UseSubduedForeground())
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(0.f, 0.f, 0.f, 8.f)
						[
							SAssignNew(LocateButtonHost, SBox)
							.Visibility(EVisibility::Collapsed)
							[
								SAssignNew(LocateButton, SButton)
								.HAlign(HAlign_Left)
								.Text(FText::FromString(TEXT("\u9009\u4e2d\u5b9a\u4f4d")))
								.ToolTipText(FText::FromString(TEXT(
									"\u7f16\u8f91\u5668\u4e13\u7528\uff1a\u9009\u4e2d\u5173\u8054\u6a21\u578b\uff08\u663e\u793a\u5750\u6807\u8f74\uff09\uff0c\u5e76\u5c06\u89c6\u53e3\u76f8\u673a\u8df3\u5230\u6a21\u578b\u5904\uff0c\u671d\u5411\u7ed1\u5b9a\u76f8\u673a\u89c6\u9525\u65b9\u5411\u3002\u4e0d\u5f71\u54cd PIE\u3002")))
								.OnClicked(this, &SPOISettingsTab::OnLocateAssociatedModelClicked)
							]
						]
						+ SVerticalBox::Slot()
						.FillHeight(1.f)
						[
							SNew(SBorder)
							.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
							.BorderBackgroundColor(FLinearColor(0.015f, 0.015f, 0.018f, 1.f))
							.Padding(8.f)
							.HAlign(HAlign_Fill)
							.VAlign(VAlign_Top)
							[
								SAssignNew(PreviewHost, SBox)
								.MinDesiredWidth(220.f)
								.MinDesiredHeight(180.f)
								.HAlign(HAlign_Fill)
								.VAlign(VAlign_Top)
								[
									SNew(STextBlock)
									.Text(FText::FromString(TEXT("选中 POI 后显示预览")))
									.ColorAndOpacity(FSlateColor::UseSubduedForeground())
								]
							]
						]
					]
				]
			]
		]
	];

	if (GEditor)
	{
		SelectionChangedHandle = USelection::SelectionChangedEvent.AddSP(
			this, &SPOISettingsTab::HandleEditorSelectionChanged);
		SelectObjectHandle = USelection::SelectObjectEvent.AddSP(
			this, &SPOISettingsTab::HandleEditorSelectionChanged);
	}

	if (FModuleManager::Get().IsModuleLoaded(TEXT("LevelEditor")))
	{
		FLevelEditorModule& LevelEditor = FModuleManager::GetModuleChecked<FLevelEditorModule>(TEXT("LevelEditor"));
		LevelActorSelectionHandle = LevelEditor.OnActorSelectionChanged().AddSP(
			this, &SPOISettingsTab::HandleLevelActorSelectionChanged);
	}

	PropertyChangedHandle = FCoreUObjectDelegates::OnObjectPropertyChanged.AddSP(
		this, &SPOISettingsTab::HandleObjectPropertyChanged);

	// 拖动颜色/数值、切换大纲选中时立刻刷新预览
	SetCanTick(true);
	RefreshFromEditorSelection();
}

void SPOISettingsTab::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

	if (bIsRefreshingPreview)
	{
		return;
	}

	// Selection refresh deferred to Tick to avoid Slate notify re-entrancy
	if (bPendingSelectionRefresh || !IsCacheMatchingEditorSelection())
	{
		bPendingSelectionRefresh = false;
		RefreshFromEditorSelection();
		return;
	}

	if (PreviewMode == EPOISettingsPreviewMode::Camera)
	{
		// Light updates: keep camera binding / optional POI signature in sync
		UPOIBoundCameraComponent* Cam = PreviewBoundCamera.Get();
		if (!Cam && SelectedPOIs.Num() == 1)
		{
			Cam = POIBoundCameraEditorLayouts::ResolveBoundCameraForPOI(SelectedPOIs[0].Get());
		}
		if (Cam != PreviewBoundCamera.Get())
		{
			RefreshPreview(false);
			return;
		}
		if (SelectedPOIs.Num() == 1)
		{
			if (APOIActor* POI = SelectedPOIs[0].Get())
			{
				const FString Signature = MakeAppearanceSignature(POI);
				if (Signature != LastPreviewSignature)
				{
					LastPreviewSignature = Signature;
				}
			}
		}
		return;
	}

	if (SelectedPOIs.Num() != 1)
	{
		return;
	}

	APOIActor* POI = SelectedPOIs[0].Get();
	if (!POI)
	{
		return;
	}

	if (PreviewBoundPOI.Get() != POI)
	{
		RefreshPreview(true);
		return;
	}

	const FString Signature = MakeAppearanceSignature(POI);
	if (Signature != LastPreviewSignature)
	{
		RefreshPreview(false);
	}
}

SPOISettingsTab::~SPOISettingsTab()
{
	POISettingsTabInternal::SetDetailsViewForRefresh(nullptr);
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

	if (PropertyChangedHandle.IsValid())
	{
		FCoreUObjectDelegates::OnObjectPropertyChanged.Remove(PropertyChangedHandle);
		PropertyChangedHandle.Reset();
	}

	DestroyPreviewWidget();
}

bool SPOISettingsTab::IsPOISettingsProperty(const FPropertyAndParent& PropertyAndParent)
{
	// 业务类别仅用自定义下拉，过滤掉默认属性避免重复一行
	if (PropertyAndParent.Property.GetFName() == GET_MEMBER_NAME_CHECKED(APOIActor, MarkerCategory))
	{
		return false;
	}

	// 「绑定相机」挂载的 UPOIBoundCameraComponent 外部属性需放行
	if (const UStruct* Owner = PropertyAndParent.Property.GetOwnerStruct())
	{
		if (const UClass* OwnerClass = Cast<UClass>(Owner))
		{
			if (OwnerClass->IsChildOf(UPOIBoundCameraComponent::StaticClass()))
			{
				return true;
			}
		}
	}

	if (POISettingsTabInternal::IsPOISettingsRootProperty(&PropertyAndParent.Property))
	{
		return true;
	}

	for (const FProperty* ParentProp : PropertyAndParent.ParentProperties)
	{
		if (POISettingsTabInternal::IsPOISettingsRootProperty(ParentProp))
		{
			return true;
		}
	}

	const FString Category = PropertyAndParent.Property.GetMetaData(TEXT("Category"));
	if (Category.StartsWith(TEXT("POI设置")))
	{
		return true;
	}
	return false;
}

void SPOISettingsTab::HandleEditorSelectionChanged(UObject* /*NewSelection*/)
{
	RequestSelectionRefresh();
}

void SPOISettingsTab::HandleLevelActorSelectionChanged(const TArray<UObject*>& /*NewSelection*/, bool /*bForceRefresh*/)
{
	RequestSelectionRefresh();
}

void SPOISettingsTab::RequestSelectionRefresh()
{
	bPendingSelectionRefresh = true;
}

APOIActor* SPOISettingsTab::FindPOIForAssociatedModel(AActor* Model)
{
	if (!Model || !GEditor)
	{
		return nullptr;
	}

	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World)
	{
		return nullptr;
	}

	for (TActorIterator<APOIActor> It(World); It; ++It)
	{
		APOIActor* POI = *It;
		if (POI && POI->GetAssociatedModel() == Model)
		{
			return POI;
		}
	}
	return nullptr;
}

void SPOISettingsTab::GatherSelectionContext(
	TArray<TWeakObjectPtr<APOIActor>>& OutPOIs,
	UPOIBoundCameraComponent*& OutBoundCamera,
	EPOISettingsPreviewMode& OutMode)
{
	OutPOIs.Reset();
	OutBoundCamera = nullptr;
	OutMode = EPOISettingsPreviewMode::Marker;
	if (!GEditor)
	{
		return;
	}

	USelection* Selection = GEditor->GetSelectedActors();
	if (!Selection)
	{
		return;
	}

	TArray<APOIActor*> SelectedPOIActors;
	UPOIBoundCameraComponent* FoundCamera = nullptr;
	AActor* CameraOwner = nullptr;
	for (FSelectionIterator It(*Selection); It; ++It)
	{
		if (APOIActor* POI = Cast<APOIActor>(*It))
		{
			SelectedPOIActors.Add(POI);
		}
		else if (!FoundCamera)
		{
			if (AActor* Actor = Cast<AActor>(*It))
			{
				if (UPOIBoundCameraComponent* Cam = Actor->FindComponentByClass<UPOIBoundCameraComponent>())
				{
					FoundCamera = Cam;
					CameraOwner = Actor;
				}
			}
		}
	}

	if (SelectedPOIActors.Num() > 0)
	{
		OutMode = EPOISettingsPreviewMode::Marker;
		OutBoundCamera = nullptr;
		for (APOIActor* POI : SelectedPOIActors)
		{
			OutPOIs.Add(POI);
		}
		return;
	}

	if (FoundCamera)
	{
		OutMode = EPOISettingsPreviewMode::Camera;
		OutBoundCamera = FoundCamera;
		if (APOIActor* Linked = FindPOIForAssociatedModel(CameraOwner))
		{
			OutPOIs.Add(Linked);
		}
		return;
	}
}

bool SPOISettingsTab::IsCacheMatchingEditorSelection() const
{
	TArray<TWeakObjectPtr<APOIActor>> CurrentPOIs;
	UPOIBoundCameraComponent* CurrentCam = nullptr;
	EPOISettingsPreviewMode CurrentMode = EPOISettingsPreviewMode::Marker;
	GatherSelectionContext(CurrentPOIs, CurrentCam, CurrentMode);

	if (CurrentMode != PreviewMode)
	{
		return false;
	}
	if (CurrentCam != PreviewBoundCamera.Get())
	{
		return false;
	}
	if (CurrentPOIs.Num() != SelectedPOIs.Num())
	{
		return false;
	}
	for (int32 Index = 0; Index < CurrentPOIs.Num(); ++Index)
	{
		if (CurrentPOIs[Index].Get() != SelectedPOIs[Index].Get())
		{
			return false;
		}
	}
	return true;
}

bool SPOISettingsTab::IsSelectedPOI(const UObject* Object) const
{
	if (!Object)
	{
		return false;
	}
	for (const TWeakObjectPtr<APOIActor>& WeakPOI : SelectedPOIs)
	{
		if (WeakPOI.Get() == Object)
		{
			return true;
		}
	}
	return false;
}

bool SPOISettingsTab::IsDisplayOrTextProperty(const FPropertyChangedEvent& PropertyChangedEvent)
{
	const FProperty* Prop = PropertyChangedEvent.Property;
	const FProperty* Member = PropertyChangedEvent.MemberProperty;
	auto IsDisplayOrTextName = [](const FProperty* P) -> bool
	{
		if (!P)
		{
			return false;
		}
		const FName Name = P->GetFName();
		return Name == GET_MEMBER_NAME_CHECKED(APOIActor, Display)
			|| Name == GET_MEMBER_NAME_CHECKED(APOIActor, TextStyle)
			|| Name == GET_MEMBER_NAME_CHECKED(APOIActor, StatusIcons)
			|| Name == GET_MEMBER_NAME_CHECKED(APOIActor, Power)
			|| Name == GET_MEMBER_NAME_CHECKED(FIPOIPowerSettings, PowerStatus);
	};
	return IsDisplayOrTextName(Prop) || IsDisplayOrTextName(Member) || Prop == nullptr;
}

FString SPOISettingsTab::MakeAppearanceSignature(const APOIActor* POI)
{
	if (!POI)
	{
		return FString();
	}

	const FIPOIDisplaySettings& D = POI->Display;
	const FPOIMarkerTextStyle& T = POI->TextStyle;
	const FIPOIPowerSettings& P = POI->Power;
	const FIPOIStatusSettings& S = POI->StatusIcons;
	UTexture2D* ResolvedIcon = POI->ResolveMarkerIconForStatus(P.PowerStatus);

	auto IconPath = [](const UTexture2D* Tex) -> FString
	{
		return Tex ? Tex->GetPathName() : FString(TEXT("none"));
	};

	// 前缀含 Actor 路径：切换不同 POI 时签名必变
	return FString::Printf(
		TEXT("%s|%s|%s|%s|%s|%s|%s|%s|%s|%s|%.1f,%.1f|%.1f,%.1f|%d|%d|%d|%d|%.2f|%s|%.2f|%d|%d|%.1f,%.1f,%.1f,%.1f|%d|%s|%.2f|%s|%.2f|%d|%d|%.1f,%.1f,%.1f,%.1f"),
		*POI->GetPathName(),
		*POI->GetActorLabel(),
		*D.DisplayName.ToString(),
		*IconPath(D.MarkerIcon),
		*IconPath(ResolvedIcon),
		*IconPath(S.AlarmIcon),
		*IconPath(S.FaultIcon),
		*IconPath(S.MaintenanceIcon),
		*IconPath(S.OfflineIcon),
		*D.MarkerColor.ToString(),
		D.WidgetDrawSize.X, D.WidgetDrawSize.Y,
		D.IconSize.X, D.IconSize.Y,
		D.bShowLabel ? 1 : 0,
		D.bShowIcon ? 1 : 0,
		static_cast<int32>(P.PowerStatus),
		static_cast<int32>(T.Direction),
		T.TitleFontSize,
		*T.TitleColor.ToString(),
		T.TitleLineHeight,
		static_cast<int32>(T.TitleHorizontalAlign),
		static_cast<int32>(T.TitleVerticalAlign),
		T.TitlePadding.Left, T.TitlePadding.Top, T.TitlePadding.Right, T.TitlePadding.Bottom,
		T.bShowSubtitle ? 1 : 0,
		*T.Subtitle.ToString(),
		T.SubtitleFontSize,
		*T.SubtitleColor.ToString(),
		T.SubtitleLineHeight,
		static_cast<int32>(T.SubtitleHorizontalAlign),
		static_cast<int32>(T.SubtitleVerticalAlign),
		T.SubtitlePadding.Left, T.SubtitlePadding.Top, T.SubtitlePadding.Right, T.SubtitlePadding.Bottom);
}

bool SPOISettingsTab::IsBoundCameraRefreshProperty(const FPropertyChangedEvent& PropertyChangedEvent)
{
	const FProperty* Prop = PropertyChangedEvent.Property;
	const FProperty* Member = PropertyChangedEvent.MemberProperty;
	auto Matches = [](const FProperty* P) -> bool
	{
		if (!P)
		{
			return false;
		}
		const FName Name = P->GetFName();
		return Name == GET_MEMBER_NAME_CHECKED(APOIActor, MarkerCategory)
			|| Name == GET_MEMBER_NAME_CHECKED(FIPOIDisplaySettings, AssociatedModel);
	};
	return Matches(Prop) || Matches(Member);
}

void SPOISettingsTab::HandleFinishedChangingProperties(const FPropertyChangedEvent& PropertyChangedEvent)
{
	if (IsDisplayOrTextProperty(PropertyChangedEvent) || PropertyChangedEvent.Property == nullptr)
	{
		LastPreviewSignature.Reset();
		RefreshPreview();
	}
	if (IsBoundCameraRefreshProperty(PropertyChangedEvent) && DetailsView.IsValid())
	{
		DetailsView->ForceRefresh();
	}
}

void SPOISettingsTab::HandleObjectPropertyChanged(UObject* Object, FPropertyChangedEvent& PropertyChangedEvent)
{
	if (!IsSelectedPOI(Object) && Object != PreviewBoundCamera.Get())
	{
		return;
	}
	if (IsBoundCameraRefreshProperty(PropertyChangedEvent) && DetailsView.IsValid())
	{
		DetailsView->ForceRefresh();
	}
	if (!IsDisplayOrTextProperty(PropertyChangedEvent))
	{
		return;
	}

	LastPreviewSignature.Reset();
	RefreshPreview();
}

void SPOISettingsTab::EnsurePreviewWidget()
{
	if (PreviewMarker.IsValid())
	{
		return;
	}

	UWorld* World = nullptr;
	if (GEditor)
	{
		World = GEditor->GetEditorWorldContext().World();
	}
	if (!World)
	{
		return;
	}

	UPOIMarkerWidget* Marker = CreateWidget<UPOIMarkerWidget>(World, UPOIMarkerWidget::StaticClass());
	if (!Marker)
	{
		return;
	}

	// 先不 TakeWidget：须等 ApplyAppearance 写入图标/竖排等样式后再挂到面板
	PreviewMarker.Reset(Marker);
}

void SPOISettingsTab::DestroyPreviewWidget()
{
	// Unbind host first, then release, avoid Slate dangling pointers
	if (PreviewHost.IsValid())
	{
		PreviewHost->SetContent(SNullWidget::NullWidget);
	}
	bPreviewContentBound = false;

	if (CameraPreviewPanel.IsValid())
	{
		if (UPOIBoundCameraComponent* Cam = CameraPreviewPanel->GetBoundCamera())
		{
			Cam->ReleaseEditorPreviewCapture();
		}
		CameraPreviewPanel->SetBoundCamera(nullptr);
		CameraPreviewPanel.Reset();
	}
	PreviewBoundCamera.Reset();

	if (PreviewMarker.IsValid())
	{
		PreviewMarker->InvalidateAppearanceSlate();
	}
	PreviewMarker.Reset();
	LastPreviewSignature.Reset();
	PreviewBoundPOI.Reset();
}

void SPOISettingsTab::RefreshPreview(bool bForceContentReplace)
{
	if (bIsRefreshingPreview)
	{
		return;
	}
	TGuardValue<bool> RefreshGuard(bIsRefreshingPreview, true);


	UPOIBoundCameraComponent* Cam = PreviewBoundCamera.Get();
	if (PreviewMode == EPOISettingsPreviewMode::Camera)
	{
		if (!Cam && SelectedPOIs.Num() == 1)
		{
			Cam = POIBoundCameraEditorLayouts::ResolveBoundCameraForPOI(SelectedPOIs[0].Get());
		}
		if (Cam && PreviewHost.IsValid())
		{
			if (!CameraPreviewPanel.IsValid())
			{
				SAssignNew(CameraPreviewPanel, SPOICameraPreviewPanel);
			}
			CameraPreviewPanel->SetBoundCamera(Cam);
			PreviewBoundCamera = Cam;

			// Size to content: preview frame itself is locked 16:9
			PreviewHost->SetWidthOverride(FOptionalSize());
			PreviewHost->SetHeightOverride(FOptionalSize());
			PreviewHost->SetMinDesiredWidth(320.f);
			PreviewHost->SetHAlign(HAlign_Fill);
			PreviewHost->SetVAlign(VAlign_Top);

			if (!bPreviewContentBound || bForceContentReplace)
			{
				PreviewHost->SetContent(CameraPreviewPanel.ToSharedRef());
				bPreviewContentBound = true;
			}

			PreviewBoundPOI.Reset();
			if (SelectedPOIs.Num() == 1 && SelectedPOIs[0].IsValid())
			{
				LastPreviewSignature = MakeAppearanceSignature(SelectedPOIs[0].Get());
			}
			else
			{
				LastPreviewSignature.Reset();
			}

			if (PreviewHintText.IsValid())
			{
				PreviewHintText->SetText(FText::FromString(TEXT("\u7ed1\u5b9a\u76f8\u673a\u5b9e\u65f6\u9884\u89c8\uff08\u9009\u4e2d\u5173\u8054\u6a21\u578b\u65f6\uff09")));
			}
			UpdateLocateButtonVisibility();
			return;
		}
	}

	// Marker mode: release camera capture / unbind panel (keep panel instance for reuse)
	if (CameraPreviewPanel.IsValid())
	{
		if (UPOIBoundCameraComponent* BoundCam = CameraPreviewPanel->GetBoundCamera())
		{
			BoundCam->ReleaseEditorPreviewCapture();
		}
		CameraPreviewPanel->SetBoundCamera(nullptr);
	}

	APOIActor* POI = nullptr;
	if (SelectedPOIs.Num() == 1)
	{
		POI = SelectedPOIs[0].Get();
	}

	if (!POI)
	{
		if (PreviewHost.IsValid())
		{
			PreviewHost->SetContent(
				SNew(STextBlock)
				.Text(FText::FromString(
					SelectedPOIs.Num() > 1
						? TEXT("\u591a\u9009\u65f6\u4e0d\u9884\u89c8\uff0c\u8bf7\u53ea\u9009\u4e00\u4e2a POI")
						: TEXT("\u9009\u4e2d POI \u540e\u663e\u793a\u9884\u89c8")))
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				.AutoWrapText(true));
		}
		if (PreviewMarker.IsValid())
		{
			if (PreviewHost.IsValid())
			{
				PreviewHost->SetContent(SNullWidget::NullWidget);
			}
			bPreviewContentBound = false;
			PreviewMarker->InvalidateAppearanceSlate();
			PreviewMarker.Reset();
		}
		LastPreviewSignature.Reset();
		PreviewBoundPOI.Reset();
		if (PreviewHintText.IsValid())
		{
			PreviewHintText->SetText(FText::FromString(
				TEXT("\u663e\u793a/\u6587\u5b57\u6539\u52a8\u4f1a\u7acb\u523b\u53cd\u6620\u5728\u6b64\u9884\u89c8")));
		}
		UpdateLocateButtonVisibility();
		return;
	}

	EnsurePreviewWidget();
	if (!PreviewMarker.IsValid() || !PreviewHost.IsValid())
	{
		UpdateLocateButtonVisibility();
		return;
	}

	const bool bPOIChanged = PreviewBoundPOI.Get() != POI;
	const bool bForceRebuild = bPOIChanged || bForceContentReplace;

	PreviewMarker->ApplyAppearance(
		POI->Display.DisplayName,
		POI->ResolveMarkerIconForStatus(POI->Power.PowerStatus),
		POI->Display.MarkerColor,
		POI->Display.IconSize,
		POI->Display.bShowLabel,
		POI->Display.bShowIcon,
		POI->Power.PowerStatus,
		POI->TextStyle,
		bForceRebuild);
	PreviewMarker->SetVisualScale(1.f);

	const FVector2D DrawSize(
		FMath::Max(POI->Display.WidgetDrawSize.X, 48.f),
		FMath::Max(POI->Display.WidgetDrawSize.Y, 48.f));
	PreviewHost->SetWidthOverride(DrawSize.X);
	PreviewHost->SetHeightOverride(DrawSize.Y);
	PreviewHost->SetHAlign(HAlign_Center);
	PreviewHost->SetVAlign(VAlign_Center);

	if (!bPreviewContentBound || bPOIChanged || bForceContentReplace)
	{
		PreviewHost->SetContent(
			SNew(SScaleBox)
			.Stretch(EStretch::Fill)
			[
				PreviewMarker->TakeWidget()
			]);
		bPreviewContentBound = true;
	}

	PreviewBoundPOI = POI;
	LastPreviewSignature = MakeAppearanceSignature(POI);

	if (PreviewHintText.IsValid())
	{
		const FString Sub = POI->TextStyle.bShowSubtitle
			? POI->TextStyle.Subtitle.ToString()
			: FString(TEXT("\u65e0\u526f\u6807\u9898"));
		PreviewHintText->SetText(FText::FromString(
			FString::Printf(
				TEXT("\u9884\u89c8\uff1a%s | %s\uff08%s\uff09"),
				*POI->Display.DisplayName.ToString(),
				*Sub,
				*POI->GetActorLabel())));
	}
	UpdateLocateButtonVisibility();
}

void SPOISettingsTab::RefreshFromEditorSelection()
{
	UPOIBoundCameraComponent* BoundCam = nullptr;
	GatherSelectionContext(SelectedPOIs, BoundCam, PreviewMode);
	PreviewBoundCamera = BoundCam;

	TArray<UObject*> SelectedObjects;
	SelectedObjects.Reserve(SelectedPOIs.Num());
	for (const TWeakObjectPtr<APOIActor>& WeakPOI : SelectedPOIs)
	{
		if (APOIActor* POI = WeakPOI.Get())
		{
			SelectedObjects.Add(POI);
		}
	}

	if (DetailsView.IsValid())
	{
		DetailsView->SetObjects(SelectedObjects);
	}

	if (HintText.IsValid())
	{
		if (PreviewMode == EPOISettingsPreviewMode::Camera && BoundCam)
		{
			const FString CamName = BoundCam->GetOwner() ? BoundCam->GetOwner()->GetActorLabel() : BoundCam->GetName();
			HintText->SetText(FText::FromString(FString::Printf(TEXT("\u7ed1\u5b9a\u76f8\u673a\uff1a%s"), *CamName)));
		}
		else if (SelectedPOIs.Num() == 0)
		{
			HintText->SetText(FText::FromString(TEXT("\u8bf7\u9009\u4e2d\u573a\u666f\u4e2d\u7684 POI / BP_POI")));
		}
		else if (SelectedPOIs.Num() == 1)
		{
			APOIActor* POI = SelectedPOIs[0].Get();
			const FString Label = POI ? POI->GetActorLabel() : TEXT("POI");
			HintText->SetText(FText::FromString(FString::Printf(TEXT("\u6b63\u5728\u7f16\u8f91\uff1a%s"), *Label)));
		}
		else
		{
			HintText->SetText(FText::FromString(
				FString::Printf(TEXT("\u6b63\u5728\u7f16\u8f91 %d \u4e2a POI"), SelectedPOIs.Num())));
		}
	}

	LastPreviewSignature.Reset();
	RefreshPreview(true);
	UpdateLocateButtonVisibility();
}

void SPOISettingsTab::UpdateLocateButtonVisibility()
{
	const bool bShow =
		SelectedPOIs.Num() == 1
		&& SelectedPOIs[0].IsValid()
		&& POIBoundCameraEditorLayouts::IsVideoMarkerCategory(SelectedPOIs[0]->MarkerCategory);

	if (LocateButtonHost.IsValid())
	{
		LocateButtonHost->SetVisibility(bShow ? EVisibility::Visible : EVisibility::Collapsed);
	}

	if (LocateButton.IsValid())
	{
		const bool bEnabled = bShow && IsValid(SelectedPOIs[0]->GetAssociatedModel());
		LocateButton->SetEnabled(bEnabled);
	}
}

FReply SPOISettingsTab::OnLocateAssociatedModelClicked()
{
	if (SelectedPOIs.Num() == 1)
	{
		POIBoundCameraEditorLayouts::SelectAndLocateAssociatedModel(SelectedPOIs[0].Get());
	}
	return FReply::Handled();
}

