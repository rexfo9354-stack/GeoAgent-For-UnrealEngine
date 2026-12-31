#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "POIBoundCameraComponent.generated.h"

class UCameraComponent;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class UTextRenderComponent;

UENUM(BlueprintType)
enum class EPOIBoundCameraPayload : uint8
{
	Custom UMETA(DisplayName = "自定义"),
	ZenmuseH20_Zoom UMETA(DisplayName = "禅思H20 变焦"),
	ZenmuseH20_Wide UMETA(DisplayName = "禅思H20 广角"),
	ZenmuseH20T_Thermal UMETA(DisplayName = "禅思H20T 热成像"),
	ZenmuseH30_Zoom UMETA(DisplayName = "禅思H30 变焦"),
	Hikvision_RGB_Zoom UMETA(DisplayName = "海康RGB 变焦"),
	Panorama_360 UMETA(DisplayName = "全景360")
};

UENUM(BlueprintType)
enum class EPOIBoundCameraDeviceKind : uint8
{
	Gun UMETA(DisplayName = "枪机"),
	Dome UMETA(DisplayName = "球机"),
	Panorama UMETA(DisplayName = "全景"),
	Drone UMETA(DisplayName = "无人机机载")
};

UENUM()
enum class EPOIBoundCameraSelfCheckPhase : uint8
{
	None,
	YawToMax,
	YawToMin,
	YawToFactory,
	PitchToMax,
	PitchToMin,
	ReturnHome
};

UENUM()
enum class EPOIBoundCameraCruisePhase : uint8
{
	None,
	Moving,
	Dwelling
};

