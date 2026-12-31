#include "PathFollowerComponent.h"
#include "PathSplineActor.h"
#include "BPC_Pawn.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/LineBatchComponent.h"
#include "Components/SplineComponent.h"
#include "Dom/JsonObject.h"
#include "DrawDebugHelpers.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Base64.h"
#include "Modules/ModuleManager.h"
#include "RenderingThread.h"
#include "TimerManager.h"
#include "UDTCommunicationSubsystem.h"
#include "UDTTypes.h"
#include "UObject/UObjectIterator.h"
#if WITH_EDITOR
#include "ScopedTransaction.h"
#endif

namespace
{
	constexpr float DwellFacingCompleteAngleDeg = 3.f;
	static const FName PathFollowerDroneCamName(TEXT("PathFollowerDroneCam"));

	/** 拖拽结束后再过一会儿才恢复小窗推流/视锥，避免松手瞬间 Capture+ReadPixels 卡顿 */
	constexpr double OrbitBusyPreviewCooldownSec = 0.45;
	double GLastOrbitBusyWorldTime = -1000.0;

	bool IsOrbitCameraBusy(UWorld* World)
	{
		if (!World)
		{
			return false;
		}
		if (ABPC_Pawn::IsAnyOrbitInteractionBusy(World))
		{
			GLastOrbitBusyWorldTime = World->GetTimeSeconds();
			return true;
		}
		return false;
	}

	bool IsOrbitCameraBusyOrCoolingDown(UWorld* World)
	{
		if (IsOrbitCameraBusy(World))
		{
			return true;
		}
		if (!World)
		{
			return false;
		}
		return (World->GetTimeSeconds() - GLastOrbitBusyWorldTime) < OrbitBusyPreviewCooldownSec;
	}

	/** 有样条+机体的 follower 优先推流，避免无航线的“裸机体”抢走黑画面 */
	int32 DronePreviewPriority(const UPathFollowerComponent* F)
	{
		if (!IsValid(F))
		{
			return -1;
		}
		int32 Score = 0;
		if (F->ResolveBoundAgent())
		{
			Score += 1;
		}
		if (F->ResolvePathSpline())
		{
			Score += 10;
		}
		return Score;
	}

	bool ShouldUseSecondLookAheadPoint(const FVector& Dir, float LookAheadMinHorizontalCm, float VerticalSegmentDot)
	{
		if (Dir.IsNearlyZero())
		{
			return true;
		}

		const float HorizontalSize = FVector(Dir.X, Dir.Y, 0.f).Size();
		if (HorizontalSize < LookAheadMinHorizontalCm)
		{
			return true;
		}

		const FVector UnitDir = Dir.GetSafeNormal();
		return FMath::Abs(UnitDir.Z) >= VerticalSegmentDot;
	}

	FRotator FlattenYawOnly(const FRotator& Rot)
	{
		return FRotator(0.f, Rot.Yaw, 0.f);
	}
}

bool UPathFollowerFovCameraModifier::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	if (bForceFOV)
	{
		InOutPOV.FOV = ForcedHorizontalFOV;
	}

	ApplyVisionPostProcess(InOutPOV);
	return true;
}

void UPathFollowerFovCameraModifier::ApplyVisionPostProcess(FMinimalViewInfo& InOutPOV) const
{
	const float Intensity = FMath::Clamp(VisionIntensity, 0.f, 1.f);
	if (VisionMode == EPathVisionEffectMode::Visible || Intensity <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	FPostProcessSettings& PPS = InOutPOV.PostProcessSettings;

	if (VisionMode == EPathVisionEffectMode::Thermal && IsValid(ThermalBlendable))
	{
		PPS.AddBlendable(ThermalBlendable, Intensity);
		return;
	}
	if (VisionMode == EPathVisionEffectMode::Infrared && IsValid(InfraredBlendable))
	{
		PPS.AddBlendable(InfraredBlendable, Intensity);
		return;
	}
	if (VisionMode == EPathVisionEffectMode::Ultraviolet && IsValid(UltravioletBlendable))
	{
		PPS.AddBlendable(UltravioletBlendable, Intensity);
		return;
	}

	// 内置色调：无自定义后处理材质时仍可随时切换。
	PPS.bOverride_ColorSaturation = true;
	PPS.bOverride_ColorContrast = true;
	PPS.bOverride_ColorGamma = true;
	PPS.bOverride_VignetteIntensity = true;

	const float Desat = FMath::Lerp(1.f, 0.f, Intensity);
	PPS.ColorSaturation = FVector4(Desat, Desat, Desat, 1.f);

	if (VisionMode == EPathVisionEffectMode::Infrared)
	{
		PPS.bOverride_SceneColorTint = true;
		const FLinearColor Green(0.15f, 1.f, 0.25f);
		PPS.SceneColorTint = FMath::Lerp(FLinearColor::White, Green, Intensity);
		PPS.ColorContrast = FVector4(
			FMath::Lerp(1.f, 1.45f, Intensity),
			FMath::Lerp(1.f, 1.45f, Intensity),
			FMath::Lerp(1.f, 1.45f, Intensity),
			1.f);
		PPS.ColorGamma = FVector4(
			FMath::Lerp(1.f, 0.85f, Intensity),
			FMath::Lerp(1.f, 0.85f, Intensity),
			FMath::Lerp(1.f, 0.85f, Intensity),
			1.f);
		PPS.VignetteIntensity = FMath::Lerp(0.f, 0.55f, Intensity);
		PPS.bOverride_FilmGrainIntensity = true;
		PPS.FilmGrainIntensity = FMath::Lerp(0.f, 0.4f, Intensity);
		return;
	}

	if (VisionMode == EPathVisionEffectMode::Ultraviolet)
	{
		PPS.bOverride_SceneColorTint = true;
		const FLinearColor Violet(0.55f, 0.2f, 1.f);
		PPS.SceneColorTint = FMath::Lerp(FLinearColor::White, Violet, Intensity);
		PPS.ColorContrast = FVector4(
			FMath::Lerp(1.f, 1.55f, Intensity),
			FMath::Lerp(1.f, 1.35f, Intensity),
			FMath::Lerp(1.f, 1.7f, Intensity),
			1.f);
		PPS.ColorGamma = FVector4(
			FMath::Lerp(1.f, 0.75f, Intensity),
			FMath::Lerp(1.f, 0.85f, Intensity),
			FMath::Lerp(1.f, 1.15f, Intensity),
			1.f);
		PPS.bOverride_ColorGainShadows = true;
		PPS.bOverride_ColorGainHighlights = true;
		PPS.ColorGainShadows = FMath::Lerp(FVector4(1, 1, 1, 1), FVector4(0.2f, 0.05f, 0.85f, 1.f), Intensity);
		PPS.ColorGainHighlights = FMath::Lerp(FVector4(1, 1, 1, 1), FVector4(0.85f, 0.95f, 1.4f, 1.f), Intensity);
		PPS.VignetteIntensity = FMath::Lerp(0.f, 0.4f, Intensity);
		return;
	}

	// Thermal
	PPS.bOverride_SceneColorTint = true;
	PPS.SceneColorTint = FLinearColor::White;
	PPS.ColorContrast = FVector4(
		FMath::Lerp(1.f, 1.35f, Intensity),
		FMath::Lerp(1.f, 1.35f, Intensity),
		FMath::Lerp(1.f, 1.35f, Intensity),
		1.f);
	PPS.VignetteIntensity = FMath::Lerp(0.f, 0.25f, Intensity);

	PPS.bOverride_ColorGainShadows = true;
	PPS.bOverride_ColorGainMidtones = true;
	PPS.bOverride_ColorGainHighlights = true;

	auto LerpGain = [Intensity](const FVector4& Hot) -> FVector4
	{
		return FMath::Lerp(FVector4(1.f, 1.f, 1.f, 1.f), Hot, Intensity);
	};

	switch (ThermalPalette)
	{
	case EPathThermalPalette::WhiteHot:
		PPS.ColorGainShadows = LerpGain(FVector4(0.15f, 0.15f, 0.15f, 1.f));
		PPS.ColorGainMidtones = LerpGain(FVector4(0.75f, 0.75f, 0.75f, 1.f));
		PPS.ColorGainHighlights = LerpGain(FVector4(1.4f, 1.4f, 1.4f, 1.f));
		break;
	case EPathThermalPalette::BlackHot:
		PPS.ColorGainShadows = LerpGain(FVector4(1.35f, 1.35f, 1.35f, 1.f));
		PPS.ColorGainMidtones = LerpGain(FVector4(0.55f, 0.55f, 0.55f, 1.f));
		PPS.ColorGainHighlights = LerpGain(FVector4(0.08f, 0.08f, 0.08f, 1.f));
		PPS.ColorGamma = FVector4(
			FMath::Lerp(1.f, 1.3f, Intensity),
			FMath::Lerp(1.f, 1.3f, Intensity),
			FMath::Lerp(1.f, 1.3f, Intensity),
			1.f);
		break;
	case EPathThermalPalette::Ironbow:
	default:
		PPS.ColorGainShadows = LerpGain(FVector4(0.35f, 0.15f, 1.1f, 1.f));
		PPS.ColorGainMidtones = LerpGain(FVector4(1.25f, 0.45f, 0.08f, 1.f));
		PPS.ColorGainHighlights = LerpGain(FVector4(1.35f, 1.2f, 0.55f, 1.f));
		PPS.ColorGamma = FVector4(
			FMath::Lerp(1.f, 0.9f, Intensity),
			FMath::Lerp(1.f, 0.9f, Intensity),
			FMath::Lerp(1.f, 0.9f, Intensity),
			1.f);
		break;
	}
}

UPathFollowerComponent::UPathFollowerComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	// 在 Agent / Spline 位姿更新后再驱动鸟瞰/跟随与视锥，避免一帧错位闪烁
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
#if WITH_EDITOR
	bTickInEditor = true;
#endif
	SetComponentTickEnabled(true);
	ApplyCameraPayloadPreset();

	ThermalPostProcessMaterial = TSoftObjectPtr<UMaterialInterface>(
		FSoftObjectPath(TEXT("/Game/Path/FX/M_PP_Thermal.M_PP_Thermal")));
	InfraredPostProcessMaterial = TSoftObjectPtr<UMaterialInterface>(
		FSoftObjectPath(TEXT("/Game/Path/FX/M_PP_Infrared.M_PP_Infrared")));
	UltravioletPostProcessMaterial = TSoftObjectPtr<UMaterialInterface>(
		FSoftObjectPath(TEXT("/Game/Path/FX/M_PP_Ultraviolet.M_PP_Ultraviolet")));
}

void UPathFollowerComponent::BeginPlay()
{
	Super::BeginPlay();
	ApplyCameraPayloadPreset();
	EnsureDroneViewCamera();
	PlaceAgentAtConfiguredStart();

	// 默认隐藏机体与航线；Web 点「无人机巡视」后再 SetContentVisibleInGame(true)
	SetContentVisibleInGame(false);
	bUseDroneCameraView = false;

	// 未显示前不自动开飞
	StopFollow();
	PauseFollow();

	ApplyVisionPostProcess();
}

void UPathFollowerComponent::SetContentVisibleInGame(bool bVisible)
{
	SetContentVisibleSplit(bVisible, bVisible);
}

void UPathFollowerComponent::SetContentVisibleSplit(bool bShowAgents, bool bShowPaths)
{
	bContentVisibleInGame = bShowAgents || bShowPaths;

	if (AActor* Agent = ResolveBoundAgent())
	{
		Agent->SetActorHiddenInGame(!bShowAgents);
		Agent->SetActorEnableCollision(bShowAgents);
	}

	if (APathSplineActor* Path = ResolvePathSpline())
	{
		Path->SetPathVisible(bShowPaths);
	}

	if (!bContentVisibleInGame)
	{
		bShowCameraFrustum = false;
		SetPatrolViewMode(EPathPatrolViewMode::FreeOrbit);
		SetDroneCameraView(false);
		PauseFollow();
	}
}

void UPathFollowerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopDronePreviewStreaming();
	if (UCameraComponent* Cam = VisionBlendableCamera.Get())
	{
		ClearVisionBlendablesFromCamera(Cam);
	}
	VisionBlendableCamera = nullptr;
	ReleaseFovModifier();
	if (bDroneViewActive)
	{
		ApplyPlayerViewTarget(false);
	}

	Super::EndPlay(EndPlayReason);
}

void UPathFollowerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// 禁止用 Tick 把 bUseDroneCameraView 同步成抢主视角：
	// Web「机载视角·开」只推小窗（steal=false），若在此 ApplyPlayerViewTarget(true)
	// 会抢走像素流主画面，且与小窗推流语义冲突。
	// 抢主视角仅来自：Details 勾选 / EditorToggle / 对焦自动切入（steal=true）。

	const bool bOrbitBusy = IsOrbitCameraBusy(GetWorld());

	if (bDroneViewActive && !bOrbitBusy)
	{
		SyncPayloadFovToCamera();
	}

	if (!bOrbitBusy)
	{
		ApplyVisionPostProcess();
	}

	if (!bOrbitBusy && WantsDedicatedPatrolCamera())
	{
		if (AActor* Agent = ResolveBoundAgent())
		{
			if (UCameraComponent* Cam = FindPreferredAgentCamera(Agent))
			{
				ApplyDedicatedPatrolCameraPose(Cam, Agent);
			}
		}
	}

	if (!bOrbitBusy && ResolveBoundAgent())
	{
		UpdateAutoZoom(DeltaTime);
	}

	APathSplineActor* Path = ResolvePathSpline();
	if (Path)
	{
		if (USplineComponent* Spline = Path->GetPathSpline())
		{
			if (GetWorld() && bShowDwellMarkers)
			{
				DrawDwellMarkers(Spline);
			}
		}
	}

	if (!bIsFollowing || bPaused)
	{
		// 暂停/未飞行时仍更新鸟瞰与跟随（机体静止也要对准）
		TickPatrolViewMode(DeltaTime);
		if (GetWorld() && bShowCameraFrustum)
		{
			DrawCameraFrustum();
		}
		return;
	}

	AActor* Agent = ResolveBoundAgent();
	if (!Path || !Agent)
	{
		if (GetWorld() && bShowCameraFrustum)
		{
			DrawCameraFrustum();
		}
		return;
	}

	USplineComponent* Spline = Path->GetPathSpline();
	if (!Spline)
	{
		if (GetWorld() && bShowCameraFrustum)
		{
			DrawCameraFrustum();
		}
		return;
	}

	const float SplineLength = Spline->GetSplineLength();
	if (SplineLength <= KINDA_SMALL_NUMBER)
	{
		if (GetWorld() && bShowCameraFrustum)
		{
			DrawCameraFrustum();
		}
		return;
	}

	if (DwellPhase != EPathDwellPhase::None)
	{
		TickDwell(DeltaTime, Agent, Spline);
		TickPatrolViewMode(DeltaTime);
		if (GetWorld() && bShowCameraFrustum)
		{
			DrawCameraFrustum();
		}
		return;
	}

	const float TargetSpeed = ComputeTargetSpeed(Spline, CurrentDistance);
	const float Rate = (AccelTime > 0.f) ? (FMath::Max(Speed, 1.f) / AccelTime) : 100000.f;
	CurrentSpeed = FMath::FInterpConstantTo(CurrentSpeed, TargetSpeed, DeltaTime, Rate);

	const float PrevTravelDirection = TravelDirection;
	CurrentDistance += TravelDirection * CurrentSpeed * DeltaTime;

	switch (LoopMode)
	{
	case EPathFollowerLoopMode::Once:
		if (TravelDirection > 0.f)
		{
			if (CurrentDistance >= SplineLength - 1.f)
			{
				CurrentDistance = SplineLength;
				ApplyAgentTransformAtDistance(CurrentDistance, DeltaTime, false);
				StopFollow();
				TickPatrolViewMode(DeltaTime);
				if (GetWorld() && bShowCameraFrustum)
				{
					DrawCameraFrustum();
				}
				return;
			}
		}
		else
		{
			if (CurrentDistance <= 0.f)
			{
				CurrentDistance = 0.f;
				ApplyAgentTransformAtDistance(CurrentDistance, DeltaTime, false);
				StopFollow();
				TickPatrolViewMode(DeltaTime);
				if (GetWorld() && bShowCameraFrustum)
				{
					DrawCameraFrustum();
				}
				return;
			}
		}
		break;

	case EPathFollowerLoopMode::Loop:
		if (SplineLength > KINDA_SMALL_NUMBER)
		{
			const float PrevDist = CurrentDistance - TravelDirection * CurrentSpeed * DeltaTime;
			if (TravelDirection > 0.f && PrevDist > CurrentDistance)
			{
				ConsumedDwellIndices.Empty();
			}
			CurrentDistance = FMath::Fmod(CurrentDistance, SplineLength);
			if (CurrentDistance < 0.f)
			{
				CurrentDistance += SplineLength;
			}
		}
		break;

	case EPathFollowerLoopMode::PingPong:
		if (CurrentDistance > SplineLength)
		{
			CurrentDistance = SplineLength - (CurrentDistance - SplineLength);
			TravelDirection = -1.f;
		}
		if (CurrentDistance < 0.f)
		{
			CurrentDistance = -CurrentDistance;
			TravelDirection = 1.f;
		}
		if (TravelDirection != PrevTravelDirection)
		{
			ConsumedDwellIndices.Empty();
		}
		break;

	default:
		break;
	}

	if (CurrentSpeed <= DwellStopSpeed)
	{
		const int32 ReadyDwell = FindDwellReadyToStart(Spline, CurrentDistance);
		if (ReadyDwell != INDEX_NONE)
		{
			BeginDwell(ReadyDwell);
			ApplyAgentTransformAtDistance(CurrentDistance, DeltaTime, false);
			TickPatrolViewMode(DeltaTime);
			if (GetWorld() && bShowCameraFrustum)
			{
				DrawCameraFrustum();
			}
			return;
		}
	}

	ApplyAgentTransformAtDistance(CurrentDistance, DeltaTime, false);

	// 机位更新后再跟拍，保证本帧无人机在画面中央
	TickPatrolViewMode(DeltaTime);

	if (bDebugVelocity && GetWorld())
	{
		const FVector AgentLoc = Agent->GetActorLocation();
		const FVector VelocityDir = Agent->GetActorForwardVector() * (CurrentSpeed * TravelDirection);
		DrawDebugDirectionalArrow(
			GetWorld(),
			AgentLoc,
			AgentLoc + VelocityDir,
			50.f,
			FColor::Green,
			false,
			-1.f,
			0,
			3.f);
	}

	if (GetWorld() && bShowCameraFrustum)
	{
		DrawCameraFrustum();
	}
}

