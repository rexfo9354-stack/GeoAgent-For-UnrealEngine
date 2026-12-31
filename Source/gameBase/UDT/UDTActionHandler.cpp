#include "UDTActionHandler.h"
#include "UDTCommunicationSubsystem.h"

void UUDTActionHandler::InitializeHandler(UUDTCommunicationSubsystem* InSubsystem)
{
	Subsystem = InSubsystem;
}

TSharedPtr<FJsonObject> UUDTActionHandler::GetParams(const FUDTActionEnvelope& Envelope) const
{
	return Envelope.Params.IsValid() ? Envelope.Params : MakeShared<FJsonObject>();
}

FString UUDTActionHandler::GetParamString(const FUDTActionEnvelope& Envelope, const TCHAR* Key, const FString& Default) const
{
	const TSharedPtr<FJsonObject> Params = GetParams(Envelope);
	FString Value;
	if (Params.IsValid() && Params->TryGetStringField(Key, Value))
	{
		return Value;
	}
	return Default;
}

bool UUDTActionHandler::GetParamNumber(const FUDTActionEnvelope& Envelope, const TCHAR* Key, double& OutValue) const
{
	const TSharedPtr<FJsonObject> Params = GetParams(Envelope);
	return Params.IsValid() && Params->TryGetNumberField(Key, OutValue);
}

bool UUDTActionHandler::TryGetParamBool(const FUDTActionEnvelope& Envelope, const TCHAR* Key, bool& OutValue) const
{
	const TSharedPtr<FJsonObject> Params = GetParams(Envelope);
	if (!Params.IsValid())
	{
		return false;
	}
	if (Params->TryGetBoolField(Key, OutValue))
	{
		return true;
	}
	double Num = 0.0;
	if (Params->TryGetNumberField(Key, Num))
	{
		OutValue = !FMath::IsNearlyZero(Num);
		return true;
	}
	FString Str;
	if (Params->TryGetStringField(Key, Str))
	{
		const FString T = Str.TrimStartAndEnd().ToLower();
		if (T == TEXT("true") || T == TEXT("1") || T == TEXT("yes") || T == TEXT("on"))
		{
			OutValue = true;
			return true;
		}
		if (T == TEXT("false") || T == TEXT("0") || T == TEXT("no") || T == TEXT("off"))
		{
			OutValue = false;
			return true;
		}
	}
	return false;
}

bool UUDTActionHandler::GetParamBool(const FUDTActionEnvelope& Envelope, const TCHAR* Key, bool Default) const
{
	bool Value = Default;
	TryGetParamBool(Envelope, Key, Value);
	return Value;
}
