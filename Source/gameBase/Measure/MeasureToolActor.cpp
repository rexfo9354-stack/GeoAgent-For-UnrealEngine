#include "MeasureToolActor.h"

#include "BPC_Pawn.h"
#include "UDTCommunicationSubsystem.h"
#include "UDTTypes.h"
#include "Components/LineBatchComponent.h"
#include "Components/SceneComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Dom/JsonObject.h"
#include "Widgets/SViewport.h"

AMeasureToolActor::AMeasureToolActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	bReplicates = false;
	SetActorHiddenInGame(false);
	SetActorEnableCollision(false);

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	LineBatch = CreateDefaultSubobject<ULineBatchComponent>(TEXT("MeasureLineBatch"));
	LineBatch->SetupAttachment(Root);
	LineBatch->SetHiddenInGame(false);
	LineBatch->SetVisibility(true);
	// 必须算包围盒：Actor 在原点，线段在远处时否则会被视锥裁掉 → 「场景里看不到新样式」
	LineBatch->bCalculateAccurateBounds = true;
	LineBatch->SetCastShadow(false);

	GisLineBatch = CreateDefaultSubobject<ULineBatchComponent>(TEXT("GisLineBatch"));
	GisLineBatch->SetupAttachment(Root);
	GisLineBatch->SetHiddenInGame(false);
	GisLineBatch->SetVisibility(true);
	GisLineBatch->bCalculateAccurateBounds = true;
	GisLineBatch->SetCastShadow(false);
}

AMeasureToolActor* AMeasureToolActor::Find(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AMeasureToolActor> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			return *It;
		}
	}
	return nullptr;
}

AMeasureToolActor* AMeasureToolActor::GetOrCreate(UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	if (AMeasureToolActor* Existing = Find(World))
	{
		return Existing;
	}
	FActorSpawnParameters Params;
	Params.Name = TEXT("MeasureTool");
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return World->SpawnActor<AMeasureToolActor>(AMeasureToolActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
}

void AMeasureToolActor::BeginPlay()
{
	Super::BeginPlay();
	if (LineBatch)
	{
		LineBatch->bCalculateAccurateBounds = true;
		LineBatch->SetHiddenInGame(false);
		LineBatch->SetVisibility(true);
	}
	LogStatus(TEXT("MeasureTool ready (neon solid / travel highlight)"));
}

void AMeasureToolActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	RebuildPreviewVisuals();

	const FVector Cam = GetCameraLocation();
	auto FaceCamera = [&Cam](UTextRenderComponent* Label)
	{
		if (!IsValid(Label))
		{
			return;
		}
		FVector ToCam = Cam - Label->GetComponentLocation();
		if (ToCam.IsNearlyZero())
		{
			return;
		}
		FVector Flat = ToCam;
		Flat.Z = 0.f;
		const FVector Forward = (Flat.SizeSquared() > 1.f) ? Flat.GetSafeNormal() : ToCam.GetSafeNormal();
		Label->SetWorldRotation(Forward.Rotation());
	};

	for (UTextRenderComponent* Label : WorldLabels)
	{
		FaceCamera(Label);
		if (IsValid(Label))
		{
			const float S = FMath::Clamp(GetViewScale(Label->GetComponentLocation()) * 0.55f, 40.f, 220.f);
			Label->SetWorldSize(S);
		}
	}
	FaceCamera(LivePreviewLabel.Get());
	if (IsValid(LivePreviewLabel))
	{
		const float S = FMath::Clamp(GetViewScale(LivePreviewLabel->GetComponentLocation()) * 0.55f, 40.f, 220.f);
		LivePreviewLabel->SetWorldSize(S);
	}
}

void AMeasureToolActor::StartVerticalMeasure()
{
	ResetPending();
	ClearLivePreviewLabel();
	SetMode(EMeasureMode::Vertical);
	LogStatus(TEXT("Distance measure ON: click two points"));
}

void AMeasureToolActor::StartAreaMeasure()
{
	ResetPending();
	ClearLivePreviewLabel();
	SetMode(EMeasureMode::Area);
	LogStatus(TEXT("Area measure ON: click vertices, close near first or double-click"));
}

