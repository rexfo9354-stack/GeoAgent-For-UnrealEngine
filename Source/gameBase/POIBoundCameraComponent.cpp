#include "POIBoundCameraComponent.h"

#include "Camera/CameraComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/TextRenderComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Engine.h"
#include "Engine/Scene.h"
#include "CollisionQueryParams.h"

#if WITH_EDITOR
#include "Editor.h"
#include "LevelEditorViewport.h"
#endif

UPOIBoundCameraComponent::UPOIBoundCameraComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
#if WITH_EDITORONLY_DATA
	bTickInEditor = true;
#endif
	DeviceDisplayName = TEXT("Hikvision PTZ");
}

void UPOIBoundCameraComponent::BeginPlay()
{
	Super::BeginPlay();
	if (bSyncPayloadFovToCamera)
	{
		ApplyFovToOwnerCamera();
	}
}

void UPOIBoundCameraComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
#if WITH_EDITOR
	ClearPresetSpriteLabels();
	ReleaseEditorPreviewCapture();
#endif
	StopAllNudge();
	Super::EndPlay(EndPlayReason);
}



void UPOIBoundCameraComponent::TickComponent(
	float DeltaTime,
	ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

#if WITH_EDITOR
	if (bSelfCheckActive)
	{
		TickSelfCheck(DeltaTime);
	}
	else
	{
		TickNudge(DeltaTime);
		// 预览面板绑定时由面板 Tick 驱动巡航，避免双重加速
		if (!bEditorPresetMarkersVisible)
		{
			TickCruise(DeltaTime);
		}
		TickWatch(DeltaTime);
	}

	if (GetWorld() && !GetWorld()->IsGameWorld())
	{
		DrawFrustumIfNeeded();
		DrawPresetMarkersInSceneIfNeeded();
		if (EditorPreviewCapture && EditorPreviewRT)
		{
			UpdateEditorPreviewCapture();
		}
	}
#else
	TickNudge(DeltaTime);
	TickCruise(DeltaTime);
	TickWatch(DeltaTime);
#endif
}

#if WITH_EDITOR
void UPOIBoundCameraComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	const FName PropName = PropertyChangedEvent.GetPropertyName();
	if (PropName == GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, GimbalYaw)
		|| PropName == GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, GimbalPitch)
		|| PropName == GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, CameraZoomAlpha))
	{
		ClampGimbalToLimits(GimbalYaw, GimbalPitch);
		CameraZoomAlpha = FMath::Clamp(CameraZoomAlpha, 0.f, 1.f);
		MarkUserActivity();
	}

	if (bSyncPayloadFovToCamera)
	{
		ApplyFovToOwnerCamera();
	}
}
#endif

float UPOIBoundCameraComponent::GetEffectiveDFOV() const
{
	switch (CameraPayload)
	{
	case EPOIBoundCameraPayload::Custom:
		return CustomCameraDFOV;
	case EPOIBoundCameraPayload::ZenmuseH20_Wide:
		return 82.f;
	case EPOIBoundCameraPayload::ZenmuseH20T_Thermal:
		return 40.f;
	case EPOIBoundCameraPayload::Panorama_360:
		return 180.f;
	case EPOIBoundCameraPayload::ZenmuseH20_Zoom:
	case EPOIBoundCameraPayload::ZenmuseH30_Zoom:
	case EPOIBoundCameraPayload::Hikvision_RGB_Zoom:
	{
		const float Wide = 66.6f;
		const float Tele = 6.f;
		return FMath::Lerp(Wide, Tele, FMath::Clamp(CameraZoomAlpha, 0.f, 1.f));
	}
	default:
		return 66.6f;
	}
}

float UPOIBoundCameraComponent::GetZoomFactor() const
{
	const float MaxZ = FMath::Max(ZoomMaxFactor, 1.f);
	return FMath::Lerp(1.f, MaxZ, FMath::Clamp(CameraZoomAlpha, 0.f, 1.f));
}

void UPOIBoundCameraComponent::SetZoomFactor(float ZoomFactor)
{
	const float MaxZ = FMath::Max(ZoomMaxFactor, 1.f);
	const float Clamped = FMath::Clamp(ZoomFactor, 1.f, MaxZ);
	CameraZoomAlpha = (Clamped - 1.f) / FMath::Max(MaxZ - 1.f, KINDA_SMALL_NUMBER);
	CameraZoomAlpha = FMath::Clamp(CameraZoomAlpha, 0.f, 1.f);
	MarkUserActivity();
	if (bSyncPayloadFovToCamera)
	{
		ApplyFovToOwnerCamera();
	}
}

UCameraComponent* UPOIBoundCameraComponent::FindOwnerCamera() const
{
	AActor* Owner = GetOwner();
	return Owner ? Owner->FindComponentByClass<UCameraComponent>() : nullptr;
}

void UPOIBoundCameraComponent::ApplyFovToOwnerCamera()
{
	if (UCameraComponent* Cam = FindOwnerCamera())
	{
		Cam->SetFieldOfView(GetEffectiveDFOV());
	}
}

void UPOIBoundCameraComponent::ClampGimbalToLimits(float& InOutYaw, float& InOutPitch) const
{
	const float YawLo = FMath::Min(GimbalYawMin, GimbalYawMax);
	const float YawHi = FMath::Max(GimbalYawMin, GimbalYawMax);
	const float PitchLo = FMath::Min(GimbalPitchMin, GimbalPitchMax);
	const float PitchHi = FMath::Max(GimbalPitchMin, GimbalPitchMax);
	InOutYaw = FMath::Clamp(InOutYaw, YawLo, YawHi);
	InOutPitch = FMath::Clamp(InOutPitch, PitchLo, PitchHi);
}

float UPOIBoundCameraComponent::GetDrawYaw() const
{
	return bSelfCheckActive ? SelfCheckYaw : GimbalYaw;
}

float UPOIBoundCameraComponent::GetDrawPitch() const
{
	return bSelfCheckActive ? SelfCheckPitch : GimbalPitch;
}

FRotator UPOIBoundCameraComponent::GetEffectiveViewRotator() const
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return FRotator::ZeroRotator;
	}

	const FQuat OwnerQuat = Owner->GetActorQuat();
	const float YawDeg = GetDrawYaw();
	const float PitchDeg = GetDrawPitch();

	if (DeviceKind == EPOIBoundCameraDeviceKind::Dome)
	{
		// 球机左右旋转：以世界坐标 Z 轴（Up）为偏航轴；再绕水平 Right 俯仰；无滚转
		const FQuat YawWorldQ(FVector::UpVector, FMath::DegreesToRadians(YawDeg));
		const FQuat AfterYaw = YawWorldQ * OwnerQuat;

		FVector Forward = AfterYaw.GetForwardVector();
		FVector Right = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal();
		if (Right.IsNearlyZero())
		{
			Right = AfterYaw.GetRightVector();
		}

		const FQuat PitchQ(Right, FMath::DegreesToRadians(-PitchDeg));
		const FQuat WorldView = PitchQ * AfterYaw;
		Forward = WorldView.GetForwardVector();
		return FRotationMatrix::MakeFromXZ(Forward, FVector::UpVector).Rotator();
	}

	// 非球机：本地 Up/Right 合成（先水平后垂直，去滚转）
	const FQuat YawQ = FQuat(FVector::UpVector, FMath::DegreesToRadians(YawDeg));
	const FQuat PitchQ = FQuat(FVector::RightVector, FMath::DegreesToRadians(PitchDeg));
	const FQuat LocalView = PitchQ * YawQ;
	const FQuat WorldView = OwnerQuat * LocalView;

	const FVector Forward = WorldView.GetForwardVector();
	FVector UpHint = OwnerQuat.GetUpVector();
	if (FMath::Abs(FVector::DotProduct(Forward, UpHint)) > 0.995f)
	{
		UpHint = FVector::UpVector;
	}
	return FRotationMatrix::MakeFromXZ(Forward, UpHint).Rotator();
}

