#pragma once

#include "CoreMinimal.h"
#include "UDTEntityComponent.h"
#include "UObject/WeakObjectPtr.h"
#include "UDTEntityRegistry.generated.h"

class AActor;
class UMeshComponent;
class UMaterialInterface;

USTRUCT()
struct FUDTHighlightMeshRestore
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<UMeshComponent> Mesh;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> OriginalMaterials;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> OriginalOverlay = nullptr;

	UPROPERTY()
	bool bWasDisallowNanite = false;
};

/**
 * 业务 ID ↔ Actor / 位置 注册表（Handler 禁止扫全图硬编码名字）
 */
UCLASS(BlueprintType)
class GAMEBASE_API UUDTEntityRegistry : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "UDT|Registry")
	void RegisterActor(FName EntityId, AActor* Actor);

	/** 中文 / 含 # 的业务 ID 请用此接口（FName 不可靠） */
	UFUNCTION(BlueprintCallable, Category = "UDT|Registry")
	void RegisterActorByKey(const FString& EntityId, AActor* Actor);

	UFUNCTION(BlueprintCallable, Category = "UDT|Registry")
	void RegisterLocation(FName EntityId, FVector Location);

	UFUNCTION(BlueprintCallable, Category = "UDT|Registry")
	void RegisterLocationByKey(const FString& EntityId, FVector Location);

	UFUNCTION(BlueprintCallable, Category = "UDT|Registry")
	void Unregister(FName EntityId);

	UFUNCTION(BlueprintCallable, Category = "UDT|Registry")
	void UnregisterByKey(const FString& EntityId);

	UFUNCTION(BlueprintCallable, Category = "UDT|Registry")
	AActor* FindActor(FName EntityId) const;

	UFUNCTION(BlueprintCallable, Category = "UDT|Registry")
	AActor* FindActorByKey(const FString& EntityId) const;

	UFUNCTION(BlueprintCallable, Category = "UDT|Registry")
	bool FindLocation(FName EntityId, FVector& OutLocation) const;

	UFUNCTION(BlueprintCallable, Category = "UDT|Registry")
	bool FindLocationByKey(const FString& EntityId, FVector& OutLocation) const;

	UFUNCTION(BlueprintCallable, Category = "UDT|Registry")
	void GetAllEntityIds(TArray<FName>& OutIds) const;

	UFUNCTION(BlueprintCallable, Category = "UDT|Registry")
	void GetAllEntityIdStrings(TArray<FString>& OutIds) const;

	UFUNCTION(BlueprintCallable, Category = "UDT|Registry")
	FName FindEntityIdByActor(AActor* Actor) const;

	UFUNCTION(BlueprintCallable, Category = "UDT|Registry")
	FString FindEntityIdStringByActor(AActor* Actor) const;

	UFUNCTION(BlueprintCallable, Category = "UDT|Registry")
	void Clear();

	void SetSelected(FName EntityId);
	FName GetSelected() const { return SelectedEntityId; }

	void SetHighlight(
		FName EntityId,
		bool bEnabled,
		const FLinearColor& Color = FLinearColor::Red,
		EUDTHighlightShaderEffect Effect = EUDTHighlightShaderEffect::EmissiveGlow);
	bool IsHighlighted(FName EntityId) const;
	void ClearHighlights();

	void SetActiveLabelFilter(FName LabelType);
	FName GetActiveLabelFilter() const { return ActiveLabelFilter; }

private:
	void RestoreHighlightVisuals(FName EntityId);
	void ApplyHighlightVisuals(
		AActor* Actor,
		FName EntityId,
		const FLinearColor& Color,
		EUDTHighlightShaderEffect Effect);

	TMap<FName, TWeakObjectPtr<AActor>> Actors;
	TMap<FName, FVector> Locations;
	/** 字符串键：稳定支持中文 EntityId（含 1#主变压器） */
	TMap<FString, TWeakObjectPtr<AActor>> ActorsByString;
	TMap<FString, FVector> LocationsByString;
	FName SelectedEntityId;
	TSet<FName> HighlightedIds;
	TMap<FName, FLinearColor> HighlightColors;
	TMap<FName, EUDTHighlightShaderEffect> HighlightEffects;
	TMap<FName, TArray<FUDTHighlightMeshRestore>> HighlightMeshRestores;
	FName ActiveLabelFilter;
};
