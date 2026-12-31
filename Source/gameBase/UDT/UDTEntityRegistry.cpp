#include "UDTEntityRegistry.h"

#include "Components/MeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionFresnel.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSine.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace UDTHighlightInternal
{
#if WITH_EDITORONLY_DATA
	static UMaterialExpression* AddExpr(UMaterial* Material, UMaterialExpression* Expr, int32 X, int32 Y)
	{
		Expr->MaterialExpressionEditorX = X;
		Expr->MaterialExpressionEditorY = Y;
		Material->GetExpressionCollection().AddExpression(Expr);
		return Expr;
	}

	static UMaterial* BuildEffectParent(EUDTHighlightShaderEffect Effect)
	{
		const FName MatName = *FString::Printf(TEXT("M_UDT_HL_%d"), static_cast<int32>(Effect));
		UMaterial* Material = NewObject<UMaterial>(GetTransientPackage(), MatName, RF_Transient);
		if (!Material)
		{
			return nullptr;
		}

		Material->MaterialDomain = MD_Surface;
		Material->TwoSided = true;
		Material->bUsedWithNanite = true;
		Material->bUsedWithStaticLighting = true;
		Material->bUsedWithSkeletalMesh = true;
		Material->bUsedWithInstancedStaticMeshes = true;

		UMaterialExpressionVectorParameter* ColorParam = NewObject<UMaterialExpressionVectorParameter>(Material);
		ColorParam->ParameterName = TEXT("Color");
		ColorParam->DefaultValue = FLinearColor::Red;
		AddExpr(Material, ColorParam, -480, 0);

		UMaterialEditorOnlyData* EditorOnly = Material->GetEditorOnlyData();
		if (!EditorOnly)
		{
			return nullptr;
		}

		switch (Effect)
		{
		case EUDTHighlightShaderEffect::SolidFill:
		{
			Material->BlendMode = BLEND_Opaque;
			Material->SetShadingModel(MSM_Unlit);
			EditorOnly->BaseColor.Expression = ColorParam;
			EditorOnly->EmissiveColor.Expression = ColorParam;
			break;
		}
		case EUDTHighlightShaderEffect::EmissiveGlow:
		{
			Material->BlendMode = BLEND_Opaque;
			Material->SetShadingModel(MSM_Unlit);
			UMaterialExpressionConstant* Boost = NewObject<UMaterialExpressionConstant>(Material);
			Boost->R = 3.5f;
			AddExpr(Material, Boost, -480, 160);
			UMaterialExpressionMultiply* Glow = NewObject<UMaterialExpressionMultiply>(Material);
			Glow->A.Expression = ColorParam;
			Glow->B.Expression = Boost;
			AddExpr(Material, Glow, -220, 40);
			EditorOnly->EmissiveColor.Expression = Glow;
			break;
		}
		case EUDTHighlightShaderEffect::FresnelRim:
		{
			Material->BlendMode = BLEND_Opaque;
			Material->SetShadingModel(MSM_Unlit);
			UMaterialExpressionFresnel* Fresnel = NewObject<UMaterialExpressionFresnel>(Material);
			Fresnel->Exponent = 3.0f;
			Fresnel->BaseReflectFraction = 0.04f;
			AddExpr(Material, Fresnel, -480, 180);
			UMaterialExpressionMultiply* Rim = NewObject<UMaterialExpressionMultiply>(Material);
			Rim->A.Expression = ColorParam;
			Rim->B.Expression = Fresnel;
			AddExpr(Material, Rim, -220, 40);
			UMaterialExpressionConstant* Boost = NewObject<UMaterialExpressionConstant>(Material);
			Boost->R = 4.0f;
			AddExpr(Material, Boost, -220, 200);
			UMaterialExpressionMultiply* Hot = NewObject<UMaterialExpressionMultiply>(Material);
			Hot->A.Expression = Rim;
			Hot->B.Expression = Boost;
			AddExpr(Material, Hot, -40, 40);
			EditorOnly->EmissiveColor.Expression = Hot;
			break;
		}
		case EUDTHighlightShaderEffect::XRayGhost:
		{
			Material->BlendMode = BLEND_Translucent;
			Material->SetShadingModel(MSM_Unlit);
			Material->bUsedWithNanite = false;
			UMaterialExpressionScalarParameter* Opacity = NewObject<UMaterialExpressionScalarParameter>(Material);
			Opacity->ParameterName = TEXT("Opacity");
			Opacity->DefaultValue = 0.45f;
			AddExpr(Material, Opacity, -480, 180);
			EditorOnly->EmissiveColor.Expression = ColorParam;
			EditorOnly->BaseColor.Expression = ColorParam;
			EditorOnly->Opacity.Expression = Opacity;
			break;
		}
		case EUDTHighlightShaderEffect::Pulse:
		{
			Material->BlendMode = BLEND_Opaque;
			Material->SetShadingModel(MSM_Unlit);
			UMaterialExpressionTime* TimeExpr = NewObject<UMaterialExpressionTime>(Material);
			AddExpr(Material, TimeExpr, -700, 180);
			UMaterialExpressionConstant* Speed = NewObject<UMaterialExpressionConstant>(Material);
			Speed->R = 4.0f;
			AddExpr(Material, Speed, -700, 300);
			UMaterialExpressionMultiply* Timed = NewObject<UMaterialExpressionMultiply>(Material);
			Timed->A.Expression = TimeExpr;
			Timed->B.Expression = Speed;
			AddExpr(Material, Timed, -520, 220);
			UMaterialExpressionSine* Wave = NewObject<UMaterialExpressionSine>(Material);
			Wave->Input.Expression = Timed;
			AddExpr(Material, Wave, -340, 220);
			UMaterialExpressionConstant* Half = NewObject<UMaterialExpressionConstant>(Material);
			Half->R = 0.5f;
			AddExpr(Material, Half, -340, 340);
			UMaterialExpressionMultiply* Scaled = NewObject<UMaterialExpressionMultiply>(Material);
			Scaled->A.Expression = Wave;
			Scaled->B.Expression = Half;
			AddExpr(Material, Scaled, -180, 220);
			UMaterialExpressionAdd* Pulse01 = NewObject<UMaterialExpressionAdd>(Material);
			Pulse01->A.Expression = Scaled;
			Pulse01->B.Expression = Half;
			AddExpr(Material, Pulse01, -40, 220);
			UMaterialExpressionConstant* Amp = NewObject<UMaterialExpressionConstant>(Material);
			Amp->R = 3.0f;
			AddExpr(Material, Amp, -40, 340);
			UMaterialExpressionMultiply* Strength = NewObject<UMaterialExpressionMultiply>(Material);
			Strength->A.Expression = Pulse01;
			Strength->B.Expression = Amp;
			AddExpr(Material, Strength, 120, 220);
			UMaterialExpressionMultiply* Glow = NewObject<UMaterialExpressionMultiply>(Material);
			Glow->A.Expression = ColorParam;
			Glow->B.Expression = Strength;
			AddExpr(Material, Glow, 280, 40);
			EditorOnly->EmissiveColor.Expression = Glow;
			break;
		}
		default:
			Material->BlendMode = BLEND_Opaque;
			Material->SetShadingModel(MSM_Unlit);
			EditorOnly->EmissiveColor.Expression = ColorParam;
			break;
		}

		Material->PreEditChange(nullptr);
		Material->PostEditChange();
		Material->ForceRecompileForRendering();
		return Material;
	}
#endif

	static UMaterialInterface* GetEffectParent(EUDTHighlightShaderEffect Effect)
	{
		static TMap<EUDTHighlightShaderEffect, TWeakObjectPtr<UMaterialInterface>> Cache;
		if (TWeakObjectPtr<UMaterialInterface>* Found = Cache.Find(Effect))
		{
			if (UMaterialInterface* Existing = Found->Get())
			{
				return Existing;
			}
		}

#if WITH_EDITORONLY_DATA
		if (UMaterial* Built = BuildEffectParent(Effect))
		{
			Cache.Add(Effect, Built);
			return Built;
		}
#endif

		if (UMaterialInterface* Fallback =
				LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/DefaultMaterial.DefaultMaterial")))
		{
			Cache.Add(Effect, Fallback);
			return Fallback;
		}
		return nullptr;
	}

	static void ForceMeshEffect(UMeshComponent* Mesh, const FLinearColor& Color, EUDTHighlightShaderEffect Effect)
	{
		if (!Mesh)
		{
			return;
		}

		UMaterialInterface* Parent = GetEffectParent(Effect);
		if (!Parent)
		{
			return;
		}

		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Parent, Mesh);
		if (!MID)
		{
			return;
		}

		const FLinearColor Bright(Color.R, Color.G, Color.B, 1.f);
		MID->SetVectorParameterValue(TEXT("Color"), Bright);
		MID->SetScalarParameterValue(TEXT("Opacity"), Effect == EUDTHighlightShaderEffect::XRayGhost ? 0.45f : 1.f);

		const int32 Slots = FMath::Max(Mesh->GetNumMaterials(), 1);
		for (int32 i = 0; i <Slots; ++i)
		{
			Mesh->SetMaterial(i, MID);
		}
		Mesh->SetOverlayMaterial(nullptr);

		if (UStaticMeshComponent* SMC = Cast<UStaticMeshComponent>(Mesh))
		{
			SMC->bDisallowNanite = true;
			SMC->MarkRenderStateDirty();
		}
		else
		{
			Mesh->MarkRenderStateDirty();
		}
	}
}

