#include "CBGPreviewWorld.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"

namespace
{
	constexpr float ScaleToUU = 100.f;
	constexpr float OriginOffset = -320.f * ScaleToUU;
}

void FCBGPreviewWorld::Clear(UWorld* World)
{
	for (auto& Pair : ActorsById)
	{
		if (AActor* Actor = Pair.Value.Get())
		{
			if (IsValid(Actor))
			{
				Actor->Destroy();
			}
		}
	}
	ActorsById.Reset();
	bSpawned = false;
}

AActor* FCBGPreviewWorld::FindActor(const FString& BuildingId) const
{
	if (const TWeakObjectPtr<AActor>* Found = ActorsById.Find(BuildingId))
	{
		return Found->Get();
	}
	return nullptr;
}

void FCBGPreviewWorld::EnsurePreviewActors(UWorld* World, const TArray<FCBGBuildingRecord>& Buildings, float FloorH)
{
	if (!World || Buildings.Num() == 0)
	{
		return;
	}

	if (bSpawned)
	{
		bool bAllValid = true;
		for (const auto& Pair : ActorsById)
		{
			if (!Pair.Value.IsValid())
			{
				bAllValid = false;
				break;
			}
		}
		if (bAllValid && ActorsById.Num() == Buildings.Num())
		{
			return;
		}
		Clear(World);
	}

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Existing = *It;
		if (!IsValid(Existing) || !Existing->ActorHasTag(FName(TEXT("CBG_PreviewBuilding"))))
		{
			continue;
		}

		const FString Label = Existing->GetActorLabel();
		for (const FCBGBuildingRecord& B : Buildings)
		{
			if (Label == FString::Printf(TEXT("CBG Preview %s"), *B.Id))
			{
				ActorsById.Add(B.Id, Existing);
				break;
			}
		}
	}

	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.ObjectFlags |= RF_Transient;
	SpawnParams.bCreateActorPackage = false;

	for (const FCBGBuildingRecord& B : Buildings)
	{
		if (AActor* Existing = FindActor(B.Id))
		{
			if (IsValid(Existing))
			{
				continue;
			}
			ActorsById.Remove(B.Id);
		}

		SpawnParams.Name = NAME_None;

		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(
			AStaticMeshActor::StaticClass(),
			FVector::ZeroVector,
			FRotator::ZeroRotator,
			SpawnParams);
		if (!Actor)
		{
			continue;
		}

		Actor->SetActorLabel(FString::Printf(TEXT("CBG Preview %s"), *B.Id));
		Actor->Tags.Add(FName(TEXT("CBG_PreviewBuilding")));
		if (!B.TemplateId.IsEmpty())
		{
			Actor->Tags.Add(FName(*B.TemplateId));
			Actor->SetFolderPath(FName(TEXT("CBG_P1P2_Preview")));
		}
		else
		{
			Actor->SetFolderPath(FName(TEXT("CBG_Phase1_Preview")));
		}

		UStaticMeshComponent* MeshComp = Actor->GetStaticMeshComponent();
		MeshComp->SetStaticMesh(Cube);
		MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		MeshComp->SetMobility(EComponentMobility::Movable);

		const float HeightM = B.HeightM > 0.f ? B.HeightM : (B.Floors * FloorH);
		const float SizeX = B.W * ScaleToUU;
		const float SizeY = B.D * ScaleToUU;
		const float SizeZ = HeightM * ScaleToUU;
		// BasicShapes/Cube is 100uu (1m); scale factors are meters.
		MeshComp->SetWorldScale3D(FVector(SizeX / 100.f, SizeY / 100.f, SizeZ / 100.f));

		if (B.bWorldPose)
		{
			Actor->SetActorLocation(B.WorldLocationCm);
			// GIS ENU yaw -> UE yaw (same as shp_to_pcg_catalog ue_yaw = -yaw)
			Actor->SetActorRotation(FRotator(0.f, -B.YawDeg, 0.f));
		}
		else
		{
			const FVector Loc(
				OriginOffset + (B.X + B.W * 0.5f) * ScaleToUU,
				OriginOffset + (B.Y + B.D * 0.5f) * ScaleToUU,
				SizeZ * 0.5f);
			Actor->SetActorLocation(Loc);
			Actor->SetActorRotation(FRotator::ZeroRotator);
		}

		FLinearColor Color;
		if (!B.TemplateId.IsEmpty())
		{
			Color = CBGTemplateColor(B.TemplateId);
		}
		else
		{
			Color = B.Status == ECBGBuildingStatus::Done
				? FLinearColor(0.35f, 0.75f, 0.95f)
				: FLinearColor(0.55f, 0.58f, 0.62f);
		}

		if (UMaterialInterface* BaseMat = MeshComp->GetMaterial(0))
		{
			if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BaseMat, Actor))
			{
				MID->SetVectorParameterValue(TEXT("Color"), Color);
				MeshComp->SetMaterial(0, MID);
			}
		}
		MeshComp->SetVisibility(true);

		ActorsById.Add(B.Id, Actor);
	}

	bSpawned = true;
}

void FCBGPreviewWorld::FocusBuilding(UWorld* World, const FString& BuildingId)
{
	AActor* Actor = FindActor(BuildingId);
	if (!Actor || !GEditor)
	{
		return;
	}

	GEditor->SelectNone(true, true, false);
	GEditor->SelectActor(Actor, true, true, true);
	GEditor->MoveViewportCamerasToActor(*Actor, /*bActiveViewportOnly=*/false);
}