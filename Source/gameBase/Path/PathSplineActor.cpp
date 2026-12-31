#include "PathSplineActor.h"
#include "PathSplineFlowMaterials.h"
#include "PathFollowerComponent.h"
#include "BPC_Pawn.h"
#include "Components/SplineMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UObjectIterator.h"

#if WITH_EDITOR
#include "ScopedTransaction.h"
#endif

namespace PathSplinePrivate
{
	static ESplinePointType::Type ToEnginePointType(EPathSplinePointType InType)
	{
		switch (InType)
		{
		case EPathSplinePointType::Linear: return ESplinePointType::Linear;
		case EPathSplinePointType::Constant: return ESplinePointType::Constant;
		case EPathSplinePointType::CurveClamped: return ESplinePointType::CurveClamped;
		case EPathSplinePointType::CurveCustomTangent: return ESplinePointType::CurveCustomTangent;
		case EPathSplinePointType::Curve:
		default: return ESplinePointType::Curve;
		}
	}

	constexpr float EngineCylinderRadiusCm = 50.f;

	static bool IsMeshStyle(EPathSplineVisualStyle Style)
	{
		return Style == EPathSplineVisualStyle::Pipe || Style == EPathSplineVisualStyle::FlatRibbon;
	}
}

APathSplineActor::APathSplineActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;

	Spline = CreateDefaultSubobject<USplineComponent>(TEXT("Spline"));
	SetRootComponent(Spline);
	Spline->SetClosedLoop(false);
	Spline->SetDrawDebug(true);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderMesh.Succeeded())
	{
		TubeMesh = CylinderMesh.Object;
	}
}

void APathSplineActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplySplineSettings();
}

void APathSplineActor::BeginPlay()
{
	Super::BeginPlay();
	bVisibleInGame = false;
	SetActorTickEnabled(false);
	ClearStyledPath();
	ApplySplineSettings();
}

void APathSplineActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearStyledPath();
	Super::EndPlay(EndPlayReason);
}

void APathSplineActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// Live Coding 损坏 Outer 后避免继续跑样式逻辑触发 Cast Fatal
	if (HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject) || !IsValid(this))
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World || !bVisibleInGame || !Spline)
	{
		return;
	}

	if (PathSplinePrivate::IsMeshStyle(VisualStyle))
	{
		if (TubeMeshes.Num() == 0)
		{
			const float Now = World->GetTimeSeconds();
			if (Now - LastStyledRebuildAttemptTime > 0.5f)
			{
				LastStyledRebuildAttemptTime = Now;
				RebuildStyledPath();
			}
		}
		TickStyledPath(DeltaTime);
		if (bShowFlowArrows && !ABPC_Pawn::IsAnyOrbitInteractionBusy(World))
		{
			DrawFlowArrows();
		}
		return;
	}

	if (!ABPC_Pawn::IsAnyOrbitInteractionBusy(World))
	{
		DrawDebugPathLine();
	}
}

void APathSplineActor::DrawDebugPathLine() const
{
	UWorld* World = GetWorld();
	if (!World || !Spline)
	{
		return;
	}

	const float SplineLength = Spline->GetSplineLength();
	if (SplineLength <= 0.f)
	{
		return;
	}

	constexpr int32 MaxSamples = 32;
	const float SampleSpacing = FMath::Max(220.f, SplineLength / static_cast<float>(MaxSamples - 1));
	const int32 NumSamples = FMath::Clamp(
		FMath::CeilToInt(SplineLength / SampleSpacing) + 1, 2, MaxSamples);
	const float Thickness = FMath::Max(3.f, RuntimeDebugThickness);

	FVector PrevPoint = Spline->GetLocationAtDistanceAlongSpline(0.f, ESplineCoordinateSpace::World);
	for (int32 i = 1; i < NumSamples; ++i)
	{
		const float Dist = FMath::Min(static_cast<float>(i) * SampleSpacing, SplineLength);
		const FVector CurPoint = Spline->GetLocationAtDistanceAlongSpline(Dist, ESplineCoordinateSpace::World);
		DrawDebugLine(World, PrevPoint, CurPoint, RuntimeDebugColor, false, 0.f, 0, Thickness);
		PrevPoint = CurPoint;
	}
}

