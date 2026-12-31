#include "UDTViewHandler.h"

#include "BPC_Pawn.h"
#include "POIActor.h"
#include "UDTCommunicationSubsystem.h"
#include "UDTEntityComponent.h"
#include "UDTEntityRegistry.h"
#include "UDTTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Misc/Base64.h"
#include "Misc/Parse.h"
#include "Templates/Function.h"

namespace
{
	static FString NormalizeFlyToKey(const FString& In)
	{
		FString Key = In.TrimStartAndEnd();
		// 全角 ＃ → 半角 #（Outliner / 输入法常混用）
		Key.ReplaceInline(TEXT("＃"), TEXT("#"), ESearchCase::CaseSensitive);
		return Key;
	}

	static FString Utf8BytesToFString(const TArray<uint8>& Bytes)
	{
		if (Bytes.Num() == 0)
		{
			return FString();
		}
		FUTF8ToTCHAR Conv(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
		return FString(Conv.Length(), Conv.Get());
	}

	/** Web targetIdHex：UTF-8 字节十六进制（纯 ASCII，中文最稳） */
	static FString DecodeTargetIdHex(const FString& HexIn)
	{
		FString Hex = HexIn.TrimStartAndEnd();
		Hex.ReplaceInline(TEXT(" "), TEXT(""));
		if (Hex.IsEmpty() || (Hex.Len() % 2) != 0)
		{
			return FString();
		}
		TArray<uint8> Bytes;
		Bytes.Reserve(Hex.Len() / 2);
		for (int32 i = 0; i < Hex.Len(); i += 2)
		{
			const int32 Hi = FParse::HexDigit(Hex[i]);
			const int32 Lo = FParse::HexDigit(Hex[i + 1]);
			if (Hi < 0 || Lo < 0)
			{
				return FString();
			}
			Bytes.Add(static_cast<uint8>((Hi << 4) | Lo));
		}
		return Utf8BytesToFString(Bytes);
	}

	static FString DecodeTargetIdB64(const FString& B64)
	{
		if (B64.IsEmpty())
		{
			return FString();
		}
		TArray<uint8> Bytes;
		if (!FBase64::Decode(B64, Bytes) || Bytes.Num() == 0)
		{
			return FString();
		}
		return Utf8BytesToFString(Bytes);
	}

	/** 优先 Hex，再 B64，最后 raw targetId（支持中文） */
	static FString ResolveIncomingTargetId(const FString& Hex, const FString& B64, const FString& Raw)
	{
		const FString FromHex = NormalizeFlyToKey(DecodeTargetIdHex(Hex));
		if (!FromHex.IsEmpty())
		{
			return FromHex;
		}
		const FString FromB64 = NormalizeFlyToKey(DecodeTargetIdB64(B64));
		if (!FromB64.IsEmpty())
		{
			return FromB64;
		}
		return NormalizeFlyToKey(Raw);
	}

	/** 设备树中文 label → threeMeshName（键用 UTF-8 Hex 构造，避免 MSVC 源文件中文乱码） */
	static void AppendLabelMeshAliases(const FString& Key, TFunctionRef<void(const FString&)> Add)
	{
		static TMap<FString, FString> LabelToMesh;
		if (LabelToMesh.Num() == 0)
		{
			auto AddPair = [](TMap<FString, FString>& Map, const TCHAR* Hex, const TCHAR* Mesh)
			{
				const FString Label = DecodeTargetIdHex(Hex);
				if (!Label.IsEmpty())
				{
					Map.Add(Label, FString(Mesh));
				}
			};
			AddPair(LabelToMesh, TEXT("e4b8bbe58f98e9ab98e58e8be4bea7e99a94e7a6bbe5bc80e585b3"), TEXT("disconnect_switch_high_01"));
			AddPair(LabelToMesh, TEXT("3123e4b8bbe58f98e58e8be599a8"), TEXT("transformer_01"));
			AddPair(LabelToMesh, TEXT("e4b8bbe58f98e4bd8ee58e8be4bea7e696ade8b7afe599a8"), TEXT("breaker_low_01"));
			AddPair(LabelToMesh, TEXT("e4b8bbe58f98e4b8ade680a7e782b9e68ea5e59cb0e58880e997b8"), TEXT("ground_switch_neutral_01"));
			AddPair(LabelToMesh, TEXT("2331e4b8bbe58f98e58cbae59f9f"), TEXT("main_transformer_area_01"));
			AddPair(LabelToMesh, TEXT("e8bf9be7babfe696ade8b7afe599a8"), TEXT("incoming_breaker"));
			AddPair(LabelToMesh, TEXT("e8bf9be7babfe99a94e7a6bbe5bc80e585b328e4b88a29"), TEXT("up_incoming_disconnect"));
			AddPair(LabelToMesh, TEXT("e8bf9be7babfe99a94e7a6bbe5bc80e585b328e4b88b29"), TEXT("down_incoming_disconnect"));
		}
		if (const FString* Mesh = LabelToMesh.Find(Key))
		{
			Add(*Mesh);
		}
	}

	static bool KeysEqualFlyTo(const FString& A, const FString& B)
	{
		if (A.IsEmpty() || B.IsEmpty())
		{
			return false;
		}
		// 中文：精确匹配；英文：忽略大小写
		if (A.Equals(B, ESearchCase::CaseSensitive))
		{
			return true;
		}
		return A.Equals(B, ESearchCase::IgnoreCase);
	}

	/** EntityId / Tags / Actor Label / 名称包含 / 网格名（含中文与 threeMeshName） */
	static bool ActorMatchesFlyToKey(const AActor* Actor, const FString& Key)
	{
		if (!IsValid(Actor) || Key.IsEmpty())
		{
			return false;
		}

		if (const UUDTEntityComponent* Ent = Actor->FindComponentByClass<UUDTEntityComponent>())
		{
			const FString Eid = NormalizeFlyToKey(Ent->EntityId);
			if (KeysEqualFlyTo(Eid, Key))
			{
				return true;
			}
			if (!Ent->FlyToTag.IsNone()
				&& KeysEqualFlyTo(NormalizeFlyToKey(Ent->FlyToTag.ToString()), Key))
			{
				return true;
			}
		}

		for (const FName& Tag : Actor->Tags)
		{
			if (KeysEqualFlyTo(NormalizeFlyToKey(Tag.ToString()), Key))
			{
				return true;
			}
		}

		if (KeysEqualFlyTo(NormalizeFlyToKey(Actor->GetActorNameOrLabel()), Key))
		{
			return true;
		}
#if WITH_EDITOR
		const FString Label = NormalizeFlyToKey(Actor->GetActorLabel());
		if (KeysEqualFlyTo(Label, Key) || Label.Contains(Key, ESearchCase::CaseSensitive))
		{
			return true;
		}
#endif
		const FString ActorName = Actor->GetName();
		if (KeysEqualFlyTo(ActorName, Key) || ActorName.Contains(Key, ESearchCase::IgnoreCase))
		{
			return true;
		}

		// 网格资源名 / 组件名（设备树 threeMeshName，如 disconnect_switch_high_01）
		TArray<UStaticMeshComponent*> Meshes;
		Actor->GetComponents<UStaticMeshComponent>(Meshes);
		for (const UStaticMeshComponent* MeshComp : Meshes)
		{
			if (!MeshComp)
			{
				continue;
			}
			if (MeshComp->GetName().Contains(Key, ESearchCase::IgnoreCase))
			{
				return true;
			}
			if (const UStaticMesh* Mesh = MeshComp->GetStaticMesh())
			{
				const FString MeshName = Mesh->GetName();
				if (KeysEqualFlyTo(MeshName, Key) || MeshName.Contains(Key, ESearchCase::IgnoreCase))
				{
					return true;
				}
			}
		}

		return false;
	}

	static AActor* FindFlyToTarget(UWorld* World, UUDTEntityRegistry* Registry, const FString& InKey)
	{
		const FString Key = NormalizeFlyToKey(InKey);
		if (Key.IsEmpty())
		{
			return nullptr;
		}

		if (Registry)
		{
			if (AActor* ByStr = Registry->FindActorByKey(Key))
			{
				return ByStr;
			}
			// 注册表键大小写/全角差异：扫字符串表
			TArray<FString> AllKeys;
			Registry->GetAllEntityIdStrings(AllKeys);
			for (const FString& RegKey : AllKeys)
			{
				if (KeysEqualFlyTo(NormalizeFlyToKey(RegKey), Key))
				{
					if (AActor* Hit = Registry->FindActorByKey(RegKey))
					{
						return Hit;
					}
				}
			}
			if (AActor* ByName = Registry->FindActor(FName(*Key)))
			{
				return ByName;
			}
		}

		if (!World)
		{
			return nullptr;
		}

		AActor* Fallback = nullptr;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Actor = *It;
			if (!ActorMatchesFlyToKey(Actor, Key))
			{
				continue;
			}
			if (Registry)
			{
				Registry->RegisterActorByKey(Key, Actor);
			}
			if (Actor->FindComponentByClass<UStaticMeshComponent>())
			{
				return Actor;
			}
			if (!Fallback)
			{
				Fallback = Actor;
			}
		}
		if (Fallback)
		{
			return Fallback;
		}

		for (TActorIterator<APOIActor> It(World); It; ++It)
		{
			APOIActor* POI = *It;
			if (!IsValid(POI))
			{
				continue;
			}
			if (KeysEqualFlyTo(POI->Power.DeviceId, Key)
				|| KeysEqualFlyTo(POI->GetName(), Key)
				|| KeysEqualFlyTo(NormalizeFlyToKey(POI->GetActorNameOrLabel()), Key))
			{
				return POI;
			}
		}

		return nullptr;
	}
}

