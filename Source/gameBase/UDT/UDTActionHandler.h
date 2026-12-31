#pragma once

#include "CoreMinimal.h"
#include "UDTTypes.h"
#include "UDTActionHandler.generated.h"

class UUDTCommunicationSubsystem;

/**
 * 业务动作处理器基类。新增 actionType = 新 Handler 注册，不改 Dispatcher。
 */
UCLASS(Abstract)
class GAMEBASE_API UUDTActionHandler : public UObject
{
	GENERATED_BODY()

public:
	virtual void InitializeHandler(UUDTCommunicationSubsystem* InSubsystem);

	/** 本 Handler 支持的 actionType 列表（大写） */
	virtual void GetSupportedActions(TArray<FName>& OutActions) const PURE_VIRTUAL(UUDTActionHandler::GetSupportedActions, );

	virtual FUDTActionResult HandleAction(const FUDTActionEnvelope& Envelope) PURE_VIRTUAL(UUDTActionHandler::HandleAction, return FUDTActionResult::Fail(TEXT("unimplemented")); );

protected:
	UUDTCommunicationSubsystem* GetUDT() const { return Subsystem.Get(); }

	TSharedPtr<FJsonObject> GetParams(const FUDTActionEnvelope& Envelope) const;
	FString GetParamString(const FUDTActionEnvelope& Envelope, const TCHAR* Key, const FString& Default = FString()) const;
	bool GetParamNumber(const FUDTActionEnvelope& Envelope, const TCHAR* Key, double& OutValue) const;
	/** 兼容 JSON bool / 0|1 / "true"|"false" */
	bool GetParamBool(const FUDTActionEnvelope& Envelope, const TCHAR* Key, bool Default = false) const;
	bool TryGetParamBool(const FUDTActionEnvelope& Envelope, const TCHAR* Key, bool& OutValue) const;

private:
	TWeakObjectPtr<UUDTCommunicationSubsystem> Subsystem;
};
