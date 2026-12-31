#include "UDTMeasureHandler.h"

#include "BPC_Pawn.h"
#include "MeasureToolActor.h"
#include "UDTCommunicationSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

void UUDTMeasureHandler::GetSupportedActions(TArray<FName>& OutActions) const
{
	OutActions.Add(UDTActionTypes::Measure);
}

FUDTActionResult UUDTMeasureHandler::HandleAction(const FUDTActionEnvelope& Envelope)
{
	UUDTCommunicationSubsystem* UDT = GetUDT();
	if (!UDT)
	{
		return FUDTActionResult::Fail(TEXT("UDT missing"));
	}

	UWorld* World = nullptr;
	if (APlayerController* PC = UDT->GetLocalPlayerController())
	{
		World = PC->GetWorld();
	}
	if (!World)
	{
		if (ABPC_Pawn* Pawn = UDT->GetOrbitPawn())
		{
			World = Pawn->GetWorld();
		}
	}
	if (!World)
	{
		World = UDT->GetWorld();
	}
	if (!World)
	{
		return FUDTActionResult::Fail(TEXT("No world for measure"));
	}

	AMeasureToolActor* Tool = AMeasureToolActor::GetOrCreate(World);
	if (!Tool)
	{
		return FUDTActionResult::Fail(TEXT("Failed to spawn MeasureTool"));
	}

	FString MeasureType = GetParamString(Envelope, TEXT("measureType")).ToUpper();
	FString OperateType = GetParamString(Envelope, TEXT("operateType")).ToUpper();
	if (MeasureType.IsEmpty())
	{
		MeasureType = OperateType;
	}

	TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("measureType"), MeasureType);
	Data->SetStringField(TEXT("operateType"), OperateType);

	if (MeasureType == TEXT("CLEAR") || OperateType == TEXT("CLEAR"))
	{
		Tool->ClearAllMeasurements();
		Data->SetStringField(TEXT("status"), TEXT("cleared"));
		return FUDTActionResult::Ok(Data);
	}

	if (MeasureType == TEXT("CANCEL") || OperateType == TEXT("CANCEL"))
	{
		Tool->CancelMeasuring();
		Data->SetStringField(TEXT("status"), TEXT("cancelled"));
		return FUDTActionResult::Ok(Data);
	}

	if (MeasureType == TEXT("VERTICAL"))
	{
		Tool->StartVerticalMeasure();
		Data->SetStringField(TEXT("status"), TEXT("started"));
		UDT->PrintSceneLog(TEXT("MEASURE"), TEXT("Distance: pick 2 points"), FLinearColor(0.3f, 0.9f, 1.f));
		return FUDTActionResult::Ok(Data);
	}

	if (MeasureType == TEXT("AREA"))
	{
		Tool->StartAreaMeasure();
		Data->SetStringField(TEXT("status"), TEXT("started"));
		UDT->PrintSceneLog(TEXT("MEASURE"), TEXT("Area: pick vertices, close or double-click"), FLinearColor(0.3f, 0.9f, 1.f));
		return FUDTActionResult::Ok(Data);
	}

	if (MeasureType == TEXT("GIS_SYNC"))
	{
		const TSharedPtr<FJsonObject> Params = GetParams(Envelope);
		bool bClear = true;
		if (Params.IsValid() && Params->HasField(TEXT("clear")))
		{
			bClear = Params->GetBoolField(TEXT("clear"));
		}
		if (bClear)
		{
			Tool->ClearGisOverlay();
		}
		int32 Drawn = 0;
		const TArray<TSharedPtr<FJsonValue>>* Features = nullptr;
		if (Params.IsValid() && Params->TryGetArrayField(TEXT("features"), Features) && Features)
		{
			for (const TSharedPtr<FJsonValue>& Item : *Features)
			{
				const TSharedPtr<FJsonObject>* Obj = nullptr;
				if (!Item.IsValid() || !Item->TryGetObject(Obj) || !Obj || !Obj->IsValid())
				{
					continue;
				}
				FString Kind;
				(*Obj)->TryGetStringField(TEXT("kind"), Kind);
				FString ColorHex;
				(*Obj)->TryGetStringField(TEXT("color"), ColorHex);
				ColorHex = ColorHex.TrimStartAndEnd();
				if (ColorHex.StartsWith(TEXT("#")))
				{
					ColorHex = ColorHex.RightChop(1);
				}
				FColor Color(0, 229, 255);
				if (ColorHex.Len() >= 6)
				{
					Color = FColor(
						static_cast<uint8>(FParse::HexNumber(*ColorHex.Mid(0, 2))),
						static_cast<uint8>(FParse::HexNumber(*ColorHex.Mid(2, 2))),
						static_cast<uint8>(FParse::HexNumber(*ColorHex.Mid(4, 2))));
				}
				const TArray<TSharedPtr<FJsonValue>>* PointArr = nullptr;
				TArray<FVector> Points;
				if ((*Obj)->TryGetArrayField(TEXT("points"), PointArr) && PointArr)
				{
					for (const TSharedPtr<FJsonValue>& P : *PointArr)
					{
						const TArray<TSharedPtr<FJsonValue>>* Xyz = nullptr;
						if (!P.IsValid() || !P->TryGetArray(Xyz) || !Xyz || Xyz->Num() < 2)
						{
							continue;
						}
						const double X = (*Xyz)[0]->AsNumber();
						const double Y = (*Xyz)[1]->AsNumber();
						const double Z = Xyz->Num() > 2 ? (*Xyz)[2]->AsNumber() : 0.0;
						Points.Add(FVector(X, Y, Z));
					}
				}
				if (Points.Num() == 0)
				{
					continue;
				}
				Tool->AddGisShape(Kind, Color, Points);
				++Drawn;
			}
		}
		Data->SetStringField(TEXT("status"), TEXT("gis"));
		Data->SetNumberField(TEXT("drawn"), Drawn);
		Data->SetBoolField(TEXT("clear"), bClear);
		UDT->PrintSceneLog(
			TEXT("GIS"),
			FString::Printf(TEXT("mapped %d shapes%s"), Drawn, bClear ? TEXT(" (replaced)") : TEXT("")),
			FLinearColor(0.f, 0.9f, 1.f));
		return FUDTActionResult::Ok(Data);
	}

	return FUDTActionResult::Fail(FString::Printf(TEXT("Unsupported measureType: %s"), *MeasureType));
}
