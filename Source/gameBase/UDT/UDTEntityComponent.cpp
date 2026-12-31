#include "UDTEntityComponent.h"

#include "POIActor.h"
#include "UDTCommunicationSubsystem.h"
#include "UDTEntityRegistry.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

UUDTEntityComponent::UUDTEntityComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	bWantsInitializeComponent = true;
}

FName UUDTEntityComponent::GetEffectiveBookmarkId() const
{
	if (!BookmarkId.IsNone())
	{
		return BookmarkId;
	}
	return EntityId.IsEmpty() ? NAME_None : FName(*EntityId);
}

FString UUDTEntityComponent::GetDefaultHighlightTypeString() const
{
	switch (DefaultHighlightType)
	{
	case EUDTHighlightType::On:
		return TEXT("ON");
	case EUDTHighlightType::Clear:
		return TEXT("CLEAR");
	case EUDTHighlightType::Blink:
	default:
		return TEXT("BLINK");
	}
}

FString UUDTEntityComponent::ShaderEffectToString(EUDTHighlightShaderEffect Effect)
{
	switch (Effect)
	{
	case EUDTHighlightShaderEffect::EmissiveGlow:
		return TEXT("EMISSIVE");
	case EUDTHighlightShaderEffect::FresnelRim:
		return TEXT("FRESNEL");
	case EUDTHighlightShaderEffect::XRayGhost:
		return TEXT("XRAY");
	case EUDTHighlightShaderEffect::Pulse:
		return TEXT("PULSE");
	case EUDTHighlightShaderEffect::SolidFill:
	default:
		return TEXT("SOLID");
	}
}

FString UUDTEntityComponent::GetDefaultShaderEffectString() const
{
	return ShaderEffectToString(DefaultShaderEffect);
}

EUDTHighlightShaderEffect UUDTEntityComponent::ParseShaderEffect(const FString& In)
{
	const FString S = In.TrimStartAndEnd().ToUpper();
	if (S == TEXT("EMISSIVE") || S == TEXT("GLOW") || S == TEXT("EMISSIVEGLOW"))
	{
		return EUDTHighlightShaderEffect::EmissiveGlow;
	}
	if (S == TEXT("FRESNEL") || S == TEXT("RIM") || S == TEXT("FRESNELRIM"))
	{
		return EUDTHighlightShaderEffect::FresnelRim;
	}
	if (S == TEXT("XRAY") || S == TEXT("GHOST") || S == TEXT("XRAYGHOST"))
	{
		return EUDTHighlightShaderEffect::XRayGhost;
	}
	if (S == TEXT("PULSE") || S == TEXT("BREATH") || S == TEXT("BLINK_SHADER"))
	{
		return EUDTHighlightShaderEffect::Pulse;
	}
	if (S == TEXT("SOLID") || S == TEXT("FILL") || S == TEXT("SOLIDFILL"))
	{
		return EUDTHighlightShaderEffect::SolidFill;
	}
	return EUDTHighlightShaderEffect::EmissiveGlow;
}

FString UUDTEntityComponent::GetDefaultHighlightColorHex() const
{
	const FColor C = DefaultHighlightColor.ToFColor(true);
	return FString::Printf(TEXT("#%02X%02X%02X"), C.R, C.G, C.B);
}

bool UUDTEntityComponent::AllowsClickSelectionHighlight(const AActor* Actor)
{
	return FindSelectionEventComponent(Actor) != nullptr;
}

UUDTEntityComponent* UUDTEntityComponent::FindSelectionEventComponent(const AActor* HitActor)
{
	if (!IsValid(HitActor))
	{
		return nullptr;
	}

	TSet<const AActor*> Visited;
	auto Consider = [&Visited](const AActor* Candidate) -> UUDTEntityComponent*
	{
		if (!IsValid(Candidate) || Visited.Contains(Candidate))
		{
			return nullptr;
		}
		Visited.Add(Candidate);
		if (UUDTEntityComponent* Comp = Candidate->FindComponentByClass<UUDTEntityComponent>())
		{
			if (Comp->bSelectionEvent)
			{
				return Comp;
			}
		}
		return nullptr;
	};

	auto WalkAncestors = [&Consider](const AActor* Start) -> UUDTEntityComponent*
	{
		for (const AActor* Walk = Start; IsValid(Walk); )
		{
			if (UUDTEntityComponent* Comp = Consider(Walk))
			{
				return Comp;
			}

			const AActor* Next = Walk->GetAttachParentActor();
			if (!Next)
			{
				Next = Walk->GetParentActor();
			}
			if (!Next)
			{
				Next = Walk->GetOwner();
			}
			if (Next == Walk)
			{
				break;
			}
			Walk = Next;
		}
		return nullptr;
	};

	if (UUDTEntityComponent* Comp = WalkAncestors(HitActor))
	{
		return Comp;
	}

	// POI 点选：选中事件常挂在关联模型上
	if (const APOIActor* POI = Cast<APOIActor>(HitActor))
	{
		if (UUDTEntityComponent* Comp = WalkAncestors(POI->GetAssociatedModel()))
		{
			return Comp;
		}
	}

	// 附着父 Scene 链兜底（个别资源 Owner/AttachParentActor 不一致）
	if (const USceneComponent* Root = HitActor->GetRootComponent())
	{
		for (const USceneComponent* Scene = Root->GetAttachParent(); Scene; Scene = Scene->GetAttachParent())
		{
			if (UUDTEntityComponent* Comp = Consider(Scene->GetOwner()))
			{
				return Comp;
			}
		}
	}

	return nullptr;
}

