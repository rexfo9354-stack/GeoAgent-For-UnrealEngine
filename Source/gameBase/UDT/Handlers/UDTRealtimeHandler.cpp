#include "UDTRealtimeHandler.h"

#include "BPC_Pawn.h"
#include "POIActor.h"
#include "UDTCommunicationSubsystem.h"
#include "UDTEntityRegistry.h"
#include "Dom/JsonValue.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"

namespace UDTRealtimeInternal
{
	bool ParsePowerStatus(const FString& Raw, EPowerPOIStatus& OutStatus)
	{
		const FString S = Raw.TrimStartAndEnd();
		if (S.IsEmpty())
		{
			return false;
		}

		// 数字枚举
		if (S.IsNumeric())
		{
			const int32 V = FCString::Atoi(*S);
			if (V >= 0 && V <= static_cast<int32>(EPowerPOIStatus::Offline))
			{
				OutStatus = static_cast<EPowerPOIStatus>(V);
				return true;
			}
		}

		const FString Key = S.Replace(TEXT(" "), TEXT("")).ToLower();

		// 英文
		if (Key == TEXT("unknown")) { OutStatus = EPowerPOIStatus::Unknown; return true; }
		if (Key == TEXT("normal") || Key == TEXT("normaloperation") || Key == TEXT("ok"))
		{
			OutStatus = EPowerPOIStatus::Normal;
			return true;
		}
		if (Key == TEXT("alarm") || Key == TEXT("warning") || Key == TEXT("warn"))
		{
			OutStatus = EPowerPOIStatus::Alarm;
			return true;
		}
		if (Key == TEXT("fault") || Key == TEXT("failure") || Key == TEXT("error"))
		{
			OutStatus = EPowerPOIStatus::Fault;
			return true;
		}
		if (Key == TEXT("maintenance") || Key == TEXT("repair") || Key == TEXT("overhaul"))
		{
			OutStatus = EPowerPOIStatus::Maintenance;
			return true;
		}
		if (Key == TEXT("offline") || Key == TEXT("outofservice") || Key == TEXT("stopped"))
		{
			OutStatus = EPowerPOIStatus::Offline;
			return true;
		}

		// 中文（与细节面板一致）
		if (S == TEXT("未知")) { OutStatus = EPowerPOIStatus::Unknown; return true; }
		if (S == TEXT("正常运行") || S == TEXT("正常")) { OutStatus = EPowerPOIStatus::Normal; return true; }
		if (S == TEXT("告警")) { OutStatus = EPowerPOIStatus::Alarm; return true; }
		if (S == TEXT("故障")) { OutStatus = EPowerPOIStatus::Fault; return true; }
		if (S == TEXT("检修")) { OutStatus = EPowerPOIStatus::Maintenance; return true; }
		if (S == TEXT("停运")) { OutStatus = EPowerPOIStatus::Offline; return true; }

		return false;
	}

	APOIActor* FindPOIByDeviceId(UWorld* World, UUDTEntityRegistry* Registry, const FString& DeviceId)
	{
		if (DeviceId.IsEmpty())
		{
			return nullptr;
		}

		const FName Id(*DeviceId);
		if (Registry)
		{
			if (AActor* Actor = Registry->FindActor(Id))
			{
				if (APOIActor* POI = Cast<APOIActor>(Actor))
				{
					return POI;
				}
			}
		}

		// 兜底：扫场景（未注册或 DeviceId 刚改过）
		if (!World)
		{
			return nullptr;
		}
		for (TActorIterator<APOIActor> It(World); It; ++It)
		{
			APOIActor* POI = *It;
			if (!IsValid(POI))
			{
				continue;
			}
			const bool bMatchDevice = POI->Power.DeviceId.Equals(DeviceId, ESearchCase::IgnoreCase);
			const bool bMatchAsset = !POI->Power.AssetCode.IsEmpty()
				&& POI->Power.AssetCode.Equals(DeviceId, ESearchCase::IgnoreCase);
			if (bMatchDevice || bMatchAsset)
			{
				if (Registry)
				{
					Registry->RegisterActor(Id, POI);
				}
				return POI;
			}
		}
		return nullptr;
	}