void AMeasureToolActor::ClearAllMeasurements()
{
	VerticalRecords.Reset();
	AreaRecords.Reset();
	ResetPending();
	ClearWorldLabels();
	ClearLivePreviewLabel();
	SetMode(EMeasureMode::None);
	if (LineBatch)
	{
		LineBatch->Flush();
	}
	LogStatus(TEXT("Cleared all measure data"));

	TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("operateType"), TEXT("CLEAR"));
	NotifyWeb(UDTEventTypes::MeasureChanged, Data);
}

void AMeasureToolActor::CancelMeasuring()
{
	ResetPending();
	ClearLivePreviewLabel();
	SetMode(EMeasureMode::None);
	LogStatus(TEXT("Cancelled measure mode"));

	TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("operateType"), TEXT("CANCEL"));
	NotifyWeb(UDTEventTypes::MeasureChanged, Data);
}

FVector AMeasureToolActor::Lift(const FVector& P) const
{
	return P + FVector(0.f, 0.f, SurfaceLiftCm);
}

FVector AMeasureToolActor::GetCameraLocation() const
{
	if (UUDTCommunicationSubsystem* UDT = UUDTCommunicationSubsystem::Get())
	{
		if (ABPC_Pawn* Pawn = UDT->GetOrbitPawn())
		{
			return Pawn->GetCameraWorldLocation();
		}
	}
	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			FVector Loc;
			FRotator Rot;
			PC->GetPlayerViewPoint(Loc, Rot);
			return Loc;
		}
	}
	return GetActorLocation();
}

float AMeasureToolActor::GetViewScale(const FVector& At) const
{
	const float Dist = FVector::Dist(GetCameraLocation(), At);
	return FMath::Clamp(Dist * 0.022f, 30.f, 600.f);
}

bool AMeasureToolActor::ReadMeasureMousePos(FVector2D& OutPos) const
{
	if (GEngine && GEngine->GameViewport)
	{
		if (TSharedPtr<SViewport> VPWidget = GEngine->GameViewport->GetGameViewportWidget())
		{
			const FGeometry& Geo = VPWidget->GetCachedGeometry();
			if (Geo.GetLocalSize().GetMin() > 1.f && FSlateApplication::IsInitialized())
			{
				OutPos = Geo.AbsoluteToLocal(FSlateApplication::Get().GetCursorPos());
				return true;
			}
		}
	}

	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return false;
	}
	float X = 0.f;
	float Y = 0.f;
	if (PC->GetMousePosition(X, Y))
	{
		OutPos = FVector2D(X, Y);
		return true;
	}
	return false;
}

bool AMeasureToolActor::SnapToGroundAtXY(float X, float Y, float HintZ, FVector& OutGround) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(MeasureGroundSnap), /*bTraceComplex*/ true);
	Params.AddIgnoredActor(const_cast<AMeasureToolActor*>(this));
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		if (APawn* Pawn = PC->GetPawn())
		{
			Params.AddIgnoredActor(Pawn);
		}
	}

	const float StartZ = HintZ + 100000.f;
	const float EndZ = HintZ - 100000.f;
	const FVector DownStart(X, Y, StartZ);
	const FVector DownEnd(X, Y, EndZ);

	auto Accept = [](const FHitResult& H) -> bool
	{
		return H.bBlockingHit && H.ImpactNormal.Z >= 0.45f;
	};

	const ECollisionChannel Channels[] = { ECC_WorldStatic, ECC_Visibility, ECC_WorldDynamic };
	for (bool bComplex : { true, false })
	{
		Params.bTraceComplex = bComplex;
		for (ECollisionChannel Ch : Channels)
		{
			TArray<FHitResult> Hits;
			if (!World->LineTraceMultiByChannel(Hits, DownStart, DownEnd, Ch, Params))
			{
				continue;
			}
			// 自上而下第一个可行走面 = 光标下顶层地面（勿用 FocusZ）
			for (const FHitResult& H : Hits)
			{
				if (!Accept(H))
				{
					continue;
				}
				OutGround = H.ImpactPoint;
				return true;
			}
		}
	}
	return false;
}

