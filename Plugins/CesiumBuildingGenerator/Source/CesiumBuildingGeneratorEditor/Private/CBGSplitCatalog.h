#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;
class ACesiumGeoreference;

/**
 * One entry of the offline b3dm extraction catalogue (cesium_buildings.json).
 * All lengths are in meters; Center is the OBB centre in UE world units (cm).
 */
struct FCBGSplitEntry
{
	FString Id;
	double Lon = 0.0;
	double Lat = 0.0;
	double Alt = 0.0;
	double W = 0.0;
	double D = 0.0;
	double H = 0.0;
	/** UE yaw (already flipped from ENU yaw by the exporter). */
	double YawDeg = 0.0;
	FVector Center = FVector::ZeroVector;
	bool bFromLargeSplit = false;
};

struct FCBGSplitResult
{
	bool bSuccess = false;
	FString Message;
	FString BuildingId;
	FVector Center = FVector::ZeroVector;
	double W = 0.0, D = 0.0, H = 0.0, YawDeg = 0.0;
};

/**
 * Runtime bridge for "right-click a white-model building and split it out".
 *
 * The Hefei tileset has no EXT_mesh_features / batchId, so a single building is
 * not an Actor and cannot be addressed by the native Actor context menu. Instead
 * we reuse the offline OBB catalogue produced by Tools/CBGExtraction:
 *   CursorWorldLocation -> OBB point-in-box test -> independent shell Actor.
 *
 * The shell is a real, selectable, independently manageable Actor placed at the
 * extracted footprint. The original Cesium geometry is NOT removed (Cesium for
 * Unreal 2.16.1 cannot hide a single feature); the shell covers it visually.
 */
class FCBGSplitCatalog
{
public:
	static FCBGSplitCatalog& Get();

	/** Lazily load the JSON catalogue and convert every entry to UE world space. */
	bool EnsureLoaded(const FString& OverridePath = FString(), FString* OutMessage = nullptr);

	/** Override the catalogue path (also invalidates the cache). */
	void SetCatalogPath(const FString& Path)
	{
		CatalogPathOverride = Path;
		bLoaded = false;
	}

	bool IsLoaded() const { return bLoaded; }
	int32 Count() const { return Entries.Num(); }
	FString GetCatalogPath() const;

	/** Preferred path: a copy inside the project, falling back to the offline output. */
	static FString ResolveDefaultCatalogPath();

	/** Find the smallest OBB whose volume (with tolerance) contains WorldPoint. */
	bool FindAt(const FVector& WorldPoint, FCBGSplitEntry& Out, FString* OutMessage = nullptr) const;

	/** Closest catalogue entry to a lon/lat (degrees) — for console / scripted use. */
	bool FindNearestLonLat(double Lon, double Lat, FCBGSplitEntry& Out, FString* OutMessage = nullptr) const;

	/** Tallest entry — handy for a one-shot headless smoke test. */
	bool FindTallest(FCBGSplitEntry& Out) const;

	/** Spawn the independent shell, select it, and register it in FCBGBuildingRegistry. */
	FCBGSplitResult Split(const FCBGSplitEntry& Entry, UWorld* World);

	/** Remove a previously split shell and unregister it. */
	bool Unsplit(const FString& EntryId, UWorld* World, FString* OutMessage = nullptr);

	/** Convenience entry point used by both the context menu and console commands. */
	FCBGSplitResult SplitAtWorldPoint(const FVector& WorldPoint, UWorld* World);

	static FString MakeActorLabel(const FString& EntryId)
	{
		return FString::Printf(TEXT("CBG Split %s"), *EntryId);
	}

private:
	FCBGSplitCatalog() = default;

	ACesiumGeoreference* FindGeoreference(UWorld* World) const;
	bool LoadInternal(const FString& Path, FString& OutMessage);

	TArray<FCBGSplitEntry> Entries;
	FString CatalogPathOverride;
	FString LoadedPath;
	bool bLoaded = false;
	double MinLon = 0.0, MaxLon = 0.0, MinLat = 0.0, MaxLat = 0.0;
};
