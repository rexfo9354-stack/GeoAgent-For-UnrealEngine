#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FocusTargetInterface.h"
#include "POITypes.h"
#include "POIActor.generated.h"

class UWidgetComponent;
class USceneComponent;
class UBillboardComponent;
class USphereComponent;
class UTexture2D;

/** 电力业务 POI 类型 */
UENUM(BlueprintType)
enum class EPowerPOIType : uint8
{
	Generic UMETA(DisplayName = "通用"),
	Substation UMETA(DisplayName = "变电站"),
	Transformer UMETA(DisplayName = "变压器"),
	SwitchGear UMETA(DisplayName = "开关柜/断路器"),
	Tower UMETA(DisplayName = "杆塔"),
	Feeder UMETA(DisplayName = "馈线/线路"),
	Meter UMETA(DisplayName = "电表/计量点"),
	BusBar UMETA(DisplayName = "母线"),
	Capacitor UMETA(DisplayName = "电容器"),
	Generator UMETA(DisplayName = "发电机/电源"),
	Load UMETA(DisplayName = "负荷点"),
	FaultPoint UMETA(DisplayName = "故障点"),
	Custom UMETA(DisplayName = "自定义")
};

/** 场景标记类别：兴趣点 / 摄像头（Web「标记」筛选） */
UENUM(BlueprintType)
enum class EPOIMarkerKind : uint8
{
	Auto UMETA(DisplayName = "自动识别"),
	Interest UMETA(DisplayName = "兴趣点"),
	Camera UMETA(DisplayName = "摄像头")
};

/** 运行状态（电力运维） */
UENUM(BlueprintType)
enum class EPowerPOIStatus : uint8
{
	Unknown UMETA(DisplayName = "未知"),
	Normal UMETA(DisplayName = "正常运行"),
	Alarm UMETA(DisplayName = "告警"),
	Fault UMETA(DisplayName = "故障"),
	Maintenance UMETA(DisplayName = "检修"),
	Offline UMETA(DisplayName = "停运")
};

/** POI 文字编排方向 */
UENUM(BlueprintType)
enum class EPOITextDirection : uint8
{
	Horizontal UMETA(DisplayName = "水平"),
	Vertical UMETA(DisplayName = "垂直")
};

/** 水平对齐（左 / 中 / 右） */
UENUM(BlueprintType)
enum class EPOIHorizontalAlign : uint8
{
	Left UMETA(DisplayName = "左对齐"),
	Center UMETA(DisplayName = "居中"),
	Right UMETA(DisplayName = "右对齐")
};

/** 垂直对齐（顶 / 中 / 底） */
UENUM(BlueprintType)
enum class EPOIVerticalAlign : uint8
{
	Top UMETA(DisplayName = "顶对齐"),
	Center UMETA(DisplayName = "居中"),
	Bottom UMETA(DisplayName = "底对齐")
};

