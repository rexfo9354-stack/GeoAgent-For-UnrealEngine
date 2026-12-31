#include "BPC_Pawn.h"

#include "Blueprint/UserWidget.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputCoreTypes.h"
#include "OrbitCameraInputComponent.h"
#include "POIActor.h"
#include "POISearchWidget.h"
#include "UDT/UDTCommunicationSubsystem.h"
#include "UDT/UDTEntityComponent.h"
#include "UDT/UDTEntityRegistry.h"
#include "UDT/UDTSelectionOutline.h"
#include "UDT/BuildingFloorService.h"
#include "Measure/MeasureToolActor.h"
#include "Engine/GameInstance.h"
#include "TimerManager.h"
#include "Engine/Engine.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SViewport.h"

namespace
{
	void FlushEngineMouseButton(APlayerController* PC, const FKey& Key)
	{
		if (PC && PC->IsInputKeyDown(Key))
		{
			const FInputKeyParams ReleaseParams(Key, IE_Released, 1.0, false);
			PC->InputKey(ReleaseParams);
		}
	}

	// bAllowSlate=false：忽略 Slate 粘滞键（像素流常丢 RMB Up，Slate 仍认为按下）
	bool IsMouseButtonReallyDown(const APlayerController* PC, const FKey& Key, bool bAllowSlate)
	{
		if (PC && PC->IsInputKeyDown(Key))
		{
			return true;
		}
		if (bAllowSlate && FSlateApplication::IsInitialized())
		{
			return FSlateApplication::Get().GetPressedMouseButtons().Contains(Key);
		}
		return false;
	}

	bool DeprojectToHeight(APlayerController* PC, const FVector2D& Screen, float PlaneZ, FVector& OutWorld)
	{
		FVector Origin = FVector::ZeroVector;
		FVector Dir = FVector::ForwardVector;
		if (!PC || !PC->DeprojectScreenPositionToWorld(Screen.X, Screen.Y, Origin, Dir))
		{
			return false;
		}
		if (!Dir.Normalize() || FMath::Abs(Dir.Z) < 0.02f)
		{
			return false;
		}
		const float T = (PlaneZ - Origin.Z) / Dir.Z;
		if (T <= 1.f)
		{
			return false;
		}
		OutWorld = Origin + Dir * T;
		OutWorld.Z = PlaneZ;
		return true;
	}
}

ABPC_Pawn::ABPC_Pawn()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	// 像素流输入常在本帧后半段才进 PlayerInput；过早 Tick 会吃到空增量 → 拖一帧顿一下
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
	SpringArm->SetupAttachment(RootComponent);
	SpringArm->TargetArmLength = DefaultArmLength;
	SpringArm->bUsePawnControlRotation = false;
	SpringArm->bInheritPitch = false;
	SpringArm->bInheritYaw = false;
	SpringArm->bInheritRoll = false;
	SpringArm->bDoCollisionTest = false;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(SpringArm, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false;

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	OrbitInput = CreateDefaultSubobject<UOrbitCameraInputComponent>(TEXT("OrbitInput"));
}

void ABPC_Pawn::ApplyOrbitMouseCapture()
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		return;
	}

	PC->bShowMouseCursor = true;
	PC->SetIgnoreLookInput(false);
	PC->SetIgnoreMoveInput(false);

	if (ULocalPlayer* LP = PC->GetLocalPlayer())
	{
		if (UGameViewportClient* VC = LP->ViewportClient)
		{
			// SetInputMode 会按插件 DefaultInput 把捕获打回 Permanent+LockOnCapture。
			// 每帧纠正，否则 RMB 旋转后光标锁死，左键平移位移为 0。
			if (VC->GetMouseCaptureMode() != EMouseCaptureMode::CaptureDuringMouseDown)
			{
				VC->SetMouseCaptureMode(EMouseCaptureMode::CaptureDuringMouseDown);
			}
			if (VC->GetMouseLockMode() != EMouseLockMode::DoNotLock)
			{
				VC->SetMouseLockMode(EMouseLockMode::DoNotLock);
			}
			VC->SetHideCursorDuringCapture(false);
		}
	}
}

void ABPC_Pawn::DisableUnpossessedOrbitHardware()
{
	if (GetController())
	{
		return;
	}
	if (Camera && Camera->IsActive())
	{
		Camera->Deactivate();
	}
	if (OrbitInput && OrbitInput->IsComponentTickEnabled())
	{
		OrbitInput->SetComponentTickEnabled(false);
	}
	SetActorTickEnabled(false);
}

void ABPC_Pawn::RestoreGameViewportFocus()
{
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().ReleaseAllPointerCapture();
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
	ApplyOrbitMouseCapture();
}

void ABPC_Pawn::ConfigureViewportInput(bool /*bUIOpen*/)
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		return;
	}

	PC->bShowMouseCursor = true;
	PC->bEnableClickEvents = false;
	PC->bEnableMouseOverEvents = false;

	FInputModeGameOnly InputMode;
	InputMode.SetConsumeCaptureMouseDown(false);
	PC->SetInputMode(InputMode);
	ApplyOrbitMouseCapture();
}

bool ABPC_Pawn::IsPointerOverPOISearchUI() const
{
	if (!POISearchWidget || !POISearchWidget->IsVisible())
	{
		return false;
	}
	const ESlateVisibility Vis = POISearchWidget->GetVisibility();
	if (Vis != ESlateVisibility::Visible && Vis != ESlateVisibility::SelfHitTestInvisible)
	{
		return false;
	}
	return POISearchWidget->IsHovered();
}

void ABPC_Pawn::CreatePOISearchUI()
{
	if (POISearchWidget)
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		return;
	}

	POISearchWidget = CreateWidget<UPOISearchWidget>(PC, UPOISearchWidget::StaticClass());
	if (!POISearchWidget)
	{
		return;
	}

	POISearchWidget->AddToViewport(100);
	POISearchWidget->SetVisibility(ESlateVisibility::Collapsed);
	POISearchWidget->SetAlignmentInViewport(FVector2D(0.f, 0.f));
	// 避开 Web 大屏左侧栏(~420px) 与顶栏，否则流画面里已渲染但被 HTML 挡住
	POISearchWidget->SetPositionInViewport(FVector2D(440.f, 118.f), false);
}

void ABPC_Pawn::DestroyPOISearchUI()
{
	if (POISearchWidget)
	{
		POISearchWidget->RemoveFromParent();
		POISearchWidget = nullptr;
	}
}

void ABPC_Pawn::SetPOISearchUIVisible(bool bVisible)
{
	if (bVisible)
	{
		CreatePOISearchUI();
		if (POISearchWidget)
		{
			// SelfHitTestInvisible：空白区不吃鼠标，按钮仍可点；配合始终 GameOnly
			POISearchWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			POISearchWidget->RefreshPOIList();
		}
		ConfigureViewportInput(true);
	}
	else
	{
		if (POISearchWidget)
		{
			POISearchWidget->SetVisibility(ESlateVisibility::Collapsed);
		}
		ConfigureViewportInput(false);
		ResetMouseSample();
	}
}

void ABPC_Pawn::TogglePOISearchUI()
{
	const bool bIsOpen = POISearchWidget
		&& (POISearchWidget->GetVisibility() == ESlateVisibility::Visible
			|| POISearchWidget->GetVisibility() == ESlateVisibility::SelfHitTestInvisible);
	SetPOISearchUIVisible(!bIsOpen);
}

void ABPC_Pawn::BeginPlay()
{
	Super::BeginPlay();

	SetActorTickEnabled(true);
	if (OrbitInput)
	{
		OrbitInput->SetComponentTickEnabled(true);
	}

	SpringArm->TargetArmLength = DefaultArmLength;
	SpringArm->bEnableCameraLag = false;
	SpringArm->bEnableCameraRotationLag = false;
	SpringArm->bDoCollisionTest = false;
	CurrentMode = ECameraInteractionMode::Idle;
	CaptureHomeView();
	ResetMouseSample();
	EnsureSelectionOutline();
	if (SelectionOutline)
	{
		SelectionOutline->WarmupPostProcess(Camera);
	}

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		ConfigureViewportInput(false);
		CreatePOISearchUI();
		SetPOISearchUIVisible(false);
		UE_LOG(LogTemp, Display,
			TEXT("[Orbit] Possessed instance=%s class=%s PC=%s"),
			*GetName(),
			*GetClass()->GetPathName(),
			*PC->GetClass()->GetPathName());
	}
	else
	{
		DisableUnpossessedOrbitHardware();
		UE_LOG(LogTemp, Warning,
			TEXT("[Orbit] Disabled unpossessed %s (map duplicate). Mouse orbit stays on possessed pawn."),
			*GetName());
	}
}

void ABPC_Pawn::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();
	if (GetController())
	{
		SetActorTickEnabled(true);
		if (OrbitInput)
		{
			OrbitInput->SetComponentTickEnabled(true);
		}
		if (Camera)
		{
			Camera->Activate();
		}
		ConfigureViewportInput(false);
	}
	else
	{
		DisableUnpossessedOrbitHardware();
	}
}

void ABPC_Pawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CancelSingleClickSelect();
	ClearSelectionOutline();
	RestorePOIJumpHiddenModel();
	DestroyPOISearchUI();
	ResetMouseSample();
	Super::EndPlay(EndPlayReason);
}

void ABPC_Pawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
}

void ABPC_Pawn::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	TickOrbitCameraInput(DeltaTime);
	if (SelectionOutline)
	{
		SelectionOutline->Tick();
	}
}

void ABPC_Pawn::TickOrbitCameraInput(float DeltaTime)
{
	// Actor Tick 与 Component Tick 同帧只跑一次，避免平移倍速/吃掉增量
	const uint64 Frame = GFrameCounter;
	if (OrbitInputFrameCounter == Frame)
	{
		return;
	}
	OrbitInputFrameCounter = Frame;

	if (bExternalViewDrive)
	{
		StopPanInertia();
		StopRotateInertia();
		return;
	}
	if (!Cast<APlayerController>(GetController()))
	{
		DisableUnpossessedOrbitHardware();
		return;
	}

	ApplyOrbitMouseCapture();
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (!bExternalViewDrive && PC->GetViewTarget() != this)
		{
			PC->SetViewTarget(this);
		}
	}

	bAppliedPanThisFrame = false;
	bAppliedRotateThisFrame = false;
	PollMouseButtons();
	HandleDragInput();

	if (CurrentMode == ECameraInteractionMode::Panning && bLeftMouseHeld && !bAppliedPanThisFrame)
	{
		const float Damp = FMath::Max(PanInertiaDamping, 0.5f);
		PanInertiaVelocity *= FMath::Exp(-Damp * DeltaTime);
		PanInertiaVelocity.Z = 0.f;
	}
	if (CurrentMode == ECameraInteractionMode::Rotating && bIsRightMouseDown && !bAppliedRotateThisFrame)
	{
		const float Damp = FMath::Max(RotateInertiaDamping, 0.5f);
		const float Fade = FMath::Exp(-Damp * DeltaTime);
		RotateInertiaYawRate *= Fade;
		RotateInertiaPitchRate *= Fade;
	}

	UpdatePanInertia(DeltaTime);
	UpdateRotateInertia(DeltaTime);
	if (CurrentMode == ECameraInteractionMode::FlyingToTarget)
	{
		HandleFlyToTarget(DeltaTime);
	}

	// 拖拽时不要每帧 AddOnScreenDebugMessage：长时间运行后屏幕日志/Slate 开销会明显拖慢拖拽手感
}

