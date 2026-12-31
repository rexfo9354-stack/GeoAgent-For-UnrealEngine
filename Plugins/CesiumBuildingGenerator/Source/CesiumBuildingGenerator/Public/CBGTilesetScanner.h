#pragma once

#include "CoreMinimal.h"
#include "CBGTilesetScanTypes.h"

class ACesium3DTileset;
class UWorld;
struct FHitResult;

/**
 * Phase 2 scanner: discover Cesium3DTileset -> loaded Tile -> Primitive ->
 * EXT_mesh_features / EXT_structural_metadata, and monitor Tile lifecycle.
 */
class CESIUMBUILDINGGENERATOR_API FCBGTilesetScanner
{
public:
	/** Full scan. Optional live monitor is folded into checklist items 4/6. */
	static FCBGTilesetScanReport ScanWorld(
		UWorld* World,
		const FCBGStabilityMonitor* Monitor = nullptr);

	static bool TryPickFeature(
		UWorld* World,
		const FVector& WorldOrigin,
		const FVector& WorldDirection,
		FCBGTilesetScanReport& InOutReport);

	static ACesium3DTileset* FindFirstTileset(UWorld* World);

	/** Snapshot all loaded tiles without rescanning metadata. */
	static TArray<FCBGTileSample> SampleTiles(UWorld* World);

	static void BeginStabilityMonitor(FCBGStabilityMonitor& Monitor);
	static void StopStabilityMonitor(FCBGStabilityMonitor& Monitor);
	static void UpdateStabilityMonitor(
		FCBGStabilityMonitor& Monitor,
		UWorld* World,
		float DeltaSeconds);

	/** Re-read the last picked feature's metadata and compare its signature. */
	static void RevalidateLastPick(UWorld* World, FCBGTilesetScanReport& InOutReport);

	/** Recompute the 8-point checklist from the current report + monitor. */
	static void BuildChecklist(
		FCBGTilesetScanReport& InOutReport,
		const FCBGStabilityMonitor* Monitor);
};
