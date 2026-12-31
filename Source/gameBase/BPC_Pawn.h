#pragma once

#include "CoreMinimal.h"
#include "FocusTargetInterface.h"
#include "GameFramework/Pawn.h"
#include "POITypes.h"
#include "UDT/UDTSelectionOutline.h"
#include "BPC_Pawn.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UPOISearchWidget;
class UOrbitCameraInputComponent;
class APOIActor;

UENUM(BlueprintType)
enum class ECameraInteractionMode : uint8
{
	Idle UMETA(DisplayName = "Idle"),
	Panning UMETA(DisplayName = "Panning"),
	Rotating UMETA(DisplayName = "Rotating"),
	AdjustingAltitude UMETA(DisplayName = "AdjustingAltitude"),
	FlyingToTarget UMETA(DisplayName = "FlyingToTarget")
};

/**
 * 轨道相机 Pawn（蓝图 BP_Pawn 的 C++ 父类）
 * 鼠标交互由 UOrbitCameraInputComponent 驱动（对齐 MyOrbitPawn：IsInputKeyDown 轮询）。
 * Web 双击飞向：flyToCursor；编辑器本地仍支持双击计时。
 */
UCLASS(BlueprintType, Blueprintable)
class GAMEBASE_API ABPC_Pawn : public APawn
{
	GENERATED_BODY()

public:
	ABPC_Pawn();

	/** 由 OrbitCameraInputComponent 每帧调用（不依赖蓝图 Parent Tick） */
	void TickOrbitCameraInput(float DeltaTime);

	UFUNCTION(BlueprintCallable, Category = "Camera|Fly")
	void FlyToActor(AActor* Target);

	/** 双击/业务飞向 POI：近正俯视取景；有关联模型则按包围盒算臂长 */
	UFUNCTION(BlueprintCallable, Category = "Camera|Fly")
	void FlyToPOI(APOIActor* POI);

	UFUNCTION(BlueprintCallable, Category = "Camera|Fly")
	void FlyToLocation(FVector Location, AActor* OptionalFocusTarget = nullptr);

	/** 飞向点并插值到指定臂长（楼层炸开后自动取景等） */
	UFUNCTION(BlueprintCallable, Category = "Camera|Fly")
	void FlyToFocus(FVector Location, float PreferredArmLength);

	/** 按世界包围盒取景：看向中心，臂长按 FOV 保证整盒进入视野 */
	UFUNCTION(BlueprintCallable, Category = "Camera|Fly")
	void FlyToFitBounds(const FBox& Bounds, float Padding = 1.45f, float PitchDeg = -32.f);

	UFUNCTION(BlueprintCallable, Category = "Camera|Fly")
	bool FlyToUnderCursor();

	/** 飞回 BeginPlay 时记录的初始视角（Web「刷新」重置场景） */
	UFUNCTION(BlueprintCallable, Category = "Camera|Fly")
	void ResetToHomeView();

	/** 作业管控：当前位置俯视（平面视角） */
	UFUNCTION(BlueprintCallable, Category = "Camera|Fly")
	void FlyToTopDownView();

	UFUNCTION(BlueprintCallable, Category = "POI")
	void SetPOISearchUIVisible(bool bVisible);

	UFUNCTION(BlueprintCallable, Category = "POI")
	void TogglePOISearchUI();

	/** 飞向/业务指令后清左键，避免 PS 粘滞拖拽 */
	void ClearLeftMouseState(bool bProcessClick);

	/** 轨道相机正在拖拽/旋转/升降时为 true（供机载推流等外部系统暂停重活） */
	UFUNCTION(BlueprintPure, Category = "Camera")
	bool IsOrbitInteractionBusy() const;

	/** 当前世界是否有任意轨道 Pawn 正在拖拽（避免每处 TActorIterator） */
	static bool IsAnyOrbitInteractionBusy(const UWorld* World);

