#include "UDTWeatherBridge.h"

#include "UDTCommunicationSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "UObject/PropertyPortFlags.h"
#include "UObject/SoftObjectPath.h"
#include "UObject/UnrealType.h"

namespace UDTWeatherBridgeInternal
{
	static UWorld* ResolvePlayWorld(UUDTCommunicationSubsystem* UDT)
	{
		if (UDT)
		{
			if (UWorld* W = UDT->GetWorld())
			{
				if (W->WorldType == EWorldType::PIE || W->WorldType == EWorldType::Game || W->IsGameWorld())
				{
					return W;
				}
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

	static AActor* FindActorByClassToken(UWorld* World, const TCHAR* Token)
	{
		if (!World || !Token)
		{
			return nullptr;
		}
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Actor = *It;
			if (!IsValid(Actor) || !Actor->GetClass())
			{
				continue;
			}
			const FString ClassName = Actor->GetClass()->GetName();
			const FString PathName = Actor->GetClass()->GetPathName();
			if (ClassName.Contains(Token) || PathName.Contains(Token))
			{
				return Actor;
			}
		}
		return nullptr;
	}

	static bool SetBoolProperty(UObject* Obj, const TArray<FName>& Names, bool bValue)
	{
		if (!Obj)
		{
			return false;
		}
		for (const FName& Name : Names)
		{
			if (FBoolProperty* Prop = FindFProperty<FBoolProperty>(Obj->GetClass(), Name))
			{
				Prop->SetPropertyValue_InContainer(Obj, bValue);
				return true;
			}
		}
		return false;
	}

	static bool SetFloatProperty(UObject* Obj, const TArray<FName>& Names, float Value)
	{
		if (!Obj)
		{
			return false;
		}
		for (const FName& Name : Names)
		{
			if (FFloatProperty* Prop = FindFProperty<FFloatProperty>(Obj->GetClass(), Name))
			{
				Prop->SetPropertyValue_InContainer(Obj, Value);
				return true;
			}
			if (FDoubleProperty* Prop = FindFProperty<FDoubleProperty>(Obj->GetClass(), Name))
			{
				Prop->SetPropertyValue_InContainer(Obj, static_cast<double>(Value));
				return true;
			}
		}
		return false;
	}

	static bool SetObjectProperty(UObject* Obj, const TArray<FName>& Names, UObject* Value)
	{
		if (!Obj)
		{
			return false;
		}
		for (const FName& Name : Names)
		{
			if (FObjectPropertyBase* Prop = FindFProperty<FObjectPropertyBase>(Obj->GetClass(), Name))
			{
				Prop->SetObjectPropertyValue_InContainer(Obj, Value);
				return true;
			}
		}
		return false;
	}

	static bool CallUpdateActiveVariables(UObject* Obj)
	{
		if (!Obj)
		{
			return false;
		}
		static const FName Names[] = {
			TEXT("Update Active Variables"),
			TEXT("UpdateActiveVariables"),
		};
		for (const FName& Name : Names)
		{
			if (UFunction* Func = Obj->FindFunction(Name))
			{
				Obj->ProcessEvent(Func, nullptr);
				return true;
			}
		}
		return false;
	}

	/** Call Change Weather(NewWeather, TransitionTime, ...) by reflecting UFunction parms. */
	static bool CallChangeWeather(UObject* WeatherActor, UObject* WeatherPreset, float TransitionSeconds)
	{
		if (!WeatherActor || !WeatherPreset)
		{
			return false;
		}

		UFunction* Func = WeatherActor->FindFunction(FName(TEXT("Change Weather")));
		if (!Func)
		{
			Func = WeatherActor->FindFunction(FName(TEXT("ChangeWeather")));
		}
		if (!Func)
		{
			return false;
		}

		const int32 ParmsSize = Func->ParmsSize;
		uint8* Parms = static_cast<uint8*>(FMemory_Alloca(ParmsSize));
		FMemory::Memzero(Parms, ParmsSize);

		bool bSetObject = false;
		bool bSetFloat = false;
		for (TFieldIterator<FProperty> It(Func); It; ++It)
		{
			FProperty* Prop = *It;
			if (!Prop->HasAnyPropertyFlags(CPF_Parm) || Prop->HasAnyPropertyFlags(CPF_ReturnParm))
			{
				continue;
			}

			void* ValuePtr = Prop->ContainerPtrToValuePtr<void>(Parms);
			if (FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Prop))
			{
				if (!bSetObject)
				{
					ObjProp->SetObjectPropertyValue(ValuePtr, WeatherPreset);
					bSetObject = true;
				}
			}
			else if (FFloatProperty* FloatProp = CastField<FFloatProperty>(Prop))
			{
				if (!bSetFloat)
				{
					FloatProp->SetPropertyValue(ValuePtr, TransitionSeconds);
					bSetFloat = true;
				}
			}
			else if (FDoubleProperty* DoubleProp = CastField<FDoubleProperty>(Prop))
			{
				if (!bSetFloat)
				{
					DoubleProp->SetPropertyValue(ValuePtr, static_cast<double>(TransitionSeconds));
					bSetFloat = true;
				}
			}
			else if (FBoolProperty* BoolProp = CastField<FBoolProperty>(Prop))
			{
				// Keep defaults (false) for optional flags
				BoolProp->SetPropertyValue(ValuePtr, false);
			}
		}

		WeatherActor->ProcessEvent(Func, Parms);
		return bSetObject;
	}

	static bool CallFlashLightning(UObject* WeatherActor)
	{
		if (!WeatherActor)
		{
			return false;
		}
		UFunction* Func = WeatherActor->FindFunction(FName(TEXT("Flash Lightning")));
		if (!Func)
		{
			Func = WeatherActor->FindFunction(FName(TEXT("FlashLightning")));
		}
		if (!Func)
		{
			return false;
		}

		const int32 ParmsSize = Func->ParmsSize;
		if (ParmsSize <= 0)
		{
			WeatherActor->ProcessEvent(Func, nullptr);
			return true;
		}
		uint8* Parms = static_cast<uint8*>(FMemory_Alloca(ParmsSize));
		FMemory::Memzero(Parms, ParmsSize);
		WeatherActor->ProcessEvent(Func, Parms);
		return true;
	}

	static UObject* LoadWeatherPreset(const FString& PresetKey)
	{
		const FString Key = PresetKey.TrimStartAndEnd().ToUpper();
		FString AssetName;
		if (Key == TEXT("CLEAR"))
		{
			AssetName = TEXT("Clear_Skies");
		}
		else if (Key == TEXT("CLOUDY"))
		{
			AssetName = TEXT("Cloudy");
		}
		else if (Key == TEXT("RAIN"))
		{
			AssetName = TEXT("Rain");
		}
		else if (Key == TEXT("SNOW"))
		{
			AssetName = TEXT("Snow");
		}
		else if (Key == TEXT("FOG"))
		{
			AssetName = TEXT("Foggy");
		}
		else if (Key == TEXT("STORM"))
		{
			AssetName = TEXT("Rain_Thunderstorm");
		}
		else
		{
			return nullptr;
		}

		const FString Path = FString::Printf(
			TEXT("/Game/UltraDynamicSky/Blueprints/Weather_Effects/Weather_Presets/%s.%s"),
			*AssetName,
			*AssetName);
		return FSoftObjectPath(Path).TryLoad();
	}

	static float Clamp01(float V)
	{
		return FMath::Clamp(V, 0.f, 1.f);
	}

	static void DumpFloatHints(UObject* Obj, FString& Out, const TCHAR* Needle)
	{
		if (!Obj)
		{
			return;
		}
		int32 Count = 0;
		for (TFieldIterator<FProperty> It(Obj->GetClass()); It && Count < 8; ++It)
		{
			const FString N = It->GetName();
			if (!N.Contains(Needle))
			{
				continue;
			}
			if (It->IsA<FFloatProperty>() || It->IsA<FDoubleProperty>())
			{
				Out += FString::Printf(TEXT(" [%s]"), *N);
				++Count;
			}
		}
	}
}

void FUDTWeatherBridge::ApplyPresetDefaults(FUDTWeatherApplyParams& InOutParams)
{
	const FString Preset = InOutParams.WeatherPreset.TrimStartAndEnd().ToUpper();
	if (Preset.IsEmpty() || Preset == TEXT("CUSTOM"))
	{
		return;
	}

	auto FillIfMissing = [](bool& bHas, float& Value, float DefaultValue)
	{
		if (!bHas)
		{
			bHas = true;
			Value = DefaultValue;
		}
	};

	if (Preset == TEXT("CLEAR") || Preset == TEXT("CLOUDY"))
	{
		FillIfMissing(InOutParams.bHasRain, InOutParams.Rain, 0.f);
		FillIfMissing(InOutParams.bHasSnow, InOutParams.Snow, 0.f);
		FillIfMissing(InOutParams.bHasFog, InOutParams.Fog, Preset == TEXT("CLOUDY") ? 0.15f : 0.f);
		FillIfMissing(InOutParams.bHasWind, InOutParams.Wind, Preset == TEXT("CLOUDY") ? 0.2f : 0.05f);
		FillIfMissing(InOutParams.bHasThunder, InOutParams.Thunder, 0.f);
	}
	else if (Preset == TEXT("RAIN"))
	{
		FillIfMissing(InOutParams.bHasRain, InOutParams.Rain, 0.75f);
		FillIfMissing(InOutParams.bHasSnow, InOutParams.Snow, 0.f);
		FillIfMissing(InOutParams.bHasFog, InOutParams.Fog, 0.35f);
		FillIfMissing(InOutParams.bHasWind, InOutParams.Wind, 0.35f);
		FillIfMissing(InOutParams.bHasThunder, InOutParams.Thunder, 0.15f);
	}
	else if (Preset == TEXT("SNOW"))
	{
		FillIfMissing(InOutParams.bHasRain, InOutParams.Rain, 0.f);
		FillIfMissing(InOutParams.bHasSnow, InOutParams.Snow, 0.8f);
		FillIfMissing(InOutParams.bHasFog, InOutParams.Fog, 0.4f);
		FillIfMissing(InOutParams.bHasWind, InOutParams.Wind, 0.3f);
		FillIfMissing(InOutParams.bHasThunder, InOutParams.Thunder, 0.f);
	}
	else if (Preset == TEXT("FOG"))
	{
		FillIfMissing(InOutParams.bHasRain, InOutParams.Rain, 0.05f);
		FillIfMissing(InOutParams.bHasSnow, InOutParams.Snow, 0.f);
		FillIfMissing(InOutParams.bHasFog, InOutParams.Fog, 0.85f);
		FillIfMissing(InOutParams.bHasWind, InOutParams.Wind, 0.1f);
		FillIfMissing(InOutParams.bHasThunder, InOutParams.Thunder, 0.f);
	}
	else if (Preset == TEXT("STORM"))
	{
		FillIfMissing(InOutParams.bHasRain, InOutParams.Rain, 0.9f);
		FillIfMissing(InOutParams.bHasSnow, InOutParams.Snow, 0.f);
		FillIfMissing(InOutParams.bHasFog, InOutParams.Fog, 0.45f);
		FillIfMissing(InOutParams.bHasWind, InOutParams.Wind, 0.85f);
		FillIfMissing(InOutParams.bHasThunder, InOutParams.Thunder, 0.9f);
	}
}

void FUDTWeatherBridge::ResolveTimeOfDay(FUDTWeatherApplyParams& InOutParams)
{
	const FString Mode = InOutParams.DayNight.TrimStartAndEnd().ToUpper();
	if (Mode == TEXT("DAY"))
	{
		InOutParams.bHasTimeOfDay = true;
		InOutParams.TimeOfDay = 1200.f;
	}
	else if (Mode == TEXT("NIGHT"))
	{
		InOutParams.bHasTimeOfDay = true;
		InOutParams.TimeOfDay = 2200.f;
	}
}

FUDTWeatherApplyResult FUDTWeatherBridge::Apply(
	UWorld* World,
	UUDTCommunicationSubsystem* UDT,
	const FUDTWeatherApplyParams& InParams)
{
	FUDTWeatherApplyResult Result;

	// Prefer PIE/Game world. Subsystem GetWorld() can return Editor world during PIE and
	// then UDW actors in the play session are never found / never updated.
	UWorld* PlayWorld = UDTWeatherBridgeInternal::ResolvePlayWorld(UDT);
	if (!PlayWorld && World && (World->IsGameWorld() || World->WorldType == EWorldType::PIE))
	{
		PlayWorld = World;
	}
	if (!PlayWorld)
	{
		Result.Message = TEXT("Play World missing (need PIE/Game)");
		if (UDT)
		{
			UDT->PrintSceneLog(TEXT("WEATHER"), Result.Message, FLinearColor(1.f, 0.4f, 0.3f));
		}
		return Result;
	}

	FUDTWeatherApplyParams Params = InParams;
	ApplyPresetDefaults(Params);
	ResolveTimeOfDay(Params);

	AActor* Sky = UDTWeatherBridgeInternal::FindActorByClassToken(PlayWorld, TEXT("Ultra_Dynamic_Sky"));
	AActor* Weather = UDTWeatherBridgeInternal::FindActorByClassToken(PlayWorld, TEXT("Ultra_Dynamic_Weather"));
	Result.bFoundSky = IsValid(Sky);
	Result.bFoundWeather = IsValid(Weather);

	if (!Result.bFoundSky && !Result.bFoundWeather)
	{
		Result.Message = TEXT("Missing Ultra_Dynamic_Sky / Ultra_Dynamic_Weather in PIE level");
		if (UDT)
		{
			UDT->PrintSceneLog(TEXT("WEATHER"), Result.Message, FLinearColor(1.f, 0.4f, 0.3f));
		}
		return Result;
	}

	// ---- Time of day on UDS ----
	if (Result.bFoundSky && Params.bHasTimeOfDay)
	{
		const float Tod = FMath::Clamp(Params.TimeOfDay, 0.f, 2400.f);
		UDTWeatherBridgeInternal::SetBoolProperty(
			Sky,
			{ TEXT("Animate Time of Day"), TEXT("AnimateTimeOfDay"), TEXT("bAnimateTimeOfDay") },
			false);
		if (UDTWeatherBridgeInternal::SetFloatProperty(
				Sky,
				{ TEXT("Time of Day"), TEXT("TimeOfDay") },
				Tod))
		{
			Result.AppliedTimeOfDay = Tod;
			UDTWeatherBridgeInternal::CallUpdateActiveVariables(Sky);
		}
		else if (UDT)
		{
			FString Hint;
			UDTWeatherBridgeInternal::DumpFloatHints(Sky, Hint, TEXT("Time"));
			UDT->PrintSceneLog(
				TEXT("WEATHER"),
				FString::Printf(TEXT("Failed set Time of Day on UDS.%s"), *Hint),
				FLinearColor(1.f, 0.6f, 0.3f));
		}
	}

	// ---- Weather on UDW ----
	if (Result.bFoundWeather)
	{
		const FString PresetKey = Params.WeatherPreset.TrimStartAndEnd().ToUpper();
		const float Transition = FMath::Max(0.f, Params.TransitionSeconds);
		bool bChangedByPreset = false;

		// Best-effort preset transition (nice FX). May report success without visible change
		// if UFunction parm layout drifts — manual floats below are the reliable path.
		if (!PresetKey.IsEmpty() && PresetKey != TEXT("CUSTOM"))
		{
			if (UObject* PresetObj = UDTWeatherBridgeInternal::LoadWeatherPreset(PresetKey))
			{
				bChangedByPreset = UDTWeatherBridgeInternal::CallChangeWeather(Weather, PresetObj, Transition);
				if (!bChangedByPreset)
				{
					bChangedByPreset = UDTWeatherBridgeInternal::SetObjectProperty(
						Weather,
						{ TEXT("Weather"), TEXT("Weather Type"), TEXT("WeatherType") },
						PresetObj);
				}
				if (bChangedByPreset && UDT)
				{
					UDT->PrintSceneLog(
						TEXT("WEATHER"),
						FString::Printf(TEXT("Applied preset %s via Change Weather / Weather prop"), *PresetKey),
						FLinearColor(0.45f, 0.85f, 1.f));
				}
			}
			else if (UDT)
			{
				UDT->PrintSceneLog(
					TEXT("WEATHER"),
					FString::Printf(TEXT("Preset asset not found for %s — using manual floats"), *PresetKey),
					FLinearColor(1.f, 0.55f, 0.3f));
			}
		}

		// Always drive Manual Weather State floats so Web sliders reliably affect the scene.
		// Clear Weather asset so UDW uses manual intensities instead of a locked preset.
		UDTWeatherBridgeInternal::SetObjectProperty(
			Weather,
			{ TEXT("Weather"), TEXT("Weather Type"), TEXT("WeatherType") },
			nullptr);

		if (Params.bHasRain)
		{
			const float V = UDTWeatherBridgeInternal::Clamp01(Params.Rain);
			if (UDTWeatherBridgeInternal::SetFloatProperty(
					Weather, { TEXT("Rain"), TEXT("Rain Intensity"), TEXT("RainIntensity") }, V))
			{
				Result.AppliedRain = V;
			}
			UDTWeatherBridgeInternal::SetFloatProperty(
				Weather, { TEXT("Material Wetness"), TEXT("MaterialWetness") }, V);
		}
		if (Params.bHasSnow)
		{
			const float V = UDTWeatherBridgeInternal::Clamp01(Params.Snow);
			if (UDTWeatherBridgeInternal::SetFloatProperty(
					Weather, { TEXT("Snow"), TEXT("Snow Intensity"), TEXT("SnowIntensity") }, V))
			{
				Result.AppliedSnow = V;
			}
			UDTWeatherBridgeInternal::SetFloatProperty(
				Weather, { TEXT("Material Snow Coverage"), TEXT("MaterialSnowCoverage") }, V);
		}
		if (Params.bHasFog)
		{
			const float V = UDTWeatherBridgeInternal::Clamp01(Params.Fog);
			if (UDTWeatherBridgeInternal::SetFloatProperty(
					Weather, { TEXT("Fog"), TEXT("Fog Density"), TEXT("FogDensity") }, V))
			{
				Result.AppliedFog = V;
			}
		}
		if (Params.bHasWind)
		{
			const float V = UDTWeatherBridgeInternal::Clamp01(Params.Wind);
			if (UDTWeatherBridgeInternal::SetFloatProperty(
					Weather, { TEXT("Wind Intensity"), TEXT("WindIntensity"), TEXT("Wind") }, V))
			{
				Result.AppliedWind = V;
			}
		}
		if (Params.bHasThunder)
		{
			const float V = UDTWeatherBridgeInternal::Clamp01(Params.Thunder);
			if (UDTWeatherBridgeInternal::SetFloatProperty(
					Weather,
					{ TEXT("Thunder/Lightning"), TEXT("Thunder Lightning"), TEXT("ThunderLightning"),
					  TEXT("Lightning"), TEXT("Thunder") },
					V))
			{
				Result.AppliedThunder = V;
			}
		}

		const float Cloud = FMath::Clamp(
			FMath::Max3(
				Params.bHasRain ? Params.Rain : 0.f,
				Params.bHasSnow ? Params.Snow : 0.f,
				Params.bHasFog ? Params.Fog * 0.8f : 0.f),
			0.f,
			1.f);
		// Cloudy / Clear without precip still need cloud coverage
		float CloudFinal = Cloud;
		if (PresetKey == TEXT("CLOUDY"))
		{
			CloudFinal = FMath::Max(CloudFinal, 0.55f);
		}
		else if (PresetKey == TEXT("CLEAR"))
		{
			CloudFinal = FMath::Min(CloudFinal, 0.15f);
		}
		else if (PresetKey == TEXT("STORM") || PresetKey == TEXT("RAIN"))
		{
			CloudFinal = FMath::Max(CloudFinal, 0.7f);
		}
		UDTWeatherBridgeInternal::SetFloatProperty(
			Weather, { TEXT("Cloud Coverage"), TEXT("CloudCoverage") }, CloudFinal);
		if (Sky)
		{
			UDTWeatherBridgeInternal::SetFloatProperty(
				Sky, { TEXT("Cloud Coverage"), TEXT("CloudCoverage") }, CloudFinal);
		}

		if (Params.bHasThunder && Params.Thunder >= 0.55f)
		{
			UDTWeatherBridgeInternal::CallFlashLightning(Weather);
		}

		UDTWeatherBridgeInternal::CallUpdateActiveVariables(Weather);
		if (Sky)
		{
			UDTWeatherBridgeInternal::CallUpdateActiveVariables(Sky);
		}

		if (UDT)
		{
			UDT->PrintSceneLog(
				TEXT("WEATHER"),
				FString::Printf(
					TEXT("Manual floats applied (presetAttempt=%s)"),
					bChangedByPreset ? TEXT("yes") : TEXT("no")),
				FLinearColor(0.45f, 0.85f, 1.f));
		}
	}
	else if (UDT && (Params.bHasRain || Params.bHasSnow || Params.bHasFog || Params.bHasWind || Params.bHasThunder
					 || (!Params.WeatherPreset.IsEmpty() && Params.WeatherPreset.ToUpper() != TEXT("CUSTOM"))))
	{
		UDT->PrintSceneLog(
			TEXT("WEATHER"),
			TEXT("Ultra_Dynamic_Weather NOT in level — drag Blueprint into map"),
			FLinearColor(1.f, 0.45f, 0.3f));
	}

	Result.bOk = Result.bFoundSky || Result.bFoundWeather;
	Result.Message = FString::Printf(
		TEXT("sky=%s udw=%s tod=%.0f rain=%.2f snow=%.2f fog=%.2f wind=%.2f thunder=%.2f preset=%s"),
		Result.bFoundSky ? TEXT("OK") : TEXT("MISS"),
		Result.bFoundWeather ? TEXT("OK") : TEXT("MISS"),
		Result.AppliedTimeOfDay,
		Result.AppliedRain,
		Result.AppliedSnow,
		Result.AppliedFog,
		Result.AppliedWind,
		Result.AppliedThunder,
		*Params.WeatherPreset);

	if (UDT)
	{
		UDT->PrintSceneLog(
			TEXT("WEATHER"),
			Result.Message,
			Result.bOk ? FLinearColor(0.4f, 0.9f, 0.55f) : FLinearColor(1.f, 0.4f, 0.3f));
	}
	return Result;
}