void ABPC_Pawn::ResetMouseSample()
{
	bHasMouseSample = false;
	bHasPanScreenPath = false;
	LastMousePos = FVector2D::ZeroVector;
}

bool ABPC_Pawn::ReadViewportMousePos(FVector2D& OutPos) const
{
	// 用 Slate 真实光标，避免 LockOnCapture 时 GetMousePosition 钉在视口中心 → 平移增量为 0
	if (GEngine && GEngine->GameViewport)
	{
		if (TSharedPtr<SViewport> VPWidget = GEngine->GameViewport->GetGameViewportWidget())
		{
			const FGeometry& Geo = VPWidget->GetCachedGeometry();
			if (Geo.GetLocalSize().GetMin() > 1.f)
			{
				OutPos = Geo.AbsoluteToLocal(FSlateApplication::Get().GetCursorPos());
				return true;
			}
		}
	}

	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		return false;
	}

	float X = 0.f;
	float Y = 0.f;
	if (PC->GetMousePosition(X, Y))
	{
		OutPos = FVector2D(X, Y);
		return true;
	}

	if (const ULocalPlayer* LP = PC->GetLocalPlayer())
	{
		if (LP->ViewportClient)
		{
			FVector2D Mouse;
			if (LP->ViewportClient->GetMousePosition(Mouse))
			{
				OutPos = Mouse;
				return true;
			}
		}
	}
	return false;
}

bool ABPC_Pawn::ConsumeViewportMouseDelta(FVector2D& OutDelta)
{
	OutDelta = FVector2D::ZeroVector;
	bHasPanScreenPath = false;

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		return false;
	}

	FVector2D CurrentPos = FVector2D::ZeroVector;
	const bool bGotPos = ReadViewportMousePos(CurrentPos);

	FVector2D PosDelta = FVector2D::ZeroVector;
	if (bGotPos && bHasMouseSample)
	{
		PosDelta = CurrentPos - LastMousePos;
		PanPrevScreenPos = LastMousePos;
		PanCurrScreenPos = CurrentPos;
		bHasPanScreenPath = true;
	}

	if (bGotPos)
	{
		LastMousePos = CurrentPos;
		bHasMouseSample = true;
	}

	float InputDX = 0.f;
	float InputDY = 0.f;
	PC->GetInputMouseDelta(InputDX, InputDY);
	const FVector2D InputDelta(InputDX, InputDY);

	// 优先屏幕光标位移（HoveringMouse）。粘滞 RMB 常把流切成相对鼠标，
	// 光标不动 → PosDelta≈0，此时必须回退到 GetInputMouseDelta，否则旋转后左键平移假死。
	if (bHasPanScreenPath && !PosDelta.IsNearlyZero())
	{
		OutDelta = PosDelta;
	}
	else if (!InputDelta.IsNearlyZero())
	{
		OutDelta = InputDelta;
		bHasPanScreenPath = false;
	}
	else
	{
		OutDelta = PosDelta;
	}

	if (OutDelta.IsNearlyZero())
	{
		return false;
	}

	constexpr float MaxPixelsPerFrame = 2048.f;
	const float Mag = OutDelta.Size();
	if (Mag > MaxPixelsPerFrame)
	{
		OutDelta *= MaxPixelsPerFrame / Mag;
	}
	return true;
}

void ABPC_Pawn::SyncEngineLeftMouseReleased()
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (PC->IsInputKeyDown(EKeys::LeftMouseButton))
		{
			const FInputKeyParams ReleaseParams(EKeys::LeftMouseButton, IE_Released, 1.0, false);
			PC->InputKey(ReleaseParams);
		}
	}
}

void ABPC_Pawn::ClearLeftMouseState(bool bProcessClick)
{
	const bool bWasClick =
		bProcessClick
		&& !bLeftOverUI
		&& bLeftClickPending
		&& LeftDragAccum < DragStartThreshold
		&& CurrentMode != ECameraInteractionMode::Panning;

	if (CurrentMode == ECameraInteractionMode::Panning)
	{
		OnPanCompleted();
	}

	bLeftMouseHeld = false;
	bLeftClickPending = false;
	bLeftOverUI = false;
	LeftDragAccum = 0.f;
	ResetMouseSample();

	if (bWasClick)
	{
		// POI / 地面飞向仅双击；单击不跳转
		TryHandleEditorDoubleClick();
	}

	// 仅当引擎仍认为 LMB 按下（PS 丢 MouseUp）时才注入 Released，避免打断正常拖拽
	SyncEngineLeftMouseReleased();
}

bool ABPC_Pawn::IsOrbitInteractionBusy() const
{
	// 注意：bExternalViewDrive（鸟瞰/跟随）不算 busy，否则会误暂停机载小窗推流
	if (bLeftMouseHeld || bIsMiddleMouseDown || bIsRightMouseDown || bPanInertiaActive || bRotateInertiaActive)
	{
		return true;
	}
	if (CurrentMode == ECameraInteractionMode::Panning
		|| CurrentMode == ECameraInteractionMode::Rotating
		|| CurrentMode == ECameraInteractionMode::AdjustingAltitude)
	{
		return true;
	}
	if (const UWorld* World = GetWorld())
	{
		if ((World->GetTimeSeconds() - LastOrbitInputWorldTime) < 0.18)
		{
			return true;
		}
	}
	return false;
}

bool ABPC_Pawn::IsAnyOrbitInteractionBusy(const UWorld* World)
{
	if (!World)
	{
		return false;
	}

	static uint64 CachedFrame = 0;
	static TWeakObjectPtr<const UWorld> CachedWorld;
	static bool bCachedBusy = false;
	if (CachedFrame == GFrameCounter && CachedWorld.Get() == World)
	{
		return bCachedBusy;
	}

	bCachedBusy = false;
	for (TActorIterator<ABPC_Pawn> It(World); It; ++It)
	{
		const ABPC_Pawn* Pawn = *It;
		if (!IsValid(Pawn) || Pawn->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
		{
			continue;
		}
		if (Pawn->IsOrbitInteractionBusy())
		{
			bCachedBusy = true;
			break;
		}
	}

	CachedFrame = GFrameCounter;
	CachedWorld = World;
	return bCachedBusy;
}

void ABPC_Pawn::ApplyOrbitSettingsPartial(
	TOptional<float> InPanSpeed,
	TOptional<float> InRotateSpeed,
	TOptional<bool> bInvertPan)
{
	if (InPanSpeed.IsSet())
	{
		PanSpeed = FMath::Clamp(InPanSpeed.GetValue(), 0.f, 10.f);
	}
	if (InRotateSpeed.IsSet())
	{
		RotateSpeed = FMath::Clamp(InRotateSpeed.GetValue(), 0.f, 2.f);
	}
	if (bInvertPan.IsSet())
	{
		bInvertLeftMousePan = bInvertPan.GetValue();
	}
}

void ABPC_Pawn::SetExternalViewDrive(bool bEnable)
{
	if (bExternalViewDrive == bEnable)
	{
		return;
	}
	bExternalViewDrive = bEnable;
	if (bEnable)
	{
		StopPanInertia();
		StopRotateInertia();
		if (CurrentMode == ECameraInteractionMode::FlyingToTarget)
		{
			StopFlying(true);
		}
		ClearLeftMouseState(false);
		CurrentMode = ECameraInteractionMode::Idle;
		if (SpringArm)
		{
			CachedArmLengthBeforeExternal = SpringArm->TargetArmLength;
			bCachedCamLagBeforeExternal = SpringArm->bEnableCameraLag;
			bCachedCamRotLagBeforeExternal = SpringArm->bEnableCameraRotationLag;
			bCachedInheritPitch = SpringArm->bInheritPitch;
			bCachedInheritYaw = SpringArm->bInheritYaw;
			bCachedInheritRoll = SpringArm->bInheritRoll;
			CachedSocketOffset = SpringArm->SocketOffset;
			CachedTargetOffset = SpringArm->TargetOffset;
			bCachedSocketOffsetValid = true;

			SpringArm->bEnableCameraLag = false;
			SpringArm->bEnableCameraRotationLag = false;
			SpringArm->bDoCollisionTest = false;
			SpringArm->TargetArmLength = 0.f;
			SpringArm->SocketOffset = FVector::ZeroVector;
			SpringArm->TargetOffset = FVector::ZeroVector;
			// 外部驱动：相机与 Actor 同位同向，LookAt 写在 Pawn 上即可保证目标在画面正中
			SpringArm->bInheritPitch = true;
			SpringArm->bInheritYaw = true;
			SpringArm->bInheritRoll = true;
			SpringArm->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
		}
		if (Camera)
		{
			Camera->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
		}
	}
	else if (SpringArm)
	{
		SpringArm->TargetArmLength = FMath::Clamp(CachedArmLengthBeforeExternal, MinArmLength, MaxArmLength);
		SpringArm->bEnableCameraLag = bCachedCamLagBeforeExternal;
		SpringArm->bEnableCameraRotationLag = bCachedCamRotLagBeforeExternal;
		SpringArm->bInheritPitch = bCachedInheritPitch;
		SpringArm->bInheritYaw = bCachedInheritYaw;
		SpringArm->bInheritRoll = bCachedInheritRoll;
		if (bCachedSocketOffsetValid)
		{
			SpringArm->SocketOffset = CachedSocketOffset;
			SpringArm->TargetOffset = CachedTargetOffset;
			bCachedSocketOffsetValid = false;
		}
	}
}

void ABPC_Pawn::SetSpringArmLengthForExternalDrive(float ArmLength)
{
	if (SpringArm)
	{
		SpringArm->TargetArmLength = FMath::Max(0.f, ArmLength);
	}
}

float ABPC_Pawn::GetSpringArmLength() const
{
	return SpringArm ? SpringArm->TargetArmLength : DefaultArmLength;
}

void ABPC_Pawn::SetSpringArmWorldRotation(const FRotator& WorldRot)
{
	if (!SpringArm)
	{
		return;
	}
	FRotator Rel = WorldRot;
	Rel.Roll = 0.f;
	if (bExternalViewDrive)
	{
		// 外部驱动时朝向由 Actor 承担；SpringArm 相对归零
		SpringArm->SetRelativeRotation(FRotator::ZeroRotator);
		SetActorRotation(Rel);
		return;
	}
	Rel.Pitch = FMath::Clamp(Rel.Pitch, MinPitch, MaxPitch);
	SpringArm->SetRelativeRotation(FRotator(Rel.Pitch, Rel.Yaw, 0.f));
}

FRotator ABPC_Pawn::GetSpringArmRelativeRotation() const
{
	return SpringArm ? SpringArm->GetRelativeRotation() : FRotator::ZeroRotator;
}

FVector ABPC_Pawn::GetCameraWorldLocation() const
{
	if (Camera)
	{
		return Camera->GetComponentLocation();
	}
	if (SpringArm)
	{
		return SpringArm->GetComponentLocation();
	}
	return GetActorLocation();
}

void ABPC_Pawn::LookAtWorldTarget(const FVector& WorldTarget)
{
	DriveLockedLookAtView(GetActorLocation(), WorldTarget);
}

void ABPC_Pawn::DriveLockedLookAtView(const FVector& EyeWorld, const FVector& TargetWorld)
{
	if (!SpringArm)
	{
		return;
	}

	// 每帧强制相机与 Pawn 重合：任何 Socket/相对偏移都会把目标挤出画面中心
	SpringArm->TargetArmLength = 0.f;
	SpringArm->bEnableCameraLag = false;
	SpringArm->bEnableCameraRotationLag = false;
	SpringArm->bDoCollisionTest = false;
	SpringArm->bUsePawnControlRotation = false;
	SpringArm->bInheritPitch = true;
	SpringArm->bInheritYaw = true;
	SpringArm->bInheritRoll = true;
	SpringArm->SocketOffset = FVector::ZeroVector;
	SpringArm->TargetOffset = FVector::ZeroVector;
	SpringArm->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
	if (Camera)
	{
		Camera->bUsePawnControlRotation = false;
		Camera->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
	}

	FVector Delta = TargetWorld - EyeWorld;
	if (Delta.IsNearlyZero())
	{
		SetActorLocation(EyeWorld, false, nullptr, ETeleportType::TeleportPhysics);
		return;
	}

	const float DistXY = FMath::Sqrt(Delta.X * Delta.X + Delta.Y * Delta.Y);
	const float YawDeg = (DistXY > 1.f)
		? FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X))
		: GetActorRotation().Yaw;
	const float PitchDeg = FMath::RadiansToDegrees(FMath::Atan2(Delta.Z, FMath::Max(DistXY, 1.f)));
	const FRotator LookRot(PitchDeg, YawDeg, 0.f);

	SetActorLocationAndRotation(EyeWorld, LookRot, false, nullptr, ETeleportType::TeleportPhysics);

	// 再写一遍组件世界变换，杜绝附件链延迟导致的一帧偏轴
	if (SpringArm)
	{
		SpringArm->SetWorldLocationAndRotation(EyeWorld, LookRot);
		SpringArm->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
	}
	if (Camera)
	{
		Camera->SetWorldLocationAndRotation(EyeWorld, LookRot);
	}
}

