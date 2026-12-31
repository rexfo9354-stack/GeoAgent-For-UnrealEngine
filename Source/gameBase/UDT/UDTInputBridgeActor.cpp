#include "UDTInputBridgeActor.h"

#include "EngineUtils.h"
#include "PixelStreamingInputComponent.h"
#include "TimerManager.h"
#include "UDTCommunicationSubsystem.h"

AUDTInputBridgeActor::AUDTInputBridgeActor()
{
	PrimaryActorTick.bCanEverTick = false;
	PixelStreamingInput = CreateDefaultSubobject<UPixelStreamingInput>(TEXT("PixelStreamingInput"));
	bReplicates = false;
}

bool AUDTInputBridgeActor::IsPresentInWorld(const UWorld* World)
{
	if (!World)
	{
		return false;
	}
	for (TActorIterator<AUDTInputBridgeActor> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			return true;
		}
	}
	return false;
}

void AUDTInputBridgeActor::BeginPlay()
{
	Super::BeginPlay();

	if (PixelStreamingInput)
	{
		PixelStreamingInput->OnInputEvent.AddDynamic(this, &AUDTInputBridgeActor::HandlePixelStreamingInput);
	}

	if (UUDTCommunicationSubsystem* UDT = UUDTCommunicationSubsystem::Get())
	{
		UDT->EnsureScreenLog(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr);

		// 关键根因：仅 recv、依赖 PC Bind 时，若 GameMode PC 不是 BPC_PlayerController，
		// TransportSend 永远为空 → PATH_DRONE_FRAME 全部 SendToWeb dropped。
		// Bridge 强制自绑发送（同一组件收发），并下一帧再 Ensure 一次抢 PC。
		TWeakObjectPtr<AUDTInputBridgeActor> WeakThis(this);
		UDT->BindTransportSend(FUDTTransportSend::CreateLambda([WeakThis](const FString& Payload)
		{
			if (AUDTInputBridgeActor* Self = WeakThis.Get())
			{
				if (Self->PixelStreamingInput)
				{
					Self->PixelStreamingInput->SendPixelStreamingResponse(Payload);
				}
			}
		}),
		/*bForce*/ true);

		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([]()
			{
				if (UUDTCommunicationSubsystem* U = UUDTCommunicationSubsystem::Get())
				{
					U->EnsureTransportSendBound();
				}
			}));
		}

		UE_LOG(LogTemp, Display,
			TEXT("[UDT] InputBridgeActor BeginPlay — bind Send on Bridge (force) + Ensure next tick"));
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[UDT] InputBridgeActor BeginPlay — UDT subsystem missing"));
	}
}

void AUDTInputBridgeActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (PixelStreamingInput)
	{
		PixelStreamingInput->OnInputEvent.RemoveDynamic(this, &AUDTInputBridgeActor::HandlePixelStreamingInput);
	}
	Super::EndPlay(EndPlayReason);
}

void AUDTInputBridgeActor::HandlePixelStreamingInput(const FString& Descriptor)
{
#if !UE_BUILD_SHIPPING
	if (Descriptor.Len() < 512)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[UDT] InputBridge recv: %s"), *Descriptor);
	}
#endif
	if (UUDTCommunicationSubsystem* UDT = UUDTCommunicationSubsystem::Get())
	{
		UDT->EnsureTransportSendBound();
		UDT->HandleIncomingMessage(Descriptor);
	}
}
