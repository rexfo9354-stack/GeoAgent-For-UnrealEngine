#pragma once

#include "CoreMinimal.h"
#include "UDTTypes.h"
#include "UDTDispatcher.generated.h"

class UUDTActionHandler;
class UUDTCommunicationSubsystem;

UCLASS()
class GAMEBASE_API UUDTDispatcher : public UObject
{
	GENERATED_BODY()

public:
	void Initialize(UUDTCommunicationSubsystem* InSubsystem);
	void RegisterHandler(UUDTActionHandler* Handler);

	/** 解析原始字符串（新 actionType 或旧 cmd）并路由 */
	void DispatchRaw(const FString& Descriptor);

private:
	bool ParseEnvelope(const FString& Descriptor, FUDTActionEnvelope& OutEnvelope, FString& OutError) const;
	bool TryParseLegacyCmd(const TSharedPtr<FJsonObject>& Json, FUDTActionEnvelope& OutEnvelope) const;
	void EmitActionResult(const FUDTActionEnvelope& Envelope, const FUDTActionResult& Result);

	TWeakObjectPtr<UUDTCommunicationSubsystem> Subsystem;
	UPROPERTY()
	TMap<FName, TObjectPtr<UUDTActionHandler>> Handlers;
};