void ABPC_Pawn::PollMouseButtons()
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		return;
	}

	const bool bLeftDown = IsMouseButtonReallyDown(PC, EKeys::LeftMouseButton, true);
	if (bLeftDown && !bLeftMouseHeld)
	{
		bLeftMouseHeld = true;
		bLeftOverUI = IsPointerOverPOISearchUI();

		if (bLeftOverUI)
		{
			bLeftClickPending = false;
			LeftDragAccum = 0.f;
		}
		else
		{
			bLeftClickPending = true;
			LeftDragAccum = 0.f;
			ResetMouseSample();

			// 左键抢占：清掉像素流粘滞的 RMB/MMB（引擎侧），并退出旋转
			FlushEngineMouseButton(PC, EKeys::RightMouseButton);
			FlushEngineMouseButton(PC, EKeys::MiddleMouseButton);
			bIsRightMouseDown = false;
			bIsMiddleMouseDown = false;
			StopRotateInertia();
			EndRotateMode(false);
			ApplyOrbitMouseCapture();

			if (CurrentMode == ECameraInteractionMode::FlyingToTarget)
			{
				StopFlying(true);
			}
		}
	}
	else if (!bLeftDown && bLeftMouseHeld)
	{
		const bool bWasClick = !bLeftOverUI && bLeftClickPending && LeftDragAccum < DragStartThreshold;
		bLeftMouseHeld = false;
		bLeftClickPending = false;
		bLeftOverUI = false;

		if (CurrentMode == ECameraInteractionMode::Panning)
		{
			OnPanCompleted();
		}
		else if (bWasClick)
		{
			// 测量模式：立刻取点，不走双击延迟（否则首点要等 0.5s，连点还会被当成双击取消）
			if (AMeasureToolActor* Measure = AMeasureToolActor::Find(GetWorld()))
			{
				if (Measure->IsMeasuring())
				{
					CancelSingleClickSelect();
					LastClickTime = -1.f;
					TryPickMeasurePointUnderCursor();
				}
				else
				{
					TryHandleEditorDoubleClick();
				}
			}
			else
			{
				TryHandleEditorDoubleClick();
			}
		}
		ResetMouseSample();

		// 左键松开后仅当引擎仍认为 RMB 按下才进旋转（忽略 Slate 粘滞）
		if (IsMouseButtonReallyDown(PC, EKeys::RightMouseButton, false))
		{
			bIsRightMouseDown = true;
			OnRotateStarted();
		}
	}

	// 左键按住期间不采信 Slate 粘滞 RMB，否则会反复把 bIsRightMouseDown 拉回 true
	const bool bRightDown = !bLeftMouseHeld
		&& IsMouseButtonReallyDown(PC, EKeys::RightMouseButton, true);
	if (bRightDown && !bIsRightMouseDown)
	{
		bIsRightMouseDown = true;
		OnRotateStarted();
	}
	else if (!bRightDown && bIsRightMouseDown)
	{
		bIsRightMouseDown = false;
		EndRotateMode(true);
		RestoreGameViewportFocus();
	}
	else if (!bRightDown && CurrentMode == ECameraInteractionMode::Rotating)
	{
		bIsRightMouseDown = false;
		EndRotateMode(true);
		RestoreGameViewportFocus();
	}

	const bool bMiddleDown = !bLeftMouseHeld
		&& IsMouseButtonReallyDown(PC, EKeys::MiddleMouseButton, true);
	if (bMiddleDown && !bIsMiddleMouseDown)
	{
		bIsMiddleMouseDown = true;
		OnAltitudeStarted();
	}
	else if (!bMiddleDown && bIsMiddleMouseDown)
	{
		bIsMiddleMouseDown = false;
		OnAltitudeCompleted();
	}
	else if (!bMiddleDown && CurrentMode == ECameraInteractionMode::AdjustingAltitude)
	{
		bIsMiddleMouseDown = false;
		OnAltitudeCompleted();
	}

	if (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp))
	{
		ApplyZoomNotches(-1.f);
	}
	if (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown))
	{
		ApplyZoomNotches(1.f);
	}
	if (PC->WasInputKeyJustPressed(EKeys::Tab))
	{
		TogglePOISearchUI();
	}
}

void ABPC_Pawn::HandleDragInput()
{
	if (bLeftOverUI || bExternalViewDrive)
	{
		return;
	}
	if (CurrentMode == ECameraInteractionMode::FlyingToTarget)
	{
		return;
	}

	const bool bNeedDelta =
		bLeftMouseHeld || bIsRightMouseDown || bIsMiddleMouseDown || bLeftClickPending;
	if (!bNeedDelta)
	{
		return;
	}

	FVector2D PixelDelta;
	if (!ConsumeViewportMouseDelta(PixelDelta))
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		LastOrbitInputWorldTime = World->GetTimeSeconds();
	}

	// 中键：升降
	if (bIsMiddleMouseDown && !bLeftMouseHeld)
	{
		StopPanInertia();
		StopRotateInertia();
		if (CurrentMode == ECameraInteractionMode::Rotating)
		{
			EndRotateMode(false);
		}
		if (CurrentMode != ECameraInteractionMode::AdjustingAltitude)
		{
			OnAltitudeStarted();
		}
		if (CurrentMode == ECameraInteractionMode::AdjustingAltitude)
		{
			ApplyAltitudeDelta(PixelDelta);
		}
		return;
	}

	// 左键优先：只要按住左键过阈值，就强制平移（不再要求 CurrentMode==Idle）
	if (bLeftMouseHeld)
	{
		LeftDragAccum += PixelDelta.Size();
		StopRotateInertia();
		if (CurrentMode == ECameraInteractionMode::Rotating)
		{
			EndRotateMode(false);
		}
		if (CurrentMode == ECameraInteractionMode::AdjustingAltitude)
		{
			OnAltitudeCompleted();
		}

		if (bLeftClickPending && LeftDragAccum >= DragStartThreshold)
		{
			bLeftClickPending = false;
			StopPanInertia();
			CurrentMode = ECameraInteractionMode::Panning;
		}

		if (LeftDragAccum >= DragStartThreshold)
		{
			CurrentMode = ECameraInteractionMode::Panning;
			ApplyPanDelta(PixelDelta);
		}
		return;
	}

	// 仅右键：旋转
	if (bIsRightMouseDown)
	{
		StopPanInertia();
		if (CurrentMode != ECameraInteractionMode::Rotating)
		{
			OnRotateStarted();
		}
		if (CurrentMode == ECameraInteractionMode::Rotating)
		{
			ApplyRotateDelta(PixelDelta);
		}
	}
}

bool ABPC_Pawn::CanStartPan() const
{
	return CurrentMode == ECameraInteractionMode::Idle
		|| CurrentMode == ECameraInteractionMode::Panning;
}

bool ABPC_Pawn::CanStartRotate() const
{
	return CurrentMode == ECameraInteractionMode::Idle
		|| CurrentMode == ECameraInteractionMode::Rotating;
}

bool ABPC_Pawn::CanStartAltitude() const
{
	return CurrentMode == ECameraInteractionMode::Idle
		|| CurrentMode == ECameraInteractionMode::AdjustingAltitude;
}

FVector ABPC_Pawn::GetSpringArmHorizontalForward() const
{
	// 只用 Yaw，保证水平面任意方向都稳定（俯视时 GetForwardVector 的 XY 会退化）
	const FRotator YawOnly(0.f, SpringArm->GetComponentRotation().Yaw, 0.f);
	return YawOnly.RotateVector(FVector::ForwardVector);
}

FVector ABPC_Pawn::GetSpringArmHorizontalRight() const
{
	const FRotator YawOnly(0.f, SpringArm->GetComponentRotation().Yaw, 0.f);
	return YawOnly.RotateVector(FVector::RightVector);
}

FVector ABPC_Pawn::ComputeCameraWorldLocation(const FRotator& RelativeRotation) const
{
	const FVector ArmOffset = FVector(-SpringArm->TargetArmLength, 0.f, 0.f) + SpringArm->SocketOffset;
	const FVector PivotWorld = SpringArm->GetComponentLocation();
	return PivotWorld + RelativeRotation.RotateVector(ArmOffset);
}

void ABPC_Pawn::OnPanCompleted()
{
	if (CurrentMode == ECameraInteractionMode::Panning)
	{
		CurrentMode = ECameraInteractionMode::Idle;
		const float StopSq = FMath::Square(FMath::Max(PanInertiaStopSpeed, 1.f));
		bPanInertiaActive = PanInertiaVelocity.SizeSquared() >= StopSq;
		if (!bPanInertiaActive)
		{
			PanInertiaVelocity = FVector::ZeroVector;
		}
	}
	ResetMouseSample();
}

void ABPC_Pawn::StopPanInertia()
{
	bPanInertiaActive = false;
	PanInertiaVelocity = FVector::ZeroVector;
}

void ABPC_Pawn::StopRotateInertia()
{
	bRotateInertiaActive = false;
	RotateInertiaYawRate = 0.f;
	RotateInertiaPitchRate = 0.f;
}