/** POI 标记文字样式（细节面板中作为可展开子项） */
USTRUCT(BlueprintType)
struct FPOIMarkerTextStyle
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "文字编排"))
	EPOITextDirection Direction = EPOITextDirection::Horizontal;

	// —— 主标题 ——
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "标题字号", ClampMin = "6", ClampMax = "72"))
	float TitleFontSize = 11.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "标题字色"))
	FLinearColor TitleColor = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "主标题行距", ClampMin = "0.5", ClampMax = "3.0"))
	float TitleLineHeight = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "主标题水平对齐"))
	EPOIHorizontalAlign TitleHorizontalAlign = EPOIHorizontalAlign::Center;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "主标题垂直对齐"))
	EPOIVerticalAlign TitleVerticalAlign = EPOIVerticalAlign::Center;

	/** 左、上、右、下 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "主标题边距"))
	FMargin TitlePadding = FMargin(0.f);

	// —— 副标题 ——
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "显示副标题"))
	bool bShowSubtitle = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "副标题", EditCondition = "bShowSubtitle", EditConditionHides))
	FText Subtitle = FText::FromString(TEXT("副标题"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "副标题字号", ClampMin = "6", ClampMax = "72", EditCondition = "bShowSubtitle", EditConditionHides))
	float SubtitleFontSize = 8.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "副标题字色", EditCondition = "bShowSubtitle", EditConditionHides))
	FLinearColor SubtitleColor = FLinearColor(0.9f, 0.92f, 0.95f, 0.95f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "副标题行距", ClampMin = "0.5", ClampMax = "3.0", EditCondition = "bShowSubtitle", EditConditionHides))
	float SubtitleLineHeight = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "副标题水平对齐", EditCondition = "bShowSubtitle", EditConditionHides))
	EPOIHorizontalAlign SubtitleHorizontalAlign = EPOIHorizontalAlign::Center;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "副标题垂直对齐", EditCondition = "bShowSubtitle", EditConditionHides))
	EPOIVerticalAlign SubtitleVerticalAlign = EPOIVerticalAlign::Center;

	/** 左、上、右、下 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "副标题边距", EditCondition = "bShowSubtitle", EditConditionHides))
	FMargin SubtitlePadding = FMargin(0.f);
};

/** POI设置 → POI显示 */
USTRUCT(BlueprintType)
struct FIPOIDisplaySettings
{
	GENERATED_BODY()

	/** 默认显示：运行时初始是否显示；false 时 Web 筛选也无法打开 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "默认显示"))
	bool bShowPOIInScene = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "显示名称"))
	FText DisplayName = FText::FromString(TEXT("兴趣点"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "POI图标"))
	TObjectPtr<UTexture2D> MarkerIcon;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "图标颜色"))
	FLinearColor MarkerColor = FLinearColor(0.15f, 0.75f, 1.f, 0.95f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "显示文字"))
	bool bShowLabel = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "显示图标"))
	bool bShowIcon = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "图标尺寸"))
	FVector2D IconSize = FVector2D(36.f, 36.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "控件尺寸"))
	FVector2D WidgetDrawSize = FVector2D(120.f, 96.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "屏幕点击半径", ClampMin = "8"))
	float ScreenHitRadius = 40.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "搜索关键字"))
	FString SearchKeywords;

	/** —— 标签预览（所见即所得）—— */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "编辑器所见即所得"))
	bool bEditorWysiwygPreview = true;

	/** 开启后：锚点/尺寸/距离缩放与运行时 Screen 标签一致（推荐） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "预览与运行一致", EditCondition = "bEditorWysiwygPreview"))
	bool bWysiwygMatchRuntime = true;

	/** 仅「预览与运行一致」关闭时使用的固定预览缩放 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "手动预览缩放", ClampMin = "0.01", ClampMax = "5.0", EditCondition = "bEditorWysiwygPreview && !bWysiwygMatchRuntime", EditConditionHides))
	float EditorPreviewScale = 0.35f;

	/**
	 * 飞停/参考距离处的世界缩放基数（实际大小）。偏小/偏大时调此项。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "世界缩放基数", ClampMin = "0.01", ClampMax = "20.0"))
	float WysiwygRuntimeWorldScale = 2.8f;

	/**
	 * 满尺寸参考距离：相机距此距离时标签为「原来大小」(100%)。
	 * 建议与「飞向臂长」接近。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "满尺寸参考距离", ClampMin = "100"))
	float MarkerFullSizeDistance = 1600.f;

	/** 远处屏幕占比下限：0.2 = 不低于原来大小的 20%（仅远处触底，不阻止跟随场景缩小到该值） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "最小缩放比例", ClampMin = "0.05", ClampMax = "1.0"))
	float MinMarkerScale = 0.2f;

	/** 已弃用：跟随场景时不再限制近处放大；保留字段仅兼容旧资产 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "最大缩放比例(未使用)", ClampMin = "1.0", ClampMax = "50.0"))
	float MaxMarkerScale = 50.f;

	/**
	 * 可选。双击 POI 标签时，相机按该模型包围盒取景（看点=盒中心，臂长按尺寸自适应）。
	 * 留空则仍飞向标签位置 +「POI相机 → 飞向臂长」。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "关联模型"))
	TObjectPtr<AActor> AssociatedModel;

	/** 仅在填写了关联模型时生效：包围盒取景边距（越大框得越远） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "关联模型取景边距", ClampMin = "1.05", ClampMax = "3.0", EditCondition = "AssociatedModel != nullptr"))
	float AssociatedModelFramePadding = 1.45f;

	/**
	 * 双击跳转到本 POI 时，是否隐藏关联模型。
	 * 切换到其他 POI 时会先恢复上一个被隐藏的关联模型；若新 POI 也勾选则再隐藏其关联模型。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "跳转后隐藏关联模型", EditCondition = "AssociatedModel != nullptr"))
	bool bHideAssociatedModelOnFlyTo = false;
};

/** POI设置 → POI相机 */
USTRUCT(BlueprintType)
struct FIPOICameraSettings
{
	GENERATED_BODY()

