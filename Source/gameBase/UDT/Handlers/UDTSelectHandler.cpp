#include "UDTSelectHandler.h"

#include "BPC_Pawn.h"
#include "POIActor.h"
#include "POIMarkerCategorySettings.h"
#include "UDTCommunicationSubsystem.h"
#include "UDTEntityComponent.h"
#include "UDTEntityRegistry.h"
#include "Components/MeshComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Misc/Parse.h"

static FLinearColor ParseHexColor(const FString& Hex, const FLinearColor& Fallback)
{
	FString S = Hex.TrimStartAndEnd();
	if (S.StartsWith(TEXT("#")))
	{
		S.RightChopInline(1);
	}
	if (S.Len() >= 6)
	{
		return FLinearColor(FColor::FromHex(S));
	}
	return Fallback;
}

namespace
{
	static FString Utf8HexToFString(const FString& HexIn)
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
		FUTF8ToTCHAR Conv(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
		return FString(Conv.Length(), Conv.Get());
	}

	static bool JsonValueAsBool(const TSharedPtr<FJsonValue>& Value, bool& Out)
	{
		if (!Value.IsValid())
		{
			return false;
		}
		if (Value->Type == EJson::Boolean)
		{
			Out = Value->AsBool();
			return true;
		}
		if (Value->Type == EJson::Number)
		{
			Out = !FMath::IsNearlyZero(Value->AsNumber());
			return true;
		}
		if (Value->Type == EJson::String)
		{
			const FString T = Value->AsString().TrimStartAndEnd().ToLower();
			if (T == TEXT("true") || T == TEXT("1") || T == TEXT("yes") || T == TEXT("on"))
			{
				Out = true;
				return true;
			}
			if (T == TEXT("false") || T == TEXT("0") || T == TEXT("no") || T == TEXT("off"))
			{
				Out = false;
				return true;
			}
		}
		return false;
	}
}

void UUDTSelectHandler::GetSupportedActions(TArray<FName>& OutActions) const
{
	OutActions.Add(UDTActionTypes::ElementSelect);
	OutActions.Add(UDTActionTypes::ModelHighlight);
	OutActions.Add(UDTActionTypes::LabelManage);
	OutActions.Add(UDTActionTypes::DeviceDetail);
	OutActions.Add(UDTActionTypes::AlarmHandle);
}

