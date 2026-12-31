#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "FocusTargetInterface.generated.h"

UINTERFACE(MinimalAPI, BlueprintType)
class UFocusTarget : public UInterface
{
	GENERATED_BODY()
};

class IFocusTarget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Focus")
	float GetPreferredArmLength() const;
};