void ABPC_Pawn::EndRotateMode(bool bAllowInertia)
{
	if (CurrentMode != ECameraInteractionMode::Rotating)
	{
		return;
	}

	if (SpringArm)
	{
		SpringArm->bEnableCameraLag = bSavedUseCameraLag;
		SpringArm->bDoCollisionTest = bSavedDoCollisionTest;
	}
	CurrentMode = ECameraInteractionMode::Idle;

	if (bAllowInertia)
	{
		const float Stop = FMath::Max(RotateInertiaStopSpeed, 1.f);
		bRotateInertiaActive =
			FMath::Abs(RotateInertiaYawRate) >= Stop || FMath::Abs(RotateInertiaPitchRate) >= Stop;
		if (!bRotateInertiaActive)
		{
			StopRotateInertia();
		}
	}
	else
	{
		StopRotateInertia();
	}
	ResetMouseSample();
	ApplyOrbitMouseCapture();
}

void ABPC_Pawn::UpdatePanInertia(float DeltaTime)
{
	if (!bPanInertiaActive || !SpringArm || DeltaTime <= KINDA_SMALL_NUMBER)
	{
		return;
	}
	if (CurrentMode == ECameraInteractionMode::Panning
		|| CurrentMode == ECameraInteractionMode::Rotating
		|| CurrentMode == ECameraInteractionMode::AdjustingAltitude
		|| CurrentMode == ECameraInteractionMode::FlyingToTarget
		|| bRotateInertiaActive)
	{
		StopPanInertia();
		return;
	}

	const float Damp = FMath::Max(PanInertiaDamping, 0.5f);
	PanInertiaVelocity *= FMath::Exp(-Damp * DeltaTime);
	PanInertiaVelocity.Z = 0.f;

	const float Speed = PanInertiaVelocity.Size();
	if (Speed < FMath::Max(PanInertiaStopSpeed, 1.f))
	{
		StopPanInertia();
		return;
	}

	FVector NewLocation = GetActorLocation() + PanInertiaVelocity * DeltaTime;
	NewLocation.Z = GetActorLocation().Z;
	SetActorLocation(NewLocation, false, nullptr, ETeleportType::TeleportPhysics);

	if (UWorld* World = GetWorld())
	{
		LastOrbitInputWorldTime = World->GetTimeSeconds();
	}
}

void ABPC_Pawn::OnRotateStarted()
{
	if (CurrentMode == ECameraInteractionMode::Rotating)
	{
		return;
	}

	if (CurrentMode == ECameraInteractionMode::FlyingToTarget)
	{
		StopFlying(true);
	}
	if (CurrentMode == ECameraInteractionMode::Panning)
	{
		StopPanInertia();
		CurrentMode = ECameraInteractionMode::Idle;
	}
	if (CurrentMode == ECameraInteractionMode::AdjustingAltitude)
	{
		OnAltitudeCompleted();
	}

	StopPanInertia();
	StopRotateInertia();

	if (!SpringArm)
	{
		return;
	}

	bSavedUseCameraLag = SpringArm->bEnableCameraLag;
	bSavedDoCollisionTest = SpringArm->bDoCollisionTest;
	SpringArm->bEnableCameraLag = false;
	SpringArm->bDoCollisionTest = false;
	ResetMouseSample();
	CurrentMode = ECameraInteractionMode::Rotating;
}

void ABPC_Pawn::OnRotateCompleted()
{
	EndRotateMode(true);
}

void ABPC_Pawn::UpdateRotateInertia(float DeltaTime)
{
	if (!bRotateInertiaActive || !SpringArm || DeltaTime <= KINDA_SMALL_NUMBER)
	{
		return;
	}
	if (CurrentMode == ECameraInteractionMode::Panning
		|| CurrentMode == ECameraInteractionMode::Rotating
		|| CurrentMode == ECameraInteractionMode::AdjustingAltitude
		|| CurrentMode == ECameraInteractionMode::FlyingToTarget
		|| bPanInertiaActive)
	{
		StopRotateInertia();
		return;
	}

	const float Damp = FMath::Max(RotateInertiaDamping, 0.5f);
	const float Fade = FMath::Exp(-Damp * DeltaTime);
	RotateInertiaYawRate *= Fade;
	RotateInertiaPitchRate *= Fade;

	const float Stop = FMath::Max(RotateInertiaStopSpeed, 1.f);
	if (FMath::Abs(RotateInertiaYawRate) < Stop && FMath::Abs(RotateInertiaPitchRate) < Stop)
	{
		StopRotateInertia();
		return;
	}

	ApplyRotateByDegrees(RotateInertiaYawRate * DeltaTime, RotateInertiaPitchRate * DeltaTime);

	if (UWorld* World = GetWorld())
	{
		LastOrbitInputWorldTime = World->GetTimeSeconds();
	}
}

void ABPC_Pawn::OnAltitudeStarted()
{
	if (CurrentMode == ECameraInteractionMode::AdjustingAltitude)
	{
		return;
	}

	if (CurrentMode == ECameraInteractionMode::FlyingToTarget)
	{
		StopFlying(true);
	}
	if (CurrentMode == ECameraInteractionMode::Rotating)
	{
		EndRotateMode(false);
	}
	if (CurrentMode == ECameraInteractionMode::Panning)
	{
		StopPanInertia();
		CurrentMode = ECameraInteractionMode::Idle;
	}

	StopPanInertia();
	StopRotateInertia();
	ResetMouseSample();
	CurrentMode = ECameraInteractionMode::AdjustingAltitude;
}

void ABPC_Pawn::OnAltitudeCompleted()
{
	if (CurrentMode != ECameraInteractionMode::AdjustingAltitude)
	{
		return;
	}

	CurrentMode = ECameraInteractionMode::Idle;
	ResetMouseSample();
}

bool ABPC_Pawn::TryGetZoomFocusWorldPoint(FVector& OutFocus) const
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	UWorld* World = GetWorld();
	if (!PC || !World || !SpringArm)
	{
		return false;
	}

	FVector2D MousePos;
	if (!ReadViewportMousePos(MousePos))
	{
		return false;
	}

	FVector RayOrigin;
	FVector RayDir;
	if (!PC->DeprojectScreenPositionToWorld(MousePos.X, MousePos.Y, RayOrigin, RayDir))
	{
		return false;
	}
	RayDir = RayDir.GetSafeNormal();
	if (RayDir.IsNearlyZero())
	{
		return false;
	}

	const FVector TraceEnd = RayOrigin + RayDir * 10000000.f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ZoomToCursor), /*bTraceComplex*/ true);
	Params.AddIgnoredActor(const_cast<ABPC_Pawn*>(this));

	FHitResult Hit;
	const ECollisionChannel Channels[] = {
		ECC_Visibility,
		ECC_WorldStatic,
		ECC_WorldDynamic,
		ECC_Camera
	};
	for (const ECollisionChannel Channel : Channels)
	{
		if (World->LineTraceSingleByChannel(Hit, RayOrigin, TraceEnd, Channel, Params) && Hit.bBlockingHit)
		{
			OutFocus = Hit.ImpactPoint;
			return true;
		}
	}

	// 无网格命中：与轨道枢轴相交的深度平面（法线=相机→枢轴），保证仍按鼠标射线缩放
	const FVector Cam = GetCameraWorldLocation();
	const FVector Pivot = GetActorLocation();
	FVector PlaneNormal = (Cam - Pivot).GetSafeNormal();
	if (PlaneNormal.IsNearlyZero())
	{
		PlaneNormal = Camera ? -Camera->GetForwardVector() : -RayDir;
	}

	const float Denom = FVector::DotProduct(RayDir, PlaneNormal);
	if (FMath::Abs(Denom) > KINDA_SMALL_NUMBER)
	{
		const float T = FVector::DotProduct(Pivot - RayOrigin, PlaneNormal) / Denom;
		if (T > 10.f)
		{
			OutFocus = RayOrigin + RayDir * T;
			return true;
		}
	}

	OutFocus = RayOrigin + RayDir * FMath::Max(SpringArm->TargetArmLength, 500.f);
	return true;
}

void ABPC_Pawn::ApplyZoomNotches(float NotchCount)
{
	if (FMath::IsNearlyZero(NotchCount) || !SpringArm)
	{
		return;
	}

	if (CurrentMode == ECameraInteractionMode::FlyingToTarget)
	{
		StopFlying(true);
	}

	/**
	 * 以鼠标位置为缩放中心：
	 * 整机（枢轴+相机）沿「相机 → 鼠标下世界点」射线平移。
	 * 锚点始终落在同一条视线射线上，因此屏幕上鼠标所指位置保持不动。
	 * ScrollUp → NotchCount < 0 → 移向锚点（放大）；ScrollDown → 远离锚点（缩小）。
	 */
	FVector Focus;
	if (!TryGetZoomFocusWorldPoint(Focus))
	{
		SetActorLocation(
			GetActorLocation() + SpringArm->GetForwardVector() * (NotchCount * ZoomSpeed),
			false,
			nullptr,
			ETeleportType::TeleportPhysics);
		return;
	}

	const FVector Cam = GetCameraWorldLocation();
	FVector ToFocus = Focus - Cam;
	const float Dist = ToFocus.Size();
	if (Dist < 1.f)
	{
		SetActorLocation(
			GetActorLocation() + SpringArm->GetForwardVector() * (NotchCount * ZoomSpeed),
			false,
			nullptr,
			ETeleportType::TeleportPhysics);
		return;
	}

	const FVector Dir = ToFocus / Dist;
	// NotchCount=-1(滚轮上) → Move>0 → 靠近焦点
	float Move = -NotchCount * ZoomSpeed;
	if (Move > 0.f)
	{
		Move = FMath::Min(Move, Dist * 0.92f);
	}

	SetActorLocation(
		GetActorLocation() + Dir * Move,
		false,
		nullptr,
		ETeleportType::TeleportPhysics);
}

bool ABPC_Pawn::FlyToUnderCursor()
{
	// Web 双击主路径：不依赖 PS 两次点击边沿是否完整
	ClearLeftMouseState(false);
	LastClickTime = -1.f; // 防止与随后到达的 PS MouseUp 再拼成一次「编辑器双击」
	CancelSingleClickSelect();
	if (GetWorld())
	{
		IgnoreEditorDoubleClickUntilTime = GetWorld()->GetTimeSeconds() + 0.45f;
	}

	if (IsPointerOverPOISearchUI())
	{
		return false;
	}

	// 面积测量：双击完成多边形；否则双击也当作取点（避免吃掉点击）
	if (AMeasureToolActor* Measure = AMeasureToolActor::Find(GetWorld()))
	{
		if (Measure->TryFinishAreaByDoubleClick())
		{
			return true;
		}
		if (Measure->IsMeasuring())
		{
			return TryPickMeasurePointUnderCursor();
		}
	}

	if (TryHandlePOIClick(true))
	{
		return true;
	}

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		return false;
	}

	FHitResult Hit;
	if (PC->GetHitResultUnderCursor(ECC_Visibility, true, Hit))
	{
		NotifyElementInteraction(Hit.GetActor(), true);
		if (UBuildingFloorService* Floors = UBuildingFloorService::Get(GetWorld()))
		{
			// Expanded building: floor double-click draws that slab (drawer), then still fly closer
			Floors->TryHandleFloorDoubleClick(Hit.GetActor());
		}
		StartFlyToTarget(Hit);
		return true;
	}

	return false;
}

