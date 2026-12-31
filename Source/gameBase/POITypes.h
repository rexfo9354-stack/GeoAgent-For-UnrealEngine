#pragma once

#include "CoreMinimal.h"
#include "POITypes.generated.h"

/** 双击/飞向 POI 时的相机飞入方式 */
UENUM(BlueprintType)
enum class EPOIFlyInStyle : uint8
{
	UseCameraDefault UMETA(DisplayName = "跟随相机默认"),
	StraightThenArc UMETA(DisplayName = "直线后弧形"),
	Straight UMETA(DisplayName = "直线飞入"),
	FullArc UMETA(DisplayName = "全程弧形")
};
