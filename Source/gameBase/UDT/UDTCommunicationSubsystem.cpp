#include "UDTCommunicationSubsystem.h"

#include "BPC_Pawn.h"
#include "POIActor.h"
#include "Blueprint/UserWidget.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "GameFramework/PlayerController.h"
#include "PixelStreamingInputComponent.h"
#include "UObject/UObjectIterator.h"
#include "SUDTSceneLogOverlay.h"
#include "UDTDispatcher.h"
#include "UDTEntityRegistry.h"
#include "UDTInputBridgeActor.h"
#include "UDTScreenLogWidget.h"
#include "Handlers/UDTViewHandler.h"
#include "Handlers/UDTModelHandler.h"
#include "Handlers/UDTSelectHandler.h"
#include "Handlers/UDTSpatialHandler.h"
#include "Handlers/UDTRealtimeHandler.h"
#include "Handlers/UDTOpsHandler.h"
#include "Handlers/UDTBuildingHandler.h"
#include "Handlers/UDTMeasureHandler.h"
#include "Handlers/UDTPlanHandler.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#if WITH_EDITOR
#include "Editor.h"
#include "EditorViewportClient.h"
#include "LevelEditorViewport.h"
#include "SceneView.h"
#endif

namespace
{
	UWorld* ResolvePoiOverlayWorld(const UGameInstance* GI)
	{
		if (GI)
		{
			if (UWorld* W = GI->GetWorld())
			{
				return W;
			}
		}
		if (GEngine)
		{
			for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
			{
				if (Ctx.World() && Ctx.World()->IsGameWorld())
				{
					return Ctx.World();
				}
			}
		}
#if WITH_EDITOR
		if (GEditor)
		{
			if (UWorld* EW = GEditor->GetEditorWorldContext().World())
			{
				return EW;
			}
		}
#endif
		return nullptr;
	}

	bool ProjectPoiToViewport(
		APlayerController* PC,
		const FVector& WorldLoc,
		FVector2D& OutScreen,
		int32& OutViewX,
		int32& OutViewY)
	{
		if (PC && PC->ProjectWorldLocationToScreen(WorldLoc, OutScreen, true))
		{
			PC->GetViewportSize(OutViewX, OutViewY);
			OutViewX = FMath::Max(OutViewX, 1);
			OutViewY = FMath::Max(OutViewY, 1);
			return true;
		}

#if WITH_EDITOR
		FLevelEditorViewportClient* VC = GCurrentLevelEditingViewportClient;
		if (VC && VC->Viewport)
		{
			const FIntPoint Size = VC->Viewport->GetSizeXY();
			OutViewX = FMath::Max(Size.X, 1);
			OutViewY = FMath::Max(Size.Y, 1);

			FSceneViewFamilyContext ViewFamily(FSceneViewFamily::ConstructionValues(
				VC->Viewport,
				VC->GetScene(),
				VC->EngineShowFlags)
				.SetRealtimeUpdate(VC->IsRealtime()));
			if (FSceneView* View = VC->CalcSceneView(&ViewFamily))
			{
				return View->WorldToPixel(WorldLoc, OutScreen);
			}
		}
#endif
		return false;
	}
}

UUDTCommunicationSubsystem* UUDTCommunicationSubsystem::Get()
{
	if (!GEngine)
	{
		return nullptr;
	}
	for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
	{
		if (UGameInstance* GI = Ctx.OwningGameInstance)
		{
			if (UUDTCommunicationSubsystem* UDT = GI->GetSubsystem<UUDTCommunicationSubsystem>())
			{
				return UDT;
			}
		}
	}
	return nullptr;
}

void UUDTCommunicationSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Registry = NewObject<UUDTEntityRegistry>(this);
	Dispatcher = NewObject<UUDTDispatcher>(this);
	Dispatcher->Initialize(this);
	RegisterDefaultHandlers();

	PostWorldInitHandle = FWorldDelegates::OnPostWorldInitialization.AddUObject(
		this, &UUDTCommunicationSubsystem::HandlePostWorldInit);
}

