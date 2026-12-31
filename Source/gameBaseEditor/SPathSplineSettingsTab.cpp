#include "SPathSplineSettingsTab.h"

#include "PathFollowerComponent.h"
#include "PathSplineActor.h"
#include "Components/SplineComponent.h"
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
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "GameFramework/Actor.h"

namespace PathSplineSettingsTabInternal
{
	class FPathSplinePanelLayout final : public IDetailCustomization
	{
	public:
		static TSharedRef<IDetailCustomization> MakeInstance()
		{
			return MakeShared<FPathSplinePanelLayout>();
		}

		virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override
		{
			// 隐藏 Actor 杂项；保留引擎 USplineComponent 的 Spline/Editor 分类供本 Tab 编辑
			static const FName HideCats[] = {
				TEXT("Transform"), TEXT("Rendering"), TEXT("Replication"), TEXT("Collision"),
				TEXT("Physics"), TEXT("Networking"), TEXT("Input"), TEXT("Actor"), TEXT("Tick"),
				TEXT("ComponentTick"), TEXT("ComponentReplication"), TEXT("Tags"), TEXT("Activation"),
				TEXT("Cooking"), TEXT("AssetUserData"), TEXT("Object"), TEXT("Sockets"),
				TEXT("HLOD"), TEXT("LOD"), TEXT("Navigation"), TEXT("Path Tracing"), TEXT("PathTracing"),
				TEXT("Baking"), TEXT("Variable"), TEXT("Variables"), TEXT("Materials"),
				TEXT("TextureStreaming"), TEXT("RayTracing"), TEXT("Lighting"), TEXT("Mobile"),
				TEXT("Selected Points"), // 点编辑仍在视口里做，避免面板过长
			};
			for (const FName& Cat : HideCats)
			{
				DetailBuilder.HideCategory(Cat);
			}

			auto AddCat = [&](const TCHAR* Key, const FString& Title) -> IDetailCategoryBuilder&
			{
				return DetailBuilder.EditCategory(Key, FText::FromString(Title), ECategoryPriority::Important);
			};

			IDetailCategoryBuilder& PathCat = AddCat(TEXT("SplineComponent"), TEXT("样条线设置 / SplineComponent"));
			PathCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, Spline)));
			PathCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, PathId)));
			PathCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, bClosedLoop)));
			PathCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, ReparamStepsPerSegment)));
			PathCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, bStationaryEndpoints)));
			PathCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, DefaultPointType)));
			PathCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, Duration)));
			PathCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, bVisibleInGame)));
			PathCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, EditorAddPointSpacing)));

			IDetailCategoryBuilder& StyleCat = AddCat(TEXT("PathStyle"), TEXT("样式设置（管道/环带/箭头）"));
			StyleCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, VisualStyle)));
			StyleCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, FlowMaterialPreset)));
			StyleCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, TubeColor)));
			StyleCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, TubeMesh)));
			StyleCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, TubeMaterial)));
			StyleCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, TubeRadiusCm)));
			StyleCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, RibbonWidthCm)));
			StyleCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, RibbonThicknessCm)));
			StyleCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, TubeSegmentLengthCm)));
			StyleCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, bShowFlowArrows)));
			StyleCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, FlowArrowCount)));
			StyleCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, FlowArrowSizeCm)));
			StyleCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, FlowArrowThickness)));
			StyleCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, FlowSpeed)));
			StyleCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, RuntimeDebugThickness)));
			StyleCat.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(APathSplineActor, RuntimeDebugColor)));

			DetailBuilder.EditCategory(TEXT("Spline"), FText::FromString(TEXT("引擎样条 / Engine Spline")), ECategoryPriority::Important);
			DetailBuilder.EditCategory(TEXT("Editor"), FText::FromString(TEXT("编辑器 / Editor")), ECategoryPriority::Default);
		}
	};
}