bool AMeasureToolActor::GetCursorWorldPoint(FVector& OutPoint) const
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!World || !PC)
	{
		return false;
	}

	FVector2D MousePos;
	if (!ReadMeasureMousePos(MousePos))
	{
		return false;
	}

	FVector Origin;
	FVector Dir;
	if (!PC->DeprojectScreenPositionToWorld(MousePos.X, MousePos.Y, Origin, Dir))
	{
		return false;
	}
	Dir = Dir.GetSafeNormal();
	if (Dir.IsNearlyZero())
	{
		return false;
	}

	const FVector TraceEnd = Origin + Dir * 10000000.f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MeasureCursor), /*bTraceComplex*/ true);
	if (APawn* Pawn = PC->GetPawn())
	{
		Params.AddIgnoredActor(Pawn);
	}
	Params.AddIgnoredActor(const_cast<AMeasureToolActor*>(this));

	float HintZ = Origin.Z;
	if (ABPC_Pawn* Orbit = Cast<ABPC_Pawn>(PC->GetPawn()))
	{
		HintZ = Orbit->GetActorLocation().Z;
	}

	// 1) 视线命中：只要命中就用其 XY，再竖直吸附到地面（避免打到墙/体积后悬空，也避免 FocusZ 平面）
	{
		const ECollisionChannel Channels[] = { ECC_Visibility, ECC_WorldStatic, ECC_WorldDynamic };
		FHitResult Best;
		float BestScore = -1.f;
		bool bHave = false;
		for (bool bComplex : { true, false })
		{
			Params.bTraceComplex = bComplex;
			for (ECollisionChannel Ch : Channels)
			{
				TArray<FHitResult> Hits;
				if (!World->LineTraceMultiByChannel(Hits, Origin, TraceEnd, Ch, Params))
				{
					continue;
				}
				for (const FHitResult& H : Hits)
				{
					if (!H.bBlockingHit)
					{
						continue;
					}
					// 优先接近水平的面；墙面也可用其 XY 再贴地
					const float Flat = FMath::Clamp(H.ImpactNormal.Z, 0.f, 1.f);
					const float Score = Flat * 2.f + 1.f / (1.f + H.Distance * 0.0001f);
					if (Score > BestScore)
					{
						BestScore = Score;
						Best = H;
						bHave = true;
					}
				}
			}
			if (bHave)
			{
				break;
			}
		}
		if (bHave)
		{
			FVector Ground;
			const float Hint = (Best.ImpactNormal.Z >= 0.45f) ? Best.ImpactPoint.Z : HintZ;
			if (SnapToGroundAtXY(Best.ImpactPoint.X, Best.ImpactPoint.Y, Hint, Ground))
			{
				OutPoint = Ground;
				CachedCursorWorld = OutPoint;
				bHasCachedCursor = true;
				return true;
			}
			// 已是地面命中则直接用
			if (Best.ImpactNormal.Z >= 0.45f)
			{
				OutPoint = Best.ImpactPoint;
				CachedCursorWorld = OutPoint;
				bHasCachedCursor = true;
				return true;
			}
		}
	}

	// 2) 视线打空：用焦点平面只取 XY，再竖直贴地（绝不把 PlaneZ 当最终高度）
	{
		FVector Origin2;
		FVector Dir2;
		if (PC->DeprojectScreenPositionToWorld(MousePos.X, MousePos.Y, Origin2, Dir2)
			&& Dir2.Normalize()
			&& FMath::Abs(Dir2.Z) >= 0.02f)
		{
			const float T = (HintZ - Origin2.Z) / Dir2.Z;
			if (T > 1.f)
			{
				const FVector OnPlane = Origin2 + Dir2 * T;
				FVector Ground;
				if (SnapToGroundAtXY(OnPlane.X, OnPlane.Y, HintZ, Ground))
				{
					OutPoint = Ground;
					CachedCursorWorld = OutPoint;
					bHasCachedCursor = true;
					return true;
				}
			}
		}
	}

	if (bHasCachedCursor)
	{
		OutPoint = CachedCursorWorld;
		return true;
	}
	return false;
}

bool AMeasureToolActor::ResolveCursorWorldPoint(FVector& OutPoint) const
{
	return GetCursorWorldPoint(OutPoint);
}

