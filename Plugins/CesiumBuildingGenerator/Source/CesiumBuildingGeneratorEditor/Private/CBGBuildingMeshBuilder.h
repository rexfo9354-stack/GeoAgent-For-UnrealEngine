#pragma once

#include "CoreMinimal.h"
#include "CBGBuildingTypes.h"

class AActor;
class UProceduralMeshComponent;

/** Result of applying a dynamically generated building shell to a preview actor. */
struct FCBGBuildingMeshStats
{
	bool bSuccess = false;
	int32 VertexCount = 0;
	int32 TriangleCount = 0;
	FVector SizeMeters = FVector::ZeroVector;
	FString ComponentName;
	FString Message;
};

/**
 * Phase 3 - Dynamic building mesh builder.
 *
 * The Hefei tileset carries no EXT_mesh_features / feature metadata, so there is no
 * static "B030_Base" asset to load. Instead we synthesise the base shell at runtime
 * from the building record (W / D / Floors) and attach it to the preview actor as a
 * UProceduralMeshComponent named "<Id>_Base".
 *
 * The original static-mesh component is kept as the actor root and only hidden, so we
 * never call SetRootComponent / RegisterAllComponents (that path crashed Slate).
 */
class FCBGBuildingMeshBuilder
{
public:
	/** Generate "<Record.Id>_Base" and apply it to Actor. Safe to call repeatedly. */
	static FCBGBuildingMeshStats ApplyToActor(AActor* Actor, const FCBGBuildingRecord& Record, float FloorH);

	/** Remove the generated component and show the original static-mesh preview again. */
	static bool RestoreRawPreview(AActor* Actor);

	/** True when the actor currently owns a generated base mesh component. */
	static bool HasGeneratedMesh(const AActor* Actor);

	/** Component name used for a record (e.g. B030_Base). */
	static FString MakeComponentName(const FString& BuildingId);

private:
	static UProceduralMeshComponent* FindGeneratedMesh(const AActor* Actor);
};