bool ABPC_Pawn::TryHandleEditorDoubleClick()
{
	/**
	 * 像素流网页已绑定时：双击只走浏览器 dblclick → flyToCursor / flyToPoi。
	 * 若此处再认 PS 的两次 MouseUp，会与浏览器各计一次，表现为要点第三次才飞。
	 */
	if (const UUDTCommunicationSubsystem* UDT = UUDTCommunicationSubsystem::Get())
	{
		if (UDT->IsPoiWebOverlayEnabled())
		{
			LastClickTime = -1.f;
			return false;
		}
	}

	// 刚收到网页 flyToCursor 后短时间内忽略 PS MouseUp 拼双击（防第三次才飞）
	if (GetWorld() && IgnoreEditorDoubleClickUntilTime > 0.f
		&& GetWorld()->GetTimeSeconds() < IgnoreEditorDoubleClickUntilTime)
	{
		LastClickTime = -1.f;
		return false;
	}

	FVector2D CurrentPos;
	if (!ReadViewportMousePos(CurrentPos))
	{
		return false;
	}

	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	const bool bIsDoubleClick =
		LastClickTime >= 0.f
		&& (Now - LastClickTime) <= LeftMouseDBClickTime
		&& FVector2D::Distance(CurrentPos, LastClickScreenPos) <= DoubleClickDistanceThreshold;

	LastClickTime = Now;
	LastClickScreenPos = CurrentPos;

	if (!bIsDoubleClick)
	{
		ScheduleSingleClickSelect();
		return false;
	}

	// 消费掉双击，避免三连触发第二次飞向
	LastClickTime = -1.f;
	CancelSingleClickSelect();

	// 面积测量：双击完成多边形；垂直测量双击也取点
	if (AMeasureToolActor* Measure = AMeasureToolActor::Find(GetWorld()))
	{
		if (Measure->TryFinishAreaByDoubleClick())
		{
			return true;
		}
		if (Measure->IsMeasuring())
		{
			return TryPickMeasurePointUnderCursor();
		}
	}

	// 双击优先命中 POI 图标（屏幕空间），再射线飞向地面
	if (TryHandlePOIClick(true))
	{
		return true;
	}

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		return false;
	}

	FHitResult Hit;
	if (PC->GetHitResultUnderCursor(ECC_Visibility, true, Hit))
	{
		NotifyElementInteraction(Hit.GetActor(), true);
		if (UBuildingFloorService* Floors = UBuildingFloorService::Get(GetWorld()))
		{
			// Expanded building: floor double-click draws that slab (drawer), then still fly closer
			Floors->TryHandleFloorDoubleClick(Hit.GetActor());
		}
		StartFlyToTarget(Hit);
		return true;
	}

	return false;
}

bool ABPC_Pawn::TryHandlePOIClick(bool bFromDoubleClick)
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	FVector2D MousePos;
	if (!PC || !ReadViewportMousePos(MousePos))
	{
		return false;
	}

	APOIActor* BestPOI = nullptr;
	float BestScore = TNumericLimits<float>::Max();

	// 双通道拾取：屏幕像素圆 + 世界射线（不依赖出流分辨率与鼠标像素是否严格对齐）
	for (TActorIterator<APOIActor> It(GetWorld()); It; ++It)
	{
		APOIActor* POI = *It;
		if (!IsValid(POI))
		{
			continue;
		}

		float Score = 0.f;
		if (POI->TryCursorHit(PC, MousePos, Score) && Score < BestScore)
		{
			BestScore = Score;
			BestPOI = POI;
		}
	}

	// 兜底：Visibility 射线打到 PickSphere / POI
	if (!BestPOI)
	{
		FHitResult Hit;
		if (PC->GetHitResultUnderCursor(ECC_Visibility, true, Hit))
		{
			BestPOI = Cast<APOIActor>(Hit.GetActor());
			if (!BestPOI && Hit.GetActor())
			{
				BestPOI = Hit.GetActor()->GetOwner() ? Cast<APOIActor>(Hit.GetActor()->GetOwner()) : nullptr;
			}
		}
	}

	if (!BestPOI)
	{
		return false;
	}

	NotifyElementInteraction(BestPOI, bFromDoubleClick);
	FlyToPOI(BestPOI);
	if (bFromDoubleClick)
	{
		UBuildingFloorService::NotifyBuildingUiForPoi(BestPOI);
	}
	return true;
}

void ABPC_Pawn::NotifyElementInteraction(AActor* Actor, bool bDoubleClick)
{
	if (!IsValid(Actor))
	{
		return;
	}

	// 选中事件默认否；组件可挂在父 Actor，点击可能打到子网格
	UUDTEntityComponent* SelectComp = UUDTEntityComponent::FindSelectionEventComponent(Actor);
	if (!SelectComp)
	{
		UE_LOG(LogTemp, Display,
			TEXT("[Select] 跳过「%s」：未找到选中事件=是的业务组件（请确认组件挂在该模型或其父级上）"),
			*GetNameSafe(Actor));
		return;
	}

	AActor* EntityActor = SelectComp->GetOwner();
	AActor* OutlineActor = FUDTSelectionOutline::ResolveOutlineTarget(Actor);
	if (!IsValid(OutlineActor))
	{
		OutlineActor = FUDTSelectionOutline::ResolveOutlineTarget(EntityActor);
	}
	if (!IsValid(OutlineActor))
	{
		OutlineActor = IsValid(EntityActor) ? EntityActor : Actor;
	}

	ApplySelectionOutline(OutlineActor);

	UE_LOG(LogTemp, Display,
		TEXT("[Select] 选中事件命中 hit=%s entity=%s outline=%s selectionEvent=1"),
		*GetNameSafe(Actor), *GetNameSafe(EntityActor), *GetNameSafe(OutlineActor));

	UUDTCommunicationSubsystem* UDT = UUDTCommunicationSubsystem::Get();
	if (!UDT || !UDT->GetRegistry())
	{
		return;
	}

	UUDTEntityRegistry* Registry = UDT->GetRegistry();
	AActor* RegistryActor = IsValid(EntityActor) ? EntityActor : Actor;

	FName EntityId = Registry->FindEntityIdByActor(RegistryActor);
	if (EntityId.IsNone())
	{
		if (!SelectComp->EntityId.IsEmpty())
		{
			EntityId = FName(*SelectComp->EntityId);
			Registry->RegisterActor(EntityId, RegistryActor);
		}
	}
	if (EntityId.IsNone() && RegistryActor->Tags.Num() > 0)
	{
		EntityId = RegistryActor->Tags[0];
	}
	if (EntityId.IsNone())
	{
		EntityId = FName(*RegistryActor->GetName());
	}

	FString ElementType = SelectComp->ElementType;

	// 拆解/高亮应对「关联模型」的 EntityId，而非 POI 标签
	FName ModelEntityId = NAME_None;
	if (const APOIActor* POI = Cast<APOIActor>(RegistryActor))
	{
		if (AActor* Model = POI->GetAssociatedModel())
		{
			ModelEntityId = Registry->FindEntityIdByActor(Model);
			if (ModelEntityId.IsNone())
			{
				if (const UUDTEntityComponent* ModelComp = Model->FindComponentByClass<UUDTEntityComponent>())
				{
					if (!ModelComp->EntityId.IsEmpty())
					{
						ModelEntityId = FName(*ModelComp->EntityId);
						Registry->RegisterActor(ModelEntityId, Model);
					}
				}
			}
			if (ElementType.IsEmpty() && !ModelEntityId.IsNone())
			{
				if (const UUDTEntityComponent* ModelComp = Model->FindComponentByClass<UUDTEntityComponent>())
				{
					ElementType = ModelComp->ElementType;
				}
			}
		}
	}

	const FName SelectId = ModelEntityId.IsNone() ? EntityId : ModelEntityId;
	Registry->SetSelected(SelectId);
	UDT->EmitElementClick(EntityId, bDoubleClick, RegistryActor->GetActorLocation(), ModelEntityId, ElementType);

	UE_LOG(LogTemp, Display,
		TEXT("[Select] 选中高亮 ok hit=%s entity=%s outline=%s id=%s"),
		*GetNameSafe(Actor), *GetNameSafe(RegistryActor), *GetNameSafe(OutlineActor), *EntityId.ToString());
}

void ABPC_Pawn::EnsureSelectionOutline()
{
	if (!SelectionOutline)
	{
		SelectionOutline = MakeUnique<FUDTSelectionOutline>();
	}
}

void ABPC_Pawn::ApplySelectionOutline(AActor* Actor)
{
	EnsureSelectionOutline();
	if (!SelectionOutline)
	{
		return;
	}
	if (!IsValid(Actor))
	{
		SelectionOutline->ClearOutline(Camera);
		return;
	}

	FUDTSelectionOutlineStyle Style;
	Style.OutlineColor = SelectionOutlineColor;
	Style.OutlineWidthPx = SelectionOutlineWidthPx;
	Style.OutlineGlow = 4.f;
	Style.FillColor = SelectionFillColor;
	Style.FillOpacity = SelectionFillOpacity;
	SelectionOutline->ApplyOutline(Actor, Camera, Style);
}

void ABPC_Pawn::ClearSelectionOutline()
{
	if (SelectionOutline)
	{
		SelectionOutline->ClearOutline(Camera);
	}
}

void ABPC_Pawn::ScheduleSingleClickSelect()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	CancelSingleClickSelect();
	PendingSingleClickScreenPos = LastClickScreenPos;
	World->GetTimerManager().SetTimer(
		SingleClickSelectTimer,
		this,
		&ABPC_Pawn::OnSingleClickSelectTimeout,
		FMath::Max(0.05f, LeftMouseDBClickTime),
		false);
}

void ABPC_Pawn::CancelSingleClickSelect()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SingleClickSelectTimer);
	}
}

void ABPC_Pawn::OnSingleClickSelectTimeout()
{
	FVector2D Pos;
	if (ReadViewportMousePos(Pos)
		&& FVector2D::Distance(Pos, PendingSingleClickScreenPos) > DoubleClickDistanceThreshold)
	{
		return;
	}
	TrySelectUnderCursor();
}

APOIActor* ABPC_Pawn::FindPOIUnderCursor() const
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	FVector2D MousePos;
	if (!PC || !ReadViewportMousePos(MousePos) || !GetWorld())
	{
		return nullptr;
	}

	APOIActor* BestPOI = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	for (TActorIterator<APOIActor> It(GetWorld()); It; ++It)
	{
		APOIActor* POI = *It;
		if (!IsValid(POI))
		{
			continue;
		}
		float Score = 0.f;
		if (POI->TryCursorHit(PC, MousePos, Score) && Score < BestScore)
		{
			BestScore = Score;
			BestPOI = POI;
		}
	}

	if (!BestPOI)
	{
		FHitResult Hit;
		if (PC->GetHitResultUnderCursor(ECC_Visibility, true, Hit))
		{
			BestPOI = Cast<APOIActor>(Hit.GetActor());
			if (!BestPOI && Hit.GetActor())
			{
				BestPOI = Hit.GetActor()->GetOwner() ? Cast<APOIActor>(Hit.GetActor()->GetOwner()) : nullptr;
			}
		}
	}
	return BestPOI;
}