float APathSplineActor::ResolveTravelDirectionSign() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return 1.f;
	}

	for (TObjectIterator<UPathFollowerComponent> It; It; ++It)
	{
		UPathFollowerComponent* Follower = *It;
		if (!IsValid(Follower) || Follower->GetWorld() != World)
		{
			continue;
		}
		AActor* FollowerOwner = Follower->GetOwner();
		if (!IsValid(FollowerOwner) || FollowerOwner->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
		{
			continue;
		}
		if (Follower->ResolvePathSpline() == this)
		{
			const float Dir = Follower->GetTravelDirection();
			return (Dir < 0.f) ? -1.f : 1.f;
		}
	}
	return 1.f;
}

FLinearColor APathSplineActor::ResolveArrowColor() const
{
	if (FlowMaterialPreset == EPathSplineFlowMaterialPreset::Custom)
	{
		return TubeColor;
	}
	FLinearColor C;
	float Speed = FlowSpeed;
	float Stripe = 8.f;
	FPathSplineFlowMaterials::GetPresetDefaults(FlowMaterialPreset, C, Speed, Stripe);
	// 箭头更亮一点
	C.R = FMath::Min(C.R * 1.15f + 0.05f, 1.f);
	C.G = FMath::Min(C.G * 1.15f + 0.05f, 1.f);
	C.B = FMath::Min(C.B * 1.15f + 0.1f, 1.f);
	return C;
}

FLinearColor APathSplineActor::ResolvePathBaseColor() const
{
	if (FlowMaterialPreset == EPathSplineFlowMaterialPreset::Custom)
	{
		FLinearColor C = TubeColor;
		C.R *= 0.35f;
		C.G *= 0.35f;
		C.B *= 0.35f;
		C.A = FMath::Clamp(TubeColor.A * 0.55f, 0.15f, 0.8f);
		return C;
	}
	FLinearColor C;
	float Speed = FlowSpeed;
	float Stripe = 8.f;
	FPathSplineFlowMaterials::GetPresetDefaults(FlowMaterialPreset, C, Speed, Stripe);
	C.R *= 0.28f;
	C.G *= 0.28f;
	C.B *= 0.28f;
	C.A = 0.45f;
	return C;
}

