#include "CesiumBuildingGeneratorEditor.h"
#include "CBGBuildingGeneratorCommands.h"
#include "CBGBuildingGeneratorInputProcessor.h"
#include "CBGBuildingGeneratorStyle.h"
#include "CBGSplitCatalog.h"
#include "CBGTilesetScanner.h"
#include "SCBGBuildingGeneratorPanel.h"
#include "Containers/Ticker.h"
#include "CoreGlobals.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/IConsoleManager.h"
#include "ILevelEditor.h"
#include "LevelEditor.h"
#include "LevelEditorMenuContext.h"
#include "SLevelViewport.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

DEFINE_LOG_CATEGORY_STATIC(LogCesiumBuildingGenerator, Log, All);

#define LOCTEXT_NAMESPACE "FCesiumBuildingGeneratorEditorModule"

const FName FCesiumBuildingGeneratorEditorModule::BuildingGeneratorTabName(TEXT("CesiumBuildingGeneratorTab"));

namespace
{
	void LogPhase2Report(const FCBGTilesetScanReport& Report)
	{
		UE_LOG(LogCesiumBuildingGenerator, Display,
			TEXT("[Phase2] status=%d tilesets=%d tiles=%d prims=%d feat=%lld tables=%d props=%d idUnique=%s"),
			static_cast<int32>(Report.Status),
			Report.TilesetCount,
			Report.LoadedTileCount,
			Report.PrimitiveComponentCount,
			Report.TotalFeatureIdsReported,
			Report.PropertyTableCount,
			Report.PropertyCount,
			Report.bBuildingIdChecked
				? (Report.bBuildingIdsUnique ? TEXT("YES") : TEXT("NO"))
				: TEXT("N/A"));

		for (const FCBGChecklistItem& Item : Report.Checklist)
		{
			UE_LOG(LogCesiumBuildingGenerator, Display,
				TEXT("[Phase2] %s %s - %s"),
				Item.bPending ? TEXT("...") : (Item.bPassed ? TEXT("[OK]") : TEXT("[FAIL]")),
				*Item.Label,
				*Item.Detail);
		}

		for (const FString& Line : Report.LogLines)
		{
			UE_LOG(LogCesiumBuildingGenerator, Display, TEXT("%s"), *Line);
		}
	}

	void RunPhase2ScanNow()
	{
		if (!GEditor)
		{
			return;
		}
		UWorld* World = GEditor->GetEditorWorldContext().World();
		const FCBGTilesetScanReport Report = FCBGTilesetScanner::ScanWorld(World, nullptr);
		LogPhase2Report(Report);
	}
}

static FAutoConsoleCommand CBGPhase2ScanCommand(
	TEXT("CBG.Phase2.Scan"),
	TEXT("Scan loaded Cesium tiles for Phase 2 validation. Usage: CBG.Phase2.Scan [delaySeconds] [quit]"),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		float DelaySeconds = 0.0f;
		bool bQuitAfterScan = false;
		if (Args.Num() > 0)
		{
			DelaySeconds = FCString::Atof(*Args[0]);
		}
		for (int32 Index = 1; Index < Args.Num(); ++Index)
		{
			if (Args[Index].Equals(TEXT("quit"), ESearchCase::IgnoreCase))
			{
				bQuitAfterScan = true;
			}
		}

		auto RunAndMaybeQuit = [bQuitAfterScan]()
		{
			RunPhase2ScanNow();
			if (bQuitAfterScan && GEngine)
			{
				GEngine->Exec(nullptr, TEXT("QUIT_EDITOR"));
			}
		};

		if (DelaySeconds <= 0.0f)
		{
			RunAndMaybeQuit();
			return;
		}

		FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateLambda([RunAndMaybeQuit](float) mutable
			{
				RunAndMaybeQuit();
				return false;
			}),
			DelaySeconds);
	}));


