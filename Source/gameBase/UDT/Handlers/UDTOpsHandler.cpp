#include "UDTOpsHandler.h"

#include "BPC_Pawn.h"
#include "UDTCommunicationSubsystem.h"
#include "UDTEntityRegistry.h"
#include "UDTWeatherBridge.h"
#include "GameFramework/Actor.h"

void UUDTOpsHandler::GetSupportedActions(TArray<FName>& OutActions) const
{
	OutActions.Add(UDTActionTypes::Maintenance);
	OutActions.Add(UDTActionTypes::FaultSimulate);
	OutActions.Add(UDTActionTypes::SceneExtend);
	OutActions.Add(UDTActionTypes::ResourceRelease);
}

FUDTActionResult UUDTOpsHandler::HandleAction(const FUDTActionEnvelope& Envelope)
{
	UUDTCommunicationSubsystem* UDT = GetUDT();
	if (!UDT)
	{
		return FUDTActionResult::Fail(TEXT("UDT missing"));
	}

	const FName Key(*Envelope.ActionType.ToUpper());
	TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();

	if (Key == UDTActionTypes::Maintenance)
	{
		const FString StepType = GetParamString(Envelope, TEXT("stepType"), TEXT("PREVIEW"));
		const FString TaskId = GetParamString(Envelope, TEXT("taskId"));
		UDT->LastMaintenanceTaskId = TaskId;
		Data->SetStringField(TEXT("stepType"), StepType);
		Data->SetStringField(TEXT("taskId"), TaskId);
		return FUDTActionResult::Ok(Data);
	}

	if (Key == UDTActionTypes::FaultSimulate)
	{
		const FString SimulateType = GetParamString(Envelope, TEXT("simulateType"), TEXT("FAULT"));
		const FString TargetId = GetParamString(Envelope, TEXT("targetId"));
		const FString FaultCode = GetParamString(Envelope, TEXT("faultCode"));
		UDT->LastFaultCode = FaultCode;

		if (!TargetId.IsEmpty() && UDT->GetRegistry())
		{
			UDT->GetRegistry()->SetHighlight(FName(*TargetId), SimulateType != TEXT("CLEAR"), FLinearColor(1.f, 0.4f, 0.f));
			if (AActor* Actor = UDT->GetRegistry()->FindActor(FName(*TargetId)))
			{
				if (ABPC_Pawn* Pawn = UDT->GetOrbitPawn())
				{
					Pawn->FlyToActor(Actor);
				}
			}
		}

		Data->SetStringField(TEXT("simulateType"), SimulateType);
		Data->SetStringField(TEXT("targetId"), TargetId);
		Data->SetStringField(TEXT("faultCode"), FaultCode);
		return FUDTActionResult::Ok(Data);
	}

	if (Key == UDTActionTypes::SceneExtend)
	{
		const FString ExtendType = GetParamString(Envelope, TEXT("extendType"), TEXT("WEATHER")).ToUpper();
		Data->SetStringField(TEXT("extendType"), ExtendType);

		if (ExtendType == TEXT("WEATHER"))
		{
			FUDTWeatherApplyParams WeatherParams;
			WeatherParams.WeatherPreset = GetParamString(Envelope, TEXT("weather"));
			WeatherParams.DayNight = GetParamString(Envelope, TEXT("dayNight"));

			double Num = 0;
			if (GetParamNumber(Envelope, TEXT("timeOfDay"), Num))
			{
				WeatherParams.bHasTimeOfDay = true;
				WeatherParams.TimeOfDay = static_cast<float>(Num);
			}
			if (GetParamNumber(Envelope, TEXT("rain"), Num))
			{
				WeatherParams.bHasRain = true;
				WeatherParams.Rain = static_cast<float>(Num);
			}
			if (GetParamNumber(Envelope, TEXT("snow"), Num))
			{
				WeatherParams.bHasSnow = true;
				WeatherParams.Snow = static_cast<float>(Num);
			}
			if (GetParamNumber(Envelope, TEXT("fog"), Num))
			{
				WeatherParams.bHasFog = true;
				WeatherParams.Fog = static_cast<float>(Num);
			}
			if (GetParamNumber(Envelope, TEXT("wind"), Num))
			{
				WeatherParams.bHasWind = true;
				WeatherParams.Wind = static_cast<float>(Num);
			}
			if (GetParamNumber(Envelope, TEXT("thunder"), Num))
			{
				WeatherParams.bHasThunder = true;
				WeatherParams.Thunder = static_cast<float>(Num);
			}
			if (GetParamNumber(Envelope, TEXT("transitionSeconds"), Num))
			{
				WeatherParams.TransitionSeconds = static_cast<float>(Num);
			}

			// Legacy: weather-only string still applies preset defaults
			if (WeatherParams.WeatherPreset.IsEmpty()
				&& !WeatherParams.bHasRain && !WeatherParams.bHasSnow && !WeatherParams.bHasFog
				&& !WeatherParams.bHasWind && !WeatherParams.bHasThunder
				&& WeatherParams.DayNight.IsEmpty() && !WeatherParams.bHasTimeOfDay)
			{
				WeatherParams.WeatherPreset = TEXT("CLEAR");
			}

			if (!WeatherParams.WeatherPreset.IsEmpty())
			{
				UDT->CurrentWeather = WeatherParams.WeatherPreset.ToUpper();
			}

			const FUDTWeatherApplyResult Applied =
				FUDTWeatherBridge::Apply(UDT->GetWorld(), UDT, WeatherParams);

			Data->SetStringField(TEXT("weather"), UDT->CurrentWeather);
			Data->SetStringField(TEXT("dayNight"), WeatherParams.DayNight);
			Data->SetBoolField(TEXT("foundSky"), Applied.bFoundSky);
			Data->SetBoolField(TEXT("foundWeather"), Applied.bFoundWeather);
			Data->SetStringField(TEXT("message"), Applied.Message);
			if (Applied.AppliedTimeOfDay >= 0.f)
			{
				Data->SetNumberField(TEXT("timeOfDay"), Applied.AppliedTimeOfDay);
			}
			if (Applied.AppliedRain >= 0.f)
			{
				Data->SetNumberField(TEXT("rain"), Applied.AppliedRain);
			}
			if (Applied.AppliedSnow >= 0.f)
			{
				Data->SetNumberField(TEXT("snow"), Applied.AppliedSnow);
			}
			if (Applied.AppliedFog >= 0.f)
			{
				Data->SetNumberField(TEXT("fog"), Applied.AppliedFog);
			}
			if (Applied.AppliedWind >= 0.f)
			{
				Data->SetNumberField(TEXT("wind"), Applied.AppliedWind);
			}
			if (Applied.AppliedThunder >= 0.f)
			{
				Data->SetNumberField(TEXT("thunder"), Applied.AppliedThunder);
			}

			return Applied.bOk
				? FUDTActionResult::Ok(Data)
				: FUDTActionResult::Fail(Applied.Message.IsEmpty() ? TEXT("Weather apply failed") : Applied.Message);
		}

		Data->SetStringField(TEXT("weather"), UDT->CurrentWeather);
		return FUDTActionResult::Ok(Data);
	}

	if (Key == UDTActionTypes::ResourceRelease)
	{
		const FString ReleaseType = GetParamString(Envelope, TEXT("releaseType"), TEXT("STOP_RENDER")).ToUpper();
		if (ReleaseType == TEXT("STOP_RENDER") || ReleaseType == TEXT("CLEAR_ALL"))
		{
			UDT->bRenderingEnabled = ReleaseType != TEXT("STOP_RENDER") ? UDT->bRenderingEnabled : false;
			if (UUDTEntityRegistry* Registry = UDT->GetRegistry())
			{
				Registry->ClearHighlights();
			}
			UDT->LastScopePoints.Reset();
			UDT->LastBoxSelectIds.Reset();
			if (ReleaseType == TEXT("CLEAR_ALL"))
			{
				UDT->CachedPaths.Reset();
				UDT->bRenderingEnabled = true;
			}
		}
		else if (ReleaseType == TEXT("RESUME_RENDER"))
		{
			UDT->bRenderingEnabled = true;
		}

		Data->SetStringField(TEXT("releaseType"), ReleaseType);
		Data->SetBoolField(TEXT("renderingEnabled"), UDT->bRenderingEnabled);
		return FUDTActionResult::Ok(Data);
	}

	return FUDTActionResult::Fail(TEXT("Unknown ops action"));
}