	/** 双击飞向后的弹簧臂长度（越大越远）。默认对齐较开阔的俯瞰距离 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "飞向臂长", ClampMin = "50"))
	float PreferredArmLength = 1600.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "飞入方式"))
	EPOIFlyInStyle FlyInStyle = EPOIFlyInStyle::StraightThenArc;

	/** 飞入时长（秒）。0 = 按距离自动计算 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "飞入时长", ClampMin = "0.0", ClampMax = "30.0"))
	float FlyInDuration = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "直线段比例", ClampMin = "0.1", ClampMax = "0.95", EditCondition = "FlyInStyle == EPOIFlyInStyle::StraightThenArc", EditConditionHides))
	float FlyStraightPortion = 0.75f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "弧线侧向幅度", ClampMin = "0.0", ClampMax = "2.0", EditCondition = "FlyInStyle == EPOIFlyInStyle::StraightThenArc || FlyInStyle == EPOIFlyInStyle::FullArc", EditConditionHides))
	float FlyArcLateralFactor = 1.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "弧线抬升", ClampMin = "0.0", ClampMax = "1.0", EditCondition = "FlyInStyle == EPOIFlyInStyle::StraightThenArc || FlyInStyle == EPOIFlyInStyle::FullArc", EditConditionHides))
	float FlyArcHeightFactor = 0.15f;
};

/**
 * POI设置 → POI状态
 * 告警/故障/检修/停运 可单独指定图标；留空则沿用「POI显示 → POI图标」。
 * 正常/未知始终使用默认 POI图标，不影响原有呈现。
 */
USTRUCT(BlueprintType)
struct FIPOIStatusSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "告警图标"))
	TObjectPtr<UTexture2D> AlarmIcon;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "故障图标"))
	TObjectPtr<UTexture2D> FaultIcon;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "检修图标"))
	TObjectPtr<UTexture2D> MaintenanceIcon;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "停运图标"))
	TObjectPtr<UTexture2D> OfflineIcon;
};

/** POI设置 → 电力业务 */
USTRUCT(BlueprintType)
struct FIPOIPowerSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "设备类型"))
	EPowerPOIType PowerType = EPowerPOIType::Generic;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "运行状态"))
	EPowerPOIStatus PowerStatus = EPowerPOIStatus::Normal;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "设备编号"))
	FString DeviceId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "资产编码"))
	FString AssetCode;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "电压等级"))
	FString VoltageLevel = TEXT("10kV");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "所属变电站"))
	FString StationName;

	/** 关联楼层建筑前缀，如 Object7 → Object7_001..012；双击飞向后弹出楼层面板 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "关联建筑ID"))
	FString BuildingId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "间隔/间隔名"))
	FString BayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "馈线/线路名"))
	FString FeederName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "额定容量(kVA)", ClampMin = "0"))
	float RatedCapacityKVA = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "当前负载(%)", ClampMin = "0", ClampMax = "200"))
	float LoadPercent = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "是否带电"))
	bool bEnergized = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "备注", MultiLine = "true"))
	FString PowerRemark;

	/** 异常状态（告警/故障/检修/停运）时标签上下浮动幅度（世界单位，脚点不动） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "状态浮动幅度", ClampMin = "0", ClampMax = "500"))
	float StatusBobAmplitude = 120.f;

	/** 状态浮动频率（Hz） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "状态浮动频率", ClampMin = "0.1", ClampMax = "4"))
	float StatusBobFrequency = 1.35f;
};

/**
 * 兴趣点：屏幕图标 + 可配置文字/图标 + 电力业务属性。
 * 编辑器所见即所得：World 空间预览；可选「预览与运行一致」（锚点+距离缩放对齐 PIE Screen 标签）。
 * 运行时 Screen 空间，按相机距离缩放。
 */
