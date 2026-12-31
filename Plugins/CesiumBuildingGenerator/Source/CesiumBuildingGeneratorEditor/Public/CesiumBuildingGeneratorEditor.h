#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

class SCBGBuildingGeneratorPanel;
class FCBGBuildingGeneratorInputProcessor;
class IAssetViewport;
class SWidget;

class FCesiumBuildingGeneratorEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	void OpenBuildingGeneratorPanel();
	/** Shift+4 / menu: viewport chrome overlay + hide editor left/right sidebars (CesiumVegetation paradigm). */
	void ToggleBuildingGeneratorPanel();
	bool IsBuildingGeneratorPanelOpen() const;

	void ShowBuildingGeneratorChrome();
	void HideBuildingGeneratorChrome();

	/** Phase 2: viewport click pick Feature ID when chrome is open. */
	bool TryFeaturePickFromViewport();
	TSharedPtr<class SCBGBuildingGeneratorPanel> GetChrome() const { return Chrome; }

	static FCesiumBuildingGeneratorEditorModule& Get()
	{
		return FModuleManager::LoadModuleChecked<FCesiumBuildingGeneratorEditorModule>("CesiumBuildingGeneratorEditor");
	}

	/** Distinct from CesiumVegetationSettingsTab / gameBase* tabs. */
	static const FName BuildingGeneratorTabName;

private:
	void RegisterNomadTab();
	void UnregisterNomadTab();
	void RegisterMenus();
	void UnregisterMenus();
	void BindCommands();

	TSharedRef<class SDockTab> SpawnBuildingGeneratorTab(const class FSpawnTabArgs& Args);

	bool AttachChromeToActiveViewport();
	void DetachChromeFromViewport();
	void HideEditorSidebars();
	void RestoreEditorSidebars();
	void NotifyUser(const FText& Text, bool bSuccess) const;

	TWeakPtr<SCBGBuildingGeneratorPanel> PanelWeak;
	TSharedPtr<SCBGBuildingGeneratorPanel> Chrome;
	TSharedPtr<SWidget> ChromeOverlayWidget;
	TWeakPtr<IAssetViewport> ChromeBoundViewport;
	bool bChromeVisible = false;

	/** Tab IDs closed while chrome is visible (restored on hide). */
	TArray<FName> SidebarsHiddenByChrome;

	TSharedPtr<FCBGBuildingGeneratorInputProcessor> InputProcessor;
	FDelegateHandle StartupCallbackHandle;
};