void UUDTCommunicationSubsystem::Deinitialize()
{
	if (PostWorldInitHandle.IsValid())
	{
		FWorldDelegates::OnPostWorldInitialization.Remove(PostWorldInitHandle);
		PostWorldInitHandle.Reset();
	}

	if (UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr)
	{
		World->GetTimerManager().ClearTimer(PoiOverlayTimerHandle);
	}
	bPoiWebOverlayEnabled = false;

	UnbindTransportSend();
	if (bViewportOverlayAttached && GEngine && GEngine->GameViewport && ViewportOverlaySlot.IsValid())
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(ViewportOverlaySlot.ToSharedRef());
	}
	bViewportOverlayAttached = false;
	ViewportOverlay.Reset();
	ViewportOverlaySlot.Reset();

	if (IsValid(ScreenLog))
	{
		ScreenLog->RemoveFromParent();
	}
	ScreenLog = nullptr;
	OwnedHandlers.Reset();
	Dispatcher = nullptr;
	Registry = nullptr;
	Super::Deinitialize();
}

void UUDTCommunicationSubsystem::HandlePostWorldInit(UWorld* World, FWorldInitializationValues /*IVS*/)
{
	if (!World || !World->IsGameWorld())
	{
		return;
	}

	bool bHasBridge = false;
	for (TActorIterator<AUDTInputBridgeActor> It(World); It; ++It)
	{
		bHasBridge = true;
		break;
	}
	if (!bHasBridge)
	{
		FActorSpawnParameters Params;
		Params.Name = TEXT("UDTInputBridge");
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		World->SpawnActor<AUDTInputBridgeActor>(AUDTInputBridgeActor::StaticClass(), Params);
		UE_LOG(LogTemp, Display, TEXT("[UDT] Spawned UDTInputBridgeActor in world %s"), *World->GetName());
	}

	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([this]()
	{
		PrintSceneLog(TEXT("SYS"), TEXT("UDT InputBridge ready"), FLinearColor(0.3f, 0.9f, 0.6f));
	}));
}

void UUDTCommunicationSubsystem::RegisterDefaultHandlers()
{
	auto AddHandler = [this](UUDTActionHandler* Handler)
	{
		if (!Handler)
		{
			return;
		}
		OwnedHandlers.Add(Handler);
		Dispatcher->RegisterHandler(Handler);
	};

	AddHandler(NewObject<UUDTViewHandler>(this));
	AddHandler(NewObject<UUDTModelHandler>(this));
	AddHandler(NewObject<UUDTSelectHandler>(this));
	AddHandler(NewObject<UUDTSpatialHandler>(this));
	AddHandler(NewObject<UUDTRealtimeHandler>(this));
	AddHandler(NewObject<UUDTOpsHandler>(this));
	AddHandler(NewObject<UUDTBuildingHandler>(this));
	AddHandler(NewObject<UUDTMeasureHandler>(this));
	AddHandler(NewObject<UUDTPlanHandler>(this));
}

void UUDTCommunicationSubsystem::TryAttachViewportOverlay()
{
	bViewportOverlayAttached = false;
}

void UUDTCommunicationSubsystem::EnsureScreenLog(APlayerController* /*PC*/)
{
	if (GEngine)
	{
		GEngine->bEnableOnScreenDebugMessages = true;
		GEngine->bEnableOnScreenDebugMessagesDisplay = true;
	}

	if (IsValid(ScreenLog))
	{
		ScreenLog->RemoveFromParent();
		ScreenLog = nullptr;
	}

	PrintSceneLog(TEXT("SYS"), TEXT("UDT 日志仅输出到 Output Log / 网页（避免挡鼠标拖拽）"), FLinearColor(0.3f, 0.9f, 0.6f));
}