AActor* UPathFollowerComponent::ResolveBoundAgent() const
{
	// Live Coding 重载 Actor 后 BoundAgent 可能指向 Default__Object，强转会 Fatal
	if (IsValid(BoundAgent)
		&& !BoundAgent->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)
		&& BoundAgent->GetWorld() != nullptr)
	{
		return BoundAgent;
	}

	AActor* OwnerActor = GetOwner();
	if (IsValid(OwnerActor)
		&& !OwnerActor->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)
		&& !OwnerActor->IsA<APathSplineActor>())
	{
		return OwnerActor;
	}

	return nullptr;
}

APathSplineActor* UPathFollowerComponent::ResolvePathSpline() const
{
	if (IsValid(PathSpline)
		&& !PathSpline->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)
		&& PathSpline->GetWorld() != nullptr)
	{
		return PathSpline;
	}

	AActor* OwnerActor = GetOwner();
	if (IsValid(OwnerActor) && !OwnerActor->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		return Cast<APathSplineActor>(OwnerActor);
	}
	return nullptr;
}

float UPathFollowerComponent::ResolveStartDistanceAlongSpline() const
{
	APathSplineActor* Path = ResolvePathSpline();
	if (!Path)
	{
		return 0.f;
	}

	USplineComponent* Spline = Path->GetPathSpline();
	if (!Spline)
	{
		return 0.f;
	}

	const float SplineLength = Spline->GetSplineLength();
	if (StartParamMode == EPathFollowerStartParam::ByDistance)
	{
		return FMath::Clamp(StartDistance, 0.f, SplineLength);
	}

	return FMath::Clamp(FMath::Clamp(StartRatio, 0.f, 1.f) * SplineLength, 0.f, SplineLength);
}

bool UPathFollowerComponent::PlaceAgentAtConfiguredStart()
{
	return PlaceAgentOnSpline(ResolveStartDistanceAlongSpline());
}

bool UPathFollowerComponent::PlaceAgentOnSpline(float DistanceAlongSpline)
{
	APathSplineActor* Path = ResolvePathSpline();
	AActor* Agent = ResolveBoundAgent();
	if (!Path || !Agent)
	{
		return false;
	}

	USplineComponent* Spline = Path->GetPathSpline();
	if (!Spline)
	{
		return false;
	}

	const float SplineLength = Spline->GetSplineLength();
	const float Dist = FMath::Clamp(DistanceAlongSpline, 0.f, SplineLength);
	CurrentDistance = Dist;

	if (!bIsFollowing || (GetWorld() && !GetWorld()->IsGameWorld()))
	{
		CachedAgentScale = Agent->GetActorScale3D();
	}

#if WITH_EDITOR
	if (GetWorld() && !GetWorld()->IsGameWorld())
	{
		const FScopedTransaction Transaction(FText::FromString(TEXT("Place Agent On Spline")));
		Agent->Modify();
	}
#endif

	Agent->SetActorHiddenInGame(!bContentVisibleInGame);
	Agent->SetActorEnableCollision(bContentVisibleInGame);
	return ApplyAgentTransformAtDistance(Dist, 0.f, true);
}

FVector UPathFollowerComponent::ComputeLookAheadDirection(float Dist, USplineComponent* Spline) const
{
	if (!Spline)
	{
		return FVector::ForwardVector;
	}

	const float SplineLength = Spline->GetSplineLength();
	const float ClampedDist = FMath::Clamp(Dist, 0.f, SplineLength);
	const FVector Loc = Spline->GetLocationAtDistanceAlongSpline(ClampedDist, ESplineCoordinateSpace::World);
	const bool bKeepLevel = (OrientationMode == EPathFollowerOrientationMode::YawOnly);

	auto FlattenIfNeeded = [bKeepLevel](FVector Dir) -> FVector
	{
		if (bKeepLevel)
		{
			Dir.Z = 0.f;
		}
		return Dir;
	};

	auto FallbackTangent = [&]() -> FVector
	{
		FVector Tangent = Spline->GetDirectionAtDistanceAlongSpline(ClampedDist, ESplineCoordinateSpace::World);
		Tangent = FlattenIfNeeded(Tangent);
		return Tangent.GetSafeNormal();
	};

	const int32 NumPoints = Spline->GetNumberOfSplinePoints();
	if (NumPoints <= 0)
	{
		return FallbackTangent();
	}

	int32 NextIndex = INDEX_NONE;
	float BestDistDelta = MAX_FLT;
	for (int32 i = 0; i < NumPoints; ++i)
	{
		const float PointDist = Spline->GetDistanceAlongSplineAtSplinePoint(i);
		const bool bIsAhead = (TravelDirection > 0.f)
			? (PointDist > ClampedDist + KINDA_SMALL_NUMBER)
			: (PointDist < ClampedDist - KINDA_SMALL_NUMBER);
		if (!bIsAhead)
		{
			continue;
		}

		const float Delta = FMath::Abs(PointDist - ClampedDist);
		if (Delta < BestDistDelta)
		{
			BestDistDelta = Delta;
			NextIndex = i;
		}
	}

	if (NextIndex == INDEX_NONE)
	{
		return FallbackTangent();
	}

	auto DirToPoint = [&](int32 PointIndex) -> FVector
	{
		const FVector PointLoc = Spline->GetLocationAtSplinePoint(PointIndex, ESplineCoordinateSpace::World);
		return PointLoc - Loc;
	};

	FVector Dir = DirToPoint(NextIndex);
	if (ShouldUseSecondLookAheadPoint(Dir, LookAheadMinHorizontalCm, VerticalSegmentDot))
	{
		const float NextPointDist = Spline->GetDistanceAlongSplineAtSplinePoint(NextIndex);
		int32 SecondIndex = INDEX_NONE;
		float SecondBestDelta = MAX_FLT;
		for (int32 i = 0; i < NumPoints; ++i)
		{
			if (i == NextIndex)
			{
				continue;
			}

			const float PointDist = Spline->GetDistanceAlongSplineAtSplinePoint(i);
			const bool bIsSecondAhead = (TravelDirection > 0.f)
				? (PointDist > NextPointDist + KINDA_SMALL_NUMBER)
				: (PointDist < NextPointDist - KINDA_SMALL_NUMBER);
			if (!bIsSecondAhead)
			{
				continue;
			}

			const float Delta = FMath::Abs(PointDist - NextPointDist);
			if (Delta < SecondBestDelta)
			{
				SecondBestDelta = Delta;
				SecondIndex = i;
			}
		}

		if (SecondIndex != INDEX_NONE)
		{
			Dir = DirToPoint(SecondIndex);
		}
	}

	Dir = FlattenIfNeeded(Dir);
	if (Dir.IsNearlyZero())
	{
		return FallbackTangent();
	}

	return Dir.GetSafeNormal();
}

FRotator UPathFollowerComponent::ComputeFlightRotationAtDistance(float DistanceAlongSpline, USplineComponent* Spline) const
{
	if (!Spline)
	{
		return FRotator::ZeroRotator;
	}

	const bool bKeepLevel = (OrientationMode == EPathFollowerOrientationMode::YawOnly);

	if (OrientationMode == EPathFollowerOrientationMode::FixedCustom)
	{
		if (bKeepLevel)
		{
			return FRotator(0.f, CustomFacing.Yaw + OrientationOffset.Yaw, 0.f);
		}
		return (OrientationOffset.Quaternion() * CustomFacing.Quaternion()).Rotator();
	}

	const FVector Dir = ComputeLookAheadDirection(DistanceAlongSpline, Spline);
	if (Dir.IsNearlyZero())
	{
		return FRotator::ZeroRotator;
	}

	const FRotator BaseRot = Dir.Rotation();
	if (bKeepLevel)
	{
		return FRotator(0.f, BaseRot.Yaw + OrientationOffset.Yaw, 0.f);
	}

	return (OrientationOffset.Quaternion() * BaseRot.Quaternion()).Rotator();
}

bool UPathFollowerComponent::ApplyAgentTransformAtDistance(float DistanceAlongSpline, float DeltaTime, bool bSnapRotation)
{
	APathSplineActor* Path = ResolvePathSpline();
	AActor* Agent = ResolveBoundAgent();
	if (!Path || !Agent)
	{
		return false;
	}

	USplineComponent* Spline = Path->GetPathSpline();
	if (!Spline)
	{
		return false;
	}

	const float SplineLength = Spline->GetSplineLength();
	const float Dist = FMath::Clamp(DistanceAlongSpline, 0.f, SplineLength);

	FVector Loc = Spline->GetLocationAtDistanceAlongSpline(Dist, ESplineCoordinateSpace::World);

	const bool bKeepLevel = (OrientationMode == EPathFollowerOrientationMode::YawOnly);

	FRotator FinalRot;
	if (bUseLookAtOverride)
	{
		FinalRot = LookAtOverrideRot;
		if (bKeepLevel)
		{
			FinalRot = FlattenYawOnly(LookAtOverrideRot);
		}
	}
	else
	{
		FinalRot = ComputeFlightRotationAtDistance(Dist, Spline);
	}

	if (MovementMode == EPathFollowerMovementMode::GroundFollow
		|| MovementMode == EPathFollowerMovementMode::NavMeshPathing)
	{
		if (UWorld* World = GetWorld())
		{
			const FVector TraceStart = Loc + FVector(0.f, 0.f, 200.f);
			const FVector TraceEnd = Loc - FVector(0.f, 0.f, 2000.f);
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(PathFollowerGroundTrace), false, Agent);
			if (World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, GroundTraceChannel, Params))
			{
				Loc.Z = Hit.Location.Z + GroundOffset;
			}
		}
	}

	FTransform OffsetNoScale = SpawnOffset;
	OffsetNoScale.SetScale3D(FVector::OneVector);
	if (bKeepLevel)
	{
		OffsetNoScale.SetRotation(FRotator(0.f, SpawnOffset.Rotator().Yaw, 0.f).Quaternion());
	}

	const FTransform BaseTransform(FinalRot, Loc, FVector::OneVector);
	FTransform Final = BaseTransform * OffsetNoScale;

	FRotator AppliedRot = FinalRot;
	if (!(bSnapRotation || TurnSpeed <= 0.f || DeltaTime <= 0.f))
	{
		AppliedRot = FMath::RInterpTo(Agent->GetActorRotation(), FinalRot, DeltaTime, TurnSpeed);
	}
	if (bKeepLevel)
	{
		AppliedRot.Pitch = 0.f;
		AppliedRot.Roll = 0.f;
	}
	Final.SetRotation(AppliedRot.Quaternion());

	Final.SetScale3D(CachedAgentScale * SpawnOffset.GetScale3D());

	Agent->SetActorTransform(Final, false, nullptr, ETeleportType::TeleportPhysics);
	return true;
}

int32 UPathFollowerComponent::FindUpcomingDwellIndex(USplineComponent* Spline, float Dist) const
{
	if (!Spline || DwellPoints.Num() == 0)
	{
		return INDEX_NONE;
	}

	const int32 NumSplinePoints = Spline->GetNumberOfSplinePoints();
	int32 BestIndex = INDEX_NONE;
	float BestPointDist = (TravelDirection > 0.f) ? MAX_FLT : -MAX_FLT;

	for (int32 i = 0; i < DwellPoints.Num(); ++i)
	{
		const FPathDwellPoint& Pt = DwellPoints[i];
		if (!Pt.bEnabled || ConsumedDwellIndices.Contains(i))
		{
			continue;
		}

		if (Pt.SplinePointIndex < 0 || Pt.SplinePointIndex >= NumSplinePoints)
		{
			continue;
		}

		const float PointDist = Spline->GetDistanceAlongSplineAtSplinePoint(Pt.SplinePointIndex);
		const bool bIsAhead = (TravelDirection > 0.f)
			? (PointDist > Dist + KINDA_SMALL_NUMBER)
			: (PointDist < Dist - KINDA_SMALL_NUMBER);
		if (!bIsAhead)
		{
			continue;
		}

		if (TravelDirection > 0.f)
		{
			if (PointDist < BestPointDist)
			{
				BestPointDist = PointDist;
				BestIndex = i;
			}
		}
		else
		{
			if (PointDist > BestPointDist)
			{
				BestPointDist = PointDist;
				BestIndex = i;
			}
		}
	}

	return BestIndex;
}

float UPathFollowerComponent::ComputeTargetSpeed(USplineComponent* Spline, float Dist) const
{
	if (!Spline)
	{
		return Speed;
	}

	const int32 UpcomingDwell = FindUpcomingDwellIndex(Spline, Dist);
	if (UpcomingDwell != INDEX_NONE && DwellApproachDistance > KINDA_SMALL_NUMBER)
	{
		const FPathDwellPoint& Pt = DwellPoints[UpcomingDwell];
		const float PointDist = Spline->GetDistanceAlongSplineAtSplinePoint(Pt.SplinePointIndex);
		const float DistToDwell = (TravelDirection > 0.f) ? (PointDist - Dist) : (Dist - PointDist);
		if (DistToDwell <= DwellApproachDistance)
		{
			const float Alpha = FMath::Clamp(DistToDwell / DwellApproachDistance, 0.f, 1.f);
			return Speed * FMath::SmoothStep(0.f, 1.f, Alpha);
		}
	}

	return Speed;
}

int32 UPathFollowerComponent::FindDwellReadyToStart(USplineComponent* Spline, float Dist) const
{
	if (!Spline || DwellPoints.Num() == 0)
	{
		return INDEX_NONE;
	}

	const int32 NumSplinePoints = Spline->GetNumberOfSplinePoints();
	int32 BestIndex = INDEX_NONE;
	float BestDistToPoint = MAX_FLT;

	for (int32 i = 0; i < DwellPoints.Num(); ++i)
	{
		const FPathDwellPoint& Pt = DwellPoints[i];
		if (!Pt.bEnabled || ConsumedDwellIndices.Contains(i))
		{
			continue;
		}

		if (Pt.SplinePointIndex < 0 || Pt.SplinePointIndex >= NumSplinePoints)
		{
			continue;
		}

		const float PointDist = Spline->GetDistanceAlongSplineAtSplinePoint(Pt.SplinePointIndex);
		const float DistToPoint = (TravelDirection > 0.f) ? (PointDist - Dist) : (Dist - PointDist);
		if (DistToPoint < 0.f)
		{
			continue;
		}

		if (DistToPoint > DwellTriggerRadius)
		{
			continue;
		}

		if (DistToPoint < BestDistToPoint)
		{
			BestDistToPoint = DistToPoint;
			BestIndex = i;
		}
	}

	return BestIndex;
}

void UPathFollowerComponent::BeginDwell(int32 DwellArrayIndex)
{
	if (!DwellPoints.IsValidIndex(DwellArrayIndex))
	{
		return;
	}

	ActiveDwellIndex = DwellArrayIndex;
	DwellPhase = EPathDwellPhase::Settle;
	DwellPhaseTime = 0.f;
	bAutoEnteredDroneView = false;
	ConsumedDwellIndices.Add(DwellArrayIndex);
	CurrentSpeed = 0.f;
	SavedFlightZoomAlpha = CameraZoomAlpha;
	FocusTargetZoomAlpha = SavedFlightZoomAlpha;
	RuntimeFrustumFarCm = 0.f;
	bDwellOpticsRestored = false;

	AActor* Agent = ResolveBoundAgent();
	APathSplineActor* Path = ResolvePathSpline();
	USplineComponent* Spline = Path ? Path->GetPathSpline() : nullptr;

	CaptureFlightCamera(Agent);

	if (Agent && Spline)
	{
		const FPathDwellPoint& Pt = DwellPoints[DwellArrayIndex];
		// 先精确停在停留点，再进入对焦/变焦，避免飞行途中做光学动作。
		CurrentDistance = Spline->GetDistanceAlongSplineAtSplinePoint(Pt.SplinePointIndex);
		ApplyAgentTransformAtDistance(CurrentDistance, 0.f, true);

		DwellFlightRot = ComputeFlightRotationAtDistance(CurrentDistance, Spline);
		if (IsValid(Pt.LookAtTarget))
		{
			DwellLookAtRot = ComputeLookAtRotation(Agent, Pt.LookAtTarget);
		}
		else
		{
			DwellLookAtRot = DwellFlightRot;
		}

		LookAtOverrideRot = Agent->GetActorRotation();
		if (OrientationMode == EPathFollowerOrientationMode::YawOnly)
		{
			LookAtOverrideRot = FlattenYawOnly(LookAtOverrideRot);
			DwellLookAtRot = FlattenYawOnly(DwellLookAtRot);
			DwellFlightRot = FlattenYawOnly(DwellFlightRot);
		}
		bUseLookAtOverride = true;
	}
}

