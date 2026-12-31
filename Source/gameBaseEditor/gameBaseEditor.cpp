#include "gameBaseEditor.h"

#include "SPOISettingsTab.h"
#include "SUDTSettingsTab.h"
#include "SPathSplineSettingsTab.h"
#include "PathVisionMaterialFactory.h"
#include "SelectionOutlineMaterialFactory.h"
#include "LevelEditor.h"
#include "Framework/Docking/LayoutExtender.h"
#include "Framework/Docking/TabManager.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"
#include "Widgets/Docking/SDockTab.h"
#include "Styling/AppStyle.h"
#include "ILiveCodingModule.h"
#include "PathFollowerComponentDetails.h"
#include "PathFollowerComponent.h"
#include "PropertyEditorModule.h"
#include "Modules/ModuleManager.h"

#define LOCTEXT_NAMESPACE "gameBaseEditor"

namespace
{
	/** PathSplineActor / PathFollower 经 Live Coding 重实例化后，PIE 会 Fatal: Cast Default__Object to Actor */
	void ForceDisableLiveCoding()
	{
		// LiveCodingSettings.h 在引擎 Private 下，不可 #include；配置侧已在 DefaultEditor.ini 关闭。
		if (ILiveCodingModule* LiveCoding = FModuleManager::LoadModulePtr<ILiveCodingModule>(LIVE_CODING_MODULE_NAME))
		{
			LiveCoding->EnableByDefault(false);
			if (LiveCoding->IsEnabledForSession())
			{
				LiveCoding->EnableForSession(false);
			}
		}

		UE_LOG(LogTemp, Warning,
			TEXT("[gameBase] Live Coding is forced OFF. After C++ changes: close editor → full build → reopen. Do NOT Ctrl+Alt+F11."));
	}
}

static const FName POISettingsTabName(TEXT("gameBasePOISettings"));
static const FName UDTSettingsTabName(TEXT("gameBaseUDTSettings"));
static const FName PathSplineSettingsTabName(TEXT("gameBasePathSplineSettings"));

void FgameBaseEditorModule::StartupModule()
{
	ForceDisableLiveCoding();

	EnsurePathVisionPostProcessMaterials();
	EnsureSelectionOutlinePostProcessMaterial();

	FLevelEditorModule& LevelEditorModule = FModuleManager::LoadModuleChecked<FLevelEditorModule>("LevelEditor");

	TabManagerChangedHandle = LevelEditorModule.OnTabManagerChanged().AddRaw(
		this, &FgameBaseEditorModule::HandleTabManagerChanged);

	LayoutExtenderHandle = LevelEditorModule.OnRegisterLayoutExtensions().AddRaw(
		this, &FgameBaseEditorModule::RegisterLayoutExtensions);

	HandleTabManagerChanged();
	RegisterPropertyEditorCustomizations();
}

void FgameBaseEditorModule::ShutdownModule()
{
	UnregisterPropertyEditorCustomizations();

	if (FModuleManager::Get().IsModuleLoaded("LevelEditor"))
	{
		FLevelEditorModule& LevelEditorModule = FModuleManager::GetModuleChecked<FLevelEditorModule>("LevelEditor");
		LevelEditorModule.OnTabManagerChanged().Remove(TabManagerChangedHandle);
		LevelEditorModule.OnRegisterLayoutExtensions().Remove(LayoutExtenderHandle);
	}

	UnregisterTabSpawner();
}

void FgameBaseEditorModule::RegisterPropertyEditorCustomizations()
{
	FPropertyEditorModule& PropModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
	PathFollowerDetailsLayoutName = UPathFollowerComponent::StaticClass()->GetFName();
	PropModule.RegisterCustomClassLayout(
		PathFollowerDetailsLayoutName,
		FOnGetDetailCustomizationInstance::CreateStatic(&FPathFollowerComponentDetails::MakeInstance));
	PropModule.NotifyCustomizationModuleChanged();
}

void FgameBaseEditorModule::UnregisterPropertyEditorCustomizations()
{
	if (!PathFollowerDetailsLayoutName.IsNone() && FModuleManager::Get().IsModuleLoaded("PropertyEditor"))
	{
		FPropertyEditorModule& PropModule = FModuleManager::GetModuleChecked<FPropertyEditorModule>("PropertyEditor");
		PropModule.UnregisterCustomClassLayout(PathFollowerDetailsLayoutName);
		PropModule.NotifyCustomizationModuleChanged();
		PathFollowerDetailsLayoutName = NAME_None;
	}
}

void FgameBaseEditorModule::HandleTabManagerChanged()
{
	RegisterTabSpawner();
}