void SPathSplineSettingsTab::Construct(const FArguments& InArgs)
{
	FPropertyEditorModule& PropModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");

	auto MakeArgs = []()
	{
		FDetailsViewArgs Args;
		Args.bAllowSearch = true;
		Args.bHideSelectionTip = true;
		Args.bLockable = false;
		Args.NameAreaSettings = FDetailsViewArgs::ObjectsUseNameArea;
		Args.bShowOptions = false;
		Args.bShowPropertyMatrixButton = false;
		Args.bShowScrollBar = true;
#if ENGINE_MAJOR_VERSION >= 5
		Args.bShowObjectLabel = false;
#endif
		return Args;
	};

	SplineDetailsView = PropModule.CreateDetailView(MakeArgs());
	SplineDetailsView->SetIsPropertyVisibleDelegate(
		FIsPropertyVisible::CreateStatic(&SPathSplineSettingsTab::IsPathSplineSettingsProperty));
	SplineDetailsView->SetGenericLayoutDetailsDelegate(
		FOnGetDetailCustomizationInstance::CreateStatic(
			&PathSplineSettingsTabInternal::FPathSplinePanelLayout::MakeInstance));
	SplineDetailsView->OnFinishedChangingProperties().AddSP(
		this, &SPathSplineSettingsTab::HandleSplinePropsChanged);

	FollowerDetailsView = PropModule.CreateDetailView(MakeArgs());
	FollowerDetailsView->SetIsPropertyVisibleDelegate(
		FIsPropertyVisible::CreateStatic(&SPathSplineSettingsTab::IsPathFollowerSettingsProperty));
	// 与主细节面板共用 FPathFollowerComponentDetails（RegisterCustomClassLayout），避免 Agent 双重展示
	FollowerDetailsView->OnFinishedChangingProperties().AddSP(
		this, &SPathSplineSettingsTab::HandleFollowerPropsChanged);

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
			.Padding(4.f, 0.f, 4.f, 6.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(SButton)
					.Text(FText::FromString(TEXT("样条线设置")))
					.OnClicked(this, &SPathSplineSettingsTab::OnSubTabSpline)
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SButton)
					.Text(FText::FromString(TEXT("Path Follower")))
					.OnClicked(this, &SPathSplineSettingsTab::OnSubTabFollower)
				]
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(4.f, 0.f, 4.f, 6.f)
			[
				SNew(SButton)
				.Text(FText::FromString(TEXT("Add PathFollowerComponent to selected Actor")))
				.OnClicked(this, &SPathSplineSettingsTab::OnAddFollowerClicked)
			]
			+ SVerticalBox::Slot()
			.FillHeight(1.f)
			[
				SAssignNew(SubTabSwitcher, SWidgetSwitcher)
				+ SWidgetSwitcher::Slot()
				[
					SplineDetailsView.ToSharedRef()
				]
				+ SWidgetSwitcher::Slot()
				[
					FollowerDetailsView.ToSharedRef()
				]
			]
		]
	];

	if (GEditor)
	{
		SelectionChangedHandle = USelection::SelectionChangedEvent.AddSP(
			this, &SPathSplineSettingsTab::HandleEditorSelectionChanged);
		SelectObjectHandle = USelection::SelectObjectEvent.AddSP(
			this, &SPathSplineSettingsTab::HandleEditorSelectionChanged);
	}
	if (FModuleManager::Get().IsModuleLoaded(TEXT("LevelEditor")))
	{
		FLevelEditorModule& LevelEditor = FModuleManager::GetModuleChecked<FLevelEditorModule>(TEXT("LevelEditor"));
		LevelActorSelectionHandle = LevelEditor.OnActorSelectionChanged().AddSP(
			this, &SPathSplineSettingsTab::HandleLevelActorSelectionChanged);
	}

	SetCanTick(true);
	SetSubTabIndex(0);
	RefreshFromEditorSelection();
}

SPathSplineSettingsTab::~SPathSplineSettingsTab()
{
	if (SelectionChangedHandle.IsValid())
	{
		USelection::SelectionChangedEvent.Remove(SelectionChangedHandle);
	}
	if (SelectObjectHandle.IsValid())
	{
		USelection::SelectObjectEvent.Remove(SelectObjectHandle);
	}
	if (LevelActorSelectionHandle.IsValid() && FModuleManager::Get().IsModuleLoaded(TEXT("LevelEditor")))
	{
		FLevelEditorModule& LevelEditor = FModuleManager::GetModuleChecked<FLevelEditorModule>(TEXT("LevelEditor"));
		LevelEditor.OnActorSelectionChanged().Remove(LevelActorSelectionHandle);
	}
}

void SPathSplineSettingsTab::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (bPendingSelectionRefresh)
	{
		bPendingSelectionRefresh = false;
		RefreshFromEditorSelection();
	}
}

void SPathSplineSettingsTab::SetSubTabIndex(int32 Index)
{
	ActiveSubTab = Index;
	if (SubTabSwitcher.IsValid())
	{
		SubTabSwitcher->SetActiveWidgetIndex(Index);
	}
}

FReply SPathSplineSettingsTab::OnSubTabSpline()
{
	SetSubTabIndex(0);
	RefreshFromEditorSelection();
	return FReply::Handled();
}

FReply SPathSplineSettingsTab::OnSubTabFollower()
{
	SetSubTabIndex(1);
	RefreshFromEditorSelection();
	return FReply::Handled();
}

