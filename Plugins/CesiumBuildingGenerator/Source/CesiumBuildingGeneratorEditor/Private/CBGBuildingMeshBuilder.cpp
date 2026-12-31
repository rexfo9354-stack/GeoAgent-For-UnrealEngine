#include "CBGBuildingMeshBuilder.h"

#include "CBGMockData.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "KismetProceduralMeshLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace
{
	constexpr float MetersToUU = 100.f;

	const FName GeneratedTag(TEXT("CBG_GeneratedBaseMesh"));
	const TCHAR* BasicShapeMaterialPath =
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");

	UStaticMeshComponent* GetPreviewStaticMesh(const AActor* Actor)
	{
		if (const AStaticMeshActor* StaticMeshActor = Cast<AStaticMeshActor>(Actor))
		{
			return StaticMeshActor->GetStaticMeshComponent();
		}
		return nullptr;
	}
}

FString FCBGBuildingMeshBuilder::MakeComponentName(const FString& BuildingId)
{
	return FString::Printf(TEXT("%s_Base"), *BuildingId);
}

UProceduralMeshComponent* FCBGBuildingMeshBuilder::FindGeneratedMesh(const AActor* Actor)
{
	if (!Actor)
	{
		return nullptr;
	}

	TArray<UProceduralMeshComponent*> Components;
	Actor->GetComponents<UProceduralMeshComponent>(Components);
	for (UProceduralMeshComponent* Component : Components)
	{
		if (Component && Component->ComponentHasTag(GeneratedTag))
		{
			return Component;
		}
	}
	return nullptr;
}

bool FCBGBuildingMeshBuilder::HasGeneratedMesh(const AActor* Actor)
{
	return FindGeneratedMesh(Actor) != nullptr;
}

FCBGBuildingMeshStats FCBGBuildingMeshBuilder::ApplyToActor(
	AActor* Actor,
	const FCBGBuildingRecord& Record,
	float FloorH)
{
	FCBGBuildingMeshStats Stats;
	Stats.ComponentName = MakeComponentName(Record.Id);

	if (!Actor || !IsValid(Actor))
	{
		Stats.Message = TEXT("预览 Actor 无效");
		return Stats;
	}

	const float SafeFloorH = FMath::Max(FloorH, 1.f);
	const FVector SizeMeters(
		FMath::Max(Record.W, 1.f),
		FMath::Max(Record.D, 1.f),
		FMath::Max(Record.Floors, 1) * SafeFloorH);
	const FVector SizeUU = SizeMeters * MetersToUU;

	// Build a correctly wound / normalised box with the engine helper. This avoids the
	// broken winding + missing tangents of the old console script.
	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FProcMeshTangent> Tangents;
	UKismetProceduralMeshLibrary::GenerateBoxMesh(
		SizeUU * 0.5f,
		Vertices,
		Triangles,
		Normals,
		UVs,
		Tangents);

	if (Vertices.Num() == 0 || Triangles.Num() == 0)
	{
		Stats.Message = TEXT("GenerateBoxMesh 返回空几何");
		return Stats;
	}

	UProceduralMeshComponent* Mesh = FindGeneratedMesh(Actor);
	if (!Mesh)
	{
		UObject* Outer = Actor;
		const FName DesiredName(*Stats.ComponentName);
		const FName UniqueName = MakeUniqueObjectName(
			Outer,
			UProceduralMeshComponent::StaticClass(),
			DesiredName);

		Mesh = NewObject<UProceduralMeshComponent>(
			Outer,
			UProceduralMeshComponent::StaticClass(),
			UniqueName,
			RF_Transactional);
		if (!Mesh)
		{
			Stats.Message = TEXT("创建 UProceduralMeshComponent 失败");
			return Stats;
		}

		Mesh->ComponentTags.Add(GeneratedTag);
		Mesh->SetupAttachment(Actor->GetRootComponent());
		Actor->AddInstanceComponent(Mesh);
		Mesh->RegisterComponent();
	}
	else
	{
		Mesh->ClearAllMeshSections();
	}

	Mesh->bUseAsyncCooking = false;
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetVisibility(true);

	Mesh->CreateMeshSection_LinearColor(
		/*SectionIndex=*/0,
		Vertices,
		Triangles,
		Normals,
		UVs,
		TArray<FLinearColor>(),
		Tangents,
		/*bCreateCollision=*/false);

	// The preview actor's root is the scaled static-mesh component. Override the world
	// transform so the generated shell uses real metres and is not double-scaled.
	Mesh->SetWorldLocationAndRotation(
		Actor->GetActorLocation(),
		Actor->GetActorQuat());
	Mesh->SetWorldScale3D(FVector::OneVector);

	// Keep the original static mesh component as the actor root and simply hide it.
	// Do not propagate: the generated component is attached as its child and must stay visible.
	if (UStaticMeshComponent* PreviewMesh = GetPreviewStaticMesh(Actor))
	{
		PreviewMesh->SetVisibility(false, false);
	}

	// Facade colour from the selected style, falling back to the status colour.
	FLinearColor Color = CBGBuildingStatusColor(Record.Status);
	const TArray<FCBGStyleDef>& Styles = FCBGMockData::GetStyles();
	if (Styles.IsValidIndex(Record.StyleIndex))
	{
		Color = Styles[Record.StyleIndex].WallColor;
	}

	// Always build from the base BasicShapeMaterial: the preview component's slot holds a
	// MaterialInstanceDynamic, and a MID is not a valid parent for another MID.
	UMaterialInterface* BaseMaterial =
		LoadObject<UMaterialInterface>(nullptr, BasicShapeMaterialPath);
	if (BaseMaterial)
	{
		if (UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(BaseMaterial, Mesh))
		{
			Mid->SetVectorParameterValue(TEXT("Color"), Color);
			Mesh->SetMaterial(0, Mid);
		}
		else
		{
			Mesh->SetMaterial(0, BaseMaterial);
		}
	}

	Stats.bSuccess = true;
	Stats.VertexCount = Vertices.Num();
	Stats.TriangleCount = Triangles.Num() / 3;
	Stats.SizeMeters = SizeMeters;
	Stats.ComponentName = Mesh->GetName();
	Stats.Message = TEXT("ok");
	return Stats;
}

bool FCBGBuildingMeshBuilder::RestoreRawPreview(AActor* Actor)
{
	if (!Actor || !IsValid(Actor))
	{
		return false;
	}

	bool bRemoved = false;
	TArray<UProceduralMeshComponent*> Components;
	Actor->GetComponents<UProceduralMeshComponent>(Components);
	for (UProceduralMeshComponent* Component : Components)
	{
		if (Component && Component->ComponentHasTag(GeneratedTag))
		{
			Actor->RemoveInstanceComponent(Component);
			Component->DestroyComponent();
			bRemoved = true;
		}
	}

	if (UStaticMeshComponent* PreviewMesh = GetPreviewStaticMesh(Actor))
	{
		PreviewMesh->SetVisibility(true, false);
	}

	return bRemoved;
}