void UUDTViewHandler::GetSupportedActions(TArray<FName>& OutActions) const
{
	OutActions.Add(UDTActionTypes::ViewControl);
	OutActions.Add(UDTActionTypes::SceneBookmark);
}

FUDTActionResult UUDTViewHandler::HandleAction(const FUDTActionEnvelope& Envelope)
{
	const FName Key(*Envelope.ActionType.ToUpper());
	if (Key == UDTActionTypes::SceneBookmark)
	{
		return HandleSceneBookmark(Envelope);
	}
	return HandleViewControl(Envelope);
}

FUDTActionResult UUDTViewHandler::HandleViewControl(const FUDTActionEnvelope& Envelope)
{
	UUDTCommunicationSubsystem* UDT = GetUDT();
	if (!UDT)
	{
		return FUDTActionResult::Fail(TEXT("UDT subsystem missing"));
	}

	ABPC_Pawn* OrbitPawn = UDT->GetOrbitPawn();
	if (!OrbitPawn)
	{
		UDT->PrintSceneLog(
			TEXT("VIEW"),
			TEXT("无轨道相机 Pawn（请 PIE 运行，GameMode 使用 BPC_Pawn）"),
			FLinearColor(1.f, 0.4f, 0.35f));
		return FUDTActionResult::Fail(TEXT("Orbit pawn missing"));
	}

	const FString ViewType = GetParamString(Envelope, TEXT("viewType"), TEXT("FLY_TO")).ToUpper();
	UUDTEntityRegistry* Registry = UDT->GetRegistry();

	if (ViewType == TEXT("ORBIT_SETTINGS"))
	{
		TOptional<float> PanOpt;
		TOptional<float> RotateOpt;
		TOptional<bool> InvertOpt;
		double PanSpeedVal = 0;
		if (GetParamNumber(Envelope, TEXT("panSpeed"), PanSpeedVal))
		{
			PanOpt = static_cast<float>(PanSpeedVal);
		}
		double RotateSpeedVal = 0;
		if (GetParamNumber(Envelope, TEXT("rotateSpeed"), RotateSpeedVal))
		{
			RotateOpt = static_cast<float>(RotateSpeedVal);
		}
		bool bInvertPan = false;
		if (TryGetParamBool(Envelope, TEXT("invertLeftMousePan"), bInvertPan))
		{
			InvertOpt = bInvertPan;
		}
		OrbitPawn->ApplyOrbitSettingsPartial(PanOpt, RotateOpt, InvertOpt);
		TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();
		Data->SetNumberField(TEXT("panSpeed"), OrbitPawn->GetOrbitPanSpeed());
		Data->SetNumberField(TEXT("rotateSpeed"), OrbitPawn->GetOrbitRotateSpeed());
		Data->SetBoolField(TEXT("invertLeftMousePan"), OrbitPawn->GetOrbitInvertLeftMousePan());
		return FUDTActionResult::Ok(Data);
	}

	if (ViewType == TEXT("RESET") || ViewType == TEXT("HOME"))
	{
		OrbitPawn->ResetToHomeView();
		if (UDT)
		{
			UDT->PrintSceneLog(TEXT("VIEW"), TEXT("RESET → home view"), FLinearColor(0.45f, 0.9f, 0.55f));
		}
		return FUDTActionResult::Ok();
	}

	if (ViewType == TEXT("TOP_DOWN") || ViewType == TEXT("PLAN") || ViewType == TEXT("BIRDEYE"))
	{
		OrbitPawn->FlyToTopDownView();
		if (UDT)
		{
			UDT->PrintSceneLog(TEXT("VIEW"), TEXT("TOP_DOWN → plan view"), FLinearColor(0.45f, 0.9f, 0.55f));
		}
		return FUDTActionResult::Ok();
	}

	if (ViewType == TEXT("FLY_TO_CURSOR"))
	{
		OrbitPawn->FlyToUnderCursor();
		return FUDTActionResult::Ok();
	}

	if (ViewType == TEXT("FLY_TO_POI"))
	{
		const FString PoiId = GetParamString(Envelope, TEXT("poiId"));
		if (!PoiId.IsEmpty())
		{
			if (AActor* Target = FindFlyToTarget(OrbitPawn->GetWorld(), Registry, PoiId))
			{
				OrbitPawn->FlyToActor(Target);
				return FUDTActionResult::Ok();
			}
		}
		return FUDTActionResult::Fail(TEXT("FLY_TO_POI target not found"));
	}

	if (ViewType == TEXT("FLY_TO_TAG"))
	{
		const FString TagStr = GetParamString(Envelope, TEXT("tag"));
		if (TagStr.IsEmpty())
		{
			if (UDT)
			{
				UDT->PrintSceneLog(TEXT("VIEW"), TEXT("FLY_TO_TAG 缺少 tag"), FLinearColor(1.f, 0.4f, 0.35f));
			}
			return FUDTActionResult::Fail(TEXT("Missing tag"));
		}

		AActor* Found = FindFlyToTarget(OrbitPawn->GetWorld(), Registry, TagStr);
		if (Found)
		{
			OrbitPawn->FlyToActor(Found);
			if (UDT)
			{
				UDT->PrintSceneLog(
					TEXT("VIEW"),
					FString::Printf(TEXT("FLY_TO_TAG %s → %s"), *TagStr, *Found->GetActorNameOrLabel()),
					FLinearColor(0.4f, 0.95f, 0.55f));
			}
			TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();
			Data->SetStringField(TEXT("tag"), TagStr);
			Data->SetStringField(TEXT("actor"), Found->GetName());
			return FUDTActionResult::Ok(Data);
		}
		if (UDT)
		{
			UDT->PrintSceneLog(
				TEXT("VIEW"),
				FString::Printf(
					TEXT("FLY_TO_TAG 未找到「%s」。请设 EntityId / Actor Label / Tags 与 tag 一致（支持中文）"),
					*TagStr),
				FLinearColor(1.f, 0.45f, 0.35f));
		}
		return FUDTActionResult::Fail(TEXT("FLY_TO_TAG target not found"));
	}

	// FLY_TO：中文 label + deviceId + threeMeshName 多键尝试（设备树三者常不一致）
	TArray<FString> CandidateKeys;
	auto AddCandidate = [&CandidateKeys](const FString& In)
	{
		const FString K = NormalizeFlyToKey(In);
		if (K.IsEmpty())
		{
			return;
		}
		for (const FString& Existing : CandidateKeys)
		{
			if (KeysEqualFlyTo(Existing, K))
			{
				return;
			}
		}
		CandidateKeys.Add(K);
	};

	AddCandidate(ResolveIncomingTargetId(
		GetParamString(Envelope, TEXT("targetIdHex")),
		GetParamString(Envelope, TEXT("targetIdB64")),
		GetParamString(Envelope, TEXT("targetId"))));
	AddCandidate(GetParamString(Envelope, TEXT("deviceId")));
	AddCandidate(GetParamString(Envelope, TEXT("meshName")));
	AddCandidate(GetParamString(Envelope, TEXT("threeMeshName")));

	// 中文 label → 设备树 threeMeshName 别名（即使 Web 未带 meshName）
	{
		const TArray<FString> Snapshot = CandidateKeys;
		for (const FString& K : Snapshot)
		{
			AppendLabelMeshAliases(K, AddCandidate);
		}
	}

	FString TriedLog;
	for (const FString& TargetId : CandidateKeys)
	{
		if (!TriedLog.IsEmpty())
		{
			TriedLog += TEXT(" | ");
		}
		TriedLog += TargetId;

		if (UDT)
		{
			UDT->PrintSceneLog(
				TEXT("VIEW"),
				FString::Printf(TEXT("FLY_TO try「%s」"), *TargetId),
				FLinearColor(0.55f, 0.85f, 1.f));
		}
		if (AActor* Target = FindFlyToTarget(OrbitPawn->GetWorld(), Registry, TargetId))
		{
			OrbitPawn->FlyToActor(Target);
			if (UDT)
			{
				UDT->PrintSceneLog(
					TEXT("VIEW"),
					FString::Printf(TEXT("FLY_TO %s → %s"), *TargetId, *Target->GetActorNameOrLabel()),
					FLinearColor(0.4f, 0.95f, 0.55f));
			}
			TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();
			Data->SetStringField(TEXT("targetId"), TargetId);
			Data->SetStringField(TEXT("actor"), Target->GetName());
			return FUDTActionResult::Ok(Data);
		}

		if (Registry)
		{
			FVector Loc;
			if (Registry->FindLocationByKey(TargetId, Loc))
			{
				OrbitPawn->FlyToLocation(Loc);
				TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();
				Data->SetStringField(TEXT("targetId"), TargetId);
				return FUDTActionResult::Ok(Data);
			}
		}
	}

	double X = 0, Y = 0, Z = 0;
	const bool bHasX = GetParamNumber(Envelope, TEXT("x"), X);
	const bool bHasY = GetParamNumber(Envelope, TEXT("y"), Y);
	const bool bHasZ = GetParamNumber(Envelope, TEXT("z"), Z);
	if (bHasX && bHasY)
	{
		if (!bHasZ)
		{
			Z = OrbitPawn->GetActorLocation().Z;
		}
		OrbitPawn->FlyToLocation(FVector(X, Y, Z));
		return FUDTActionResult::Ok();
	}

	if (CandidateKeys.Num() > 0 && UDT)
	{
		UDT->PrintSceneLog(
			TEXT("VIEW"),
			FString::Printf(
				TEXT("FLY_TO 未找到。已试：%s。请设 EntityId=中文名，或 Actor/网格名含 threeMeshName（如 disconnect_switch_high_01）"),
				*TriedLog),
			FLinearColor(1.f, 0.45f, 0.35f));
	}
	return FUDTActionResult::Fail(TEXT("VIEW_CONTROL target not found"));
}

