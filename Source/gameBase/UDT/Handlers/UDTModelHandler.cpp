#include "UDTModelHandler.h"

#include "BPC_Pawn.h"
#include "POIActor.h"
#include "UDTCommunicationSubsystem.h"
#include "UDTEntityComponent.h"
#include "UDTEntityRegistry.h"
#include "Components/MeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"

namespace
{
	struct FUDTExplodePartRestore
	{
		TWeakObjectPtr<USceneComponent> Comp;
		FVector RelativeLocation = FVector::ZeroVector;
	};

	struct FUDTExplodeState
	{
		TArray<FUDTExplodePartRestore> Parts;
		FVector ActorWorldLocation = FVector::ZeroVector;
		bool bMovedWholeActor = false;
	};

	TMap<FName, FUDTExplodeState> GExplodeStates;

	UWorld* ResolveGameWorld(UUDTCommunicationSubsystem* UDT)
	{
		if (!UDT)
		{
			return nullptr;
		}
		if (ABPC_Pawn* Pawn = UDT->GetOrbitPawn())
		{
			if (UWorld* W = Pawn->GetWorld())
			{
				return W;
			}
		}
		if (UWorld* W = UDT->GetWorld())
		{
			return W;
		}
		if (GEngine)
		{
			for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
			{
				if (Ctx.World() && Ctx.World()->IsGameWorld())
				{
					return Ctx.World();
				}
			}
		}
		return nullptr;
	}