UCLASS(Blueprintable, BlueprintType, ClassGroup = (POI), meta = (DisplayName = "POI Actor", PrioritizeCategories = "POI设置"))
class GAMEBASE_API APOIActor : public AActor, public IFocusTarget
{
	GENERATED_BODY()

public:
	APOIActor();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostRegisterAllComponents() override;
	virtual void PostLoad() override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
	virtual void PostEditChangeChainProperty(FPropertyChangedChainEvent& PropertyChangedEvent) override;
	virtual bool ShouldTickIfViewportsOnly() const override;
#endif

	/** 置顶：设置项声明在组件之前，细节面板中位于 PickSphere 等组件分类上方 */
	/** 业务图层类别（视频/动环/消防…）；可在工程类别库中新增 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "POI设置", meta = (DisplayName = "业务类别", GetOptions = "GetMarkerCategoryOptions", DisplayPriority = 0))
	FString MarkerCategory;

	/** 标记形态：兴趣点 / 摄像头；自动=按名称/Tag 识别 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "POI设置", meta = (DisplayName = "标记形态", DisplayPriority = 1))
	EPOIMarkerKind MarkerKind = EPOIMarkerKind::Auto;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "POI设置", meta = (DisplayName = "POI显示", DisplayPriority = 2))
	FIPOIDisplaySettings Display;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "POI设置", meta = (DisplayName = "POI文字", DisplayPriority = 3))
	FPOIMarkerTextStyle TextStyle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "POI设置", meta = (DisplayName = "POI相机", DisplayPriority = 4))
	FIPOICameraSettings Camera;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "POI设置", meta = (DisplayName = "POI状态", DisplayPriority = 5))
	FIPOIStatusSettings StatusIcons;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "POI设置", meta = (DisplayName = "电力业务", DisplayPriority = 6))
	FIPOIPowerSettings Power;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "POI组件", meta = (DisplayName = "Root"))
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "POI组件", meta = (DisplayName = "PickSphere"))
	TObjectPtr<USphereComponent> PickSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "POI组件", meta = (DisplayName = "MarkerWidget"))
	TObjectPtr<UWidgetComponent> MarkerWidget;

#if WITH_EDITORONLY_DATA
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "POI组件", meta = (DisplayName = "EditorSprite"))
	TObjectPtr<UBillboardComponent> EditorSprite;
#endif

	UFUNCTION(BlueprintPure, Category = "POI设置|POI显示")
	float GetCurrentMarkerScale() const { return CurrentMarkerScale; }

	UFUNCTION(BlueprintPure, Category = "POI设置|POI显示")
	float GetScaledScreenHitRadius() const;

	/**
	 * 光标是否点中本 POI（屏幕圆 + 世界射线双通道）。
	 * OutScore：越小越优先。
	 */
	bool TryCursorHit(const APlayerController* PC, const FVector2D& ScreenPos, float& OutScore) const;

	/** 标签拾取世界中心 */
	FVector GetMarkerWorldPickCenter() const;

	/** 屏幕外接圆（辅助）；真正点击请用 TryCursorHit */
	bool GetMarkerScreenHit(const APlayerController* PC, FVector2D& OutCenter, float& OutRadius) const;

	/** 可选关联模型（POI显示）；未配置返回 nullptr */
	UFUNCTION(BlueprintPure, Category = "POI设置|POI显示")
	AActor* GetAssociatedModel() const;