void UPathFollowerComponent::TickDwell(float DeltaTime, AActor* Agent, USplineComponent* Spline)
{
	if (!Agent || !Spline || !DwellPoints.IsValidIndex(ActiveDwellIndex))
	{
		EndDwellAndResume();
		return;
	}

	const FPathDwellPoint& Pt = DwellPoints[ActiveDwellIndex];
	DwellPhaseTime += DeltaTime;
	const float FacingInterpSpeed = FMath::Max(TurnSpeed, KINDA_SMALL_NUMBER);

	switch (DwellPhase)
	{
	case EPathDwellPhase::Settle:
	{
		CurrentSpeed = 0.f;
		bUseLookAtOverride = true;
		ApplyAgentTransformAtDistance(CurrentDistance, DeltaTime, true);
		CameraZoomAlpha = SavedFlightZoomAlpha;
		RuntimeFrustumFarCm = 0.f;
		SyncPayloadFovToCamera();

		if (DwellPhaseTime >= DwellSettleTime)
		{
			DwellPhase = EPathDwellPhase::LookBlend;
			DwellPhaseTime = 0.f;
		}
		break;
	}

	case EPathDwellPhase::LookBlend:
	{
		LookAtOverrideRot = FMath::RInterpTo(LookAtOverrideRot, DwellLookAtRot, DeltaTime, FacingInterpSpeed);
		if (OrientationMode == EPathFollowerOrientationMode::YawOnly)
		{
			LookAtOverrideRot = FlattenYawOnly(LookAtOverrideRot);
		}
		bUseLookAtOverride = true;
		CurrentSpeed = 0.f;
		ApplyAgentTransformAtDistance(CurrentDistance, DeltaTime, false);
		CameraZoomAlpha = SavedFlightZoomAlpha;
		RuntimeFrustumFarCm = 0.f;

		{
			const float AngularDist = FMath::RadiansToDegrees(
				LookAtOverrideRot.Quaternion().AngularDistance(DwellLookAtRot.Quaternion()));
			if (AngularDist < DwellFacingCompleteAngleDeg && DwellPhaseTime >= Pt.LookBlendTime)
			{
				LookAtOverrideRot = DwellLookAtRot;
				if (IsValid(Pt.LookAtTarget))
				{
					DwellPhase = EPathDwellPhase::FocusBlend;
					FocusTargetZoomAlpha = bAutoZoomByTargetDistance
						? ComputeDesiredZoomAlphaForTarget(Pt.LookAtTarget)
						: SavedFlightZoomAlpha;
					DwellPhaseTime = 0.f;

					if (bAutoDroneViewOnFocus && !bDroneViewActive)
					{
						EnsureDroneViewCamera();
						SetDroneCameraView(true);
						bAutoEnteredDroneView = true;
						bUseDroneCameraView = true;
					}

					UE_LOG(LogTemp, Log,
						TEXT("PathFollower FocusBlend: Agent=%s Cam=%s ZoomAlpha=%.2f->%.2f DFOV=%.1f AutoView=%d"),
						*GetNameSafe(Agent),
						*GetNameSafe(EnsureDroneViewCamera()),
						CameraZoomAlpha,
						FocusTargetZoomAlpha,
						ResolveCurrentDFOV(),
						bAutoEnteredDroneView ? 1 : 0);
				}
				else if (Pt.DwellTime > KINDA_SMALL_NUMBER)
				{
					DwellPhase = EPathDwellPhase::Hold;
					DwellPhaseTime = 0.f;
				}
				else
				{
					DwellPhase = EPathDwellPhase::RestoreBlend;
					DwellPhaseTime = 0.f;
				}
			}
		}
		break;
	}

	case EPathDwellPhase::FocusBlend:
	{
		LookAtOverrideRot = DwellLookAtRot;
		bUseLookAtOverride = true;
		CurrentSpeed = 0.f;
		ApplyAgentTransformAtDistance(CurrentDistance, DeltaTime, false);
		ApplyDwellCamera(Agent, Pt, DeltaTime);

		float WideDFOV = 90.f;
		float TeleDFOV = 90.f;
		float FocalMin = 0.f;
		float FocalMax = 0.f;
		float SensorDiag = 0.f;
		bool bCanZoom = false;
		GetPayloadOptics(WideDFOV, TeleDFOV, FocalMin, FocalMax, SensorDiag, bCanZoom);

		if (IsValid(Pt.LookAtTarget))
		{
			FVector EyeLoc = FVector::ZeroVector;
			if (GetCameraEyeLocation(EyeLoc))
			{
				const float Dist = FVector::Dist(Pt.LookAtTarget->GetActorLocation(), EyeLoc);
				if (bExtendFrustumToTarget && Dist > KINDA_SMALL_NUMBER)
				{
					RuntimeFrustumFarCm = Dist * AutoZoomFrustumOvershoot;
				}
			}
		}

		if (bCanZoom && bAutoZoomByTargetDistance)
		{
			ApplyZoomAlpha(FocusTargetZoomAlpha, DeltaTime);
		}
		else
		{
			CameraZoomAlpha = FocusTargetZoomAlpha;
			SyncPayloadFovToCamera();
		}

		const bool bZoomComplete = !bCanZoom || !bAutoZoomByTargetDistance
			|| FMath::Abs(CameraZoomAlpha - FocusTargetZoomAlpha) < 0.02f;
		if (bZoomComplete && DwellPhaseTime >= Pt.FocusBlendTime)
		{
			if (Pt.DwellTime > KINDA_SMALL_NUMBER)
			{
				DwellPhase = EPathDwellPhase::Hold;
				DwellPhaseTime = 0.f;
			}
			else
			{
				DwellPhase = EPathDwellPhase::RestoreBlend;
				DwellPhaseTime = 0.f;
			}
		}
		break;
	}

	case EPathDwellPhase::Hold:
	{
		LookAtOverrideRot = DwellLookAtRot;
		bUseLookAtOverride = true;
		CurrentSpeed = 0.f;
		ApplyAgentTransformAtDistance(CurrentDistance, DeltaTime, false);
		ApplyDwellCamera(Agent, Pt, DeltaTime);

		CameraZoomAlpha = FocusTargetZoomAlpha;
		SyncPayloadFovToCamera();

		if (IsValid(Pt.LookAtTarget))
		{
			FVector EyeLoc = FVector::ZeroVector;
			if (GetCameraEyeLocation(EyeLoc))
			{
				const float Dist = FVector::Dist(Pt.LookAtTarget->GetActorLocation(), EyeLoc);
				if (bExtendFrustumToTarget && Dist > KINDA_SMALL_NUMBER)
				{
					RuntimeFrustumFarCm = Dist * AutoZoomFrustumOvershoot;
				}
			}
		}

		if (DwellPhaseTime >= Pt.DwellTime)
		{
			DwellPhase = EPathDwellPhase::RestoreBlend;
			DwellPhaseTime = 0.f;
		}
		break;
	}

	case EPathDwellPhase::RestoreBlend:
	{
		CurrentSpeed = 0.f;
		bUseLookAtOverride = true;
		ApplyAgentTransformAtDistance(CurrentDistance, DeltaTime, false);

		float WideDFOV = 90.f;
		float TeleDFOV = 90.f;
		float FocalMin = 0.f;
		float FocalMax = 0.f;
		float SensorDiag = 0.f;
		bool bCanZoom = false;
		GetPayloadOptics(WideDFOV, TeleDFOV, FocalMin, FocalMax, SensorDiag, bCanZoom);

		// 第一步：先完全收回变焦与视锥延伸，期间绝不起步。
		if (bCanZoom)
		{
			ApplyZoomAlpha(SavedFlightZoomAlpha, DeltaTime);
		}
		else
		{
			CameraZoomAlpha = SavedFlightZoomAlpha;
			SyncPayloadFovToCamera();
		}

		if (RuntimeFrustumFarCm > KINDA_SMALL_NUMBER)
		{
			const float RetractSpeed = FMath::Max(AutoZoomSpeed, 1.f);
			RuntimeFrustumFarCm = FMath::FInterpTo(RuntimeFrustumFarCm, 0.f, DeltaTime, RetractSpeed);
			if (RuntimeFrustumFarCm < 5.f)
			{
				RuntimeFrustumFarCm = 0.f;
			}
		}

		const bool bZoomRestored = !bCanZoom
			|| FMath::IsNearlyEqual(CameraZoomAlpha, SavedFlightZoomAlpha, 0.005f);
		const bool bFrustumRestored = RuntimeFrustumFarCm <= KINDA_SMALL_NUMBER;
		if (!bZoomRestored || !bFrustumRestored)
		{
			bDwellOpticsRestored = false;
			LookAtOverrideRot = DwellLookAtRot;
			ApplyDwellCamera(Agent, Pt, DeltaTime);
			break;
		}

		// 视锥/变焦刚收回完毕：从此刻起算恢复朝向时间，收回前不起步。
		if (!bDwellOpticsRestored)
		{
			bDwellOpticsRestored = true;
			DwellPhaseTime = 0.f;
			CameraZoomAlpha = SavedFlightZoomAlpha;
			RuntimeFrustumFarCm = 0.f;
			SyncPayloadFovToCamera();
		}

		DwellFlightRot = ComputeFlightRotationAtDistance(CurrentDistance, Spline);
		if (OrientationMode == EPathFollowerOrientationMode::YawOnly)
		{
			DwellFlightRot = FlattenYawOnly(DwellFlightRot);
		}

		LookAtOverrideRot = FMath::RInterpTo(LookAtOverrideRot, DwellFlightRot, DeltaTime, FacingInterpSpeed);
		if (OrientationMode == EPathFollowerOrientationMode::YawOnly)
		{
			LookAtOverrideRot = FlattenYawOnly(LookAtOverrideRot);
		}
		RestoreFlightCamera(Agent, Pt, DeltaTime);

		const float AngularDist = FMath::RadiansToDegrees(
			LookAtOverrideRot.Quaternion().AngularDistance(DwellFlightRot.Quaternion()));
		if (AngularDist < DwellFacingCompleteAngleDeg
			&& DwellPhaseTime >= Pt.RestoreBlendTime)
		{
			if (bAutoEnteredDroneView)
			{
				SetDroneCameraView(false, /*bStealPlayerView*/ true);
				bAutoEnteredDroneView = false;
			}

			LookAtOverrideRot = DwellFlightRot;
			DwellPhase = EPathDwellPhase::None;
			ActiveDwellIndex = INDEX_NONE;
			bUseLookAtOverride = false;
			DwellPhaseTime = 0.f;
			bHasSavedCamera = false;
			RuntimeFrustumFarCm = 0.f;
			CameraZoomAlpha = SavedFlightZoomAlpha;
			SyncPayloadFovToCamera();
			CurrentSpeed = 0.f;
		}
		break;
	}

	default:
		EndDwellAndResume();
		break;
	}
}

void UPathFollowerComponent::EndDwellAndResume()
{
	if (AActor* Agent = ResolveBoundAgent())
	{
		if (bHasSavedCamera && DwellPoints.IsValidIndex(ActiveDwellIndex))
		{
			RestoreFlightCamera(Agent, DwellPoints[ActiveDwellIndex], 0.f);
		}
	}

	DwellPhase = EPathDwellPhase::None;
	ActiveDwellIndex = INDEX_NONE;
	DwellPhaseTime = 0.f;
	bUseLookAtOverride = false;
	bHasSavedCamera = false;
	RuntimeFrustumFarCm = 0.f;
	CameraZoomAlpha = SavedFlightZoomAlpha;
	bDwellOpticsRestored = false;
	SyncPayloadFovToCamera();
}

void UPathFollowerComponent::ApplyCameraPayloadPreset()
{
	switch (CameraPayload)
	{
	case EPathCameraPayload::ZenmuseH20_Zoom:
		GimbalPitchMin = -120.f;
		GimbalPitchMax = 30.f;
		GimbalYawMin = -320.f;
		GimbalYawMax = 320.f;
		break;

	case EPathCameraPayload::ZenmuseH20_Wide:
		GimbalPitchMin = -120.f;
		GimbalPitchMax = 30.f;
		GimbalYawMin = -320.f;
		GimbalYawMax = 320.f;
		break;

	case EPathCameraPayload::ZenmuseH20T_Thermal:
		GimbalPitchMin = -120.f;
		GimbalPitchMax = 30.f;
		GimbalYawMin = -320.f;
		GimbalYawMax = 320.f;
		break;

	case EPathCameraPayload::ZenmuseH30_Zoom:
		GimbalPitchMin = -120.f;
		GimbalPitchMax = 60.f;
		GimbalYawMin = -320.f;
		GimbalYawMax = 320.f;
		break;

	case EPathCameraPayload::Mavic4Pro_Main:
		GimbalPitchMin = -90.f;
		GimbalPitchMax = 70.f;
		GimbalYawMin = -180.f;
		GimbalYawMax = 180.f;
		break;

	case EPathCameraPayload::Custom:
	default:
		break;
	}

	SyncPayloadFovToCamera();
}

void UPathFollowerComponent::GetPayloadOptics(
	float& OutWideDFOV,
	float& OutTeleDFOV,
	float& OutFocalMin,
	float& OutFocalMax,
	float& OutSensorDiag,
	bool& OutCanZoom) const
{
	switch (CameraPayload)
	{
	case EPathCameraPayload::ZenmuseH20_Zoom:
		OutWideDFOV = 66.6f;
		OutTeleDFOV = 4.f;
		OutFocalMin = 6.83f;
		OutFocalMax = 119.94f;
		OutSensorDiag = 9.5f;
		OutCanZoom = true;
		break;

	case EPathCameraPayload::ZenmuseH20_Wide:
		OutWideDFOV = 82.9f;
		OutTeleDFOV = 82.9f;
		OutFocalMin = 4.5f;
		OutFocalMax = 4.5f;
		OutSensorDiag = 9.5f;
		OutCanZoom = false;
		break;

	case EPathCameraPayload::ZenmuseH20T_Thermal:
		OutWideDFOV = 40.6f;
		OutTeleDFOV = 40.6f;
		OutFocalMin = 9.f;
		OutFocalMax = 9.f;
		OutSensorDiag = 7.7f;
		OutCanZoom = false;
		break;

	case EPathCameraPayload::ZenmuseH30_Zoom:
		OutWideDFOV = 66.7f;
		OutTeleDFOV = 2.9f;
		OutFocalMin = 7.1f;
		OutFocalMax = 172.f;
		OutSensorDiag = 9.5f;
		OutCanZoom = true;
		break;

	case EPathCameraPayload::Mavic4Pro_Main:
		OutWideDFOV = 73.f;
		OutTeleDFOV = 73.f;
		OutFocalMin = 10.26f;
		OutFocalMax = 10.26f;
		OutSensorDiag = 22.f;
		OutCanZoom = false;
		break;

	case EPathCameraPayload::Custom:
	default:
		OutWideDFOV = CustomCameraDFOV;
		OutTeleDFOV = CustomCameraDFOV;
		OutFocalMin = FocalFromDFOV(CustomCameraDFOV, 9.5f);
		OutFocalMax = OutFocalMin;
		OutSensorDiag = 9.5f;
		OutCanZoom = false;
		break;
	}
}

float UPathFollowerComponent::DFOVFromFocalMm(float FocalMm, float SensorDiagMm) const
{
	if (FocalMm <= KINDA_SMALL_NUMBER || SensorDiagMm <= KINDA_SMALL_NUMBER)
	{
		return 90.f;
	}

	return 2.f * FMath::RadiansToDegrees(FMath::Atan(SensorDiagMm / (2.f * FocalMm)));
}

float UPathFollowerComponent::FocalFromDFOV(float DFOVDeg, float SensorDiagMm) const
{
	const float HalfRad = FMath::DegreesToRadians(DFOVDeg * 0.5f);
	const float TanHalf = FMath::Tan(HalfRad);
	if (TanHalf <= KINDA_SMALL_NUMBER || SensorDiagMm <= KINDA_SMALL_NUMBER)
	{
		return 1.f;
	}

	return SensorDiagMm / (2.f * TanHalf);
}

float UPathFollowerComponent::ResolveCurrentDFOV() const
{
	float WideDFOV = 90.f;
	float TeleDFOV = 90.f;
	float FocalMin = 0.f;
	float FocalMax = 0.f;
	float SensorDiag = 0.f;
	bool bCanZoom = false;
	GetPayloadOptics(WideDFOV, TeleDFOV, FocalMin, FocalMax, SensorDiag, bCanZoom);

	if (bCanZoom)
	{
		return FMath::Lerp(WideDFOV, TeleDFOV, CameraZoomAlpha);
	}

	return WideDFOV;
}

bool UPathFollowerComponent::GetCameraEyeLocation(FVector& OutLoc) const
{
	AActor* Agent = ResolveBoundAgent();
	if (!Agent)
	{
		return false;
	}

	if (UCameraComponent* Camera = FindAgentCamera(Agent))
	{
		OutLoc = Camera->GetComponentLocation();
		return true;
	}

	if (USpringArmComponent* Arm = FindAgentSpringArm(Agent))
	{
		OutLoc = Arm->GetSocketLocation(Arm->SocketName);
		return true;
	}

	OutLoc = Agent->GetActorLocation();
	return true;
}

