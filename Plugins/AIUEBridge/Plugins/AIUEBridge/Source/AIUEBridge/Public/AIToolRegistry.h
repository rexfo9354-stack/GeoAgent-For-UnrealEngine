#pragma once

#include "CoreMinimal.h"
#include "AIUEBridgeTypes.h"

class FAIToolRegistry
{
public:
	static FAIToolRegistry& Get();

	void RegisterTool(const FString& ToolName, const FString& Description, FAIToolHandler Handler);
	FAIToolResponse ExecuteTool(const FString& ToolName, const TSharedPtr<FJsonObject>& Parameters) const;
	TSharedPtr<FJsonObject> ListTools() const;
	void RegisterAllTools();

private:
	struct FToolEntry
	{
		FString Name;
		FString Description;
		FAIToolHandler Handler;
	};

	TArray<FToolEntry> Tools;
	TMap<FString, int32> ToolIndex;
};