void UUDTCommunicationSubsystem::PrintSceneLog(const FString& Prefix, const FString& Body, FLinearColor Color)
{
	const FString Time = FDateTime::Now().ToString(TEXT("HH:mm:ss"));
	FString Compact = Body;
	Compact.ReplaceInline(TEXT("\r"), TEXT(""));
	Compact.ReplaceInline(TEXT("\n"), TEXT(" "));
	if (Compact.Len() > 360)
	{
		Compact = Compact.Left(360) + TEXT("…");
	}

	const FString Line = FString::Printf(TEXT("[%s] %s %s"), *Time, *Prefix, *Compact);
	ScreenLogLines.Insert(Line, 0);
	while (ScreenLogLines.Num() > MaxScreenLogLines)
	{
		ScreenLogLines.RemoveAt(ScreenLogLines.Num() - 1);
	}

	// LABEL_MANAGE 用 Display，便于排查 Web 筛选；其它仍 Verbose 防刷屏
	if (Prefix.Equals(TEXT("Web→UE")) && Compact.Contains(TEXT("LABEL_MANAGE")))
	{
		UE_LOG(LogTemp, Display, TEXT("[UDT] %s %s"), *Prefix, *Compact);
	}
	else
	{
		UE_LOG(LogTemp, Verbose, TEXT("[UDT] %s %s"), *Prefix, *Compact);
	}

	// 不再打 AddOnScreenDebugMessage：会挡拖拽命中，且长时间堆积加重渲染/输入开销
	(void)Color;
	(void)Line;
}

void UUDTCommunicationSubsystem::HandleIncomingMessage(const FString& Descriptor)
{
	const double Now = FPlatformTime::Seconds();
	if (Descriptor == LastHandledDescriptor && (Now - LastHandledTime) < 0.08)
	{
		return;
	}
	LastHandledDescriptor = Descriptor;
	LastHandledTime = Now;

	PrintSceneLog(TEXT("Web→UE"), Descriptor, FLinearColor(0.45f, 0.75f, 1.f));

	if (Dispatcher)
	{
		Dispatcher->DispatchRaw(Descriptor);
	}
}

void UUDTCommunicationSubsystem::SendToWeb(const FString& JsonOrText)
{
	SendToWeb(JsonOrText, true);
}

void UUDTCommunicationSubsystem::BindTransportSend(FUDTTransportSend&& InSend, bool bForce)
{
	if (TransportSend.IsBound() && !bForce)
	{
		UE_LOG(LogTemp, Display,
			TEXT("[UDT] BindTransportSend ignored (already bound; use bForce or InputBridge as sole owner)"));
		return;
	}
	TransportSend = MoveTemp(InSend);
	UE_LOG(LogTemp, Display, TEXT("[UDT] TransportSend bound (force=%d)"), bForce ? 1 : 0);
}

void UUDTCommunicationSubsystem::UnbindTransportSend()
{
	TransportSend.Unbind();
}