	FUDTActionResult HandleDeviceStatus(UUDTCommunicationSubsystem* UDT, const FUDTActionEnvelope& Envelope)
	{
		if (!UDT)
		{
			return FUDTActionResult::Fail(TEXT("UDT missing"));
		}

		UUDTEntityRegistry* Registry = UDT->GetRegistry();
		UWorld* World = nullptr;
		if (APlayerController* PC = UDT->GetLocalPlayerController())
		{
			World = PC->GetWorld();
		}
		if (!World)
		{
			if (ABPC_Pawn* Pawn = UDT->GetOrbitPawn())
			{
				World = Pawn->GetWorld();
			}
		}
		if (!World && GEngine)
		{
			for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
			{
				if (Ctx.World() && Ctx.World()->IsGameWorld())
				{
					World = Ctx.World();
					break;
				}
			}
#if WITH_EDITOR
			if (!World)
			{
				for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
				{
					if (Ctx.World() && Ctx.WorldType == EWorldType::Editor)
					{
						World = Ctx.World();
						break;
					}
				}
			}
#endif
		}

		const TSharedPtr<FJsonObject> Params = Envelope.Params.IsValid()
			? Envelope.Params
			: MakeShared<FJsonObject>();

		TArray<TSharedPtr<FJsonObject>> Items;
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (Params->TryGetArrayField(TEXT("items"), Arr) && Arr)
		{
			for (const TSharedPtr<FJsonValue>& V : *Arr)
			{
				const TSharedPtr<FJsonObject>* Obj = nullptr;
				if (V.IsValid() && V->TryGetObject(Obj) && Obj)
				{
					Items.Add(*Obj);
				}
			}
		}
		else
		{
			Items.Add(Params);
		}

		int32 Updated = 0;
		TArray<TSharedPtr<FJsonValue>> Results;
		for (const TSharedPtr<FJsonObject>& Item : Items)
		{
			if (!Item.IsValid())
			{
				continue;
			}

			FString DeviceId;
			Item->TryGetStringField(TEXT("deviceId"), DeviceId);
			if (DeviceId.IsEmpty())
			{
				Item->TryGetStringField(TEXT("DeviceId"), DeviceId);
			}
			if (DeviceId.IsEmpty())
			{
				Item->TryGetStringField(TEXT("targetId"), DeviceId);
			}
			if (DeviceId.IsEmpty())
			{
				continue;
			}

			FString StatusStr;
			Item->TryGetStringField(TEXT("status"), StatusStr);
			if (StatusStr.IsEmpty())
			{
				Item->TryGetStringField(TEXT("powerStatus"), StatusStr);
			}
			if (StatusStr.IsEmpty())
			{
				Item->TryGetStringField(TEXT("运行状态"), StatusStr);
			}

			EPowerPOIStatus NewStatus = EPowerPOIStatus::Unknown;
			if (!ParsePowerStatus(StatusStr, NewStatus))
			{
				TSharedRef<FJsonObject> One = MakeShared<FJsonObject>();
				One->SetStringField(TEXT("deviceId"), DeviceId);
				One->SetBoolField(TEXT("ok"), false);
				One->SetStringField(TEXT("error"), TEXT("Invalid status"));
				Results.Add(MakeShared<FJsonValueObject>(One));
				continue;
			}

			APOIActor* POI = FindPOIByDeviceId(World, Registry, DeviceId);
			if (!IsValid(POI))
			{
				FString KnownIds;
				if (World)
				{
					for (TActorIterator<APOIActor> It(World); It; ++It)
					{
						if (APOIActor* P = *It)
						{
							KnownIds += FString::Printf(
								TEXT("[%s|%s] "),
								*P->Power.DeviceId,
								*P->GetName());
						}
					}
				}
				UDT->PrintSceneLog(
					TEXT("DEVICE"),
					FString::Printf(
						TEXT("未找到 DeviceId=%s，场景已有: %s"),
						*DeviceId,
						KnownIds.IsEmpty() ? TEXT("(无POI或World为空)") : *KnownIds),
					FLinearColor(1.f, 0.35f, 0.35f));

				TSharedRef<FJsonObject> One = MakeShared<FJsonObject>();
				One->SetStringField(TEXT("deviceId"), DeviceId);
				One->SetBoolField(TEXT("ok"), false);
				One->SetStringField(TEXT("error"), TEXT("POI not found"));
				Results.Add(MakeShared<FJsonValueObject>(One));
				continue;
			}

			bool bEnergized = POI->Power.bEnergized;
			if (Item->HasField(TEXT("energized")))
			{
				bEnergized = Item->GetBoolField(TEXT("energized"));
			}
			else if (Item->HasField(TEXT("bEnergized")))
			{
				bEnergized = Item->GetBoolField(TEXT("bEnergized"));
			}

			double LoadPercent = POI->Power.LoadPercent;
			bool bHasLoad = Item->TryGetNumberField(TEXT("loadPercent"), LoadPercent);
			if (!bHasLoad)
			{
				bHasLoad = Item->TryGetNumberField(TEXT("LoadPercent"), LoadPercent);
			}

			FString Subtitle;
			const bool bHasSubtitle = Item->TryGetStringField(TEXT("subtitle"), Subtitle);

			POI->ApplyRuntimePowerUpdate(
				NewStatus,
				bEnergized,
				bHasLoad ? static_cast<float>(LoadPercent) : -1.f,
				bHasSubtitle,
				Subtitle);

			TSharedRef<FJsonObject> One = MakeShared<FJsonObject>();
			One->SetStringField(TEXT("deviceId"), DeviceId);
			One->SetBoolField(TEXT("ok"), true);
			One->SetStringField(TEXT("status"), StatusStr);
			One->SetStringField(TEXT("actor"), POI->GetName());
			Results.Add(MakeShared<FJsonValueObject>(One));
			++Updated;

			UDT->PrintSceneLog(
				TEXT("DEVICE"),
				FString::Printf(TEXT("%s → %s"), *DeviceId, *POI->GetPowerStatusDisplayName()),
				FLinearColor(1.f, 0.85f, 0.35f));
		}

		TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();
		Data->SetNumberField(TEXT("updated"), Updated);
		Data->SetArrayField(TEXT("results"), Results);
		return Updated > 0
			? FUDTActionResult::Ok(Data)
			: FUDTActionResult::Fail(TEXT("No devices updated"));
	}
}

