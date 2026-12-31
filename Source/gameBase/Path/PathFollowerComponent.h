#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "Components/ActorComponent.h"
#include "Engine/Scene.h"
#include "PathFollowerComponent.generated.h"

class APathSplineActor;
class AActor;
class APlayerController;
class USplineComponent;
class USpringArmComponent;
class UCameraComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

UENUM(BlueprintType)
enum class EPathThermalPalette : uint8
{
	Ironbow UMETA(DisplayName = "铁红 Ironbow"),
	WhiteHot UMETA(DisplayName = "白热 WhiteHot"),
	BlackHot UMETA(DisplayName = "黑热 BlackHot")
};

UENUM(BlueprintType)
enum class EPathVisionEffectMode : uint8
{
	Visible UMETA(DisplayName = "可见光"),
	Thermal UMETA(DisplayName = "热成像"),
	Infrared UMETA(DisplayName = "红外"),
	Ultraviolet UMETA(DisplayName = "紫外")
};

/** Web 机载 SceneCapture 曝光模式（项目 ExtendDefaultLuminanceRange=True 时 Min/Max 单位为 EV100） */
UENUM(BlueprintType)
enum class EPathDronePreviewExposureMode : uint8
{
	Manual UMETA(DisplayName = "Manual（推荐）"),
	Histogram UMETA(DisplayName = "Histogram")
};

/**
 * 巡视时主场景（BPC_Pawn）视角模式。
 * FreeOrbit=现有自由轨道；其余为附加模式，不改变机载小窗推流逻辑。
 */
UENUM(BlueprintType)
enum class EPathPatrolViewMode : uint8
{
	FreeOrbit UMETA(DisplayName = "自由轨道"),
	BirdEye UMETA(DisplayName = "鸟瞰模式"),
	ChaseFollow UMETA(DisplayName = "跟随模式"),
	FirstPerson UMETA(DisplayName = "机载第一人称")
};

/** 强制 FOV + 视觉后处理（仅在机载抢主视角时作用于玩家相机）。 */
UCLASS(NotBlueprintable)
class UPathFollowerFovCameraModifier : public UCameraModifier
{
	GENERATED_BODY()

public:
	float ForcedHorizontalFOV = 90.f;
	bool bForceFOV = false;

	EPathVisionEffectMode VisionMode = EPathVisionEffectMode::Visible;
	float VisionIntensity = 1.f;
	EPathThermalPalette ThermalPalette = EPathThermalPalette::Ironbow;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> ThermalBlendable;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> InfraredBlendable;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> UltravioletBlendable;

	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;

private:
	void ApplyVisionPostProcess(FMinimalViewInfo& InOutPOV) const;
};

// 未实现/无效 — EPathFollowerAgentType
// UENUM(BlueprintType)
// enum class EPathFollowerAgentType : uint8
// {
// 	Drone UMETA(DisplayName = "Drone"),
// 	GroundRobot UMETA(DisplayName = "GroundRobot"),
// 	Quadruped UMETA(DisplayName = "Quadruped"),
// 	Human UMETA(DisplayName = "Human"),
// 	SceneCamera UMETA(DisplayName = "SceneCamera")
// };

UENUM(BlueprintType)
enum class EPathFollowerMovementMode : uint8
{
	FreeFlight UMETA(DisplayName = "自由飞行"),
	GroundFollow UMETA(DisplayName = "贴地跟随"),
	NavMeshPathing UMETA(DisplayName = "导航网格(暂同贴地)")
};

/** 立体巡视通道：无人机 / 机器人 / 人物漫游 三者解耦，互不命中 */
UENUM(BlueprintType)
enum class EPathPatrolKind : uint8
{
	Auto UMETA(DisplayName = "自动推断"),
	UAV UMETA(DisplayName = "无人机巡视"),
	Robot UMETA(DisplayName = "机器人巡视"),
	Walk UMETA(DisplayName = "人物漫游")
};

UENUM(BlueprintType)
enum class EPathFollowerOrientationMode : uint8
{
	FollowTangent UMETA(DisplayName = "跟随切线"),
	FixedCustom UMETA(DisplayName = "自定义朝向"),
	YawOnly UMETA(DisplayName = "保持水平(仅偏航)")
};

UENUM(BlueprintType)
enum class EPathFollowerStartParam : uint8
{
	ByRatio UMETA(DisplayName = "按比例 0-1"),
	ByDistance UMETA(DisplayName = "按距离 cm")
};

UENUM(BlueprintType)
enum class EPathFollowerLoopMode : uint8
{
	Once UMETA(DisplayName = "一次"),
	Loop UMETA(DisplayName = "循环"),
	PingPong UMETA(DisplayName = "往返")
};