void FgameBaseEditorModule::RegisterTabSpawner()
{
	FLevelEditorModule& LevelEditorModule = FModuleManager::LoadModuleChecked<FLevelEditorModule>("LevelEditor");
	const TSharedPtr<FTabManager> TabManager = LevelEditorModule.GetLevelEditorTabManager();
	if (!TabManager.IsValid())
	{
		return;
	}

	UnregisterTabSpawner();

	TabManager->RegisterTabSpawner(
			POISettingsTabName,
			FOnSpawnTab::CreateRaw(this, &FgameBaseEditorModule::SpawnPOISettingsTab))
		.SetDisplayName(LOCTEXT("POISettingsTabTitle", "POI设置"))
		.SetTooltipText(LOCTEXT("POISettingsTabTooltip", "编辑选中兴趣点的 POI设置"))
		.SetGroup(WorkspaceMenu::GetMenuStructure().GetLevelEditorDetailsCategory())
		.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.Details"));

	TabManager->RegisterTabSpawner(
			UDTSettingsTabName,
			FOnSpawnTab::CreateRaw(this, &FgameBaseEditorModule::SpawnUDTSettingsTab))
		.SetDisplayName(LOCTEXT("UDTSettingsTabTitle", "业务设置"))
		.SetTooltipText(LOCTEXT("UDTSettingsTabTooltip", "编辑 UDT 业务实体（飞向/选中/高亮/书签），不影响 POI设置"))
		.SetGroup(WorkspaceMenu::GetMenuStructure().GetLevelEditorDetailsCategory())
		.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.Details"));

	TabManager->RegisterTabSpawner(
			PathSplineSettingsTabName,
			FOnSpawnTab::CreateRaw(this, &FgameBaseEditorModule::SpawnPathSplineSettingsTab))
		.SetDisplayName(LOCTEXT("PathSplineSettingsTabTitle", "样条线"))
		.SetTooltipText(LOCTEXT("PathSplineSettingsTabTooltip", "样条线：SplineComponent / PathFollowerComponent"))
		.SetGroup(WorkspaceMenu::GetMenuStructure().GetLevelEditorDetailsCategory())
		.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.Details"));
}

void FgameBaseEditorModule::UnregisterTabSpawner()
{
	if (!FModuleManager::Get().IsModuleLoaded("LevelEditor"))
	{
		return;
	}

	FLevelEditorModule& LevelEditorModule = FModuleManager::GetModuleChecked<FLevelEditorModule>("LevelEditor");
	const TSharedPtr<FTabManager> TabManager = LevelEditorModule.GetLevelEditorTabManager();
	if (!TabManager.IsValid())
	{
		return;
	}
	if (TabManager->HasTabSpawner(POISettingsTabName))
	{
		TabManager->UnregisterTabSpawner(POISettingsTabName);
	}
	if (TabManager->HasTabSpawner(UDTSettingsTabName))
	{
		TabManager->UnregisterTabSpawner(UDTSettingsTabName);
	}
	if (TabManager->HasTabSpawner(PathSplineSettingsTabName))
	{
		TabManager->UnregisterTabSpawner(PathSplineSettingsTabName);
	}
}

void FgameBaseEditorModule::RegisterLayoutExtensions(FLayoutExtender& Extender)
{
	Extender.ExtendLayout(
		LevelEditorTabIds::LevelEditorSelectionDetails,
		ELayoutExtensionPosition::After,
		FTabManager::FTab(POISettingsTabName, ETabState::OpenedTab));
	Extender.ExtendLayout(
		POISettingsTabName,
		ELayoutExtensionPosition::After,
		FTabManager::FTab(UDTSettingsTabName, ETabState::OpenedTab));
	Extender.ExtendLayout(
		UDTSettingsTabName,
		ELayoutExtensionPosition::After,
		FTabManager::FTab(PathSplineSettingsTabName, ETabState::OpenedTab));
}

TSharedRef<SDockTab> FgameBaseEditorModule::SpawnPOISettingsTab(const FSpawnTabArgs& Args)
{
	return SNew(SDockTab)
		.TabRole(ETabRole::PanelTab)
		.Label(LOCTEXT("POISettingsTabLabel", "POI设置"))
		[
			SNew(SPOISettingsTab)
		];
}

TSharedRef<SDockTab> FgameBaseEditorModule::SpawnUDTSettingsTab(const FSpawnTabArgs& Args)
{
	return SNew(SDockTab)
		.TabRole(ETabRole::PanelTab)
		.Label(LOCTEXT("UDTSettingsTabLabel", "业务设置"))
		[
			SNew(SUDTSettingsTab)
		];
}

TSharedRef<SDockTab> FgameBaseEditorModule::SpawnPathSplineSettingsTab(const FSpawnTabArgs& Args)
{
	return SNew(SDockTab)
		.TabRole(ETabRole::PanelTab)
		.Label(LOCTEXT("PathSplineSettingsTabLabel", "样条线"))
		[
			SNew(SPathSplineSettingsTab)
		];
}

IMPLEMENT_MODULE(FgameBaseEditorModule, gameBaseEditor)

#undef LOCTEXT_NAMESPACE