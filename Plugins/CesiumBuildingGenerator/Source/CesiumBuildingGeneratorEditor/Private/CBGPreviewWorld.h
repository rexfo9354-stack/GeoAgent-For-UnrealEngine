#pragma once

#include "CoreMinimal.h"
#include "CBGBuildingTypes.h"

class AActor;
class UWorld;

/**
 * Phase 1: spawn simple cube markers in the editor world so the real Level Viewport
 * can frame selected mock buildings. Not Cesium.
 */
class FCBGPreviewWorld
{
public:
	void EnsurePreviewActors(UWorld* World, const TArray<FCBGBuildingRecord>& Buildings, float FloorH);
	void FocusBuilding(UWorld* World, const FString& BuildingId);
	void Clear(UWorld* World);
	AActor* FindActor(const FString& BuildingId) const;

private:
	TMap<FString, TWeakObjectPtr<AActor>> ActorsById;
	bool bSpawned = false;
};