// 未实现/无效 — EPathFollowerCameraMode
// UENUM(BlueprintType)
// enum class EPathFollowerCameraMode : uint8
// {
// 	FirstPerson UMETA(DisplayName = "FirstPerson"),
// 	ThirdPerson UMETA(DisplayName = "ThirdPerson"),
// 	BirdsEye UMETA(DisplayName = "BirdsEye")
// };

UENUM(BlueprintType)
enum class EPathCameraPayload : uint8
{
	Custom UMETA(DisplayName = "自定义"),
	ZenmuseH20_Zoom UMETA(DisplayName = "禅思H20 变焦"),
	ZenmuseH20_Wide UMETA(DisplayName = "禅思H20 广角"),
	ZenmuseH20T_Thermal UMETA(DisplayName = "禅思H20T 热成像"),
	ZenmuseH30_Zoom UMETA(DisplayName = "禅思H30 变焦"),
	Mavic4Pro_Main UMETA(DisplayName = "Mavic4Pro 主摄")
};

USTRUCT(BlueprintType)
struct FPathDwellPoint
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "启用停留"))
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "样条点索引", ClampMin = "0"))
	int32 SplinePointIndex = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "停留时间(秒)", ClampMin = "0"))
	float DwellTime = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "朝向目标(POI/Mesh等)"))
	TObjectPtr<AActor> LookAtTarget;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "朝向混合时间", ClampMin = "0"))
	float LookBlendTime = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "对焦变焦时间", ClampMin = "0"))
	float FocusBlendTime = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "调整相机PTZ"))
	bool bAdjustCamera = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "视距(cm)", ClampMin = "0", EditCondition = "bAdjustCamera"))
	float CameraDistance = 400.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "PTZ俯仰", EditCondition = "bAdjustCamera"))
	float CameraPitch = -20.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "PTZ偏航", EditCondition = "bAdjustCamera"))
	float CameraYaw = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "恢复飞行位姿时间", ClampMin = "0"))
	float RestoreBlendTime = 1.5f;
};

UENUM()
enum class EPathDwellPhase : uint8
{
	None,
	Settle,
	LookBlend,
	FocusBlend,
	Hold,
	RestoreBlend
};