	/**
	 * 外部系统（PathFollower 鸟瞰/跟随）驱动主相机时置 true：
	 * 暂停手动轨道拖拽，避免与自动视角抢控制。不影响飞向/已有业务。
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera")
	void SetExternalViewDrive(bool bEnable);

	UFUNCTION(BlueprintPure, Category = "Camera")
	bool IsExternalViewDrive() const { return bExternalViewDrive; }

	/** Web 设置面板 · UDT ORBIT_SETTINGS（仅更新传入的字段） */
	void ApplyOrbitSettingsPartial(
		TOptional<float> InPanSpeed,
		TOptional<float> InRotateSpeed,
		TOptional<bool> bInvertPan);

	UFUNCTION(BlueprintPure, Category = "Camera|Orbit")
	float GetOrbitPanSpeed() const { return PanSpeed; }

	UFUNCTION(BlueprintPure, Category = "Camera|Orbit")
	float GetOrbitRotateSpeed() const { return RotateSpeed; }

	UFUNCTION(BlueprintPure, Category = "Camera|Orbit")
	bool GetOrbitInvertLeftMousePan() const { return bInvertLeftMousePan; }

	/** 外部驱动时临时把臂长收到近零，使相机≈Pawn 位置 */
	UFUNCTION(BlueprintCallable, Category = "Camera")
	void SetSpringArmLengthForExternalDrive(float ArmLength);

	UFUNCTION(BlueprintCallable, Category = "Camera")
	float GetSpringArmLength() const;

	/** 设置 SpringArm 朝向（外部驱动时为完整 Pitch/Yaw；轨道手动时仍受 Min/MaxPitch 限制） */
	UFUNCTION(BlueprintCallable, Category = "Camera")
	void SetSpringArmWorldRotation(const FRotator& WorldRot);

	UFUNCTION(BlueprintPure, Category = "Camera")
	FRotator GetSpringArmRelativeRotation() const;

	/** 外部驱动：相机世界位置（臂长≈0 时≈Pawn） */
	UFUNCTION(BlueprintPure, Category = "Camera")
	FVector GetCameraWorldLocation() const;

