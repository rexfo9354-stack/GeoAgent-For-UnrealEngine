#pragma once

#include "UDTActionHandler.h"
#include "UDTMeasureHandler.generated.h"

UCLASS()
class GAMEBASE_API UUDTMeasureHandler : public UUDTActionHandler
{
	GENERATED_BODY()

public:
	virtual void GetSupportedActions(TArray<FName>& OutActions) const override;
	virtual FUDTActionResult HandleAction(const FUDTActionEnvelope& Envelope) override;
};
