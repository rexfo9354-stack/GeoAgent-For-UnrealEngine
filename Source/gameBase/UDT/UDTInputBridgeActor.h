#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "UDTInputBridgeActor.generated.h"

class UPixelStreamingInput;

/**
 * Pixel Streaming ↔ UDT 桥：
 * - 接收 Web emitUIInteraction
 * - BeginPlay 强制 BindTransportSend（与收包同一 PixelStreamingInput）
 *   避免「仅 PC 负责发送」时 GameMode 未用 BPC_PlayerController 导致帧全丢
 */
UCLASS()
class GAMEBASE_API AUDTInputBridgeActor : public AActor
{
	GENERATED_BODY()

public:
	AUDTInputBridgeActor();

	UFUNCTION(BlueprintPure, Category = "UDT")
	static bool IsPresentInWorld(const UWorld* World);

	UPixelStreamingInput* GetPixelStreamingInput() const { return PixelStreamingInput; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PixelStreaming")
	TObjectPtr<UPixelStreamingInput> PixelStreamingInput;

	UFUNCTION()
	void HandlePixelStreamingInput(const FString& Descriptor);
};