	/**
	 * 外部驱动专用：Pawn 位置不动时，让主相机世界朝向对准目标点（机体落在画面中心）。
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera")
	void LookAtWorldTarget(const FVector& WorldTarget);

	/**
	 * 跟随/鸟瞰硬锁定：机位瞬移到 Eye，主相机光轴对准 Target（目标始终在画面正中央）。
	 * 每帧强制清零 SpringArm/Camera 偏移，避免蓝图残留导致偏心。
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera")
	void DriveLockedLookAtView(const FVector& EyeWorld, const FVector& TargetWorld);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void NotifyControllerChanged() override;

	void ApplyOrbitMouseCapture();
	void DisableUnpossessedOrbitHardware();
	void RestoreGameViewportFocus();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<USpringArmComponent> SpringArm;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UOrbitCameraInputComponent> OrbitInput;

	/** 左键水平平移倍率（地面抓取后再乘 1.5） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Pan")
	float PanSpeed = 0.75f;

	/** 勾选后左右/前后平移整体取反（不改 C++ 也能在细节面板纠正方向） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Pan", meta = (DisplayName = "反转左键平移方向"))
	bool bInvertLeftMousePan = false;

	/** 松手后惯性衰减（越大停得越快） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Pan", meta = (ClampMin = "0.5", DisplayName = "平移惯性阻尼"))
	float PanInertiaDamping = 7.f;

	/** 低于此速度（cm/s）停止惯性滑动 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Pan", meta = (ClampMin = "1.0", DisplayName = "惯性停止速度"))
	float PanInertiaStopSpeed = 80.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Pan")
	float DragStartThreshold = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Rotate")
	float RotateSpeed = 0.5f;

	/** 右键松手后旋转惯性衰减（越大停得越快） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Rotate", meta = (ClampMin = "0.5", DisplayName = "旋转惯性阻尼"))
	float RotateInertiaDamping = 7.f;

	/** 低于此角速度（度/秒）停止旋转惯性 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Rotate", meta = (ClampMin = "1.0", DisplayName = "旋转惯性停止速度"))
	float RotateInertiaStopSpeed = 12.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Rotate")
	float MinPitch = -80.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Rotate")
	float MaxPitch = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Altitude")
	float AltitudeSpeed = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Altitude")
	float MinAltitudeZ = -50000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Altitude")
	float MaxAltitudeZ = 50000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Zoom")
	float MinArmLength = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Zoom")
	float MaxArmLength = 10000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Zoom")
	float ZoomSpeed = 300.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Fly")
	float DefaultArmLength = 300.f;

	/** 飞行进度速率（越大越快）；实际时长还会受距离与下方 Min/Max 约束 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Fly")
	float FlySpeed = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Fly")
	float FlyStopDistance = 5.f;

	/** 直线段占总路程比例（默认 3/4 直线，剩余 1/4 弧线勾入） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Fly", meta = (ClampMin = "0.1", ClampMax = "0.95"))
	float FlyStraightPortion = 0.75f;

	/** 末段勾入弧相对剩余路程的侧向幅度 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Fly", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float FlyArcLateralFactor = 1.1f;

	/** 末段弧相对剩余路程的抬升 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Fly", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FlyArcHeightFactor = 0.15f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Fly", meta = (ClampMin = "0.1"))
	float FlyMinDuration = 0.34f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Fly", meta = (ClampMin = "0.1"))
	float FlyMaxDuration = 1.12f;

	/**
	 * 点击 POI 标签飞入时的默认弧形方式（POI 选「跟随相机默认」时使用）。
	 * 点击场景模型始终直线飞入，不受此值影响。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Fly")
	EPOIFlyInStyle DefaultFlyInStyle = EPOIFlyInStyle::FullArc;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Contrl View")
	float LeftMouseDBClickTime = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Fly")
	float DoubleClickDistanceThreshold = 12.f;

	/** OutlinePass 风格轮廓颜色（默认红，参考 three.js outline） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Selection|Outline")
	FLinearColor SelectionOutlineColor = FLinearColor(1.f, 0.08f, 0.08f, 1.f);

	/** 轮廓宽度（像素 1~5） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Selection|Outline", meta = (ClampMin = "1.0", ClampMax = "5.0"))
	float SelectionOutlineWidthPx = 3.f;

	/** 轮廓内半透明填充色（后处理叠在模型上，不替换材质） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Selection|Outline")
	FLinearColor SelectionFillColor = FLinearColor(1.f, 0.12f, 0.12f, 1.f);

	/** 填充不透明度：0=仅描边，约 0.3~0.5 为半透明罩 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Selection|Outline", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SelectionFillOpacity = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "POI|UI")
	bool bAutoShowPOISearchUI = false;

	UPROPERTY(BlueprintReadOnly, Category = "POI|UI")
	TObjectPtr<UPOISearchWidget> POISearchWidget;

	UPROPERTY(BlueprintReadOnly, Category = "Camera")
	ECameraInteractionMode CurrentMode = ECameraInteractionMode::Idle;

	UPROPERTY(BlueprintReadOnly, Category = "Camera|Fly")
	TObjectPtr<AActor> CurrentFlyTarget;

	/** 因 POI「跳转后隐藏关联模型」而临时隐藏的模型（会话级，不写关卡） */
	TWeakObjectPtr<AActor> POIJumpHiddenModel;

	UPROPERTY(BlueprintReadOnly, Category = "contrlView")
	bool bIsMiddleMouseDown = false;

	UPROPERTY(BlueprintReadOnly, Category = "Contrl View")
	bool bIsRightMouseDown = false;

	UPROPERTY(BlueprintReadOnly, Category = "Contrl View")
	float LastClickTime = -1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Contrl Moving")
	TObjectPtr<UObject> MovementModeComp;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DeviceRegistry")
	FName DeviceId;

