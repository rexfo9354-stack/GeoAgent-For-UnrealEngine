#pragma once

#include "UDTActionHandler.h"
#include "UDTViewHandler.generated.h"

UCLASS()
class GAMEBASE_API UUDTViewHandler : public UUDTActionHandler
{
	GENERATED_BODY()

public:
	virtual void GetSupportedActions(TArray<FName>& OutActions) const override;
	virtual FUDTActionResult HandleAction(const FUDTActionEnvelope& Envelope) override;

private:
	FUDTActionResult HandleViewControl(const FUDTActionEnvelope& Envelope);
	FUDTActionResult HandleSceneBookmark(const FUDTActionEnvelope& Envelope);
};