void UUDTEntityRegistry::RegisterActor(FName EntityId, AActor* Actor)
{
	if (EntityId.IsNone() || !IsValid(Actor))
	{
		return;
	}
	Actors.Add(EntityId, Actor);
	Locations.Add(EntityId, Actor->GetActorLocation());
	RegisterActorByKey(EntityId.ToString(), Actor);
}

void UUDTEntityRegistry::RegisterActorByKey(const FString& EntityId, AActor* Actor)
{
	const FString Key = EntityId.TrimStartAndEnd();
	if (Key.IsEmpty() || !IsValid(Actor))
	{
		return;
	}
	ActorsByString.Add(Key, Actor);
	LocationsByString.Add(Key, Actor->GetActorLocation());
	// ASCII 兼容旧 FName 表
	const FName AsName(*Key);
	if (!AsName.IsNone() && AsName.ToString().Equals(Key, ESearchCase::CaseSensitive))
	{
		Actors.Add(AsName, Actor);
		Locations.Add(AsName, Actor->GetActorLocation());
	}
}

void UUDTEntityRegistry::RegisterLocation(FName EntityId, FVector Location)
{
	if (EntityId.IsNone())
	{
		return;
	}
	Locations.Add(EntityId, Location);
	RegisterLocationByKey(EntityId.ToString(), Location);
}