void UPOIBoundCameraComponent::MarkUserActivity()
{
	IdleSecondsAccum = 0.f;
}

void UPOIBoundCameraComponent::SetPanTiltNudge(float YawDir, float PitchDir)
{
	NudgeYawDir = FMath::Clamp(YawDir, -1.f, 1.f);
	NudgePitchDir = FMath::Clamp(PitchDir, -1.f, 1.f);
	if (!FMath::IsNearlyZero(NudgeYawDir) || !FMath::IsNearlyZero(NudgePitchDir))
	{
		StopCruiseOnUserInput();
		MarkUserActivity();
	}
}

void UPOIBoundCameraComponent::SetZoomNudge(float ZoomDir)
{
	NudgeZoomDir = FMath::Clamp(ZoomDir, -1.f, 1.f);
	if (!FMath::IsNearlyZero(NudgeZoomDir))
	{
		MarkUserActivity();
	}
}

void UPOIBoundCameraComponent::ApplyZoomNudgeDelta(float ZoomDir, float DeltaTime)
{
	if (FMath::IsNearlyZero(ZoomDir) || DeltaTime <= 0.f)
	{
		return;
	}

	StopCruiseOnUserInput();

	const float Speed = FMath::Max(ZoomNudgeSpeed, 0.05f);
	const float Prev = CameraZoomAlpha;
	CameraZoomAlpha = FMath::Clamp(CameraZoomAlpha + ZoomDir * Speed * DeltaTime, 0.f, 1.f);
	if (!FMath::IsNearlyEqual(Prev, CameraZoomAlpha))
	{
		MarkUserActivity();
		if (bSyncPayloadFovToCamera)
		{
			ApplyFovToOwnerCamera();
		}
	}
}

void UPOIBoundCameraComponent::StopAllNudge()
{
	NudgeYawDir = 0.f;
	NudgePitchDir = 0.f;
	NudgeZoomDir = 0.f;
}

void UPOIBoundCameraComponent::ResetToFactoryHome()
{
	StopAllNudge();
	StopEditorSelfCheck();
	ClampGimbalToLimits(FactoryHomeYaw, FactoryHomePitch);
	GimbalYaw = FactoryHomeYaw;
	GimbalPitch = FactoryHomePitch;
	if (bSyncPayloadFovToCamera)
	{
		ApplyFovToOwnerCamera();
	}
}

bool UPOIBoundCameraComponent::AimFromPreviewNdc(float NdcX, float NdcY)
{
	if (!SupportsPtzPad())
	{
		return false;
	}

	NdcX = FMath::Clamp(NdcX, -1.f, 1.f);
	NdcY = FMath::Clamp(NdcY, -1.f, 1.f);

	const float DfovDeg = FMath::Clamp(GetEffectiveDFOV(), 1.f, 170.f);
	const float HalfDiagRad = FMath::DegreesToRadians(DfovDeg * 0.5f);
	const float Aspect = 16.f / 9.f;
	const float HalfH = FMath::Atan(FMath::Tan(HalfDiagRad) * Aspect / FMath::Sqrt(1.f + Aspect * Aspect));
	const float HalfV = FMath::Atan(FMath::Tan(HalfDiagRad) / FMath::Sqrt(1.f + Aspect * Aspect));

	const float DeltaYawDeg = FMath::RadiansToDegrees(FMath::Atan(NdcX * FMath::Tan(HalfH)));
	const float DeltaPitchDeg = FMath::RadiansToDegrees(FMath::Atan(NdcY * FMath::Tan(HalfV)));

	GimbalYaw += DeltaYawDeg;
	GimbalPitch += DeltaPitchDeg;
	ClampGimbalToLimits(GimbalYaw, GimbalPitch);
	MarkUserActivity();
	if (bSyncPayloadFovToCamera)
	{
		ApplyFovToOwnerCamera();
	}
	return true;
}

void UPOIBoundCameraComponent::TickNudge(float DeltaTime)
{
	if (bSelfCheckActive || DeltaTime <= 0.f)
	{
		return;
	}

	bool bMoved = false;
	const bool bHasYaw = !FMath::IsNearlyZero(NudgeYawDir);
	const bool bHasPitch = !FMath::IsNearlyZero(NudgePitchDir);

	if (bHasYaw && bHasPitch)
	{
		// 对角键：同一帧内先水平后垂直（与视锥合成顺序一致，避免歪斜感）
		GimbalYaw += NudgeYawDir * PanTiltSpeedDeg * DeltaTime;
		ClampGimbalToLimits(GimbalYaw, GimbalPitch);
		GimbalPitch += NudgePitchDir * PanTiltSpeedDeg * DeltaTime;
		ClampGimbalToLimits(GimbalYaw, GimbalPitch);
		bMoved = true;
	}
	else if (bHasYaw || bHasPitch)
	{
		GimbalYaw += NudgeYawDir * PanTiltSpeedDeg * DeltaTime;
		GimbalPitch += NudgePitchDir * PanTiltSpeedDeg * DeltaTime;
		ClampGimbalToLimits(GimbalYaw, GimbalPitch);
		bMoved = true;
	}

	if (!FMath::IsNearlyZero(NudgeZoomDir))
	{
		CameraZoomAlpha = FMath::Clamp(CameraZoomAlpha + NudgeZoomDir * ZoomNudgeSpeed * DeltaTime, 0.f, 1.f);
		bMoved = true;
	}
	if (bMoved)
	{
		MarkUserActivity();
		if (bSyncPayloadFovToCamera)
		{
			ApplyFovToOwnerCamera();
		}
	}
}

void UPOIBoundCameraComponent::TickWatch(float DeltaTime)
{
	if (!bEnableWatch || bSelfCheckActive || bCruiseActive || DeltaTime <= 0.f)
	{
		return;
	}
	if (!FMath::IsNearlyZero(NudgeYawDir) || !FMath::IsNearlyZero(NudgePitchDir) || !FMath::IsNearlyZero(NudgeZoomDir))
	{
		IdleSecondsAccum = 0.f;
		return;
	}

	IdleSecondsAccum += DeltaTime;
	if (IdleSecondsAccum >= FMath::Max(WatchIdleSeconds, 1.f))
	{
		IdleSecondsAccum = 0.f;
		GotoPresetByIndex(WatchPresetIndex, false);
	}
}

FPOICameraPreset* UPOIBoundCameraComponent::FindOrAddPreset(int32 Index)
{
	Index = FMath::Clamp(Index, 1, FMath::Max(MaxPresetCount, 1));
	for (FPOICameraPreset& P : Presets)
	{
		if (P.Index == Index)
		{
			return &P;
		}
	}
	FPOICameraPreset& NewP = Presets.AddDefaulted_GetRef();
	NewP.Index = Index;
	NewP.DisplayName = FString::Printf(TEXT("%d"), Index);
	NewP.bValid = false;
	return &NewP;
}

const FPOICameraPreset* UPOIBoundCameraComponent::FindPreset(int32 Index) const
{
	for (const FPOICameraPreset& P : Presets)
	{
		if (P.Index == Index)
		{
			return &P;
		}
	}
	return nullptr;
}