	bool bSavedUseCameraLag = false;
	bool bSavedDoCollisionTest = false;
	bool bInterpArmDuringFly = false;
	bool bLeftMouseHeld = false;
	bool bLeftClickPending = false;
	bool bLeftOverUI = false;
	float LeftDragAccum = 0.f;
	/** 网页 flyToCursor 刚触发后，暂时忽略引擎侧双击计时 */
	float IgnoreEditorDoubleClickUntilTime = -1.f;
	bool bHasMouseSample = false;
	/** 最近一次真正吃到拖拽增量的时间，用于像素流按键闪断时仍暂停重活 */
	double LastOrbitInputWorldTime = -1000.0;
	/** 同帧防重入：Actor Tick 与 OrbitInput Component 只处理一次 */
	uint64 OrbitInputFrameCounter = 0;
	/** PathFollower 鸟瞰/跟随驱动中 */
	bool bExternalViewDrive = false;
	float CachedArmLengthBeforeExternal = 300.f;
	bool bCachedCamLagBeforeExternal = false;
	bool bCachedCamRotLagBeforeExternal = false;
	bool bCachedInheritPitch = false;
	bool bCachedInheritYaw = false;
	bool bCachedInheritRoll = false;
	bool bCachedSocketOffsetValid = false;
	FVector CachedSocketOffset = FVector::ZeroVector;
	FVector CachedTargetOffset = FVector::ZeroVector;
	FVector2D LastMousePos = FVector2D::ZeroVector;
	FVector2D PanPrevScreenPos = FVector2D::ZeroVector;
	FVector2D PanCurrScreenPos = FVector2D::ZeroVector;
	bool bHasPanScreenPath = false;
	FVector PanInertiaVelocity = FVector::ZeroVector;
	bool bPanInertiaActive = false;
	bool bAppliedPanThisFrame = false;
	float RotateInertiaYawRate = 0.f;
	float RotateInertiaPitchRate = 0.f;
	bool bRotateInertiaActive = false;
	bool bAppliedRotateThisFrame = false;
	FVector2D LastClickScreenPos = FVector2D::ZeroVector;
	FVector2D PendingSingleClickScreenPos = FVector2D::ZeroVector;
	FTimerHandle SingleClickSelectTimer;
	TUniquePtr<FUDTSelectionOutline> SelectionOutline;

	FVector FlyTargetLocation = FVector::ZeroVector;
	FRotator FlyTargetSpringRotation = FRotator::ZeroRotator;
	float FlyTargetArmLength = 300.f;

	FVector HomeViewLocation = FVector::ZeroVector;
	FRotator HomeViewSpringRotation = FRotator::ZeroRotator;
	float HomeViewArmLength = 300.f;
	bool bHomeViewCaptured = false;

	/**
	 * 飞入路径（按弧长参数化）：
	 * 1) 前 FlyStraightPortion * |End-Start|：直线 Start→Mid
	 * 2) 剩余：贝塞尔勾入 Mid→(越过 POI)→侧向→End，形状接近示意图末段钩形
	 */
	FVector FlyPathStart = FVector::ZeroVector;
	FVector FlyPathMid = FVector::ZeroVector;
	FVector FlyPathC1 = FVector::ZeroVector;
	FVector FlyPathC2 = FVector::ZeroVector;
	FVector FlyPathEnd = FVector::ZeroVector;
	float FlyStraightLength = 0.f;
	float FlyArcLength = 0.f;
	float FlyTotalLength = 0.f;
	bool bFlyArcValid = false;
	FRotator FlyStartSpringRotation = FRotator::ZeroRotator;
	float FlyProgress = 0.f;
	float FlyDuration = 1.f;

	/** 本次飞入生效参数（由 POI 覆盖或相机默认） */
	EPOIFlyInStyle ActiveFlyInStyle = EPOIFlyInStyle::StraightThenArc;
	float ActiveFlyStraightPortion = 0.75f;
	float ActiveFlyArcLateralFactor = 1.1f;
	float ActiveFlyArcHeightFactor = 0.15f;
	float ActiveFlyDurationOverride = 0.f;

