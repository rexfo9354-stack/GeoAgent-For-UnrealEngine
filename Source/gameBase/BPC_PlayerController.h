#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "BPC_PlayerController.generated.h"

class UPixelStreamingInput;
class ABPC_Pawn;
class UUDTCommunicationSubsystem;

/**
 * Pixel Streaming 传输层：收发原始字符串，业务路由交给 UUDTCommunicationSubsystem。
 */
UCLASS(BlueprintType, Blueprintable)
class GAMEBASE_API ABPC_PlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ABPC_PlayerController();

	UFUNCTION(BlueprintCallable, Category = "UDT|Registry")
	void RegisterFlyTarget(FName TargetId, AActor* Target);

	UFUNCTION(BlueprintCallable, Category = "UDT|Registry")
	void RegisterFlyLocation(FName TargetId, FVector Location);

	UFUNCTION(BlueprintCallable, Category = "UDT|Registry")
	void UnregisterFlyTarget(FName TargetId);

	UFUNCTION(BlueprintCallable, Category = "UDT|Registry")
	void RegisterEntity(FName EntityId, AActor* Actor);

	UFUNCTION(BlueprintCallable, Category = "PixelStreaming|Business")
	void SendToWeb(const FString& JsonOrText);

	/** 编辑器预填位置（BeginPlay 灌入 Registry） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UDT|Registry")
	TMap<FName, FVector> DefaultFlyLocations;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PixelStreaming")
	TObjectPtr<UPixelStreamingInput> PixelStreamingInput;

	UFUNCTION()
	void HandlePixelStreamingInput(const FString& Descriptor);

	UUDTCommunicationSubsystem* GetUDT() const;
};
