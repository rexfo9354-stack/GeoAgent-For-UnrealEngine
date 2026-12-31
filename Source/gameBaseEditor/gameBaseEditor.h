#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

class FLayoutExtender;
class SDockTab;
class FSpawnTabArgs;
class FTabManager;

class FgameBaseEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

private:
	void RegisterTabSpawner();
	void UnregisterTabSpawner();
	void RegisterPropertyEditorCustomizations();
	void UnregisterPropertyEditorCustomizations();
	void HandleTabManagerChanged();
	void RegisterLayoutExtensions(FLayoutExtender& Extender);
	TSharedRef<SDockTab> SpawnPOISettingsTab(const FSpawnTabArgs& Args);
	TSharedRef<SDockTab> SpawnUDTSettingsTab(const FSpawnTabArgs& Args);
	TSharedRef<SDockTab> SpawnPathSplineSettingsTab(const FSpawnTabArgs& Args);

	FDelegateHandle TabManagerChangedHandle;
	FDelegateHandle LayoutExtenderHandle;
	FName PathFollowerDetailsLayoutName;
};