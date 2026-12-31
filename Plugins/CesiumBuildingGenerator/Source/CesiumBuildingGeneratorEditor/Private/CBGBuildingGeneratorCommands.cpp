#include "CBGBuildingGeneratorCommands.h"

#define LOCTEXT_NAMESPACE "CBGBuildingGeneratorCommands"

void FCBGBuildingGeneratorCommands::RegisterCommands()
{
	UI_COMMAND(
		ToggleBuildingGeneratorPanel,
		"Building Facade Studio",
		"Toggle Building Facade Studio panel (Shift+4).",
		EUserInterfaceActionType::ToggleButton,
		FInputChord(EKeys::Four, EModifierKey::Shift));
}

#undef LOCTEXT_NAMESPACE