bool AMeasureToolActor::TryAddWorldPoint(const FVector& WorldPoint)
{
	if (Mode == EMeasureMode::None)
	{
		return false;
	}

	const FVector P = WorldPoint + FVector(0.f, 0.f, SurfaceLiftCm);

	if (Mode == EMeasureMode::Vertical)
	{
		PendingPoints.Add(P);
		LogStatus(FString::Printf(
			TEXT("Distance point %d @ (%.0f, %.0f, %.0f)"),
			PendingPoints.Num(), P.X, P.Y, P.Z));
		if (PendingPoints.Num() >= 2)
		{
			const FVector A = PendingPoints[0];
			const FVector B = PendingPoints[1];
			ResetPending();
			ClearLivePreviewLabel();
			CommitVertical(A, B);
		}
		return true;
	}

	if (Mode == EMeasureMode::Area)
	{
		const float Snap = FMath::Max(CloseSnapCm, GetViewScale(P) * 1.2f);
		if (PendingPoints.Num() >= 3)
		{
			const float DistToFirst = FVector::Dist(P, PendingPoints[0]);
			if (DistToFirst <= Snap)
			{
				CommitArea(PendingPoints);
				ResetPending();
				ClearLivePreviewLabel();
				return true;
			}
		}

		PendingPoints.Add(P);
		LogStatus(FString::Printf(TEXT("Area points: %d (close first / double-click to finish)"), PendingPoints.Num()));
		return true;
	}

	return false;
}

bool AMeasureToolActor::TryFinishAreaByDoubleClick()
{
	if (Mode != EMeasureMode::Area || PendingPoints.Num() < 3)
	{
		return false;
	}
	CommitArea(PendingPoints);
	ResetPending();
	ClearLivePreviewLabel();
	return true;
}

void AMeasureToolActor::SetMode(EMeasureMode NewMode)
{
	Mode = NewMode;
}

void AMeasureToolActor::ResetPending()
{
	PendingPoints.Reset();
}

float AMeasureToolActor::VerticalDistanceMeters(const FVector& A, const FVector& B)
{
	return FVector::Dist(A, B) * 0.01f;
}

float AMeasureToolActor::PolygonAreaSqMetersXY(const TArray<FVector>& Points)
{
	if (Points.Num() < 3)
	{
		return 0.f;
	}
	double Acc = 0.0;
	const int32 N = Points.Num();
	for (int32 i = 0; i < N; ++i)
	{
		const FVector& P0 = Points[i];
		const FVector& P1 = Points[(i + 1) % N];
		Acc += static_cast<double>(P0.X) * static_cast<double>(P1.Y)
			- static_cast<double>(P1.X) * static_cast<double>(P0.Y);
	}
	const double AreaCm2 = FMath::Abs(Acc) * 0.5;
	return static_cast<float>(AreaCm2 * 0.0001);
}

FBox AMeasureToolActor::MakePaddedBounds(const FBox& InBox, float MinExtentCm)
{
	FBox Box = InBox;
	if (!Box.IsValid)
	{
		return Box;
	}
	const FVector Ext = Box.GetExtent();
	const float MinE = FMath::Max(MinExtentCm, 1.f);
	FVector Grow = FVector::ZeroVector;
	if (Ext.X < MinE) Grow.X = MinE - Ext.X;
	if (Ext.Y < MinE) Grow.Y = MinE - Ext.Y;
	if (Ext.Z < MinE) Grow.Z = MinE - Ext.Z;
	if (!Grow.IsNearlyZero())
	{
		Box = Box.ExpandBy(Grow);
	}
	return Box;
}

void AMeasureToolActor::CommitVertical(const FVector& A, const FVector& B)
{
	FMeasureVerticalRecord Rec;
	Rec.Start = A;
	Rec.End = B;
	Rec.PickB = B;
	Rec.DistanceMeters = VerticalDistanceMeters(Rec.Start, Rec.End);
	VerticalRecords.Add(Rec);
	RebuildWorldLabels();

	FBox Bounds(ForceInit);
	Bounds += Rec.Start;
	Bounds += Rec.End;
	FlyToBounds(MakePaddedBounds(Bounds));

	LogStatus(FString::Printf(TEXT("Distance = %.2f m"), Rec.DistanceMeters));

	TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("measureType"), TEXT("VERTICAL"));
	Data->SetStringField(TEXT("operateType"), TEXT("COMMIT"));
	Data->SetNumberField(TEXT("distanceMeters"), Rec.DistanceMeters);
	Data->SetStringField(TEXT("unit"), TEXT("m"));
	NotifyWeb(UDTEventTypes::MeasureChanged, Data);
}