void UUDTEntityRegistry::RegisterLocationByKey(const FString& EntityId, FVector Location)
{
	const FString Key = EntityId.TrimStartAndEnd();
	if (Key.IsEmpty())
	{
		return;
	}
	LocationsByString.Add(Key, Location);
	const FName AsName(*Key);
	if (!AsName.IsNone() && AsName.ToString().Equals(Key, ESearchCase::CaseSensitive))
	{
		Locations.Add(AsName, Location);
	}
}

void UUDTEntityRegistry::Unregister(FName EntityId)
{
	if (EntityId.IsNone())
	{
		return;
	}
	UnregisterByKey(EntityId.ToString());
	if (HighlightedIds.Contains(EntityId))
	{
		SetHighlight(EntityId, false);
	}
	Actors.Remove(EntityId);
	Locations.Remove(EntityId);
	HighlightedIds.Remove(EntityId);
	HighlightColors.Remove(EntityId);
	HighlightEffects.Remove(EntityId);
	HighlightMeshRestores.Remove(EntityId);
	if (SelectedEntityId == EntityId)
	{
		SelectedEntityId = NAME_None;
	}
}

void UUDTEntityRegistry::UnregisterByKey(const FString& EntityId)
{
	const FString Key = EntityId.TrimStartAndEnd();
	if (Key.IsEmpty())
	{
		return;
	}
	ActorsByString.Remove(Key);
	LocationsByString.Remove(Key);
}

AActor* UUDTEntityRegistry::FindActor(FName EntityId) const
{
	if (const TWeakObjectPtr<AActor>* Weak = Actors.Find(EntityId))
	{
		if (AActor* A = Weak->Get())
		{
			return A;
		}
	}
	return FindActorByKey(EntityId.ToString());
}

