#pragma once

#include "CoreMinimal.h"
#include "CBGBuildingTypes.h"

/**
 * Load SHP∩TIF building CSV into FCBGBuildingRecord with UE world poses.
 * Prefers tif_region_buildings_ue.csv (UE_X/Y/Z precomputed); falls back to
 * buildings_with_template.csv (lon/lat converted with the same georef).
 */
class FCBGP1P2Catalog
{
public:
	/** Prefer tif_region_buildings_ue.csv under Data/ShushanPCG/p1p2_tif_region/. */
	static FString DefaultCsvPath();

	static bool LoadBuildingsWithTemplate(
		const FString& CsvPath,
		TArray<FCBGBuildingRecord>& OutBuildings,
		FString& OutError);

	static constexpr double OriginLon = 117.170790;
	static constexpr double OriginLat = 31.840590;
	static constexpr double OriginH = 284.0;
	static constexpr double GroundAlt = 19.65;
};