	/** 取关联模型世界包围盒；未配置或无效返回 false */
	UFUNCTION(BlueprintPure, Category = "POI设置|POI显示")
	bool TryGetAssociatedModelBounds(FBox& OutBox) const;

	virtual float GetPreferredArmLength_Implementation() const override;

	UFUNCTION(BlueprintCallable, Category = "POI设置")
	void RefreshMarkerAppearance();

	/** 按运行状态取图标；未配置状态图标时回退 Display.MarkerIcon */
	UFUNCTION(BlueprintPure, Category = "POI设置|POI状态")
	UTexture2D* ResolveMarkerIconForStatus(EPowerPOIStatus InStatus) const;

	/** 兼容旧调用：World POI 始终显示，不再因网页叠加隐藏 */
	UFUNCTION(BlueprintCallable, Category = "POI设置")
	void SetMarkerHiddenForWebOverlay(bool bHideForOverlay);

	/** 解析后的标记类别（含 Auto 识别） */
	UFUNCTION(BlueprintPure, Category = "POI设置")
	EPOIMarkerKind GetEffectiveMarkerKind() const;

	/** 编辑器 POI显示 + Web 筛选 综合结果 */
	UFUNCTION(BlueprintPure, Category = "POI设置|POI显示")
	bool ShouldShowMarkerInScene() const;

	/** 按 ShouldShowMarkerInScene 刷新 Widget 显隐 */
	UFUNCTION(BlueprintCallable, Category = "POI设置|POI显示")
	void ApplySceneVisibility();

	/** Web 标记筛选：运行时隐藏（不写回 Display.bShowPOIInScene） */
	UFUNCTION(BlueprintCallable, Category = "POI设置")
	void SetHiddenByMarkerFilter(bool bHideMarker);

	/** 对场景内全部 POI 按类别独立显隐（摄像头 / 兴趣点可分别开关） */
	UFUNCTION(BlueprintCallable, Category = "POI设置")
	static void ApplyMarkerVisibilityToWorld(UWorld* World, bool bShowCamera, bool bShowInterest);

	/** 对场景内全部 POI 按业务图层显隐（视频/动环/消防/安防/在线监测） */
	UFUNCTION(BlueprintCallable, Category = "POI设置")
	static void ApplyMarkerLayerVisibilityToWorld(
		UWorld* World,
		const TMap<FString, bool>& LayerStates,
		bool bForceShowAll);

	/** 解析 POI 所属业务图层（优先 MarkerCategory，否则 Tag / 关键字） */
	UFUNCTION(BlueprintPure, Category = "POI设置")
	TArray<FString> GetEffectiveMarkerLayers() const;

	/** Details 下拉：工程业务类别库 */
	UFUNCTION()
	static TArray<FString> GetMarkerCategoryOptions();

	/** 兼容旧筛选：ALL / CAMERA / INTEREST（互斥），内部转独立显隐 */
	UFUNCTION(BlueprintCallable, Category = "POI设置")
	static void ApplyMarkerKindFilterToWorld(UWorld* World, FName FilterType);

	/**
	 * 网页/UDT 推送运行状态。
	 * NewLoadPercent &lt; 0：不改负载；bUpdateSubtitle=true 时写入 NewSubtitle。
	 */
	UFUNCTION(BlueprintCallable, Category = "POI设置|电力业务")
	void ApplyRuntimePowerUpdate(
		EPowerPOIStatus NewStatus,
		bool bNewEnergized,
		float NewLoadPercent = -1.f,
		bool bUpdateSubtitle = false,
		const FString& NewSubtitle = TEXT(""));

	UFUNCTION(BlueprintPure, Category = "POI设置|电力业务")
	FString GetPowerTypeDisplayName() const;

	UFUNCTION(BlueprintPure, Category = "POI设置|电力业务")
	FString GetPowerStatusDisplayName() const;

	UFUNCTION(BlueprintPure, Category = "POI设置")
	FString BuildSearchBlob() const;

