#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Engine/World.h"
#include "UDTTypes.h"
#include "UDTCommunicationSubsystem.generated.h"

class UUDTDispatcher;
class UUDTEntityRegistry;
class UUDTActionHandler;
class UUDTScreenLogWidget;
class ABPC_Pawn;
class APlayerController;

DECLARE_DELEGATE_OneParam(FUDTTransportSend, const FString&);

/**
 * 电力数字孪生通信中枢：Transport 回调 + Dispatcher + Registry + Handlers
 */
UCLASS()
class GAMEBASE_API UUDTCommunicationSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** 从任意 WorldContext 的 GameInstance 查找（PIE 优先） */
	static UUDTCommunicationSubsystem* Get();

	UFUNCTION(BlueprintCallable, Category = "UDT")
	void HandleIncomingMessage(const FString& Descriptor);

	UFUNCTION(BlueprintCallable, Category = "UDT")
	void SendToWeb(const FString& JsonOrText);

	/** bLog=false：高频事件不刷屏 */
	void SendToWeb(const FString& JsonOrText, bool bLog);

	/** PlayerController / InputBridge 注册 PixelStreaming 发送回调；bForce=true 可覆盖已有绑定 */
	void BindTransportSend(FUDTTransportSend&& InSend, bool bForce = false);
	void UnbindTransportSend();

	/**
	 * 若尚未绑定发送通道：优先用本地 PlayerController 的 PixelStreamingInput，
	 * 否则回退到 UDTInputBridgeActor。SendToWeb 前会自动调用。
	 */
	bool EnsureTransportSendBound();

	UFUNCTION(BlueprintCallable, Category = "UDT|Debug")
	void EnsureScreenLog(APlayerController* PC);

	UFUNCTION(BlueprintCallable, Category = "UDT|Debug")
	void PrintSceneLog(const FString& Prefix, const FString& Body, FLinearColor Color = FLinearColor(0.55f, 0.85f, 1.f));

	void TryAttachViewportOverlay();

	UFUNCTION(BlueprintCallable, Category = "UDT|Registry")
	UUDTEntityRegistry* GetRegistry() const { return Registry; }

	UFUNCTION(BlueprintCallable, Category = "UDT")
	FString GetActiveSceneId() const { return ActiveSceneId; }

	UFUNCTION(BlueprintCallable, Category = "UDT")
	void SetActiveSceneId(const FString& SceneId) { ActiveSceneId = SceneId; }

	ABPC_Pawn* GetOrbitPawn() const;
	APlayerController* GetLocalPlayerController() const;

	/** PIE/Game 运行世界（避免 Subsystem::GetWorld 落到 Editor World 找不到 POI） */
	UWorld* GetPlayWorld() const;

	void EmitEvent(const FString& EventType, const TSharedPtr<FJsonObject>& Data, bool bLog = true);

	/** elementId = 业务 EntityId；若点的是 POI 且有关联模型，可附带 modelEntityId 供拆解/高亮 */
	UFUNCTION(BlueprintCallable, Category = "UDT|Event")
	void EmitElementClick(
		FName ElementId,
		bool bDoubleClick,
		FVector WorldLocation,
		FName ModelEntityId = NAME_None,
		const FString& ElementType = TEXT(""));

	/** 可选：网页 HTML POI 叠加（默认关，需显式 POI_OVERLAY） */
	UFUNCTION(BlueprintCallable, Category = "UDT|POI")
	void SetPoiWebOverlayEnabled(bool bEnabled);

	UFUNCTION(BlueprintPure, Category = "UDT|POI")
	bool IsPoiWebOverlayEnabled() const { return bPoiWebOverlayEnabled; }

	bool IsTransportBound() const { return TransportSend.IsBound(); }

	TArray<FVector> LastScopePoints;
	TArray<FName> LastBoxSelectIds;
	TMap<FName, TArray<FVector>> CachedPaths;
	FString CurrentWeather;
	FString LastFaultCode;
	FString LastMaintenanceTaskId;
	bool bRenderingEnabled = true;

private:
	void RegisterDefaultHandlers();
	void HandlePostWorldInit(UWorld* World, FWorldInitializationValues IVS);
	void PublishPoiWebLabels();
	void ApplyPoiWebOverlayVisibility();

	UPROPERTY()
	TObjectPtr<UUDTDispatcher> Dispatcher;

	UPROPERTY()
	TObjectPtr<UUDTEntityRegistry> Registry;

	UPROPERTY()
	TArray<TObjectPtr<UUDTActionHandler>> OwnedHandlers;

	UPROPERTY()
	TObjectPtr<UUDTScreenLogWidget> ScreenLog;

	TSharedPtr<class SUDTSceneLogOverlay> ViewportOverlay;
	TSharedPtr<SWidget> ViewportOverlaySlot;
	bool bViewportOverlayAttached = false;
	TArray<FString> ScreenLogLines;
	static constexpr int32 MaxScreenLogLines = 16;

	FDelegateHandle PostWorldInitHandle;
	FString LastHandledDescriptor;
	double LastHandledTime = -1000.0;

	FUDTTransportSend TransportSend;
	FString ActiveSceneId = TEXT("scene-001");

	bool bPoiWebOverlayEnabled = false;
	FTimerHandle PoiOverlayTimerHandle;
};