void FCesiumBuildingGeneratorEditorModule::StartupModule()
{
	FCBGBuildingGeneratorStyle::Initialize();
	FCBGBuildingGeneratorCommands::Register();

	RegisterNomadTab();
	StartupCallbackHandle = UToolMenus::RegisterStartupCallback(
		FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FCesiumBuildingGeneratorEditorModule::RegisterMenus));

	InputProcessor = MakeShared<FCBGBuildingGeneratorInputProcessor>(this);
	if (FSlateApplication::IsInitialized())
	{
		// Priority 0 — same as CesiumVegetation Shift+3, so chord is caught early.
		FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor, 0);
	}

	BindCommands();
}

void FCesiumBuildingGeneratorEditorModule::ShutdownModule()
{
	// Same guard as CesiumVegetationEditor: LevelEditor tab spawners are already
	// unregistered when editor modules unload. Restoring sidebars here would
	// dereference an invalid TSharedPtr in Slate (SharedPointer.h:1128).
	if (!IsEngineExitRequested() && FSlateApplication::IsInitialized()
		&& FModuleManager::Get().IsModuleLoaded("LevelEditor"))
	{
		HideBuildingGeneratorChrome();
	}
	else
	{
		SidebarsHiddenByChrome.Reset();
		bChromeVisible = false;
		UE_LOG(LogCesiumBuildingGenerator, Log,
			TEXT("[Shutdown] Skipped Slate sidebar teardown (engine exit / LevelEditor unloading)."));
	}

	if (FSlateApplication::IsInitialized() && InputProcessor.IsValid())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
	}
	InputProcessor.Reset();

	UnregisterMenus();
	UnregisterNomadTab();

	FCBGBuildingGeneratorCommands::Unregister();
	FCBGBuildingGeneratorStyle::Shutdown();
}

void FCesiumBuildingGeneratorEditorModule::NotifyUser(const FText& Text, bool bSuccess) const
{
	// FSlateNotificationManager / GEditor may already be gone during exit.
	if (IsEngineExitRequested() || !FSlateApplication::IsInitialized())
	{
		UE_LOG(LogCesiumBuildingGenerator, Log, TEXT("%s"), *Text.ToString());
		return;
	}

	FNotificationInfo Info(Text);
	Info.ExpireDuration = 3.5f;
	Info.bUseLargeFont = false;
	Info.Image = FAppStyle::GetBrush(bSuccess ? "Icons.SuccessWithColor" : "Icons.WarningWithColor");
	FSlateNotificationManager::Get().AddNotification(Info);

	UE_LOG(LogCesiumBuildingGenerator, Log, TEXT("%s"), *Text.ToString());
	if (GEditor)
	{
		GEditor->AddOnScreenDebugMessage(
			99123401,
			4.0f,
			bSuccess ? FColor::Cyan : FColor::Orange,
			Text.ToString());
	}
}

void FCesiumBuildingGeneratorEditorModule::RegisterNomadTab()
{
	FGlobalTabmanager::Get()->RegisterNomadTabSpawner(
		BuildingGeneratorTabName,
		FOnSpawnTab::CreateRaw(this, &FCesiumBuildingGeneratorEditorModule::SpawnBuildingGeneratorTab))
		.SetDisplayName(LOCTEXT("TabTitle", "建筑立面生成器"))
		.SetTooltipText(LOCTEXT("TabTip", "Building Facade Studio — Shift+4 视口 Overlay（Phase 1 假数据）"))
		.SetGroup(WorkspaceMenu::GetMenuStructure().GetLevelEditorCategory())
		.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.PlaceActors"));
}

void FCesiumBuildingGeneratorEditorModule::UnregisterNomadTab()
{
	FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(BuildingGeneratorTabName);
}

TSharedRef<SDockTab> FCesiumBuildingGeneratorEditorModule::SpawnBuildingGeneratorTab(const FSpawnTabArgs& Args)
{
	// Fallback Nomad instance — overlay chrome cannot be reparented into a tab.
	TSharedRef<SCBGBuildingGeneratorPanel> Panel = SNew(SCBGBuildingGeneratorPanel);
	PanelWeak = Panel;

	return SNew(SDockTab)
		.TabRole(ETabRole::NomadTab)
		.Label(LOCTEXT("TabLabel", "建筑立面生成器"))
		[
			Panel
		];
}