	AActor* LazyFindByEntityId(UWorld* World, UUDTEntityRegistry* Registry, FName Id)
	{
		if (!Registry || Id.IsNone())
		{
			return nullptr;
		}
		if (AActor* Existing = Registry->FindActor(Id))
		{
			return Existing;
		}
		if (!World)
		{
			return nullptr;
		}

		const FString Want = Id.ToString();
		const FString WantLower = Want.ToLower();

		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Candidate = *It;
			if (!IsValid(Candidate))
			{
				continue;
			}

			// 1) UDT EntityId 精确匹配（FString，支持中文 / #）
			if (UUDTEntityComponent* Comp = Candidate->FindComponentByClass<UUDTEntityComponent>())
			{
				if (!Comp->EntityId.IsEmpty() && Comp->EntityId.Equals(Want, ESearchCase::IgnoreCase))
				{
					Registry->RegisterActor(Id, Candidate);
					return Candidate;
				}
			}

			// 2) Actor.Tags
			if (Candidate->Tags.Contains(Id))
			{
				Registry->RegisterActor(Id, Candidate);
				return Candidate;
			}

			// 3) 显示名 / 对象名包含 targetId（兼容未挂组件时）
			const FString Label = Candidate->GetActorNameOrLabel();
			if (Label.Equals(Want, ESearchCase::IgnoreCase)
				|| Label.ToLower().Contains(WantLower)
				|| Candidate->GetName().ToLower().Contains(WantLower))
			{
				Registry->RegisterActor(Id, Candidate);
				return Candidate;
			}
		}
		return nullptr;
	}

	FString FormatKnownEntityIds(UUDTEntityRegistry* Registry)
	{
		if (!Registry)
		{
			return TEXT("(none)");
		}
		TArray<FName> Ids;
		Registry->GetAllEntityIds(Ids);
		if (Ids.Num() == 0)
		{
			return TEXT("(registry empty — 请确认 Actor 已挂 UDT Business Entity 且 EntityId 已填，并已 PIE)");
		}
		FString Out;
		for (int32 i = 0; i < Ids.Num(); ++i)
		{
			if (i > 0)
			{
				Out += TEXT(", ");
			}
			Out += Ids[i].ToString();
			if (i >= 24)
			{
				Out += TEXT(", ...");
				break;
			}
		}
		return Out;
	}

	/** Web targetId → 可拆解模型 Actor；POI 自动转到 AssociatedModel */
	AActor* ResolveDisassembleActor(
		UUDTEntityRegistry* Registry,
		UWorld* World,
		FString& InOutTargetId)
	{
		if (!Registry)
		{
			return nullptr;
		}

		if (InOutTargetId.IsEmpty())
		{
			const FName Selected = Registry->GetSelected();
			if (!Selected.IsNone())
			{
				InOutTargetId = Selected.ToString();
			}
		}
		if (InOutTargetId.IsEmpty())
		{
			return nullptr;
		}

		const FName Id(*InOutTargetId);
		AActor* Actor = LazyFindByEntityId(World, Registry, Id);
		if (!IsValid(Actor))
		{
			return nullptr;
		}

		if (APOIActor* POI = Cast<APOIActor>(Actor))
		{
			if (AActor* Model = POI->GetAssociatedModel())
			{
				const FName ModelId = Registry->FindEntityIdByActor(Model);
				if (!ModelId.IsNone())
				{
					InOutTargetId = ModelId.ToString();
				}
				else if (const UUDTEntityComponent* ModelComp = Model->FindComponentByClass<UUDTEntityComponent>())
				{
					if (!ModelComp->EntityId.IsEmpty())
					{
						InOutTargetId = ModelComp->EntityId;
						Registry->RegisterActor(FName(*ModelComp->EntityId), Model);
					}
				}
				return Model;
			}
		}
		return Actor;
	}

	void CollectExplodeParts(AActor* Actor, TArray<USceneComponent*>& OutParts)
	{
		OutParts.Reset();
		if (!IsValid(Actor))
		{
			return;
		}

		TArray<UMeshComponent*> Meshes;
		Actor->GetComponents<UMeshComponent>(Meshes);
		USceneComponent* Root = Actor->GetRootComponent();
		for (UMeshComponent* Mesh : Meshes)
		{
			if (!IsValid(Mesh) || Mesh == Root)
			{
				continue;
			}
			OutParts.Add(Mesh);
		}

		// 子 Actor（组装件常拆成多个 Actor）
		TArray<AActor*> Attached;
		Actor->GetAttachedActors(Attached, true, true);
		for (AActor* Child : Attached)
		{
			if (!IsValid(Child) || Child == Actor)
			{
				continue;
			}
			if (USceneComponent* ChildRoot = Child->GetRootComponent())
			{
				OutParts.AddUnique(ChildRoot);
			}
		}
	}

	float ResolveExplodeDistance(AActor* Actor, float Requested)
	{
		FVector Origin;
		FVector Extent;
		Actor->GetActorBounds(false, Origin, Extent);
		const float Radius = Extent.Size();
		// 至少推开「半个包围盒」，避免大模型位移 120cm 看起来像没动
		const float MinByBounds = FMath::Max(150.f, Radius * 0.55f);
		return FMath::Max(Requested, MinByBounds);
	}

	bool ApplyExplode(FName EntityId, AActor* Actor, float ExplodeDistance, int32& OutPartCount)
	{
		OutPartCount = 0;
		if (!IsValid(Actor) || EntityId.IsNone())
		{
			return false;
		}

		if (GExplodeStates.Contains(EntityId))
		{
			if (FUDTExplodeState* Prev = GExplodeStates.Find(EntityId))
			{
				for (const FUDTExplodePartRestore& Part : Prev->Parts)
				{
					if (USceneComponent* Comp = Part.Comp.Get())
					{
						Comp->SetRelativeLocation(Part.RelativeLocation);
					}
				}
				if (Prev->bMovedWholeActor)
				{
					Actor->SetActorLocation(Prev->ActorWorldLocation);
				}
			}
			GExplodeStates.Remove(EntityId);
		}

		const float Dist = ResolveExplodeDistance(Actor, ExplodeDistance);

		FUDTExplodeState State;
		State.ActorWorldLocation = Actor->GetActorLocation();

		TArray<USceneComponent*> Parts;
		CollectExplodeParts(Actor, Parts);

		if (Parts.Num() > 0)
		{
			const FVector Origin = Actor->GetActorLocation();
			int32 Index = 0;
			for (USceneComponent* Comp : Parts)
			{
				FUDTExplodePartRestore Restore;
				Restore.Comp = Comp;
				Restore.RelativeLocation = Comp->GetRelativeLocation();
				State.Parts.Add(Restore);

				FVector World = Comp->GetComponentLocation();
				FVector Dir = World - Origin;
				if (Dir.SizeSquared() < 1.f)
				{
					// 零件叠在中心：按索引均匀散开
					const float Angle = (2.f * PI) * (static_cast<float>(Index) / FMath::Max(Parts.Num(), 1));
					Dir = FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.35f);
				}
				Dir = Dir.GetSafeNormal();
				Comp->AddWorldOffset(Dir * Dist);
				++Index;
			}
			OutPartCount = Parts.Num();
		}
		else
		{
			// 单体网格：整体抬升（按包围盒放大位移）
			State.bMovedWholeActor = true;
			Actor->AddActorWorldOffset(FVector(0.f, 0.f, Dist));
			OutPartCount = 0;
		}

		GExplodeStates.Add(EntityId, State);
		return true;
	}

	bool ResetExplode(FName EntityId, AActor* Actor, UUDTEntityRegistry* Registry)
	{
		if (EntityId.IsNone())
		{
			return false;
		}

		if (FUDTExplodeState* State = GExplodeStates.Find(EntityId))
		{
			for (const FUDTExplodePartRestore& Part : State->Parts)
			{
				if (USceneComponent* Comp = Part.Comp.Get())
				{
					Comp->SetRelativeLocation(Part.RelativeLocation);
				}
			}
			if (State->bMovedWholeActor && IsValid(Actor))
			{
				Actor->SetActorLocation(State->ActorWorldLocation);
			}
			GExplodeStates.Remove(EntityId);
			return true;
		}

		if (IsValid(Actor) && Registry)
		{
			FVector Loc;
			if (Registry->FindLocation(EntityId, Loc))
			{
				Actor->SetActorLocation(Loc);
				return true;
			}
		}
		return false;
	}
}

