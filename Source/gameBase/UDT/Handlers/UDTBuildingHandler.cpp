#include "UDTBuildingHandler.h"

#include "BPC_Pawn.h"
#include "BuildingFloorService.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "UDTCommunicationSubsystem.h"
#include "UDTTypes.h"

void UUDTBuildingHandler::GetSupportedActions(TArray<FName>& OutActions) const
{
	OutActions.Add(UDTActionTypes::BuildingFloor);
}

FUDTActionResult UUDTBuildingHandler::HandleAction(const FUDTActionEnvelope& Envelope)
{
	UUDTCommunicationSubsystem* UDT = GetUDT();
	if (!UDT)
	{
		return FUDTActionResult::Fail(TEXT("UDT missing"));
	}

	UWorld* World = nullptr;
	if (ABPC_Pawn* Pawn = UDT->GetOrbitPawn())
	{
		World = Pawn->GetWorld();
	}
	if (!World)
	{
		if (UGameInstance* GI = UDT->GetGameInstance())
		{
			World = GI->GetWorld();
		}
	}
	if (!World)
	{
		UDT->PrintSceneLog(TEXT("FLOOR"), TEXT("无可用 World（请 PIE）"), FLinearColor(1.f, 0.4f, 0.35f));
		return FUDTActionResult::Fail(TEXT("No world"));
	}

	UBuildingFloorService* Floors = UBuildingFloorService::Get(World);
	if (!Floors)
	{
		return FUDTActionResult::Fail(TEXT("BuildingFloorService missing"));
	}

	const FString BuildingId = GetParamString(Envelope, TEXT("buildingId"), TEXT("Object7"));
	const FString Op = GetParamString(Envelope, TEXT("floorOp"), TEXT("FOCUS")).ToUpper();

	double Num = 0;
	float Spacing = -1.f;
	float Duration = -1.f;
	if (GetParamNumber(Envelope, TEXT("spacing"), Num))
	{
		Spacing = static_cast<float>(Num);
	}
	if (GetParamNumber(Envelope, TEXT("duration"), Num))
	{
		Duration = static_cast<float>(Num);
	}
	if (GetParamNumber(Envelope, TEXT("drawDistance"), Num))
	{
		const float DrawDist = static_cast<float>(Num);
		if (DrawDist > 0.f)
		{
			Floors->DrawDistance = DrawDist;
		}
	}

	bool bOk = false;
	if (Op == TEXT("FOCUS"))
	{
		bOk = Floors->Focus(BuildingId);
	}
	else if (Op == TEXT("EXPAND"))
	{
		Floors->EnsureBound(BuildingId);
		bOk = Floors->Expand(Spacing, Duration);
	}
	else if (Op == TEXT("COLLAPSE"))
	{
		Floors->EnsureBound(BuildingId);
		bOk = Floors->Collapse(Duration);
	}
	else if (Op == TEXT("DRAW"))
	{
		Floors->EnsureBound(BuildingId);
		int32 FloorIndex = 1;
		if (GetParamNumber(Envelope, TEXT("floorIndex"), Num))
		{
			FloorIndex = static_cast<int32>(Num);
		}
		bOk = Floors->DrawFloor(FloorIndex, Duration);
	}
	else if (Op == TEXT("UNDRAW"))
	{
		Floors->EnsureBound(BuildingId);
		bOk = Floors->Undraw(Duration);
	}
	else if (Op == TEXT("RESET"))
	{
		Floors->EnsureBound(BuildingId);
		bOk = Floors->ResetAll();
	}
	else
	{
		return FUDTActionResult::Fail(FString::Printf(TEXT("Unknown floorOp: %s"), *Op));
	}

	TSharedRef<FJsonObject> Data = Floors->BuildStateJson();
	Data->SetStringField(TEXT("floorOp"), Op);
	if (!bOk)
	{
		UDT->PrintSceneLog(TEXT("FLOOR"), FString::Printf(TEXT("%s failed"), *Op), FLinearColor(1.f, 0.45f, 0.35f));
		FUDTActionResult Fail = FUDTActionResult::Fail(TEXT("BUILDING_FLOOR failed"));
		Fail.Data = Data;
		return Fail;
	}

	UDT->PrintSceneLog(
		TEXT("FLOOR"),
		FString::Printf(TEXT("%s ok building=%s"), *Op, *BuildingId),
		FLinearColor(0.45f, 0.9f, 0.55f));
	return FUDTActionResult::Ok(Data);
}