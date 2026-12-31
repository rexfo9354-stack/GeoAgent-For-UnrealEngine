#include "UDTSpatialHandler.h"

#include "BPC_Pawn.h"
#include "PathFollowerComponent.h"
#include "PathSplineActor.h"
#include "UDTCommunicationSubsystem.h"
#include "UDTEntityRegistry.h"
#include "Dom/JsonValue.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Misc/Optional.h"
#include "UObject/UObjectIterator.h"

static bool ParseVectorArray(const TArray<TSharedPtr<FJsonValue>>* Arr, TArray<FVector>& OutPoints)
{
	if (!Arr)
	{
		return false;
	}
	OutPoints.Reset();
	for (const TSharedPtr<FJsonValue>& Item : *Arr)
	{
		const TArray<TSharedPtr<FJsonValue>>* XYZ = nullptr;
		if (!Item.IsValid() || !Item->TryGetArray(XYZ) || !XYZ || XYZ->Num() < 2)
		{
			continue;
		}
		const double X = (*XYZ)[0]->AsNumber();
		const double Y = (*XYZ)[1]->AsNumber();
		const double Z = XYZ->Num() > 2 ? (*XYZ)[2]->AsNumber() : 0.0;
		OutPoints.Add(FVector(X, Y, Z));
	}
	return OutPoints.Num() > 0;
}

static FString ResolveFollowerPathId(const UPathFollowerComponent* Follower)
{
	if (!Follower)
	{
		return FString();
	}
	if (APathSplineActor* Path = Follower->ResolvePathSpline())
	{
		return Path->PathId.ToString();
	}
	return FString();
}

static EPathPatrolKind InferPatrolKindFromName(const FString& InName)
{
	const FString U = InName.ToUpper();
	if (U.IsEmpty())
	{
		return EPathPatrolKind::Auto;
	}
	if (U.Contains(TEXT("WALK")) || U.Contains(TEXT("PERSON")) || U.Contains(TEXT("HUMAN"))
		|| U.Contains(TEXT("CHARACTER")))
	{
		return EPathPatrolKind::Walk;
	}
	if (U.Contains(TEXT("ROBOT")) || U.Contains(TEXT("CAR")) || U.Contains(TEXT("VEHICLE")))
	{
		return EPathPatrolKind::Robot;
	}
	if (U.Contains(TEXT("UAV")) || U.Contains(TEXT("DRONE")))
	{
		return EPathPatrolKind::UAV;
	}
	return EPathPatrolKind::Auto;
}

static const TCHAR* PatrolKindName(EPathPatrolKind Kind)
{
	switch (Kind)
	{
	case EPathPatrolKind::UAV: return TEXT("UAV");
	case EPathPatrolKind::Robot: return TEXT("ROBOT");
	case EPathPatrolKind::Walk: return TEXT("WALK");
	default: return TEXT("AUTO");
	}
}

static EPathPatrolKind ResolvePatrolKind(const UPathFollowerComponent* Follower)
{
	if (!Follower)
	{
		return EPathPatrolKind::Auto;
	}
	if (Follower->PatrolKind != EPathPatrolKind::Auto)
	{
		return Follower->PatrolKind;
	}

	// PathId 优先于移动模式：机器人样条常仍是默认 FreeFlight，不能因此被当成无人机
	if (const EPathPatrolKind FromPath = InferPatrolKindFromName(ResolveFollowerPathId(Follower));
		FromPath != EPathPatrolKind::Auto)
	{
		return FromPath;
	}

	if (AActor* Agent = Follower->ResolveBoundAgent())
	{
		if (const EPathPatrolKind FromAgent = InferPatrolKindFromName(Agent->GetActorNameOrLabel());
			FromAgent != EPathPatrolKind::Auto)
		{
			return FromAgent;
		}
	}
	if (AActor* Owner = Follower->GetOwner())
	{
		if (const EPathPatrolKind FromOwner = InferPatrolKindFromName(Owner->GetActorNameOrLabel());
			FromOwner != EPathPatrolKind::Auto)
		{
			return FromOwner;
		}
	}

	if (Follower->MovementMode == EPathFollowerMovementMode::GroundFollow
		|| Follower->MovementMode == EPathFollowerMovementMode::NavMeshPathing)
	{
		return EPathPatrolKind::Robot;
	}
	if (Follower->MovementMode == EPathFollowerMovementMode::FreeFlight)
	{
		return EPathPatrolKind::UAV;
	}
	return EPathPatrolKind::UAV;
}