bool UPOIBoundCameraComponent::SaveActivePreset(const FString& OptionalName)
{
	FPOICameraPreset* P = FindOrAddPreset(ActivePresetIndex);
	if (!P)
	{
		return false;
	}
	ClampGimbalToLimits(GimbalYaw, GimbalPitch);
	P->Yaw = GimbalYaw;
	P->Pitch = GimbalPitch;
	P->ZoomAlpha = FMath::Clamp(CameraZoomAlpha, 0.f, 1.f);
	P->bValid = true;
	if (bSyncPayloadFovToCamera)
	{
		ApplyFovToOwnerCamera();
	}
	if (!P->bHasWorldMarker)
	{
		FVector WorldHit = FVector::ZeroVector;
		if (TracePreviewUVToWorld(0.5f, 0.5f, WorldHit))
		{
			P->MarkerWorld = WorldHit;
			P->bHasWorldMarker = true;
			P->MarkerU = 0.5f;
			P->MarkerV = 0.5f;
		}
	}
	if (!OptionalName.IsEmpty())
	{
		P->DisplayName = OptionalName;
	}
	else if (P->DisplayName.IsEmpty())
	{
		P->DisplayName = FString::Printf(TEXT("POI-%d"), P->Index);
	}
	MarkUserActivity();
	return true;
}

bool UPOIBoundCameraComponent::GotoPresetByIndex(int32 PresetIndex, bool bInstant)
{
	const FPOICameraPreset* P = FindPreset(PresetIndex);
	if (!P || !P->bValid)
	{
		return false;
	}
	(void)bInstant;
	StopCruiseOnUserInput();
	GimbalYaw = P->Yaw;
	GimbalPitch = P->Pitch;
	CameraZoomAlpha = FMath::Clamp(P->ZoomAlpha, 0.f, 1.f);
	ClampGimbalToLimits(GimbalYaw, GimbalPitch);
	ActivePresetIndex = PresetIndex;
	MarkUserActivity();
	if (bSyncPayloadFovToCamera)
	{
		ApplyFovToOwnerCamera();
	}
	return true;
}

bool UPOIBoundCameraComponent::GotoActivePreset(bool bInstant)
{
	return GotoPresetByIndex(ActivePresetIndex, bInstant);
}

void UPOIBoundCameraComponent::StopCruiseOnUserInput()
{
	if (bCruiseActive)
	{
		StopCruise();
	}
}

void UPOIBoundCameraComponent::SetCruiseDwellSeconds(float Seconds)
{
	CruiseDwellSeconds = FMath::Clamp(Seconds, 0.5f, 120.f);
}

void UPOIBoundCameraComponent::RebuildCruisePath()
{
	CruisePathIndices.Reset();
	TArray<FPOICameraPreset> Sorted = Presets;
	Sorted.Sort([](const FPOICameraPreset& A, const FPOICameraPreset& B) { return A.Index < B.Index; });
	for (const FPOICameraPreset& P : Sorted)
	{
		if (P.bValid)
		{
			CruisePathIndices.Add(P.Index);
		}
	}
}

bool UPOIBoundCameraComponent::AdvanceCruiseToIndex(int32 PathIndex)
{
	if (!CruisePathIndices.IsValidIndex(PathIndex))
	{
		return false;
	}

	const int32 PresetIndex = CruisePathIndices[PathIndex];
	const FPOICameraPreset* P = FindPreset(PresetIndex);
	if (!P || !P->bValid)
	{
		return false;
	}

	CruisePathCursor = PathIndex;
	CruiseTargetYaw = P->Yaw;
	CruiseTargetPitch = P->Pitch;
	CruiseTargetZoomAlpha = FMath::Clamp(P->ZoomAlpha, 0.f, 1.f);
	ActivePresetIndex = PresetIndex;
	CruisePhase = EPOIBoundCameraCruisePhase::Moving;
	CruiseDwellTimer = 0.f;
	return true;
}

bool UPOIBoundCameraComponent::StartCruise()
{
	if (!SupportsPtzPad())
	{
		return false;
	}

	StopAllNudge();
	StopEditorSelfCheck();
	RebuildCruisePath();
	if (CruisePathIndices.Num() < 1)
	{
		return false;
	}

	int32 StartPathIdx = 0;
	for (int32 i = 0; i < CruisePathIndices.Num(); ++i)
	{
		if (CruisePathIndices[i] == ActivePresetIndex)
		{
			StartPathIdx = i;
			break;
		}
	}

	bCruiseActive = true;
	if (!AdvanceCruiseToIndex(StartPathIdx))
	{
		StopCruise();
		return false;
	}
	return true;
}

void UPOIBoundCameraComponent::StopCruise()
{
	bCruiseActive = false;
	CruisePhase = EPOIBoundCameraCruisePhase::None;
	CruiseDwellTimer = 0.f;
	CruisePathCursor = 0;
}

FString UPOIBoundCameraComponent::GetCruiseStatusText() const
{
	if (!bCruiseActive || CruisePathIndices.Num() == 0)
	{
		return FString::Printf(TEXT("\u5de1\u822a\u505c\u6b62 \u00b7 \u505c\u7559 %.1fs"), CruiseDwellSeconds);
	}

	const int32 PresetIndex = CruisePathIndices.IsValidIndex(CruisePathCursor)
		? CruisePathIndices[CruisePathCursor]
		: 0;
	const TCHAR* PhaseName = (CruisePhase == EPOIBoundCameraCruisePhase::Dwelling)
		? TEXT("\u505c\u7559")
		: TEXT("\u8f6c\u5411");
	const float Remain = (CruisePhase == EPOIBoundCameraCruisePhase::Dwelling)
		? FMath::Max(CruiseDwellSeconds - CruiseDwellTimer, 0.f)
		: 0.f;

	if (CruisePhase == EPOIBoundCameraCruisePhase::Dwelling)
	{
		return FString::Printf(
			TEXT("\u5de1\u822a\u4e2d %s POI-%d  (%d/%d)  \u5269\u4f59 %.1fs"),
			PhaseName,
			PresetIndex,
			CruisePathCursor + 1,
			CruisePathIndices.Num(),
			Remain);
	}

	return FString::Printf(
		TEXT("\u5de1\u822a\u4e2d %s POI-%d  (%d/%d)"),
		PhaseName,
		PresetIndex,
		CruisePathCursor + 1,
		CruisePathIndices.Num());
}