float UPathFollowerComponent::ComputeDesiredZoomAlphaForTarget(AActor* Target) const
{
	if (!IsValid(Target))
	{
		return 0.f;
	}

	float WideDFOV = 90.f;
	float TeleDFOV = 90.f;
	float FocalMin = 0.f;
	float FocalMax = 0.f;
	float SensorDiag = 0.f;
	bool bCanZoom = false;
	GetPayloadOptics(WideDFOV, TeleDFOV, FocalMin, FocalMax, SensorDiag, bCanZoom);

	if (!bCanZoom)
	{
		return 0.f;
	}

	FVector EyeLoc = FVector::ZeroVector;
	if (!GetCameraEyeLocation(EyeLoc))
	{
		return 0.f;
	}

	const float Dist = FVector::Dist(Target->GetActorLocation(), EyeLoc);
	const float FillRatio = FMath::Clamp(AutoZoomFillRatio, 0.05f, 1.f);
	const float SubjectHalfSize = AutoZoomSubjectSizeCm * 0.5f;
	const float DesiredFOV = FMath::RadiansToDegrees(
		2.f * FMath::Atan(SubjectHalfSize / FMath::Max(Dist, KINDA_SMALL_NUMBER))) / FillRatio;
	const float ClampedDesiredFOV = FMath::Clamp(DesiredFOV, TeleDFOV, WideDFOV);

	const float TargetAlpha = (WideDFOV - ClampedDesiredFOV)
		/ FMath::Max(WideDFOV - TeleDFOV, KINDA_SMALL_NUMBER);
	return FMath::Clamp(TargetAlpha, 0.f, 1.f);
}

void UPathFollowerComponent::ApplyZoomAlpha(float TargetAlpha, float DeltaTime)
{
	CameraZoomAlpha = FMath::FInterpTo(
		CameraZoomAlpha,
		FMath::Clamp(TargetAlpha, 0.f, 1.f),
		DeltaTime,
		AutoZoomSpeed);
	SyncPayloadFovToCamera();
}

void UPathFollowerComponent::UpdateAutoZoom(float DeltaTime)
{
	// 飞行中禁止变焦/对焦：锁回巡航倍率并清视锥延伸。
	if (DwellPhase == EPathDwellPhase::None)
	{
		RuntimeFrustumFarCm = 0.f;
		return;
	}

	if (DwellPhase == EPathDwellPhase::Settle || DwellPhase == EPathDwellPhase::LookBlend)
	{
		RuntimeFrustumFarCm = 0.f;
		if (!FMath::IsNearlyEqual(CameraZoomAlpha, SavedFlightZoomAlpha, 0.001f))
		{
			CameraZoomAlpha = SavedFlightZoomAlpha;
			SyncPayloadFovToCamera();
		}
		return;
	}

	if (DwellPhase == EPathDwellPhase::FocusBlend || DwellPhase == EPathDwellPhase::Hold)
	{
		return;
	}
}

void UPathFollowerComponent::ClampGimbalRotator(FRotator& InOut) const
{
	InOut.Pitch = FMath::Clamp(InOut.Pitch, GimbalPitchMin, GimbalPitchMax);
	InOut.Yaw = FMath::Clamp(InOut.Yaw, GimbalYawMin, GimbalYawMax);
}

void UPathFollowerComponent::SyncPayloadFovToCamera()
{
	const bool bNeedSync = bSyncPayloadFovToCamera || bDroneViewActive || bUseDroneCameraView;
	if (!bNeedSync)
	{
		return;
	}

	AActor* Agent = ResolveBoundAgent();
	if (!Agent)
	{
		return;
	}

	UCameraComponent* Camera = EnsureDroneViewCamera();
	float Aspect = 16.f / 9.f;
	if (Camera && Camera->AspectRatio > KINDA_SMALL_NUMBER)
	{
		Aspect = Camera->AspectRatio;
	}

	// 负载规格为对角 DFOV；UE SetFieldOfView 需要水平 FOV，否则变焦几乎看不出 / 与视锥不一致。
	const float DiagonalFov = ResolveCurrentDFOV();
	const float HorizontalFov = DiagonalFovToHorizontalFov(DiagonalFov, Aspect);

	if (Camera)
	{
		Camera->SetFieldOfView(HorizontalFov);
		Camera->SetActive(true);
		Camera->bConstrainAspectRatio = false;
	}

	const bool bForceViewFov = bDroneViewActive || bUseDroneCameraView;
	if (bForceViewFov)
	{
		if (APlayerController* PC = ResolveLocalPlayerController())
		{
			if (APlayerCameraManager* PCM = PC->PlayerCameraManager)
			{
				PCM->UnlockFOV();
				PCM->SetFOV(HorizontalFov);
			}
		}

		EnsureFovModifier();
		if (UPathFollowerFovCameraModifier* Mod = FovModifier.Get())
		{
			Mod->ForcedHorizontalFOV = HorizontalFov;
			Mod->bForceFOV = true;
		}
	}
	else if (UPathFollowerFovCameraModifier* Mod = FovModifier.Get())
	{
		Mod->bForceFOV = false;
	}
}

float UPathFollowerComponent::DiagonalFovToHorizontalFov(float DiagonalFovDeg, float AspectRatio) const
{
	const float Aspect = FMath::Max(AspectRatio, KINDA_SMALL_NUMBER);
	const float HalfDiagRad = FMath::DegreesToRadians(FMath::Clamp(DiagonalFovDeg, 1.f, 179.f) * 0.5f);
	const float TanHalfDiag = FMath::Tan(HalfDiagRad);
	const float TanHalfVert = TanHalfDiag / FMath::Sqrt(1.f + Aspect * Aspect);
	const float TanHalfHoriz = Aspect * TanHalfVert;
	return 2.f * FMath::RadiansToDegrees(FMath::Atan(TanHalfHoriz));
}

void UPathFollowerComponent::DrawDwellMarkers(USplineComponent* Spline) const
{
	if (!Spline || !GetWorld() || !bShowDwellMarkers)
	{
		return;
	}
	if (IsOrbitCameraBusy(GetWorld()))
	{
		return;
	}

	const int32 NumSplinePoints = Spline->GetNumberOfSplinePoints();
	for (const FPathDwellPoint& Pt : DwellPoints)
	{
		if (Pt.SplinePointIndex < 0 || Pt.SplinePointIndex >= NumSplinePoints)
		{
			continue;
		}

		const FVector Loc = Spline->GetLocationAtSplinePoint(Pt.SplinePointIndex, ESplineCoordinateSpace::World);
		const FColor Color = Pt.bEnabled ? FColor::Green : FColor::Yellow;
		const float Radius = Pt.bEnabled ? DwellMarkerRadius : DwellMarkerRadius * 0.5f;

		DrawDebugSphere(GetWorld(), Loc, Radius, 12, Color, false, 0.f, 0, 2.f);

		const FString Label = FString::FromInt(Pt.SplinePointIndex);
		DrawDebugString(
			GetWorld(),
			Loc + FVector(0.f, 0.f, Radius + 10.f),
			Label,
			nullptr,
			Color,
			0.f,
			true,
			1.2f);
	}
}

void UPathFollowerComponent::DrawCameraFrustum() const
{
	// 主画面已是机载第一人称时，视锥在镜头内不可见，跳过
	if (bDroneViewActive)
	{
		return;
	}

	// 轨道拖拽时停画 Debug 线，避免每帧大量 DrawDebug 抢游戏线程导致卡顿
	if (IsOrbitCameraBusy(GetWorld()))
	{
		return;
	}

	// 注意：机载小窗推流仍应在主画面画视锥。
	// 不要因轨道拖拽跳过绘制——跳过会造成视锥闪烁。
	UWorld* World = GetWorld();
	if (!World || !bShowCameraFrustum)
	{
		return;
	}

	// 游戏/PIE：须 Web SHOW 或 SetContentVisible 打开内容。
	// 编辑器视口：勾选「显示视锥体」即可预览，不依赖 bContentVisibleInGame。
	const bool bEditorViewport = !World->IsGameWorld();
	if (!bContentVisibleInGame && !bEditorViewport)
	{
		return;
	}

	// 视锥必须挂在绑定机体上：无人机=BoundAgent(无人机)，机器人=BoundAgent(汽车)
	// 禁止回退到样条 Owner，避免画在航线上
	AActor* Agent = nullptr;
	if (IsValid(BoundAgent)
		&& !BoundAgent->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)
		&& BoundAgent->GetWorld() != nullptr)
	{
		Agent = BoundAgent;
	}
	if (!Agent || Agent->IsHidden())
	{
		return;
	}

	UCameraComponent* Camera = FindAgentCamera(Agent);
	FVector Loc = FVector::ZeroVector;
	FRotator Rot = FRotator::ZeroRotator;
	float DFOV = 90.f;
	float AspectRatio = 16.f / 9.f;
	bool bHasView = false;

	if (Camera)
	{
		Loc = Camera->GetComponentLocation();
		Rot = Camera->GetComponentRotation();
		DFOV = ResolveCurrentDFOV();
		AspectRatio = Camera->AspectRatio;
		bHasView = true;
	}
	else if (USpringArmComponent* Arm = FindAgentSpringArm(Agent))
	{
		Loc = Arm->GetSocketLocation(Arm->SocketName);
		Rot = Arm->GetComponentRotation();
		DFOV = ResolveCurrentDFOV();
		bHasView = true;
	}
	else
	{
		// 静态车模等无相机时：用机体朝向，原点略抬高到车头/机头高度
		const FTransform AgentXf = Agent->GetActorTransform();
		Loc = AgentXf.TransformPosition(AgentCameraOffset);
		Rot = AgentXf.TransformRotation(AgentCameraRotation.Quaternion()).Rotator();
		DFOV = ResolveCurrentDFOV();
		bHasView = true;
	}

	if (!bHasView)
	{
		return;
	}

	if (AspectRatio <= 0.f)
	{
		AspectRatio = 16.f / 9.f;
	}

	const FColor Color = CameraFrustumColor;
	const float Thickness = CameraFrustumThickness;

	// Always use the live camera/arm rotation so the frustum turns smoothly with the drone.
	// (Do not snap Rot toward LookAtTarget — that caused sudden frustum jumps.)
	if ((DwellPhase == EPathDwellPhase::LookBlend || DwellPhase == EPathDwellPhase::FocusBlend
		|| DwellPhase == EPathDwellPhase::Hold || DwellPhase == EPathDwellPhase::RestoreBlend
		|| DwellPhase == EPathDwellPhase::Settle)
		&& DwellPoints.IsValidIndex(ActiveDwellIndex))
	{
		const FPathDwellPoint& DwellPt = DwellPoints[ActiveDwellIndex];
		if (IsValid(DwellPt.LookAtTarget))
		{
			DrawDebugLine(
				World,
				Loc,
				DwellPt.LookAtTarget->GetActorLocation(),
				FColor::Yellow,
				false,
				0.f,
				0,
				FMath::Max(1.f, Thickness * 0.5f));
		}
	}

	DrawDebugCamera(World, Loc, Rot, DiagonalFovToHorizontalFov(DFOV, AspectRatio), 1.f, Color, false, 0.f);

	const FVector Forward = Rot.Vector();
	const FRotationMatrix RotMatrix(Rot);
	const FVector Right = RotMatrix.GetScaledAxis(EAxis::Y);
	const FVector Up = RotMatrix.GetScaledAxis(EAxis::Z);

	float FarDist = FMath::Max(CameraFrustumLength, 10.f);
	if (RuntimeFrustumFarCm > 0.f)
	{
		FarDist = FMath::Max(FarDist, RuntimeFrustumFarCm);
	}
	const float NearDist = FMath::Clamp(CameraFrustumNearDistance, 1.f, FarDist * 0.95f);

	float FarHalfW = 0.f;
	float FarHalfH = 0.f;
	// 对焦/变焦期间强制按 FOV 画视锥，否则「手动宽高」固定时画面像变焦了但锥体不收窄。
	const bool bZoomVisual =
		CameraZoomAlpha > 0.005f
		|| DwellPhase == EPathDwellPhase::FocusBlend
		|| DwellPhase == EPathDwellPhase::Hold
		|| DwellPhase == EPathDwellPhase::RestoreBlend;
	if (bManualFrustumSize && !bZoomVisual)
	{
		FarHalfW = FMath::Max(CameraFrustumFarWidth, 1.f) * 0.5f;
		FarHalfH = FMath::Max(CameraFrustumFarHeight, 1.f) * 0.5f;
	}
	else
	{
		const float HFov = DiagonalFovToHorizontalFov(DFOV, AspectRatio);
		const float HalfHRad = FMath::DegreesToRadians(HFov * 0.5f);
		FarHalfW = FMath::Tan(HalfHRad) * FarDist;
		FarHalfH = FarHalfW / AspectRatio;
	}

	const float NearScale = NearDist / FarDist;
	const float NearHalfW = FarHalfW * NearScale;
	const float NearHalfH = FarHalfH * NearScale;

	auto ComputeCorners = [&](float Distance, float HalfW, float HalfH) -> TStaticArray<FVector, 4>
	{
		const FVector Center = Loc + Forward * Distance;
		TStaticArray<FVector, 4> Corners;
		Corners[0] = Center + Right * HalfW + Up * HalfH;
		Corners[1] = Center - Right * HalfW + Up * HalfH;
		Corners[2] = Center - Right * HalfW - Up * HalfH;
		Corners[3] = Center + Right * HalfW - Up * HalfH;
		return Corners;
	};

	const TStaticArray<FVector, 4> NearCorners = ComputeCorners(NearDist, NearHalfW, NearHalfH);
	const TStaticArray<FVector, 4> FarCorners = ComputeCorners(FarDist, FarHalfW, FarHalfH);

	auto DrawRect = [&](const TStaticArray<FVector, 4>& Corners)
	{
		for (int32 i = 0; i < 4; ++i)
		{
			DrawDebugLine(World, Corners[i], Corners[(i + 1) % 4], Color, false, 0.f, 0, Thickness);
		}
	};

	DrawRect(NearCorners);
	DrawRect(FarCorners);

	for (int32 i = 0; i < 4; ++i)
	{
		DrawDebugLine(World, NearCorners[i], FarCorners[i], Color, false, 0.f, 0, Thickness);
	}

	DrawDebugString(
		World,
		Loc + Up * 20.f,
		bManualFrustumSize
			? FString::Printf(TEXT("%s 视锥 L%.0f"), *GetNameSafe(Agent), FarDist)
			: FString::Printf(TEXT("%s DFOV %.1f"), *GetNameSafe(Agent), DFOV),
		nullptr,
		Color,
		0.f,
		true,
		1.f);
}

void UPathFollowerComponent::CaptureFlightCamera(AActor* Agent)
{
	if (!Agent)
	{
		return;
	}

	if (USpringArmComponent* Arm = FindAgentSpringArm(Agent))
	{
		SavedFlightArmLength = Arm->TargetArmLength;
		const FRotator RelRot = Arm->GetRelativeRotation();
		SavedFlightCamPitch = RelRot.Pitch;
		SavedFlightCamYaw = RelRot.Yaw;
		bHasSavedCamera = true;
	}
	else if (UCameraComponent* Camera = FindAgentCamera(Agent))
	{
		const FRotator RelRot = Camera->GetRelativeRotation();
		SavedFlightCamPitch = RelRot.Pitch;
		SavedFlightCamYaw = RelRot.Yaw;
		bHasSavedCamera = true;
	}
}

float UPathFollowerComponent::GetCameraInterpSpeed() const
{
	return (CameraBlendTime > KINDA_SMALL_NUMBER) ? (2.f / CameraBlendTime) : 10.f;
}