bool UUDTCommunicationSubsystem::EnsureTransportSendBound()
{
	if (TransportSend.IsBound())
	{
		return true;
	}

	UPixelStreamingInput* Comp = nullptr;
	FString Source;

	// 1) 本地 PlayerController 上的组件（最理想）
	if (APlayerController* PC = GetLocalPlayerController())
	{
		if (IsValid(PC) && !PC->IsActorBeingDestroyed())
		{
			Comp = PC->FindComponentByClass<UPixelStreamingInput>();
			if (Comp)
			{
				Source = FString::Printf(TEXT("PC:%s"), *GetNameSafe(PC));
			}
		}
	}

	// 2) 世界里任意 PlayerController
	if (!Comp)
	{
		if (UWorld* World = ResolvePoiOverlayWorld(GetGameInstance()))
		{
			for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
			{
				APlayerController* PC = It->Get();
				if (!IsValid(PC) || PC->IsActorBeingDestroyed())
				{
					continue;
				}
				Comp = PC->FindComponentByClass<UPixelStreamingInput>();
				if (Comp)
				{
					Source = FString::Printf(TEXT("AnyPC:%s"), *GetNameSafe(PC));
					break;
				}
			}
		}
	}

	// 3) InputBridge
	if (!Comp)
	{
		if (UWorld* World = ResolvePoiOverlayWorld(GetGameInstance()))
		{
			for (TActorIterator<AUDTInputBridgeActor> It(World); It; ++It)
			{
				AUDTInputBridgeActor* Bridge = *It;
				if (!IsValid(Bridge))
				{
					continue;
				}
				Comp = Bridge->GetPixelStreamingInput()
					? Bridge->GetPixelStreamingInput()
					: Bridge->FindComponentByClass<UPixelStreamingInput>();
				if (Comp)
				{
					Source = FString::Printf(TEXT("Bridge:%s"), *GetNameSafe(Bridge));
					break;
				}
			}
		}
	}

	// 4) 全局兜底：任意存活的 PixelStreamingInput
	if (!Comp)
	{
		for (TObjectIterator<UPixelStreamingInput> It; It; ++It)
		{
			UPixelStreamingInput* Candidate = *It;
			if (!IsValid(Candidate) || !Candidate->GetOwner())
			{
				continue;
			}
			UWorld* OwnerWorld = Candidate->GetOwner()->GetWorld();
			if (!OwnerWorld || !OwnerWorld->IsGameWorld())
			{
				continue;
			}
			Comp = Candidate;
			Source = FString::Printf(TEXT("Any:%s"), *GetNameSafe(Candidate->GetOwner()));
			break;
		}
	}

	if (!Comp)
	{
		UE_LOG(LogTemp, Warning, TEXT("[UDT] EnsureTransportSendBound FAILED — no PixelStreamingInput"));
		return false;
	}

	TWeakObjectPtr<UPixelStreamingInput> WeakComp(Comp);
	BindTransportSend(FUDTTransportSend::CreateLambda([WeakComp](const FString& Payload)
	{
		if (UPixelStreamingInput* C = WeakComp.Get())
		{
			C->SendPixelStreamingResponse(Payload);
		}
	}),
	/*bForce*/ true);

	UE_LOG(LogTemp, Display, TEXT("[UDT] EnsureTransportSendBound OK via %s"), *Source);
	return true;
}

void UUDTCommunicationSubsystem::SendToWeb(const FString& JsonOrText, bool bLog)
{
	if (bLog)
	{
		PrintSceneLog(TEXT("UE→Web"), JsonOrText, FLinearColor(0.45f, 0.95f, 0.65f));
	}

	if (!TransportSend.IsBound())
	{
		EnsureTransportSendBound();
	}
	if (!TransportSend.IsBound())
	{
		UE_LOG(LogTemp, Error,
			TEXT("[UDT] SendToWeb DROPPED (%d chars) — transport still unbound"),
			JsonOrText.Len());
		return;
	}
	TransportSend.Execute(JsonOrText);
}

void UUDTCommunicationSubsystem::SetPoiWebOverlayEnabled(bool bEnabled)
{
	// 产品要求：网页只要视频里的 UE 大标签，不再推 HTML 小竖条
	bPoiWebOverlayEnabled = false;
	ApplyPoiWebOverlayVisibility();

	UWorld* World = ResolvePoiOverlayWorld(GetGameInstance());
	if (World)
	{
		World->GetTimerManager().ClearTimer(PoiOverlayTimerHandle);
	}

	if (bEnabled)
	{
		PrintSceneLog(TEXT("SYS"), TEXT("POI 网页 HTML 叠加已禁用（只用场景大标签）"), FLinearColor(0.95f, 0.7f, 0.35f));
	}
	else
	{
		PrintSceneLog(TEXT("SYS"), TEXT("POI 网页叠加：关"), FLinearColor(0.95f, 0.7f, 0.35f));
	}
}

void UUDTCommunicationSubsystem::ApplyPoiWebOverlayVisibility()
{
	UWorld* World = ResolvePoiOverlayWorld(GetGameInstance());
	if (!World)
	{
		return;
	}
	for (TActorIterator<APOIActor> It(World); It; ++It)
	{
		if (APOIActor* POI = *It)
		{
			// 强制显示 World 标签
			POI->SetMarkerHiddenForWebOverlay(false);
		}
	}
}

void UUDTCommunicationSubsystem::PublishPoiWebLabels()
{
	// HTML 小标签通道关闭：网页只显示像素流里的 UE 大标签
}