void UPOIBoundCameraComponent::TickCruise(float DeltaTime)
{
	if (!bCruiseActive || bSelfCheckActive || DeltaTime <= 0.f)
	{
		return;
	}

	if (CruisePathIndices.Num() == 0)
	{
		RebuildCruisePath();
		if (CruisePathIndices.Num() == 0)
		{
			StopCruise();
			return;
		}
	}

	if (CruisePhase == EPOIBoundCameraCruisePhase::Moving)
	{
		const float Speed = FMath::Max(CruiseMoveSpeedDeg, 1.f);
		GimbalYaw = FMath::FInterpConstantTo(GimbalYaw, CruiseTargetYaw, DeltaTime, Speed);
		GimbalPitch = FMath::FInterpConstantTo(GimbalPitch, CruiseTargetPitch, DeltaTime, Speed);
		ClampGimbalToLimits(GimbalYaw, GimbalPitch);

		const float ZoomSpeed = FMath::Max(ZoomNudgeSpeed, 0.05f);
		CameraZoomAlpha = FMath::FInterpConstantTo(CameraZoomAlpha, CruiseTargetZoomAlpha, DeltaTime, ZoomSpeed);
		CameraZoomAlpha = FMath::Clamp(CameraZoomAlpha, 0.f, 1.f);

		if (bSyncPayloadFovToCamera)
		{
			ApplyFovToOwnerCamera();
		}

		const bool bYawDone = FMath::IsNearlyEqual(GimbalYaw, CruiseTargetYaw, 0.15f);
		const bool bPitchDone = FMath::IsNearlyEqual(GimbalPitch, CruiseTargetPitch, 0.15f);
		const bool bZoomDone = FMath::IsNearlyEqual(CameraZoomAlpha, CruiseTargetZoomAlpha, 0.01f);
		if (bYawDone && bPitchDone && bZoomDone)
		{
			GimbalYaw = CruiseTargetYaw;
			GimbalPitch = CruiseTargetPitch;
			CameraZoomAlpha = CruiseTargetZoomAlpha;
			ClampGimbalToLimits(GimbalYaw, GimbalPitch);
			CruisePhase = EPOIBoundCameraCruisePhase::Dwelling;
			CruiseDwellTimer = 0.f;
		}
		return;
	}

	if (CruisePhase == EPOIBoundCameraCruisePhase::Dwelling)
	{
		CruiseDwellTimer += DeltaTime;
		const float Dwell = FMath::Clamp(CruiseDwellSeconds, 0.5f, 120.f);
		if (CruiseDwellTimer < Dwell)
		{
			return;
		}

		const int32 Next = CruisePathCursor + 1;
		if (Next < CruisePathIndices.Num())
		{
			AdvanceCruiseToIndex(Next);
			return;
		}

		if (bCruiseLoop)
		{
			AdvanceCruiseToIndex(0);
			return;
		}

		StopCruise();
	}
}

bool UPOIBoundCameraComponent::DeleteActivePreset()
{
	for (int32 i = 0; i < Presets.Num(); ++i)
	{
		if (Presets[i].Index == ActivePresetIndex)
		{
			Presets.RemoveAt(i);
			MarkUserActivity();
			return true;
		}
	}
	return false;
}

int32 UPOIBoundCameraComponent::AddPresetIndex()
{
	int32 MaxIdx = 0;
	for (const FPOICameraPreset& P : Presets)
	{
		MaxIdx = FMath::Max(MaxIdx, P.Index);
	}
	const int32 NewIdx = FMath::Clamp(MaxIdx + 1, 1, FMath::Max(MaxPresetCount, 1));
	FPOICameraPreset* P = FindOrAddPreset(NewIdx);
	ActivePresetIndex = NewIdx;
	MarkUserActivity();
	return P ? P->Index : NewIdx;
}

bool UPOIBoundCameraComponent::SetPendingPreviewClick(float U01, float V01)
{
	if (!SupportsPtzPad())
	{
		return false;
	}

	U01 = FMath::Clamp(U01, 0.f, 1.f);
	V01 = FMath::Clamp(V01, 0.f, 1.f);

	FVector WorldHit = FVector::ZeroVector;
	if (!TracePreviewUVToWorld(U01, V01, WorldHit))
	{
		return false;
	}

	PendingMarkerU = U01;
	PendingMarkerV = V01;
	PendingMarkerWorld = WorldHit;
	bPendingPreviewMarker = true;

	StopCruiseOnUserInput();

	// Rotate gimbal/frustum so the clicked point moves to preview center
	const float NdcX = U01 * 2.f - 1.f;
	const float NdcY = 1.f - V01 * 2.f;
	AimFromPreviewNdc(NdcX, NdcY);

	MarkUserActivity();
	return true;
}

void UPOIBoundCameraComponent::ClearPendingPreviewClick()
{
	bPendingPreviewMarker = false;
	PendingMarkerU = 0.5f;
	PendingMarkerV = 0.5f;
	PendingMarkerWorld = FVector::ZeroVector;
}

bool UPOIBoundCameraComponent::GetPendingPreviewClick(float& OutU01, float& OutV01, FVector& OutWorld) const
{
	if (!bPendingPreviewMarker)
	{
		return false;
	}
	OutU01 = PendingMarkerU;
	OutV01 = PendingMarkerV;
	OutWorld = PendingMarkerWorld;
	return true;
}

bool UPOIBoundCameraComponent::SavePresetFromUI(const FString& OptionalName)
{
	if (bPendingPreviewMarker)
	{
		const int32 NewIdx = AddPresetIndex();
		FPOICameraPreset* P = FindOrAddPreset(NewIdx);
		if (!P)
		{
			return false;
		}

		P->MarkerU = PendingMarkerU;
		P->MarkerV = PendingMarkerV;
		P->MarkerWorld = PendingMarkerWorld;
		P->bHasWorldMarker = true;
		const FString Name = OptionalName.IsEmpty()
			? FString::Printf(TEXT("POI-%d"), NewIdx)
			: OptionalName;
		P->DisplayName = Name;
		ClearPendingPreviewClick();
		return SaveActivePreset(Name);
	}

	return SaveActivePreset(OptionalName);
}

#if WITH_EDITOR
void UPOIBoundCameraComponent::SetEditorPresetMarkersVisible(bool bVisible)
{
	bEditorPresetMarkersVisible = bVisible;
	if (!bVisible)
	{
		ClearPresetSpriteLabels();
	}
}
#endif

FVector UPOIBoundCameraComponent::GetEditorViewLocation() const
{
#if WITH_EDITOR
	if (GCurrentLevelEditingViewportClient)
	{
		return GCurrentLevelEditingViewportClient->GetViewLocation();
	}
#endif
	if (AActor* Owner = GetOwner())
	{
		return Owner->GetActorLocation();
	}
	return FVector::ZeroVector;
}

float UPOIBoundCameraComponent::GetPresetLabelWorldSize(const FVector& At) const
{
	// Same formula as AMeasureToolActor::GetViewScale * 0.55
	const float Dist = FVector::Dist(GetEditorViewLocation(), At);
	const float ViewScale = FMath::Clamp(Dist * 0.022f, 30.f, 600.f);
	return FMath::Clamp(ViewScale * 0.55f, 40.f, 220.f);
}

void UPOIBoundCameraComponent::ClearPresetSpriteLabels()
{
#if WITH_EDITOR
	for (UTextRenderComponent* Label : PresetSpriteLabels)
	{
		if (IsValid(Label))
		{
			Label->DestroyComponent();
		}
	}
	PresetSpriteLabels.Reset();
#endif
}

