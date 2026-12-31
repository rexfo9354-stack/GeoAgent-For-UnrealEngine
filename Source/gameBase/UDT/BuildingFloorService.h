#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tickable.h"
#include "BuildingFloorService.generated.h"

class AActor;
class APOIActor;

/** One floor slab bound to Object7_00N (1-based index). */
USTRUCT()
struct FBuildingFloorSlot
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AActor> Actor;

	FString ActorKey;
	FTransform BaseTransform;
	FVector StartLocation = FVector::ZeroVector;
	FVector TargetLocation = FVector::ZeroVector;
};

/**
 * Binds Object7_001..Object7_012 (all movable), expands on Z, drawer-slides on X.
 * Driven by BUILDING_FLOOR actions / POI focus / floor double-click.
 */
UCLASS()
class GAMEBASE_API UBuildingFloorService : public UWorldSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	static UBuildingFloorService* Get(UWorld* World);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return !IsTemplate(); }
	virtual bool IsTickableInEditor() const override { return false; }
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Always; }

	bool EnsureBound(const FString& InBuildingId);
	bool Focus(const FString& InBuildingId);
	bool Expand(float SpacingOverride = -1.f, float DurationOverride = -1.f);
	bool Collapse(float DurationOverride = -1.f);
	bool DrawFloor(int32 FloorIndex1Based, float DurationOverride = -1.f);
	bool Undraw(float DurationOverride = -1.f);
	bool ResetAll();
	bool TryHandleFloorDoubleClick(AActor* HitActor);

	TSharedRef<FJsonObject> BuildStateJson() const;
	void EmitStateToWeb() const;

	/** After flying to a POI: if BuildingId set or name contains 站点机房, push floor UI to Web. */
	static void NotifyBuildingUiForPoi(APOIActor* POI);

	UPROPERTY(EditAnywhere, Category = "BuildingFloor")
	float ExpandSpacing = 450.f;

	UPROPERTY(EditAnywhere, Category = "BuildingFloor")
	float DrawDistance = 800.f;

	UPROPERTY(EditAnywhere, Category = "BuildingFloor")
	float AnimDuration = 0.85f;

	UPROPERTY(EditAnywhere, Category = "BuildingFloor")
	FVector DrawAxis = FVector(1.f, 0.f, 0.f);

	UPROPERTY(EditAnywhere, Category = "BuildingFloor")
	bool bAutoFrameOnExpand = true;

	UPROPERTY(EditAnywhere, Category = "BuildingFloor", meta = (ClampMin = "1.0", ClampMax = "3.0"))
	float FramePadding = 1.45f;

	UPROPERTY(EditAnywhere, Category = "BuildingFloor")
	float FrameMinArmLength = 900.f;

	UPROPERTY(EditAnywhere, Category = "BuildingFloor")
	float FrameMaxArmLength = 25000.f;

protected:
	void BeginAnimTowardTargets(float DurationOverride);
	void ScheduleAutoFrame(int32 FloorIndex1Based = 0);
	void FrameBuildingCamera();
	bool ComputeTargetBounds(FBox& OutBox) const;
	bool ComputeFloorBounds(int32 FloorIndex1Based, FBox& OutBox) const;
	void CaptureBases();
	void RecomputeTargets();
	void ApplyTargetsImmediate();
	int32 FindFloorIndexByActor(AActor* Actor) const;
	AActor* FindActorByKey(const FString& Key) const;

	FString BuildingId = TEXT("Object7");
	TArray<FBuildingFloorSlot> Floors;
	bool bBound = false;
	bool bExpanded = false;
	int32 DrawnFloor = 0;
	float AnimAlpha = 1.f;
	float AnimDurationActive = 0.85f;
	FString LastWarning;
	FTimerHandle AutoFrameTimer;
	/** 0=全部楼层；>0=只取该层（抽屉抽出） */
	int32 AutoFrameFloorIndex = 0;
};