void AMeasureToolActor::CommitArea(const TArray<FVector>& InPoints)
{
	if (InPoints.Num() < 3)
	{
		return;
	}

	FMeasureAreaRecord Rec;
	Rec.Points = InPoints;
	Rec.AreaSqMeters = PolygonAreaSqMetersXY(InPoints);
	AreaRecords.Add(Rec);
	RebuildWorldLabels();

	FBox Bounds(ForceInit);
	for (const FVector& P : Rec.Points)
	{
		Bounds += P;
	}
	FlyToBounds(MakePaddedBounds(Bounds));

	LogStatus(FString::Printf(TEXT("Area = %.2f m2"), Rec.AreaSqMeters));

	TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("measureType"), TEXT("AREA"));
	Data->SetStringField(TEXT("operateType"), TEXT("COMMIT"));
	Data->SetNumberField(TEXT("areaSqMeters"), Rec.AreaSqMeters);
	Data->SetNumberField(TEXT("pointCount"), Rec.Points.Num());
	Data->SetStringField(TEXT("unit"), TEXT("m2"));
	NotifyWeb(UDTEventTypes::MeasureChanged, Data);
}

void AMeasureToolActor::FlyToBounds(const FBox& Bounds) const
{
	if (!Bounds.IsValid)
	{
		return;
	}
	if (UUDTCommunicationSubsystem* UDT = UUDTCommunicationSubsystem::Get())
	{
		if (ABPC_Pawn* Pawn = UDT->GetOrbitPawn())
		{
			Pawn->FlyToFitBounds(Bounds, FitBoundsPadding, -32.f);
		}
	}
}

void AMeasureToolActor::ClearWorldLabels()
{
	for (UTextRenderComponent* Label : WorldLabels)
	{
		if (IsValid(Label))
		{
			Label->DestroyComponent();
		}
	}
	WorldLabels.Reset();
}

void AMeasureToolActor::ClearLivePreviewLabel()
{
	if (IsValid(LivePreviewLabel))
	{
		LivePreviewLabel->DestroyComponent();
	}
	LivePreviewLabel = nullptr;
}

UTextRenderComponent* AMeasureToolActor::SpawnWorldLabel(const FVector& Loc, const FString& Text, const FColor& Color)
{
	UTextRenderComponent* Label = NewObject<UTextRenderComponent>(this);
	if (!Label)
	{
		return nullptr;
	}
	Label->SetupAttachment(GetRootComponent());
	Label->RegisterComponent();
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetVerticalAlignment(EVRTA_TextCenter);
	Label->SetTextRenderColor(Color);
	Label->SetWorldSize(120.f);
	Label->SetAbsolute(true, true, true);
	Label->SetWorldLocation(Loc + FVector(0.f, 0.f, 80.f));
	Label->SetText(FText::FromString(Text));
	Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Label->SetHiddenInGame(false);
	Label->SetVisibility(true);
	WorldLabels.Add(Label);
	return Label;
}

void AMeasureToolActor::UpdateLivePreviewLabel(const FVector& Loc, const FString& Text, const FColor& Color)
{
	if (!IsValid(LivePreviewLabel))
	{
		LivePreviewLabel = NewObject<UTextRenderComponent>(this);
		if (!LivePreviewLabel)
		{
			return;
		}
		LivePreviewLabel->SetupAttachment(GetRootComponent());
		LivePreviewLabel->RegisterComponent();
		LivePreviewLabel->SetHorizontalAlignment(EHTA_Center);
		LivePreviewLabel->SetVerticalAlignment(EVRTA_TextCenter);
		LivePreviewLabel->SetAbsolute(true, true, true);
		LivePreviewLabel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		LivePreviewLabel->SetHiddenInGame(false);
		LivePreviewLabel->SetVisibility(true);
	}
	LivePreviewLabel->SetTextRenderColor(Color);
	LivePreviewLabel->SetWorldLocation(Loc + FVector(0.f, 0.f, 100.f));
	LivePreviewLabel->SetText(FText::FromString(Text));
	LivePreviewLabel->SetWorldSize(FMath::Clamp(GetViewScale(Loc) * 0.55f, 40.f, 220.f));
}

