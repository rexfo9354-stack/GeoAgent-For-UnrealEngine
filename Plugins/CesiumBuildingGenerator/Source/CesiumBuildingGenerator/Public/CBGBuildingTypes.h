#pragma once

#include "CoreMinimal.h"

/** Phase 1 mock status — mirrors HTML raw/gen/done/fail. Not Cesium-backed. */
enum class ECBGBuildingStatus : uint8
{
	Raw,
	Generating,
	Done,
	Fail
};

enum class ECBGBuildingType : uint8
{
	Residential,
	Commercial,
	Office,
	Industrial
};

enum class ECBGRoofKind : uint8
{
	Flat,
	Cornice,
	Step,
	Saw,
	Eave
};

struct FCBGStyleDef
{
	FString NameCN;
	FString NameEN;
	FLinearColor WallColor;
	FLinearColor GlassColor;
	int32 Cell = 12;
	float WindowRatio = 0.5f;
	float HeightRatio = 0.6f;
	ECBGRoofKind Roof = ECBGRoofKind::Flat;
	bool bBalcony = false;
};

struct FCBGBuildingRecord
{
	FString Id;
	int32 Num = 0;
	/** Mock city plane coords (Phase1). Ignored when bWorldPose is true. */
	float X = 0.f;
	float Y = 0.f;
	float W = 0.f;
	float D = 0.f;
	int32 Floors = 1;
	ECBGBuildingType Type = ECBGBuildingType::Residential;
	int32 StyleIndex = 0;
	ECBGBuildingStatus Status = ECBGBuildingStatus::Raw;
	FString FeatureId;
	FString Primitive;
	int32 Lod = 1;
	/** Phase 3: real Cesium tile scope this building was scanned from (empty for mock/manual entries). */
	FString TileId;

	/** P1+P2 template assignment (e.g. T00). Empty = mock / unscanned. */
	FString TemplateId;
	int32 ClusterIndex = -1;
	/** True height in meters when known (P1P2 / GIS). If >0, preview uses this instead of Floors*FloorH. */
	float HeightM = 0.f;
	/** ENU yaw degrees from GIS OBB; UE yaw = -YawDeg when placing. */
	float YawDeg = 0.f;
	/** When true, WorldLocationCm is the building box center in UE world cm. */
	bool bWorldPose = false;
	FVector WorldLocationCm = FVector::ZeroVector;
};

struct FCBGFacadeParams
{
	float FloorH = 3.6f;
	float WinW = 1.6f;
	float WinH = 2.2f;
	float GapX = 0.8f;
	float Bal = 1.2f;
	float Glass = 64.f;
};

struct FCBGPartDef
{
	FString Category;
	FString AssetName;
};

inline FString CBGBuildingTypeLabel(ECBGBuildingType Type)
{
	switch (Type)
	{
	case ECBGBuildingType::Residential: return TEXT("住宅");
	case ECBGBuildingType::Commercial:  return TEXT("商业");
	case ECBGBuildingType::Office:      return TEXT("办公");
	case ECBGBuildingType::Industrial:  return TEXT("工业");
	default: return TEXT("未知");
	}
}

inline FString CBGBuildingStatusLabel(ECBGBuildingStatus Status)
{
	switch (Status)
	{
	case ECBGBuildingStatus::Raw:         return TEXT("白膜");
	case ECBGBuildingStatus::Generating:  return TEXT("生成中");
	case ECBGBuildingStatus::Done:        return TEXT("已生成");
	case ECBGBuildingStatus::Fail:        return TEXT("失败");
	default: return TEXT("?");
	}
}

inline FLinearColor CBGBuildingStatusColor(ECBGBuildingStatus Status)
{
	switch (Status)
	{
	case ECBGBuildingStatus::Raw:         return FLinearColor(0.60f, 0.65f, 0.72f);
	case ECBGBuildingStatus::Generating:  return FLinearColor(1.00f, 0.54f, 0.24f);
	case ECBGBuildingStatus::Done:        return FLinearColor(0.26f, 0.82f, 0.65f);
	case ECBGBuildingStatus::Fail:        return FLinearColor(1.00f, 0.35f, 0.43f);
	default: return FLinearColor::White;
	}
}

/** Distinct colors for P2 TemplateId (T00..). */
inline FLinearColor CBGTemplateColor(const FString& TemplateId)
{
	if (TemplateId == TEXT("T00")) return FLinearColor(0.26f, 0.82f, 0.65f); // green
	if (TemplateId == TEXT("T01")) return FLinearColor(0.35f, 0.65f, 1.00f); // blue
	if (TemplateId == TEXT("T02")) return FLinearColor(1.00f, 0.54f, 0.24f); // orange
	if (TemplateId == TEXT("T03")) return FLinearColor(0.66f, 0.55f, 0.98f); // purple
	if (TemplateId == TEXT("T04")) return FLinearColor(0.88f, 0.69f, 0.43f);
	if (TemplateId == TEXT("T05")) return FLinearColor(0.44f, 0.70f, 0.88f);
	return FLinearColor(0.55f, 0.58f, 0.62f);
}