USTRUCT(BlueprintType)
struct GAMEBASE_API FPOICameraPreset
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "编号", ClampMin = "1"))
	int32 Index = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "名称"))
	FString DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "偏航"))
	float Yaw = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "俯仰"))
	float Pitch = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "变焦Alpha", ClampMin = "0", ClampMax = "1"))
	float ZoomAlpha = 0.f;

	/** 预览画面打点坐标 (0~1，左上为原点)，仅编辑器标注用 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "预览点U", ClampMin = "0", ClampMax = "1"))
	float MarkerU = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "预览点V", ClampMin = "0", ClampMax = "1"))
	float MarkerV = 0.5f;

	/** 场景中打点世界坐标（预览点击射线命中） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "场景打点"))
	FVector MarkerWorld = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "已有场景打点"))
	bool bHasWorldMarker = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "已设置"))
	bool bValid = false;
};

UCLASS(ClassGroup = (POI), meta = (BlueprintSpawnableComponent, DisplayName = "POI绑定相机"))
class GAMEBASE_API UPOIBoundCameraComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPOIBoundCameraComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "显示视锥体"))
	bool bShowCameraFrustum = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "设备类型"))
	EPOIBoundCameraDeviceKind DeviceKind = EPOIBoundCameraDeviceKind::Dome;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "设备名称"))
	FString DeviceDisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "在线"))
	bool bDeviceOnline = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "相机负载"))
	EPOIBoundCameraPayload CameraPayload = EPOIBoundCameraPayload::Hikvision_RGB_Zoom;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "变焦倍率 0广角-1长焦", ClampMin = "0", ClampMax = "1", UIMin = "0", UIMax = "1", EditCondition = "CameraPayload==EPOIBoundCameraPayload::ZenmuseH20_Zoom || CameraPayload==EPOIBoundCameraPayload::ZenmuseH30_Zoom || CameraPayload==EPOIBoundCameraPayload::Hikvision_RGB_Zoom"))
	float CameraZoomAlpha = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "最大变焦倍率", ClampMin = "1"))
	float ZoomMaxFactor = 20.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "当前视场角DFOV", EditCondition = "CameraPayload==EPOIBoundCameraPayload::Custom"))
	float CustomCameraDFOV = 66.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "云台俯仰"))
	float GimbalPitch = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "云台偏航"))
	float GimbalYaw = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "云台俯仰最小"))
	float GimbalPitchMin = -120.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "云台俯仰最大"))
	float GimbalPitchMax = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "云台偏航最小"))
	float GimbalYawMin = -320.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "云台偏航最大"))
	float GimbalYawMax = 320.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|自检", meta = (DisplayName = "出厂俯仰"))
	float FactoryHomePitch = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|自检", meta = (DisplayName = "出厂偏航"))
	float FactoryHomeYaw = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|自检", meta = (DisplayName = "偏航角速度(度/秒)", ClampMin = "1"))
	float SelfCheckYawSpeedDeg = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|自检", meta = (DisplayName = "俯仰角速度(度/秒)", ClampMin = "1"))
	float SelfCheckPitchSpeedDeg = 40.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|PTZ", meta = (DisplayName = "云台速度(度/秒)", ClampMin = "1"))
	float PanTiltSpeedDeg = 30.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|PTZ", meta = (DisplayName = "变焦点动速度", ClampMin = "0.01"))
	float ZoomNudgeSpeed = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|预置位", meta = (DisplayName = "预置位列表"))
	TArray<FPOICameraPreset> Presets;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|预置位", meta = (DisplayName = "当前预置位编号", ClampMin = "1"))
	int32 ActivePresetIndex = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|预置位", meta = (DisplayName = "预置位上限", ClampMin = "1", ClampMax = "300"))
	int32 MaxPresetCount = 256;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|巡航", meta = (DisplayName = "停留时间(秒)", ClampMin = "0.5", ClampMax = "120", UIMin = "0.5", UIMax = "60"))
	float CruiseDwellSeconds = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|巡航", meta = (DisplayName = "巡航云台速度(度/秒)", ClampMin = "1"))
	float CruiseMoveSpeedDeg = 40.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|巡航", meta = (DisplayName = "循环巡航"))
	bool bCruiseLoop = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|守望", meta = (DisplayName = "启用守望"))
	bool bEnableWatch = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|守望", meta = (DisplayName = "守望预置位", ClampMin = "1", EditCondition = "bEnableWatch"))
	int32 WatchPresetIndex = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|守望", meta = (DisplayName = "守望空闲秒", ClampMin = "1", EditCondition = "bEnableWatch"))
	float WatchIdleSeconds = 30.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "同步FOV到相机组件"))
	bool bSyncPayloadFovToCamera = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "按目标距离自动变焦"))
	bool bAutoZoomByTargetDistance = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "目标特征尺寸(cm)", ClampMin = "1", EditCondition = "bAutoZoomByTargetDistance"))
	float AutoZoomSubjectSizeCm = 200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "目标画面占比", ClampMin = "0.05", ClampMax = "1", UIMin = "0.05", UIMax = "1", EditCondition = "bAutoZoomByTargetDistance"))
	float AutoZoomFillRatio = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "变焦插值速度", ClampMin = "0.1", EditCondition = "bAutoZoomByTargetDistance"))
	float AutoZoomSpeed = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "视锥远端倍率", ClampMin = "1", EditCondition = "bAutoZoomByTargetDistance"))
	float AutoZoomFrustumOvershoot = 1.05f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机", meta = (DisplayName = "视锥延伸到目标", EditCondition = "bAutoZoomByTargetDistance"))
	bool bExtendFrustumToTarget = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|视锥", meta = (DisplayName = "视锥远端长度(cm)", ClampMin = "10", EditCondition = "bShowCameraFrustum"))
	float CameraFrustumLength = 2500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|视锥", meta = (DisplayName = "视锥近端距离(cm)", ClampMin = "1", EditCondition = "bShowCameraFrustum"))
	float CameraFrustumNearDistance = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|视锥", meta = (DisplayName = "视锥颜色", EditCondition = "bShowCameraFrustum"))
	FLinearColor CameraFrustumColor = FLinearColor(0.2f, 0.85f, 1.f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|视锥", meta = (DisplayName = "视锥线宽", ClampMin = "0.5", EditCondition = "bShowCameraFrustum"))
	float CameraFrustumThickness = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|视锥", meta = (DisplayName = "视锥上下左右用面", EditCondition = "bShowCameraFrustum"))
	bool bShowCameraFrustumFaces = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|视锥", meta = (DisplayName = "视锥面颜色", EditCondition = "bShowCameraFrustum && bShowCameraFrustumFaces"))
	FLinearColor CameraFrustumFaceColor = FLinearColor(0.2f, 0.85f, 1.f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|视锥", meta = (DisplayName = "视锥面透明度", ClampMin = "0.05", ClampMax = "1", UIMin = "0.05", UIMax = "1", EditCondition = "bShowCameraFrustum && bShowCameraFrustumFaces"))
	float CameraFrustumFaceOpacity = 0.22f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|视锥", meta = (DisplayName = "绘制上面", EditCondition = "bShowCameraFrustum && bShowCameraFrustumFaces"))
	bool bShowFrustumFaceTop = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|视锥", meta = (DisplayName = "绘制下面", EditCondition = "bShowCameraFrustum && bShowCameraFrustumFaces"))
	bool bShowFrustumFaceBottom = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|视锥", meta = (DisplayName = "绘制左面", EditCondition = "bShowCameraFrustum && bShowCameraFrustumFaces"))
	bool bShowFrustumFaceLeft = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "绑定相机|视锥", meta = (DisplayName = "绘制右面", EditCondition = "bShowCameraFrustum && bShowCameraFrustumFaces"))
	bool bShowFrustumFaceRight = true;

	UFUNCTION(BlueprintPure, Category = "绑定相机")
	float GetEffectiveDFOV() const;

	UFUNCTION(BlueprintPure, Category = "绑定相机")
	float GetZoomFactor() const;

	UFUNCTION(BlueprintCallable, Category = "绑定相机")
	void SetZoomFactor(float ZoomFactor);

	UFUNCTION(BlueprintCallable, Category = "绑定相机")
	UCameraComponent* FindOwnerCamera() const;

	UFUNCTION(BlueprintCallable, Category = "绑定相机")
	void ApplyFovToOwnerCamera();

	UFUNCTION(BlueprintCallable, Category = "绑定相机")
	FRotator GetEffectiveViewRotator() const;

	UFUNCTION(BlueprintCallable, Category = "绑定相机|预置位")
	bool SaveActivePreset(const FString& OptionalName);

	UFUNCTION(BlueprintCallable, Category = "绑定相机|预置位")
	bool GotoActivePreset(bool bInstant = true);

	UFUNCTION(BlueprintCallable, Category = "绑定相机|预置位")
	bool DeleteActivePreset();

	UFUNCTION(BlueprintCallable, Category = "绑定相机|预置位")
	bool GotoPresetByIndex(int32 PresetIndex, bool bInstant = true);

	/** 按预置位编号顺序组成巡航路径并启动（需至少 1 个已保存预置位） */
	UFUNCTION(BlueprintCallable, Category = "绑定相机|巡航")
	bool StartCruise();

	UFUNCTION(BlueprintCallable, Category = "绑定相机|巡航")
	void StopCruise();

	UFUNCTION(BlueprintPure, Category = "绑定相机|巡航")
	bool IsCruiseActive() const { return bCruiseActive; }

	UFUNCTION(BlueprintPure, Category = "绑定相机|巡航")
	FString GetCruiseStatusText() const;

	UFUNCTION(BlueprintCallable, Category = "绑定相机|巡航")
	void SetCruiseDwellSeconds(float Seconds);

	/** 由编辑器预览面板 Tick 调用，保证未开 Realtime 时也能巡航 */
	void TickCruise(float DeltaTime);

	UFUNCTION(BlueprintPure, Category = "绑定相机|预置位")
	TArray<FString> GetPresetOptionLabels() const;

	/** 分配下一个空闲预置编号（不写入姿态） */
	UFUNCTION(BlueprintCallable, Category = "绑定相机|预置位")
	int32 AddPresetIndex();

	/**
	 * 预览点击：记录待保存打点，并按点击位置转动云台/视锥（不新建预置位）。
	 * U/V 为 0~1（左上原点）。点「保存」后才写入预置位。
	 */
	UFUNCTION(BlueprintCallable, Category = "绑定相机|预置位")
	bool SetPendingPreviewClick(float U01, float V01);

	UFUNCTION(BlueprintCallable, Category = "绑定相机|预置位")
	void ClearPendingPreviewClick();

	UFUNCTION(BlueprintPure, Category = "绑定相机|预置位")
	bool HasPendingPreviewClick() const { return bPendingPreviewMarker; }

	/** 有待保存打点时：新建预置位并写入打点；否则保存当前选中预置位姿态/变焦 */
	UFUNCTION(BlueprintCallable, Category = "绑定相机|预置位")
	bool SavePresetFromUI(const FString& OptionalName);

	/** 将世界坐标投影到当前预览 NDC；在相机后方返回 false */
	UFUNCTION(BlueprintPure, Category = "绑定相机|预置位")
	bool ProjectWorldToPreviewNdc(const FVector& WorldPos, float& OutNdcX, float& OutNdcY) const;

	/** 将预置场景打点投影到当前预览 NDC（-1~1，右/上为正）；在相机后方返回 false */
	UFUNCTION(BlueprintPure, Category = "绑定相机|预置位")
	bool ProjectPresetToPreviewNdc(int32 PresetIndex, float& OutNdcX, float& OutNdcY) const;

	UFUNCTION(BlueprintPure, Category = "绑定相机|预置位")
	bool GetPendingPreviewClick(float& OutU01, float& OutV01, FVector& OutWorld) const;