FUDTActionResult UUDTViewHandler::HandleSceneBookmark(const FUDTActionEnvelope& Envelope)
{
	UUDTCommunicationSubsystem* UDT = GetUDT();
	if (!UDT)
	{
		return FUDTActionResult::Fail(TEXT("UDT subsystem missing"));
	}

	ABPC_Pawn* OrbitPawn = UDT->GetOrbitPawn();
	UUDTEntityRegistry* Registry = UDT->GetRegistry();
	if (!OrbitPawn || !Registry)
	{
		return FUDTActionResult::Fail(TEXT("Pawn/registry missing"));
	}

	const FString BookmarkType = GetParamString(Envelope, TEXT("bookmarkType"), TEXT("JUMP")).ToUpper();
	const FString BookmarkId = GetParamString(Envelope, TEXT("bookmarkId"));
	if (BookmarkId.IsEmpty())
	{
		return FUDTActionResult::Fail(TEXT("Missing bookmarkId"));
	}

	if (BookmarkType == TEXT("JUMP"))
	{
		const FName Id(*BookmarkId);
		if (AActor* Actor = Registry->FindActor(Id))
		{
			OrbitPawn->FlyToActor(Actor);
			return FUDTActionResult::Ok();
		}
		FVector Loc;
		if (Registry->FindLocation(Id, Loc))
		{
			OrbitPawn->FlyToLocation(Loc);
			return FUDTActionResult::Ok();
		}
		return FUDTActionResult::Fail(TEXT("Bookmark not registered"));
	}

	return FUDTActionResult::Fail(TEXT("Unsupported bookmarkType"));
}