UCLASS(ClassGroup = (Path), meta = (BlueprintSpawnableComponent, DisplayName = "PathFollowerComponent"))
class GAMEBASE_API UPathFollowerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPathFollowerComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Agent", meta = (DisplayName = "绑定模型"))
	TObjectPtr<AActor> BoundAgent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Agent", meta = (DisplayName = "显示视锥体"))
	bool bShowCameraFrustum = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Agent", meta = (DisplayName = "相机负载"))
	EPathCameraPayload CameraPayload = EPathCameraPayload::ZenmuseH20_Zoom;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Agent", meta = (DisplayName = "变焦倍率 0广角-1长焦", ClampMin = "0", ClampMax = "1", UIMin = "0", UIMax = "1", EditCondition = "CameraPayload==EPathCameraPayload::ZenmuseH20_Zoom || CameraPayload==EPathCameraPayload::ZenmuseH30_Zoom"))
	float CameraZoomAlpha = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Agent", meta = (DisplayName = "当前视场角DFOV", EditCondition = "CameraPayload==EPathCameraPayload::Custom"))
	float CustomCameraDFOV = 66.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Agent", meta = (DisplayName = "云台俯仰最小"))
	float GimbalPitchMin = -120.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Agent", meta = (DisplayName = "云台俯仰最大"))
	float GimbalPitchMax = 30.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Agent", meta = (DisplayName = "云台偏航最小"))
	float GimbalYawMin = -320.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Agent", meta = (DisplayName = "云台偏航最大"))
	float GimbalYawMax = 320.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Agent", meta = (DisplayName = "同步FOV到相机组件"))
	bool bSyncPayloadFovToCamera = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Agent", meta = (DisplayName = "按目标距离自动变焦"))
	bool bAutoZoomByTargetDistance = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Agent", meta = (DisplayName = "目标特征尺寸(cm)", ClampMin = "1", EditCondition = "bAutoZoomByTargetDistance"))
	float AutoZoomSubjectSizeCm = 200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Agent", meta = (DisplayName = "目标画面占比", ClampMin = "0.05", ClampMax = "1", UIMin = "0.05", UIMax = "1", EditCondition = "bAutoZoomByTargetDistance"))
	float AutoZoomFillRatio = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Agent", meta = (DisplayName = "变焦插值速度", ClampMin = "0.1", EditCondition = "bAutoZoomByTargetDistance"))
	float AutoZoomSpeed = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Agent", meta = (DisplayName = "视锥远端倍率", ClampMin = "1", EditCondition = "bAutoZoomByTargetDistance"))
	float AutoZoomFrustumOvershoot = 1.05f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Agent", meta = (DisplayName = "视锥延伸到目标", EditCondition = "bAutoZoomByTargetDistance"))
	bool bExtendFrustumToTarget = true;

	/**
	 * 使用机载相机视角（编辑器/PIE 调试用）：
	 * - 勾选后会抢走玩家主视角到机体相机（Details 变更 / EditorToggle）。
	 * - Web「开启机载视角」不需要勾选此项：运行时由 PATH_RENDER DRONE_VIEW 控制，
	 *   只把机载画面推到网页「视区内画面」，不抢像素流主画面。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Agent", meta=(DisplayName="使用机载相机视角"))
	bool bUseDroneCameraView = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Agent", meta=(DisplayName="对焦时自动切机载视角"))
	bool bAutoDroneViewOnFocus = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Agent", meta=(DisplayName="视角切换混合时间", ClampMin="0"))
	float DroneViewBlendTime = 0.35f;

	/** 巡视主视角模式（Web 弹窗 / 编辑器可切；默认自由轨道=现有行为） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Agent", meta=(DisplayName="跟随/鸟瞰/机载视角模式"))
	EPathPatrolViewMode PatrolViewMode = EPathPatrolViewMode::FreeOrbit;

	/** 鸟瞰：相对样条包围盒顶面的高度(cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Agent",
		meta=(DisplayName="鸟瞰高度偏移(cm)", ClampMin="100", ToolTip="鸟瞰模式生效；可随时设置"))
	float BirdEyeHeightOffsetCm = 2500.f;

	/** 跟随：机体后方距离(cm)，默认 5m */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Agent",
		meta=(DisplayName="跟随后方距离(cm)", ClampMin="50", ToolTip="跟随模式：相机在机体后方距离。可随时设置，切到跟随后生效"))
	float ChaseFollowBackCm = 500.f;

	/** 跟随：机体上方距离(cm)，默认 2m */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Agent",
		meta=(DisplayName="跟随上方距离(cm)", ClampMin="0", ToolTip="跟随模式：相机在机体上方距离。可随时设置，切到跟随后生效"))
	float ChaseFollowUpCm = 200.f;

	/** 鸟瞰/跟随时主相机位姿插值速度 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Agent", meta=(DisplayName="视角跟随插值速度", ClampMin="0.1"))
	float PatrolViewInterpSpeed = 6.f;

	/** Web 机载预览推流分辨率（宽）——过大易超 DataChannel 被丢弃 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|WebPreview", meta=(DisplayName="Web预览宽度", ClampMin="160", ClampMax="640"))
	int32 DronePreviewWidth = 320;

	/** Web 机载预览推流分辨率（高） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|WebPreview", meta=(DisplayName="Web预览高度", ClampMin="90", ClampMax="360"))
	int32 DronePreviewHeight = 180;

	/** Web 机载预览帧率（编辑器联调建议 1；拖拽时自动暂停） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|WebPreview", meta=(DisplayName="Web预览帧率", ClampMin="1", ClampMax="5"))
	float DronePreviewFps = 1.f;

	/** SceneCapture 曝光方式。扩展亮度范围下推荐 Manual。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|WebPreview", meta=(DisplayName="曝光模式"))
	EPathDronePreviewExposureMode DronePreviewExposureMode = EPathDronePreviewExposureMode::Manual;

	/** 关闭物理相机曝光（UE5 SceneCapture 发暗常见原因，建议保持勾选） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|WebPreview", meta=(DisplayName="关闭物理相机EV"))
	bool bDronePreviewDisablePhysicalCameraExposure = true;

	/** 曝光补偿（EV stops，0=中性；画面偏暗可试 0.5~2） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|WebPreview", meta=(DisplayName="曝光补偿 Bias", ClampMin="-5", ClampMax="5"))
	float DronePreviewExposureBias = 0.f;

	/**
	 * Min EV100（扩展亮度范围开启时）。
	 * 与 Max 相同则锁定曝光；UE5 正常档常用 0；旧错误写法 1 会极暗。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|WebPreview", meta=(DisplayName="Min EV100", ClampMin="-10", ClampMax="20"))
	float DronePreviewMinEV100 = 0.f;

	/** Max EV100；建议与 Min 相同以锁定 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|WebPreview", meta=(DisplayName="Max EV100", ClampMin="-10", ClampMax="20"))
	float DronePreviewMaxEV100 = 0.f;

	/** SceneCapture 是否开 Lumen 全局光照（关了室内/间接光会暗） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|WebPreview", meta=(DisplayName="启用Lumen GI"))
	bool bDronePreviewEnableLumen = true;

	/** SceneCapture 是否开天空光 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|WebPreview", meta=(DisplayName="启用天空光"))
	bool bDronePreviewEnableSkyLight = true;

	/** 机载预览 / 详情面板视觉模式（默认可见光；特效仅作用于机载小窗，不改主场景） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Vision", meta=(DisplayName="视觉模式"))
	EPathVisionEffectMode VisionMode = EPathVisionEffectMode::Visible;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Vision", meta=(DisplayName="特效强度", ClampMin="0", ClampMax="1", UIMin="0", UIMax="1"))
	float VisionEffectIntensity = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Vision", meta=(DisplayName="热成像色板"))
	EPathThermalPalette ThermalPalette = EPathThermalPalette::Ironbow;

	/** 可选：自定义热成像后处理材质；为空则用内置色调映射。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Vision", meta=(DisplayName="热成像后处理材质"))
	TSoftObjectPtr<UMaterialInterface> ThermalPostProcessMaterial;

	/** 可选：自定义红外后处理材质；为空则用内置色调映射。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Vision", meta=(DisplayName="红外后处理材质"))
	TSoftObjectPtr<UMaterialInterface> InfraredPostProcessMaterial;

	/** 可选：自定义紫外后处理材质；为空则用内置紫蓝伪彩。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Vision", meta=(DisplayName="紫外后处理材质"))
	TSoftObjectPtr<UMaterialInterface> UltravioletPostProcessMaterial;

	// 未实现/无效
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Agent", meta = (DisplayName = "Agent Type"))
	// EPathFollowerAgentType AgentType = EPathFollowerAgentType::Drone;

	// 未实现/无效
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Agent", meta = (DisplayName = "Bound Actor Class"))
	// TSubclassOf<AActor> BoundAgentClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Path", meta = (DisplayName = "路径样条"))
	TObjectPtr<APathSplineActor> PathSpline;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|StartPose", meta = (DisplayName = "起飞定位方式"))
	EPathFollowerStartParam StartParamMode = EPathFollowerStartParam::ByRatio;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|StartPose", meta = (DisplayName = "起飞位置比例", ClampMin = "0", ClampMax = "1", UIMin = "0", UIMax = "1"))
	float StartRatio = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|StartPose", meta = (DisplayName = "起飞距离(cm)", ClampMin = "0"))
	float StartDistance = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|StartPose", meta = (DisplayName = "朝向偏移"))
	FRotator OrientationOffset = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|StartPose", meta = (DisplayName = "自定义朝向"))
	FRotator CustomFacing = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|StartPose", meta = (DisplayName = "位姿偏移"))
	FTransform SpawnOffset = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Movement", meta = (DisplayName = "自动开始沿样条移动"))
	bool bAutoStartFollow = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Movement", meta = (DisplayName = "移动模式"))
	EPathFollowerMovementMode MovementMode = EPathFollowerMovementMode::FreeFlight;

	/**
	 * 立体巡视通道（与 Web pathType 对齐）。
	 * Auto：先看 PathId / 机体名（Walk、Robot/Car、UAV/Drone），再看移动模式。
	 * 不要只靠 FreeFlight 判断无人机——机器人默认也是 FreeFlight，会被误判成无人机。
	 * 建议显式设 UAV / Robot / Walk。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Movement", meta = (DisplayName = "巡视通道"))
	EPathPatrolKind PatrolKind = EPathPatrolKind::Auto;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Movement", meta = (DisplayName = "速度(cm/s)", ClampMin = "0"))
	float Speed = 500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Movement", meta = (DisplayName = "加减速时间(秒)", ClampMin = "0"))
	float AccelTime = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Movement", meta = (DisplayName = "前瞻水平最小距离"))
	float LookAheadMinHorizontalCm = 50.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Movement", meta = (DisplayName = "停留接近减速距离", ClampMin = "0"))
	float DwellApproachDistance = 400.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Movement", meta = (DisplayName = "停留停稳速度", ClampMin = "0"))
	float DwellStopSpeed = 15.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Movement", meta = (DisplayName = "停稳后再对焦等待(秒)", ClampMin = "0"))
	float DwellSettleTime = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Movement", meta = (DisplayName = "贴地检测通道"))
	TEnumAsByte<ECollisionChannel> GroundTraceChannel = ECC_Visibility;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Movement", meta = (DisplayName = "离地高度偏移"))
	float GroundOffset = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Orientation", meta = (DisplayName = "朝向模式"))
	EPathFollowerOrientationMode OrientationMode = EPathFollowerOrientationMode::YawOnly;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Orientation", meta = (DisplayName = "转向速度", ClampMin = "0"))
	float TurnSpeed = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Orientation", meta = (DisplayName = "垂直段判定", ClampMin = "0", ClampMax = "1"))
	float VerticalSegmentDot = 0.82f;

	// 未实现/无效
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Orientation", meta = (DisplayName = "Anim Driven"))
	// bool bAnimDriven = true;

	// 未实现/无效
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Orientation", meta = (DisplayName = "Blend Space"))
	// TObjectPtr<UBlendSpace> LocomotionBlendSpace;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Loop", meta = (DisplayName = "循环模式"))
	EPathFollowerLoopMode LoopMode = EPathFollowerLoopMode::Once;

	// 未实现/无效 — Camera Mode group (CameraBlendTime kept in Dwell)
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Camera", meta = (DisplayName = "Camera Mode"))
	// EPathFollowerCameraMode CameraMode = EPathFollowerCameraMode::ThirdPerson;
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Camera", meta = (DisplayName = "FP Offset"))
	// FVector FirstPersonOffset = FVector(0.f, 0.f, 20.f);
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Camera", meta = (DisplayName = "TP Distance", ClampMin = "0"))
	// float ThirdPersonDistance = 400.f;
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Camera", meta = (DisplayName = "TP Height"))
	// float ThirdPersonHeight = 150.f;
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Camera", meta = (DisplayName = "TP Camera Lag"))
	// bool bThirdPersonCameraLag = true;
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Camera", meta = (DisplayName = "BirdsEye Height"))
	// float BirdsEyeHeight = 2000.f;
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Camera", meta = (DisplayName = "BirdsEye Pitch"))
	// float BirdsEyePitch = -80.f;
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Camera", meta = (DisplayName = "BirdsEye Follow Agent"))
	// bool bBirdsEyeFollowAgent = true;
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Camera", meta = (DisplayName = "Web Can Switch Camera"))
	// bool bCamSwitchableFromWeb = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Dwell", meta = (DisplayName = "相机过渡时间(秒)", ClampMin = "0"))
	float CameraBlendTime = 0.6f;

	// 未实现/无效
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Arrival", meta = (DisplayName = "Acceptance Radius", ClampMin = "0"))
	// float AcceptanceRadius = 50.f;

	// 与停留减速重复
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Arrival", meta = (DisplayName = "Corner Slow Down"))
	// bool bCornerSlowDown = true;
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Arrival", meta = (DisplayName = "Corner Radius", ClampMin = "0"))
	// float CornerRadius = 120.f;

	// 未实现/无效
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Avoidance", meta = (DisplayName = "RVO Avoidance"))
	// bool bRvoAvoidance = true;
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Avoidance", meta = (DisplayName = "Avoidance Radius", ClampMin = "0"))
	// float AvoidanceRadius = 80.f;
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Avoidance", meta = (DisplayName = "Avoidance Weight", ClampMin = "0", ClampMax = "1"))
	// float AvoidanceWeight = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Dwell", meta = (DisplayName = "停留点列表", TitleProperty = "SplinePointIndex"))
	TArray<FPathDwellPoint> DwellPoints;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Dwell", meta = (DisplayName = "停留触发半径", ClampMin = "1"))
	float DwellTriggerRadius = 80.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Dwell", meta = (DisplayName = "显示停留点标记"))
	bool bShowDwellMarkers = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Dwell", meta = (DisplayName = "停留标记半径", ClampMin = "1"))
	float DwellMarkerRadius = 40.f;

	// 未实现/无效 — keep bDebugVelocity
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Debug", meta = (DisplayName = "Debug Path"))
	// bool bDebugPath = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Debug", meta = (DisplayName = "调试速度箭头"))
	bool bDebugVelocity = false;

	/**
	 * 视锥挂在机体根上，可用下方偏移/朝向调整。
	 * 机器人/人物：建议勾选，并把偏移设到车头/人脸（默认 180,0,70）。
	 * 无人机：默认请关，沿用机体云台相机；若勾选，请把偏移改成接近 (0,0,0)，勿用车头默认值。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Debug", meta = (DisplayName = "视锥使用独立挂点", EditCondition = "bShowCameraFrustum"))
	bool bUseDedicatedPatrolCamera = false;

	/** 相对机体根：X 前、Y 右、Z 上（cm）。机器人把门挪到车头时用 (180,0,70)。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Debug", meta = (DisplayName = "视锥位置偏移(cm)", EditCondition = "bShowCameraFrustum"))
	FVector AgentCameraOffset = FVector(180.f, 0.f, 70.f);

	/** 相对机体根。保持 0 则视锥朝向行驶方向；只拧镜头时改 Z（Yaw）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Debug", meta = (DisplayName = "视锥朝向", EditCondition = "bShowCameraFrustum"))
	FRotator AgentCameraRotation = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Debug", meta=(DisplayName="手动设置视锥尺寸", EditCondition="bShowCameraFrustum"))
	bool bManualFrustumSize = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Debug", meta=(DisplayName="视锥远端长度(cm)", ClampMin="10", EditCondition="bShowCameraFrustum"))
	float CameraFrustumLength = 1500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Debug", meta=(DisplayName="视锥远端宽度(cm)", ClampMin="1", EditCondition="bShowCameraFrustum && bManualFrustumSize"))
	float CameraFrustumFarWidth = 1600.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Debug", meta=(DisplayName="视锥远端高度(cm)", ClampMin="1", EditCondition="bShowCameraFrustum && bManualFrustumSize"))
	float CameraFrustumFarHeight = 900.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Debug", meta=(DisplayName="视锥近端距离(cm)", ClampMin="1", EditCondition="bShowCameraFrustum"))
	float CameraFrustumNearDistance = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Debug", meta=(DisplayName="视锥颜色", EditCondition="bShowCameraFrustum"))
	FColor CameraFrustumColor = FColor(0, 200, 255);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PathFollower|Debug", meta=(DisplayName="视锥线宽", ClampMin="0.5", EditCondition="bShowCameraFrustum"))
	float CameraFrustumThickness = 2.f;

	// 未实现/无效
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Replication", meta = (DisplayName = "Replicated"))
	// bool bReplicatedMovement = false;
	// UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PathFollower|Replication", meta = (DisplayName = "Net Update Frequency", ClampMin = "1"))
	// float NetUpdateFrequency = 10.f;

	AActor* ResolveBoundAgent() const;
	APathSplineActor* ResolvePathSpline() const;

	float ResolveStartDistanceAlongSpline() const;

	UFUNCTION(BlueprintCallable, Category = "PathFollower|Agent")
	bool PlaceAgentAtConfiguredStart();

	UFUNCTION(BlueprintCallable, Category = "PathFollower|Agent")
	bool PlaceAgentOnSpline(float DistanceAlongSpline = 0.f);

	UFUNCTION(CallInEditor, Category = "PathFollower|Agent", meta = (DisplayName = "应用起飞位姿"))
	void EditorPlaceAgentOnSpline();

	/**
	 * @param bEnable 开/关
	 * @param bStealPlayerView true=切换玩家主视角（编辑器属性）；false=仅推 Web 预览（网页按钮）
	 */
	UFUNCTION(BlueprintCallable, Category="PathFollower|Agent")
	void SetDroneCameraView(bool bEnable, bool bStealPlayerView = true);

	UFUNCTION(CallInEditor, Category="PathFollower|Agent", meta=(DisplayName="切换机载相机视角"))
	void EditorToggleDroneCameraView();

	UFUNCTION(BlueprintCallable, Category="PathFollower|Agent")
	bool IsUsingDroneCameraView() const;

	/** 巡视主视角：自由轨道 / 鸟瞰 / 跟随 / 机载第一人称（不影响小窗 JPEG 推流） */
	UFUNCTION(BlueprintCallable, Category="PathFollower|Agent")
	void SetPatrolViewMode(EPathPatrolViewMode Mode);

	UFUNCTION(BlueprintPure, Category="PathFollower|Agent")
	EPathPatrolViewMode GetPatrolViewMode() const { return PatrolViewMode; }

	/** 是否正在向 Web 推送机载预览帧 */
	UFUNCTION(BlueprintPure, Category="PathFollower|Agent")
	bool IsDronePreviewStreaming() const { return bDronePreviewStreaming; }

	/**
	 * 控制机体 + 航线 + 视锥 是否在游戏中可见。
	 * 默认 BeginPlay 为隐藏；Web「无人机巡视」SHOW_SCENE 时再打开。
	 */
	UFUNCTION(BlueprintCallable, Category = "PathFollower|Agent")
	void SetContentVisibleInGame(bool bVisible);

	/** Web：机体与航线可分别开关（编辑器样条显示不受影响） */
	void SetContentVisibleSplit(bool bShowAgents, bool bShowPaths);

	UFUNCTION(BlueprintPure, Category = "PathFollower|Agent")
	bool IsContentVisibleInGame() const { return bContentVisibleInGame; }

	/** 在 BoundAgent（无人机/汽车）上确保有相机，供视锥与车载/机载推流使用 */
	UFUNCTION(BlueprintCallable, Category = "PathFollower|Agent")
	UCameraComponent* EnsureBoundAgentCamera();

	UFUNCTION(BlueprintCallable, Category = "PathFollower|Vision")
	void SetVisionMode(EPathVisionEffectMode Mode);

	UFUNCTION(BlueprintCallable, Category = "PathFollower|Vision")
	void SetThermalVision(bool bEnable);

	UFUNCTION(BlueprintCallable, Category = "PathFollower|Vision")
	void SetInfraredVision(bool bEnable);

	UFUNCTION(BlueprintCallable, Category = "PathFollower|Vision")
	void SetUltravioletVision(bool bEnable);

	UFUNCTION(BlueprintCallable, Category = "PathFollower|Vision")
	void ClearVisionEffects();

	UFUNCTION(BlueprintPure, Category = "PathFollower|Vision")
	EPathVisionEffectMode GetActiveVisionEffectMode() const;

	UFUNCTION(CallInEditor, Category = "PathFollower|Vision", meta = (DisplayName = "切换热成像特效"))
	void EditorToggleThermalVision();

	UFUNCTION(CallInEditor, Category = "PathFollower|Vision", meta = (DisplayName = "切换红外特效"))
	void EditorToggleInfraredVision();

	UFUNCTION(CallInEditor, Category = "PathFollower|Vision", meta = (DisplayName = "切换紫外特效"))
	void EditorToggleUltravioletVision();

	UFUNCTION(BlueprintCallable, Category = "PathFollower|Movement")
	void StartFollow();

	UFUNCTION(BlueprintCallable, Category = "PathFollower|Movement")
	void StopFollow();

	UFUNCTION(BlueprintCallable, Category = "PathFollower|Movement")
	void PauseFollow();

	UFUNCTION(BlueprintCallable, Category = "PathFollower|Movement")
	void ResumeFollow();

	/** 停止并回到样条起飞点（Web「归位」） */
	UFUNCTION(BlueprintCallable, Category = "PathFollower|Movement")
	void GoHome();

	UFUNCTION(BlueprintPure, Category = "PathFollower|Movement")
	bool IsFollowing() const;

	UFUNCTION(BlueprintPure, Category = "PathFollower|Movement")
	bool IsPaused() const { return bPaused; }

	UFUNCTION(BlueprintPure, Category = "PathFollower|Movement")
	float GetCurrentDistance() const;

	/** +1 沿线正向，-1 反向（PingPong）；样条箭头流动方向用 */
	UFUNCTION(BlueprintPure, Category = "PathFollower|Movement")
	float GetTravelDirection() const { return TravelDirection; }

	UFUNCTION(CallInEditor, Category = "PathFollower|Dwell", meta = (DisplayName = "从样条填充停留点"))
	void EditorFillDwellPointsFromSpline();

	void ApplyCameraPayloadPreset();
	float ResolveCurrentDFOV() const;
	void ClampGimbalRotator(FRotator& InOut) const;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

