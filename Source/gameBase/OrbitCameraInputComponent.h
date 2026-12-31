#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "OrbitCameraInputComponent.generated.h"

class ABPC_Pawn;

/**
 * 轨道相机输入（独立 Tick，不依赖蓝图是否 Call Parent Tick）。
 * 左键平移 / 右键旋转 / 中键升降 / 滚轮缩放 —— 逻辑对齐 MyOrbitPawn。
 */
UCLASS(ClassGroup = (Camera), meta = (BlueprintSpawnableComponent))
class GAMEBASE_API UOrbitCameraInputComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UOrbitCameraInputComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	ABPC_Pawn* GetOrbitPawn() const;
};
