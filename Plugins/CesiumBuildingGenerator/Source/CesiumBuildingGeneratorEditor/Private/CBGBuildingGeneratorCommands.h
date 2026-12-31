#pragma once

#include "CoreMinimal.h"
#include "Framework/Commands/Commands.h"
#include "Styling/AppStyle.h"

class FCBGBuildingGeneratorCommands : public TCommands<FCBGBuildingGeneratorCommands>
{
public:
	FCBGBuildingGeneratorCommands()
		: TCommands<FCBGBuildingGeneratorCommands>(
			TEXT("CesiumBuildingGenerator"),
			NSLOCTEXT("Contexts", "CesiumBuildingGenerator", "Cesium Building Generator"),
			NAME_None,
			FAppStyle::GetAppStyleSetName())
	{
	}

	virtual void RegisterCommands() override;

	TSharedPtr<FUICommandInfo> ToggleBuildingGeneratorPanel;
};