void UPathFollowerComponent::ApplyDwellCamera(AActor* Agent, const FPathDwellPoint& Pt, float DeltaTime)
{
	if (!Agent)
	{
		return;
	}

	if (IsValid(Pt.LookAtTarget))
	{
		UCameraComponent* Camera = FindAgentCamera(Agent);
		USpringArmComponent* Arm = FindAgentSpringArm(Agent);

		FVector EyeLoc;
		if (Camera)
		{
			EyeLoc = Camera->GetComponentLocation();
		}
		else if (Arm)
		{
			EyeLoc = Arm->GetSocketLocation(Arm->SocketName);
		}
		else
		{
			EyeLoc = Agent->GetActorLocation();
		}

		const FVector TargetLoc = Pt.LookAtTarget->GetActorLocation();
		const FRotator DesiredWorldRot = (TargetLoc - EyeLoc).Rotation();
		// Match body turn rate so frustum and drone yaw transition together.
		const float InterpSpeed = FMath::Max(TurnSpeed, GetCameraInterpSpeed());

		if (Arm)
		{
			FRotator DesiredRel = (Agent->GetActorQuat().Inverse() * DesiredWorldRot.Quaternion()).Rotator();
			ClampGimbalRotator(DesiredRel);
			if (DeltaTime <= 0.f)
			{
				Arm->SetRelativeRotation(DesiredRel);
				if (Pt.bAdjustCamera)
				{
					Arm->TargetArmLength = Pt.CameraDistance;
				}
			}
			else
			{
				const FRotator CurrentRel = Arm->GetRelativeRotation();
				Arm->SetRelativeRotation(FMath::RInterpTo(CurrentRel, DesiredRel, DeltaTime, InterpSpeed));
				if (Pt.bAdjustCamera)
				{
					Arm->TargetArmLength = FMath::FInterpTo(Arm->TargetArmLength, Pt.CameraDistance, DeltaTime, InterpSpeed);
				}
			}
		}
		else if (Camera)
		{
			FRotator ClampedWorldRot = DesiredWorldRot;
			const FRotator DesiredRel = (Agent->GetActorQuat().Inverse() * DesiredWorldRot.Quaternion()).Rotator();
			FRotator ClampedRel = DesiredRel;
			ClampGimbalRotator(ClampedRel);
			ClampedWorldRot = (Agent->GetActorQuat() * ClampedRel.Quaternion()).Rotator();

			if (DeltaTime <= 0.f)
			{
				Camera->SetWorldRotation(ClampedWorldRot);
			}
			else
			{
				const FRotator CurrentWorldRot = Camera->GetComponentRotation();
				Camera->SetWorldRotation(FMath::RInterpTo(CurrentWorldRot, ClampedWorldRot, DeltaTime, InterpSpeed));
			}
		}

		return;
	}

	if (!Pt.bAdjustCamera || !bHasSavedCamera || DeltaTime <= 0.f)
	{
		return;
	}

	USpringArmComponent* Arm = FindAgentSpringArm(Agent);
	if (!Arm)
	{
		return;
	}

	const float InterpSpeed = GetCameraInterpSpeed();
	Arm->TargetArmLength = FMath::FInterpTo(Arm->TargetArmLength, Pt.CameraDistance, DeltaTime, InterpSpeed);

	const FRotator CurrentRelRot = Arm->GetRelativeRotation();
	const float Pitch = FMath::FInterpTo(
		CurrentRelRot.Pitch,
		FMath::Clamp(Pt.CameraPitch, GimbalPitchMin, GimbalPitchMax),
		DeltaTime,
		InterpSpeed);
	const float Yaw = FMath::FInterpTo(
		CurrentRelRot.Yaw,
		FMath::Clamp(Pt.CameraYaw, GimbalYawMin, GimbalYawMax),
		DeltaTime,
		InterpSpeed);
	Arm->SetRelativeRotation(FRotator(Pitch, Yaw, 0.f));
}

void UPathFollowerComponent::RestoreFlightCamera(AActor* Agent, const FPathDwellPoint& Pt, float DeltaTime)
{
	if (!Agent || !bHasSavedCamera)
	{
		return;
	}

	const float TargetArm = SavedFlightArmLength;
	const float TargetPitch = SavedFlightCamPitch;
	const float TargetYaw = SavedFlightCamYaw;

	if (USpringArmComponent* Arm = FindAgentSpringArm(Agent))
	{
		if (DeltaTime <= 0.f)
		{
			Arm->TargetArmLength = TargetArm;
			Arm->SetRelativeRotation(FRotator(TargetPitch, TargetYaw, 0.f));
			return;
		}

		const float InterpSpeed = GetCameraInterpSpeed();
		Arm->TargetArmLength = FMath::FInterpTo(Arm->TargetArmLength, TargetArm, DeltaTime, InterpSpeed);

		const FRotator CurrentRelRot = Arm->GetRelativeRotation();
		const float Pitch = FMath::FInterpTo(CurrentRelRot.Pitch, TargetPitch, DeltaTime, InterpSpeed);
		const float Yaw = FMath::FInterpTo(CurrentRelRot.Yaw, TargetYaw, DeltaTime, InterpSpeed);
		Arm->SetRelativeRotation(FRotator(Pitch, Yaw, 0.f));
	}
	else if (UCameraComponent* Camera = FindAgentCamera(Agent))
	{
		if (DeltaTime <= 0.f)
		{
			Camera->SetRelativeRotation(FRotator(TargetPitch, TargetYaw, 0.f));
			return;
		}

		const float InterpSpeed = GetCameraInterpSpeed();
		const FRotator CurrentRelRot = Camera->GetRelativeRotation();
		const float Pitch = FMath::FInterpTo(CurrentRelRot.Pitch, TargetPitch, DeltaTime, InterpSpeed);
		const float Yaw = FMath::FInterpTo(CurrentRelRot.Yaw, TargetYaw, DeltaTime, InterpSpeed);
		Camera->SetRelativeRotation(FRotator(Pitch, Yaw, 0.f));
	}
}

USpringArmComponent* UPathFollowerComponent::FindAgentSpringArm(AActor* Agent) const
{
	return Agent ? Agent->FindComponentByClass<USpringArmComponent>() : nullptr;
}

UCameraComponent* UPathFollowerComponent::FindAgentCamera(AActor* Agent) const
{
	return FindPreferredAgentCamera(Agent);
}

UCameraComponent* UPathFollowerComponent::FindPreferredAgentCamera(AActor* Agent) const
{
	if (!Agent)
	{
		return nullptr;
	}

	const bool bDedicated = WantsDedicatedPatrolCamera();

	TArray<UCameraComponent*> Cameras;
	Agent->GetComponents<UCameraComponent>(Cameras);

	if (bDedicated)
	{
		if (UCameraComponent* RuntimeCam = RuntimeDroneCamera.Get())
		{
			if (RuntimeCam->GetOwner() == Agent && RuntimeCam->GetFName() == PathFollowerDroneCamName)
			{
				return RuntimeCam;
			}
		}
		for (UCameraComponent* Cam : Cameras)
		{
			if (Cam && Cam->GetFName() == PathFollowerDroneCamName)
			{
				return Cam;
			}
		}
		// 独立挂点：不回退到车门/云台相机，交给 Ensure 创建 PathFollowerDroneCam
		return nullptr;
	}

	// 非独立挂点：用机体自带相机（无人机云台）；忽略临时 PathFollower 挂点
	if (UCameraComponent* RuntimeCam = RuntimeDroneCamera.Get())
	{
		if (RuntimeCam->GetOwner() == Agent && RuntimeCam->GetFName() != PathFollowerDroneCamName)
		{
			return RuntimeCam;
		}
	}

	for (UCameraComponent* Cam : Cameras)
	{
		if (Cam && Cam->GetFName() != PathFollowerDroneCamName && Cam->IsActive())
		{
			return Cam;
		}
	}
	for (UCameraComponent* Cam : Cameras)
	{
		if (Cam && Cam->GetFName() != PathFollowerDroneCamName)
		{
			return Cam;
		}
	}

	// 仅有临时挂点时仍可复用（避免重复 NewObject 同名失败）
	for (UCameraComponent* Cam : Cameras)
	{
		if (Cam && Cam->GetFName() == PathFollowerDroneCamName)
		{
			return Cam;
		}
	}

	return nullptr;
}

bool UPathFollowerComponent::WantsDedicatedPatrolCamera() const
{
	if (!bUseDedicatedPatrolCamera)
	{
		return false;
	}

	// 无人机 + 仍是「车头」默认偏移时，独立挂点会把视锥挪到机身外约 1.8m，
	// 且丢掉云台朝向，主画面上像「视锥消失」。回退机体自带相机。
	// 若要在无人机上用独立挂点，把「视锥位置偏移」改成接近 (0,0,0) 或机头小偏移即可。
	const bool bUavChannel = (PatrolKind == EPathPatrolKind::UAV);
	if (bUavChannel)
	{
		static const FVector CarNoseDefault(180.f, 0.f, 70.f);
		if (AgentCameraOffset.Equals(CarNoseDefault, 0.5f))
		{
			return false;
		}
	}

	return true;
}

