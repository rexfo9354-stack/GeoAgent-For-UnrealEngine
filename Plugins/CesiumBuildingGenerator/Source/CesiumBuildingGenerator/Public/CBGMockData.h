#pragma once

#include "CoreMinimal.h"
#include "CBGBuildingTypes.h"

/** Phase 1 fake city / style / part catalog. Seed matches HTML mulberry32(20261203). */
class CESIUMBUILDINGGENERATOR_API FCBGMockData
{
public:
	static const TArray<FCBGStyleDef>& GetStyles();
	static const TArray<FCBGPartDef>& GetParts();
	static TArray<FCBGBuildingRecord> BuildCity(uint32 Seed = 20261203u);

	static FLinearColor ParseHexColor(const TCHAR* Hex);
};