FUDTActionResult UUDTSelectHandler::HandleAction(const FUDTActionEnvelope& Envelope)
{
	UUDTCommunicationSubsystem* UDT = GetUDT();
	UUDTEntityRegistry* Registry = UDT ? UDT->GetRegistry() : nullptr;
	if (!UDT || !Registry)
	{
		return FUDTActionResult::Fail(TEXT("UDT/registry missing"));
	}

	const FName Key(*Envelope.ActionType.ToUpper());
	TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();

	if (Key == UDTActionTypes::ElementSelect)
	{
		const FString ElementId = GetParamString(Envelope, TEXT("elementId"));
		const FString ElementType = GetParamString(Envelope, TEXT("elementType"), TEXT("DEVICE"));
		if (ElementId.IsEmpty())
		{
			return FUDTActionResult::Fail(TEXT("Missing elementId"));
		}

		const FName Id(*ElementId);
		Registry->SetSelected(Id);
		Registry->SetHighlight(Id, true, FLinearColor::Yellow);

		if (AActor* Actor = Registry->FindActor(Id))
		{
			if (ABPC_Pawn* Pawn = UDT->GetOrbitPawn())
			{
				Pawn->FlyToActor(Actor);
			}
		}

		Data->SetStringField(TEXT("elementId"), ElementId);
		Data->SetStringField(TEXT("elementType"), ElementType);
		UDT->EmitEvent(UDTEventTypes::SelectionChanged, Data);
		return FUDTActionResult::Ok(Data);
	}

	if (Key == UDTActionTypes::ModelHighlight)
	{
		const FString TargetId = GetParamString(Envelope, TEXT("targetId"));
		if (TargetId.IsEmpty())
		{
			return FUDTActionResult::Fail(TEXT("Missing targetId"));
		}

		const FName Id(*TargetId);
		AActor* TargetActor = Registry->FindActor(Id);

		// Registry miss: scan scene UDT components (BeginPlay 未注册时仍可高亮)
		if (!TargetActor && UDT->GetWorld())
		{
			for (TActorIterator<AActor> It(UDT->GetWorld()); It; ++It)
			{
				UUDTEntityComponent* Comp = It->FindComponentByClass<UUDTEntityComponent>();
				if (!Comp || Comp->EntityId.IsEmpty() || !Comp->EntityId.Equals(TargetId, ESearchCase::IgnoreCase))
				{
					continue;
				}
				TargetActor = *It;
				Registry->RegisterActor(Id, TargetActor);
				UDT->PrintSceneLog(
					TEXT("HIGHLIGHT"),
					FString::Printf(TEXT("lazy-register %s -> %s"), *TargetId, *TargetActor->GetActorLabel()),
					FLinearColor(1.f, 0.9f, 0.3f));
				break;
			}
		}

		UUDTEntityComponent* Ent =
			TargetActor ? TargetActor->FindComponentByClass<UUDTEntityComponent>() : nullptr;

		if (Ent && !Ent->bHighlightable)
		{
			return FUDTActionResult::Fail(TEXT("Target not highlightable"));
		}

		FString HighlightType = GetParamString(Envelope, TEXT("highlightType"));
		if (HighlightType.IsEmpty())
		{
			HighlightType = Ent ? Ent->GetDefaultHighlightTypeString() : TEXT("BLINK");
		}
		HighlightType = HighlightType.ToUpper();

		// shaderEffect：Web 优先；否则用业务设置 DefaultShaderEffect
		FString ShaderEffectStr = GetParamString(Envelope, TEXT("shaderEffect"));
		EUDTHighlightShaderEffect ShaderEffect = EUDTHighlightShaderEffect::EmissiveGlow;
		if (ShaderEffectStr.IsEmpty())
		{
			if (Ent)
			{
				ShaderEffect = Ent->DefaultShaderEffect;
			}
			else if (HighlightType == TEXT("BLINK"))
			{
				ShaderEffect = EUDTHighlightShaderEffect::Pulse;
			}
			ShaderEffectStr = UUDTEntityComponent::ShaderEffectToString(ShaderEffect);
		}
		else
		{
			ShaderEffect = UUDTEntityComponent::ParseShaderEffect(ShaderEffectStr);
			ShaderEffectStr = UUDTEntityComponent::ShaderEffectToString(ShaderEffect);
		}

		FString ColorStr = GetParamString(Envelope, TEXT("color"));
		if (ColorStr.IsEmpty())
		{
			ColorStr = Ent ? Ent->GetDefaultHighlightColorHex() : TEXT("#FF0000");
		}
		const FLinearColor FallbackColor =
			Ent ? Ent->DefaultHighlightColor : FLinearColor::Red;

		const bool bClear = HighlightType == TEXT("CLEAR") || HighlightType == TEXT("OFF");
		const FLinearColor Color = ParseHexColor(ColorStr, FallbackColor);
		if (!TargetActor)
		{
			UDT->PrintSceneLog(
				TEXT("HIGHLIGHT"),
				FString::Printf(
					TEXT("FAIL targetId=%s not found. Set 业务设置 EntityId + PIE run."),
					*TargetId),
				FLinearColor(1.f, 0.35f, 0.3f));
			return FUDTActionResult::Fail(TEXT("targetId not registered (PIE + 业务设置 EntityId)"));
		}

		Registry->SetHighlight(Id, !bClear, Color, ShaderEffect);
		Data->SetStringField(TEXT("targetId"), TargetId);
		Data->SetStringField(TEXT("highlightType"), HighlightType);
		Data->SetStringField(TEXT("shaderEffect"), ShaderEffectStr);
		Data->SetStringField(TEXT("color"), ColorStr);

		int32 MeshCount = 0;
		TArray<UMeshComponent*> Meshes;
		TargetActor->GetComponents<UMeshComponent>(Meshes);
		MeshCount = Meshes.Num();

		UDT->PrintSceneLog(
			TEXT("HIGHLIGHT"),
			FString::Printf(
				TEXT("%s id=%s effect=%s color=%s actor=%s meshes=%d"),
				bClear ? TEXT("CLEAR") : TEXT("ON"),
				*TargetId,
				*ShaderEffectStr,
				*ColorStr,
				*TargetActor->GetActorLabel(),
				MeshCount),
			bClear ? FLinearColor(0.7f, 0.7f, 0.7f) : Color);
		return FUDTActionResult::Ok(Data);
	}

	if (Key == UDTActionTypes::LabelManage)
	{
		const FString LabelOperate = GetParamString(Envelope, TEXT("labelOperate"), TEXT("FILTER")).ToUpper();
		const TSharedPtr<FJsonObject> Params = GetParams(Envelope);

		UE_LOG(LogTemp, Display, TEXT("[POI] LABEL_MANAGE op=%s"), *LabelOperate);

		// Web 拉取工程「POI业务类别」列表，回显到标记筛选菜单
		if (LabelOperate == TEXT("GET_CATEGORIES") || LabelOperate == TEXT("LIST_CATEGORIES"))
		{
			const TArray<FString> Categories = UPOIMarkerCategorySettings::GetCategoryList();
			TArray<TSharedPtr<FJsonValue>> CatArr;
			CatArr.Reserve(Categories.Num());
			for (const FString& Cat : Categories)
			{
				if (!Cat.TrimStartAndEnd().IsEmpty())
				{
					CatArr.Add(MakeShared<FJsonValueString>(Cat));
				}
			}
			Data->SetStringField(TEXT("labelOperate"), TEXT("GET_CATEGORIES"));
			Data->SetArrayField(TEXT("categories"), CatArr);
			return FUDTActionResult::Ok(Data);
		}

		TMap<FString, bool> LayerStates;
		if (Params.IsValid())
		{
			// 优先：layerList[{nameHex,enabled}] —— 纯 ASCII，像素流中文最稳
			const TArray<TSharedPtr<FJsonValue>>* LayerList = nullptr;
			if (Params->TryGetArrayField(TEXT("layerList"), LayerList) && LayerList)
			{
				for (const TSharedPtr<FJsonValue>& Item : *LayerList)
				{
					if (!Item.IsValid() || Item->Type != EJson::Object)
					{
						continue;
					}
					const TSharedPtr<FJsonObject> Obj = Item->AsObject();
					if (!Obj.IsValid())
					{
						continue;
					}
					FString NameHex;
					Obj->TryGetStringField(TEXT("nameHex"), NameHex);
					FString LayerName = Utf8HexToFString(NameHex);
					if (LayerName.IsEmpty())
					{
						Obj->TryGetStringField(TEXT("name"), LayerName);
						LayerName = LayerName.TrimStartAndEnd();
					}
					if (LayerName.IsEmpty())
					{
						continue;
					}
					bool bEnabled = false;
					if (!Obj->TryGetBoolField(TEXT("enabled"), bEnabled))
					{
						double Num = 0.0;
						if (Obj->TryGetNumberField(TEXT("enabled"), Num))
						{
							bEnabled = !FMath::IsNearlyZero(Num);
						}
					}
					LayerStates.Add(LayerName, bEnabled);
				}
			}

			// 兼容旧格式：layers 对象（中文 key 在 PS 下常乱码，仅作回退）
			if (LayerStates.Num() == 0)
			{
				const TSharedPtr<FJsonObject>* LayersObj = nullptr;
				if (Params->TryGetObjectField(TEXT("layers"), LayersObj) && LayersObj && LayersObj->IsValid())
				{
					for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*LayersObj)->Values)
					{
						bool bEnabled = false;
						JsonValueAsBool(Pair.Value, bEnabled);
						LayerStates.Add(Pair.Key, bEnabled);
					}
				}
			}
		}

		if (LabelOperate == TEXT("SET_LAYER") || LayerStates.Num() > 0)
		{
			if (LayerStates.Num() == 0)
			{
				FString SingleLayer = GetParamString(Envelope, TEXT("layer"));
				const FString LayerHex = GetParamString(Envelope, TEXT("layerHex"));
				if (!LayerHex.IsEmpty())
				{
					const FString Decoded = Utf8HexToFString(LayerHex);
					if (!Decoded.IsEmpty())
					{
						SingleLayer = Decoded;
					}
				}
				bool bEnabled = GetParamBool(Envelope, TEXT("enabled"), true);
				if (!SingleLayer.IsEmpty())
				{
					LayerStates.Add(SingleLayer, bEnabled);
				}
			}

			const bool bShowAll = GetParamBool(Envelope, TEXT("showAll"), false);
			UWorld* PlayWorld = UDT->GetPlayWorld();
			FString LayerDump;
			for (const TPair<FString, bool>& Pair : LayerStates)
			{
				LayerDump += FString::Printf(TEXT("%s=%d;"), *Pair.Key, Pair.Value ? 1 : 0);
			}
			UE_LOG(LogTemp, Display,
				TEXT("[POI] SET_LAYER showAll=%d layers=%d world=%s dump=[%s]"),
				bShowAll ? 1 : 0,
				LayerStates.Num(),
				PlayWorld ? *PlayWorld->GetName() : TEXT("null"),
				*LayerDump);
			APOIActor::ApplyMarkerLayerVisibilityToWorld(PlayWorld, LayerStates, bShowAll);

			TSharedRef<FJsonObject> LayersEcho = MakeShared<FJsonObject>();
			for (const TPair<FString, bool>& Pair : LayerStates)
			{
				LayersEcho->SetBoolField(Pair.Key, Pair.Value);
			}
			Data->SetStringField(TEXT("labelOperate"), TEXT("SET_LAYER"));
			Data->SetBoolField(TEXT("showAll"), bShowAll);
			Data->SetObjectField(TEXT("layers"), LayersEcho);
			Data->SetNumberField(TEXT("layerCount"), LayerStates.Num());
			return FUDTActionResult::Ok(Data);
		}

		FString LabelType = GetParamString(Envelope, TEXT("labelType"), TEXT("ALL")).ToUpper();
		if (LabelType.IsEmpty())
		{
			LabelType = TEXT("ALL");
		}

		if (LabelOperate == TEXT("CLEAR") || LabelOperate == TEXT("SHOW_ALL"))
		{
			LabelType = TEXT("ALL");
		}

		bool bShowCamera = true;
		bool bShowInterest = true;
		const bool bHasShowCamera = TryGetParamBool(Envelope, TEXT("showCamera"), bShowCamera);
		const bool bHasShowInterest = TryGetParamBool(Envelope, TEXT("showInterest"), bShowInterest);
		const bool bUseIndependentVis =
			bHasShowCamera
			|| bHasShowInterest
			|| LabelOperate == TEXT("SET_VIS")
			|| LabelOperate == TEXT("TOGGLE");

		if (!bUseIndependentVis)
		{
			if (LabelType == TEXT("CAMERA") || LabelType == TEXT("CAM"))
			{
				bShowCamera = true;
				bShowInterest = false;
			}
			else if (LabelType == TEXT("INTEREST") || LabelType == TEXT("POI") || LabelType == TEXT("POINT"))
			{
				bShowCamera = false;
				bShowInterest = true;
			}
			else
			{
				bShowCamera = true;
				bShowInterest = true;
				LabelType = TEXT("ALL");
			}
		}

		Registry->SetActiveLabelFilter(
			(bShowCamera && bShowInterest) ? NAME_None
			: (!bShowCamera && bShowInterest) ? FName(TEXT("INTEREST"))
			: (bShowCamera && !bShowInterest) ? FName(TEXT("CAMERA"))
			: FName(TEXT("NONE")));

		APOIActor::ApplyMarkerVisibilityToWorld(UDT->GetPlayWorld(), bShowCamera, bShowInterest);

		Data->SetStringField(TEXT("labelOperate"), LabelOperate);
		Data->SetStringField(TEXT("labelType"), LabelType);
		Data->SetBoolField(TEXT("showCamera"), bShowCamera);
		Data->SetBoolField(TEXT("showInterest"), bShowInterest);
		return FUDTActionResult::Ok(Data);
	}

	if (Key == UDTActionTypes::DeviceDetail)
	{
		const FString DeviceId = GetParamString(Envelope, TEXT("deviceId"));
		const FString PopupType = GetParamString(Envelope, TEXT("popupType"), TEXT("DOUBLE_CLICK"));
		if (DeviceId.IsEmpty())
		{
			return FUDTActionResult::Fail(TEXT("Missing deviceId"));
		}

		const FName Id(*DeviceId);
		Registry->SetSelected(Id);
		Registry->SetHighlight(Id, true, FLinearColor(0.2f, 0.6f, 1.f));
		FVector WorldLoc = FVector::ZeroVector;
		if (AActor* Actor = Registry->FindActor(Id))
		{
			WorldLoc = Actor->GetActorLocation();
			if (ABPC_Pawn* Pawn = UDT->GetOrbitPawn())
			{
				Pawn->FlyToActor(Actor);
			}
		}
		else
		{
			Registry->FindLocation(Id, WorldLoc);
		}

		// UE 只定位；详情由 Web 拉业务 API
		UDT->EmitElementClick(Id, PopupType.Equals(TEXT("DOUBLE_CLICK"), ESearchCase::IgnoreCase), WorldLoc);
		Data->SetStringField(TEXT("deviceId"), DeviceId);
		Data->SetStringField(TEXT("popupType"), PopupType);
		return FUDTActionResult::Ok(Data);
	}

	if (Key == UDTActionTypes::AlarmHandle)
	{
		const FString AlarmId = GetParamString(Envelope, TEXT("alarmId"));
		const FString AlarmType = GetParamString(Envelope, TEXT("alarmType"), TEXT("DETAIL")).ToUpper();
		const FString TargetId = GetParamString(Envelope, TEXT("targetId"), AlarmId);
		if (AlarmId.IsEmpty())
		{
			return FUDTActionResult::Fail(TEXT("Missing alarmId"));
		}

		if (!TargetId.IsEmpty())
		{
			Registry->SetHighlight(FName(*TargetId), true, FLinearColor::Red);
			if (AActor* Actor = Registry->FindActor(FName(*TargetId)))
			{
				if (ABPC_Pawn* Pawn = UDT->GetOrbitPawn())
				{
					Pawn->FlyToActor(Actor);
				}
			}
		}

		Data->SetStringField(TEXT("alarmId"), AlarmId);
		Data->SetStringField(TEXT("alarmType"), AlarmType);
		Data->SetStringField(TEXT("targetId"), TargetId);
		return FUDTActionResult::Ok(Data);
	}

	return FUDTActionResult::Fail(TEXT("Unknown select action"));
}