static bool IsPathTypeMatch(const FString& PathType, const UPathFollowerComponent* Follower)
{
	const FString T = PathType.TrimStartAndEnd().ToUpper();
	if (T.IsEmpty() || T == TEXT("ALL"))
	{
		return true;
	}
	const EPathPatrolKind Kind = ResolvePatrolKind(Follower);
	if (T == TEXT("UAV") || T == TEXT("DRONE"))
	{
		return Kind == EPathPatrolKind::UAV;
	}
	if (T == TEXT("ROBOT"))
	{
		return Kind == EPathPatrolKind::Robot;
	}
	if (T == TEXT("WALK") || T == TEXT("PERSON") || T == TEXT("HUMAN"))
	{
		return Kind == EPathPatrolKind::Walk;
	}
	return true;
}

static bool IsPathIdMatch(const UPathFollowerComponent* Follower, const FString& PathIdFilter)
{
	if (PathIdFilter.IsEmpty())
	{
		return true;
	}
	const FString Id = ResolveFollowerPathId(Follower);
	return Id.Equals(PathIdFilter, ESearchCase::IgnoreCase);
}

static bool IsPathActorIdMatch(const APathSplineActor* Path, const FString& PathIdFilter)
{
	if (!Path || PathIdFilter.IsEmpty())
	{
		return PathIdFilter.IsEmpty();
	}
	return Path->PathId.ToString().Equals(PathIdFilter, ESearchCase::IgnoreCase);
}

/** 停用某一巡视通道：隐藏、关视锥、停推流、回自由轨道 */
static void DeactivatePatrolFollower(UPathFollowerComponent* Follower)
{
	if (!IsValid(Follower))
	{
		return;
	}
	Follower->SetDroneCameraView(false, /*bStealPlayerView*/ false);
	Follower->SetPatrolViewMode(EPathPatrolViewMode::FreeOrbit);
	Follower->bShowCameraFrustum = false;
	Follower->StopFollow();
	Follower->PauseFollow();
	Follower->SetContentVisibleInGame(false);
}

static UWorld* ResolveSpatialWorld(UUDTCommunicationSubsystem* UDT)
{
	if (!UDT)
	{
		return nullptr;
	}
	if (UWorld* W = UDT->GetWorld())
	{
		if (W->WorldType == EWorldType::PIE || W->WorldType == EWorldType::Game || W->IsGameWorld())
		{
			return W;
		}
	}
	if (!GEngine)
	{
		return nullptr;
	}
	for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
	{
		if ((Ctx.WorldType == EWorldType::PIE || Ctx.WorldType == EWorldType::Game) && Ctx.World())
		{
			return Ctx.World();
		}
	}
	return nullptr;
}

void UUDTSpatialHandler::GetSupportedActions(TArray<FName>& OutActions) const
{
	OutActions.Add(UDTActionTypes::ScopeRender);
	OutActions.Add(UDTActionTypes::PointOperate);
	OutActions.Add(UDTActionTypes::PathRender);
	OutActions.Add(UDTActionTypes::EmergencyHandle);
}