void FCesiumBuildingGeneratorEditorModule::OpenBuildingGeneratorPanel()
{
	ShowBuildingGeneratorChrome();
}

bool FCesiumBuildingGeneratorEditorModule::IsBuildingGeneratorPanelOpen() const
{
	return bChromeVisible
		|| FGlobalTabmanager::Get()->FindExistingLiveTab(BuildingGeneratorTabName).IsValid();
}

bool FCesiumBuildingGeneratorEditorModule::AttachChromeToActiveViewport()
{
	DetachChromeFromViewport();

	if (!Chrome.IsValid())
	{
		Chrome = SNew(SCBGBuildingGeneratorPanel);
	}

	if (!FModuleManager::Get().IsModuleLoaded("LevelEditor"))
	{
		NotifyUser(LOCTEXT("NoLevelEditor", "BuildingFacade: LevelEditor 未加载"), false);
		return false;
	}

	FLevelEditorModule& LevelEditor = FModuleManager::LoadModuleChecked<FLevelEditorModule>("LevelEditor");

	TSharedPtr<SLevelViewport> LevelViewport = LevelEditor.GetFirstActiveLevelViewport();
	TSharedPtr<IAssetViewport> AssetViewport = LevelViewport.IsValid()
		? StaticCastSharedPtr<IAssetViewport>(LevelViewport)
		: LevelEditor.GetFirstActiveViewport();

	if (!AssetViewport.IsValid())
	{
		NotifyUser(LOCTEXT("NoViewport", "BuildingFacade: 没有活动关卡视口，请先点击视口再按 Shift+4"), false);
		return false;
	}

	ChromeOverlayWidget = Chrome;
	AssetViewport->AddOverlayWidget(ChromeOverlayWidget.ToSharedRef());
	ChromeBoundViewport = AssetViewport;
	bChromeVisible = true;
	PanelWeak = Chrome;

	UE_LOG(LogCesiumBuildingGenerator, Log, TEXT("Attached BuildingFacade chrome overlay to active viewport."));
	return true;
}

void FCesiumBuildingGeneratorEditorModule::DetachChromeFromViewport()
{
	if (ChromeOverlayWidget.IsValid())
	{
		if (TSharedPtr<IAssetViewport> Viewport = ChromeBoundViewport.Pin())
		{
			Viewport->RemoveOverlayWidget(ChromeOverlayWidget.ToSharedRef());
		}
		else if (FModuleManager::Get().IsModuleLoaded("LevelEditor"))
		{
			FLevelEditorModule& LevelEditor = FModuleManager::GetModuleChecked<FLevelEditorModule>("LevelEditor");
			if (TSharedPtr<IAssetViewport> Active = LevelEditor.GetFirstActiveViewport())
			{
				Active->RemoveOverlayWidget(ChromeOverlayWidget.ToSharedRef());
			}
		}
	}
	ChromeOverlayWidget.Reset();
	ChromeBoundViewport.Reset();
	bChromeVisible = false;
}