void UPOIBoundCameraComponent::SyncPresetSpriteLabels()
{
#if WITH_EDITOR
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		ClearPresetSpriteLabels();
		return;
	}

	struct FLabelSpec
	{
		FVector WorldPos;
		FString Text;
		FColor Color;
	};
	TArray<FLabelSpec> Specs;

	const float MaxZ = FMath::Max(ZoomMaxFactor, 1.f);
	for (const FPOICameraPreset& P : Presets)
	{
		if (!P.bValid || !P.bHasWorldMarker)
		{
			continue;
		}
		const bool bActive = (P.Index == ActivePresetIndex);
		const float ZoomF = FMath::Lerp(1.f, MaxZ, FMath::Clamp(P.ZoomAlpha, 0.f, 1.f));
		const FString BaseName = P.DisplayName.IsEmpty()
			? FString::Printf(TEXT("POI-%d"), P.Index)
			: P.DisplayName;
		FLabelSpec Spec;
		Spec.WorldPos = P.MarkerWorld;
		Spec.Text = FString::Printf(TEXT("%s  x%.1f"), *BaseName, ZoomF);
		// Match measure tool palette: cyan saved / yellow active-ish
		Spec.Color = bActive ? FColor(255, 220, 40) : FColor(0, 255, 255);
		Specs.Add(Spec);
	}

	if (bPendingPreviewMarker)
	{
		FLabelSpec Spec;
		Spec.WorldPos = PendingMarkerWorld;
		Spec.Text = TEXT("\u5f85\u4fdd\u5b58");
		Spec.Color = FColor(255, 220, 40); // PendingColor same as measure
		Specs.Add(Spec);
	}

	while (PresetSpriteLabels.Num() < Specs.Num())
	{
		UTextRenderComponent* Label = NewObject<UTextRenderComponent>(Owner);
		if (!Label)
		{
			break;
		}
		// Same setup as AMeasureToolActor::SpawnWorldLabel
		Label->SetupAttachment(Owner->GetRootComponent());
		Owner->AddInstanceComponent(Label);
		Label->RegisterComponent();
		Label->SetHorizontalAlignment(EHTA_Center);
		Label->SetVerticalAlignment(EVRTA_TextCenter);
		Label->SetWorldSize(120.f);
		Label->SetAbsolute(true, true, true);
		Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Label->SetHiddenInGame(false);
		Label->SetVisibility(true);
		PresetSpriteLabels.Add(Label);
	}

	const FVector Cam = GetEditorViewLocation();
	for (int32 i = 0; i < PresetSpriteLabels.Num(); ++i)
	{
		UTextRenderComponent* Label = PresetSpriteLabels[i].Get();
		if (!IsValid(Label))
		{
			continue;
		}

		if (i >= Specs.Num())
		{
			Label->SetVisibility(false);
			continue;
		}

		const FLabelSpec& Spec = Specs[i];
		const FVector Loc = Spec.WorldPos + FVector(0.f, 0.f, 80.f);
		Label->SetVisibility(true);
		Label->SetText(FText::FromString(Spec.Text));
		Label->SetTextRenderColor(Spec.Color);
		Label->SetWorldLocation(Loc);
		Label->SetWorldSize(GetPresetLabelWorldSize(Spec.WorldPos));

		// Same FaceCamera as measure tool (yaw toward camera, keep upright)
		FVector ToCam = Cam - Loc;
		if (!ToCam.IsNearlyZero())
		{
			FVector Flat = ToCam;
			Flat.Z = 0.f;
			const FVector Forward = (Flat.SizeSquared() > 1.f) ? Flat.GetSafeNormal() : ToCam.GetSafeNormal();
			Label->SetWorldRotation(Forward.Rotation());
		}
	}

	if (PresetSpriteLabels.Num() > Specs.Num() + 4)
	{
		for (int32 i = PresetSpriteLabels.Num() - 1; i >= Specs.Num(); --i)
		{
			if (UTextRenderComponent* Label = PresetSpriteLabels[i].Get())
			{
				if (IsValid(Label))
				{
					Label->DestroyComponent();
				}
			}
			PresetSpriteLabels.RemoveAt(i);
		}
	}
#endif
}

bool UPOIBoundCameraComponent::TracePreviewUVToWorld(float U01, float V01, FVector& OutWorld) const
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		return false;
	}

	U01 = FMath::Clamp(U01, 0.f, 1.f);
	V01 = FMath::Clamp(V01, 0.f, 1.f);
	const float NdcX = U01 * 2.f - 1.f;
	const float NdcY = 1.f - V01 * 2.f;

	// Match editor SceneCapture FOV (horizontal) used by preview RT.
	const float DfovDeg = FMath::Clamp(GetEffectiveDFOV(), 1.f, 170.f);
	const float HalfDiagRad = FMath::DegreesToRadians(DfovDeg * 0.5f);
	const float Aspect = 16.f / 9.f;
	const float HalfH = FMath::Atan(FMath::Tan(HalfDiagRad) * Aspect / FMath::Sqrt(1.f + Aspect * Aspect));
	const float HalfV = FMath::Atan(FMath::Tan(HalfH) / Aspect);

	const FRotator ViewRot = GetEffectiveViewRotator();
	const FVector Forward = ViewRot.Vector();
	const FVector Right = FRotationMatrix(ViewRot).GetScaledAxis(EAxis::Y);
	const FVector Up = FRotationMatrix(ViewRot).GetScaledAxis(EAxis::Z);

	FVector Origin = Owner->GetActorLocation();
	if (const UCameraComponent* Cam = FindOwnerCamera())
	{
		Origin = Cam->GetComponentLocation();
	}

	const FVector Dir = (Forward + Right * (FMath::Tan(HalfH) * NdcX) + Up * (FMath::Tan(HalfV) * NdcY)).GetSafeNormal();
	if (Dir.IsNearlyZero())
	{
		return false;
	}

	const float NearSkip = FMath::Max(CameraFrustumNearDistance, 50.f);
	const float MinAcceptDist = FMath::Max(NearSkip + 50.f, 150.f);
	const float TraceDist = FMath::Max(CameraFrustumLength, 5000.f) * 8.f;
	const FVector TraceStart = Origin + Dir * NearSkip;
	const FVector TraceEnd = Origin + Dir * TraceDist;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(POIPresetPreviewTrace), true);
	Params.bReturnPhysicalMaterial = false;
	Params.AddIgnoredActor(Owner);
	if (AActor* AttachParent = Owner->GetAttachParentActor())
	{
		Params.AddIgnoredActor(AttachParent);
	}
	TArray<AActor*> Attached;
	Owner->GetAttachedActors(Attached, true, true);
	for (AActor* Child : Attached)
	{
		if (Child)
		{
			Params.AddIgnoredActor(Child);
		}
	}

	auto PickHit = [&](ECollisionChannel Channel) -> bool
	{
		TArray<FHitResult> Hits;
		if (!World->LineTraceMultiByChannel(Hits, TraceStart, TraceEnd, Channel, Params))
		{
			return false;
		}
		for (const FHitResult& Hit : Hits)
		{
			if (!Hit.bBlockingHit)
			{
				continue;
			}
			const float Dist = FVector::Distance(Origin, Hit.ImpactPoint);
			if (Dist < MinAcceptDist)
			{
				continue; // skip self/near clutter — was causing marker at frustum apex
			}
			OutWorld = Hit.ImpactPoint;
			return true;
		}
		return false;
	};

	if (PickHit(ECC_Visibility) || PickHit(ECC_WorldStatic) || PickHit(ECC_Camera))
	{
		return true;
	}

	// No solid hit: place on ray at frustum far distance (never at camera origin).
	OutWorld = Origin + Dir * FMath::Max(CameraFrustumLength, 1000.f);
	return true;
}

