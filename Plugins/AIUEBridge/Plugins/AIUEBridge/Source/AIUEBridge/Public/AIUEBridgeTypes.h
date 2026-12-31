#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

struct FAIToolRequest
{
	FString ToolName;
	TSharedPtr<FJsonObject> Parameters;
};

struct FAIToolResponse
{
	bool bSuccess = false;
	FString Message;
	TSharedPtr<FJsonObject> Data;

	TSharedPtr<FJsonObject> ToJson() const;
};

using FAIToolHandler = TFunction<FAIToolResponse(const TSharedPtr<FJsonObject>&)>;