	static FVector EvalCubicBezier(const FVector& P0, const FVector& P1, const FVector& P2, const FVector& P3, float T);
	static FVector EvalCubicBezierTangent(const FVector& P0, const FVector& P1, const FVector& P2, const FVector& P3, float T);
	static float ApproxCubicBezierLength(const FVector& P0, const FVector& P1, const FVector& P2, const FVector& P3, int32 Samples = 16);
	/** bFromPOILabel=true：弧形（POI 配置）；false：点模型/地面，直线飞入 */
	void ResolveFlySettingsFromTarget(AActor* Target, bool bFromPOILabel);
	void BuildArcFlyPath(const FVector& StartLocation, const FVector& EndLocation);
	void EvalFlyPath(float Progress01, FVector& OutLocation, FVector& OutTangent) const;
	FRotator MakeLookAtPOIRotation(const FVector& PivotLocation) const;

	UFUNCTION(BlueprintImplementableEvent, Category = "Camera|Fly")
	void OnFlyToTargetStarted(AActor* Target, FVector TargetLocation);

	UFUNCTION(BlueprintImplementableEvent, Category = "Camera|Fly")
	void OnFlyToTargetFinished(bool bInterrupted);

	void SyncEngineLeftMouseReleased();
	void OnPanCompleted();
	void OnRotateStarted();
	void OnRotateCompleted();
	void OnAltitudeStarted();
	void OnAltitudeCompleted();
	void ApplyZoomNotches(float NotchCount);
	/** 鼠标下用于滚轮缩放的世界锚点（命中点或枢轴深度平面） */
	bool TryGetZoomFocusWorldPoint(FVector& OutFocus) const;
	void ApplyPanDelta(const FVector2D& PixelDelta);
	void ApplyRotateDelta(const FVector2D& PixelDelta);
	void ApplyRotateByDegrees(float YawDeltaDeg, float PitchDeltaDeg);
	void ApplyAltitudeDelta(const FVector2D& PixelDelta);
	void UpdatePanInertia(float DeltaTime);
	void StopPanInertia();
	void UpdateRotateInertia(float DeltaTime);
	void StopRotateInertia();
	/** 结束旋转模式；bAllowInertia=松手惯性，false=被左键抢占时立刻刹住 */
	void EndRotateMode(bool bAllowInertia);
	void HandleDragInput();
	void HandleFlyToTarget(float DeltaTime);
	void PollMouseButtons();
	bool TryHandleEditorDoubleClick();
	bool TryHandlePOIClick(bool bFromDoubleClick = false);
	void StartFlyToTarget(const FHitResult& Hit);
	void StartFlyToTargetInternal(const FVector& Location, AActor* Target, bool bFromPOILabel);
	/** POI 飞停：近正俯视（约 -85°，受 MinPitch 夹紧），保留当前 Yaw */
	void ApplyPOINearTopDownTargetRotation();
	/** 双击/飞向 POI 时按开关联动关联模型显隐 */
	void UpdateAssociatedModelVisibilityForPOIJump(APOIActor* NewPOI);
	void RestorePOIJumpHiddenModel();
	void CaptureHomeView();
	void StopFlying(bool bInterrupted);
	void NotifyElementInteraction(AActor* Actor, bool bDoubleClick);
	void EnsureSelectionOutline();
	void ApplySelectionOutline(AActor* Actor);
	void ClearSelectionOutline();
	void ScheduleSingleClickSelect();
	void CancelSingleClickSelect();
	void OnSingleClickSelectTimeout();
	void TrySelectUnderCursor();
	/** 测量专用拾取：多通道射线，立刻加点 */
	bool TryPickMeasurePointUnderCursor();
	APOIActor* FindPOIUnderCursor() const;
	/** 光标下优先拾取场景 StaticMeshActor / 静态网格 */
	AActor* FindStaticMeshUnderCursor() const;
	bool CanStartPan() const;
	bool CanStartRotate() const;
	bool CanStartAltitude() const;
	bool ReadViewportMousePos(FVector2D& OutPos) const;
	bool ConsumeViewportMouseDelta(FVector2D& OutDelta);
	void ResetMouseSample();
	void ConfigureViewportInput(bool bUIOpen);
	void CreatePOISearchUI();
	void DestroyPOISearchUI();
	bool IsPointerOverPOISearchUI() const;
	FVector GetSpringArmHorizontalForward() const;
	FVector GetSpringArmHorizontalRight() const;
	FVector ComputeCameraWorldLocation(const FRotator& RelativeRotation) const;
};