void UPOIBoundCameraComponent::DrawPresetMarkersInSceneIfNeeded()
{
#if WITH_EDITOR
	if (!SupportsPtzPad())
	{
		ClearPresetSpriteLabels();
		return;
	}

	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!World || !Owner || World->IsGameWorld())
	{
		ClearPresetSpriteLabels();
		return;
	}

	const bool bOwnerSelected = Owner->IsSelected();
	if (!bEditorPresetMarkersVisible && !bOwnerSelected)
	{
		ClearPresetSpriteLabels();
		return;
	}

	SyncPresetSpriteLabels();

	for (const FPOICameraPreset& P : Presets)
	{
		if (!P.bValid || !P.bHasWorldMarker)
		{
			continue;
		}
		const bool bActive = (P.Index == ActivePresetIndex);
		const FColor BallColor = bActive ? FColor(255, 48, 48) : FColor(230, 60, 60);
		const float Radius = bActive ? 14.f : 10.f;
		DrawDebugPoint(World, P.MarkerWorld, Radius * 1.6f, BallColor, false, 0.f, SDPG_Foreground);
		DrawDebugSphere(World, P.MarkerWorld, Radius, 8, BallColor, false, 0.f, SDPG_Foreground, 1.25f);
	}

	if (bPendingPreviewMarker)
	{
		DrawDebugPoint(World, PendingMarkerWorld, 18.f, FColor(255, 200, 40), false, 0.f, SDPG_Foreground);
		DrawDebugSphere(World, PendingMarkerWorld, 12.f, 8, FColor(255, 200, 40), false, 0.f, SDPG_Foreground, 1.25f);
	}
#endif
}

bool UPOIBoundCameraComponent::ProjectWorldToPreviewNdc(const FVector& WorldPos, float& OutNdcX, float& OutNdcY) const
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return false;
	}

	FVector Origin = Owner->GetActorLocation();
	if (const UCameraComponent* Cam = FindOwnerCamera())
	{
		Origin = Cam->GetComponentLocation();
	}

	const FRotator ViewRot = GetEffectiveViewRotator();
	const FVector Forward = ViewRot.Vector();
	const FVector Right = FRotationMatrix(ViewRot).GetScaledAxis(EAxis::Y);
	const FVector Up = FRotationMatrix(ViewRot).GetScaledAxis(EAxis::Z);

	const FVector To = WorldPos - Origin;
	const float Depth = FVector::DotProduct(To, Forward);
	if (Depth < 20.f)
	{
		return false;
	}

	const float DfovDeg = FMath::Clamp(GetEffectiveDFOV(), 1.f, 170.f);
	const float HalfDiagRad = FMath::DegreesToRadians(DfovDeg * 0.5f);
	const float Aspect = 16.f / 9.f;
	const float HalfH = FMath::Atan(FMath::Tan(HalfDiagRad) * Aspect / FMath::Sqrt(1.f + Aspect * Aspect));
	const float HalfV = FMath::Atan(FMath::Tan(HalfH) / Aspect);
	const float TanH = FMath::Max(FMath::Tan(HalfH), KINDA_SMALL_NUMBER);
	const float TanV = FMath::Max(FMath::Tan(HalfV), KINDA_SMALL_NUMBER);

	OutNdcX = FVector::DotProduct(To, Right) / (Depth * TanH);
	OutNdcY = FVector::DotProduct(To, Up) / (Depth * TanV);
	return true;
}

bool UPOIBoundCameraComponent::ProjectPresetToPreviewNdc(int32 PresetIndex, float& OutNdcX, float& OutNdcY) const
{
	const FPOICameraPreset* P = FindPreset(PresetIndex);
	if (!P || !P->bValid)
	{
		return false;
	}

	if (P->bHasWorldMarker)
	{
		return ProjectWorldToPreviewNdc(P->MarkerWorld, OutNdcX, OutNdcY);
	}

	const float DfovDeg = FMath::Clamp(GetEffectiveDFOV(), 1.f, 170.f);
	const float HalfDiagRad = FMath::DegreesToRadians(DfovDeg * 0.5f);
	const float Aspect = 16.f / 9.f;
	const float HalfH = FMath::Atan(FMath::Tan(HalfDiagRad) * Aspect / FMath::Sqrt(1.f + Aspect * Aspect));
	const float HalfV = FMath::Atan(FMath::Tan(HalfH) / Aspect);
	const float TanH = FMath::Max(FMath::Tan(HalfH), KINDA_SMALL_NUMBER);
	const float TanV = FMath::Max(FMath::Tan(HalfV), KINDA_SMALL_NUMBER);

	const float RelYawDeg = P->Yaw - GimbalYaw;
	const float RelPitchDeg = P->Pitch - GimbalPitch;
	OutNdcX = FMath::Tan(FMath::DegreesToRadians(RelYawDeg)) / TanH;
	OutNdcY = FMath::Tan(FMath::DegreesToRadians(RelPitchDeg)) / TanV;
	return true;
}

TArray<FString> UPOIBoundCameraComponent::GetPresetOptionLabels() const
{
	TArray<FString> Out;
	TArray<FPOICameraPreset> Sorted = Presets;
	Sorted.Sort([](const FPOICameraPreset& A, const FPOICameraPreset& B) { return A.Index < B.Index; });
	const float MaxZ = FMath::Max(ZoomMaxFactor, 1.f);
	for (const FPOICameraPreset& P : Sorted)
	{
		if (P.bValid)
		{
			const float Zf = FMath::Lerp(1.f, MaxZ, FMath::Clamp(P.ZoomAlpha, 0.f, 1.f));
			const FString Name = P.DisplayName.IsEmpty()
				? FString::Printf(TEXT("POI-%d"), P.Index)
				: P.DisplayName;
			Out.Add(FString::Printf(TEXT("%d - %s  x%.1f"), P.Index, *Name, Zf));
		}
		else
		{
			Out.Add(FString::Printf(TEXT("%d - (\u672a\u4fdd\u5b58)"), P.Index));
		}
	}
	if (Out.Num() == 0)
	{
		Out.Add(TEXT("1 - (\u7a7a)"));
	}
	return Out;
}

void UPOIBoundCameraComponent::StartEditorSelfCheck()
{
#if WITH_EDITOR
	if (bSelfCheckActive)
	{
		return;
	}
	StopAllNudge();
	StopCruise();
	ClampGimbalToLimits(FactoryHomeYaw, FactoryHomePitch);
	ClampGimbalToLimits(GimbalYaw, GimbalPitch);
	SelfCheckYaw = GimbalYaw;
	SelfCheckPitch = GimbalPitch;
	bSelfCheckActive = true;
	SelfCheckPhase = EPOIBoundCameraSelfCheckPhase::YawToMax;
	bShowCameraFrustum = true;
#endif
}

void UPOIBoundCameraComponent::StopEditorSelfCheck()
{
#if WITH_EDITOR
	FinishSelfCheckAtFactoryHome();
#endif
}

void UPOIBoundCameraComponent::FinishSelfCheckAtFactoryHome()
{
	ClampGimbalToLimits(FactoryHomeYaw, FactoryHomePitch);
	GimbalYaw = FactoryHomeYaw;
	GimbalPitch = FactoryHomePitch;
	SelfCheckYaw = FactoryHomeYaw;
	SelfCheckPitch = FactoryHomePitch;
	bSelfCheckActive = false;
	SelfCheckPhase = EPOIBoundCameraSelfCheckPhase::None;
}

