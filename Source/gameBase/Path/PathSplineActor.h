#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/SplineComponent.h"
#include "PathSplineActor.generated.h"

class USplineMeshComponent;
class UStaticMesh;
class UMaterialInterface;
class UMaterialInstanceDynamic;

UENUM(BlueprintType)
enum class EPathSplinePointType : uint8
{
	Curve UMETA(DisplayName = "曲线 Curve"),
	Linear UMETA(DisplayName = "直线 Linear"),
	Constant UMETA(DisplayName = "常量 Constant"),
	CurveClamped UMETA(DisplayName = "钳制曲线 CurveClamped"),
	CurveCustomTangent UMETA(DisplayName = "自定义切线 CurveCustomTangent")
};

/** 运行时航线视觉样式 */
UENUM(BlueprintType)
enum class EPathSplineVisualStyle : uint8
{
	/** 橙色 Debug 折线（轻量） */
	DebugLine UMETA(DisplayName = "调试折线"),
	/** 圆柱管道 + 方向箭头流动 */
	Pipe UMETA(DisplayName = "管道"),
	/** 扁平环带/平面带 + 方向箭头流动 */
	FlatRibbon UMETA(DisplayName = "平面环形")
};

/** 颜色主题（管道底色 / 箭头色） */
UENUM(BlueprintType)
enum class EPathSplineFlowMaterialPreset : uint8
{
	OrangeStripe UMETA(DisplayName = "橙黄"),
	CyanFlow UMETA(DisplayName = "青色箭头(推荐)"),
	GreenDash UMETA(DisplayName = "绿色"),
	BlueArrow UMETA(DisplayName = "蓝色箭头"),
	MagentaPulse UMETA(DisplayName = "品红"),
	WhiteRing UMETA(DisplayName = "白色"),
	Custom UMETA(DisplayName = "自定义颜色")
};

UCLASS(Blueprintable)
class GAMEBASE_API APathSplineActor : public AActor
{
	GENERATED_BODY()

public:
	APathSplineActor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	UFUNCTION(BlueprintCallable, Category = "SplineComponent")
	USplineComponent* GetPathSpline() const { return Spline; }

	UFUNCTION(BlueprintCallable, Category = "SplineComponent")
	void ApplySplineSettings();

	UFUNCTION(BlueprintCallable, Category = "SplineComponent")
	void RebuildFromPoints(const TArray<FVector>& WorldPoints, bool bClosed);

	UFUNCTION(BlueprintCallable, Category = "SplineComponent")
	void SetPathVisible(bool bVisible);

	UFUNCTION(BlueprintCallable, Category = "SplineComponent")
	void RebuildStyledPath();

	UFUNCTION(BlueprintCallable, Category = "SplineComponent")
	void ClearStyledPath();

	UFUNCTION(BlueprintCallable, Category = "SplineComponent")
	void ApplyFlowPresetDefaults();

	UFUNCTION(CallInEditor, BlueprintCallable, Category = "SplineComponent")
	void EditorAddPoint();

	UFUNCTION(CallInEditor, BlueprintCallable, Category = "SplineComponent")
	void EditorInsertPointOnLastSegment();

	UFUNCTION(CallInEditor, BlueprintCallable, Category = "SplineComponent")
	void EditorApplyDefaultTypeToAllPoints();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SplineComponent", meta = (DisplayName = "Spline 组件"))
	TObjectPtr<USplineComponent> Spline;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SplineComponent", meta = (DisplayName = "Path Id"))
	FName PathId = TEXT("Path_01");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SplineComponent", meta = (DisplayName = "Closed Loop"))
	bool bClosedLoop = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SplineComponent", meta = (DisplayName = "Reparam Steps Per Segment", ClampMin = "1", ClampMax = "100"))
	int32 ReparamStepsPerSegment = 10;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SplineComponent", meta = (DisplayName = "Stationary Endpoints"))
	bool bStationaryEndpoints = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SplineComponent", meta = (DisplayName = "点插值类型"))
	EPathSplinePointType DefaultPointType = EPathSplinePointType::Curve;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SplineComponent", meta = (DisplayName = "Visible In Game"))
	bool bVisibleInGame = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SplineComponent", meta = (DisplayName = "Duration"))
	float Duration = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SplineComponent", meta = (DisplayName = "Add Point Spacing", ClampMin = "10"))
	float EditorAddPointSpacing = 300.f;

	// ——— 样式（PathStyle：编辑器 Tab「样式设置」专用，勿加 EditConditionHides）———

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathStyle", meta = (DisplayName = "运行时样式"))
	EPathSplineVisualStyle VisualStyle = EPathSplineVisualStyle::FlatRibbon;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathStyle", meta = (DisplayName = "调试线粗细", ClampMin = "0.1"))
	float RuntimeDebugThickness = 6.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathStyle", meta = (DisplayName = "调试线颜色"))
	FColor RuntimeDebugColor = FColor(255, 140, 0);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathStyle", meta = (DisplayName = "颜色主题"))
	EPathSplineFlowMaterialPreset FlowMaterialPreset = EPathSplineFlowMaterialPreset::CyanFlow;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathStyle", meta = (DisplayName = "自定义主色"))
	FLinearColor TubeColor = FLinearColor(0.15f, 0.75f, 1.f, 0.9f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathStyle", meta = (DisplayName = "管道/环带网格"))
	TObjectPtr<UStaticMesh> TubeMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathStyle", meta = (DisplayName = "自定义材质"))
	TObjectPtr<UMaterialInterface> TubeMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathStyle", meta = (DisplayName = "管道半径(cm)", ClampMin = "1"))
	float TubeRadiusCm = 40.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathStyle", meta = (DisplayName = "环带宽度(cm)", ClampMin = "10"))
	float RibbonWidthCm = 120.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathStyle", meta = (DisplayName = "环带厚度(cm)", ClampMin = "1"))
	float RibbonThicknessCm = 8.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathStyle", meta = (DisplayName = "网格段长(cm)", ClampMin = "50"))
	float TubeSegmentLengthCm = 250.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathStyle", meta = (DisplayName = "显示流动箭头"))
	bool bShowFlowArrows = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathStyle", meta = (DisplayName = "箭头数量", ClampMin = "2", ClampMax = "64"))
	int32 FlowArrowCount = 12;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathStyle", meta = (DisplayName = "箭头尺寸(cm)", ClampMin = "20"))
	float FlowArrowSizeCm = 80.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathStyle", meta = (DisplayName = "箭头线宽", ClampMin = "1"))
	float FlowArrowThickness = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathStyle", meta = (DisplayName = "流动速度", ClampMin = "0"))
	float FlowSpeed = 0.55f;

protected:
	void DrawDebugPathLine() const;
	void DrawFlowArrows() const;
	void TickStyledPath(float DeltaTime);
	UStaticMesh* ResolveTubeMesh() const;
	UMaterialInterface* ResolveTubeMaterial() const;
	float ResolveTravelDirectionSign() const;
	FLinearColor ResolveArrowColor() const;
	FLinearColor ResolvePathBaseColor() const;

	/** 兼容旧名 */
	void RebuildFlowTube() { RebuildStyledPath(); }
	void ClearFlowTube() { ClearStyledPath(); }
	void TickFlowMaterial(float DeltaTime) { TickStyledPath(DeltaTime); }

	UPROPERTY(Transient)
	TArray<TObjectPtr<USplineMeshComponent>> TubeMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> TubeMIDs;

	float FlowOffset = 0.f;
	float LastStyledRebuildAttemptTime = -1000.f;
};
