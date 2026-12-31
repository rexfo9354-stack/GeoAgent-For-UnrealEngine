#pragma once

#include "CoreMinimal.h"
#include "AIUEBridgeTypes.h"

class FAIBlueprintTools
{
public:
	static FAIToolResponse CreateBlueprint(const TSharedPtr<FJsonObject>& Params);
	static FAIToolResponse ReadBlueprint(const TSharedPtr<FJsonObject>& Params);
	static FAIToolResponse AddComponent(const TSharedPtr<FJsonObject>& Params);
	static FAIToolResponse AddVariable(const TSharedPtr<FJsonObject>& Params);
	static FAIToolResponse AddFunction(const TSharedPtr<FJsonObject>& Params);
	static FAIToolResponse CompileBlueprint(const TSharedPtr<FJsonObject>& Params);
	/** 设置 GameMode 蓝图 Classes 面板默认类（DefaultPawn / PlayerController 等） */
	static FAIToolResponse ConfigureGameMode(const TSharedPtr<FJsonObject>& Params);
	/** 写入项目设置 Maps & Modes 的 GlobalDefaultGameMode（DefaultEngine.ini） */
	static FAIToolResponse SetProjectDefaultGameMode(const TSharedPtr<FJsonObject>& Params);
	/** 设置蓝图 Class Defaults（CDO）属性，支持 Object/SoftObject/数值/布尔/字符串等 */
	static FAIToolResponse SetBlueprintDefaults(const TSharedPtr<FJsonObject>& Params);
};