void UPOIBoundCameraComponent::TickSelfCheck(float DeltaTime)
{
#if WITH_EDITOR
	if (!bSelfCheckActive || DeltaTime <= 0.f)
	{
		return;
	}

	const float YawLo = FMath::Min(GimbalYawMin, GimbalYawMax);
	const float YawHi = FMath::Max(GimbalYawMin, GimbalYawMax);
	const float PitchLo = FMath::Min(GimbalPitchMin, GimbalPitchMax);
	const float PitchHi = FMath::Max(GimbalPitchMin, GimbalPitchMax);
	const float YawSpeed = FMath::Max(SelfCheckYawSpeedDeg, 1.f);
	const float PitchSpeed = FMath::Max(SelfCheckPitchSpeedDeg, 1.f);
	const float ArriveEps = 0.05f;

	auto MoveAxis = [](float& Value, float Target, float Speed, float Dt) -> bool
	{
		Value = FMath::FInterpConstantTo(Value, Target, Dt, Speed);
		return FMath::IsNearlyEqual(Value, Target, ArriveEps);
	};

	switch (SelfCheckPhase)
	{
	case EPOIBoundCameraSelfCheckPhase::YawToMax:
		if (MoveAxis(SelfCheckYaw, YawHi, YawSpeed, DeltaTime))
		{
			SelfCheckPhase = EPOIBoundCameraSelfCheckPhase::YawToMin;
		}
		break;
	case EPOIBoundCameraSelfCheckPhase::YawToMin:
		if (MoveAxis(SelfCheckYaw, YawLo, YawSpeed, DeltaTime))
		{
			SelfCheckPhase = EPOIBoundCameraSelfCheckPhase::YawToFactory;
		}
		break;
	case EPOIBoundCameraSelfCheckPhase::YawToFactory:
		if (MoveAxis(SelfCheckYaw, FactoryHomeYaw, YawSpeed, DeltaTime))
		{
			SelfCheckPhase = EPOIBoundCameraSelfCheckPhase::PitchToMax;
		}
		break;
	case EPOIBoundCameraSelfCheckPhase::PitchToMax:
		if (MoveAxis(SelfCheckPitch, PitchHi, PitchSpeed, DeltaTime))
		{
			SelfCheckPhase = EPOIBoundCameraSelfCheckPhase::PitchToMin;
		}
		break;
	case EPOIBoundCameraSelfCheckPhase::PitchToMin:
		if (MoveAxis(SelfCheckPitch, PitchLo, PitchSpeed, DeltaTime))
		{
			SelfCheckPhase = EPOIBoundCameraSelfCheckPhase::ReturnHome;
		}
		break;
	case EPOIBoundCameraSelfCheckPhase::ReturnHome:
	{
		const bool bYawDone = MoveAxis(SelfCheckYaw, FactoryHomeYaw, YawSpeed, DeltaTime);
		const bool bPitchDone = MoveAxis(SelfCheckPitch, FactoryHomePitch, PitchSpeed, DeltaTime);
		if (bYawDone && bPitchDone)
		{
			FinishSelfCheckAtFactoryHome();
		}
		break;
	}
	default:
		FinishSelfCheckAtFactoryHome();
		break;
	}
#else
	(void)DeltaTime;
#endif
}

#if WITH_EDITOR
void UPOIBoundCameraComponent::ApplyEditorPreviewCaptureSettings()
{
	if (!EditorPreviewCapture)
	{
		return;
	}

	EditorPreviewCapture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	EditorPreviewCapture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_RenderScenePrimitives;
	EditorPreviewCapture->bCaptureEveryFrame = false;
	EditorPreviewCapture->bCaptureOnMovement = false;
	EditorPreviewCapture->bAlwaysPersistRenderingState = true;
	EditorPreviewCapture->bUseCustomProjectionMatrix = false;
	EditorPreviewCapture->PostProcessBlendWeight = 1.f;

	// Match main-scene lighting (same approach as PathFollower / PlanViewCapture)
	FEngineShowFlags& SF = EditorPreviewCapture->ShowFlags;
	SF.SetTemporalAA(false);
	SF.SetMotionBlur(false);
	SF.SetAntiAliasing(true);
	SF.SetLighting(true);
	SF.SetPostProcessing(true);
	SF.SetEyeAdaptation(true);
	SF.SetAtmosphere(true);
	SF.SetFog(true);
	SF.SetVolumetricFog(true);
	SF.SetBloom(true);
	SF.SetSkyLighting(true);
	SF.SetGlobalIllumination(true);
	SF.SetLumenGlobalIllumination(true);
	SF.SetDynamicShadows(true);
	SF.SetContactShadows(true);
	SF.SetAmbientOcclusion(true);
	SF.SetScreenSpaceReflections(true);
	SF.SetDepthOfField(false);
	SF.SetGameplayDebug(false);
	SF.SetVisualizeBuffer(false);
	SF.SetWireframe(false);
	SF.SetCameraFrustums(false);
	SF.SetCollision(false);

	FPostProcessSettings& PPS = EditorPreviewCapture->PostProcessSettings;
	float MainBias = 0.f;
	bool bCopiedMain = false;

	if (UCameraComponent* OwnerCam = FindOwnerCamera())
	{
		PPS = OwnerCam->PostProcessSettings;
		if (OwnerCam->PostProcessSettings.bOverride_AutoExposureBias)
		{
			MainBias = OwnerCam->PostProcessSettings.AutoExposureBias;
		}
		bCopiedMain = true;
	}
	else if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			if (AActor* VT = PC->GetViewTarget())
			{
				if (UCameraComponent* ViewCam = VT->FindComponentByClass<UCameraComponent>())
				{
					PPS = ViewCam->PostProcessSettings;
					if (ViewCam->PostProcessSettings.bOverride_AutoExposureBias)
					{
						MainBias = ViewCam->PostProcessSettings.AutoExposureBias;
					}
					bCopiedMain = true;
				}
			}
		}
	}

	if (!bCopiedMain)
	{
		PPS = FPostProcessSettings();
	}

	// UE5 SceneCapture often locks dark with physical-camera exposure
	PPS.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	PPS.AutoExposureApplyPhysicalCameraExposure = false;
	PPS.bOverride_AutoExposureMethod = true;
	PPS.AutoExposureMethod = AEM_Histogram;
	PPS.bOverride_AutoExposureBias = true;
	PPS.AutoExposureBias = MainBias;
	PPS.bOverride_AutoExposureSpeedUp = true;
	PPS.AutoExposureSpeedUp = 20.f;
	PPS.bOverride_AutoExposureSpeedDown = true;
	PPS.AutoExposureSpeedDown = 20.f;
}

void UPOIBoundCameraComponent::EnsureEditorPreviewCapture()
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	if (!EditorPreviewRT)
	{
		EditorPreviewRT = NewObject<UTextureRenderTarget2D>(this);
		EditorPreviewRT->RenderTargetFormat = RTF_RGBA8;
		EditorPreviewRT->ClearColor = FLinearColor::Black;
		EditorPreviewRT->bAutoGenerateMips = false;
		EditorPreviewRT->InitAutoFormat(960, 540);
		EditorPreviewRT->UpdateResourceImmediate(true);
	}

	if (!EditorPreviewCapture)
	{
		EditorPreviewCapture = NewObject<USceneCaptureComponent2D>(Owner, TEXT("POIBoundCameraEditorPreview"));
		EditorPreviewCapture->SetupAttachment(Owner->GetRootComponent());
		Owner->AddInstanceComponent(EditorPreviewCapture);
		EditorPreviewCapture->RegisterComponent();
		EditorPreviewCapture->TextureTarget = EditorPreviewRT;
	}

	ApplyEditorPreviewCaptureSettings();
}

void UPOIBoundCameraComponent::ReleaseEditorPreviewCapture()
{
	ClearPresetSpriteLabels();
	if (EditorPreviewCapture)
	{
		EditorPreviewCapture->DestroyComponent();
		EditorPreviewCapture = nullptr;
	}
	EditorPreviewRT = nullptr;
}

