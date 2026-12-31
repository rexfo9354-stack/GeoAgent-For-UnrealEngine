#pragma once

#include "UDTActionHandler.h"
#include "UDTModelHandler.generated.h"

UCLASS()
class GAMEBASE_API UUDTModelHandler : public UUDTActionHandler
{
	GENERATED_BODY()

public:
	virtual void GetSupportedActions(TArray<FName>& OutActions) const override;
	virtual FUDTActionResult HandleAction(const FUDTActionEnvelope& Envelope) override;
};