bool SPathSplineSettingsTab::IsPathSplineSettingsProperty(const FPropertyAndParent& PropertyAndParent)
{
	auto IsAllowedOwner = [](const UStruct* Owner) -> bool
	{
		return Owner
			&& (Owner->IsChildOf(APathSplineActor::StaticClass())
				|| Owner->IsChildOf(USplineComponent::StaticClass()));
	};

	if (IsAllowedOwner(PropertyAndParent.Property.GetOwnerStruct()))
	{
		return true;
	}

	// 嵌套在 Spline 组件下的属性（引擎样条原生项）
	for (const FProperty* ParentProp : PropertyAndParent.ParentProperties)
	{
		if (!ParentProp)
		{
			continue;
		}
		if (ParentProp->GetFName() == GET_MEMBER_NAME_CHECKED(APathSplineActor, Spline))
		{
			return true;
		}
		if (IsAllowedOwner(ParentProp->GetOwnerStruct()))
		{
			return true;
		}
	}
	return false;
}

bool SPathSplineSettingsTab::IsPathFollowerSettingsProperty(const FPropertyAndParent& PropertyAndParent)
{
	if (const UStruct* Owner = PropertyAndParent.Property.GetOwnerStruct())
	{
		if (Owner->IsChildOf(UPathFollowerComponent::StaticClass()))
		{
			return true;
		}
	}
	for (const FProperty* ParentProp : PropertyAndParent.ParentProperties)
	{
		if (ParentProp)
		{
			if (const UStruct* Owner = ParentProp->GetOwnerStruct())
			{
				if (Owner->IsChildOf(UPathFollowerComponent::StaticClass()))
				{
					return true;
				}
			}
		}
	}
	return false;
}

void SPathSplineSettingsTab::HandleEditorSelectionChanged(UObject*)
{
	RequestSelectionRefresh();
}

void SPathSplineSettingsTab::HandleLevelActorSelectionChanged(const TArray<UObject*>&, bool)
{
	RequestSelectionRefresh();
}

void SPathSplineSettingsTab::RequestSelectionRefresh()
{
	bPendingSelectionRefresh = true;
}

void SPathSplineSettingsTab::GatherSelectedPathSplines(TArray<TWeakObjectPtr<APathSplineActor>>& OutActors)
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
			if (APathSplineActor* Path = Cast<APathSplineActor>(*It))
			{
				OutActors.Add(Path);
			}
		}
	}
}

void SPathSplineSettingsTab::GatherSelectedFollowers(TArray<TWeakObjectPtr<UPathFollowerComponent>>& OutComps)
{
	OutComps.Reset();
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
				if (UPathFollowerComponent* Comp = Actor->FindComponentByClass<UPathFollowerComponent>())
				{
					OutComps.Add(Comp);
				}
			}
		}
	}
}

FReply SPathSplineSettingsTab::OnAddFollowerClicked()
{
	if (!GEditor)
	{
		return FReply::Handled();
	}

	const FScopedTransaction Transaction(FText::FromString(TEXT("Add PathFollowerComponent")));
	int32 Added = 0;

	TArray<APathSplineActor*> SelectedPaths;
	TArray<AActor*> SelectedNonPathActors;

	if (USelection* Selection = GEditor->GetSelectedActors())
	{
		for (FSelectionIterator It(*Selection); It; ++It)
		{
			AActor* Actor = Cast<AActor>(*It);
			if (!Actor)
			{
				continue;
			}
			if (APathSplineActor* AsPath = Cast<APathSplineActor>(Actor))
			{
				SelectedPaths.Add(AsPath);
			}
			else
			{
				SelectedNonPathActors.Add(Actor);
			}
		}
	}

	AActor* FirstBoundAgent = SelectedNonPathActors.Num() > 0 ? SelectedNonPathActors[0] : nullptr;

	auto AddFollowerToActor = [&](AActor* Target, APathSplineActor* BoundPath, AActor* BoundAgentActor) -> bool
	{
		if (!Target || Target->FindComponentByClass<UPathFollowerComponent>())
		{
			return false;
		}

		Target->Modify();
		UPathFollowerComponent* Comp = NewObject<UPathFollowerComponent>(
			Target, UPathFollowerComponent::StaticClass(), TEXT("PathFollowerComponent"), RF_Transactional);
		if (!Comp)
		{
			return false;
		}

		Target->AddInstanceComponent(Comp);
		Comp->OnComponentCreated();
		Comp->RegisterComponent();

		if (BoundPath)
		{
			Comp->PathSpline = BoundPath;
		}
		if (BoundAgentActor)
		{
			Comp->BoundAgent = BoundAgentActor;
		}

		Comp->PlaceAgentAtConfiguredStart();
		Target->MarkPackageDirty();
		return true;
	};

	if (SelectedPaths.Num() > 0)
	{
		for (APathSplineActor* Path : SelectedPaths)
		{
			if (AddFollowerToActor(Path, Path, FirstBoundAgent))
			{
				++Added;
			}
		}
	}
	else
	{
		for (AActor* Actor : SelectedNonPathActors)
		{
			if (AddFollowerToActor(Actor, nullptr, Actor))
			{
				++Added;
			}
		}
	}

	SetSubTabIndex(1);
	RefreshFromEditorSelection();
	if (HintText.IsValid())
	{
		HintText->SetText(FText::FromString(FString::Printf(TEXT("Added PathFollowerComponent to %d Actor(s)."), Added)));
	}
	return FReply::Handled();
}