#if WITH_EDITOR
	/** POI设置预览打开时显示该球机全部场景预置点 */
	void SetEditorPresetMarkersVisible(bool bVisible);
#endif

	UFUNCTION(BlueprintCallable, Category = "绑定相机|PTZ")
	void SetPanTiltNudge(float YawDir, float PitchDir);

	UFUNCTION(BlueprintCallable, Category = "绑定相机|PTZ")
	void SetZoomNudge(float ZoomDir);

	/** 按住变焦时由 UI Tick 直接驱动（不依赖组件 Tick，编辑器面板也能持续变焦） */
	UFUNCTION(BlueprintCallable, Category = "绑定相机|PTZ")
	void ApplyZoomNudgeDelta(float ZoomDir, float DeltaTime);

	UFUNCTION(BlueprintCallable, Category = "绑定相机|PTZ")
	void StopAllNudge();

	UFUNCTION(BlueprintCallable, Category = "绑定相机|PTZ")
	void ResetToFactoryHome();

	/**
	 * 预览画面点击对中：NdcX/NdcY 为画面归一化坐标（-1..1，中心为0，右/上为正）。
	 * 仅球机有意义；按当前视场把点击点转到画面中心。
	 */
	UFUNCTION(BlueprintCallable, Category = "绑定相机|PTZ")
	bool AimFromPreviewNdc(float NdcX, float NdcY);

	UFUNCTION(CallInEditor, BlueprintCallable, Category = "绑定相机|自检", meta = (DisplayName = "一键云台自检"))
	void StartEditorSelfCheck();

	UFUNCTION(CallInEditor, BlueprintCallable, Category = "绑定相机|自检", meta = (DisplayName = "停止云台自检"))
	void StopEditorSelfCheck();

	UFUNCTION(BlueprintPure, Category = "绑定相机|自检")
	bool IsSelfCheckActive() const { return bSelfCheckActive; }

	UFUNCTION(BlueprintPure, Category = "绑定相机")
	bool SupportsPtzPad() const { return DeviceKind == EPOIBoundCameraDeviceKind::Dome; }

