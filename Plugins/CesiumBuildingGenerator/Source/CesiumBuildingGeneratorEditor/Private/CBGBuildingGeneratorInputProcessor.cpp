#include "CBGBuildingGeneratorInputProcessor.h"
#include "CesiumBuildingGeneratorEditor.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"

bool FCBGBuildingGeneratorInputProcessor::HandleKeyDownEvent(FSlateApplication& /*SlateApp*/, const FKeyEvent& InKeyEvent)
{
	if (!Owner)
	{
		return false;
	}

	if (InKeyEvent.GetKey() == EKeys::Four
		&& InKeyEvent.IsShiftDown()
		&& !InKeyEvent.IsControlDown()
		&& !InKeyEvent.IsAltDown()
		&& !InKeyEvent.IsCommandDown()
		&& !InKeyEvent.IsRepeat())
	{
		Owner->ToggleBuildingGeneratorPanel();
		return true;
	}

	return false;
}

bool FCBGBuildingGeneratorInputProcessor::HandleMouseButtonDownEvent(FSlateApplication& /*SlateApp*/, const FPointerEvent& MouseEvent)
{
	if (!Owner || !Owner->IsBuildingGeneratorPanelOpen())
	{
		return false;
	}

	// Phase 2: left-click viewport to pick Feature ID (does not consume event — editor still selects).
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		Owner->TryFeaturePickFromViewport();
	}
	return false;
}