void UPathFollowerComponent::ApplyDedicatedPatrolCameraPose(UCameraComponent* Camera, AActor* Agent) const
{
	if (!Camera || !Agent)
	{
		return;
	}
	USceneComponent* Root = Agent->GetRootComponent();
	if (!Root)
	{
		return;
	}
	if (Camera->GetAttachParent() != Root)
	{
		Camera->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		Camera->AttachToComponent(Root, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	}
	Camera->SetRelativeLocation(AgentCameraOffset);
	Camera->SetRelativeRotation(AgentCameraRotation);
}

UCameraComponent* UPathFollowerComponent::EnsureBoundAgentCamera()
{
	return EnsureDroneViewCamera();
}

UCameraComponent* UPathFollowerComponent::EnsureDroneViewCamera()
{
	AActor* Agent = ResolveBoundAgent();
	if (!Agent)
	{
		RuntimeDroneCamera = nullptr;
		return nullptr;
	}

	if (UCameraComponent* Existing = FindPreferredAgentCamera(Agent))
	{
		RuntimeDroneCamera = Existing;
		Existing->SetActive(true);
		Existing->bConstrainAspectRatio = false;
		if (WantsDedicatedPatrolCamera())
		{
			ApplyDedicatedPatrolCameraPose(Existing, Agent);
		}
		else if (Existing->GetFName() == PathFollowerDroneCamName)
		{
			// 曾用车头独立挂点留下的临时相机：收回到机头附近，避免视锥仍飘在 1.8m 外
			if (USpringArmComponent* Arm = FindAgentSpringArm(Agent))
			{
				Existing->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
				Existing->AttachToComponent(Arm, FAttachmentTransformRules::SnapToTargetNotIncludingScale, Arm->SocketName);
				Existing->SetRelativeLocation(FVector::ZeroVector);
				Existing->SetRelativeRotation(FRotator::ZeroRotator);
			}
			else if (USceneComponent* Root = Agent->GetRootComponent())
			{
				Existing->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
				Existing->AttachToComponent(Root, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
				Existing->SetRelativeLocation(FVector(20.f, 0.f, 0.f));
				Existing->SetRelativeRotation(FRotator::ZeroRotator);
			}
		}
		return Existing;
	}

	if (!Agent->GetRootComponent())
	{
		return nullptr;
	}

	UCameraComponent* NewCam = NewObject<UCameraComponent>(Agent, PathFollowerDroneCamName);
	if (!NewCam)
	{
		return nullptr;
	}

	NewCam->CreationMethod = EComponentCreationMethod::Instance;
	NewCam->bAutoActivate = true;
	NewCam->bUsePawnControlRotation = false;
	NewCam->bConstrainAspectRatio = false;
	NewCam->FieldOfView = 90.f;
	NewCam->AspectRatio = 16.f / 9.f;

	if (!WantsDedicatedPatrolCamera())
	{
		if (USpringArmComponent* Arm = FindAgentSpringArm(Agent))
		{
			NewCam->SetupAttachment(Arm, Arm->SocketName);
		}
		else
		{
			NewCam->SetupAttachment(Agent->GetRootComponent());
			NewCam->SetRelativeLocation(FVector(20.f, 0.f, 0.f));
			NewCam->SetRelativeRotation(FRotator::ZeroRotator);
		}
	}
	else
	{
		NewCam->SetupAttachment(Agent->GetRootComponent());
		ApplyDedicatedPatrolCameraPose(NewCam, Agent);
	}

	NewCam->RegisterComponent();
	NewCam->Activate(true);
	RuntimeDroneCamera = NewCam;

	UE_LOG(LogTemp, Log, TEXT("PathFollower: created drone camera on %s"), *GetNameSafe(Agent));
	return NewCam;
}

void UPathFollowerComponent::EnsureFovModifier()
{
	APlayerController* PC = ResolveLocalPlayerController();
	if (!PC || !PC->PlayerCameraManager)
	{
		return;
	}

	if (UPathFollowerFovCameraModifier* Existing = FovModifier.Get())
	{
		if (IsValid(Existing))
		{
			return;
		}
		ReleaseFovModifier();
	}

	UCameraModifier* Added = PC->PlayerCameraManager->AddNewCameraModifier(
		UPathFollowerFovCameraModifier::StaticClass());
	FovModifier = Cast<UPathFollowerFovCameraModifier>(Added);
}

void UPathFollowerComponent::ReleaseFovModifier()
{
	if (UPathFollowerFovCameraModifier* Mod = FovModifier.Get())
	{
		Mod->bForceFOV = false;
		Mod->VisionMode = EPathVisionEffectMode::Visible;
		Mod->ThermalBlendable = nullptr;
		Mod->InfraredBlendable = nullptr;
		Mod->UltravioletBlendable = nullptr;
		if (APlayerController* PC = ResolveLocalPlayerController())
		{
			if (APlayerCameraManager* PCM = PC->PlayerCameraManager)
			{
				PCM->RemoveCameraModifier(Mod);
			}
		}
	}
	FovModifier = nullptr;
}

APlayerController* UPathFollowerComponent::ResolveLocalPlayerController() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	return World->GetFirstPlayerController();
}

void UPathFollowerComponent::ApplyPlayerViewTarget(bool bDroneView)
{
	APlayerController* PC = ResolveLocalPlayerController();
	if (!PC)
	{
		return;
	}

	if (bDroneView)
	{
		AActor* Agent = ResolveBoundAgent();
		if (!Agent)
		{
			return;
		}

		UCameraComponent* Cam = EnsureDroneViewCamera();
		if (Cam)
		{
			Cam->SetActive(true);
			Cam->Activate(true);
			Cam->bConstrainAspectRatio = false;

			// CalcCamera 取第一个 Active 相机；关掉其它相机避免仍用错误 FOV。
			TArray<UCameraComponent*> Cams;
			Agent->GetComponents<UCameraComponent>(Cams);
			for (UCameraComponent* Other : Cams)
			{
				if (Other && Other != Cam)
				{
					Other->SetActive(false);
				}
			}
		}

		if (!bDroneViewActive)
		{
			if (AActor* CurrentView = PC->GetViewTarget())
			{
				CachedPlayerViewTarget = CurrentView;
			}
			else if (APawn* Pawn = PC->GetPawn())
			{
				CachedPlayerViewTarget = Pawn;
			}
		}

		PC->SetViewTargetWithBlend(Agent, DroneViewBlendTime);
		bDroneViewActive = true;
		SyncPayloadFovToCamera();
		ApplyVisionPostProcess();

		UE_LOG(LogTemp, Log, TEXT("PathFollower drone view ON: ViewTarget=%s Cam=%s"),
			*GetNameSafe(PC->GetViewTarget()), *GetNameSafe(Cam));
	}
	else
	{
		if (UPathFollowerFovCameraModifier* Mod = FovModifier.Get())
		{
			Mod->bForceFOV = false;
		}

		AActor* RestoreTarget = CachedPlayerViewTarget.Get();
		if (!RestoreTarget)
		{
			RestoreTarget = PC->GetPawn();
		}

		if (RestoreTarget)
		{
			PC->SetViewTargetWithBlend(RestoreTarget, DroneViewBlendTime);
		}

		bDroneViewActive = false;
		ApplyVisionPostProcess();
	}
}

void UPathFollowerComponent::SetDroneCameraView(bool bEnable, bool bStealPlayerView)
{
	bUseDroneCameraView = bEnable;

	if (bEnable)
	{
		EnsureDroneViewCamera();
		if (bStealPlayerView)
		{
			ApplyPlayerViewTarget(true);
		}
		// 已在推流则不要反复 Start（会重建 Capture/阴影池）
		if (!bDronePreviewStreaming)
		{
			StartDronePreviewStreaming();
		}
		ApplyVisionPostProcess();
	}
	else
	{
		StopDronePreviewStreaming();
		if (bStealPlayerView || bDroneViewActive)
		{
			ApplyPlayerViewTarget(false);
		}
		ApplyVisionPostProcess();
	}

	NotifyWebDroneViewState(bEnable, bDronePreviewStreaming);
	UE_LOG(LogTemp, Display, TEXT("[PathFollower] SetDroneCameraView enable=%d steal=%d preview=%d agent=%s cam=%s owner=%s"),
		bEnable ? 1 : 0,
		bStealPlayerView ? 1 : 0,
		bDronePreviewStreaming ? 1 : 0,
		*GetNameSafe(ResolveBoundAgent()),
		*GetNameSafe(RuntimeDroneCamera.Get()),
		*GetNameSafe(GetOwner()));
}

void UPathFollowerComponent::EditorToggleDroneCameraView()
{
	SetDroneCameraView(!bUseDroneCameraView, true);
}

ABPC_Pawn* UPathFollowerComponent::ResolveOrbitPawn() const
{
	if (UUDTCommunicationSubsystem* UDT = UUDTCommunicationSubsystem::Get())
	{
		return UDT->GetOrbitPawn();
	}
	return nullptr;
}

void UPathFollowerComponent::RefreshBirdEyeAnchor()
{
	bBirdEyeAnchorValid = false;
	BirdEyeAnchor = FVector::ZeroVector;

	FBox Bounds(ForceInit);
	bool bHas = false;
	if (APathSplineActor* Path = ResolvePathSpline())
	{
		if (USplineComponent* Spline = Path->GetPathSpline())
		{
			const int32 Num = Spline->GetNumberOfSplinePoints();
			for (int32 i = 0; i < Num; ++i)
			{
				Bounds += Spline->GetLocationAtSplinePoint(i, ESplineCoordinateSpace::World);
				bHas = true;
			}
		}
	}
	if (AActor* Agent = ResolveBoundAgent())
	{
		Bounds += Agent->GetActorLocation();
		bHas = true;
	}
	if (!bHas || !Bounds.IsValid)
	{
		return;
	}

	const FVector C = Bounds.GetCenter();
	BirdEyeAnchor = FVector(C.X, C.Y, Bounds.Max.Z + FMath::Max(BirdEyeHeightOffsetCm, 100.f));
	bBirdEyeAnchorValid = true;
}

void UPathFollowerComponent::SetPatrolViewMode(EPathPatrolViewMode Mode)
{
	const EPathPatrolViewMode Prev = PatrolViewMode;
	PatrolViewMode = Mode;

	ABPC_Pawn* Orbit = ResolveOrbitPawn();

	if (Mode == EPathPatrolViewMode::FirstPerson)
	{
		if (Orbit)
		{
			Orbit->SetExternalViewDrive(false);
		}
		// 主画面切机载第一人称；小窗推流保持独立（若已开则继续）
		SetDroneCameraView(true, /*bStealPlayerView*/ true);
	}
	else
	{
		// 离开第一人称：归还轨道 Pawn，不关小窗推流
		if (bDroneViewActive)
		{
			SetDroneCameraView(false, /*bStealPlayerView*/ true);
		}
		bUseDroneCameraView = false;

		if (Mode == EPathPatrolViewMode::FreeOrbit)
		{
			if (Orbit)
			{
				Orbit->SetExternalViewDrive(false);
			}
			bBirdEyeAnchorValid = false;
			bChaseCamBackDirValid = false;
		}
		else
		{
			if (Mode == EPathPatrolViewMode::BirdEye)
			{
				RefreshBirdEyeAnchor();
			}
			if (Mode == EPathPatrolViewMode::ChaseFollow)
			{
				bChaseCamBackDirValid = false;
			}
			if (Orbit)
			{
				Orbit->SetExternalViewDrive(true);
				Orbit->SetSpringArmLengthForExternalDrive(0.f);
			}
			// 立即贴一帧，避免等 Tick
			TickPatrolViewMode(0.f);
		}
	}

	UE_LOG(LogTemp, Display, TEXT("[PathFollower] PatrolViewMode %d -> %d owner=%s"),
		static_cast<int32>(Prev), static_cast<int32>(Mode), *GetNameSafe(GetOwner()));
}

void UPathFollowerComponent::TickPatrolViewMode(float DeltaTime)
{
	if (PatrolViewMode != EPathPatrolViewMode::BirdEye
		&& PatrolViewMode != EPathPatrolViewMode::ChaseFollow)
	{
		return;
	}

	AActor* Agent = ResolveBoundAgent();
	ABPC_Pawn* Orbit = ResolveOrbitPawn();
	if (!Agent || !Orbit)
	{
		return;
	}

	// 确保主视角在轨道 Pawn 上（非机载），无混合以免过渡帧偏心
	if (APlayerController* PC = ResolveLocalPlayerController())
	{
		if (PC->GetViewTarget() != Orbit)
		{
			PC->SetViewTargetWithBlend(Orbit, 0.f);
		}
	}

	Orbit->SetExternalViewDrive(true);
	Orbit->SetSpringArmLengthForExternalDrive(0.f);

	const FVector AgentLoc = Agent->GetActorLocation();
	// 瞄准机体包围盒中心，而不是脚底/根骨骼，保证视觉居中
	FVector AgentLookAt = AgentLoc + FVector(0.f, 0.f, 60.f);
	{
		FVector Origin = FVector::ZeroVector;
		FVector Extent = FVector::ZeroVector;
		Agent->GetActorBounds(/*bOnlyCollidingComponents*/ false, Origin, Extent);
		if (Extent.SizeSquared() > 1.f)
		{
			AgentLookAt = Origin;
		}
	}

	if (PatrolViewMode == EPathPatrolViewMode::BirdEye)
	{
		// 固定在样条包围盒正上方锚点，只转朝向跟无人机（位置不插值、不漂移）
		if (!bBirdEyeAnchorValid)
		{
			RefreshBirdEyeAnchor();
		}
		const FVector Anchor = bBirdEyeAnchorValid
			? BirdEyeAnchor
			: (AgentLoc + FVector(0.f, 0.f, FMath::Max(BirdEyeHeightOffsetCm, 100.f)));
		Orbit->DriveLockedLookAtView(Anchor, AgentLookAt);
		return;
	}

	// —— ChaseFollow：身后机位 + 光轴每帧硬锁无人机中心 ——
	FVector MoveDir = FVector::ZeroVector;
	if (APathSplineActor* Path = ResolvePathSpline())
	{
		if (USplineComponent* Spline = Path->GetPathSpline())
		{
			MoveDir = ComputeLookAheadDirection(CurrentDistance, Spline);
		}
	}
	MoveDir.Z = 0.f;
	if (!MoveDir.Normalize())
	{
		MoveDir = Agent->GetVelocity();
		MoveDir.Z = 0.f;
		if (!MoveDir.Normalize())
		{
			MoveDir = Agent->GetActorForwardVector();
			MoveDir.Z = 0.f;
			if (!MoveDir.Normalize())
			{
				MoveDir = FVector::ForwardVector;
			}
		}
	}
	if (TravelDirection < 0.f)
	{
		MoveDir *= -1.f;
	}

	// 机位环绕方向瞬时跟随（不插值），避免转弯时相对位姿滞后造成「看起来不在中央」
	ChaseCamBackDir = -MoveDir;
	bChaseCamBackDirValid = true;

	const FVector DesiredLoc = AgentLookAt
		+ ChaseCamBackDir * FMath::Max(ChaseFollowBackCm, 50.f)
		+ FVector::UpVector * FMath::Max(ChaseFollowUpCm, 0.f);

	Orbit->DriveLockedLookAtView(DesiredLoc, AgentLookAt);
}

bool UPathFollowerComponent::IsUsingDroneCameraView() const
{
	return bUseDroneCameraView || bDroneViewActive || bDronePreviewStreaming;
}

void UPathFollowerComponent::EnsureDronePreviewCapture()
{
	AActor* Agent = ResolveBoundAgent();
	UCameraComponent* Cam = EnsureDroneViewCamera();
	if (!Agent || !Cam)
	{
		return;
	}

	const int32 W = FMath::Clamp(DronePreviewWidth, 160, 640);
	const int32 H = FMath::Clamp(DronePreviewHeight, 90, 360);

	if (!DronePreviewRT)
	{
		DronePreviewRT = NewObject<UTextureRenderTarget2D>(this);
		DronePreviewRT->RenderTargetFormat = RTF_RGBA8;
		DronePreviewRT->ClearColor = FLinearColor::Black;
		DronePreviewRT->bAutoGenerateMips = false;
		DronePreviewRT->InitAutoFormat(W, H);
		DronePreviewRT->UpdateResourceImmediate(true);
	}
	else if (DronePreviewRT->SizeX != W || DronePreviewRT->SizeY != H)
	{
		DronePreviewRT->InitAutoFormat(W, H);
		DronePreviewRT->UpdateResourceImmediate(true);
	}

	if (!DronePreviewCapture)
	{
		DronePreviewCapture = NewObject<USceneCaptureComponent2D>(Agent, TEXT("PathFollowerDronePreviewCapture"));
		DronePreviewCapture->CreationMethod = EComponentCreationMethod::Instance;
		DronePreviewCapture->SetupAttachment(Cam);
		DronePreviewCapture->SetRelativeLocation(FVector::ZeroVector);
		DronePreviewCapture->SetRelativeRotation(FRotator::ZeroRotator);
		DronePreviewCapture->RegisterComponent();
	}

	DronePreviewCapture->TextureTarget = DronePreviewRT;
	DronePreviewCapture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	DronePreviewCapture->bCaptureEveryFrame = false;
	DronePreviewCapture->bCaptureOnMovement = false;
	// SceneCapture 保留眼适应历史，用项目默认后处理（与主场景同一套曝光），不做手动提亮
	DronePreviewCapture->bAlwaysPersistRenderingState = true;
	DronePreviewCapture->FOVAngle = Cam->FieldOfView;
	DronePreviewCapture->bUseCustomProjectionMatrix = false;
	DronePreviewCapture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_RenderScenePrimitives;
	// 关阴影避免 VSM 卡顿；光照/大气/雾/眼适应与主场景一致
	FEngineShowFlags& SF = DronePreviewCapture->ShowFlags;
	SF.SetTemporalAA(false);
	SF.SetMotionBlur(false);
	SF.SetAntiAliasing(false);
	SF.SetDynamicShadows(false);
	SF.SetCapsuleShadows(false);
	SF.SetContactShadows(false);
	SF.SetAmbientOcclusion(false);
	SF.SetAtmosphere(true);
	SF.SetFog(true);
	SF.SetVolumetricFog(false);
	SF.SetBloom(true);
	SF.SetEyeAdaptation(true);
	SF.SetDepthOfField(false);
	SF.SetScreenSpaceReflections(false);
	SF.SetLighting(true);
	SF.SetPostProcessing(true);
	SF.SetGlobalIllumination(bDronePreviewEnableLumen);
	SF.SetLumenGlobalIllumination(bDronePreviewEnableLumen);
	SF.SetSkyLighting(bDronePreviewEnableSkyLight);
	SF.SetGameplayDebug(false);
	SF.SetVisualizeBuffer(false);
	SF.SetWireframe(false);
	SF.SetCameraFrustums(false);
	SF.SetBSP(false);
	SF.SetCollision(false);
	ApplyVisionToSceneCapture();
}

void UPathFollowerComponent::StartDronePreviewStreaming()
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}

	const int32 MyScore = DronePreviewPriority(this);
	if (MyScore < 1)
	{
		UE_LOG(LogTemp, Warning, TEXT("[PathFollower] Skip preview stream: no bound agent on %s"),
			*GetNameSafe(GetOwner()));
		return;
	}

	// 低优先级（无样条）不得抢占；高优先级可顶替无样条推流源
	for (TObjectIterator<UPathFollowerComponent> It; It; ++It)
	{
		UPathFollowerComponent* Other = *It;
		if (!IsValid(Other) || Other == this || !Other->bDronePreviewStreaming)
		{
			continue;
		}
		if (Other->GetWorld() != World)
		{
			continue;
		}
		AActor* OtherOwner = Other->GetOwner();
		if (!IsValid(OtherOwner) || OtherOwner->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
		{
			continue;
		}
		const int32 OtherScore = DronePreviewPriority(Other);
		if (OtherScore >= MyScore)
		{
			return;
		}
		UE_LOG(LogTemp, Display,
			TEXT("[PathFollower] Replace low-priority preview %s (score=%d) with %s (score=%d)"),
			*GetNameSafe(OtherOwner), OtherScore, *GetNameSafe(GetOwner()), MyScore);
		Other->StopDronePreviewStreaming();
	}

	if (bDronePreviewStreaming)
	{
		return;
	}

	EnsureDronePreviewCapture();
	if (!DronePreviewCapture || !DronePreviewRT)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[PathFollower] Drone preview capture missing (agent=%s cam=%s) — Web 小窗无画面"),
			*GetNameSafe(ResolveBoundAgent()),
			*GetNameSafe(EnsureDroneViewCamera()));
		return;
	}

	bDronePreviewStreaming = true;
	DronePreviewCapture->SetVisibility(true);
	DronePreviewCapture->SetActive(true);

	const float Interval = 1.f / FMath::Clamp(DronePreviewFps, 1.f, 5.f);
	World->GetTimerManager().ClearTimer(DronePreviewTimerHandle);
	World->GetTimerManager().SetTimer(
		DronePreviewTimerHandle,
		this,
		&UPathFollowerComponent::PushDronePreviewFrame,
		Interval,
		true);

	// 不立刻推首帧：给 SceneCapture/曝光一帧缓冲，避免开面板瞬间卡死
}

void UPathFollowerComponent::StopDronePreviewStreaming()
{
	bDronePreviewStreaming = false;
	bDronePreviewReadBusy = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DronePreviewTimerHandle);
		World->GetTimerManager().ClearTimer(DronePreviewReadDelayHandle);
	}
	if (DronePreviewCapture)
	{
		DronePreviewCapture->SetActive(false);
	}
}

void UPathFollowerComponent::PushDronePreviewFrame()
{
	if (!bDronePreviewStreaming || !DronePreviewCapture || !DronePreviewRT || bDronePreviewReadBusy)
	{
		return;
	}

	// 轨道拖拽时暂停机载推流，避免 CaptureScene/ReadPixels 抢游戏线程
	if (IsOrbitCameraBusyOrCoolingDown(GetWorld()))
	{
		return;
	}

	if (!UUDTCommunicationSubsystem::Get())
	{
		UE_LOG(LogTemp, Warning, TEXT("[PathFollower] PushDronePreviewFrame: UDT subsystem missing"));
		return;
	}

	if (UCameraComponent* Cam = EnsureDroneViewCamera())
	{
		DronePreviewCapture->FOVAngle = Cam->FieldOfView;
	}

	ApplyVisionToSceneCapture();
	// 只提交捕获，绝不 FlushRenderingCommands（那会堵死 GameThread，表现为「场景卡住」）
	DronePreviewCapture->CaptureScene();

	bDronePreviewReadBusy = true;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DronePreviewReadDelayHandle);
		// 等几帧让 RT 填好；黑图靠曝光设置 + Remap 自适应亮度，不靠同步 Flush
		World->GetTimerManager().SetTimer(
			DronePreviewReadDelayHandle,
			this,
			&UPathFollowerComponent::FinishDronePreviewFrameRead,
			0.08f,
			false);
	}
	else
	{
		bDronePreviewReadBusy = false;
	}
}

void UPathFollowerComponent::FinishDronePreviewFrameRead()
{
	bDronePreviewReadBusy = false;
	if (!bDronePreviewStreaming || !DronePreviewCapture || !DronePreviewRT)
	{
		return;
	}

	// 拖拽中途到的读回也丢掉，优先保主视角流畅（含松手后短暂冷却）
	if (IsOrbitCameraBusyOrCoolingDown(GetWorld()))
	{
		return;
	}

	UUDTCommunicationSubsystem* UDT = UUDTCommunicationSubsystem::Get();
	if (!UDT)
	{
		return;
	}

	TArray<FColor> Colors;
	FTextureRenderTargetResource* RTRes = DronePreviewRT->GameThread_GetRenderTargetResource();
	if (!RTRes)
	{
		UE_LOG(LogTemp, Warning, TEXT("[PathFollower] PushDronePreviewFrame: RT resource null"));
		return;
	}

	const FIntPoint Size(DronePreviewRT->SizeX, DronePreviewRT->SizeY);
	if (!RTRes->ReadPixels(Colors) || Colors.Num() < Size.X * Size.Y)
	{
		UE_LOG(LogTemp, Warning, TEXT("[PathFollower] PushDronePreviewFrame: ReadPixels failed %dx%d"), Size.X, Size.Y);
		return;
	}

	// RenderTarget 读回是 BGRA，且常带 alpha=0
	for (FColor& C : Colors)
	{
		C.A = 255;
	}

	// SceneCapture 后处理在部分环境下不稳定，读回后强制套色调，保证 Web 小窗模式可辨
	RemapDronePreviewColors(Colors);

	// JPEG ImageWrapper 对 BGRA 支持不稳，浏览器会显示破图；显式转 RGBA
	TArray<uint8> RgbaBytes;
	RgbaBytes.SetNumUninitialized(Colors.Num() * 4);
	for (int32 i = 0; i < Colors.Num(); ++i)
	{
		const FColor& C = Colors[i];
		const int32 O = i * 4;
		RgbaBytes[O + 0] = C.R;
		RgbaBytes[O + 1] = C.G;
		RgbaBytes[O + 2] = C.B;
		RgbaBytes[O + 3] = 255;
	}

	IImageWrapperModule& ImageWrapperModule = FModuleManager::LoadModuleChecked<IImageWrapperModule>(FName("ImageWrapper"));
	TSharedPtr<IImageWrapper> Jpeg = ImageWrapperModule.CreateImageWrapper(EImageFormat::JPEG);
	if (!Jpeg.IsValid())
	{
		return;
	}

	if (!Jpeg->SetRaw(RgbaBytes.GetData(), RgbaBytes.Num(), Size.X, Size.Y, ERGBFormat::RGBA, 8))
	{
		UE_LOG(LogTemp, Warning, TEXT("[PathFollower] PushDronePreviewFrame: JPEG SetRaw(RGBA) failed"));
		return;
	}

	// Pixel Streaming DataChannel 对单包体积敏感；控制 JPEG≤~2.5KB → base64 可单包发出，避免分片打爆网页
	constexpr int32 MaxJpegBytes = 2500;
	int32 Quality = 42;
	TArray64<uint8> Compressed = Jpeg->GetCompressed(Quality);
	while (Compressed.Num() > MaxJpegBytes && Quality > 18)
	{
		Quality -= 4;
		Compressed = Jpeg->GetCompressed(Quality);
	}
	if (Compressed.Num() < 16)
	{
		UE_LOG(LogTemp, Warning, TEXT("[PathFollower] PushDronePreviewFrame: JPEG too small (%d)"), Compressed.Num());
		return;
	}
	// JPEG SOI 校验，避免发出浏览器无法解码的坏包
	if (Compressed[0] != 0xFF || Compressed[1] != 0xD8)
	{
		UE_LOG(LogTemp, Warning, TEXT("[PathFollower] PushDronePreviewFrame: invalid JPEG header"));
		return;
	}

	const FString B64 = FBase64::Encode(Compressed.GetData(), static_cast<uint32>(Compressed.Num()));
	// PS Response 按 UTF-16 下发。小图尽量单包；大图再分片，且分片宜少（过多 JSON 会卡死网页）。
	static uint32 FrameSeq = 0;
	const uint32 FrameId = ++FrameSeq;
	// UTF-16 下约 2×；单包控制在 ~8KB UTF-16 内较稳
	constexpr int32 MaxSingleB64Chars = 3500;
	constexpr int32 ChunkChars = 2000;

	TSharedRef<FJsonObject> Meta = MakeShared<FJsonObject>();
	Meta->SetStringField(TEXT("mime"), TEXT("image/jpeg"));
	Meta->SetNumberField(TEXT("w"), Size.X);
	Meta->SetNumberField(TEXT("h"), Size.Y);
	Meta->SetNumberField(TEXT("jpegBytes"), Compressed.Num());
	Meta->SetNumberField(TEXT("b64Len"), B64.Len());
	Meta->SetNumberField(TEXT("quality"), Quality);
	Meta->SetStringField(TEXT("visionMode"), VisionModeToWebString(VisionMode));
	Meta->SetStringField(TEXT("owner"), GetNameSafe(GetOwner()));
	Meta->SetNumberField(TEXT("frameId"), FrameId);

	if (B64.Len() <= MaxSingleB64Chars)
	{
		Meta->SetStringField(TEXT("image"), B64);
		Meta->SetBoolField(TEXT("chunked"), false);
		Meta->SetNumberField(TEXT("chunks"), 0);
		UDT->EmitEvent(UDTEventTypes::PathDroneFrame, Meta, /*bLog*/ false);
	}
	else
	{
		const int32 ChunkCount = FMath::Max(1, (B64.Len() + ChunkChars - 1) / ChunkChars);
		Meta->SetBoolField(TEXT("chunked"), true);
		Meta->SetNumberField(TEXT("chunks"), ChunkCount);
		UDT->EmitEvent(UDTEventTypes::PathDroneFrame, Meta, /*bLog*/ false);

		for (int32 i = 0; i < ChunkCount; ++i)
		{
			const int32 Start = i * ChunkChars;
			const int32 Len = FMath::Min(ChunkChars, B64.Len() - Start);
			TSharedRef<FJsonObject> Chunk = MakeShared<FJsonObject>();
			Chunk->SetNumberField(TEXT("frameId"), FrameId);
			Chunk->SetNumberField(TEXT("i"), i);
			Chunk->SetNumberField(TEXT("n"), ChunkCount);
			Chunk->SetStringField(TEXT("data"), B64.Mid(Start, Len));
			UDT->EmitEvent(UDTEventTypes::PathDroneChunk, Chunk, /*bLog*/ false);
		}
	}

	static double LastDiagSec = 0.0;
	const double Now = FPlatformTime::Seconds();
	if (Now - LastDiagSec > 3.0)
	{
		LastDiagSec = Now;
		const int32 Chunks = B64.Len() <= MaxSingleB64Chars
			? 0
			: FMath::Max(1, (B64.Len() + ChunkChars - 1) / ChunkChars);
		UE_LOG(LogTemp, Display,
			TEXT("[PathFollower] PATH_DRONE_FRAME ok %dx%d jpeg=%d q=%d b64=%d chunks=%d mode=%s"),
			Size.X, Size.Y, Compressed.Num(), Quality, B64.Len(), Chunks, *VisionModeToWebString(VisionMode));
	}
}