void FCesiumBuildingGeneratorEditorModule::HideEditorSidebars()
{
	if (SidebarsHiddenByChrome.Num() > 0)
	{
		return;
	}

	// Same paradigm as CesiumVegetation FoliageBrush: close LevelEditor left/right sidebars
	// so the viewport expands under plugin chrome. Keep ContentBrowser (bottom) and plugin Nomad tabs.
	// Do NOT call MakeImmersive — it washes out the viewport.
	TArray<FName> TabsToHide = {
		LevelEditorTabIds::LevelEditorSceneOutliner,
		LevelEditorTabIds::LevelEditorSceneOutliner2,
		LevelEditorTabIds::LevelEditorSceneOutliner3,
		LevelEditorTabIds::LevelEditorSceneOutliner4,
		LevelEditorTabIds::LevelEditorSelectionDetails,
		LevelEditorTabIds::LevelEditorSelectionDetails2,
		LevelEditorTabIds::LevelEditorSelectionDetails3,
		LevelEditorTabIds::LevelEditorSelectionDetails4,
		LevelEditorTabIds::PlacementBrowser,
		LevelEditorTabIds::LevelEditorToolBox,
		LevelEditorTabIds::LevelEditorLayerBrowser,
		LevelEditorTabIds::LevelEditorDataLayerBrowser,
		LevelEditorTabIds::WorldSettings,
		LevelEditorTabIds::WorldBrowserHierarchy,
		LevelEditorTabIds::WorldBrowserDetails,
		LevelEditorTabIds::WorldBrowserComposition,
		LevelEditorTabIds::WorldBrowserPartitionEditor,
		LevelEditorTabIds::LevelEditorHierarchicalLODOutliner,
		LevelEditorTabIds::LevelEditorEnvironmentLightingViewer,
		LevelEditorTabIds::LevelEditorStatsViewer,
		LevelEditorTabIds::LevelEditorBuildAndSubmit,
	};

	auto CloseOnManager = [this, &TabsToHide](const TSharedPtr<FTabManager>& TabManager)
	{
		if (!TabManager.IsValid())
		{
			return;
		}
		for (const FName& TabId : TabsToHide)
		{
			if (TSharedPtr<SDockTab> Live = TabManager->FindExistingLiveTab(FTabId(TabId)))
			{
				Live->RequestCloseTab();
				SidebarsHiddenByChrome.AddUnique(TabId);
			}
		}
	};

	CloseOnManager(FGlobalTabmanager::Get());

	FLevelEditorModule& LevelEditor = FModuleManager::LoadModuleChecked<FLevelEditorModule>("LevelEditor");
	if (TSharedPtr<ILevelEditor> Editor = LevelEditor.GetFirstLevelEditor())
	{
		CloseOnManager(Editor->GetTabManager());
	}

	if (TSharedPtr<SLevelViewport> LevelViewport = LevelEditor.GetFirstActiveLevelViewport())
	{
		if (LevelViewport->IsImmersive())
		{
			LevelViewport->MakeImmersive(false, false);
		}
	}

	UE_LOG(LogCesiumBuildingGenerator, Log, TEXT("BuildingFacade sidebar hide: closed=%d"), SidebarsHiddenByChrome.Num());
}

void FCesiumBuildingGeneratorEditorModule::RestoreEditorSidebars()
{
	// Hard guard: never touch Slate/TabManager while the editor is shutting down.
	// A tab spawner that has already been unregistered makes TryInvokeTab()
	// dereference an invalid TSharedPtr -> SharedPointer.h:1128 assertion.
	if (IsEngineExitRequested() || !FSlateApplication::IsInitialized()
		|| !FModuleManager::Get().IsModuleLoaded("LevelEditor"))
	{
		SidebarsHiddenByChrome.Reset();
		return;
	}

	if (SidebarsHiddenByChrome.Num() == 0)
	{
		return;
	}

	auto InvokeOnManager = [](const TSharedPtr<FTabManager>& TabManager, FName TabId)
	{
		if (TabManager.IsValid())
		{
			TabManager->TryInvokeTab(FTabId(TabId));
		}
	};

	TSharedPtr<FTabManager> LevelTM;
	if (FModuleManager::Get().IsModuleLoaded("LevelEditor"))
	{
		FLevelEditorModule& LevelEditor = FModuleManager::GetModuleChecked<FLevelEditorModule>("LevelEditor");
		if (TSharedPtr<ILevelEditor> Editor = LevelEditor.GetFirstLevelEditor())
		{
			LevelTM = Editor->GetTabManager();
		}
	}

	for (const FName& TabId : SidebarsHiddenByChrome)
	{
		InvokeOnManager(LevelTM, TabId);
		InvokeOnManager(FGlobalTabmanager::Get(), TabId);
	}

	UE_LOG(LogCesiumBuildingGenerator, Log, TEXT("Restored %d editor sidebar tabs."), SidebarsHiddenByChrome.Num());
	SidebarsHiddenByChrome.Reset();
}

