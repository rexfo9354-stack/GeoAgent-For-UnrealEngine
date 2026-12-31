#include "BPC_PlayerController.h"

#include "BPC_Pawn.h"
#include "Engine/GameInstance.h"
#include "PixelStreamingInputComponent.h"
#include "UDT/UDTCommunicationSubsystem.h"
#include "UDT/UDTEntityRegistry.h"
#include "UDT/UDTInputBridgeActor.h"

ABPC_PlayerController::ABPC_PlayerController()
{
	PixelStreamingInput = CreateDefaultSubobject<UPixelStreamingInput>(TEXT("PixelStreamingInput"));
	bShowMouseCursor = true;
}

UUDTCommunicationSubsystem* ABPC_PlayerController::GetUDT() const
{
	return UUDTCommunicationSubsystem::Get();
}

void ABPC_PlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (UUDTCommunicationSubsystem* UDT = GetUDT())
	{
		for (const TPair<FName, FVector>& Pair : DefaultFlyLocations)
		{
			UDT->GetRegistry()->RegisterLocation(Pair.Key, Pair.Value);
		}

		UDT->EnsureScreenLog(this);

		// 始终由 PC 拥有发送通道（与 Pixel Streaming DataChannel 绑定）
		UDT->BindTransportSend(FUDTTransportSend::CreateLambda([this](const FString& Payload)
		{
			if (PixelStreamingInput)
			{
				PixelStreamingInput->SendPixelStreamingResponse(Payload);
			}
		}),
		/*bForce*/ true);
		UDT->EnsureTransportSendBound();

		const bool bBridgePresent = AUDTInputBridgeActor::IsPresentInWorld(GetWorld());
		if (bBridgePresent)
		{
			// Bridge 已订阅 OnInputEvent，避免双收双处理
			UE_LOG(LogTemp, Display,
				TEXT("[UDT] BPC_PlayerController: Bridge recv + PC send (sole reliable transport)"));
		}
		else
		{
			if (PixelStreamingInput)
			{
				PixelStreamingInput->OnInputEvent.AddDynamic(this, &ABPC_PlayerController::HandlePixelStreamingInput);
			}
			UE_LOG(LogTemp, Display,
				TEXT("[UDT] BPC_PlayerController: no Bridge — PC owns recv+send"));
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[UDT] BPC_PlayerController BeginPlay — UDT subsystem missing"));
	}
}

void ABPC_PlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UUDTCommunicationSubsystem* UDT = GetUDT())
	{
		UDT->UnbindTransportSend();
		// 立刻尝试改绑到 Bridge，避免 PIE 切换缝隙里机载帧全部 dropped
		UDT->EnsureTransportSendBound();
	}
	if (PixelStreamingInput)
	{
		PixelStreamingInput->OnInputEvent.RemoveDynamic(this, &ABPC_PlayerController::HandlePixelStreamingInput);
	}
	Super::EndPlay(EndPlayReason);
}

void ABPC_PlayerController::RegisterFlyTarget(FName TargetId, AActor* Target)
{
	RegisterEntity(TargetId, Target);
}

void ABPC_PlayerController::RegisterFlyLocation(FName TargetId, FVector Location)
{
	if (UUDTCommunicationSubsystem* UDT = GetUDT())
	{
		UDT->GetRegistry()->RegisterLocation(TargetId, Location);
	}
}

void ABPC_PlayerController::UnregisterFlyTarget(FName TargetId)
{
	if (UUDTCommunicationSubsystem* UDT = GetUDT())
	{
		UDT->GetRegistry()->Unregister(TargetId);
	}
}

void ABPC_PlayerController::RegisterEntity(FName EntityId, AActor* Actor)
{
	if (UUDTCommunicationSubsystem* UDT = GetUDT())
	{
		UDT->GetRegistry()->RegisterActor(EntityId, Actor);
	}
}

void ABPC_PlayerController::SendToWeb(const FString& JsonOrText)
{
	if (UUDTCommunicationSubsystem* UDT = GetUDT())
	{
		UDT->SendToWeb(JsonOrText);
		return;
	}
	if (PixelStreamingInput)
	{
		PixelStreamingInput->SendPixelStreamingResponse(JsonOrText);
	}
}

void ABPC_PlayerController::HandlePixelStreamingInput(const FString& Descriptor)
{
	if (UUDTCommunicationSubsystem* UDT = GetUDT())
	{
		UDT->HandleIncomingMessage(Descriptor);
		return;
	}
	if (PixelStreamingInput)
	{
		PixelStreamingInput->SendPixelStreamingResponse(
			FString::Printf(TEXT("{\"eventType\":\"ACTION_RESULT\",\"ok\":false,\"error\":\"UDT missing\"}")));
	}
}