AActor* ABPC_Pawn::FindStaticMeshUnderCursor() const
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	UWorld* World = GetWorld();
	if (!PC || !World)
	{
		return nullptr;
	}

	auto ResolveHit = [](const FHitResult& Hit) -> AActor*
	{
		AActor* Actor = Hit.GetActor();
		if (!IsValid(Actor))
		{
			return nullptr;
		}
		if (AActor* Outline = FUDTSelectionOutline::ResolveOutlineTarget(Actor))
		{
			return Outline;
		}
		// 非 StaticMeshActor 但挂了「选中事件」的业务体（蓝图网格等）仍可点选
		if (UUDTEntityComponent::FindSelectionEventComponent(Actor))
		{
			return Actor;
		}
		return nullptr;
	};

	auto TraceChannel = [&](ECollisionChannel Channel) -> AActor*
	{
		FVector2D MousePos;
		if (!ReadViewportMousePos(MousePos))
		{
			return nullptr;
		}

		FVector Origin;
		FVector Dir;
		if (!PC->DeprojectScreenPositionToWorld(MousePos.X, MousePos.Y, Origin, Dir))
		{
			return nullptr;
		}

		const FVector End = Origin + Dir * 10000000.f;
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(UDTSelectMesh), /*bTraceComplex*/ true);
		Params.bReturnPhysicalMaterial = false;
		Params.AddIgnoredActor(const_cast<ABPC_Pawn*>(this));
		if (World->LineTraceSingleByChannel(Hit, Origin, End, Channel, Params))
		{
			return ResolveHit(Hit);
		}
		return nullptr;
	};

	if (AActor* Target = TraceChannel(ECC_Visibility))
	{
		return Target;
	}
	return TraceChannel(ECC_WorldStatic);
}

void ABPC_Pawn::TrySelectUnderCursor()
{
	if (IsPointerOverPOISearchUI())
	{
		return;
	}

	if (AMeasureToolActor* Measure = AMeasureToolActor::Find(GetWorld()))
	{
		if (Measure->IsMeasuring())
		{
			TryPickMeasurePointUnderCursor();
			return;
		}
	}

	// 优先描边场景 StaticMeshActor，避免大范围 POI 拾取球抢走点击
	if (AActor* MeshActor = FindStaticMeshUnderCursor())
	{
		NotifyElementInteraction(MeshActor, false);
		return;
	}

	if (APOIActor* POI = FindPOIUnderCursor())
	{
		NotifyElementInteraction(POI, false);
		return;
	}

	ClearSelectionOutline();
}

bool ABPC_Pawn::TryPickMeasurePointUnderCursor()
{
	AMeasureToolActor* Measure = AMeasureToolActor::Find(GetWorld());
	if (!Measure || !Measure->IsMeasuring())
	{
		return false;
	}

	// 必须走测量工具的贴地解析（含竖直吸附），禁止 FocusZ 平面直接落点
	FVector CursorPt;
	if (Measure->ResolveCursorWorldPoint(CursorPt))
	{
		return Measure->TryAddWorldPoint(CursorPt);
	}

	UE_LOG(LogTemp, Warning, TEXT("[Measure] cannot resolve ground under cursor"));
	return false;
}

void ABPC_Pawn::FlyToActor(AActor* Target)
{
	if (!IsValid(Target))
	{
		return;
	}

	if (APOIActor* POI = Cast<APOIActor>(Target))
	{
		FlyToPOI(POI);
		return;
	}

	StartFlyToTargetInternal(Target->GetActorLocation(), Target, /*bFromPOILabel*/ false);
}

void ABPC_Pawn::FlyToPOI(APOIActor* POI)
{
	if (!IsValid(POI))
	{
		return;
	}

	UpdateAssociatedModelVisibilityForPOIJump(POI);

	FBox AssociatedBox;
	if (POI->TryGetAssociatedModelBounds(AssociatedBox))
	{
		const float Padding = FMath::Clamp(POI->Display.AssociatedModelFramePadding, 1.05f, 3.f);
		// 按关联模型包围盒取景；飞停近正俯视
		if (CurrentMode == ECameraInteractionMode::FlyingToTarget)
		{
			StopFlying(true);
		}

		const FVector Center = AssociatedBox.GetCenter();
		const FVector Ext = AssociatedBox.GetExtent();
		FlyTargetLocation = Center;
		CurrentFlyTarget = POI;

		const float FovDeg = (Camera && Camera->FieldOfView > 1.f) ? Camera->FieldOfView : 90.f;
		const float HalfV = FMath::DegreesToRadians(FovDeg * 0.5f);
		const float Aspect = 16.f / 9.f;
		const float HalfH = FMath::Atan(FMath::Tan(HalfV) * Aspect);

		const float SphereR = Ext.Size();
		const float DistSphere = SphereR / FMath::Max(FMath::Sin(FMath::Min(HalfV, HalfH)), 0.08f);
		const float DistW = FMath::Max(Ext.X, Ext.Y) / FMath::Max(FMath::Tan(HalfH), 0.08f);
		const float DistHgt = Ext.Z / FMath::Max(FMath::Tan(HalfV), 0.08f);
		float Desired = FMath::Max3(DistSphere, DistW, DistHgt) * Padding;
		Desired = FMath::Clamp(Desired, MinArmLength, 50000.f);
		if (Desired > MaxArmLength)
		{
			MaxArmLength = Desired;
		}
		FlyTargetArmLength = FMath::Clamp(Desired, MinArmLength, MaxArmLength);
		bInterpArmDuringFly = true;

		FlyStartSpringRotation = SpringArm ? SpringArm->GetRelativeRotation() : FRotator::ZeroRotator;
		ResolveFlySettingsFromTarget(POI, /*bFromPOILabel*/ true);
		BuildArcFlyPath(GetActorLocation(), FlyTargetLocation);
		ApplyPOINearTopDownTargetRotation();

		CurrentMode = ECameraInteractionMode::FlyingToTarget;
		ClearLeftMouseState(false);
		OnFlyToTargetStarted(CurrentFlyTarget, FlyTargetLocation);
		return;
	}

	// 未配置关联模型：飞向标签点 + 固定臂长 + 近正俯视
	StartFlyToTargetInternal(POI->GetActorLocation(), POI, /*bFromPOILabel*/ true);
}

void ABPC_Pawn::ApplyPOINearTopDownTargetRotation()
{
	const float Yaw = SpringArm
		? SpringArm->GetRelativeRotation().Yaw
		: FlyStartSpringRotation.Yaw;
	// 约 -85°；受 MinPitch（默认 -80）夹紧，避开 -90° 万向节极限
	const float Pitch = FMath::Clamp(-85.f, MinPitch, MaxPitch);
	FlyTargetSpringRotation = FRotator(Pitch, Yaw, 0.f);
}

void ABPC_Pawn::RestorePOIJumpHiddenModel()
{
	if (AActor* Prev = POIJumpHiddenModel.Get())
	{
		Prev->SetActorHiddenInGame(false);
	}
	POIJumpHiddenModel.Reset();
}

void ABPC_Pawn::UpdateAssociatedModelVisibilityForPOIJump(APOIActor* NewPOI)
{
	AActor* NewModel = nullptr;
	bool bHideNew = false;
	if (IsValid(NewPOI))
	{
		NewModel = NewPOI->GetAssociatedModel();
		bHideNew = NewPOI->Display.bHideAssociatedModelOnFlyTo && IsValid(NewModel);
	}

	AActor* PrevModel = POIJumpHiddenModel.Get();
	// 离开隐藏态：目标不再藏，或换成了另一个模型
	if (IsValid(PrevModel) && (!bHideNew || PrevModel != NewModel))
	{
		PrevModel->SetActorHiddenInGame(false);
	}

	if (bHideNew)
	{
		NewModel->SetActorHiddenInGame(true);
		POIJumpHiddenModel = NewModel;
	}
	else
	{
		POIJumpHiddenModel.Reset();
	}
}

void ABPC_Pawn::CaptureHomeView()
{
	HomeViewLocation = GetActorLocation();
	HomeViewSpringRotation = SpringArm ? SpringArm->GetRelativeRotation() : FRotator::ZeroRotator;
	HomeViewArmLength = SpringArm ? SpringArm->TargetArmLength : DefaultArmLength;
	bHomeViewCaptured = true;
}

void ABPC_Pawn::ResetToHomeView()
{
	if (!bHomeViewCaptured)
	{
		CaptureHomeView();
	}

	RestorePOIJumpHiddenModel();

	StopPanInertia();
	StopRotateInertia();
	SetExternalViewDrive(false);
	if (CurrentMode == ECameraInteractionMode::FlyingToTarget)
	{
		StopFlying(true);
	}

	FlyTargetLocation = HomeViewLocation;
	CurrentFlyTarget = nullptr;
	FlyTargetArmLength = HomeViewArmLength;
	bInterpArmDuringFly = true;
	FlyStartSpringRotation = SpringArm ? SpringArm->GetRelativeRotation() : FRotator::ZeroRotator;
	ResolveFlySettingsFromTarget(nullptr, /*bFromPOILabel*/ false);
	BuildArcFlyPath(GetActorLocation(), FlyTargetLocation);
	FlyTargetSpringRotation = HomeViewSpringRotation;
	FlyTargetSpringRotation.Pitch = FMath::Clamp(FlyTargetSpringRotation.Pitch, MinPitch, MaxPitch);
	FlyTargetSpringRotation.Roll = 0.f;
	CurrentMode = ECameraInteractionMode::FlyingToTarget;
	ClearLeftMouseState(false);
	OnFlyToTargetStarted(nullptr, FlyTargetLocation);
}

void ABPC_Pawn::FlyToTopDownView()
{
	StopPanInertia();
	StopRotateInertia();
	SetExternalViewDrive(false);
	if (CurrentMode == ECameraInteractionMode::FlyingToTarget)
	{
		StopFlying(true);
	}

	FlyTargetLocation = GetActorLocation();
	CurrentFlyTarget = nullptr;
	const float DesiredArm = FMath::Clamp(DefaultArmLength * 4.f, MinArmLength, MaxArmLength);
	FlyTargetArmLength = DesiredArm;
	bInterpArmDuringFly = true;
	FlyStartSpringRotation = SpringArm ? SpringArm->GetRelativeRotation() : FRotator::ZeroRotator;
	ResolveFlySettingsFromTarget(nullptr, /*bFromPOILabel*/ false);
	BuildArcFlyPath(GetActorLocation(), FlyTargetLocation);
	const float Yaw = SpringArm ? SpringArm->GetRelativeRotation().Yaw : 0.f;
	FlyTargetSpringRotation = FRotator(FMath::Clamp(-88.f, MinPitch, MaxPitch), Yaw, 0.f);
	CurrentMode = ECameraInteractionMode::FlyingToTarget;
	ClearLeftMouseState(false);
	OnFlyToTargetStarted(nullptr, FlyTargetLocation);
}

void ABPC_Pawn::FlyToLocation(FVector Location, AActor* OptionalFocusTarget)
{
	StartFlyToTargetInternal(Location, OptionalFocusTarget, /*bFromPOILabel*/ false);
}

