#pragma once

#include "CoreMinimal.h"
#include "CesiumBuildingGenerator.h"
#include "CBGBuildingTypes.h"
#include "CBGTilesetScanTypes.h"

/**
 * Phase 3 - Building Registry.
 *
 * Bridges Phase 2 scan evidence into facade-generation building entries:
 *  - Entries backed by real Cesium feature metadata use FeatureId-scoped keys.
 *  - Tiles scanned while the real data still lacks EXT_mesh_features yet get a
 *    stable tile-scoped fallback key, so whole-tile / offline-split fallbacks stay
 *    addressable for the facade generator.
 */
class CESIUMBUILDINGGENERATOR_API FCBGBuildingRegistry
{
public:
	/** Turn a Phase 2 scan report into facade-generation building entries. */
	static TArray<FCBGBuildingRecord> BuildFromScan(const FCBGTilesetScanReport& Scan);

	/** Find a building by its real Cesium feature id (or fallback key). */
	static bool FindByFeatureId(const FString& FeatureId, FCBGBuildingRecord& OutRecord);

	/** Find a building by its scanned Cesium tile scope. */
	static bool FindByTileId(const FString& TileId, FCBGBuildingRecord& OutRecord);

	/** Register a facade-generation building entry (assigns a stable Id when empty). */
	static int32 RegisterBuilding(const FCBGBuildingRecord& Record);

	/** Remove a building entry by id. */
	static bool UnregisterBuilding(const FString& BuildingId);

	/** Current number of registered buildings. */
	static int32 Count();

	/** Currently registered buildings. */
	static TArray<FCBGBuildingRecord>& GetBuildings();

private:
	static FCBGBuildingRegistry& GetInstance();

	TArray<FCBGBuildingRecord> Buildings;
};