APlayerController* UUDTCommunicationSubsystem::GetLocalPlayerController() const
{
	const UGameInstance* GI = GetGameInstance();
	if (!GI)
	{
		return nullptr;
	}
	UWorld* World = GI->GetWorld();
	if (const ULocalPlayer* LP = GI->GetFirstGamePlayer())
	{
		return LP->GetPlayerController(World);
	}
	return nullptr;
}

ABPC_Pawn* UUDTCommunicationSubsystem::GetOrbitPawn() const
{
	if (APlayerController* PC = GetLocalPlayerController())
	{
		if (ABPC_Pawn* Pawn = Cast<ABPC_Pawn>(PC->GetPawn()))
		{
			return Pawn;
		}
	}
	if (UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr)
	{
		for (TActorIterator<ABPC_Pawn> It(World); It; ++It)
		{
			if (IsValid(*It) && (*It)->GetController())
			{
				return *It;
			}
		}
	}
	return nullptr;
}

UWorld* UUDTCommunicationSubsystem::GetPlayWorld() const
{
	auto IsPlayWorld = [](const UWorld* W) -> bool
	{
		return W && (W->WorldType == EWorldType::PIE || W->WorldType == EWorldType::Game || W->IsGameWorld());
	};

	auto CountPoi = [](UWorld* W) -> int32
	{
		if (!W)
		{
			return 0;
		}
		int32 N = 0;
		for (TActorIterator<APOIActor> It(W); It; ++It)
		{
			if (IsValid(*It))
			{
				++N;
			}
		}
		return N;
	};

	UWorld* Best = nullptr;
	int32 BestCount = -1;
	auto Consider = [&](UWorld* W)
	{
		if (!IsPlayWorld(W))
		{
			return;
		}
		const int32 N = CountPoi(W);
		if (N > BestCount)
		{
			BestCount = N;
			Best = W;
		}
	};

	if (APlayerController* PC = GetLocalPlayerController())
	{
		Consider(PC->GetWorld());
	}
	if (ABPC_Pawn* Pawn = GetOrbitPawn())
	{
		Consider(Pawn->GetWorld());
	}
	if (const UGameInstance* GI = GetGameInstance())
	{
		Consider(GI->GetWorld());
	}
	if (GEngine)
	{
		for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
		{
			if (Ctx.WorldType == EWorldType::PIE || Ctx.WorldType == EWorldType::Game)
			{
				Consider(Ctx.World());
			}
		}
	}
	if (Best)
	{
		return Best;
	}
#if WITH_EDITOR
	if (GEditor)
	{
		if (UWorld* EW = GEditor->GetEditorWorldContext().World())
		{
			return EW;
		}
	}
#endif
	return nullptr;
}

void UUDTCommunicationSubsystem::EmitEvent(const FString& EventType, const TSharedPtr<FJsonObject>& Data, bool bLog)
{
	TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
	Obj->SetStringField(TEXT("eventType"), EventType);
	Obj->SetStringField(TEXT("sceneId"), ActiveSceneId);
	if (Data.IsValid())
	{
		Obj->SetObjectField(TEXT("data"), Data);
	}

	FString Payload;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Payload);
	FJsonSerializer::Serialize(Obj, Writer);
	SendToWeb(Payload, bLog);
}

void UUDTCommunicationSubsystem::EmitElementClick(
	FName ElementId,
	bool bDoubleClick,
	FVector WorldLocation,
	FName ModelEntityId,
	const FString& ElementType)
{
	TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("elementId"), ElementId.ToString());
	if (!ModelEntityId.IsNone())
	{
		Data->SetStringField(TEXT("modelEntityId"), ModelEntityId.ToString());
	}
	if (!ElementType.IsEmpty())
	{
		Data->SetStringField(TEXT("elementType"), ElementType);
	}
	Data->SetNumberField(TEXT("x"), WorldLocation.X);
	Data->SetNumberField(TEXT("y"), WorldLocation.Y);
	Data->SetNumberField(TEXT("z"), WorldLocation.Z);
	EmitEvent(bDoubleClick ? UDTEventTypes::ElementDblClick : UDTEventTypes::ElementClick, Data);
}