AActor* UUDTEntityRegistry::FindActorByKey(const FString& EntityId) const
{
	const FString Key = EntityId.TrimStartAndEnd();
	if (Key.IsEmpty())
	{
		return nullptr;
	}
	if (const TWeakObjectPtr<AActor>* Weak = ActorsByString.Find(Key))
	{
		return Weak->Get();
	}
	// 忽略大小写兜底（英文 ID）
	for (const auto& Pair : ActorsByString)
	{
		if (Pair.Key.Equals(Key, ESearchCase::IgnoreCase))
		{
			return Pair.Value.Get();
		}
	}
	return nullptr;
}

bool UUDTEntityRegistry::FindLocation(FName EntityId, FVector& OutLocation) const
{
	if (const FVector* Loc = Locations.Find(EntityId))
	{
		OutLocation = *Loc;
		return true;
	}
	if (AActor* Actor = FindActor(EntityId))
	{
		OutLocation = Actor->GetActorLocation();
		return true;
	}
	return FindLocationByKey(EntityId.ToString(), OutLocation);
}

bool UUDTEntityRegistry::FindLocationByKey(const FString& EntityId, FVector& OutLocation) const
{
	const FString Key = EntityId.TrimStartAndEnd();
	if (Key.IsEmpty())
	{
		return false;
	}
	if (const FVector* Loc = LocationsByString.Find(Key))
	{
		OutLocation = *Loc;
		return true;
	}
	if (AActor* Actor = FindActorByKey(Key))
	{
		OutLocation = Actor->GetActorLocation();
		return true;
	}
	return false;
}

void UUDTEntityRegistry::GetAllEntityIds(TArray<FName>& OutIds) const
{
	OutIds.Reset();
	TSet<FName> Unique;
	for (const auto& Pair : Actors)
	{
		Unique.Add(Pair.Key);
	}
	for (const auto& Pair : Locations)
	{
		Unique.Add(Pair.Key);
	}
	OutIds = Unique.Array();
}

void UUDTEntityRegistry::GetAllEntityIdStrings(TArray<FString>& OutIds) const
{
	OutIds.Reset();
	TSet<FString> Unique;
	for (const auto& Pair : ActorsByString)
	{
		Unique.Add(Pair.Key);
	}
	for (const auto& Pair : LocationsByString)
	{
		Unique.Add(Pair.Key);
	}
	for (const auto& Pair : Actors)
	{
		Unique.Add(Pair.Key.ToString());
	}
	OutIds = Unique.Array();
}

FName UUDTEntityRegistry::FindEntityIdByActor(AActor* Actor) const
{
	if (!IsValid(Actor))
	{
		return NAME_None;
	}
	for (const auto& Pair : Actors)
	{
		if (Pair.Value.Get() == Actor)
		{
			return Pair.Key;
		}
	}
	const FString S = FindEntityIdStringByActor(Actor);
	return S.IsEmpty() ? NAME_None : FName(*S);
}

FString UUDTEntityRegistry::FindEntityIdStringByActor(AActor* Actor) const
{
	if (!IsValid(Actor))
	{
		return FString();
	}
	for (const auto& Pair : ActorsByString)
	{
		if (Pair.Value.Get() == Actor)
		{
			return Pair.Key;
		}
	}
	return FString();
}

void UUDTEntityRegistry::Clear()
{
	ClearHighlights();
	Actors.Reset();
	Locations.Reset();
	ActorsByString.Reset();
	LocationsByString.Reset();
	SelectedEntityId = NAME_None;
	ActiveLabelFilter = NAME_None;
}

void UUDTEntityRegistry::SetSelected(FName EntityId)
{
	SelectedEntityId = EntityId;
}

void UUDTEntityRegistry::RestoreHighlightVisuals(FName EntityId)
{
	if (const TArray<FUDTHighlightMeshRestore>* List = HighlightMeshRestores.Find(EntityId))
	{
		for (const FUDTHighlightMeshRestore& Restore : *List)
		{
			if (UMeshComponent* Mesh = Restore.Mesh.Get())
			{
				const int32 Num = FMath::Min(Mesh->GetNumMaterials(), Restore.OriginalMaterials.Num());
				for (int32 i = 0; i < Num; ++i)
				{
					Mesh->SetMaterial(i, Restore.OriginalMaterials[i]);
				}
				Mesh->SetOverlayMaterial(Restore.OriginalOverlay);
				if (UStaticMeshComponent* SMC = Cast<UStaticMeshComponent>(Mesh))
				{
					SMC->bDisallowNanite = Restore.bWasDisallowNanite;
					SMC->MarkRenderStateDirty();
				}
				else
				{
					Mesh->MarkRenderStateDirty();
				}
			}
		}
	}
	HighlightMeshRestores.Remove(EntityId);
}

