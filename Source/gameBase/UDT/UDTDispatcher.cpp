#include "UDTDispatcher.h"

#include "UDTActionHandler.h"
#include "UDTCommunicationSubsystem.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

void UUDTDispatcher::Initialize(UUDTCommunicationSubsystem* InSubsystem)
{
	Subsystem = InSubsystem;
}

void UUDTDispatcher::RegisterHandler(UUDTActionHandler* Handler)
{
	if (!Handler)
	{
		return;
	}

	Handler->InitializeHandler(Subsystem.Get());

	TArray<FName> Actions;
	Handler->GetSupportedActions(Actions);
	for (const FName& Action : Actions)
	{
		Handlers.Add(Action, Handler);
	}
}

void UUDTDispatcher::DispatchRaw(const FString& Descriptor)
{
	if (Descriptor.IsEmpty() || !Subsystem.IsValid())
	{
		return;
	}

	FUDTActionEnvelope Envelope;
	FString ParseError;
	if (!ParseEnvelope(Descriptor, Envelope, ParseError))
	{
		FUDTActionEnvelope ErrEnv;
		ErrEnv.ActionType = TEXT("unknown");
		ErrEnv.ActionId = TEXT("");
		ErrEnv.SceneId = Subsystem->GetActiveSceneId();
		EmitActionResult(ErrEnv, FUDTActionResult::Fail(ParseError));
		return;
	}

	if (!Envelope.SceneId.IsEmpty())
	{
		Subsystem->SetActiveSceneId(Envelope.SceneId);
	}
	else
	{
		Envelope.SceneId = Subsystem->GetActiveSceneId();
	}

	const FName ActionKey(*Envelope.ActionType.ToUpper());
	TObjectPtr<UUDTActionHandler>* Found = Handlers.Find(ActionKey);
	if (!Found || !IsValid(*Found))
	{
		EmitActionResult(Envelope, FUDTActionResult::Fail(FString::Printf(TEXT("Unsupported actionType: %s"), *Envelope.ActionType)));
		return;
	}

	const FUDTActionResult Result = (*Found)->HandleAction(Envelope);
	EmitActionResult(Envelope, Result);
}

bool UUDTDispatcher::ParseEnvelope(const FString& Descriptor, FUDTActionEnvelope& OutEnvelope, FString& OutError) const
{
	TSharedPtr<FJsonObject> Json;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Descriptor);
	if (!FJsonSerializer::Deserialize(Reader, Json) || !Json.IsValid())
	{
		// 纯字符串 → 视为 VIEW_CONTROL targetId
		OutEnvelope.ActionType = UDTActionTypes::ViewControl.ToString();
		OutEnvelope.ActionId = FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensLower);
		OutEnvelope.SceneId = Subsystem.IsValid() ? Subsystem->GetActiveSceneId() : FString();
		OutEnvelope.Params = MakeShared<FJsonObject>();
		OutEnvelope.Params->SetStringField(TEXT("targetId"), Descriptor);
		OutEnvelope.Params->SetStringField(TEXT("viewType"), TEXT("FLY_TO"));
		return true;
	}

	OutEnvelope.Raw = Json;
	Json->TryGetStringField(TEXT("actionId"), OutEnvelope.ActionId);
	Json->TryGetStringField(TEXT("sceneId"), OutEnvelope.SceneId);

	FString ActionType;
	if (Json->TryGetStringField(TEXT("actionType"), ActionType) && !ActionType.IsEmpty())
	{
		OutEnvelope.ActionType = ActionType;
		const TSharedPtr<FJsonObject>* ParamsObj = nullptr;
		if (Json->TryGetObjectField(TEXT("params"), ParamsObj) && ParamsObj && ParamsObj->IsValid())
		{
			OutEnvelope.Params = *ParamsObj;
		}
		else
		{
			OutEnvelope.Params = MakeShared<FJsonObject>();
		}
		if (OutEnvelope.ActionId.IsEmpty())
		{
			OutEnvelope.ActionId = FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensLower);
		}
		return true;
	}

	if (TryParseLegacyCmd(Json, OutEnvelope))
	{
		return true;
	}

	OutError = TEXT("Missing actionType / unsupported legacy cmd");
	return false;
}