void AMeasureToolActor::RebuildWorldLabels()
{
	ClearWorldLabels();
	for (const FMeasureVerticalRecord& Rec : VerticalRecords)
	{
		SpawnWorldLabel((Rec.Start + Rec.End) * 0.5f, FString::Printf(TEXT("%.2f m"), Rec.DistanceMeters), VerticalColor);
		// 端点标注，避免与「下一段测量的起点」混淆
		SpawnWorldLabel(Rec.Start, TEXT("A"), VerticalColor);
		SpawnWorldLabel(Rec.End, TEXT("B"), VerticalColor);
	}
	for (const FMeasureAreaRecord& Rec : AreaRecords)
	{
		if (Rec.Points.Num() == 0)
		{
			continue;
		}
		FVector Centroid = FVector::ZeroVector;
		for (const FVector& P : Rec.Points)
		{
			Centroid += P;
		}
		Centroid /= static_cast<float>(Rec.Points.Num());
		SpawnWorldLabel(Centroid, FString::Printf(TEXT("%.2f m2"), Rec.AreaSqMeters), AreaColor);
	}
}

void AMeasureToolActor::EnsureGisBatch()
{
	if (IsValid(GisLineBatch))
	{
		return;
	}
	GisLineBatch = NewObject<ULineBatchComponent>(this, TEXT("GisLineBatchRuntime"));
	if (!GisLineBatch)
	{
		return;
	}
	GisLineBatch->SetupAttachment(GetRootComponent());
	GisLineBatch->RegisterComponent();
	GisLineBatch->SetHiddenInGame(false);
	GisLineBatch->SetVisibility(true);
	GisLineBatch->bCalculateAccurateBounds = true;
	GisLineBatch->SetCastShadow(false);
}

void AMeasureToolActor::ClearGisOverlay()
{
	EnsureGisBatch();
	if (GisLineBatch)
	{
		GisLineBatch->Flush();
		GisLineBatch->MarkRenderStateDirty();
	}
}

void AMeasureToolActor::AddGisShape(const FString& Kind, const FColor& Color, const TArray<FVector>& Points)
{
	EnsureGisBatch();
	if (!GisLineBatch || Points.Num() == 0)
	{
		return;
	}
	const FLinearColor Core(Color);
	const FLinearColor Glow(Color.R / 255.f, Color.G / 255.f, Color.B / 255.f, 0.4f);
	const FString Shape = Kind.ToLower();
	if (Shape == TEXT("point") || Points.Num() == 1)
	{
		const FVector Loc = Points[0];
		GisLineBatch->DrawPoint(Loc, Core, 22.f, SDPG_Foreground, -1.f);
		GisLineBatch->DrawPoint(Loc, FLinearColor::White, 8.f, SDPG_Foreground, -1.f);
		const float Arm = 180.f;
		GisLineBatch->DrawLine(Loc - FVector(Arm, 0, 0), Loc + FVector(Arm, 0, 0), Core, SDPG_Foreground, 6.f, -1.f);
		GisLineBatch->DrawLine(Loc - FVector(0, Arm, 0), Loc + FVector(0, Arm, 0), Core, SDPG_Foreground, 6.f, -1.f);
		GisLineBatch->DrawLine(Loc, Loc + FVector(0, 0, 400.f), Glow, SDPG_Foreground, 4.f, -1.f);
		return;
	}
	const bool bClose = Shape == TEXT("polygon");
	for (int32 i = 1; i < Points.Num(); ++i)
	{
		GisLineBatch->DrawLine(Points[i - 1], Points[i], Glow, SDPG_Foreground, 18.f, -1.f);
		GisLineBatch->DrawLine(Points[i - 1], Points[i], Core, SDPG_Foreground, 8.f, -1.f);
	}
	if (bClose && Points.Num() >= 3 && !Points[0].Equals(Points.Last(), 1.f))
	{
		GisLineBatch->DrawLine(Points.Last(), Points[0], Glow, SDPG_Foreground, 18.f, -1.f);
		GisLineBatch->DrawLine(Points.Last(), Points[0], Core, SDPG_Foreground, 8.f, -1.f);
	}
	GisLineBatch->MarkRenderStateDirty();
}

void AMeasureToolActor::DrawBatchLine(const FVector& A, const FVector& B, const FColor& Color, float Thickness)
{
	if (!LineBatch)
	{
		return;
	}
	const float T = FMath::Max(Thickness, 2.f);
	// Foreground：不被地面/模型挡住
	LineBatch->DrawLine(A, B, FLinearColor(Color), SDPG_Foreground, T, /*LifeTime*/ -1.f);
}

