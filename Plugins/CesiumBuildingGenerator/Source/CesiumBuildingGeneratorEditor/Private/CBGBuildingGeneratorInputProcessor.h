#pragma once

#include "CoreMinimal.h"
#include "Framework/Application/IInputProcessor.h"

class FCesiumBuildingGeneratorEditorModule;

/** Intercepts Shift+4 (mirrors CesiumVegetation Shift+3 foliage brush toggle). */
class FCBGBuildingGeneratorInputProcessor : public IInputProcessor
{
public:
	explicit FCBGBuildingGeneratorInputProcessor(FCesiumBuildingGeneratorEditorModule* InOwner)
		: Owner(InOwner)
	{
	}

	virtual void Tick(const float /*DeltaTime*/, FSlateApplication& /*SlateApp*/, TSharedRef<ICursor> /*Cursor*/) override {}
	virtual bool HandleMouseMoveEvent(FSlateApplication& /*SlateApp*/, const FPointerEvent& /*MouseEvent*/) override { return false; }
	virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override;
	virtual bool HandleMouseButtonUpEvent(FSlateApplication& /*SlateApp*/, const FPointerEvent& /*MouseEvent*/) override { return false; }
	virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& /*SlateApp*/, const FPointerEvent& /*MouseEvent*/) override { return false; }
	virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication& /*SlateApp*/, const FPointerEvent& /*InWheelEvent*/, const FPointerEvent* /*InGestureEvent*/) override { return false; }
	virtual bool HandleKeyDownEvent(FSlateApplication& /*SlateApp*/, const FKeyEvent& InKeyEvent) override;
	virtual bool HandleKeyUpEvent(FSlateApplication& /*SlateApp*/, const FKeyEvent& /*InKeyEvent*/) override { return false; }

private:
	FCesiumBuildingGeneratorEditorModule* Owner = nullptr;
};