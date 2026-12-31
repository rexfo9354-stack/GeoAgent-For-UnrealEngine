#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Subsystems/WorldSubsystem.h"
#include "PlanViewCaptureService.generated.h"

class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class AActor;

UCLASS()
class GAMEBASE_API UPlanViewCaptureService : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UPlanViewCaptureService* Get(UWorld* World);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	void StartStreaming();
	void StopStreaming();
	bool IsStreaming() const { return bStreaming; }

	/** Web 设置：曝光补偿（EV，与主场景 Histogram 叠加） */
	UPROPERTY(EditAnywhere, Category = "PlanView|Web")
	float WebExposureBias = 0.5f;

	/** Web 设置：抓帧偏暗时 CPU 轻度提亮 */
	UPROPERTY(EditAnywhere, Category = "PlanView|Web")
	bool bEnableColorLift = true;

	UPROPERTY(EditAnywhere, Category = "PlanView|Perf")
	int32 CaptureWidth = 480;

	UPROPERTY(EditAnywhere, Category = "PlanView|Perf")
	int32 CaptureHeight = 480;

	UPROPERTY(EditAnywhere, Category = "PlanView|Perf", meta = (ClampMin = "0.5", ClampMax = "5.0"))
	float StreamFps = 2.f;

	UPROPERTY(EditAnywhere, Category = "PlanView")
	float HeightAboveBounds = 8000.f;

	UPROPERTY(EditAnywhere, Category = "PlanView", meta = (ClampMin = "1.0", ClampMax = "2.0"))
	float BoundsPadding = 1.12f;

	UPROPERTY(EditAnywhere, Category = "PlanView|Perf", meta = (ClampMin = "0.5", ClampMax = "30.0"))
	float BoundsRefreshInterval = 2.f;

	/** 应用 Web 下发的参数；尺寸变更时会重启推流 */
	void ApplyWebConfig(
		int32 InCaptureSize,
		float InStreamFps,
		float InHeightAboveBounds,
		float InBoundsPadding,
		float InBoundsRefreshInterval,
		float InExposureBias,
		bool bInEnableColorLift);

	void FillConfigJson(TSharedRef<FJsonObject> Out) const;

	/** 站场有效包围盒（已剔除天空/超大 Actor，供俯视取景） */
	bool GetStationBounds(FBox& OutBounds) const;

private:
	void EnsureCapture();
	void UpdateCaptureTransform();
	bool ComputeSceneBounds(FBox& OutBounds) const;
	bool ShouldSkipCaptureThisFrame() const;

	void PushFrame();
	void FinishFrameRead();

	void EmitJpegFrame(const TArray<uint8>& JpegBytes, int32 Quality, const FIntPoint& Size);

	UPROPERTY()
	TObjectPtr<AActor> CaptureActor;

	UPROPERTY()
	TObjectPtr<USceneCaptureComponent2D> Capture;

	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> RenderTarget;

	FTimerHandle StreamTimerHandle;
	FTimerHandle ReadDelayHandle;

	bool bStreaming = false;
	bool bReadBusy = false;
	FBox CachedBounds = FBox(ForceInit);
	bool bHasCachedBounds = false;
	double LastBoundsRefreshTime = -1e9;

	static uint32 FrameSeq;
};