FString UPathFollowerComponent::VisionModeToWebString(EPathVisionEffectMode Mode)
{
	switch (Mode)
	{
	case EPathVisionEffectMode::Thermal: return TEXT("THERMAL");
	case EPathVisionEffectMode::Infrared: return TEXT("INFRARED");
	case EPathVisionEffectMode::Ultraviolet: return TEXT("ULTRAVIOLET");
	default: return TEXT("VISIBLE");
	}
}

void UPathFollowerComponent::RemapDronePreviewColors(TArray<FColor>& Colors) const
{
	const EPathVisionEffectMode Mode = VisionMode;
	const float Intensity = FMath::Clamp(VisionEffectIntensity, 0.f, 1.f);
	if (Colors.Num() == 0)
	{
		return;
	}

	// 可见光：不做 CPU 提亮，保持 SceneCapture 真实场景色调
	if (Mode == EPathVisionEffectMode::Visible || Intensity <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	auto Luma = [](const FColor& C) -> float
	{
		return (0.2126f * C.R + 0.7152f * C.G + 0.0722f * C.B) / 255.f;
	};

	auto Lerpu8 = [](uint8 A, uint8 B, float T) -> uint8
	{
		return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(FMath::Lerp(float(A), float(B), T)), 0, 255));
	};

	auto BlendColor = [&](const FColor& Src, const FColor& Fx) -> FColor
	{
		return FColor(
			Lerpu8(Src.R, Fx.R, Intensity),
			Lerpu8(Src.G, Fx.G, Intensity),
			Lerpu8(Src.B, Fx.B, Intensity),
			255);
	};

	for (FColor& C : Colors)
	{
		const float Y = FMath::Clamp(Luma(C), 0.f, 1.f);
		FColor Fx = C;

		if (Mode == EPathVisionEffectMode::Infrared)
		{
			// 夜视绿
			const uint8 G = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(FMath::Pow(Y, 0.85f) * 255.f), 0, 255));
			const uint8 R = static_cast<uint8>(FMath::Clamp(int32(G) * 0.25f, 0, 255));
			const uint8 B = static_cast<uint8>(FMath::Clamp(int32(G) * 0.35f, 0, 255));
			Fx = FColor(R, G, B, 255);
		}
		else if (Mode == EPathVisionEffectMode::Ultraviolet)
		{
			// 紫外紫蓝假色
			const float Lift = FMath::Pow(Y, 0.7f);
			Fx = FColor(
				static_cast<uint8>(FMath::Clamp(Lift * 140.f + 40.f, 0.f, 255.f)),
				static_cast<uint8>(FMath::Clamp(Lift * 60.f + 10.f, 0.f, 255.f)),
				static_cast<uint8>(FMath::Clamp(Lift * 255.f, 0.f, 255.f)),
				255);
		}
		else // Thermal
		{
			// 亮度 → 热成像色板
			float T = FMath::Pow(Y, 0.9f);
			FLinearColor Hot;
			switch (ThermalPalette)
			{
			case EPathThermalPalette::WhiteHot:
				Hot = FLinearColor(T, T, T);
				break;
			case EPathThermalPalette::BlackHot:
				Hot = FLinearColor(1.f - T, 1.f - T, 1.f - T);
				break;
			default: // Ironbow
				if (T < 0.25f)
				{
					const float U = T / 0.25f;
					Hot = FLinearColor(0.05f + 0.25f * U, 0.f, 0.35f + 0.45f * U);
				}
				else if (T < 0.5f)
				{
					const float U = (T - 0.25f) / 0.25f;
					Hot = FLinearColor(0.3f + 0.7f * U, 0.05f + 0.35f * U, 0.8f - 0.7f * U);
				}
				else if (T < 0.75f)
				{
					const float U = (T - 0.5f) / 0.25f;
					Hot = FLinearColor(1.f, 0.4f + 0.45f * U, 0.1f * (1.f - U));
				}
				else
				{
					const float U = (T - 0.75f) / 0.25f;
					Hot = FLinearColor(1.f, 0.85f + 0.15f * U, 0.2f + 0.7f * U);
				}
				break;
			}
			Fx = Hot.ToFColor(false);
			Fx.A = 255;
		}

		C = BlendColor(C, Fx);
	}
}

void UPathFollowerComponent::NotifyWebDroneViewState(bool bEnabled, bool bPreviewStreaming)
{
	UUDTCommunicationSubsystem* UDT = UUDTCommunicationSubsystem::Get();
	if (!UDT)
	{
		return;
	}
	TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetBoolField(TEXT("droneView"), bEnabled);
	Data->SetBoolField(TEXT("previewStreaming"), bPreviewStreaming);
	Data->SetStringField(TEXT("visionMode"), VisionModeToWebString(VisionMode));
	Data->SetStringField(TEXT("owner"), GetNameSafe(GetOwner()));
	UDT->EmitEvent(UDTEventTypes::PathDroneView, Data, /*bLog*/ false);
}

EPathVisionEffectMode UPathFollowerComponent::GetActiveVisionEffectMode() const
{
	return VisionMode;
}

void UPathFollowerComponent::SetVisionMode(EPathVisionEffectMode Mode)
{
	VisionMode = Mode;
	ApplyVisionPostProcess();
	UE_LOG(LogTemp, Display, TEXT("[PathFollower] VisionMode=%d owner=%s"),
		static_cast<int32>(Mode), *GetNameSafe(GetOwner()));
}

void UPathFollowerComponent::SetThermalVision(bool bEnable)
{
	SetVisionMode(bEnable ? EPathVisionEffectMode::Thermal : EPathVisionEffectMode::Visible);
}

void UPathFollowerComponent::SetInfraredVision(bool bEnable)
{
	SetVisionMode(bEnable ? EPathVisionEffectMode::Infrared : EPathVisionEffectMode::Visible);
}

void UPathFollowerComponent::SetUltravioletVision(bool bEnable)
{
	SetVisionMode(bEnable ? EPathVisionEffectMode::Ultraviolet : EPathVisionEffectMode::Visible);
}

void UPathFollowerComponent::ClearVisionEffects()
{
	SetVisionMode(EPathVisionEffectMode::Visible);
}

void UPathFollowerComponent::EditorToggleThermalVision()
{
	SetThermalVision(VisionMode != EPathVisionEffectMode::Thermal);
}

void UPathFollowerComponent::EditorToggleInfraredVision()
{
	SetInfraredVision(VisionMode != EPathVisionEffectMode::Infrared);
}

void UPathFollowerComponent::EditorToggleUltravioletVision()
{
	SetUltravioletVision(VisionMode != EPathVisionEffectMode::Ultraviolet);
}

void UPathFollowerComponent::ApplyBuiltinVisionColorGrade(FPostProcessSettings& PPS, EPathVisionEffectMode Mode, float Intensity) const
{
	if (Mode == EPathVisionEffectMode::Visible || Intensity <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	PPS.bOverride_ColorSaturation = true;
	PPS.bOverride_ColorContrast = true;
	PPS.bOverride_ColorGamma = true;
	PPS.bOverride_VignetteIntensity = true;
	const float Desat = FMath::Lerp(1.f, 0.05f, Intensity);
	PPS.ColorSaturation = FVector4(Desat, Desat, Desat, 1.f);

	if (Mode == EPathVisionEffectMode::Infrared)
	{
		PPS.bOverride_SceneColorTint = true;
		PPS.SceneColorTint = FMath::Lerp(FLinearColor::White, FLinearColor(0.15f, 1.f, 0.25f), Intensity);
		PPS.ColorContrast = FVector4(FMath::Lerp(1.f, 1.45f, Intensity), FMath::Lerp(1.f, 1.45f, Intensity), FMath::Lerp(1.f, 1.45f, Intensity), 1.f);
		PPS.VignetteIntensity = FMath::Lerp(0.f, 0.55f, Intensity);
		return;
	}
	if (Mode == EPathVisionEffectMode::Ultraviolet)
	{
		PPS.bOverride_SceneColorTint = true;
		PPS.SceneColorTint = FMath::Lerp(FLinearColor::White, FLinearColor(0.55f, 0.2f, 1.f), Intensity);
		PPS.ColorContrast = FVector4(FMath::Lerp(1.f, 1.55f, Intensity), FMath::Lerp(1.f, 1.35f, Intensity), FMath::Lerp(1.f, 1.7f, Intensity), 1.f);
		PPS.bOverride_ColorGainShadows = true;
		PPS.bOverride_ColorGainHighlights = true;
		PPS.ColorGainShadows = FMath::Lerp(FVector4(1, 1, 1, 1), FVector4(0.2f, 0.05f, 0.85f, 1.f), Intensity);
		PPS.ColorGainHighlights = FMath::Lerp(FVector4(1, 1, 1, 1), FVector4(0.85f, 0.95f, 1.4f, 1.f), Intensity);
		PPS.VignetteIntensity = FMath::Lerp(0.f, 0.4f, Intensity);
		return;
	}

	// Thermal Ironbow-ish
	PPS.bOverride_SceneColorTint = true;
	PPS.SceneColorTint = FLinearColor::White;
	PPS.bOverride_ColorGainShadows = true;
	PPS.bOverride_ColorGainMidtones = true;
	PPS.bOverride_ColorGainHighlights = true;
	auto LerpGain = [Intensity](const FVector4& Hot) { return FMath::Lerp(FVector4(1, 1, 1, 1), Hot, Intensity); };
	switch (ThermalPalette)
	{
	case EPathThermalPalette::WhiteHot:
		PPS.ColorGainShadows = LerpGain(FVector4(0.15f, 0.15f, 0.15f, 1.f));
		PPS.ColorGainMidtones = LerpGain(FVector4(0.75f, 0.75f, 0.75f, 1.f));
		PPS.ColorGainHighlights = LerpGain(FVector4(1.4f, 1.4f, 1.4f, 1.f));
		break;
	case EPathThermalPalette::BlackHot:
		PPS.ColorGainShadows = LerpGain(FVector4(1.35f, 1.35f, 1.35f, 1.f));
		PPS.ColorGainMidtones = LerpGain(FVector4(0.55f, 0.55f, 0.55f, 1.f));
		PPS.ColorGainHighlights = LerpGain(FVector4(0.08f, 0.08f, 0.08f, 1.f));
		break;
	default:
		PPS.ColorGainShadows = LerpGain(FVector4(0.35f, 0.15f, 1.1f, 1.f));
		PPS.ColorGainMidtones = LerpGain(FVector4(1.25f, 0.45f, 0.08f, 1.f));
		PPS.ColorGainHighlights = LerpGain(FVector4(1.35f, 1.2f, 0.55f, 1.f));
		break;
	}
	PPS.VignetteIntensity = FMath::Lerp(0.f, 0.25f, Intensity);
}

void UPathFollowerComponent::ApplyVisionToSceneCapture()
{
	if (!DronePreviewCapture)
	{
		return;
	}

	const EPathVisionEffectMode Mode = VisionMode;
	const float Intensity = FMath::Clamp(VisionEffectIntensity, 0.f, 1.f);

	FPostProcessSettings& PPS = DronePreviewCapture->PostProcessSettings;
	PPS = FPostProcessSettings();
	DronePreviewCapture->PostProcessBlendWeight = 1.f;
	DronePreviewCapture->bAlwaysPersistRenderingState = true;

	// 曝光参数在 PathFollower|WebPreview；扩展亮度范围下 Min/Max 为 EV100（正常锁定用 0，勿用 1）
	PPS.bOverride_AutoExposureMethod = true;
	PPS.AutoExposureMethod = (DronePreviewExposureMode == EPathDronePreviewExposureMode::Histogram)
		? AEM_Histogram
		: AEM_Manual;
	PPS.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	PPS.AutoExposureApplyPhysicalCameraExposure = !bDronePreviewDisablePhysicalCameraExposure;
	PPS.bOverride_AutoExposureBias = true;
	PPS.AutoExposureBias = DronePreviewExposureBias;
	PPS.bOverride_AutoExposureMinBrightness = true;
	PPS.AutoExposureMinBrightness = DronePreviewMinEV100;
	PPS.bOverride_AutoExposureMaxBrightness = true;
	PPS.AutoExposureMaxBrightness = DronePreviewMaxEV100;
	if (DronePreviewExposureMode == EPathDronePreviewExposureMode::Histogram)
	{
		PPS.bOverride_AutoExposureSpeedUp = true;
		PPS.AutoExposureSpeedUp = 20.f;
		PPS.bOverride_AutoExposureSpeedDown = true;
		PPS.AutoExposureSpeedDown = 20.f;
	}

	if (Mode == EPathVisionEffectMode::Visible || Intensity <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	if (UMaterialInterface* Mat = ResolveVisionMaterial(Mode))
	{
		if (UMaterialInstanceDynamic* MID = GetOrCreateVisionMID(Mode))
		{
			PPS.AddBlendable(MID, Intensity);
			return;
		}
		PPS.AddBlendable(Mat, Intensity);
		return;
	}

	ApplyBuiltinVisionColorGrade(PPS, Mode, Intensity);
}

UCameraComponent* UPathFollowerComponent::ResolveVisionTargetCamera() const
{
	if (APlayerController* PC = ResolveLocalPlayerController())
	{
		if (AActor* ViewTarget = PC->GetViewTarget())
		{
			if (UCameraComponent* Cam = ViewTarget->FindComponentByClass<UCameraComponent>())
			{
				return Cam;
			}
		}
	}

	if (bDroneViewActive)
	{
		if (UCameraComponent* DroneCam = RuntimeDroneCamera.Get())
		{
			return DroneCam;
		}
		return FindPreferredAgentCamera(ResolveBoundAgent());
	}

	return nullptr;
}

void UPathFollowerComponent::ClearVisionBlendablesFromCamera(UCameraComponent* Camera)
{
	if (!Camera)
	{
		return;
	}

	if (ThermalVisionMID)
	{
		Camera->PostProcessSettings.RemoveBlendable(ThermalVisionMID);
	}
	if (InfraredVisionMID)
	{
		Camera->PostProcessSettings.RemoveBlendable(InfraredVisionMID);
	}
	if (UltravioletVisionMID)
	{
		Camera->PostProcessSettings.RemoveBlendable(UltravioletVisionMID);
	}
	if (UMaterialInterface* ThermalMat = ThermalPostProcessMaterial.Get())
	{
		Camera->PostProcessSettings.RemoveBlendable(ThermalMat);
	}
	if (UMaterialInterface* IrMat = InfraredPostProcessMaterial.Get())
	{
		Camera->PostProcessSettings.RemoveBlendable(IrMat);
	}
	if (UMaterialInterface* UvMat = UltravioletPostProcessMaterial.Get())
	{
		Camera->PostProcessSettings.RemoveBlendable(UvMat);
	}
}

UMaterialInterface* UPathFollowerComponent::ResolveVisionMaterial(EPathVisionEffectMode Mode)
{
	TSoftObjectPtr<UMaterialInterface>* SoftPtr = nullptr;
	if (Mode == EPathVisionEffectMode::Thermal)
	{
		SoftPtr = &ThermalPostProcessMaterial;
	}
	else if (Mode == EPathVisionEffectMode::Infrared)
	{
		SoftPtr = &InfraredPostProcessMaterial;
	}
	else if (Mode == EPathVisionEffectMode::Ultraviolet)
	{
		SoftPtr = &UltravioletPostProcessMaterial;
	}
	else
	{
		return nullptr;
	}

	if (UMaterialInterface* Loaded = SoftPtr->Get())
	{
		return Loaded;
	}
	if (!SoftPtr->IsNull())
	{
		return SoftPtr->LoadSynchronous();
	}

	const TCHAR* DefaultPath = TEXT("");
	if (Mode == EPathVisionEffectMode::Thermal)
	{
		DefaultPath = TEXT("/Game/Path/FX/M_PP_Thermal.M_PP_Thermal");
	}
	else if (Mode == EPathVisionEffectMode::Infrared)
	{
		DefaultPath = TEXT("/Game/Path/FX/M_PP_Infrared.M_PP_Infrared");
	}
	else if (Mode == EPathVisionEffectMode::Ultraviolet)
	{
		DefaultPath = TEXT("/Game/Path/FX/M_PP_Ultraviolet.M_PP_Ultraviolet");
	}
	if (DefaultPath[0] != 0)
	{
		return Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, DefaultPath));
	}
	return nullptr;
}