#if WITH_EDITOR
	void EnsureEditorPreviewCapture();
	void ReleaseEditorPreviewCapture();
	void UpdateEditorPreviewCapture();
	void ApplyEditorPreviewCaptureSettings();
	UTextureRenderTarget2D* GetEditorPreviewRT() const { return EditorPreviewRT; }
#endif

private:
	void DrawFrustumIfNeeded() const;
	void DrawPresetMarkersInSceneIfNeeded();
	void SyncPresetSpriteLabels();
	void ClearPresetSpriteLabels();
	FVector GetEditorViewLocation() const;
	float GetPresetLabelWorldSize(const FVector& At) const;
	bool TracePreviewUVToWorld(float U01, float V01, FVector& OutWorld) const;
	void TickSelfCheck(float DeltaTime);
	void TickNudge(float DeltaTime);
	void TickWatch(float DeltaTime);
	void RebuildCruisePath();
	bool AdvanceCruiseToIndex(int32 PathIndex);
	void FinishSelfCheckAtFactoryHome();
	void ClampGimbalToLimits(float& InOutYaw, float& InOutPitch) const;
	float GetDrawYaw() const;
	float GetDrawPitch() const;
	FPOICameraPreset* FindOrAddPreset(int32 Index);
	const FPOICameraPreset* FindPreset(int32 Index) const;
	void MarkUserActivity();
	void StopCruiseOnUserInput();

	bool bSelfCheckActive = false;
	EPOIBoundCameraSelfCheckPhase SelfCheckPhase = EPOIBoundCameraSelfCheckPhase::None;
	float SelfCheckYaw = 0.f;
	float SelfCheckPitch = 0.f;

	bool bCruiseActive = false;
	EPOIBoundCameraCruisePhase CruisePhase = EPOIBoundCameraCruisePhase::None;
	TArray<int32> CruisePathIndices;
	int32 CruisePathCursor = 0;
	float CruiseDwellTimer = 0.f;
	float CruiseTargetYaw = 0.f;
	float CruiseTargetPitch = 0.f;
	float CruiseTargetZoomAlpha = 0.f;

	float NudgeYawDir = 0.f;
	float NudgePitchDir = 0.f;
	float NudgeZoomDir = 0.f;
	float IdleSecondsAccum = 0.f;

	/** 预览点击后、尚未点保存的临时打点 */
	bool bPendingPreviewMarker = false;
	float PendingMarkerU = 0.5f;
	float PendingMarkerV = 0.5f;
	FVector PendingMarkerWorld = FVector::ZeroVector;

#if WITH_EDITORONLY_DATA
	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> EditorPreviewCapture;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> EditorPreviewRT;

	/** POI设置预览面板绑定本相机时为 true，用于绘制场景预置点标签 */
	UPROPERTY(Transient)
	bool bEditorPresetMarkersVisible = false;

	/** 精灵式文字标签（TextRender，朝向视口；替代不可靠的 DrawDebugString） */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextRenderComponent>> PresetSpriteLabels;
#endif
};
