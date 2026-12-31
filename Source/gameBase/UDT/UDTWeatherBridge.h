#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;
class UUDTCommunicationSubsystem;

struct FUDTWeatherApplyParams
{
	FString WeatherPreset;
	FString DayNight;
	bool bHasTimeOfDay = false;
	float TimeOfDay = 1200.f;
	bool bHasRain = false;
	float Rain = 0.f;
	bool bHasSnow = false;
	float Snow = 0.f;
	bool bHasFog = false;
	float Fog = 0.f;
	bool bHasWind = false;
	float Wind = 0.f;
	bool bHasThunder = false;
	float Thunder = 0.f;
	float TransitionSeconds = 0.f;
};

struct FUDTWeatherApplyResult
{
	bool bOk = false;
	FString Message;
	bool bFoundSky = false;
	bool bFoundWeather = false;
	float AppliedTimeOfDay = -1.f;
	float AppliedRain = -1.f;
	float AppliedSnow = -1.f;
	float AppliedFog = -1.f;
	float AppliedWind = -1.f;
	float AppliedThunder = -1.f;
};

/** Soft-drive Ultra_Dynamic_Sky / Ultra_Dynamic_Weather via reflection (no UDS module link). */
struct FUDTWeatherBridge
{
	static void ApplyPresetDefaults(FUDTWeatherApplyParams& InOutParams);
	static void ResolveTimeOfDay(FUDTWeatherApplyParams& InOutParams);
	static FUDTWeatherApplyResult Apply(UWorld* World, UUDTCommunicationSubsystem* UDT, const FUDTWeatherApplyParams& Params);
};