FUDTActionResult UUDTSpatialHandler::HandleAction(const FUDTActionEnvelope& Envelope)
{
	UUDTCommunicationSubsystem* UDT = GetUDT();
	if (!UDT)
	{
		return FUDTActionResult::Fail(TEXT("UDT missing"));
	}

	const FName Key(*Envelope.ActionType.ToUpper());
	const TSharedPtr<FJsonObject> Params = GetParams(Envelope);
	TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();

	if (Key == UDTActionTypes::ScopeRender)
	{
		const FString ScopeType = GetParamString(Envelope, TEXT("scopeType"), TEXT("AREA"));
		const TArray<TSharedPtr<FJsonValue>>* PointsArr = nullptr;
		TArray<FVector> Points;
		if (Params->TryGetArrayField(TEXT("points"), PointsArr))
		{
			ParseVectorArray(PointsArr, Points);
		}
		UDT->LastScopePoints = Points;
		Data->SetStringField(TEXT("scopeType"), ScopeType);
		Data->SetNumberField(TEXT("pointCount"), Points.Num());
		return FUDTActionResult::Ok(Data);
	}

	if (Key == UDTActionTypes::PointOperate)
	{
		const FString PointType = GetParamString(Envelope, TEXT("pointType"), TEXT("BOX_SELECT")).ToUpper();
		UDT->LastBoxSelectIds.Reset();

		if (PointType == TEXT("BOX_SELECT"))
		{
			const TSharedPtr<FJsonObject>* BoxObj = nullptr;
			FVector MinV(0), MaxV(0);
			if (Params->TryGetObjectField(TEXT("box"), BoxObj) && BoxObj && BoxObj->IsValid())
			{
				const TArray<TSharedPtr<FJsonValue>>* MinArr = nullptr;
				const TArray<TSharedPtr<FJsonValue>>* MaxArr = nullptr;
				if ((*BoxObj)->TryGetArrayField(TEXT("min"), MinArr) && MinArr && MinArr->Num() >= 3)
				{
					MinV = FVector((*MinArr)[0]->AsNumber(), (*MinArr)[1]->AsNumber(), (*MinArr)[2]->AsNumber());
				}
				if ((*BoxObj)->TryGetArrayField(TEXT("max"), MaxArr) && MaxArr && MaxArr->Num() >= 3)
				{
					MaxV = FVector((*MaxArr)[0]->AsNumber(), (*MaxArr)[1]->AsNumber(), (*MaxArr)[2]->AsNumber());
				}
			}

			if (UUDTEntityRegistry* Registry = UDT->GetRegistry())
			{
				TArray<FName> AllIds;
				Registry->GetAllEntityIds(AllIds);
				for (const FName& Id : AllIds)
				{
					AActor* Actor = Registry->FindActor(Id);
					if (!IsValid(Actor))
					{
						continue;
					}
					const FVector Loc = Actor->GetActorLocation();
					if (Loc.X >= MinV.X && Loc.X <= MaxV.X
						&& Loc.Y >= MinV.Y && Loc.Y <= MaxV.Y
						&& Loc.Z >= MinV.Z && Loc.Z <= MaxV.Z)
					{
						UDT->LastBoxSelectIds.Add(Id);
					}
				}
			}

			TArray<TSharedPtr<FJsonValue>> IdArr;
			for (const FName& Id : UDT->LastBoxSelectIds)
			{
				IdArr.Add(MakeShared<FJsonValueString>(Id.ToString()));
			}
			Data->SetArrayField(TEXT("selectedIds"), IdArr);
		}

		Data->SetStringField(TEXT("pointType"), PointType);
		UDT->EmitEvent(UDTEventTypes::SelectionChanged, Data);
		return FUDTActionResult::Ok(Data);
	}

	if (Key == UDTActionTypes::PathRender)
	{
		const FString PathType = GetParamString(Envelope, TEXT("pathType"), TEXT("UAV"));
		const FString PathId = GetParamString(Envelope, TEXT("pathId"));
		const FString OperateType = GetParamString(Envelope, TEXT("operateType"), TEXT("CACHE")).TrimStartAndEnd().ToUpper();
		// Web 用此字段判断是否为含 PLAY/DRONE_VIEW 的新 Handler（旧二进制无此字段）
		const TCHAR* PathCtrlRev = UDTPathCtrl::Rev;
		Data->SetStringField(TEXT("pathCtrlRev"), PathCtrlRev);
		UE_LOG(LogTemp, Display, TEXT("[PATH] recv operateType=%s pathType=%s pathId=%s rev=%s"),
			*OperateType, *PathType, *PathId, PathCtrlRev);

		const TArray<TSharedPtr<FJsonValue>>* PointsArr = nullptr;
		TArray<FVector> Points;
		if (Params->TryGetArrayField(TEXT("points"), PointsArr))
		{
			ParseVectorArray(PointsArr, Points);
		}
		if (Points.Num() > 0 && !PathId.IsEmpty())
		{
			UDT->CachedPaths.Add(FName(*PathId), Points);
		}

		// 立体巡视：显示/隐藏场景中已有航线与跟随机体
		if (OperateType == TEXT("SHOW_SCENE") || OperateType == TEXT("HIDE_SCENE")
			|| OperateType == TEXT("SHOW") || OperateType == TEXT("HIDE"))
		{
			const bool bShow = !(OperateType.Contains(TEXT("HIDE")));
			bool bShowPaths = true;
			bool bShowAgents = true;
			if (Params.IsValid())
			{
				Params->TryGetBoolField(TEXT("showPaths"), bShowPaths);
				Params->TryGetBoolField(TEXT("showAgents"), bShowAgents);
			}

			UWorld* World = ResolveSpatialWorld(UDT);
			if (!World)
			{
				return FUDTActionResult::Fail(TEXT("Play World missing"));
			}

			int32 PathCount = 0;
			int32 AgentCount = 0;
			TSet<APathSplineActor*> TouchedPaths;
			FBox Bounds(ForceInit);
			bool bHasBounds = false;

			bool bShowFrustum = true;
			bool bDroneView = false;
			bool bAutoPlay = false;
			FString VisionModeStr;
			if (Params.IsValid())
			{
				Params->TryGetBoolField(TEXT("showFrustum"), bShowFrustum);
				Params->TryGetBoolField(TEXT("droneView"), bDroneView);
				Params->TryGetBoolField(TEXT("autoPlay"), bAutoPlay);
				Params->TryGetStringField(TEXT("visionMode"), VisionModeStr);
			}

			for (TObjectIterator<UPathFollowerComponent> It; It; ++It)
			{
				UPathFollowerComponent* Follower = *It;
				if (!IsValid(Follower) || Follower->GetWorld() != World)
				{
					continue;
				}

				const bool bTypeOk = IsPathTypeMatch(PathType, Follower);
				const bool bIdOk = IsPathIdMatch(Follower, PathId);
				UE_LOG(LogTemp, Display,
					TEXT("[PATH] SHOW classify owner=%s pathId=%s kind=%s typeOk=%d idOk=%d want=%s"),
					*GetNameSafe(Follower->GetOwner()),
					*ResolveFollowerPathId(Follower),
					PatrolKindName(ResolvePatrolKind(Follower)),
					bTypeOk ? 1 : 0, bIdOk ? 1 : 0, *PathType);

				// SHOW：本通道启，其它通道一律停用（三者互不干预）
				// HIDE：只停用本通道匹配项，绝不动其它通道
				if (!bTypeOk || !bIdOk)
				{
					if (bShow)
					{
						DeactivatePatrolFollower(Follower);
					}
					continue;
				}

				if (!bShow)
				{
					DeactivatePatrolFollower(Follower);
					continue;
				}

				// 显示时拆开：机体跟 showAgents，航线跟 showPaths（Web 页面逻辑）
				Follower->SetContentVisibleSplit(bShowAgents, bShowPaths);

				if (bShowAgents)
				{
					if (AActor* Agent = Follower->ResolveBoundAgent())
					{
						++AgentCount;
						Bounds += Agent->GetActorLocation();
						bHasBounds = true;
					}
				}

				if (APathSplineActor* Path = Follower->ResolvePathSpline())
				{
					TouchedPaths.Add(Path);
					if (bShowPaths)
					{
						++PathCount;
						if (USplineComponent* Spline = Path->GetPathSpline())
						{
							const int32 NumPts = Spline->GetNumberOfSplinePoints();
							for (int32 i = 0; i < NumPts; ++i)
							{
								Bounds += Spline->GetLocationAtSplinePoint(i, ESplineCoordinateSpace::World);
								bHasBounds = true;
							}
						}
					}
				}

				if (bShowAgents || bShowPaths)
				{
					Follower->StopFollow();
					Follower->PlaceAgentAtConfiguredStart();
					Follower->bShowCameraFrustum = bShowFrustum;
					// 视锥挂点：在 BoundAgent（无人机/汽车）上确保有相机组件
					if (bShowFrustum && Follower->ResolveBoundAgent())
					{
						Follower->EnsureBoundAgentCamera();
					}
					Follower->PauseFollow();
					if (bAutoPlay)
					{
						Follower->StartFollow();
					}
					{
						const FString VT = VisionModeStr.TrimStartAndEnd().ToUpper();
						if (VT == TEXT("THERMAL") || VT == TEXT("HEAT"))
						{
							Follower->SetVisionMode(EPathVisionEffectMode::Thermal);
						}
						else if (VT == TEXT("INFRARED") || VT == TEXT("IR"))
						{
							Follower->SetVisionMode(EPathVisionEffectMode::Infrared);
						}
						else if (VT == TEXT("ULTRAVIOLET") || VT == TEXT("UV"))
						{
							Follower->SetVisionMode(EPathVisionEffectMode::Ultraviolet);
						}
						else if (!VT.IsEmpty())
						{
							Follower->SetVisionMode(EPathVisionEffectMode::Visible);
						}
					}
					if (!bDroneView)
					{
						Follower->SetDroneCameraView(false, /*bStealPlayerView*/ false);
					}
				}
			}

			if (bShow && bDroneView)
			{
				UPathFollowerComponent* BestPreview = nullptr;
				int32 BestScore = -1;
				for (TObjectIterator<UPathFollowerComponent> It; It; ++It)
				{
					UPathFollowerComponent* Follower = *It;
					if (!IsValid(Follower) || Follower->GetWorld() != World
						|| !IsPathTypeMatch(PathType, Follower)
						|| !IsPathIdMatch(Follower, PathId))
					{
						continue;
					}
					int32 Score = 0;
					if (Follower->ResolveBoundAgent())
					{
						Score += 1;
					}
					if (Follower->ResolvePathSpline())
					{
						Score += 10;
					}
					if (Score > BestScore)
					{
						BestScore = Score;
						BestPreview = Follower;
					}
				}
				if (BestPreview)
				{
					BestPreview->SetDroneCameraView(true, /*bStealPlayerView*/ false);
				}
			}

			// 样条可见性：有 pathId 只动该条；显示时隐藏非目标；无 pathId 只亮 Touched
			for (TActorIterator<APathSplineActor> It(World); It; ++It)
			{
				APathSplineActor* Path = *It;
				if (!IsValid(Path))
				{
					continue;
				}
				const bool bIdOk = PathId.IsEmpty() || IsPathActorIdMatch(Path, PathId);
				if (bShow)
				{
					const bool bOn = bShowPaths && bIdOk
						&& (TouchedPaths.Contains(Path) || !PathId.IsEmpty());
					Path->SetPathVisible(bOn);
					if (bOn && !TouchedPaths.Contains(Path))
					{
						TouchedPaths.Add(Path);
						++PathCount;
					}
					if (bOn)
					{
						if (USplineComponent* Spline = Path->GetPathSpline())
						{
							const int32 NumPts = Spline->GetNumberOfSplinePoints();
							for (int32 i = 0; i < NumPts; ++i)
							{
								Bounds += Spline->GetLocationAtSplinePoint(i, ESplineCoordinateSpace::World);
								bHasBounds = true;
							}
						}
					}
				}
				else if (bIdOk)
				{
					Path->SetPathVisible(false);
				}
			}

			if (bShow && bHasBounds)
			{
				// 机载小窗不抢主视角；仍飞向航线包围盒，否则航线/无人机在远处时像「没显示」
				if (ABPC_Pawn* Pawn = UDT->GetOrbitPawn())
				{
					Pawn->FlyToFitBounds(Bounds.ExpandBy(400.f), 1.15f, -35.f);
				}
			}

			Data->SetStringField(TEXT("pathType"), PathType);
			Data->SetStringField(TEXT("pathId"), PathId);
			Data->SetStringField(TEXT("operateType"), OperateType);
			Data->SetBoolField(TEXT("visible"), bShow);
			Data->SetNumberField(TEXT("pathCount"), PathCount);
			Data->SetNumberField(TEXT("agentCount"), AgentCount);

			UDT->PrintSceneLog(
				TEXT("PATH"),
				FString::Printf(TEXT("%s %s paths=%d agents=%d"),
					*OperateType, *PathType, PathCount, AgentCount),
				FLinearColor(0.45f, 0.85f, 1.f));

			return FUDTActionResult::Ok(Data);
		}

		// 巡视控制：飞行 / 暂停 / 归位 / 机载视角 / 视锥 / 视觉模式
		if (OperateType == TEXT("PLAY") || OperateType == TEXT("RESUME")
			|| OperateType == TEXT("PAUSE") || OperateType == TEXT("STOP")
			|| OperateType == TEXT("HOME") || OperateType == TEXT("RESET")
			|| OperateType == TEXT("DRONE_VIEW") || OperateType == TEXT("FRUSTUM")
			|| OperateType == TEXT("VISION_MODE") || OperateType == TEXT("VISION")
			|| OperateType == TEXT("VIEW_MODE") || OperateType == TEXT("PATROL_VIEW"))
		{
			UWorld* World = ResolveSpatialWorld(UDT);
			if (!World)
			{
				return FUDTActionResult::Fail(TEXT("Play World missing"));
			}

			bool bDroneView = false;
			const bool bHasDroneViewParam = TryGetParamBool(Envelope, TEXT("droneView"), bDroneView);
			const bool bShowFrustum = GetParamBool(Envelope, TEXT("showFrustum"), true);
			const FString VisionModeStr = GetParamString(Envelope, TEXT("visionMode"));
			const FString ViewModeStr = GetParamString(Envelope, TEXT("viewMode"));

			if (OperateType == TEXT("DRONE_VIEW") && !bHasDroneViewParam)
			{
				return FUDTActionResult::Fail(TEXT("droneView required for DRONE_VIEW"));
			}

			auto ParseVisionMode = [](const FString& In) -> TOptional<EPathVisionEffectMode>
			{
				const FString T = In.TrimStartAndEnd().ToUpper();
				if (T.IsEmpty())
				{
					return TOptional<EPathVisionEffectMode>();
				}
				if (T == TEXT("VISIBLE") || T == TEXT("RGB") || T == TEXT("OPTICAL") || T == TEXT("OFF") || T == TEXT("NONE"))
				{
					return EPathVisionEffectMode::Visible;
				}
				if (T == TEXT("THERMAL") || T == TEXT("HEAT") || T == TEXT("IR_THERMAL"))
				{
					return EPathVisionEffectMode::Thermal;
				}
				if (T == TEXT("INFRARED") || T == TEXT("IR") || T == TEXT("NIGHT"))
				{
					return EPathVisionEffectMode::Infrared;
				}
				if (T == TEXT("ULTRAVIOLET") || T == TEXT("UV") || T == TEXT("ULTRA"))
				{
					return EPathVisionEffectMode::Ultraviolet;
				}
				return TOptional<EPathVisionEffectMode>();
			};
			const TOptional<EPathVisionEffectMode> VisionModeOpt = ParseVisionMode(VisionModeStr);
			if ((OperateType == TEXT("VISION_MODE") || OperateType == TEXT("VISION")) && !VisionModeOpt.IsSet())
			{
				return FUDTActionResult::Fail(TEXT("visionMode required: VISIBLE|THERMAL|INFRARED|ULTRAVIOLET"));
			}

			auto ParsePatrolViewMode = [](const FString& In) -> TOptional<EPathPatrolViewMode>
			{
				const FString T = In.TrimStartAndEnd().ToUpper();
				if (T.IsEmpty())
				{
					return TOptional<EPathPatrolViewMode>();
				}
				if (T == TEXT("FREE") || T == TEXT("ORBIT") || T == TEXT("FREEORBIT"))
				{
					return EPathPatrolViewMode::FreeOrbit;
				}
				if (T == TEXT("BIRDEYE") || T == TEXT("BIRD") || T == TEXT("TOP"))
				{
					return EPathPatrolViewMode::BirdEye;
				}
				if (T == TEXT("FOLLOW") || T == TEXT("CHASE") || T == TEXT("CHASEFOLLOW"))
				{
					return EPathPatrolViewMode::ChaseFollow;
				}
				if (T == TEXT("FPV") || T == TEXT("FIRSTPERSON") || T == TEXT("DRONE") || T == TEXT("ONBOARD"))
				{
					return EPathPatrolViewMode::FirstPerson;
				}
				return TOptional<EPathPatrolViewMode>();
			};
			const TOptional<EPathPatrolViewMode> PatrolViewOpt = ParsePatrolViewMode(ViewModeStr);
			if ((OperateType == TEXT("VIEW_MODE") || OperateType == TEXT("PATROL_VIEW")) && !PatrolViewOpt.IsSet())
			{
				return FUDTActionResult::Fail(TEXT("viewMode required: FREE|BIRDEYE|FOLLOW|FPV"));
			}

			int32 Affected = 0;
			int32 SeenInWorld = 0;
			int32 MissingBind = 0;
			int32 TypeMismatch = 0;
			UPathFollowerComponent* BestCamFollower = nullptr;
			int32 BestCamScore = -1;

			for (TObjectIterator<UPathFollowerComponent> It; It; ++It)
			{
				UPathFollowerComponent* Follower = *It;
				if (!IsValid(Follower) || Follower->HasAnyFlags(RF_ClassDefaultObject)
					|| Follower->GetWorld() != World)
				{
					continue;
				}
				++SeenInWorld;

				const bool bTypeOk = IsPathTypeMatch(PathType, Follower);
				const bool bIdOk = IsPathIdMatch(Follower, PathId);
				if (OperateType == TEXT("PLAY") || OperateType == TEXT("RESUME")
					|| OperateType == TEXT("HOME") || OperateType == TEXT("DRONE_VIEW"))
				{
					UE_LOG(LogTemp, Display,
						TEXT("[PATH] %s classify owner=%s agent=%s pathId=%s kind=%s typeOk=%d idOk=%d want=%s"),
						*OperateType,
						*GetNameSafe(Follower->GetOwner()),
						*GetNameSafe(Follower->ResolveBoundAgent()),
						*ResolveFollowerPathId(Follower),
						PatrolKindName(ResolvePatrolKind(Follower)),
						bTypeOk ? 1 : 0, bIdOk ? 1 : 0, *PathType);
				}

				// 视锥开关：非本模式机体强制关锥，保证无人机↔汽车互斥绑定
				if (OperateType == TEXT("FRUSTUM"))
				{
					if (!bTypeOk || !bIdOk)
					{
						Follower->bShowCameraFrustum = false;
						++TypeMismatch;
						continue;
					}
					Follower->bShowCameraFrustum = bShowFrustum;
					if (bShowFrustum && Follower->ResolveBoundAgent())
					{
						Follower->EnsureBoundAgentCamera();
					}
					++Affected;
					continue;
				}

				if (!bTypeOk || !bIdOk)
				{
					++TypeMismatch;
					// 开本通道预览 / 切换主视角时，关掉其它通道推流与锁定视角，避免互相抢控制
					if (OperateType == TEXT("DRONE_VIEW") && bDroneView)
					{
						Follower->SetDroneCameraView(false, /*bStealPlayerView*/ false);
					}
					if ((OperateType == TEXT("VIEW_MODE") || OperateType == TEXT("PATROL_VIEW"))
						&& PatrolViewOpt.IsSet())
					{
						Follower->SetPatrolViewMode(EPathPatrolViewMode::FreeOrbit);
					}
					continue;
				}

				const bool bHasPath = Follower->ResolvePathSpline() != nullptr;
				const bool bHasAgent = Follower->ResolveBoundAgent() != nullptr;
				const bool bCamOnlyOp = (OperateType == TEXT("DRONE_VIEW")
					|| OperateType == TEXT("VISION_MODE")
					|| OperateType == TEXT("VISION")
					|| OperateType == TEXT("VIEW_MODE")
					|| OperateType == TEXT("PATROL_VIEW"));
				// 飞行/归位需要样条+机体；机载预览只要机体即可
				if (bCamOnlyOp)
				{
					if (!bHasAgent)
					{
						++MissingBind;
						UE_LOG(LogTemp, Warning,
							TEXT("[PATH] skip %s: agent missing (op=%s)"),
							*GetNameSafe(Follower->GetOwner()), *OperateType);
						continue;
					}
				}
				else if (!bHasPath || !bHasAgent)
				{
					++MissingBind;
					UE_LOG(LogTemp, Warning,
						TEXT("[PATH] skip %s: path=%d agent=%d"),
						*GetNameSafe(Follower->GetOwner()), bHasPath ? 1 : 0, bHasAgent ? 1 : 0);
					continue;
				}

				const int32 CamScore = (bHasAgent ? 1 : 0) + (bHasPath ? 10 : 0);
				if (CamScore > BestCamScore)
				{
					BestCamScore = CamScore;
					BestCamFollower = Follower;
				}

				if (OperateType == TEXT("PLAY") || OperateType == TEXT("RESUME"))
				{
					// 「飞行」与机载推流解耦：不在此改 SetDroneCameraView
					Follower->SetContentVisibleInGame(true);
					Follower->bShowCameraFrustum = bShowFrustum;
					if (bShowFrustum)
					{
						Follower->EnsureBoundAgentCamera();
					}
					Follower->ResumeFollow();
					UE_LOG(LogTemp, Display, TEXT("[PATH] %s on %s agent=%s dist=%.1f following=%d"),
						*OperateType, *GetNameSafe(Follower->GetOwner()),
						*GetNameSafe(Follower->ResolveBoundAgent()),
						Follower->GetCurrentDistance(), Follower->IsFollowing() ? 1 : 0);
				}
				else if (OperateType == TEXT("PAUSE"))
				{
					Follower->PauseFollow();
					UE_LOG(LogTemp, Display, TEXT("[PATH] PAUSE on %s"), *GetNameSafe(Follower->GetOwner()));
				}
				else if (OperateType == TEXT("STOP"))
				{
					Follower->StopFollow();
				}
				else if (OperateType == TEXT("HOME") || OperateType == TEXT("RESET"))
				{
					Follower->SetContentVisibleInGame(true);
					Follower->GoHome();
					Follower->bShowCameraFrustum = bShowFrustum;
					if (bShowFrustum)
					{
						Follower->EnsureBoundAgentCamera();
					}
					UE_LOG(LogTemp, Display, TEXT("[PATH] HOME on %s agent=%s"),
						*GetNameSafe(Follower->GetOwner()), *GetNameSafe(Follower->ResolveBoundAgent()));
				}
				else if (OperateType == TEXT("DRONE_VIEW"))
				{
					Follower->SetContentVisibleInGame(true);
					if (!bDroneView)
					{
						Follower->SetDroneCameraView(false, /*bStealPlayerView*/ false);
						UE_LOG(LogTemp, Display, TEXT("[PATH] DRONE_VIEW OFF on %s"),
							*GetNameSafe(Follower->GetOwner()));
					}
				}
				else if (OperateType == TEXT("VISION_MODE") || OperateType == TEXT("VISION"))
				{
					Follower->SetContentVisibleInGame(true);
					Follower->SetVisionMode(VisionModeOpt.GetValue());
					UE_LOG(LogTemp, Display, TEXT("[PATH] VISION_MODE %s on %s"),
						*VisionModeStr, *GetNameSafe(Follower->GetOwner()));
				}
				else if (OperateType == TEXT("VIEW_MODE") || OperateType == TEXT("PATROL_VIEW"))
				{
					Follower->SetContentVisibleInGame(true);
				}
				++Affected;
			}

			// 开视角：只推「有样条」优先的那一路
			if (OperateType == TEXT("DRONE_VIEW") && bDroneView && BestCamFollower)
			{
				BestCamFollower->SetDroneCameraView(true, /*bStealPlayerView*/ false);
				UE_LOG(LogTemp, Display, TEXT("[PATH] DRONE_VIEW ON preview=%s agent=%s score=%d"),
					*GetNameSafe(BestCamFollower->GetOwner()),
					*GetNameSafe(BestCamFollower->ResolveBoundAgent()),
					BestCamScore);
			}
			else if ((OperateType == TEXT("VISION_MODE") || OperateType == TEXT("VISION"))
				&& BestCamFollower
				&& (bHasDroneViewParam ? bDroneView : BestCamFollower->IsDronePreviewStreaming()))
			{
				BestCamFollower->SetDroneCameraView(true, /*bStealPlayerView*/ false);
			}
			else if ((OperateType == TEXT("VIEW_MODE") || OperateType == TEXT("PATROL_VIEW"))
				&& BestCamFollower && PatrolViewOpt.IsSet())
			{
				BestCamFollower->SetPatrolViewMode(PatrolViewOpt.GetValue());
				UE_LOG(LogTemp, Display, TEXT("[PATH] VIEW_MODE %s on %s"),
					*ViewModeStr, *GetNameSafe(BestCamFollower->GetOwner()));
			}

			if (Affected == 0)
			{
				const FString Detail = FString::Printf(
					TEXT("%s 未命中 PathFollower（world=%d missingBind=%d typeMismatch=%d rev=%s）"),
					*OperateType, SeenInWorld, MissingBind, TypeMismatch, PathCtrlRev);
				UDT->PrintSceneLog(TEXT("PATH"), Detail, FLinearColor(1.f, 0.55f, 0.3f));
				UE_LOG(LogTemp, Warning, TEXT("[PATH] %s"), *Detail);
				Data->SetStringField(TEXT("pathType"), PathType);
				Data->SetStringField(TEXT("pathId"), PathId);
				Data->SetStringField(TEXT("operateType"), OperateType);
				Data->SetNumberField(TEXT("affected"), 0);
				Data->SetNumberField(TEXT("seenInWorld"), SeenInWorld);
				Data->SetNumberField(TEXT("missingBind"), MissingBind);
				Data->SetNumberField(TEXT("typeMismatch"), TypeMismatch);
				return FUDTActionResult::Fail(TEXT("No PathFollower matched for path control"), Data);
			}

			Data->SetStringField(TEXT("pathType"), PathType);
			Data->SetStringField(TEXT("pathId"), PathId);
			Data->SetStringField(TEXT("operateType"), OperateType);
			Data->SetNumberField(TEXT("affected"), Affected);
			Data->SetBoolField(TEXT("droneView"), bDroneView);
			Data->SetBoolField(TEXT("showFrustum"), bShowFrustum);
			if (!VisionModeStr.IsEmpty())
			{
				Data->SetStringField(TEXT("visionMode"), VisionModeStr.ToUpper());
			}
			if (!ViewModeStr.IsEmpty())
			{
				Data->SetStringField(TEXT("viewMode"), ViewModeStr.ToUpper());
			}
			UDT->PrintSceneLog(
				TEXT("PATH"),
				FString::Printf(TEXT("%s %s affected=%d view=%d frustum=%d mode=%s rev=%s"),
					*OperateType, *PathType, Affected, bDroneView ? 1 : 0, bShowFrustum ? 1 : 0,
					*VisionModeStr, PathCtrlRev),
				FLinearColor(0.45f, 0.85f, 1.f));
			return FUDTActionResult::Ok(Data);
		}

		if (PathId.IsEmpty() && Points.Num() == 0)
		{
			Data->SetStringField(TEXT("operateType"), OperateType);
			return FUDTActionResult::Fail(FString::Printf(
				TEXT("Missing pathId/points; operateType=%s unsupported by this build (need %s — Ctrl+Alt+F11)"),
				*OperateType, PathCtrlRev), Data);
		}

		Data->SetStringField(TEXT("pathType"), PathType);
		Data->SetStringField(TEXT("pathId"), PathId);
		Data->SetNumberField(TEXT("pointCount"), Points.Num() > 0 ? Points.Num() : UDT->CachedPaths.FindRef(FName(*PathId)).Num());
		return FUDTActionResult::Ok(Data);
	}

	if (Key == UDTActionTypes::EmergencyHandle)
	{
		const FString EmergencyType = GetParamString(Envelope, TEXT("emergencyType"), TEXT("ESCAPE_ROUTE"));
		const TArray<TSharedPtr<FJsonValue>>* PosArr = nullptr;
		FVector AccidentPos = FVector::ZeroVector;
		if (Params->TryGetArrayField(TEXT("accidentPos"), PosArr) && PosArr && PosArr->Num() >= 2)
		{
			AccidentPos = FVector((*PosArr)[0]->AsNumber(), (*PosArr)[1]->AsNumber(),
				PosArr->Num() > 2 ? (*PosArr)[2]->AsNumber() : 0.0);
		}

		const TArray<TSharedPtr<FJsonValue>>* RouteIds = nullptr;
		TArray<FString> Routes;
		if (Params->TryGetArrayField(TEXT("routeIds"), RouteIds) && RouteIds)
		{
			for (const TSharedPtr<FJsonValue>& V : *RouteIds)
			{
				Routes.Add(V->AsString());
			}
		}

		if (ABPC_Pawn* Pawn = UDT->GetOrbitPawn())
		{
			Pawn->FlyToLocation(AccidentPos);
		}

		Data->SetStringField(TEXT("emergencyType"), EmergencyType);
		Data->SetNumberField(TEXT("routeCount"), Routes.Num());
		return FUDTActionResult::Ok(Data);
	}

	return FUDTActionResult::Fail(TEXT("Unknown spatial action"));
}
