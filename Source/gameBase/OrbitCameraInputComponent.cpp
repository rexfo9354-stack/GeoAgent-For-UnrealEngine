#include "OrbitCameraInputComponent.h"
#include "BPC_Pawn.h"

UOrbitCameraInputComponent::UOrbitCameraInputComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	bAutoActivate = true;
}

void UOrbitCameraInputComponent::BeginPlay()
{
	Super::BeginPlay();
	SetComponentTickEnabled(true);
}

void UOrbitCameraInputComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (ABPC_Pawn* OrbitPawn = GetOrbitPawn())
	{
		OrbitPawn->TickOrbitCameraInput(DeltaTime);
	}
}

ABPC_Pawn* UOrbitCameraInputComponent::GetOrbitPawn() const
{
	return Cast<ABPC_Pawn>(GetOwner());
}