void ABPC_Pawn::FlyToFocus(FVector Location, float PreferredArmLength)
{
	if (CurrentMode == ECameraInteractionMode::FlyingToTarget)
	{
		StopFlying(true);
	}

	FlyTargetLocation = Location;
	CurrentFlyTarget = nullptr;

	const float Desired = PreferredArmLength > 0.f ? PreferredArmLength : DefaultArmLength;
	if (Desired > MaxArmLength)
	{
		MaxArmLength = Desired;
	}
	FlyTargetArmLength = FMath::Clamp(Desired, MinArmLength, MaxArmLength);
	bInterpArmDuringFly = true;

	const FRotator Cur = SpringArm ? SpringArm->GetRelativeRotation() : FRotator::ZeroRotator;
	FlyStartSpringRotation = Cur;
	ResolveFlySettingsFromTarget(nullptr, /*bFromPOILabel*/ false);
	BuildArcFlyPath(GetActorLocation(), FlyTargetLocation);

	FlyTargetSpringRotation = FRotator(
		FMath::Clamp(-28.f, MinPitch, MaxPitch),
		Cur.Yaw,
		0.f);

	CurrentMode = ECameraInteractionMode::FlyingToTarget;
	ClearLeftMouseState(false);
	OnFlyToTargetStarted(nullptr, FlyTargetLocation);
}

void ABPC_Pawn::FlyToFitBounds(const FBox& Bounds, float Padding, float PitchDeg)
{
	if (!Bounds.IsValid)
	{
		return;
	}

	if (CurrentMode == ECameraInteractionMode::FlyingToTarget)
	{
		StopFlying(true);
	}

	const FVector Center = Bounds.GetCenter();
	const FVector Ext = Bounds.GetExtent();
	FlyTargetLocation = Center;
	CurrentFlyTarget = nullptr;

	const float FovDeg = (Camera && Camera->FieldOfView > 1.f) ? Camera->FieldOfView : 90.f;
	const float HalfV = FMath::DegreesToRadians(FovDeg * 0.5f);
	const float Aspect = 16.f / 9.f;
	const float HalfH = FMath::Atan(FMath::Tan(HalfV) * Aspect);

	const float SphereR = Ext.Size();
	const float DistSphere = SphereR / FMath::Max(FMath::Sin(FMath::Min(HalfV, HalfH)), 0.08f);
	const float DistW = FMath::Max(Ext.X, Ext.Y) / FMath::Max(FMath::Tan(HalfH), 0.08f);
	const float DistHgt = Ext.Z / FMath::Max(FMath::Tan(HalfV), 0.08f);
	const float Pad = FMath::Clamp(Padding, 1.05f, 3.f);
	float Desired = FMath::Max3(DistSphere, DistW, DistHgt) * Pad;
	Desired = FMath::Clamp(Desired, MinArmLength, 50000.f);

	if (Desired > MaxArmLength)
	{
		MaxArmLength = Desired;
	}
	FlyTargetArmLength = FMath::Clamp(Desired, MinArmLength, MaxArmLength);
	bInterpArmDuringFly = true;

	const FRotator Cur = SpringArm ? SpringArm->GetRelativeRotation() : FRotator::ZeroRotator;
	FlyStartSpringRotation = Cur;
	ResolveFlySettingsFromTarget(nullptr, /*bFromPOILabel*/ false);
	BuildArcFlyPath(GetActorLocation(), FlyTargetLocation);

	FlyTargetSpringRotation = FRotator(
		FMath::Clamp(PitchDeg, MinPitch, MaxPitch),
		Cur.Yaw,
		0.f);

	CurrentMode = ECameraInteractionMode::FlyingToTarget;
	ClearLeftMouseState(false);
	OnFlyToTargetStarted(nullptr, FlyTargetLocation);
}

void ABPC_Pawn::StartFlyToTarget(const FHitResult& Hit)
{
	// 点场景模型 / 地面：直线飞入（即使命中 POI 碰撞体也不走弧形）
	StartFlyToTargetInternal(Hit.ImpactPoint, Hit.GetActor(), /*bFromPOILabel*/ false);
}

FVector ABPC_Pawn::EvalCubicBezier(const FVector& P0, const FVector& P1, const FVector& P2, const FVector& P3, float T)
{
	const float U = 1.f - T;
	const float UU = U * U;
	const float UUU = UU * U;
	const float TT = T * T;
	const float TTT = TT * T;
	return UUU * P0 + 3.f * UU * T * P1 + 3.f * U * TT * P2 + TTT * P3;
}

FVector ABPC_Pawn::EvalCubicBezierTangent(const FVector& P0, const FVector& P1, const FVector& P2, const FVector& P3, float T)
{
	const float U = 1.f - T;
	return 3.f * U * U * (P1 - P0) + 6.f * U * T * (P2 - P1) + 3.f * T * T * (P3 - P2);
}

float ABPC_Pawn::ApproxCubicBezierLength(const FVector& P0, const FVector& P1, const FVector& P2, const FVector& P3, int32 Samples)
{
	float Len = 0.f;
	FVector Prev = P0;
	const int32 N = FMath::Max(Samples, 4);
	for (int32 i = 1; i <= N; ++i)
	{
		const float T = static_cast<float>(i) / static_cast<float>(N);
		const FVector Cur = EvalCubicBezier(P0, P1, P2, P3, T);
		Len += FVector::Dist(Prev, Cur);
		Prev = Cur;
	}
	return Len;
}

void ABPC_Pawn::ResolveFlySettingsFromTarget(AActor* Target, bool bFromPOILabel)
{
	ActiveFlyStraightPortion = FlyStraightPortion;
	ActiveFlyArcLateralFactor = FlyArcLateralFactor;
	ActiveFlyArcHeightFactor = FlyArcHeightFactor;
	ActiveFlyDurationOverride = 0.f;

	if (!bFromPOILabel)
	{
		// 点击模型 / 地面命中：始终直线飞入
		ActiveFlyInStyle = EPOIFlyInStyle::Straight;
		return;
	}

	// 点击 POI 标签：弧形飞入（可用每 POI 相机配置）
	ActiveFlyInStyle = (DefaultFlyInStyle == EPOIFlyInStyle::Straight)
		? EPOIFlyInStyle::FullArc
		: DefaultFlyInStyle;

	if (const APOIActor* POI = Cast<APOIActor>(Target))
	{
		if (POI->Camera.FlyInStyle != EPOIFlyInStyle::UseCameraDefault)
		{
			ActiveFlyInStyle = POI->Camera.FlyInStyle;
			ActiveFlyStraightPortion = POI->Camera.FlyStraightPortion;
			ActiveFlyArcLateralFactor = POI->Camera.FlyArcLateralFactor;
			ActiveFlyArcHeightFactor = POI->Camera.FlyArcHeightFactor;
		}
		// 标签点击不允许直线：若配成直线则改为全程弧形
		if (ActiveFlyInStyle == EPOIFlyInStyle::Straight
			|| ActiveFlyInStyle == EPOIFlyInStyle::UseCameraDefault)
		{
			ActiveFlyInStyle = EPOIFlyInStyle::FullArc;
		}
		if (POI->Camera.FlyInDuration > KINDA_SMALL_NUMBER)
		{
			ActiveFlyDurationOverride = POI->Camera.FlyInDuration;
		}
	}
}

void ABPC_Pawn::BuildArcFlyPath(const FVector& StartLocation, const FVector& EndLocation)
{
	FlyPathStart = StartLocation;
	FlyPathEnd = EndLocation;

	const float TotalDist = FVector::Dist(StartLocation, EndLocation);
	bFlyArcValid = false;
	FlyPathC1 = EndLocation;
	FlyPathC2 = EndLocation;
	FlyArcLength = 0.f;

	const bool bStraightOnly = (ActiveFlyInStyle == EPOIFlyInStyle::Straight);
	const bool bFullArc = (ActiveFlyInStyle == EPOIFlyInStyle::FullArc);

	float Split = FMath::Clamp(ActiveFlyStraightPortion, 0.1f, 0.95f);
	if (bFullArc)
	{
		Split = 0.f;
	}
	else if (bStraightOnly)
	{
		Split = 1.f;
	}

	FlyPathMid = FMath::Lerp(StartLocation, EndLocation, FMath::Clamp(Split, 0.f, 1.f));
	if (bFullArc)
	{
		FlyPathMid = StartLocation;
	}

	FlyStraightLength = FVector::Dist(FlyPathStart, FlyPathMid);

	if (!bStraightOnly && TotalDist > 10.f)
	{
		FVector Chord = FlyPathEnd - FlyPathMid;
		if (bFullArc)
		{
			Chord = FlyPathEnd - FlyPathStart;
			FlyPathMid = FlyPathStart;
			FlyStraightLength = 0.f;
		}

		const float ChordLen = Chord.Size();
		FVector FlatChord = Chord;
		FlatChord.Z = 0.f;

		if (ChordLen > 10.f)
		{
			const FVector Fwd = Chord / ChordLen;
			FVector FlatFwd = FlatChord;
			if (!FlatFwd.Normalize())
			{
				FlatFwd = Fwd;
			}

			FVector Side = FVector::CrossProduct(FlatFwd, FVector::UpVector).GetSafeNormal();
			if (Side.IsNearlyZero())
			{
				Side = -GetSpringArmHorizontalRight();
			}

			const float L = ChordLen;
			const float Lateral = L * FMath::Max(ActiveFlyArcLateralFactor, 0.6f);
			const float Height = L * ActiveFlyArcHeightFactor;

			FlyPathC1 = FlyPathMid
				+ Fwd * (L * (bFullArc ? 0.35f : 0.4f))
				+ Side * (Lateral * 0.9f)
				+ FVector::UpVector * Height;
			FlyPathC2 = FlyPathEnd
				+ Side * (Lateral * 0.55f)
				- Fwd * (L * 0.12f)
				+ FVector::UpVector * (Height * 0.25f);

			FlyArcLength = ApproxCubicBezierLength(FlyPathMid, FlyPathC1, FlyPathC2, FlyPathEnd);
			bFlyArcValid = FlyArcLength > 1.f;
		}
	}

	if (!bFlyArcValid)
	{
		FlyPathMid = FlyPathEnd;
		FlyStraightLength = TotalDist;
		FlyArcLength = 0.f;
	}

	FlyTotalLength = FMath::Max(FlyStraightLength + FlyArcLength, 1.f);

	if (ActiveFlyDurationOverride > KINDA_SMALL_NUMBER)
	{
		FlyDuration = FMath::Max(ActiveFlyDurationOverride, 0.05f);
	}
	else
	{
		const float DurationFromDist = FlyTotalLength / FMath::Max(FlySpeed * 400.f, 1.f);
		// 夹紧后再缩减 60%，避免蓝图里旧的 Min/Max 把加速抵消掉
		FlyDuration = FMath::Clamp(DurationFromDist, FlyMinDuration, FlyMaxDuration) * 0.4f;
	}
	FlyProgress = 0.f;
}