	UFUNCTION(BlueprintPure, Category = "POI设置")
	FString BuildSubtitleLine() const;

private:
	bool IsEditorWysiwygContext() const;
	bool TryGetPreviewCameraLocation(FVector& OutLocation) const;
	float ComputeMarkerDistanceScale(const FVector& CameraLocation) const;
	void ConfigureMarkerSpace();
	/** World 空间：距离缩放 + 朝向相机（像素流可见；Screen 控件进不了关卡编辑器流） */
	void UpdateMarkerWorldTransform();
	void UpdateMarkerDistanceScale();
	void UpdateEditorWysiwygPreviewTransform();
	void BindMarkerOwnerPlayer();
	/** 异常状态时标签在脚点上方上下浮动 */
	void UpdateMarkerStatusBob(float DeltaTime);
	void ApplyMarkerBobLocation();
	static bool ShouldBobForStatus(EPowerPOIStatus Status);
	/** 将重构前扁平字段迁入 Display/Camera/Power（恢复图标等丢失数据） */
	void MigrateLegacyFlatProperties();
	void RegisterDeviceIdWithUDT();
	void UnregisterDeviceIdFromUDT();
	FName RegisteredDeviceId;

	float CurrentMarkerScale = 1.f;
	float MarkerBobPhase = 0.f;
	float MarkerBobOffsetZ = 0.f;

	/** 网页 HTML 叠加开启时持续隐藏 World 标签（防止 ConfigureMarkerSpace/Tick 刷新又显示） */
	bool bMarkerHiddenForWebOverlay = false;

	/** Web「标记」筛选隐藏 */
	bool bHiddenByMarkerFilter = false;

	/**
	 * 以下字段仅用于加载旧资产（属性名必须与重构前一致）。
	 * 不显示在细节面板；PostLoad 迁入嵌套结构后清空。
	 */
	UPROPERTY()
	FText DisplayName;
	UPROPERTY()
	FText Subtitle;
	UPROPERTY()
	TObjectPtr<UTexture2D> MarkerIcon;
	UPROPERTY()
	FLinearColor MarkerColor = FLinearColor(0.f, 0.f, 0.f, 0.f);
	UPROPERTY()
	bool bShowLabel = true;
	UPROPERTY()
	bool bShowIcon = true;
	UPROPERTY()
	FVector2D IconSize = FVector2D::ZeroVector;
	UPROPERTY()
	FVector2D WidgetDrawSize = FVector2D::ZeroVector;
	UPROPERTY()
	float ScreenHitRadius = 0.f;
	UPROPERTY()
	FString SearchKeywords;
	UPROPERTY()
	bool bEditorWysiwygPreview = true;
	UPROPERTY()
	float EditorPreviewScale = 0.f;
	UPROPERTY()
	float MarkerFullSizeDistance = 0.f;
	UPROPERTY()
	float MinMarkerScale = 0.f;
	UPROPERTY()
	float MaxMarkerScale = 0.f;
	UPROPERTY()
	float PreferredArmLength = 0.f;
	UPROPERTY()
	EPOIFlyInStyle FlyInStyle = EPOIFlyInStyle::UseCameraDefault;
	UPROPERTY()
	float FlyInDuration = -1.f;
	UPROPERTY()
	float FlyStraightPortion = 0.f;
	UPROPERTY()
	float FlyArcLateralFactor = 0.f;
	UPROPERTY()
	float FlyArcHeightFactor = 0.f;
	UPROPERTY()
	EPowerPOIType PowerType = EPowerPOIType::Generic;
	UPROPERTY()
	EPowerPOIStatus PowerStatus = EPowerPOIStatus::Unknown;
	UPROPERTY()
	FString DeviceId;
	UPROPERTY()
	FString AssetCode;
	UPROPERTY()
	FString VoltageLevel;
	UPROPERTY()
	FString StationName;
	UPROPERTY()
	FString BayName;
	UPROPERTY()
	FString FeederName;
	UPROPERTY()
	float RatedCapacityKVA = -1.f;
	UPROPERTY()
	float LoadPercent = -1.f;
	UPROPERTY()
	bool bEnergized = true;
	UPROPERTY()
	FString PowerRemark;
	UPROPERTY()
	bool bLegacyFlatMigrated = false;
};
