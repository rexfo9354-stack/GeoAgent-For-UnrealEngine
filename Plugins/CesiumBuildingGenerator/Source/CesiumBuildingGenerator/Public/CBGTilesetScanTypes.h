#pragma once

#include "CoreMinimal.h"

/** Phase 2: real Cesium tileset / Feature capability scan (not mock UI status). */
enum class ECBGScanStatus : uint8
{
	NotScanned,
	NoTileset,
	ScannedEmptyFeatures,
	ScannedWithFeatures,
	PickReady
};

enum class ECBGTileEventKind : uint8
{
	Loaded,
	Unloaded,
	Changed
};

struct FCBGFeatureIdSetInfo
{
	FString Label;
	FString TypeName;
	int64 FeatureCount = 0;
	int64 PropertyTableIndex = -1;
	int64 NullFeatureId = -1;
};

/** One EXT_structural_metadata property (name + value type). */
struct FCBGPropertyInfo
{
	FString Name;
	FString TypeName;
	int64 ComponentCount = 0;
	bool bIsArray = false;
};

/** Scanned EXT_structural_metadata property table. */
struct FCBGPropertyTableScanInfo
{
	FString Name;
	FString ClassName;
	int64 FeatureCount = 0;
	int32 PropertyCount = 0;
	TArray<FCBGPropertyInfo> Properties;

	/** Heuristic building-id property + uniqueness check. */
	FString CandidateIdProperty;
	bool bIdChecked = false;
	bool bIdsUnique = false;
	int32 SampledFeatures = 0;
	int32 UniqueIds = 0;
	int32 DuplicateIds = 0;
	TArray<FString> SampleIds;
};

/** One loaded/created Cesium tile and its primitive/feature summary. */
struct FCBGTileScanInfo
{
	FString TileId;
	int32 Level = 0;
	double GeometricError = 0.0;
	FString StateName;
	bool bContentReady = false;
	int32 PrimitiveCount = 0;
	int32 PrimitivesWithFeatures = 0;
	int64 FeatureIdSetCount = 0;
	int64 FeatureCountSum = 0;
	int32 PropertyTableCount = 0;
	bool bMultiFeature = false;
	/** Verified by distinct building IDs (not just feature count). */
	bool bMultiBuilding = false;
	TArray<FString> FeatureSetLabels;
	TArray<FCBGPropertyTableScanInfo> PropertyTables;
};

struct FCBGPrimitiveScanInfo
{
	FString ComponentName;
	FString OwnerName;
	FString TileId;
	int32 FeatureIdSetCount = 0;
	int64 VertexCount = 0;
	int32 PropertyTableCount = 0;
	TArray<FCBGFeatureIdSetInfo> FeatureIdSets;
};

/** Lightweight per-tile snapshot used by the stability monitor. */
struct FCBGTileSample
{
	FString TileId;
	int32 Level = 0;
	double GeometricError = 0.0;
	bool bContentReady = false;
	int32 PrimitiveCount = 0;
	int64 FeatureCountSum = 0;
	int32 PropertyTableCount = 0;
	/** Feature-id-set/primitive signature; equal after reload means mapping unchanged. */
	FString Signature;
};

struct FCBGTileEvent
{
	ECBGTileEventKind Kind = ECBGTileEventKind::Loaded;
	FString TileId;
	int32 Level = 0;
	int32 PrimitiveCount = 0;
	int64 FeatureCountSum = 0;
	FString Detail;
};

struct FCBGStabilityReport
{
	bool bActive = false;
	int32 SampleIndex = 0;
	double ElapsedSeconds = 0.0;
	int32 LoadedNow = 0;
	int32 PeakLoaded = 0;
	int32 LoadedEvents = 0;
	int32 UnloadedEvents = 0;
	int32 ChangedEvents = 0;
	int32 ReloadMatched = 0;
	int32 ReloadMismatched = 0;
	bool bReloadStable = true;
	TArray<FCBGTileEvent> RecentEvents;
	TArray<FString> LogLines;
};

/** Persistent monitor state owned by the panel. */
struct FCBGStabilityMonitor
{
	bool bActive = false;
	FCBGStabilityReport Report;
	TMap<FString, FCBGTileSample> Previous;
	TMap<FString, FCBGTileSample> FirstSeen;
};

/** One of the 8 Phase-2 validation points. */
struct FCBGChecklistItem
{
	FString Key;
	FString Label;
	bool bPassed = false;
	bool bPending = false;
	FString Detail;
};

struct FCBGTilesetScanReport
{
	ECBGScanStatus Status = ECBGScanStatus::NotScanned;
	FString TilesetName;
	FString SourceHint;
	int32 TilesetCount = 0;
	int32 PrimitiveComponentCount = 0;
	int32 PrimitivesWithFeatures = 0;
	int64 TotalFeatureIdsReported = 0;
	bool bHasExtMeshFeatures = false;
	bool bHasPropertyTableLink = false;
	/** Cesium for Unreal has no Actor-level per-Feature hide API; styling/offline split required. */
	bool bSupportsActorFeatureHide = false;
	FString CapabilityNote;
	TArray<FCBGPrimitiveScanInfo> Primitives;
	TArray<FCBGTileScanInfo> Tiles;

	// ---- Tile-level aggregates ----
	int32 LoadedTileCount = 0;
	int32 TilesWithContent = 0;
	int32 TilesWithPropertyTables = 0;
	int32 MultiFeatureTileCount = 0;
	int32 MultiBuildingTileCount = 0;
	int32 MaxPrimitivesPerTile = 0;
	int64 MaxFeaturesPerTile = 0;

	// ---- EXT_structural_metadata aggregates ----
	int32 PropertyTableCount = 0;
	int32 PropertyCount = 0;
	FString BuildingIdCandidate;
	bool bBuildingIdChecked = false;
	bool bBuildingIdsUnique = false;
	int32 DuplicateBuildingIds = 0;
	int32 UniqueBuildingIds = 0;

	// ---- Feature-level hide capability conclusion ----
	bool bFeatureHideVerified = false;
	bool bSupportsPrimitiveHide = true;
	bool bSupportsMaterialMasking = false;
	bool bSupportsOfflineSplit = true;
	bool bSupportsShellOcclusion = true;
	FString RecommendedFallback;

	// ---- Feature ID mapping stability (last picked feature) ----
	int32 PickRevalidations = 0;
	int32 PickMismatches = 0;
	FString LastPickedPropertySignature;

	TArray<FCBGChecklistItem> Checklist;
	TArray<FString> LogLines;

	/** Last viewport pick */
	bool bHasLastPick = false;
	int64 LastPickedFeatureId = -1;
	FString LastPickedComponent;
	FString LastPickedTileId;
	FVector LastPickedWorld = FVector::ZeroVector;
	TMap<FString, FString> LastPickedProperties;
};

inline FString CBGFeatureIdSetTypeName(uint8 TypeValue)
{
	switch (TypeValue)
	{
	case 1: return TEXT("Attribute");
	case 2: return TEXT("Texture");
	case 3: return TEXT("Implicit");
	case 4: return TEXT("Instance");
	case 5: return TEXT("InstanceImplicit");
	default: return TEXT("None");
	}
}

inline FString CBGTileEventKindLabel(ECBGTileEventKind Kind)
{
	switch (Kind)
	{
	case ECBGTileEventKind::Loaded: return TEXT("LOAD");
	case ECBGTileEventKind::Unloaded: return TEXT("UNLOAD");
	case ECBGTileEventKind::Changed: return TEXT("CHANGE");
	default: return TEXT("?");
	}
}