void UPOIBoundCameraComponent::UpdateEditorPreviewCapture()
{
	EnsureEditorPreviewCapture();
	if (!EditorPreviewCapture || !EditorPreviewRT)
	{
		return;
	}

	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	const FRotator ViewRot = GetEffectiveViewRotator();
	EditorPreviewCapture->SetWorldLocationAndRotation(Owner->GetActorLocation(), ViewRot);

	// SceneCapture FOVAngle is horizontal; payload stores diagonal DFOV
	const float Aspect = 16.f / 9.f;
	const float DfovDeg = FMath::Clamp(GetEffectiveDFOV(), 1.f, 170.f);
	const float HalfDiag = FMath::DegreesToRadians(DfovDeg * 0.5f);
	const float HalfH = FMath::Atan(FMath::Tan(HalfDiag) * Aspect / FMath::Sqrt(1.f + Aspect * Aspect));
	EditorPreviewCapture->FOVAngle = FMath::RadiansToDegrees(HalfH) * 2.f;

	EditorPreviewCapture->TextureTarget = EditorPreviewRT;
	ApplyEditorPreviewCaptureSettings();
	EditorPreviewCapture->CaptureScene();
}
#endif

namespace POIBoundCameraFrustumDraw
{

struct FFrustumCorners
{
	FVector Origin = FVector::ZeroVector;
	FVector Forward = FVector::ForwardVector;
	FVector Right = FVector::RightVector;
	FVector Up = FVector::UpVector;
	float HalfH = 0.f;
	float HalfV = 0.f;
	float NearD = 1.f;
	float FarD = 100.f;
	FVector N00 = FVector::ZeroVector;
	FVector N10 = FVector::ZeroVector;
	FVector N11 = FVector::ZeroVector;
	FVector N01 = FVector::ZeroVector;
	FVector F00 = FVector::ZeroVector;
	FVector F10 = FVector::ZeroVector;
	FVector F11 = FVector::ZeroVector;
	FVector F01 = FVector::ZeroVector;
};

static FVector MakeCorner(const FFrustumCorners& G, float Dist, float SX, float SY)
{
	const float H = Dist * FMath::Tan(G.HalfH);
	const float V = Dist * FMath::Tan(G.HalfV);
	return G.Origin + G.Forward * Dist + G.Right * (H * SX) + G.Up * (V * SY);
}

static bool BuildCornersFromComponent(const UPOIBoundCameraComponent* Comp, FFrustumCorners& Out)
{
	if (!Comp || !Comp->bShowCameraFrustum)
	{
		return false;
	}
	AActor* Owner = Comp->GetOwner();
	UWorld* World = Comp->GetWorld();
	if (!Owner || !World)
	{
		return false;
	}

	Out.Origin = Owner->GetActorLocation();
	const FRotator Rot = Comp->GetEffectiveViewRotator();

	const float DfovDeg = FMath::Clamp(Comp->GetEffectiveDFOV(), 1.f, 170.f);
	const float HalfDiagRad = FMath::DegreesToRadians(DfovDeg * 0.5f);
	const float Aspect = 16.f / 9.f;
	Out.HalfH = FMath::Atan(FMath::Tan(HalfDiagRad) * Aspect / FMath::Sqrt(1.f + Aspect * Aspect));
	Out.HalfV = FMath::Atan(FMath::Tan(HalfDiagRad) / FMath::Sqrt(1.f + Aspect * Aspect));

	Out.NearD = FMath::Max(Comp->CameraFrustumNearDistance, 1.f);
	Out.FarD = FMath::Max(Comp->CameraFrustumLength, Out.NearD + 1.f)
		* (Comp->bExtendFrustumToTarget ? FMath::Max(Comp->AutoZoomFrustumOvershoot, 1.f) : 1.f);

	Out.Forward = Rot.Vector();
	Out.Right = FRotationMatrix(Rot).GetScaledAxis(EAxis::Y);
	Out.Up = FRotationMatrix(Rot).GetScaledAxis(EAxis::Z);

	Out.N00 = MakeCorner(Out, Out.NearD, -1.f, -1.f);
	Out.N10 = MakeCorner(Out, Out.NearD, 1.f, -1.f);
	Out.N11 = MakeCorner(Out, Out.NearD, 1.f, 1.f);
	Out.N01 = MakeCorner(Out, Out.NearD, -1.f, 1.f);
	Out.F00 = MakeCorner(Out, Out.FarD, -1.f, -1.f);
	Out.F10 = MakeCorner(Out, Out.FarD, 1.f, -1.f);
	Out.F11 = MakeCorner(Out, Out.FarD, 1.f, 1.f);
	Out.F01 = MakeCorner(Out, Out.FarD, -1.f, 1.f);
	return true;
}

static void AddFaceTri(
	TArray<FVector>& Verts,
	TArray<int32>& Indices,
	const FVector& A,
	const FVector& B,
	const FVector& C)
{
	const int32 Base = Verts.Num();
	Verts.Add(A);
	Verts.Add(B);
	Verts.Add(C);
	Indices.Add(Base + 0);
	Indices.Add(Base + 1);
	Indices.Add(Base + 2);
}

static void AddFaceQuad(
	TArray<FVector>& Verts,
	TArray<int32>& Indices,
	const FVector& A,
	const FVector& B,
	const FVector& C,
	const FVector& D)
{
	AddFaceTri(Verts, Indices, A, B, C);
	AddFaceTri(Verts, Indices, A, C, D);
}

} // namespace

void UPOIBoundCameraComponent::DrawFrustumIfNeeded() const
{
	using namespace POIBoundCameraFrustumDraw;

	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World || !bShowCameraFrustum)
	{
		return;
	}

	FFrustumCorners Self;
	if (!BuildCornersFromComponent(this, Self))
	{
		return;
	}

	const FColor WireColor = CameraFrustumColor.ToFColor(true);
	auto Line = [&](const FVector& A, const FVector& B)
	{
		DrawDebugLine(World, A, B, WireColor, false, 0.f, SDPG_World, CameraFrustumThickness);
	};

	// Wire outline
	Line(Self.N00, Self.N10);
	Line(Self.N10, Self.N11);
	Line(Self.N11, Self.N01);
	Line(Self.N01, Self.N00);
	Line(Self.F00, Self.F10);
	Line(Self.F10, Self.F11);
	Line(Self.F11, Self.F01);
	Line(Self.F01, Self.F00);
	Line(Self.N00, Self.F00);
	Line(Self.N10, Self.F10);
	Line(Self.N11, Self.F11);
	Line(Self.N01, Self.F01);

	if (!bShowCameraFrustumFaces)
	{
		return;
	}

	TArray<FVector> Verts;
	TArray<int32> Indices;
	Verts.Reserve(24);
	Indices.Reserve(24);

	// Four side faces only (no near/far cap, no scene occlusion).
	if (bShowFrustumFaceLeft)
	{
		AddFaceQuad(Verts, Indices, Self.N00, Self.F00, Self.F01, Self.N01);
	}
	if (bShowFrustumFaceRight)
	{
		AddFaceQuad(Verts, Indices, Self.N10, Self.N11, Self.F11, Self.F10);
	}
	if (bShowFrustumFaceBottom)
	{
		AddFaceQuad(Verts, Indices, Self.N00, Self.N10, Self.F10, Self.F00);
	}
	if (bShowFrustumFaceTop)
	{
		AddFaceQuad(Verts, Indices, Self.N01, Self.F01, Self.F11, Self.N11);
	}

	if (Verts.Num() > 0)
	{
		FLinearColor FaceLin = CameraFrustumFaceColor;
		FaceLin.A = FMath::Clamp(CameraFrustumFaceOpacity, 0.05f, 1.f);
		DrawDebugMesh(World, Verts, Indices, FaceLin.ToFColor(true), false, 0.f, SDPG_World);
	}
}
