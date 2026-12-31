#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MeasureToolActor.generated.h"

class FJsonObject;
class UTextRenderComponent;
class ULineBatchComponent;

UENUM(BlueprintType)
enum class EMeasureMode : uint8
{
	None UMETA(DisplayName = "None"),
	Vertical UMETA(DisplayName = "Vertical"),
	Area UMETA(DisplayName = "Area")
};

USTRUCT()
struct FMeasureVerticalRecord
{
	GENERATED_BODY()

	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	FVector PickB = FVector::ZeroVector;
	float DistanceMeters = 0.f;
};

USTRUCT()
struct FMeasureAreaRecord
{
	GENERATED_BODY()

	TArray<FVector> Points;
	float AreaSqMeters = 0.f;
};

/**
 * 距离/面积测量。预览与结果用 LineBatch + TextRender（像素流可见），
 * 不依赖 DrawDebug（PS / 部分 PIE ShowFlags 下不可见）。
 */
UCLASS()
class GAMEBASE_API AMeasureToolActor : public AActor
{
	GENERATED_BODY()

public:
	AMeasureToolActor();

	static AMeasureToolActor* GetOrCreate(UWorld* World);
	static AMeasureToolActor* Find(const UWorld* World);

	UFUNCTION(BlueprintCallable, Category = "Measure")
	void StartVerticalMeasure();

	UFUNCTION(BlueprintCallable, Category = "Measure")
	void StartAreaMeasure();

	UFUNCTION(BlueprintCallable, Category = "Measure")
	void ClearAllMeasurements();

	/** 清掉网页 GIS 叠加（不影响距离/面积测量） */
	void ClearGisOverlay();

	/** 往场景里追加一条 GIS 图形。Kind: point / line / polygon。坐标为世界厘米。 */
	void AddGisShape(const FString& Kind, const FColor& Color, const TArray<FVector>& Points);

	UFUNCTION(BlueprintCallable, Category = "Measure")
	void CancelMeasuring();

	UFUNCTION(BlueprintPure, Category = "Measure")
	bool IsMeasuring() const { return Mode != EMeasureMode::None; }

	UFUNCTION(BlueprintPure, Category = "Measure")
	EMeasureMode GetMode() const { return Mode; }

	bool TryAddWorldPoint(const FVector& WorldPoint);
	bool TryFinishAreaByDoubleClick();

	/** 与橡胶筋预览同一套光标取点（像素流可见），供 Pawn 落点复用；保证贴地 */
	bool ResolveCursorWorldPoint(FVector& OutPoint) const;

protected:
	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere, Category = "Measure", meta = (ClampMin = "1.0"))
	float CloseSnapCm = 250.f;

	UPROPERTY(EditAnywhere, Category = "Measure")
	FColor VerticalColor = FColor(0, 255, 255);

	UPROPERTY(EditAnywhere, Category = "Measure")
	FColor AreaColor = FColor(50, 255, 120);

	UPROPERTY(EditAnywhere, Category = "Measure")
	FColor PendingColor = FColor(255, 220, 40);

	UPROPERTY(EditAnywhere, Category = "Measure", meta = (ClampMin = "1.0"))
	float BaseLineThickness = 18.f;

	UPROPERTY(EditAnywhere, Category = "Measure", meta = (ClampMin = "1.05", ClampMax = "3.0"))
	float FitBoundsPadding = 1.8f;

	/** 贴地微抬，仅防 z-fight；过大即「悬空」 */
	UPROPERTY(EditAnywhere, Category = "Measure", meta = (ClampMin = "0.5", ClampMax = "15.0"))
	float SurfaceLiftCm = 6.f;

	/** 距离线：游走高光速度（圈/秒，沿 A→B） */
	UPROPERTY(EditAnywhere, Category = "Measure|Style", meta = (ClampMin = "0.05", ClampMax = "3.0"))
	float TravelHighlightSpeed = 0.7f;

	/** 距离线游走高光长度（相对视距） */
	UPROPERTY(EditAnywhere, Category = "Measure|Style", meta = (ClampMin = "0.04", ClampMax = "0.5"))
	float TravelHighlightScale = 0.22f;

private:
	void SetMode(EMeasureMode NewMode);
	void ResetPending();
	void CommitVertical(const FVector& A, const FVector& B);
	void CommitArea(const TArray<FVector>& InPoints);
	void FlyToBounds(const FBox& Bounds) const;

	void RebuildPreviewVisuals();
	void DrawBatchLine(const FVector& A, const FVector& B, const FColor& Color, float Thickness);
	/** 方案 A：细实线霓虹（面积轮廓） */
	void DrawNeonSolidLine(const FVector& A, const FVector& B, const FColor& Color, float Thickness);
	/** 方案 B 已取消流动：距离与面积同用细实线霓虹 */
	void DrawDistanceTravelLine(const FVector& A, const FVector& B, const FColor& Color, float Thickness);
	void DrawBatchPoint(const FVector& Loc, const FColor& Color, float Radius);
	void DrawBatchCross(const FVector& Loc, const FColor& Color, float Arm);

	bool GetCursorWorldPoint(FVector& OutPoint) const;
	bool ReadMeasureMousePos(FVector2D& OutPos) const;
	/** 在 XY 处从上往下打到可行走/地面（Normal.Z 足够大），禁止用 FocusZ 当最终高度 */
	bool SnapToGroundAtXY(float X, float Y, float HintZ, FVector& OutGround) const;
	FVector GetCameraLocation() const;
	float GetViewScale(const FVector& At) const;
	FVector Lift(const FVector& P) const;

	void RebuildWorldLabels();
	void ClearWorldLabels();
	UTextRenderComponent* SpawnWorldLabel(const FVector& Loc, const FString& Text, const FColor& Color);
	void UpdateLivePreviewLabel(const FVector& Loc, const FString& Text, const FColor& Color);
	void ClearLivePreviewLabel();

	static float VerticalDistanceMeters(const FVector& A, const FVector& B);
	static float PolygonAreaSqMetersXY(const TArray<FVector>& Points);
	static FBox MakePaddedBounds(const FBox& InBox, float MinExtentCm = 300.f);
	void NotifyWeb(const FString& Event, const TSharedPtr<FJsonObject>& Data) const;
	void LogStatus(const FString& Msg) const;

	UPROPERTY()
	TObjectPtr<ULineBatchComponent> LineBatch;

	UPROPERTY()
	TObjectPtr<ULineBatchComponent> GisLineBatch;

	void EnsureGisBatch();

	EMeasureMode Mode = EMeasureMode::None;
	TArray<FVector> PendingPoints;
	TArray<FMeasureVerticalRecord> VerticalRecords;
	TArray<FMeasureAreaRecord> AreaRecords;

	/** 橡胶筋用：光标短暂丢命中时沿用上一帧 */
	mutable bool bHasCachedCursor = false;
	mutable FVector CachedCursorWorld = FVector::ZeroVector;

	/** 游走高光相位 0~1 */
	float TravelPhase = 0.f;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextRenderComponent>> WorldLabels;

	UPROPERTY(Transient)
	TObjectPtr<UTextRenderComponent> LivePreviewLabel;
};