bool UUDTDispatcher::TryParseLegacyCmd(const TSharedPtr<FJsonObject>& Json, FUDTActionEnvelope& OutEnvelope) const
{
	FString Cmd;
	if (!Json->TryGetStringField(TEXT("cmd"), Cmd))
	{
		Json->TryGetStringField(TEXT("type"), Cmd);
	}
	if (Cmd.IsEmpty())
	{
		return false;
	}

	Cmd = Cmd.ToLower();
	OutEnvelope.ActionId = FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensLower);
	OutEnvelope.SceneId = Subsystem.IsValid() ? Subsystem->GetActiveSceneId() : FString();
	OutEnvelope.Params = MakeShared<FJsonObject>();
	OutEnvelope.Raw = Json;

	if (Cmd == TEXT("flyto") || Cmd == TEXT("fly_to") || Cmd == TEXT("flytolocation"))
	{
		OutEnvelope.ActionType = UDTActionTypes::ViewControl.ToString();
		OutEnvelope.Params->SetStringField(TEXT("viewType"), TEXT("FLY_TO"));

		FString TargetId;
		if (Json->TryGetStringField(TEXT("targetId"), TargetId) || Json->TryGetStringField(TEXT("id"), TargetId))
		{
			OutEnvelope.Params->SetStringField(TEXT("targetId"), TargetId);
		}
		double X = 0, Y = 0, Z = 0;
		if (Json->TryGetNumberField(TEXT("x"), X))
		{
			OutEnvelope.Params->SetNumberField(TEXT("x"), X);
		}
		if (Json->TryGetNumberField(TEXT("y"), Y))
		{
			OutEnvelope.Params->SetNumberField(TEXT("y"), Y);
		}
		if (Json->TryGetNumberField(TEXT("z"), Z))
		{
			OutEnvelope.Params->SetNumberField(TEXT("z"), Z);
		}
		return true;
	}

	if (Cmd == TEXT("flytocursor") || Cmd == TEXT("dblclick") || Cmd == TEXT("doubleclick"))
	{
		OutEnvelope.ActionType = UDTActionTypes::ViewControl.ToString();
		OutEnvelope.Params->SetStringField(TEXT("viewType"), TEXT("FLY_TO_CURSOR"));
		return true;
	}

	if (Cmd == TEXT("flytopoi") || Cmd == TEXT("fly_to_poi"))
	{
		OutEnvelope.ActionType = UDTActionTypes::ViewControl.ToString();
		OutEnvelope.Params->SetStringField(TEXT("viewType"), TEXT("FLY_TO_POI"));
		FString PoiId;
		if (Json->TryGetStringField(TEXT("id"), PoiId) || Json->TryGetStringField(TEXT("deviceId"), PoiId)
			|| Json->TryGetStringField(TEXT("targetId"), PoiId))
		{
			OutEnvelope.Params->SetStringField(TEXT("targetId"), PoiId);
		}
		return true;
	}

	if (Cmd == TEXT("flytotag") || Cmd == TEXT("fly_to_tag"))
	{
		OutEnvelope.ActionType = UDTActionTypes::ViewControl.ToString();
		OutEnvelope.Params->SetStringField(TEXT("viewType"), TEXT("FLY_TO_TAG"));
		FString Tag;
		Json->TryGetStringField(TEXT("tag"), Tag);
		OutEnvelope.Params->SetStringField(TEXT("tag"), Tag);
		return true;
	}

	if (Cmd == TEXT("devicestatus") || Cmd == TEXT("device_status") || Cmd == TEXT("setstatus"))
	{
		OutEnvelope.ActionType = UDTActionTypes::DeviceStatus.ToString();
		FString DeviceId;
		if (Json->TryGetStringField(TEXT("deviceId"), DeviceId) || Json->TryGetStringField(TEXT("id"), DeviceId))
		{
			OutEnvelope.Params->SetStringField(TEXT("deviceId"), DeviceId);
		}
		FString Status;
		if (Json->TryGetStringField(TEXT("status"), Status) || Json->TryGetStringField(TEXT("powerStatus"), Status))
		{
			OutEnvelope.Params->SetStringField(TEXT("status"), Status);
		}
		bool bEnergized = true;
		if (Json->TryGetBoolField(TEXT("energized"), bEnergized))
		{
			OutEnvelope.Params->SetBoolField(TEXT("energized"), bEnergized);
		}
		double Load = 0.0;
		if (Json->TryGetNumberField(TEXT("loadPercent"), Load))
		{
			OutEnvelope.Params->SetNumberField(TEXT("loadPercent"), Load);
		}
		return true;
	}

	return false;
}

void UUDTDispatcher::EmitActionResult(const FUDTActionEnvelope& Envelope, const FUDTActionResult& Result)
{
	if (!Subsystem.IsValid())
	{
		return;
	}

	TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
	Obj->SetStringField(TEXT("eventType"), UDTEventTypes::ActionResult);
	Obj->SetStringField(TEXT("actionId"), Envelope.ActionId);
	Obj->SetStringField(TEXT("actionType"), Envelope.ActionType);
	Obj->SetStringField(TEXT("sceneId"), Envelope.SceneId);
	Obj->SetBoolField(TEXT("ok"), Result.bOk);
	if (!Result.bOk)
	{
		Obj->SetStringField(TEXT("error"), Result.Error);
	}
	if (Result.Data.IsValid())
	{
		Obj->SetObjectField(TEXT("data"), Result.Data);
	}

	FString Payload;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Payload);
	FJsonSerializer::Serialize(Obj, Writer);
	Subsystem->SendToWeb(Payload);
}