void UUDTEntityRegistry::ApplyHighlightVisuals(
	AActor* Actor,
	FName EntityId,
	const FLinearColor& Color,
	EUDTHighlightShaderEffect Effect)
{
	if (!IsValid(Actor))
	{
		return;
	}

	RestoreHighlightVisuals(EntityId);

	TArray<UMeshComponent*> Meshes;
	Actor->GetComponents<UMeshComponent>(Meshes);
	if (Meshes.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("UDT Highlight: actor %s has no MeshComponent"), *Actor->GetName());
		return;
	}

	TArray<FUDTHighlightMeshRestore> Restores;
	Restores.Reserve(Meshes.Num());

	for (UMeshComponent* Mesh : Meshes)
	{
		if (!Mesh)
		{
			continue;
		}

		FUDTHighlightMeshRestore Restore;
		Restore.Mesh = Mesh;
		Restore.OriginalOverlay = Mesh->GetOverlayMaterial();
		if (UStaticMeshComponent* SMC = Cast<UStaticMeshComponent>(Mesh))
		{
			Restore.bWasDisallowNanite = SMC->bDisallowNanite;
		}
		for (int32 i = 0; i < Mesh->GetNumMaterials(); ++i)
		{
			Restore.OriginalMaterials.Add(Mesh->GetMaterial(i));
		}
		if (Restore.OriginalMaterials.Num() == 0)
		{
			Restore.OriginalMaterials.Add(nullptr);
		}
		Restores.Add(Restore);

		UDTHighlightInternal::ForceMeshEffect(Mesh, Color, Effect);
	}

	HighlightMeshRestores.Add(EntityId, MoveTemp(Restores));
	UE_LOG(
		LogTemp,
		Display,
		TEXT("UDT Highlight ON id=%s effect=%s actor=%s meshes=%d"),
		*EntityId.ToString(),
		*UUDTEntityComponent::ShaderEffectToString(Effect),
		*Actor->GetActorLabel(),
		Meshes.Num());
}

void UUDTEntityRegistry::SetHighlight(
	FName EntityId,
	bool bEnabled,
	const FLinearColor& Color,
	EUDTHighlightShaderEffect Effect)
{
	AActor* Actor = FindActor(EntityId);
	if (bEnabled)
	{
		HighlightedIds.Add(EntityId);
		HighlightColors.Add(EntityId, Color);
		HighlightEffects.Add(EntityId, Effect);
	}
	else
	{
		HighlightedIds.Remove(EntityId);
		HighlightColors.Remove(EntityId);
		HighlightEffects.Remove(EntityId);
		RestoreHighlightVisuals(EntityId);
	}

	if (!IsValid(Actor))
	{
		UE_LOG(LogTemp, Warning, TEXT("UDT Highlight: entity not in registry: %s"), *EntityId.ToString());
		return;
	}

	TArray<UPrimitiveComponent*> Prims;
	Actor->GetComponents<UPrimitiveComponent>(Prims);
	for (UPrimitiveComponent* Prim : Prims)
	{
		if (!Prim)
		{
			continue;
		}
		Prim->SetRenderCustomDepth(bEnabled);
		Prim->SetCustomDepthStencilValue(bEnabled ? 1 : 0);
	}

	if (bEnabled)
	{
		// BLINK protocol type uses Pulse shader if caller passed Solid/Emissive without explicit pulse
		ApplyHighlightVisuals(Actor, EntityId, Color, Effect);
	}
}

bool UUDTEntityRegistry::IsHighlighted(FName EntityId) const
{
	return HighlightedIds.Contains(EntityId);
}

void UUDTEntityRegistry::ClearHighlights()
{
	TArray<FName> Ids = HighlightedIds.Array();
	for (const FName& Id : Ids)
	{
		SetHighlight(Id, false);
	}
	HighlightedIds.Reset();
	HighlightColors.Reset();
	HighlightEffects.Reset();
	HighlightMeshRestores.Reset();
}

void UUDTEntityRegistry::SetActiveLabelFilter(FName LabelType)
{
	ActiveLabelFilter = LabelType;
}