void APathSplineActor::DrawFlowArrows() const
{
	UWorld* World = GetWorld();
	if (!World || !Spline || !bShowFlowArrows)
	{
		return;
	}

	const float SplineLength = Spline->GetSplineLength();
	if (SplineLength <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	const int32 Count = FMath::Clamp(FlowArrowCount, 2, 64);
	const float Size = FMath::Max(FlowArrowSizeCm, 20.f);
	const float Thickness = FMath::Max(FlowArrowThickness, 1.f);
	const float TravelSign = ResolveTravelDirectionSign();
	// FlowOffset 增大 → 箭头沿 TravelSign 方向推进
	const float Phase = FlowOffset * SplineLength * TravelSign;

	const FLinearColor ArrowLin = ResolveArrowColor();
	const FColor ArrowColor = ArrowLin.ToFColor(true);
	const FColor GlowColor = FColor(
		FMath::Min(255, ArrowColor.R + 60),
		FMath::Min(255, ArrowColor.G + 60),
		FMath::Min(255, ArrowColor.B + 40),
		255);

	for (int32 i = 0; i < Count; ++i)
	{
		float Dist = FMath::Fmod(
			(static_cast<float>(i) / static_cast<float>(Count)) * SplineLength + Phase,
			SplineLength);
		if (Dist < 0.f)
		{
			Dist += SplineLength;
		}

		const FVector Center = Spline->GetLocationAtDistanceAlongSpline(Dist, ESplineCoordinateSpace::World);
		FVector Forward = Spline->GetDirectionAtDistanceAlongSpline(Dist, ESplineCoordinateSpace::World);
		if (TravelSign < 0.f)
		{
			Forward *= -1.f;
		}
		if (!Forward.Normalize())
		{
			continue;
		}

		FVector Up = FVector::UpVector;
		FVector Right = FVector::CrossProduct(Forward, Up);
		if (!Right.Normalize())
		{
			Right = FVector::CrossProduct(Forward, FVector::RightVector).GetSafeNormal();
		}
		Up = FVector::CrossProduct(Right, Forward).GetSafeNormal();

		// 略抬高，避免扎进环带
		const FVector Lift = Up * FMath::Max(RibbonThicknessCm, TubeRadiusCm * 0.35f) * 0.6f + Up * 8.f;
		const FVector C = Center + Lift;

		// 双层 V 形箭头（外亮内实），朝向飞行方向
		const FVector Tip = C + Forward * Size * 0.55f;
		const FVector BackL = C - Forward * Size * 0.4f + Right * Size * 0.55f;
		const FVector BackR = C - Forward * Size * 0.4f - Right * Size * 0.55f;
		const FVector MidL = C - Forward * Size * 0.05f + Right * Size * 0.22f;
		const FVector MidR = C - Forward * Size * 0.05f - Right * Size * 0.22f;

		DrawDebugLine(World, Tip, BackL, GlowColor, false, 0.f, 0, Thickness * 1.35f);
		DrawDebugLine(World, Tip, BackR, GlowColor, false, 0.f, 0, Thickness * 1.35f);
		DrawDebugLine(World, Tip, MidL, ArrowColor, false, 0.f, 0, Thickness);
		DrawDebugLine(World, Tip, MidR, ArrowColor, false, 0.f, 0, Thickness);
		DrawDebugLine(World, MidL, BackL, ArrowColor, false, 0.f, 0, Thickness * 0.85f);
		DrawDebugLine(World, MidR, BackR, ArrowColor, false, 0.f, 0, Thickness * 0.85f);
	}
}

UStaticMesh* APathSplineActor::ResolveTubeMesh() const
{
	if (TubeMesh)
	{
		return TubeMesh;
	}
	return LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
}

UMaterialInterface* APathSplineActor::ResolveTubeMaterial() const
{
	if (FlowMaterialPreset == EPathSplineFlowMaterialPreset::Custom && TubeMaterial)
	{
		return TubeMaterial;
	}
	return FPathSplineFlowMaterials::GetPresetMaterial(
		FlowMaterialPreset == EPathSplineFlowMaterialPreset::Custom
			? EPathSplineFlowMaterialPreset::CyanFlow
			: FlowMaterialPreset);
}

void APathSplineActor::ClearStyledPath()
{
	for (USplineMeshComponent* Comp : TubeMeshes)
	{
		if (IsValid(Comp))
		{
			Comp->DestroyComponent();
		}
	}
	TubeMeshes.Reset();
	TubeMIDs.Reset();
}

void APathSplineActor::RebuildStyledPath()
{
	ClearStyledPath();

	if (!Spline || !PathSplinePrivate::IsMeshStyle(VisualStyle))
	{
		return;
	}

	UStaticMesh* Mesh = ResolveTubeMesh();
	UMaterialInterface* ParentMat = ResolveTubeMaterial();
	if (!Mesh || !ParentMat)
	{
		UE_LOG(LogTemp, Warning, TEXT("[PathSpline] StyledPath missing mesh/material on %s"), *GetName());
		return;
	}

	const float SplineLength = Spline->GetSplineLength();
	if (SplineLength <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	const float SegLen = FMath::Max(TubeSegmentLengthCm, 50.f);
	const int32 NumSegs = FMath::Clamp(FMath::CeilToInt(SplineLength / SegLen), 1, 256);

	FVector2D Scale2D;
	if (VisualStyle == EPathSplineVisualStyle::FlatRibbon)
	{
		const float W = FMath::Max(RibbonWidthCm, 10.f) / PathSplinePrivate::EngineCylinderRadiusCm;
		const float T = FMath::Max(RibbonThicknessCm, 1.f) / PathSplinePrivate::EngineCylinderRadiusCm;
		Scale2D = FVector2D(W, T);
	}
	else
	{
		const float S = FMath::Max(TubeRadiusCm, 1.f) / PathSplinePrivate::EngineCylinderRadiusCm;
		Scale2D = FVector2D(S, S);
	}

	const FLinearColor BaseColor = ResolvePathBaseColor();

	for (int32 i = 0; i < NumSegs; ++i)
	{
		const float D0 = (static_cast<float>(i) / static_cast<float>(NumSegs)) * SplineLength;
		const float D1 = (static_cast<float>(i + 1) / static_cast<float>(NumSegs)) * SplineLength;

		const FVector Loc0 = Spline->GetLocationAtDistanceAlongSpline(D0, ESplineCoordinateSpace::Local);
		const FVector Loc1 = Spline->GetLocationAtDistanceAlongSpline(D1, ESplineCoordinateSpace::Local);
		FVector Tan0 = Spline->GetTangentAtDistanceAlongSpline(D0, ESplineCoordinateSpace::Local);
		FVector Tan1 = Spline->GetTangentAtDistanceAlongSpline(D1, ESplineCoordinateSpace::Local);
		const float TanScale = (D1 - D0);
		Tan0 = Tan0.GetSafeNormal() * TanScale;
		Tan1 = Tan1.GetSafeNormal() * TanScale;

		USplineMeshComponent* SMC = NewObject<USplineMeshComponent>(this, *FString::Printf(TEXT("PathMesh_%d"), i));
		SMC->SetMobility(EComponentMobility::Movable);
		SMC->SetupAttachment(Spline);
		SMC->SetStaticMesh(Mesh);
		SMC->SetForwardAxis(ESplineMeshAxis::Z);
		SMC->SetStartAndEnd(Loc0, Tan0, Loc1, Tan1, true);
		SMC->SetStartScale(Scale2D);
		SMC->SetEndScale(Scale2D);
		SMC->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SMC->SetCastShadow(false);
		SMC->SetHiddenInGame(false);
		SMC->SetVisibility(true);

		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(ParentMat, this);
		if (MID)
		{
			MID->SetVectorParameterValue(TEXT("BaseColor"), BaseColor);
			MID->SetVectorParameterValue(TEXT("Color"), BaseColor);
			SMC->SetMaterial(0, MID);
			TubeMIDs.Add(MID);
		}

		SMC->RegisterComponent();
		TubeMeshes.Add(SMC);
	}

	UE_LOG(LogTemp, Display, TEXT("[PathSpline] StyledPath %s style=%d segs=%d arrows=%d"),
		*GetName(), static_cast<int32>(VisualStyle), NumSegs, bShowFlowArrows ? FlowArrowCount : 0);
}

void APathSplineActor::TickStyledPath(float DeltaTime)
{
	if (FMath::IsNearlyZero(FlowSpeed))
	{
		return;
	}
	// 单位：圈/秒量级，乘长度在 DrawFlowArrows 里用
	FlowOffset = FMath::Fmod(FlowOffset + DeltaTime * FlowSpeed, 1.f);
	if (FlowOffset < 0.f)
	{
		FlowOffset += 1.f;
	}
}

void APathSplineActor::ApplyFlowPresetDefaults()
{
	if (FlowMaterialPreset == EPathSplineFlowMaterialPreset::Custom)
	{
		return;
	}
	float StripeCount = 8.f;
	FPathSplineFlowMaterials::GetPresetDefaults(FlowMaterialPreset, TubeColor, FlowSpeed, StripeCount);
}

#if WITH_EDITOR
void APathSplineActor::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	if (PropertyChangedEvent.Property
		&& PropertyChangedEvent.Property->GetFName() == GET_MEMBER_NAME_CHECKED(APathSplineActor, DefaultPointType)
		&& Spline)
	{
		Spline->Modify();
		const ESplinePointType::Type Pt = PathSplinePrivate::ToEnginePointType(DefaultPointType);
		const int32 Num = Spline->GetNumberOfSplinePoints();
		for (int32 i = 0; i < Num; ++i)
		{
			Spline->SetSplinePointType(i, Pt, false);
		}
	}

	ApplySplineSettings();

	const FName Prop = PropertyChangedEvent.GetPropertyName();
	if (Prop == GET_MEMBER_NAME_CHECKED(APathSplineActor, FlowMaterialPreset))
	{
		ApplyFlowPresetDefaults();
	}

	const bool bStyleProp =
		Prop == GET_MEMBER_NAME_CHECKED(APathSplineActor, VisualStyle)
		|| Prop == GET_MEMBER_NAME_CHECKED(APathSplineActor, TubeMesh)
		|| Prop == GET_MEMBER_NAME_CHECKED(APathSplineActor, TubeMaterial)
		|| Prop == GET_MEMBER_NAME_CHECKED(APathSplineActor, FlowMaterialPreset)
		|| Prop == GET_MEMBER_NAME_CHECKED(APathSplineActor, TubeRadiusCm)
		|| Prop == GET_MEMBER_NAME_CHECKED(APathSplineActor, RibbonWidthCm)
		|| Prop == GET_MEMBER_NAME_CHECKED(APathSplineActor, RibbonThicknessCm)
		|| Prop == GET_MEMBER_NAME_CHECKED(APathSplineActor, TubeSegmentLengthCm)
		|| Prop == GET_MEMBER_NAME_CHECKED(APathSplineActor, TubeColor)
		|| Prop == GET_MEMBER_NAME_CHECKED(APathSplineActor, FlowSpeed)
		|| Prop == GET_MEMBER_NAME_CHECKED(APathSplineActor, bShowFlowArrows)
		|| Prop == GET_MEMBER_NAME_CHECKED(APathSplineActor, FlowArrowCount)
		|| Prop == GET_MEMBER_NAME_CHECKED(APathSplineActor, FlowArrowSizeCm);

	if (bStyleProp)
	{
		if (bVisibleInGame && PathSplinePrivate::IsMeshStyle(VisualStyle))
		{
			RebuildStyledPath();
		}
		else
		{
			ClearStyledPath();
		}
	}
}
#endif

void APathSplineActor::ApplySplineSettings()
{
	if (!Spline)
	{
		return;
	}

	Spline->SetClosedLoop(bClosedLoop);
	Spline->ReparamStepsPerSegment = ReparamStepsPerSegment;
	Spline->bStationaryEndpoints = bStationaryEndpoints;

	const UWorld* World = GetWorld();
	const bool bRuntimeGame = World && World->IsGameWorld();

	if (bRuntimeGame)
	{
		Spline->SetDrawDebug(false);
		Spline->SetHiddenInGame(!bVisibleInGame);
		Spline->SetVisibility(bVisibleInGame);
	}
	else
	{
		Spline->SetDrawDebug(true);
		Spline->SetHiddenInGame(true);
		Spline->SetVisibility(true);
	}

	Spline->UpdateSpline();
}

void APathSplineActor::SetPathVisible(bool bVisible)
{
	bVisibleInGame = bVisible;
	const UWorld* World = GetWorld();
	const bool bRuntimeGame = World && World->IsGameWorld();
	SetActorTickEnabled(bRuntimeGame && bVisible);
	ApplySplineSettings();

	if (bRuntimeGame && bVisible && PathSplinePrivate::IsMeshStyle(VisualStyle))
	{
		RebuildStyledPath();
	}
	else
	{
		ClearStyledPath();
	}

	UE_LOG(LogTemp, Display, TEXT("[PathSpline] %s visible=%d style=%d (runtime=%d) len=%.0f pts=%d"),
		*GetName(),
		bVisible ? 1 : 0,
		static_cast<int32>(VisualStyle),
		bRuntimeGame ? 1 : 0,
		Spline ? Spline->GetSplineLength() : 0.f,
		Spline ? Spline->GetNumberOfSplinePoints() : 0);
}

void APathSplineActor::RebuildFromPoints(const TArray<FVector>& WorldPoints, bool bClosed)
{
	if (!Spline || WorldPoints.Num() < 2)
	{
		return;
	}

	Spline->ClearSplinePoints(false);
	const ESplinePointType::Type Pt = PathSplinePrivate::ToEnginePointType(DefaultPointType);
	for (int32 i = 0; i < WorldPoints.Num(); ++i)
	{
		Spline->AddSplinePoint(WorldPoints[i], ESplineCoordinateSpace::World, false);
		Spline->SetSplinePointType(i, Pt, false);
	}
	bClosedLoop = bClosed;
	ApplySplineSettings();
	if (bVisibleInGame && PathSplinePrivate::IsMeshStyle(VisualStyle))
	{
		RebuildStyledPath();
	}
}

void APathSplineActor::EditorAddPoint()
{
	if (!Spline)
	{
		return;
	}

#if WITH_EDITOR
	const FScopedTransaction Transaction(NSLOCTEXT("PathSpline", "AddPoint", "Add Spline Point"));
	Spline->Modify();
	Modify();
#endif

	const int32 Num = Spline->GetNumberOfSplinePoints();
	if (Num <= 0)
	{
		Spline->AddSplinePoint(GetActorLocation(), ESplineCoordinateSpace::World, false);
	}
	else
	{
		const FVector LastPos = Spline->GetLocationAtSplinePoint(Num - 1, ESplineCoordinateSpace::World);
		FVector Dir = Spline->GetDirectionAtSplinePoint(Num - 1, ESplineCoordinateSpace::World);
		if (Dir.IsNearlyZero())
		{
			Dir = GetActorForwardVector();
		}
		Spline->AddSplinePoint(LastPos + Dir.GetSafeNormal() * EditorAddPointSpacing, ESplineCoordinateSpace::World, false);
	}

	const int32 NewIndex = Spline->GetNumberOfSplinePoints() - 1;
	Spline->SetSplinePointType(NewIndex, PathSplinePrivate::ToEnginePointType(DefaultPointType), false);
	ApplySplineSettings();
}

void APathSplineActor::EditorInsertPointOnLastSegment()
{
	if (!Spline)
	{
		return;
	}
	const int32 Num = Spline->GetNumberOfSplinePoints();
	if (Num < 2)
	{
		EditorAddPoint();
		return;
	}

#if WITH_EDITOR
	const FScopedTransaction Transaction(NSLOCTEXT("PathSpline", "InsertPoint", "Insert Spline Point"));
	Spline->Modify();
	Modify();
#endif

	const FVector A = Spline->GetLocationAtSplinePoint(Num - 2, ESplineCoordinateSpace::World);
	const FVector B = Spline->GetLocationAtSplinePoint(Num - 1, ESplineCoordinateSpace::World);
	Spline->AddSplinePointAtIndex((A + B) * 0.5f, Num - 1, ESplineCoordinateSpace::World, false);
	Spline->SetSplinePointType(Num - 1, PathSplinePrivate::ToEnginePointType(DefaultPointType), false);
	ApplySplineSettings();
}

void APathSplineActor::EditorApplyDefaultTypeToAllPoints()
{
	if (!Spline)
	{
		return;
	}

#if WITH_EDITOR
	const FScopedTransaction Transaction(NSLOCTEXT("PathSpline", "ApplyType", "Apply Default Point Type"));
	Spline->Modify();
#endif

	const ESplinePointType::Type Pt = PathSplinePrivate::ToEnginePointType(DefaultPointType);
	const int32 Num = Spline->GetNumberOfSplinePoints();
	for (int32 i = 0; i < Num; ++i)
	{
		Spline->SetSplinePointType(i, Pt, false);
	}
	ApplySplineSettings();
}