void UUDTRealtimeHandler::GetSupportedActions(TArray<FName>& OutActions) const
{
	OutActions.Add(UDTActionTypes::RealTimePos);
	OutActions.Add(UDTActionTypes::DeviceStatus);
	OutActions.Add(UDTActionTypes::PoiOverlay);
}

FUDTActionResult UUDTRealtimeHandler::HandleAction(const FUDTActionEnvelope& Envelope)
{
	const FName Key(*Envelope.ActionType.ToUpper());
	if (Key == UDTActionTypes::DeviceStatus)
	{
		return UDTRealtimeInternal::HandleDeviceStatus(GetUDT(), Envelope);
	}
	if (Key == UDTActionTypes::PoiOverlay)
	{
		UUDTCommunicationSubsystem* UDT = GetUDT();
		if (!UDT)
		{
			return FUDTActionResult::Fail(TEXT("UDT missing"));
		}
		const TSharedPtr<FJsonObject> Params = GetParams(Envelope);
		bool bEnabled = true;
		if (Params.IsValid() && Params->HasField(TEXT("enabled")))
		{
			bEnabled = Params->GetBoolField(TEXT("enabled"));
		}
		UDT->SetPoiWebOverlayEnabled(bEnabled);
		TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();
		Data->SetBoolField(TEXT("enabled"), bEnabled);
		return FUDTActionResult::Ok(Data);
	}

	// —— REAL_TIME_POS（原有）——
	UUDTCommunicationSubsystem* UDT = GetUDT();
	UUDTEntityRegistry* Registry = UDT ? UDT->GetRegistry() : nullptr;
	if (!Registry)
	{
		return FUDTActionResult::Fail(TEXT("Registry missing"));
	}

	const TSharedPtr<FJsonObject> Params = GetParams(Envelope);

	TArray<TSharedPtr<FJsonObject>> Items;
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (Params->TryGetArrayField(TEXT("items"), Arr) && Arr)
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject>* Obj = nullptr;
			if (V.IsValid() && V->TryGetObject(Obj) && Obj)
			{
				Items.Add(*Obj);
			}
		}
	}
	else
	{
		Items.Add(Params);
	}

	int32 Updated = 0;
	for (const TSharedPtr<FJsonObject>& Item : Items)
	{
		if (!Item.IsValid())
		{
			continue;
		}

		FString CarrierId;
		Item->TryGetStringField(TEXT("carrierId"), CarrierId);
		if (CarrierId.IsEmpty())
		{
			Item->TryGetStringField(TEXT("targetId"), CarrierId);
		}
		if (CarrierId.IsEmpty())
		{
			continue;
		}

		AActor* Actor = Registry->FindActor(FName(*CarrierId));
		if (!IsValid(Actor))
		{
			continue;
		}

		const TArray<TSharedPtr<FJsonValue>>* PosArr = nullptr;
		if (Item->TryGetArrayField(TEXT("position"), PosArr) && PosArr && PosArr->Num() >= 2)
		{
			const FVector Pos(
				(*PosArr)[0]->AsNumber(),
				(*PosArr)[1]->AsNumber(),
				PosArr->Num() > 2 ? (*PosArr)[2]->AsNumber() : Actor->GetActorLocation().Z);
			Actor->SetActorLocation(Pos);
			Registry->RegisterLocation(FName(*CarrierId), Pos);
		}

		const TArray<TSharedPtr<FJsonValue>>* RotArr = nullptr;
		if (Item->TryGetArrayField(TEXT("rotation"), RotArr) && RotArr && RotArr->Num() >= 3)
		{
			Actor->SetActorRotation(FRotator(
				(*RotArr)[0]->AsNumber(),
				(*RotArr)[1]->AsNumber(),
				(*RotArr)[2]->AsNumber()));
		}

		++Updated;
	}

	TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetNumberField(TEXT("updated"), Updated);
	Data->SetStringField(TEXT("carrierType"), GetParamString(Envelope, TEXT("carrierType")));
	return Updated > 0 ? FUDTActionResult::Ok(Data) : FUDTActionResult::Fail(TEXT("No carriers updated"));
}