void AMeasureToolActor::DrawNeonSolidLine(const FVector& A, const FVector& B, const FColor& Color, float Thickness)
{
	if (!LineBatch)
	{
		return;
	}
	const float T = FMath::Clamp(Thickness * 0.55f, 3.f, 12.f);
	const FLinearColor Core(Color);
	const FLinearColor Glow(Color.R / 255.f, Color.G / 255.f, Color.B / 255.f, 0.45f);
	LineBatch->DrawLine(A, B, Glow, SDPG_Foreground, T * 2.4f, -1.f);
	LineBatch->DrawLine(A, B, Core, SDPG_Foreground, T, -1.f);
	LineBatch->DrawLine(A, B, FLinearColor(1.f, 1.f, 1.f, 0.9f), SDPG_Foreground, T * 0.32f, -1.f);
}

void AMeasureToolActor::DrawDistanceTravelLine(const FVector& A, const FVector& B, const FColor& Color, float Thickness)
{
	// 距离线：与面积相同的细实线霓虹，无蚂蚁线/游走高光
	DrawNeonSolidLine(A, B, Color, Thickness);
}

void AMeasureToolActor::DrawBatchPoint(const FVector& Loc, const FColor& Color, float Radius)
{
	if (!LineBatch)
	{
		return;
	}
	const float R = FMath::Clamp(Radius, 6.f, 28.f);
	LineBatch->DrawPoint(Loc, FLinearColor(Color), R, SDPG_Foreground, -1.f);
	LineBatch->DrawPoint(Loc, FLinearColor::White, R * 0.4f, SDPG_Foreground, -1.f);
	DrawBatchCross(Loc, Color, R * 0.85f);
}

void AMeasureToolActor::DrawBatchCross(const FVector& Loc, const FColor& Color, float Arm)
{
	if (!LineBatch)
	{
		return;
	}
	const float A = FMath::Clamp(Arm, 4.f, 22.f);
	const float Thick = FMath::Clamp(A * 0.18f, 2.f, 5.f);
	LineBatch->DrawLine(Loc - FVector(A, 0, 0), Loc + FVector(A, 0, 0), FLinearColor(Color), SDPG_Foreground, Thick, -1.f);
	LineBatch->DrawLine(Loc - FVector(0, A, 0), Loc + FVector(0, A, 0), FLinearColor(Color), SDPG_Foreground, Thick, -1.f);
	LineBatch->DrawLine(Loc - FVector(0, 0, A), Loc + FVector(0, 0, A), FLinearColor(Color), SDPG_Foreground, Thick, -1.f);
}