private:
	// Tick stays enabled for dwell marker visualization; movement is gated by bIsFollowing.
	bool bIsFollowing = false;
	bool bPaused = false;
	/** 机体/航线是否已由 Web 巡视打开；默认 false=隐藏 */
	bool bContentVisibleInGame = false;
	float CurrentDistance = 0.f;
	float CurrentSpeed = 0.f;
	float TravelDirection = 1.f;
	FVector CachedAgentScale = FVector::OneVector;

	EPathDwellPhase DwellPhase = EPathDwellPhase::None;
	int32 ActiveDwellIndex = INDEX_NONE;
	float DwellPhaseTime = 0.f;
	TSet<int32> ConsumedDwellIndices;

	float SavedFlightArmLength = 0.f;
	float SavedFlightCamPitch = 0.f;
	float SavedFlightCamYaw = 0.f;
	bool bHasSavedCamera = false;

	FRotator DwellLookAtRot = FRotator::ZeroRotator;
	FRotator DwellFlightRot = FRotator::ZeroRotator;
	bool bUseLookAtOverride = false;
	FRotator LookAtOverrideRot = FRotator::ZeroRotator;

	float RuntimeFrustumFarCm = 0.f;
	float SavedFlightZoomAlpha = 0.f;
	float FocusTargetZoomAlpha = 0.f;
	bool bDwellOpticsRestored = false;

	bool bDroneViewActive = false;
	bool bAutoEnteredDroneView = false;
	bool bDronePreviewStreaming = false;
	bool bDronePreviewReadBusy = false;
	TWeakObjectPtr<AActor> CachedPlayerViewTarget;
	TWeakObjectPtr<UCameraComponent> RuntimeDroneCamera;
	TWeakObjectPtr<UPathFollowerFovCameraModifier> FovModifier;
	TWeakObjectPtr<UCameraComponent> VisionBlendableCamera;
	TObjectPtr<UMaterialInstanceDynamic> ThermalVisionMID;
	TObjectPtr<UMaterialInstanceDynamic> InfraredVisionMID;
	TObjectPtr<UMaterialInstanceDynamic> UltravioletVisionMID;
	TObjectPtr<USceneCaptureComponent2D> DronePreviewCapture;
	TObjectPtr<UTextureRenderTarget2D> DronePreviewRT;
	FTimerHandle DronePreviewTimerHandle;
	FTimerHandle DronePreviewReadDelayHandle;

	/** 鸟瞰锚点（样条包围盒顶心）；进入 BirdEye 时计算 */
	bool bBirdEyeAnchorValid = false;
	FVector BirdEyeAnchor = FVector::ZeroVector;

	/** 跟随模式：平滑后的“机尾后方”水平单位方向（由机→相机），避免拐弯时目标点横跳 */
	bool bChaseCamBackDirValid = false;
	FVector ChaseCamBackDir = -FVector::ForwardVector;

	void ApplyPlayerViewTarget(bool bDroneView);
	APlayerController* ResolveLocalPlayerController() const;
	UCameraComponent* EnsureDroneViewCamera();
	void EnsureFovModifier();
	void ReleaseFovModifier();
	void EnsureDronePreviewCapture();
	void StartDronePreviewStreaming();
	void StopDronePreviewStreaming();
	void PushDronePreviewFrame();
	void FinishDronePreviewFrameRead();
	void NotifyWebDroneViewState(bool bEnabled, bool bPreviewStreaming);
	void TickPatrolViewMode(float DeltaTime);
	void RefreshBirdEyeAnchor();
	class ABPC_Pawn* ResolveOrbitPawn() const;
	void ApplyVisionPostProcess();
	void ApplyVisionToSceneCapture();
	void ApplyBuiltinVisionColorGrade(FPostProcessSettings& PPS, EPathVisionEffectMode Mode, float Intensity) const;
	/** 机载小窗读回像素后强制色调（保证 Web 视区内画面可见光/热/红外/紫外可区分） */
	void RemapDronePreviewColors(TArray<FColor>& Colors) const;
	static FString VisionModeToWebString(EPathVisionEffectMode Mode);
	void ClearVisionBlendablesFromCamera(UCameraComponent* Camera);
	UCameraComponent* ResolveVisionTargetCamera() const;
	UMaterialInterface* ResolveVisionMaterial(EPathVisionEffectMode Mode);
	UMaterialInstanceDynamic* GetOrCreateVisionMID(EPathVisionEffectMode Mode);

	void GetPayloadOptics(float& OutWideDFOV, float& OutTeleDFOV, float& OutFocalMin, float& OutFocalMax, float& OutSensorDiag, bool& OutCanZoom) const;
	float DFOVFromFocalMm(float FocalMm, float SensorDiagMm) const;
	float FocalFromDFOV(float DFOVDeg, float SensorDiagMm) const;
	bool GetCameraEyeLocation(FVector& OutLoc) const;
	float ComputeDesiredZoomAlphaForTarget(AActor* Target) const;
	void ApplyZoomAlpha(float TargetAlpha, float DeltaTime);
	void UpdateAutoZoom(float DeltaTime);

	bool ApplyAgentTransformAtDistance(float DistanceAlongSpline, float DeltaTime, bool bSnapRotation);
	float ComputeTargetSpeed(USplineComponent* Spline, float Dist) const;
	FVector ComputeLookAheadDirection(float Dist, USplineComponent* Spline) const;
	FRotator ComputeFlightRotationAtDistance(float DistanceAlongSpline, USplineComponent* Spline) const;

	int32 FindUpcomingDwellIndex(USplineComponent* Spline, float Dist) const;
	int32 FindDwellReadyToStart(USplineComponent* Spline, float Dist) const;
	void BeginDwell(int32 DwellArrayIndex);
	void TickDwell(float DeltaTime, AActor* Agent, USplineComponent* Spline);
	void EndDwellAndResume();
	void CaptureFlightCamera(AActor* Agent);
	void ApplyDwellCamera(AActor* Agent, const FPathDwellPoint& Pt, float DeltaTime);
	void RestoreFlightCamera(AActor* Agent, const FPathDwellPoint& Pt, float DeltaTime);
	USpringArmComponent* FindAgentSpringArm(AActor* Agent) const;
	UCameraComponent* FindAgentCamera(AActor* Agent) const;
	UCameraComponent* FindPreferredAgentCamera(AActor* Agent) const;
	bool WantsDedicatedPatrolCamera() const;
	void ApplyDedicatedPatrolCameraPose(UCameraComponent* Camera, AActor* Agent) const;
	FRotator ComputeLookAtRotation(AActor* Agent, AActor* Target) const;
	float GetCameraInterpSpeed() const;
	void DrawDwellMarkers(USplineComponent* Spline) const;
	void DrawCameraFrustum() const;
	void SyncPayloadFovToCamera();
	float DiagonalFovToHorizontalFov(float DiagonalFovDeg, float AspectRatio) const;
};