void ABPC_Pawn::EvalFlyPath(float Progress01, FVector& OutLocation, FVector& OutTangent) const
{
	const float U = FMath::Clamp(Progress01, 0.f, 1.f);

	if (!bFlyArcValid || FlyArcLength <= KINDA_SMALL_NUMBER)
	{
		OutLocation = FMath::Lerp(FlyPathStart, FlyPathEnd, U);
		OutTangent = FlyPathEnd - FlyPathStart;
		return;
	}

	// 按弧长：先走完直线段长度，再走钩形段（真正的「3/4 距离后」）
	const float DistAlong = U * FlyTotalLength;
	if (DistAlong <= FlyStraightLength)
	{
		const float Alpha = FlyStraightLength > KINDA_SMALL_NUMBER
			? (DistAlong / FlyStraightLength)
			: 1.f;
		OutLocation = FMath::Lerp(FlyPathStart, FlyPathMid, Alpha);
		OutTangent = FlyPathMid - FlyPathStart;
		if (OutTangent.IsNearlyZero())
		{
			OutTangent = FlyPathEnd - FlyPathStart;
		}
		return;
	}

	const float ArcDist = DistAlong - FlyStraightLength;
	const float T = FMath::Clamp(ArcDist / FlyArcLength, 0.f, 1.f);
	OutLocation = EvalCubicBezier(FlyPathMid, FlyPathC1, FlyPathC2, FlyPathEnd, T);
	OutTangent = EvalCubicBezierTangent(FlyPathMid, FlyPathC1, FlyPathC2, FlyPathEnd, T);
	if (OutTangent.IsNearlyZero())
	{
		OutTangent = FlyPathEnd - FlyPathMid;
	}
}

void ABPC_Pawn::StartFlyToTargetInternal(const FVector& Location, AActor* Target, bool bFromPOILabel)
{
	StopPanInertia();
	StopRotateInertia();
	if (CurrentMode == ECameraInteractionMode::FlyingToTarget)
	{
		StopFlying(true);
	}

	FlyTargetLocation = Location;
	CurrentFlyTarget = Target;

	bInterpArmDuringFly = false;
	FlyTargetArmLength = DefaultArmLength;

	if (CurrentFlyTarget && CurrentFlyTarget->GetClass()->ImplementsInterface(UFocusTarget::StaticClass()))
	{
		const float Preferred = IFocusTarget::Execute_GetPreferredArmLength(CurrentFlyTarget);
		if (Preferred > 0.f)
		{
			FlyTargetArmLength = FMath::Clamp(Preferred, MinArmLength, MaxArmLength);
			bInterpArmDuringFly = true;
		}
	}

	FlyStartSpringRotation = SpringArm ? SpringArm->GetRelativeRotation() : FRotator::ZeroRotator;
	ResolveFlySettingsFromTarget(CurrentFlyTarget, bFromPOILabel);
	BuildArcFlyPath(GetActorLocation(), FlyTargetLocation);

	if (bFromPOILabel)
	{
		ApplyPOINearTopDownTargetRotation();
	}
	else
	{
		/**
		 * 起飞时锁定终点朝向（用路径 82% 处看向目标）。
		 * 勿用 98%：太靠近目标时 ToPOI≈0，Yaw 不稳定，飞入末端会左右抽搐。
		 */
		FVector ApproachPos, ApproachTangent;
		EvalFlyPath(0.82f, ApproachPos, ApproachTangent);
		{
			const FVector ToPOI = FlyTargetLocation - ApproachPos;
			if (ToPOI.SizeSquared() > FMath::Square(80.f))
			{
				FlyTargetSpringRotation = ToPOI.GetSafeNormal().Rotation();
			}
			else if (!ApproachTangent.IsNearlyZero())
			{
				FlyTargetSpringRotation = ApproachTangent.GetSafeNormal().Rotation();
			}
			else
			{
				FlyTargetSpringRotation = FlyStartSpringRotation;
			}
			FlyTargetSpringRotation.Pitch = FMath::Clamp(FlyTargetSpringRotation.Pitch, MinPitch, MaxPitch);
			FlyTargetSpringRotation.Roll = 0.f;
		}
	}

	CurrentMode = ECameraInteractionMode::FlyingToTarget;
	ClearLeftMouseState(false);
	OnFlyToTargetStarted(CurrentFlyTarget, FlyTargetLocation);
}

void ABPC_Pawn::StopFlying(bool bInterrupted)
{
	if (CurrentMode != ECameraInteractionMode::FlyingToTarget)
	{
		return;
	}

	CurrentMode = ECameraInteractionMode::Idle;
	CurrentFlyTarget = nullptr;
	OnFlyToTargetFinished(bInterrupted);
}

void ABPC_Pawn::ApplyPanDelta(const FVector2D& PixelDelta)
{
	if (PixelDelta.IsNearlyZero() || !SpringArm)
	{
		return;
	}

	SpringArm->bEnableCameraLag = false;
	SpringArm->bEnableCameraRotationLag = false;

	const float PlaneZ = GetActorLocation().Z;
	const float Arm = FMath::Max(SpringArm->TargetArmLength, 100.f);

	// 不用地面反投影。转盘补偿会把枢轴挪到相机旁，Deproject 得到近零位移。
	const FRotator YawOnly(0.f, SpringArm->GetComponentRotation().Yaw, 0.f);
	const FVector Forward = YawOnly.RotateVector(FVector::ForwardVector);
	const FVector Right = YawOnly.RotateVector(FVector::RightVector);
	const float UnitsPerPixel = Arm * 0.25f;
	FVector PanXY = (-Right * PixelDelta.X + Forward * PixelDelta.Y) * UnitsPerPixel;
	PanXY.Z = 0.f;

	constexpr float PanGain = 1.5f;
	PanXY *= PanSpeed * PanGain;
	if (bInvertLeftMousePan)
	{
		PanXY *= -1.f;
	}

	const float MaxStep = Arm * 12.f;
	const float Size = PanXY.Size();
	if (Size > MaxStep && Size > KINDA_SMALL_NUMBER)
	{
		PanXY *= MaxStep / Size;
	}

	FVector NewLocation = GetActorLocation() + PanXY;
	NewLocation.Z = PlaneZ;
	SetActorLocation(NewLocation, false, nullptr, ETeleportType::TeleportPhysics);

	bAppliedPanThisFrame = true;
	if (UWorld* World = GetWorld())
	{
		const float Dt = FMath::Max(World->GetDeltaSeconds(), KINDA_SMALL_NUMBER);
		const FVector InstantVel = PanXY / Dt;
		constexpr float VelBlend = 0.45f;
		PanInertiaVelocity = FMath::Lerp(PanInertiaVelocity, InstantVel, VelBlend);
		PanInertiaVelocity.Z = 0.f;
	}
}

void ABPC_Pawn::ApplyRotateByDegrees(float YawDeltaDeg, float PitchDeltaDeg)
{
	if (!SpringArm || (FMath::IsNearlyZero(YawDeltaDeg) && FMath::IsNearlyZero(PitchDeltaDeg)))
	{
		return;
	}

	const FRotator OldRot = SpringArm->GetRelativeRotation();
	const float NewPitch = FMath::Clamp(OldRot.Pitch + PitchDeltaDeg, MinPitch, MaxPitch);
	SpringArm->SetRelativeRotation(FRotator(NewPitch, OldRot.Yaw + YawDeltaDeg, 0.f));
}

void ABPC_Pawn::ApplyRotateDelta(const FVector2D& PixelDelta)
{
	if (PixelDelta.IsNearlyZero())
	{
		return;
	}

	// 转盘：往左拖场景往左看（Yaw 与鼠标 X 同号）；俯仰仍用 -Y
	const float YawDelta = PixelDelta.X * RotateSpeed;
	const float PitchDelta = -PixelDelta.Y * RotateSpeed;
	ApplyRotateByDegrees(YawDelta, PitchDelta);

	bAppliedRotateThisFrame = true;
	if (UWorld* World = GetWorld())
	{
		const float Dt = FMath::Max(World->GetDeltaSeconds(), KINDA_SMALL_NUMBER);
		constexpr float VelBlend = 0.45f;
		RotateInertiaYawRate = FMath::Lerp(RotateInertiaYawRate, YawDelta / Dt, VelBlend);
		RotateInertiaPitchRate = FMath::Lerp(RotateInertiaPitchRate, PitchDelta / Dt, VelBlend);
	}
}

void ABPC_Pawn::ApplyAltitudeDelta(const FVector2D& PixelDelta)
{
	if (FMath::IsNearlyZero(PixelDelta.Y))
	{
		return;
	}

	FVector NewLocation = GetActorLocation();
	NewLocation.Z = FMath::Clamp(
		NewLocation.Z - PixelDelta.Y * AltitudeSpeed,
		MinAltitudeZ,
		MaxAltitudeZ);
	SetActorLocation(NewLocation, false, nullptr, ETeleportType::TeleportPhysics);
}

FRotator ABPC_Pawn::MakeLookAtPOIRotation(const FVector& PivotLocation) const
{
	const FVector ToPOI = FlyTargetLocation - PivotLocation;
	// 靠近目标时方向对噪声极度敏感，改用起飞时锁定的终点朝向
	if (ToPOI.SizeSquared() < FMath::Square(200.f))
	{
		FRotator Fallback = FlyTargetSpringRotation;
		Fallback.Pitch = FMath::Clamp(Fallback.Pitch, MinPitch, MaxPitch);
		Fallback.Roll = 0.f;
		return Fallback;
	}

	FRotator Look = ToPOI.Rotation();
	Look.Pitch = FMath::Clamp(Look.Pitch, MinPitch, MaxPitch);
	Look.Roll = 0.f;
	return Look;
}

void ABPC_Pawn::HandleFlyToTarget(float DeltaTime)
{
	if (!SpringArm)
	{
		StopFlying(true);
		return;
	}

	FlyProgress = FMath::Clamp(FlyProgress + DeltaTime / FMath::Max(FlyDuration, KINDA_SMALL_NUMBER), 0.f, 1.f);

	FVector NewLocation;
	FVector Tangent;
	EvalFlyPath(FlyProgress, NewLocation, Tangent);
	SetActorLocation(NewLocation, false, nullptr, ETeleportType::TeleportPhysics);

	const float DistToTarget = FVector::Dist(NewLocation, FlyTargetLocation);
	FRotator DesiredRot = MakeLookAtPOIRotation(NewLocation);

	// 近端混入锁定终点朝向，避免弧线甩尾时 Yaw 左右抽 → 场景横向抖
	const float BlendDist = FMath::Max(FlyTargetArmLength * 0.4f, 500.f);
	if (DistToTarget < BlendDist)
	{
		const float Alpha = FMath::SmoothStep(0.f, 1.f, 1.f - DistToTarget / BlendDist);
		DesiredRot = FMath::Lerp(DesiredRot, FlyTargetSpringRotation, Alpha);
		DesiredRot.Pitch = FMath::Clamp(DesiredRot.Pitch, MinPitch, MaxPitch);
		DesiredRot.Roll = 0.f;
	}

	SpringArm->SetRelativeRotation(FMath::RInterpTo(
		SpringArm->GetRelativeRotation(),
		DesiredRot,
		DeltaTime,
		14.f));

	if (bInterpArmDuringFly)
	{
		SpringArm->TargetArmLength = FMath::FInterpTo(
			SpringArm->TargetArmLength,
			FlyTargetArmLength,
			DeltaTime,
			FlySpeed);
	}

	if (FlyProgress >= 1.f - KINDA_SMALL_NUMBER
		|| DistToTarget <= FlyStopDistance)
	{
		SetActorLocation(FlyTargetLocation, false, nullptr, ETeleportType::TeleportPhysics);
		SpringArm->SetRelativeRotation(FlyTargetSpringRotation);
		if (bInterpArmDuringFly)
		{
			SpringArm->TargetArmLength = FlyTargetArmLength;
		}
		StopFlying(false);
	}
}