void AMeasureToolActor::RebuildPreviewVisuals()
{
	if (!LineBatch)
	{
		return;
	}
	LineBatch->Flush();

	auto LineThick = [this](const FVector& At) -> float
	{
		return FMath::Clamp(GetViewScale(At) * 0.14f, 8.f, 18.f);
	};
	auto PointRadius = [this](const FVector& At) -> float
	{
		return FMath::Clamp(GetViewScale(At) * 0.05f, 6.f, 20.f);
	};

	// 距离 / 面积：细实线霓虹（无蚂蚁线、无游走高光）
	for (const FMeasureVerticalRecord& Rec : VerticalRecords)
	{
		const float Thick = LineThick((Rec.Start + Rec.End) * 0.5f);
		DrawDistanceTravelLine(Rec.Start, Rec.End, VerticalColor, Thick);
		DrawBatchPoint(Rec.Start, VerticalColor, PointRadius(Rec.Start));
		DrawBatchPoint(Rec.End, VerticalColor, PointRadius(Rec.End));
	}

	// 面积：方案 A — 细实线霓虹，仅外轮廓
	for (const FMeasureAreaRecord& Rec : AreaRecords)
	{
		const int32 N = Rec.Points.Num();
		if (N == 0)
		{
			continue;
		}
		FVector Centroid = FVector::ZeroVector;
		for (const FVector& P : Rec.Points)
		{
			Centroid += P;
		}
		Centroid /= static_cast<float>(N);
		const float Thick = LineThick(Centroid);
		for (int32 i = 0; i < N; ++i)
		{
			DrawNeonSolidLine(Rec.Points[i], Rec.Points[(i + 1) % N], AreaColor, Thick);
			DrawBatchPoint(Rec.Points[i], AreaColor, PointRadius(Rec.Points[i]));
		}
	}

	bool bHasLiveLabel = false;

	// 进行中的点与边
	if (PendingPoints.Num() > 0)
	{
		for (int32 i = 0; i < PendingPoints.Num(); ++i)
		{
			DrawBatchPoint(PendingPoints[i], PendingColor, PointRadius(PendingPoints[i]));
			if (i + 1 < PendingPoints.Num())
			{
				if (Mode == EMeasureMode::Vertical)
				{
					DrawDistanceTravelLine(PendingPoints[i], PendingPoints[i + 1], PendingColor, LineThick(PendingPoints[i]));
				}
				else
				{
					DrawNeonSolidLine(PendingPoints[i], PendingPoints[i + 1], PendingColor, LineThick(PendingPoints[i]));
				}
			}
		}
	}

	// 橡胶筋预览
	if (Mode != EMeasureMode::None && PendingPoints.Num() > 0)
	{
		FVector CursorRaw;
		const bool bGotCursor = GetCursorWorldPoint(CursorRaw);
		if (bGotCursor || bHasCachedCursor)
		{
			const FVector Cursor = Lift(bGotCursor ? CursorRaw : CachedCursorWorld);
			const FVector Last = PendingPoints.Last();
			const float Thick = LineThick(Last);
			if (Mode == EMeasureMode::Vertical)
			{
				DrawDistanceTravelLine(Last, Cursor, PendingColor, Thick);
			}
			else
			{
				DrawNeonSolidLine(Last, Cursor, PendingColor, Thick);
			}
			DrawBatchPoint(Cursor, PendingColor, PointRadius(Cursor) * 0.75f);

			if (Mode == EMeasureMode::Vertical)
			{
				const float Meters = VerticalDistanceMeters(Last, Cursor);
				UpdateLivePreviewLabel(
					(Last + Cursor) * 0.5f,
					FString::Printf(TEXT("%.2f m"), Meters),
					PendingColor);
				bHasLiveLabel = true;
			}
			else if (Mode == EMeasureMode::Area)
			{
				if (PendingPoints.Num() >= 2)
				{
					DrawNeonSolidLine(Cursor, PendingPoints[0], FColor(255, 160, 40), Thick * 0.85f);
					TArray<FVector> Preview = PendingPoints;
					Preview.Add(Cursor);
					const float Area = PolygonAreaSqMetersXY(Preview);
					UpdateLivePreviewLabel(
						(Last + Cursor) * 0.5f,
						FString::Printf(TEXT("%.2f m2"), Area),
						AreaColor);
				}
				else
				{
					UpdateLivePreviewLabel(Last, TEXT("P1"), PendingColor);
				}
				bHasLiveLabel = true;
			}
		}
		else if (Mode == EMeasureMode::Vertical && PendingPoints.Num() == 1)
		{
			UpdateLivePreviewLabel(PendingPoints[0], TEXT("起点"), PendingColor);
			bHasLiveLabel = true;
		}
	}

	if (!bHasLiveLabel)
	{
		ClearLivePreviewLabel();
	}

	if (GEngine && Mode != EMeasureMode::None)
	{
		FString Msg;
		if (Mode == EMeasureMode::Vertical)
		{
			Msg = PendingPoints.Num() == 0
				? TEXT("[MEASURE] 距离：点击起点")
				: TEXT("[MEASURE] 距离：点击终点（黄线为预览）");
		}
		else if (Mode == EMeasureMode::Area)
		{
			Msg = FString::Printf(
				TEXT("[MEASURE] 面积：已选 %d 点 | 靠近首点闭合 / 双击完成"),
				PendingPoints.Num());
		}
		GEngine->AddOnScreenDebugMessage(0x4D454153, 0.f, PendingColor, Msg);
	}
}

void AMeasureToolActor::NotifyWeb(const FString& Event, const TSharedPtr<FJsonObject>& Data) const
{
	if (UUDTCommunicationSubsystem* UDT = UUDTCommunicationSubsystem::Get())
	{
		UDT->EmitEvent(Event, Data);
	}
}

void AMeasureToolActor::LogStatus(const FString& Msg) const
{
	UE_LOG(LogTemp, Display, TEXT("[Measure] %s"), *Msg);
	if (UUDTCommunicationSubsystem* UDT = UUDTCommunicationSubsystem::Get())
	{
		UDT->PrintSceneLog(TEXT("MEASURE"), Msg, FLinearColor(0.2f, 1.f, 1.f));
	}
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(INDEX_NONE, 3.5f, FColor::Cyan, FString::Printf(TEXT("[MEASURE] %s"), *Msg));
	}
}