void FCesiumBuildingGeneratorEditorModule::ShowBuildingGeneratorChrome()
{
	if (bChromeVisible && ChromeOverlayWidget.IsValid())
	{
		return;
	}

	HideEditorSidebars();

	if (AttachChromeToActiveViewport())
	{
		NotifyUser(LOCTEXT("Shown", "BuildingFacade 已打开 · 视口 Overlay · Shift+4 关闭并恢复侧栏"), true);
	}
	else
	{
		FGlobalTabmanager::Get()->TryInvokeTab(BuildingGeneratorTabName);
		NotifyUser(LOCTEXT("ShownTab", "已打开 BuildingFacade 停靠页（视口 Overlay 不可用）"), false);
	}
}

void FCesiumBuildingGeneratorEditorModule::HideBuildingGeneratorChrome()
{
	const bool bWasVisible = bChromeVisible || SidebarsHiddenByChrome.Num() > 0;

	DetachChromeFromViewport();

	if (TSharedPtr<SDockTab> Tab = FGlobalTabmanager::Get()->FindExistingLiveTab(FTabId(BuildingGeneratorTabName)))
	{
		Tab->RequestCloseTab();
	}

	RestoreEditorSidebars();

	if (bWasVisible)
	{
		NotifyUser(LOCTEXT("Hidden", "BuildingFacade 已关闭（边栏已恢复）"), true);
	}
}

void FCesiumBuildingGeneratorEditorModule::ToggleBuildingGeneratorPanel()
{
	if (bChromeVisible || FGlobalTabmanager::Get()->FindExistingLiveTab(BuildingGeneratorTabName).IsValid())
	{
		HideBuildingGeneratorChrome();
	}
	else
	{
		ShowBuildingGeneratorChrome();
	}
}

bool FCesiumBuildingGeneratorEditorModule::TryFeaturePickFromViewport()
{
	if (!bChromeVisible || !Chrome.IsValid())
	{
		return false;
	}
	return Chrome->TryViewportFeaturePick();
}

void FCesiumBuildingGeneratorEditorModule::BindCommands()
{
	if (!FModuleManager::Get().IsModuleLoaded("LevelEditor"))
	{
		return;
	}

	FLevelEditorModule& LevelEditor = FModuleManager::LoadModuleChecked<FLevelEditorModule>("LevelEditor");
	const TSharedPtr<FUICommandList> CommandList = LevelEditor.GetGlobalLevelEditorActions();
	if (!CommandList.IsValid())
	{
		return;
	}

	const FCBGBuildingGeneratorCommands& Commands = FCBGBuildingGeneratorCommands::Get();
	CommandList->MapAction(
		Commands.ToggleBuildingGeneratorPanel,
		FExecuteAction::CreateRaw(this, &FCesiumBuildingGeneratorEditorModule::ToggleBuildingGeneratorPanel),
		FCanExecuteAction(),
		FIsActionChecked::CreateRaw(this, &FCesiumBuildingGeneratorEditorModule::IsBuildingGeneratorPanelOpen));
}