void SPathSplineSettingsTab::RefreshFromEditorSelection()
{
	GatherSelectedPathSplines(SelectedPathSplines);
	GatherSelectedFollowers(SelectedFollowers);

	TArray<UObject*> SplineObjs;
	for (const TWeakObjectPtr<APathSplineActor>& Weak : SelectedPathSplines)
	{
		if (APathSplineActor* Path = Weak.Get())
		{
			SplineObjs.Add(Path);
		}
	}
	TArray<UObject*> FollowerObjs;
	for (const TWeakObjectPtr<UPathFollowerComponent>& Weak : SelectedFollowers)
	{
		if (UPathFollowerComponent* Comp = Weak.Get())
		{
			FollowerObjs.Add(Comp);
		}
	}

	if (SplineDetailsView.IsValid())
	{
		SplineDetailsView->SetObjects(SplineObjs);
		SplineDetailsView->ForceRefresh();
	}
	if (FollowerDetailsView.IsValid())
	{
		FollowerDetailsView->SetObjects(FollowerObjs);
		FollowerDetailsView->ForceRefresh();
	}

	// 选中带 PathFollower 的样条或仅有 Follower 时，自动切到 Path Follower 子页
	if (FollowerObjs.Num() > 0 && (SplineObjs.Num() == 0 || FollowerObjs.Num() >= SplineObjs.Num()))
	{
		if (ActiveSubTab != 1)
		{
			SetSubTabIndex(1);
		}
	}
	else if (SplineObjs.Num() > 0 && FollowerObjs.Num() == 0 && ActiveSubTab != 0)
	{
		SetSubTabIndex(0);
	}

	if (!HintText.IsValid())
	{
		return;
	}

	if (ActiveSubTab == 0)
	{
		if (SplineObjs.Num() == 0)
		{
			HintText->SetText(FText::FromString(TEXT("样条线：选中 BP_PathSpline。样式可选「管道 / 平面环形」，箭头沿无人机飞行方向流动。")));
		}
		else
		{
			const APathSplineActor* Path = Cast<APathSplineActor>(SplineObjs[0]);
			HintText->SetText(FText::FromString(FString::Printf(
				TEXT("样条线 / SplineComponent：%s | PathId=%s"),
				Path ? *Path->GetActorLabel() : TEXT("?"),
				Path && !Path->PathId.IsNone() ? *Path->PathId.ToString() : TEXT("(empty)"))));
		}
	}
	else
	{
		if (FollowerObjs.Num() == 0)
		{
			HintText->SetText(FText::FromString(TEXT(
				"选中 BP_PathSpline 后点 Add；在「绑定模型」里选无人机/机器人等，模型会放到样条起点。")));
		}
		else
		{
			HintText->SetText(FText::FromString(
				FString::Printf(TEXT("样条线 / PathFollowerComponent：已选中 %d 个组件。"), FollowerObjs.Num())));
		}
	}
}

void SPathSplineSettingsTab::HandleSplinePropsChanged(const FPropertyChangedEvent&)
{
	for (const TWeakObjectPtr<APathSplineActor>& Weak : SelectedPathSplines)
	{
		if (APathSplineActor* Path = Weak.Get())
		{
			Path->ApplySplineSettings();
		}
	}
	RefreshFromEditorSelection();
}

void SPathSplineSettingsTab::HandleFollowerPropsChanged(const FPropertyChangedEvent&)
{
	for (const TWeakObjectPtr<UPathFollowerComponent>& Weak : SelectedFollowers)
	{
		if (UPathFollowerComponent* Comp = Weak.Get())
		{
			Comp->PlaceAgentAtConfiguredStart();
		}
	}
	RefreshFromEditorSelection();
}