UMaterialInstanceDynamic* UPathFollowerComponent::GetOrCreateVisionMID(EPathVisionEffectMode Mode)
{
	UMaterialInterface* Parent = ResolveVisionMaterial(Mode);
	if (!Parent)
	{
		return nullptr;
	}

	TObjectPtr<UMaterialInstanceDynamic>* Slot = nullptr;
	if (Mode == EPathVisionEffectMode::Thermal)
	{
		Slot = &ThermalVisionMID;
	}
	else if (Mode == EPathVisionEffectMode::Infrared)
	{
		Slot = &InfraredVisionMID;
	}
	else if (Mode == EPathVisionEffectMode::Ultraviolet)
	{
		Slot = &UltravioletVisionMID;
	}
	else
	{
		return nullptr;
	}

	if (!IsValid(*Slot) || (*Slot)->Parent != Parent)
	{
		*Slot = UMaterialInstanceDynamic::Create(Parent, this);
	}
	if (*Slot)
	{
		(*Slot)->SetScalarParameterValue(TEXT("Intensity"), FMath::Clamp(VisionEffectIntensity, 0.f, 1.f));
		if (Mode == EPathVisionEffectMode::Thermal)
		{
			(*Slot)->SetScalarParameterValue(TEXT("Palette"), static_cast<float>(ThermalPalette));
		}
	}
	return *Slot;
}

void UPathFollowerComponent::ApplyVisionPostProcess()
{
	const EPathVisionEffectMode Mode = VisionMode;
	const float Intensity = FMath::Clamp(VisionEffectIntensity, 0.f, 1.f);

	// 拖拽主视角时不要动 SceneCapture 设置，避免和编码抢同一帧
	if (!IsOrbitCameraBusy(GetWorld()))
	{
		ApplyVisionToSceneCapture();
	}

	if (UCameraComponent* PrevCam = VisionBlendableCamera.Get())
	{
		ClearVisionBlendablesFromCamera(PrevCam);
	}
	VisionBlendableCamera = nullptr;

	// 仅当机载抢了玩家主视角时，才把特效打到玩家相机；Web 巡视保持全局主画面干净
	if (!bDroneViewActive)
	{
		if (UPathFollowerFovCameraModifier* Mod = FovModifier.Get())
		{
			Mod->VisionMode = EPathVisionEffectMode::Visible;
			Mod->ThermalBlendable = nullptr;
			Mod->InfraredBlendable = nullptr;
			Mod->UltravioletBlendable = nullptr;
		}
		return;
	}

	UMaterialInterface* ActiveBlendable = nullptr;
	if (Mode != EPathVisionEffectMode::Visible)
	{
		if (UMaterialInstanceDynamic* MID = GetOrCreateVisionMID(Mode))
		{
			ActiveBlendable = MID;
		}
		else
		{
			ActiveBlendable = ResolveVisionMaterial(Mode);
		}
	}

	if (UCameraComponent* Cam = ResolveVisionTargetCamera())
	{
		VisionBlendableCamera = Cam;
		if (ActiveBlendable)
		{
			Cam->PostProcessSettings.AddBlendable(ActiveBlendable, Intensity);
		}
	}

	const bool bNeedModifier = (Mode != EPathVisionEffectMode::Visible) || bDroneViewActive || bUseDroneCameraView;
	if (bNeedModifier)
	{
		EnsureFovModifier();
	}

	if (UPathFollowerFovCameraModifier* Mod = FovModifier.Get())
	{
		Mod->VisionMode = Mode;
		Mod->VisionIntensity = Intensity;
		Mod->ThermalPalette = ThermalPalette;
		Mod->ThermalBlendable = (Mode == EPathVisionEffectMode::Thermal) ? ActiveBlendable : nullptr;
		Mod->InfraredBlendable = (Mode == EPathVisionEffectMode::Infrared) ? ActiveBlendable : nullptr;
		Mod->UltravioletBlendable = (Mode == EPathVisionEffectMode::Ultraviolet) ? ActiveBlendable : nullptr;
	}
}

FRotator UPathFollowerComponent::ComputeLookAtRotation(AActor* Agent, AActor* Target) const
{
	if (!Agent)
	{
		return FRotator::ZeroRotator;
	}

	if (!IsValid(Target))
	{
		return Agent->GetActorRotation();
	}

	FVector Dir = Target->GetActorLocation() - Agent->GetActorLocation();
	if (OrientationMode == EPathFollowerOrientationMode::YawOnly)
	{
		Dir.Z = 0.f;
		if (Dir.IsNearlyZero())
		{
			return FlattenYawOnly(Agent->GetActorRotation());
		}
		const FRotator LookRot = Dir.Rotation();
		return FRotator(0.f, LookRot.Yaw, 0.f);
	}

	if (Dir.IsNearlyZero())
	{
		return Agent->GetActorRotation();
	}

	return Dir.Rotation();
}

void UPathFollowerComponent::StartFollow()
{
	APathSplineActor* Path = ResolvePathSpline();
	AActor* Agent = ResolveBoundAgent();
	if (!Path || !Agent)
	{
		return;
	}

	CachedAgentScale = Agent->GetActorScale3D();

	USplineComponent* Spline = Path->GetPathSpline();
	if (Spline && Spline->GetSplineLength() > KINDA_SMALL_NUMBER)
	{
		CurrentDistance = FMath::Clamp(CurrentDistance, 0.f, Spline->GetSplineLength());
	}
	else
	{
		CurrentDistance = ResolveStartDistanceAlongSpline();
	}

	ConsumedDwellIndices.Empty();
	DwellPhase = EPathDwellPhase::None;
	ActiveDwellIndex = INDEX_NONE;
	DwellPhaseTime = 0.f;
	bUseLookAtOverride = false;
	bHasSavedCamera = false;

	CurrentSpeed = 0.f;
	TravelDirection = 1.f;

	if (Spline && Spline->GetSplineLength() > KINDA_SMALL_NUMBER)
	{
		const int32 NumSplinePoints = Spline->GetNumberOfSplinePoints();
		for (int32 i = 0; i < DwellPoints.Num(); ++i)
		{
			const FPathDwellPoint& Pt = DwellPoints[i];
			if (!Pt.bEnabled || Pt.SplinePointIndex < 0 || Pt.SplinePointIndex >= NumSplinePoints)
			{
				continue;
			}

			const float PointDist = Spline->GetDistanceAlongSplineAtSplinePoint(Pt.SplinePointIndex);
			if (TravelDirection > 0.f)
			{
				if (PointDist <= CurrentDistance + 1.f)
				{
					ConsumedDwellIndices.Add(i);
				}
			}
			else
			{
				if (PointDist >= CurrentDistance - 1.f)
				{
					ConsumedDwellIndices.Add(i);
				}
			}
		}
	}

	bIsFollowing = true;
	bPaused = false;
	SetComponentTickEnabled(true);

	CaptureFlightCamera(Agent);
}

void UPathFollowerComponent::StopFollow()
{
	if (DwellPhase != EPathDwellPhase::None)
	{
		EndDwellAndResume();
	}

	bIsFollowing = false;
	bPaused = false;
	CurrentSpeed = 0.f;
	SetComponentTickEnabled(true);
}

void UPathFollowerComponent::PauseFollow()
{
	bPaused = true;
	CurrentSpeed = 0.f;
}

void UPathFollowerComponent::ResumeFollow()
{
	// Web「飞行」：待命态先 StartFollow；已在航线上暂停则直接继续
	if (!bIsFollowing)
	{
		StartFollow();
		return;
	}
	bPaused = false;
	CurrentSpeed = 0.f;
	SetComponentTickEnabled(true);
}

void UPathFollowerComponent::GoHome()
{
	StopFollow();
	CurrentDistance = ResolveStartDistanceAlongSpline();
	PlaceAgentAtConfiguredStart();
	bPaused = true;
	bIsFollowing = false;
	CurrentSpeed = 0.f;
	SetComponentTickEnabled(true);
}

bool UPathFollowerComponent::IsFollowing() const
{
	return bIsFollowing && !bPaused;
}

float UPathFollowerComponent::GetCurrentDistance() const
{
	return CurrentDistance;
}

void UPathFollowerComponent::EditorPlaceAgentOnSpline()
{
	PlaceAgentAtConfiguredStart();
}

void UPathFollowerComponent::EditorFillDwellPointsFromSpline()
{
	APathSplineActor* Path = ResolvePathSpline();
	if (!Path)
	{
		return;
	}

	USplineComponent* Spline = Path->GetPathSpline();
	if (!Spline)
	{
		return;
	}

#if WITH_EDITOR
	Modify();
	const FScopedTransaction Transaction(FText::FromString(TEXT("Fill Dwell Points From Spline")));
#endif

	const int32 NumPoints = Spline->GetNumberOfSplinePoints();
	for (int32 i = 0; i < NumPoints; ++i)
	{
		bool bExists = false;
		for (const FPathDwellPoint& Existing : DwellPoints)
		{
			if (Existing.SplinePointIndex == i)
			{
				bExists = true;
				break;
			}
		}

		if (!bExists)
		{
			FPathDwellPoint NewPt;
			NewPt.bEnabled = true;
			NewPt.SplinePointIndex = i;
			NewPt.DwellTime = 3.f;
			NewPt.LookBlendTime = 1.5f;
			NewPt.FocusBlendTime = 1.5f;
			NewPt.RestoreBlendTime = 1.5f;
			DwellPoints.Add(NewPt);
		}
	}
}

#if WITH_EDITOR
namespace
{
	bool IsRelevantPlacementProperty(FName PropName)
	{
		static const FName RelevantProps[] = {
			GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, BoundAgent),
			GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, PathSpline),
			GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, SpawnOffset),
			GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, GroundOffset),
			GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, MovementMode),
			GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, OrientationMode),
			GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, StartParamMode),
			GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, StartRatio),
			GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, StartDistance),
			GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, OrientationOffset),
			GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, CustomFacing),
			GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, AgentCameraOffset),
			GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, AgentCameraRotation),
			GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, bUseDedicatedPatrolCamera),
		};

		for (const FName& Name : RelevantProps)
		{
			if (PropName == Name)
			{
				return true;
			}
		}
		return false;
	}
}

void UPathFollowerComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	const FProperty* ChangedProperty = PropertyChangedEvent.Property;
	const FProperty* MemberProperty = PropertyChangedEvent.MemberProperty;
	if (!ChangedProperty && !MemberProperty)
	{
		return;
	}

	const FName PropName = ChangedProperty ? ChangedProperty->GetFName() : NAME_None;
	const FName MemberName = MemberProperty ? MemberProperty->GetFName() : NAME_None;

	if (IsRelevantPlacementProperty(PropName) || IsRelevantPlacementProperty(MemberName))
	{
		PlaceAgentAtConfiguredStart();
	}

	static const FName CameraPayloadProps[] = {
		GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, CameraPayload),
		GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, CameraZoomAlpha),
		GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, CustomCameraDFOV),
		GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, bSyncPayloadFovToCamera),
	};

	for (const FName& CameraProp : CameraPayloadProps)
	{
		if (PropName == CameraProp || MemberName == CameraProp)
		{
			ApplyCameraPayloadPreset();
			break;
		}
	}

	if ((PropName == GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, PatrolViewMode)
		|| MemberName == GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, PatrolViewMode)
		|| PropName == GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, BirdEyeHeightOffsetCm)
		|| MemberName == GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, BirdEyeHeightOffsetCm)
		|| PropName == GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, ChaseFollowBackCm)
		|| MemberName == GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, ChaseFollowBackCm)
		|| PropName == GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, ChaseFollowUpCm)
		|| MemberName == GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, ChaseFollowUpCm))
		&& GetWorld() && GetWorld()->IsGameWorld())
	{
		SetPatrolViewMode(PatrolViewMode);
	}

	if ((PropName == GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, bUseDroneCameraView)
		|| MemberName == GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, bUseDroneCameraView))
		&& GetWorld() && GetWorld()->IsGameWorld())
	{
		// 勾选属性：切主视角 + 同步推到 Web「视区内画面」
		SetDroneCameraView(bUseDroneCameraView, /*bStealPlayerView*/ true);
	}

	if (PropName == GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, bShowCameraFrustum)
		|| MemberName == GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, bShowCameraFrustum)
		|| PropName == GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, bUseDedicatedPatrolCamera)
		|| MemberName == GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, bUseDedicatedPatrolCamera)
		|| PropName == GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, AgentCameraOffset)
		|| MemberName == GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, AgentCameraOffset)
		|| PropName == GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, AgentCameraRotation)
		|| MemberName == GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, AgentCameraRotation))
	{
		if (bShowCameraFrustum && ResolveBoundAgent())
		{
			EnsureBoundAgentCamera();
		}
	}

	static const FName VisionProps[] = {
		GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, VisionMode),
		GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, VisionEffectIntensity),
		GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, ThermalPalette),
		GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, ThermalPostProcessMaterial),
		GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, InfraredPostProcessMaterial),
		GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, UltravioletPostProcessMaterial),
	};
	for (const FName& VisionProp : VisionProps)
	{
		if (PropName == VisionProp || MemberName == VisionProp)
		{
			ApplyVisionPostProcess();
			break;
		}
	}

	static const FName WebPreviewProps[] = {
		GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, DronePreviewExposureMode),
		GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, bDronePreviewDisablePhysicalCameraExposure),
		GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, DronePreviewExposureBias),
		GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, DronePreviewMinEV100),
		GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, DronePreviewMaxEV100),
		GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, bDronePreviewEnableLumen),
		GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, bDronePreviewEnableSkyLight),
		GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, DronePreviewWidth),
		GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, DronePreviewHeight),
	};
	for (const FName& PreviewProp : WebPreviewProps)
	{
		if (PropName == PreviewProp || MemberName == PreviewProp)
		{
			if (DronePreviewCapture)
			{
				EnsureDronePreviewCapture();
				ApplyVisionToSceneCapture();
			}
			break;
		}
	}

	if (MemberName == GET_MEMBER_NAME_CHECKED(UPathFollowerComponent, DwellPoints)
		&& PropertyChangedEvent.ChangeType == EPropertyChangeType::ArrayAdd
		&& DwellPoints.Num() > 0)
	{
		Modify();

		TSet<int32> UsedIndices;
		for (int32 i = 0; i < DwellPoints.Num() - 1; ++i)
		{
			UsedIndices.Add(DwellPoints[i].SplinePointIndex);
		}

		int32 NextIndex = 0;
		APathSplineActor* Path = ResolvePathSpline();
		USplineComponent* Spline = Path ? Path->GetPathSpline() : nullptr;
		const int32 NumSplinePoints = Spline ? Spline->GetNumberOfSplinePoints() : 0;
		const int32 MaxIndex = FMath::Max(NumSplinePoints - 1, 0);

		for (int32 Candidate = 0; Candidate <= MaxIndex; ++Candidate)
		{
			if (!UsedIndices.Contains(Candidate))
			{
				NextIndex = Candidate;
				break;
			}
			NextIndex = Candidate;
		}

		FPathDwellPoint& NewPt = DwellPoints.Last();
		NewPt.SplinePointIndex = NextIndex;
		NewPt.bEnabled = true;
		NewPt.DwellTime = 3.f;
		NewPt.LookBlendTime = 1.5f;
		NewPt.FocusBlendTime = 1.5f;
		NewPt.RestoreBlendTime = 1.5f;
	}
}
#endif