void UUDTEntityComponent::BeginPlay()
{
	Super::BeginPlay();
	ApplyFlyToTagToOwner();
	if (bEnableCustomDepth)
	{
		ApplyCustomDepthToOwner(true);
	}
	if (bAutoRegister)
	{
		RegisterWithUDT();
	}
}

void UUDTEntityComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnregisterFromUDT();
	Super::EndPlay(EndPlayReason);
}

#if WITH_EDITOR
void UUDTEntityComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	const FName Prop = PropertyChangedEvent.GetPropertyName();
	if (Prop == GET_MEMBER_NAME_CHECKED(UUDTEntityComponent, FlyToTag))
	{
		ApplyFlyToTagToOwner();
	}
	if (Prop == GET_MEMBER_NAME_CHECKED(UUDTEntityComponent, bEnableCustomDepth))
	{
		ApplyCustomDepthToOwner(bEnableCustomDepth);
	}
}
#endif

void UUDTEntityComponent::ApplyFlyToTagToOwner()
{
	AActor* Owner = GetOwner();
	if (!Owner || FlyToTag.IsNone())
	{
		return;
	}
	if (!Owner->Tags.Contains(FlyToTag))
	{
		Owner->Tags.Add(FlyToTag);
	}
}

void UUDTEntityComponent::ApplyCustomDepthToOwner(bool bEnable)
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}
	TArray<UPrimitiveComponent*> Prims;
	Owner->GetComponents<UPrimitiveComponent>(Prims);
	for (UPrimitiveComponent* Prim : Prims)
	{
		if (Prim)
		{
			Prim->SetRenderCustomDepth(bEnable);
			if (bEnable)
			{
				Prim->SetCustomDepthStencilValue(1);
			}
		}
	}
}

void UUDTEntityComponent::RegisterWithUDT()
{
	UnregisterFromUDT();

	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World || EntityId.IsEmpty())
	{
		return;
	}

	UGameInstance* GI = World->GetGameInstance();
	UUDTCommunicationSubsystem* UDT = GI
		? GI->GetSubsystem<UUDTCommunicationSubsystem>()
		: nullptr;
	if (!UDT || !UDT->GetRegistry())
	{
		return;
	}

	UUDTEntityRegistry* Registry = UDT->GetRegistry();
	if (bRegisterAsFlyTarget || bSelectable || bHighlightable || bIsCarrier)
	{
		Registry->RegisterActorByKey(EntityId, Owner);
		Registry->RegisterLocationByKey(EntityId, Owner->GetActorLocation());
		RegisteredEntityId = FName(*EntityId);
	}

	const FName BmId = GetEffectiveBookmarkId();
	if (bRegisterAsBookmark && !BmId.IsNone())
	{
		const FString BmStr = BmId.ToString();
		Registry->RegisterActorByKey(BmStr, Owner);
		Registry->RegisterLocationByKey(BmStr, Owner->GetActorLocation());
		RegisteredBookmarkId = BmId;
	}

	ApplyFlyToTagToOwner();
}

void UUDTEntityComponent::UnregisterFromUDT()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		RegisteredEntityId = NAME_None;
		RegisteredBookmarkId = NAME_None;
		return;
	}

	UGameInstance* GI = World->GetGameInstance();
	UUDTCommunicationSubsystem* UDT = GI
		? GI->GetSubsystem<UUDTCommunicationSubsystem>()
		: nullptr;
	if (!UDT || !UDT->GetRegistry())
	{
		RegisteredEntityId = NAME_None;
		RegisteredBookmarkId = NAME_None;
		return;
	}

	UUDTEntityRegistry* Registry = UDT->GetRegistry();
	if (!RegisteredEntityId.IsNone() || !EntityId.IsEmpty())
	{
		Registry->UnregisterByKey(EntityId.IsEmpty() ? RegisteredEntityId.ToString() : EntityId);
		if (!RegisteredEntityId.IsNone())
		{
			Registry->Unregister(RegisteredEntityId);
		}
		RegisteredEntityId = NAME_None;
	}
	const FName IdName = EntityId.IsEmpty() ? NAME_None : FName(*EntityId);
	if (!RegisteredBookmarkId.IsNone() && RegisteredBookmarkId != IdName)
	{
		Registry->UnregisterByKey(RegisteredBookmarkId.ToString());
		Registry->Unregister(RegisteredBookmarkId);
		RegisteredBookmarkId = NAME_None;
	}
	else
	{
		RegisteredBookmarkId = NAME_None;
	}
}