void FCesiumBuildingGeneratorEditorModule::RegisterMenus()
{
	FToolMenuOwnerScoped OwnerScoped(this);
	UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Window");
	FToolMenuSection& Section = Menu->FindOrAddSection("WindowLayout");

	const FCBGBuildingGeneratorCommands& Commands = FCBGBuildingGeneratorCommands::Get();
	Section.AddMenuEntry(
		Commands.ToggleBuildingGeneratorPanel,
		LOCTEXT("MenuEntry", "建筑立面生成器"),
		LOCTEXT("MenuEntryTip", "Shift+4：视口 Overlay + 隐藏左右侧栏（同 CesiumVegetation）"),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.PlaceActors"));

	// ------------------------------------------------------------------
	// Right-click a Cesium white-model building -> "split this building".
	//
	// A Cesium3DTileset is ONE Actor with runtime glTF components; there is no
	// per-building Actor and (Hefei data) no EXT_mesh_features, so the native
	// Actor menu cannot address a single building. UE already ray-casts the
	// cursor and stores the hit in ULevelEditorContextMenuContext::CursorWorldLocation,
	// so we only need a dynamic menu section: no mouse interception, no custom
	// PushMenu, and right-drag camera rotation keeps working normally.
	// ------------------------------------------------------------------
	static const FName SplitMenuNames[] = {
		FName(TEXT("LevelEditor.ActorContextMenu")),
		FName(TEXT("LevelEditor.EmptySelectionContextMenu")),
		FName(TEXT("LevelEditor.ComponentContextMenu")),
	};
	for (const FName MenuName : SplitMenuNames)
	{
		UToolMenu* ContextMenu = UToolMenus::Get()->ExtendMenu(MenuName);
		ContextMenu->AddDynamicSection(
			TEXT("CBGBuildingSplitDynamic"),
			FNewToolMenuDelegate::CreateLambda([](UToolMenu* InMenu)
			{
				ULevelEditorContextMenuContext* MenuCtx =
					InMenu->FindContext<ULevelEditorContextMenuContext>();
				if (!MenuCtx || MenuCtx->ContextType != ELevelEditorMenuContext::Viewport)
				{
					return;
				}
				const FVector CursorWorld = MenuCtx->CursorWorldLocation;

				FString Message;
				FCBGSplitCatalog& Catalog = FCBGSplitCatalog::Get();
				Catalog.EnsureLoaded(FString(), &Message);
				FCBGSplitEntry Hit;
				const bool bHit = Catalog.FindAt(CursorWorld, Hit, &Message);

				FToolMenuSection& SplitSection = InMenu->FindOrAddSection(TEXT("CBGBuildingSplit"));
				SplitSection.Label = LOCTEXT("CBGSplitSection", "BuildingFacade · 白膜拆分");

				const FText Label = bHit
					? FText::Format(LOCTEXT("CBGSplitHit", "拆分此建筑  {0}"), FText::FromString(Hit.Id))
					: LOCTEXT("CBGSplitNoHit", "拆分光标下的白膜建筑（未命中清单）");
				const FText Tip = FText::FromString(Message);

				SplitSection.AddMenuEntry(
					TEXT("CBGSplitBuilding"),
					Label,
					Tip,
					FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Transform"),
					FUIAction(FExecuteAction::CreateLambda([CursorWorld]()
					{
						UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
						const FCBGSplitResult Result =
							FCBGSplitCatalog::Get().SplitAtWorldPoint(CursorWorld, World);
						if (GEditor)
						{
							GEditor->AddOnScreenDebugMessage(
								99123402, 6.0f,
								Result.bSuccess ? FColor::Cyan : FColor::Orange,
								FString::Printf(TEXT("[BuildingFacade] %s"), *Result.Message));
						}
					})));

				if (bHit)
				{
					const FString HitId = Hit.Id;
					SplitSection.AddMenuEntry(
						TEXT("CBGUnsplitBuilding"),
						LOCTEXT("CBGUnsplit", "撤销该建筑拆分"),
						LOCTEXT("CBGUnsplitTip", "删除独立外壳并注销注册记录"),
						FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Delete"),
						FUIAction(FExecuteAction::CreateLambda([HitId]()
						{
							UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
							FString Out;
							FCBGSplitCatalog::Get().Unsplit(HitId, World, &Out);
							if (GEditor)
							{
								GEditor->AddOnScreenDebugMessage(99123402, 5.0f, FColor::Orange, Out);
							}
						})));
				}
			}));
	}

	BindCommands();
}

void FCesiumBuildingGeneratorEditorModule::UnregisterMenus()
{
	if (StartupCallbackHandle.IsValid())
	{
		UToolMenus::UnRegisterStartupCallback(StartupCallbackHandle);
		StartupCallbackHandle.Reset();
	}
	UToolMenus::UnregisterOwner(this);
}

IMPLEMENT_MODULE(FCesiumBuildingGeneratorEditorModule, CesiumBuildingGeneratorEditor)

#undef LOCTEXT_NAMESPACE