void UUDTModelHandler::GetSupportedActions(TArray<FName>& OutActions) const
{
	OutActions.Add(UDTActionTypes::ModelDisassemble);
	OutActions.Add(UDTActionTypes::ModelLayer);
}

FUDTActionResult UUDTModelHandler::HandleAction(const FUDTActionEnvelope& Envelope)
{
	UUDTCommunicationSubsystem* UDT = GetUDT();
	UUDTEntityRegistry* Registry = UDT ? UDT->GetRegistry() : nullptr;
	if (!Registry)
	{
		return FUDTActionResult::Fail(TEXT("Registry missing"));
	}

	const FName Key(*Envelope.ActionType.ToUpper());
	TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();

	if (Key == UDTActionTypes::ModelDisassemble)
	{
		const FString Operate = GetParamString(Envelope, TEXT("operateType"), TEXT("DISASSEMBLE")).ToUpper();
		FString TargetId = GetParamString(Envelope, TEXT("targetId"));
		double ExplodeDistance = 300;
		GetParamNumber(Envelope, TEXT("explodeDistance"), ExplodeDistance);

		UWorld* World = ResolveGameWorld(UDT);
		AActor* Actor = ResolveDisassembleActor(Registry, World, TargetId);
		if (!IsValid(Actor))
		{
			const FString Err = FString::Printf(
				TEXT("targetId '%s' not registered. Known EntityIds: %s"),
				*TargetId,
				*FormatKnownEntityIds(Registry));
			UDT->PrintSceneLog(TEXT("DISASSEMBLE"), Err, FLinearColor(1.f, 0.35f, 0.35f));
			return FUDTActionResult::Fail(Err);
		}

		const FName Id(*TargetId);
		bool bOk = false;
		int32 PartCount = 0;
		if (Operate == TEXT("DISASSEMBLE") || Operate == TEXT("EXPLODE"))
		{
			bOk = ApplyExplode(Id, Actor, static_cast<float>(ExplodeDistance), PartCount);
			if (ABPC_Pawn* Pawn = UDT->GetOrbitPawn())
			{
				Pawn->FlyToActor(Actor);
			}
			UDT->PrintSceneLog(
				TEXT("DISASSEMBLE"),
				FString::Printf(
					TEXT("%s → %s parts=%d distReq=%.0f"),
					*TargetId,
					*Actor->GetActorNameOrLabel(),
					PartCount,
					ExplodeDistance),
				FLinearColor(0.3f, 1.f, 0.55f));
		}
		else if (Operate == TEXT("ASSEMBLE") || Operate == TEXT("RESET"))
		{
			bOk = ResetExplode(Id, Actor, Registry);
			UDT->PrintSceneLog(
				TEXT("ASSEMBLE"),
				FString::Printf(TEXT("%s → %s"), *TargetId, *Actor->GetActorNameOrLabel()),
				FLinearColor(0.3f, 0.85f, 1.f));
		}
		else
		{
			return FUDTActionResult::Fail(TEXT("operateType must be EXPLODE/DISASSEMBLE or ASSEMBLE/RESET"));
		}

		if (!bOk)
		{
			return FUDTActionResult::Fail(TEXT("disassemble apply failed"));
		}

		Data->SetStringField(TEXT("targetId"), TargetId);
		Data->SetStringField(TEXT("operateType"), Operate);
		Data->SetStringField(TEXT("actor"), Actor->GetActorNameOrLabel());
		Data->SetNumberField(TEXT("explodeDistance"), ExplodeDistance);
		Data->SetNumberField(TEXT("partCount"), PartCount);
		return FUDTActionResult::Ok(Data);
	}

	if (Key == UDTActionTypes::ModelLayer)
	{
		const FString Operate = GetParamString(Envelope, TEXT("operateType"), TEXT("ENTER")).ToUpper();
		const FString BuildingId = GetParamString(Envelope, TEXT("buildingId"));
		double FloorIndex = 0;
		GetParamNumber(Envelope, TEXT("floorIndex"), FloorIndex);

		AActor* Building = BuildingId.IsEmpty() ? nullptr : Registry->FindActor(FName(*BuildingId));
		if (IsValid(Building) && (Operate == TEXT("ENTER") || Operate == TEXT("FOCUS")))
		{
			if (ABPC_Pawn* Pawn = UDT->GetOrbitPawn())
			{
				Pawn->FlyToActor(Building);
			}
		}
		else if (Operate == TEXT("EXIT") && UDT->GetOrbitPawn())
		{
			FVector Loc;
			if (!BuildingId.IsEmpty() && Registry->FindLocation(FName(*BuildingId), Loc))
			{
				UDT->GetOrbitPawn()->FlyToLocation(Loc);
			}
		}

		Data->SetStringField(TEXT("buildingId"), BuildingId);
		Data->SetStringField(TEXT("operateType"), Operate);
		Data->SetNumberField(TEXT("floorIndex"), FloorIndex);
		return FUDTActionResult::Ok(Data);
	}

	return FUDTActionResult::Fail(TEXT("Unknown model action"));
}
