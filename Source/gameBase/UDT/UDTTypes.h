#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

/** 下行业务指令壳 */
struct FUDTActionEnvelope
{
	FString ActionType;
	FString ActionId;
	FString SceneId;
	TSharedPtr<FJsonObject> Params;
	/** 原始 JSON（含旧 cmd 兼容字段） */
	TSharedPtr<FJsonObject> Raw;
};

/** Handler 执行结果 → 序列化为 ACTION_RESULT */
struct FUDTActionResult
{
	bool bOk = false;
	FString Error;
	TSharedPtr<FJsonObject> Data;

	static FUDTActionResult Ok(TSharedPtr<FJsonObject> InData = nullptr)
	{
		FUDTActionResult R;
		R.bOk = true;
		R.Data = InData;
		return R;
	}

	static FUDTActionResult Fail(const FString& InError, TSharedPtr<FJsonObject> InData = nullptr)
	{
		FUDTActionResult R;
		R.bOk = false;
		R.Error = InError;
		R.Data = InData;
		return R;
	}
};

namespace UDTPathCtrl
{
	/** Web 用此戳判断是否加载了含 operateType 的新 SpatialHandler */
	inline const TCHAR* Rev = TEXT("PATH_CTRL_20260817d");
};

namespace UDTActionTypes
{
	inline const FName ViewControl(TEXT("VIEW_CONTROL"));
	inline const FName SceneBookmark(TEXT("SCENE_BOOKMARK"));
	inline const FName ModelDisassemble(TEXT("MODEL_DISASSEMBLE"));
	inline const FName ModelLayer(TEXT("MODEL_LAYER"));
	inline const FName ElementSelect(TEXT("ELEMENT_SELECT"));
	inline const FName ModelHighlight(TEXT("MODEL_HIGHLIGHT"));
	inline const FName LabelManage(TEXT("LABEL_MANAGE"));
	inline const FName DeviceDetail(TEXT("DEVICE_DETAIL"));
	inline const FName AlarmHandle(TEXT("ALARM_HANDLE"));
	inline const FName ScopeRender(TEXT("SCOPE_RENDER"));
	inline const FName PointOperate(TEXT("POINT_OPERATE"));
	inline const FName PathRender(TEXT("PATH_RENDER"));
	inline const FName RealTimePos(TEXT("REAL_TIME_POS"));
	/** 按 Power.DeviceId 更新 POI 运行状态（标签着色） */
	inline const FName DeviceStatus(TEXT("DEVICE_STATUS"));
	/** 网页 HTML 叠加清晰 POI 标签（绕开 H264 糊字） */
	inline const FName PoiOverlay(TEXT("POI_OVERLAY"));
	inline const FName Maintenance(TEXT("MAINTENANCE"));
	inline const FName FaultSimulate(TEXT("FAULT_SIMULATE"));
	inline const FName EmergencyHandle(TEXT("EMERGENCY_HANDLE"));
	inline const FName SceneExtend(TEXT("SCENE_EXTEND"));
	inline const FName ResourceRelease(TEXT("RESOURCE_RELEASE"));
	/** 楼层炸开 / 抽屉抽出（Object7_001..012） */
	inline const FName BuildingFloor(TEXT("BUILDING_FLOOR"));
	/** 场景测量：垂直距离 / 面积 / 清除 / 取消 */
	inline const FName Measure(TEXT("MEASURE"));
	/** 作业管控：俯视平面图 SceneCapture 推流 */
	inline const FName PlanCapture(TEXT("PLAN_CAPTURE"));
}

namespace UDTEventTypes
{
	inline const FString ActionResult(TEXT("ACTION_RESULT"));
	inline const FString ElementClick(TEXT("ELEMENT_CLICK"));
	inline const FString ElementDblClick(TEXT("ELEMENT_DBLCLICK"));
	inline const FString SelectionChanged(TEXT("SELECTION_CHANGED"));
	/** 网页叠加标签位姿（高频，勿打满日志） */
	inline const FString PoiLabels(TEXT("POI_LABELS"));
	/** 站点机房楼层面板：炸开/抽出状态 */
	inline const FString BuildingFloors(TEXT("BUILDING_FLOORS"));
	/** 机载视角开关状态（Web 同步按钮） */
	inline const FString PathDroneView(TEXT("PATH_DRONE_VIEW"));
	/** 机载预览 JPEG 帧（右侧「视区内画面」）；大图用 PATH_DRONE_CHUNK 分片 */
	inline const FString PathDroneFrame(TEXT("PATH_DRONE_FRAME"));
	/** 机载预览 base64 分片（规避 PS Response UTF-16 单包上限） */
	inline const FString PathDroneChunk(TEXT("PATH_DRONE_CHUNK"));
	/** 测量结果变更（完成/清除/取消） */
	inline const FString MeasureChanged(TEXT("MEASURE_CHANGED"));
	/** 作业管控俯视 JPEG 帧 */
	inline const FString PlanViewFrame(TEXT("PLAN_VIEW_FRAME"));
	inline const FString PlanViewChunk(TEXT("PLAN_VIEW_CHUNK"));
}
