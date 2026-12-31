#include "POIActor.h"

#include "BPC_Pawn.h"
#include "Components/BillboardComponent.h"
#include "Components/SphereComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "POIMarkerCategorySettings.h"
#include "POIMarkerWidget.h"
#include "UDT/UDTCommunicationSubsystem.h"
#include "UDT/UDTEntityRegistry.h"
#include "UObject/ConstructorHelpers.h"

#if WITH_EDITOR
#include "Editor.h"
#include "LevelEditorViewport.h"
#endif

namespace
{
	/**
	 * World RT 超采样（仅提高纹理像素，不改变屏幕尺寸）：
	 * 世界边长 = DrawSize×RelativeScale = (Widget×Dpi)×(基数/Dpi×…) = Widget×基数
	 * 故提高 Dpi 不影响飞停 100% / 远处 20% / 双击命中外接框。
	 */
	constexpr float POIMarkerRenderDpi = 3.f;
	/** 满尺寸（飞停/参考距离处）世界缩放基数 */
	constexpr float POIMarkerScreenMatchWorldScale = 2.8f;

	FMargin ScaleMargin(const FMargin& In, float Dpi)
	{
		return FMargin(In.Left * Dpi, In.Top * Dpi, In.Right * Dpi, In.Bottom * Dpi);
	}

	FPOIMarkerTextStyle MakeDpiScaledTextStyle(const FPOIMarkerTextStyle& In, float Dpi)
	{
		FPOIMarkerTextStyle Out = In;
		Out.TitleFontSize *= Dpi;
		Out.SubtitleFontSize *= Dpi;
		Out.TitlePadding = ScaleMargin(In.TitlePadding, Dpi);
		Out.SubtitlePadding = ScaleMargin(In.SubtitlePadding, Dpi);
		return Out;
	}
}

APOIActor::APOIActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Root->SetMobility(EComponentMobility::Movable);

	PickSphere = CreateDefaultSubobject<USphereComponent>(TEXT("PickSphere"));
	PickSphere->SetupAttachment(Root);
	// 竖条标签在屏幕上远高于脚点，拾取球要足够大作射线兜底
	PickSphere->InitSphereRadius(200.f);
	PickSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	PickSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	PickSphere->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	PickSphere->SetHiddenInGame(true);
	PickSphere->SetGenerateOverlapEvents(false);

	MarkerWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("MarkerWidget"));
	MarkerWidget->SetupAttachment(Root);
	// Static 组件 Tick 里改位置不生效，浮动必须 Movable
	MarkerWidget->SetMobility(EComponentMobility::Movable);
	// 始终 World：像素流/关卡编辑器流送捕不到 Screen 空间 WidgetComponent
	MarkerWidget->SetWidgetSpace(EWidgetSpace::World);
	MarkerWidget->SetDrawAtDesiredSize(false);
	MarkerWidget->SetPivot(FVector2D(0.5f, 1.f));
	MarkerWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MarkerWidget->SetWidgetClass(UPOIMarkerWidget::StaticClass());
	MarkerWidget->SetDrawSize(Display.WidgetDrawSize * POIMarkerRenderDpi);
	MarkerWidget->SetTwoSided(true);
	MarkerWidget->SetBlendMode(EWidgetBlendMode::Masked);
	MarkerWidget->SetEditTimeUsable(true);
	MarkerWidget->SetVisibility(true);
	MarkerWidget->SetHiddenInGame(false);
	MarkerWidget->SetRelativeScale3D(FVector(Display.WysiwygRuntimeWorldScale / POIMarkerRenderDpi));

#if WITH_EDITORONLY_DATA
	EditorSprite = CreateDefaultSubobject<UBillboardComponent>(TEXT("EditorSprite"));
	EditorSprite->SetupAttachment(Root);
	EditorSprite->bIsScreenSizeScaled = true;
	EditorSprite->ScreenSize = 0.0025f;
	EditorSprite->SetHiddenInGame(true);
	static ConstructorHelpers::FObjectFinder<UTexture2D> SpriteTex(TEXT("/Engine/EditorResources/S_Actor"));
	if (SpriteTex.Succeeded())
	{
		EditorSprite->SetSprite(SpriteTex.Object);
	}
#endif
}

bool APOIActor::IsEditorWysiwygContext() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return true;
	}
	return World->WorldType == EWorldType::Editor
		|| World->WorldType == EWorldType::EditorPreview;
}

bool APOIActor::TryGetPreviewCameraLocation(FVector& OutLocation) const
{
#if WITH_EDITOR
	if (IsEditorWysiwygContext() && GCurrentLevelEditingViewportClient)
	{
		OutLocation = GCurrentLevelEditingViewportClient->GetViewLocation();
		return true;
	}
#endif

	if (const UWorld* World = GetWorld())
	{
		if (const APlayerController* PC = World->GetFirstPlayerController())
		{
			FRotator ViewRot;
			PC->GetPlayerViewPoint(OutLocation, ViewRot);
			return true;
		}
	}
	return false;
}

float APOIActor::ComputeMarkerDistanceScale(const FVector& CameraLocation) const
{
	const float Dist = FMath::Max(FVector::Dist(CameraLocation, GetActorLocation()), 1.f);
	const float RefDist = FMath::Max(Display.MarkerFullSizeDistance, 1.f);
	// 相对参考距离的屏幕占比（纯透视）；仅对远处做 Min 保底
	const float NaturalScreen = RefDist / Dist;
	const float MinS = FMath::Clamp(Display.MinMarkerScale, 0.05f, 1.f);
	return FMath::Max(NaturalScreen, MinS);
}

void APOIActor::BindMarkerOwnerPlayer()
{
	if (!MarkerWidget)
	{
		return;
	}
	// 勿绑定 OwnerPlayer：绑定后 WidgetComponent 只给该 LocalPlayer 画，
	// 编辑器视口 / 部分 PIE 视角会整块消失。
	MarkerWidget->SetOwnerPlayer(nullptr);
}

void APOIActor::ConfigureMarkerSpace()
{
	if (!MarkerWidget)
	{
		return;
	}

	MarkerWidget->SetDrawAtDesiredSize(false);
	MarkerWidget->SetTwoSided(true);
	// 不再强制显示：最终显隐由 ApplySceneVisibility（默认显示 × Web筛选）决定
	bMarkerHiddenForWebOverlay = false;
	MarkerWidget->SetPivot(FVector2D(0.5f, 1.f));
	MarkerWidget->SetTickWhenOffscreen(true);
	MarkerWidget->SetTickMode(ETickMode::Enabled);
	MarkerWidget->SetComponentTickEnabled(true);
	BindMarkerOwnerPlayer();

	/**
	 * 始终 World：固定世界尺度 → 标签与场景一起透视放大/缩小；
	 * 仅远处屏幕占比低于 MinMarkerScale（默认 20%）时抬升保底。
	 */
	MarkerWidget->SetWidgetSpace(EWidgetSpace::World);
	MarkerWidget->SetBlendMode(EWidgetBlendMode::Masked);
	MarkerWidget->SetMobility(EComponentMobility::Movable);
	const FVector2D DrawSize(
		FMath::Max(Display.WidgetDrawSize.X, 32.f),
		FMath::Max(Display.WidgetDrawSize.Y, 32.f));
	MarkerWidget->SetDrawSize(DrawSize * POIMarkerRenderDpi);
	MarkerWidget->SetEditTimeUsable(true);
	ApplySceneVisibility();

	const bool bManualEditorScale = IsEditorWysiwygContext()
		&& Display.bEditorWysiwygPreview
		&& !Display.bWysiwygMatchRuntime;
	if (bManualEditorScale)
	{
		MarkerWidget->SetPivot(FVector2D(0.5f, 0.5f));
		MarkerWidget->SetRelativeScale3D(FVector(
			FMath::Max(Display.EditorPreviewScale, 0.01f) / POIMarkerRenderDpi));
		if (UPOIMarkerWidget* Marker = Cast<UPOIMarkerWidget>(MarkerWidget->GetWidget()))
		{
			Marker->SetVisualScale(1.f);
		}
	}
	else
	{
		UpdateMarkerWorldTransform();
	}

#if WITH_EDITORONLY_DATA
	if (EditorSprite)
	{
		EditorSprite->SetVisibility(false);
	}
#endif

	MarkerWidget->RequestRenderUpdate();
	MarkerWidget->RequestRedraw();
}

void APOIActor::UpdateMarkerWorldTransform()
{
	if (!MarkerWidget || MarkerWidget->GetWidgetSpace() != EWidgetSpace::World)
	{
		return;
	}

	FVector CamLoc = GetActorLocation() + FVector(-Display.MarkerFullSizeDistance, 0.f, Display.MarkerFullSizeDistance * 0.35f);
	TryGetPreviewCameraLocation(CamLoc);

	const float Dist = FMath::Max(FVector::Dist(CamLoc, GetActorLocation()), 1.f);
	const float RefDist = FMath::Max(Display.MarkerFullSizeDistance, 1.f);
	const float MinS = FMath::Clamp(Display.MinMarkerScale, 0.05f, 1.f);
	const float NaturalScreen = RefDist / Dist;

	/**
	 * 固定世界尺度 = 与场景物体同一套透视：滚轮拉近变大、拉远变小。
	 * 仅当自然屏幕占比 < Min 时抬升 WorldScale，保证不低于原来大小的 Min（默认 20%）。
	 */
	const float BaseWorld =
		FMath::Max(Display.WysiwygRuntimeWorldScale, 0.01f) / POIMarkerRenderDpi;
	float WorldScale = BaseWorld;
	if (NaturalScreen < MinS)
	{
		WorldScale = BaseWorld * (Dist / RefDist) * MinS;
	}
	CurrentMarkerScale = FMath::Max(NaturalScreen, MinS);
	MarkerWidget->SetRelativeScale3D(FVector(WorldScale));
	MarkerWidget->SetPivot(FVector2D(0.5f, 1.f));
	// 缩放/朝向刷新时保持浮动偏移，避免被清回脚点
	ApplyMarkerBobLocation();

	// 朝向相机：组件 +X 指向相机（画面在 YZ，沿 -X 观看）
	const FVector WidgetLoc = MarkerWidget->GetComponentLocation();
	const FVector ToCam = CamLoc - WidgetLoc;
	if (!ToCam.IsNearlyZero())
	{
		MarkerWidget->SetWorldRotation(FRotationMatrix::MakeFromX(ToCam.GetSafeNormal()).Rotator());
	}
}

void APOIActor::UpdateEditorWysiwygPreviewTransform()
{
	UpdateMarkerWorldTransform();
}

void APOIActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RefreshMarkerAppearance();
}

void APOIActor::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	MigrateLegacyFlatProperties();
	RefreshMarkerAppearance();
}

void APOIActor::PostLoad()
{
	Super::PostLoad();
	MigrateLegacyFlatProperties();
}

void APOIActor::MigrateLegacyFlatProperties()
{
	if (bLegacyFlatMigrated)
	{
		return;
	}

	// 图标/背景：旧资产仍写在扁平 MarkerIcon 上
	if (IsValid(MarkerIcon) && !IsValid(Display.MarkerIcon))
	{
		Display.MarkerIcon = MarkerIcon;
	}
	if (MarkerColor.A > KINDA_SMALL_NUMBER
		&& Display.MarkerColor.Equals(FLinearColor(0.15f, 0.75f, 1.f, 0.95f)))
	{
		Display.MarkerColor = MarkerColor;
	}
	if (!DisplayName.IsEmpty()
		&& Display.DisplayName.EqualTo(FText::FromString(TEXT("兴趣点"))))
	{
		Display.DisplayName = DisplayName;
	}
	if (!Subtitle.IsEmpty()
		&& (TextStyle.Subtitle.IsEmpty()
			|| TextStyle.Subtitle.EqualTo(FText::FromString(TEXT("副标题")))))
	{
		TextStyle.Subtitle = Subtitle;
	}
	if (!IconSize.IsNearlyZero() && Display.IconSize.Equals(FVector2D(36.f, 36.f)))
	{
		Display.IconSize = IconSize;
	}
	if (!WidgetDrawSize.IsNearlyZero() && Display.WidgetDrawSize.Equals(FVector2D(120.f, 96.f)))
	{
		Display.WidgetDrawSize = WidgetDrawSize;
	}
	if (ScreenHitRadius > KINDA_SMALL_NUMBER && FMath::IsNearlyEqual(Display.ScreenHitRadius, 40.f))
	{
		Display.ScreenHitRadius = ScreenHitRadius;
	}
	if (!SearchKeywords.IsEmpty() && Display.SearchKeywords.IsEmpty())
	{
		Display.SearchKeywords = SearchKeywords;
	}
	if (EditorPreviewScale > KINDA_SMALL_NUMBER
		&& FMath::IsNearlyEqual(Display.EditorPreviewScale, 0.35f))
	{
		Display.EditorPreviewScale = EditorPreviewScale;
	}
	if (MarkerFullSizeDistance > KINDA_SMALL_NUMBER
		&& (FMath::IsNearlyEqual(Display.MarkerFullSizeDistance, 1500.f)
			|| FMath::IsNearlyEqual(Display.MarkerFullSizeDistance, 1600.f)))
	{
		Display.MarkerFullSizeDistance = MarkerFullSizeDistance;
	}
	if (MinMarkerScale > KINDA_SMALL_NUMBER
		&& (FMath::IsNearlyEqual(Display.MinMarkerScale, 0.5f)
			|| FMath::IsNearlyEqual(Display.MinMarkerScale, 0.4f)
			|| FMath::IsNearlyEqual(Display.MinMarkerScale, 0.3f)
			|| FMath::IsNearlyEqual(Display.MinMarkerScale, 0.2f)))
	{
		Display.MinMarkerScale = MinMarkerScale;
	}
	// 飞停满尺寸：参考距离对齐默认飞向臂长；远处保底 20%
	if (FMath::IsNearlyEqual(Display.MarkerFullSizeDistance, 1500.f, 1.f))
	{
		Display.MarkerFullSizeDistance = 1600.f;
	}
	if (FMath::IsNearlyEqual(Display.MinMarkerScale, 0.5f, 0.01f)
		|| FMath::IsNearlyEqual(Display.MinMarkerScale, 0.4f, 0.01f)
		|| FMath::IsNearlyEqual(Display.MinMarkerScale, 0.3f, 0.01f))
	{
		Display.MinMarkerScale = 0.2f;
	}
	// 旧默认 Max=1/10 会压制近处跟随放大；抬到宽松值（现已不再用于缩放计算）
	if (Display.MaxMarkerScale < 50.f)
	{
		Display.MaxMarkerScale = 50.f;
	}
	// 旧 World 基数（0.35 / 0.5）相对原先 Screen 标签过小，抬到屏幕对齐值
	if (FMath::IsNearlyEqual(Display.WysiwygRuntimeWorldScale, 0.35f, 0.02f)
		|| FMath::IsNearlyEqual(Display.WysiwygRuntimeWorldScale, 0.5f, 0.02f))
	{
		Display.WysiwygRuntimeWorldScale = POIMarkerScreenMatchWorldScale;
	}

	// bool：旧资产若改过，无法与默认区分；图标显示关键的仍迁移（以旧字段为准当图标存在时）
	if (IsValid(MarkerIcon) || IsValid(Display.MarkerIcon))
	{
		Display.bShowIcon = bShowIcon;
		Display.bShowLabel = bShowLabel;
	}
	Display.bEditorWysiwygPreview = bEditorWysiwygPreview;

	if (PreferredArmLength > KINDA_SMALL_NUMBER
		&& (FMath::IsNearlyEqual(Camera.PreferredArmLength, 500.f)
			|| FMath::IsNearlyEqual(Camera.PreferredArmLength, 1600.f)))
	{
		Camera.PreferredArmLength = PreferredArmLength;
	}
	// 旧默认 500 飞得过近（截图2）；抬到开阔俯瞰距离（截图1）
	if (FMath::IsNearlyEqual(Camera.PreferredArmLength, 500.f, 1.f))
	{
		Camera.PreferredArmLength = 1600.f;
	}
	if (FlyInStyle != EPOIFlyInStyle::UseCameraDefault
		&& Camera.FlyInStyle == EPOIFlyInStyle::StraightThenArc)
	{
		Camera.FlyInStyle = FlyInStyle;
	}
	if (FlyInDuration >= 0.f && FMath::IsNearlyZero(Camera.FlyInDuration))
	{
		Camera.FlyInDuration = FlyInDuration;
	}
	if (FlyStraightPortion > KINDA_SMALL_NUMBER
		&& FMath::IsNearlyEqual(Camera.FlyStraightPortion, 0.75f))
	{
		Camera.FlyStraightPortion = FlyStraightPortion;
	}
	if (FlyArcLateralFactor > KINDA_SMALL_NUMBER
		&& FMath::IsNearlyEqual(Camera.FlyArcLateralFactor, 1.1f))
	{
		Camera.FlyArcLateralFactor = FlyArcLateralFactor;
	}
	if (FlyArcHeightFactor > KINDA_SMALL_NUMBER
		&& FMath::IsNearlyEqual(Camera.FlyArcHeightFactor, 0.15f))
	{
		Camera.FlyArcHeightFactor = FlyArcHeightFactor;
	}

	if (PowerType != EPowerPOIType::Generic && Power.PowerType == EPowerPOIType::Generic)
	{
		Power.PowerType = PowerType;
	}
	if (PowerStatus != EPowerPOIStatus::Unknown && Power.PowerStatus == EPowerPOIStatus::Normal)
	{
		Power.PowerStatus = PowerStatus;
	}
	if (!DeviceId.IsEmpty() && Power.DeviceId.IsEmpty())
	{
		Power.DeviceId = DeviceId;
	}
	if (!AssetCode.IsEmpty() && Power.AssetCode.IsEmpty())
	{
		Power.AssetCode = AssetCode;
	}
	if (!VoltageLevel.IsEmpty() && Power.VoltageLevel == TEXT("10kV"))
	{
		Power.VoltageLevel = VoltageLevel;
	}
	if (!StationName.IsEmpty() && Power.StationName.IsEmpty())
	{
		Power.StationName = StationName;
	}
	if (!BayName.IsEmpty() && Power.BayName.IsEmpty())
	{
		Power.BayName = BayName;
	}
	if (!FeederName.IsEmpty() && Power.FeederName.IsEmpty())
	{
		Power.FeederName = FeederName;
	}
	if (RatedCapacityKVA >= 0.f && FMath::IsNearlyZero(Power.RatedCapacityKVA))
	{
		Power.RatedCapacityKVA = RatedCapacityKVA;
	}
	if (LoadPercent >= 0.f && FMath::IsNearlyZero(Power.LoadPercent))
	{
		Power.LoadPercent = LoadPercent;
	}
	if (!PowerRemark.IsEmpty() && Power.PowerRemark.IsEmpty())
	{
		Power.PowerRemark = PowerRemark;
	}
	Power.bEnergized = bEnergized;

	// 清空扁平字段，避免再次保存时双份数据干扰
	MarkerIcon = nullptr;
	MarkerColor = FLinearColor(0.f, 0.f, 0.f, 0.f);
	DisplayName = FText::GetEmpty();
	Subtitle = FText::GetEmpty();
	IconSize = FVector2D::ZeroVector;
	WidgetDrawSize = FVector2D::ZeroVector;
	ScreenHitRadius = 0.f;
	SearchKeywords.Reset();
	EditorPreviewScale = 0.f;
	MarkerFullSizeDistance = 0.f;
	MinMarkerScale = 0.f;
	MaxMarkerScale = 0.f;
	PreferredArmLength = 0.f;
	FlyInDuration = -1.f;
	FlyStraightPortion = 0.f;
	FlyArcLateralFactor = 0.f;
	FlyArcHeightFactor = 0.f;
	DeviceId.Reset();
	AssetCode.Reset();
	VoltageLevel.Reset();
	StationName.Reset();
	BayName.Reset();
	FeederName.Reset();
	RatedCapacityKVA = -1.f;
	LoadPercent = -1.f;
	PowerRemark.Reset();

	bLegacyFlatMigrated = true;
}

void APOIActor::BeginPlay()
{
	Super::BeginPlay();
	MigrateLegacyFlatProperties();
	SetActorTickEnabled(true);
	CurrentMarkerScale = 1.f;
	bMarkerHiddenForWebOverlay = false;
	RegisterDeviceIdWithUDT();
	BindMarkerOwnerPlayer();
	RefreshMarkerAppearance();
	UpdateMarkerWorldTransform();
	bHiddenByMarkerFilter = false;
	ApplySceneVisibility();
}

void APOIActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnregisterDeviceIdFromUDT();
	Super::EndPlay(EndPlayReason);
}

void APOIActor::RegisterDeviceIdWithUDT()
{
	UnregisterDeviceIdFromUDT();

	const FString& IdStr = Power.DeviceId;
	if (IdStr.IsEmpty())
	{
		return;
	}

	UUDTCommunicationSubsystem* UDT = nullptr;
	if (UGameInstance* GI = GetGameInstance())
	{
		UDT = GI->GetSubsystem<UUDTCommunicationSubsystem>();
	}
	if (!UDT)
	{
		UDT = UUDTCommunicationSubsystem::Get();
	}
	if (!UDT || !UDT->GetRegistry())
	{
		return;
	}

	RegisteredDeviceId = FName(*IdStr);
	UDT->GetRegistry()->RegisterActor(RegisteredDeviceId, this);

	// 资产编码不同则再挂一个别名，便于资产系统推送
	if (!Power.AssetCode.IsEmpty() && !Power.AssetCode.Equals(IdStr, ESearchCase::IgnoreCase))
	{
		UDT->GetRegistry()->RegisterActor(FName(*Power.AssetCode), this);
	}
}

void APOIActor::UnregisterDeviceIdFromUDT()
{
	if (RegisteredDeviceId.IsNone())
	{
		return;
	}

	UUDTCommunicationSubsystem* UDT = nullptr;
	if (UGameInstance* GI = GetGameInstance())
	{
		UDT = GI->GetSubsystem<UUDTCommunicationSubsystem>();
	}
	if (!UDT)
	{
		UDT = UUDTCommunicationSubsystem::Get();
	}
	if (UDT && UDT->GetRegistry())
	{
		UDT->GetRegistry()->Unregister(RegisteredDeviceId);
		if (!Power.AssetCode.IsEmpty())
		{
			UDT->GetRegistry()->Unregister(FName(*Power.AssetCode));
		}
	}
	RegisteredDeviceId = NAME_None;
}

void APOIActor::ApplyRuntimePowerUpdate(
	EPowerPOIStatus NewStatus,
	bool bNewEnergized,
	float NewLoadPercent,
	bool bUpdateSubtitle,
	const FString& NewSubtitle)
{
	Power.PowerStatus = NewStatus;
	Power.bEnergized = bNewEnergized;
	if (NewLoadPercent >= 0.f)
	{
		Power.LoadPercent = NewLoadPercent;
	}
	if (bUpdateSubtitle)
	{
		TextStyle.Subtitle = FText::FromString(NewSubtitle);
		TextStyle.bShowSubtitle = !NewSubtitle.IsEmpty();
	}
	if (ShouldBobForStatus(NewStatus) && Power.StatusBobAmplitude > KINDA_SMALL_NUMBER)
	{
		// 推送后立刻抬起一截，避免等下一帧 Tick 才看得见
		MarkerBobPhase = UE_PI * 0.5f;
		MarkerBobOffsetZ = Power.StatusBobAmplitude;
	}
	else
	{
		MarkerBobPhase = 0.f;
		MarkerBobOffsetZ = 0.f;
	}
	SetActorTickEnabled(true);
	if (MarkerWidget)
	{
		MarkerWidget->SetMobility(EComponentMobility::Movable);
		MarkerWidget->SetComponentTickEnabled(true);
	}
	RefreshMarkerAppearance();
	ApplyMarkerBobLocation();
	if (MarkerWidget)
	{
		MarkerWidget->RequestRenderUpdate();
		MarkerWidget->RequestRedraw();
	}
}

bool APOIActor::ShouldBobForStatus(EPowerPOIStatus Status)
{
	return Status == EPowerPOIStatus::Alarm
		|| Status == EPowerPOIStatus::Fault
		|| Status == EPowerPOIStatus::Maintenance
		|| Status == EPowerPOIStatus::Offline;
}

void APOIActor::ApplyMarkerBobLocation()
{
	if (!MarkerWidget)
	{
		return;
	}
	// 相对 Root 的世界向上（脚点不动）；不乘子组件 Scale，避免幅度被压成看不见
	MarkerWidget->SetRelativeLocation(FVector(0.f, 0.f, MarkerBobOffsetZ));
}

void APOIActor::UpdateMarkerStatusBob(float DeltaTime)
{
	if (!MarkerWidget)
	{
		return;
	}

	if (ShouldBobForStatus(Power.PowerStatus) && Power.StatusBobAmplitude > KINDA_SMALL_NUMBER)
	{
		const float Freq = FMath::Max(Power.StatusBobFrequency, 0.1f);
		MarkerBobPhase += DeltaTime * Freq * (2.f * UE_PI);
		if (MarkerBobPhase > 2.f * UE_PI)
		{
			MarkerBobPhase = FMath::Fmod(MarkerBobPhase, 2.f * UE_PI);
		}
		MarkerBobOffsetZ = FMath::Sin(MarkerBobPhase) * Power.StatusBobAmplitude;
	}
	else
	{
		MarkerBobOffsetZ = FMath::FInterpTo(MarkerBobOffsetZ, 0.f, DeltaTime, 10.f);
		if (FMath::Abs(MarkerBobOffsetZ) < 0.05f)
		{
			MarkerBobOffsetZ = 0.f;
		}
	}

	ApplyMarkerBobLocation();
}

void APOIActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!MarkerWidget)
	{
		return;
	}

	if (!ShouldShowMarkerInScene())
	{
		if (MarkerWidget->IsVisible() || !MarkerWidget->bHiddenInGame)
		{
			MarkerWidget->SetVisibility(false);
			MarkerWidget->SetHiddenInGame(true);
		}
		return;
	}

	// 防止运行中被其它逻辑藏掉
	if (!MarkerWidget->IsVisible() || MarkerWidget->bHiddenInGame)
	{
		MarkerWidget->SetVisibility(true);
		MarkerWidget->SetHiddenInGame(false);
	}

	// World：持续朝向相机并刷新
	if (MarkerWidget->GetWidgetSpace() == EWidgetSpace::World)
	{
		// 轨道拖拽时降频朝向刷新，避免大量 Widget 组件每帧改 Transform 卡顿
		const bool bOrbitBusy = ABPC_Pawn::IsAnyOrbitInteractionBusy(GetWorld());
		if (!bOrbitBusy || (GFrameCounter % 3 == 0))
		{
			UpdateMarkerWorldTransform();
		}
	}
	else if (!ABPC_Pawn::IsAnyOrbitInteractionBusy(GetWorld()) || (GFrameCounter % 3 == 0))
	{
		UpdateMarkerDistanceScale();
	}

	if (!ABPC_Pawn::IsAnyOrbitInteractionBusy(GetWorld()))
	{
		UpdateMarkerStatusBob(DeltaTime);
	}
}

#if WITH_EDITOR
bool APOIActor::ShouldTickIfViewportsOnly() const
{
	// 流送关卡编辑器时也要 Tick，否则朝向/RT 不更新，网页上看不见或侧面空白
	return true;
}

void APOIActor::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	RefreshMarkerAppearance();
}

void APOIActor::PostEditChangeChainProperty(FPropertyChangedChainEvent& PropertyChangedEvent)
{
	Super::PostEditChangeChainProperty(PropertyChangedEvent);
	// 嵌套 Display/TextStyle 字段在细节面板拖动时走 Chain，保证场景与预览同步
	RefreshMarkerAppearance();
}
#endif

void APOIActor::UpdateMarkerDistanceScale()
{
	if (!MarkerWidget || MarkerWidget->GetWidgetSpace() != EWidgetSpace::Screen)
	{
		return;
	}

	FVector CamLoc;
	if (!TryGetPreviewCameraLocation(CamLoc))
	{
		return;
	}

	const float Scale = ComputeMarkerDistanceScale(CamLoc);
	if (FMath::IsNearlyEqual(Scale, CurrentMarkerScale, 0.005f))
	{
		return;
	}

	CurrentMarkerScale = Scale;
	if (UPOIMarkerWidget* Marker = Cast<UPOIMarkerWidget>(MarkerWidget->GetWidget()))
	{
		Marker->SetVisualScale(CurrentMarkerScale);
	}
	else
	{
		RefreshMarkerAppearance();
		return;
	}
	MarkerWidget->RequestRedraw();
}

float APOIActor::GetPreferredArmLength_Implementation() const
{
	return Camera.PreferredArmLength;
}

AActor* APOIActor::GetAssociatedModel() const
{
	return IsValid(Display.AssociatedModel) ? Display.AssociatedModel.Get() : nullptr;
}

bool APOIActor::TryGetAssociatedModelBounds(FBox& OutBox) const
{
	OutBox.Init();
	AActor* Model = GetAssociatedModel();
	if (!Model)
	{
		return false;
	}

	FBox Box = Model->GetComponentsBoundingBox(true);
	if (!Box.IsValid)
	{
		const FVector Loc = Model->GetActorLocation();
		Box = FBox(Loc - FVector(50.f), Loc + FVector(50.f));
	}

	const FVector Ext = Box.GetExtent();
	if (Ext.GetMax() < 1.f)
	{
		return false;
	}

	OutBox = Box;
	return true;
}

float APOIActor::GetScaledScreenHitRadius() const
{
	// 兼容旧接口：粗略值；真正命中以 GetMarkerScreenHit 投影为准
	const float Scale = FMath::Max(CurrentMarkerScale, Display.MinMarkerScale);
	const float ByWidget = 0.5f * FVector2D(Display.WidgetDrawSize * Scale).Size();
	return FMath::Max(Display.ScreenHitRadius * Scale, ByWidget);
}

FVector APOIActor::GetMarkerWorldPickCenter() const
{
	if (MarkerWidget && MarkerWidget->GetWidgetSpace() == EWidgetSpace::World)
	{
		const FBoxSphereBounds Bounds = MarkerWidget->CalcBounds(MarkerWidget->GetComponentTransform());
		return Bounds.Origin;
	}

	FVector CamLoc = GetActorLocation() + FVector(-Display.MarkerFullSizeDistance, 0.f, 0.f);
	TryGetPreviewCameraLocation(CamLoc);
	const float Scale = ComputeMarkerDistanceScale(CamLoc);
	// Screen 标签画在脚点上方：用半高估算拾取中心
	const float HalfH = FMath::Max(Display.WidgetDrawSize.Y, 40.f) * Scale * 0.5f;
	return GetActorLocation() + FVector(0.f, 0.f, HalfH);
}

bool APOIActor::TryCursorHit(const APlayerController* PC, const FVector2D& ScreenPos, float& OutScore) const
{
	OutScore = TNumericLimits<float>::Max();
	if (!PC)
	{
		return false;
	}

	// 通道 1：屏幕像素圆（与所见标签对齐）
	FVector2D HitCenter;
	float HitRadius = 0.f;
	if (GetMarkerScreenHit(PC, HitCenter, HitRadius))
	{
		const float DistSq = FVector2D::DistSquared(ScreenPos, HitCenter);
		const float R = FMath::Max(HitRadius, 16.f);
		if (DistSq <= R * R)
		{
			OutScore = DistSq;
			return true;
		}
	}

	// 通道 2：世界射线角半径（出流分辨率/DPR 与鼠标坐标不一致时仍可命中）
	FVector WorldOrigin, WorldDir;
	if (!PC->DeprojectScreenPositionToWorld(ScreenPos.X, ScreenPos.Y, WorldOrigin, WorldDir))
	{
		return false;
	}
	WorldDir = WorldDir.GetSafeNormal();
	if (WorldDir.IsNearlyZero())
	{
		return false;
	}

	const FVector MarkerCenter = GetMarkerWorldPickCenter();
	const float Along = FVector::DotProduct(MarkerCenter - WorldOrigin, WorldDir);
	if (Along < 50.f)
	{
		return false;
	}

	const FVector Closest = WorldOrigin + WorldDir * Along;
	const float Dist3DSq = FVector::DistSquared(Closest, MarkerCenter);

	int32 ViewX = 1920;
	int32 ViewY = 1080;
	PC->GetViewportSize(ViewX, ViewY);
	const float FOVDeg = (PC->PlayerCameraManager)
		? PC->PlayerCameraManager->GetFOVAngle()
		: 90.f;
	const float PixelR = FMath::Max(GetScaledScreenHitRadius(), 56.f);
	const float WorldR = Along
		* FMath::Tan(FMath::DegreesToRadians(FOVDeg * 0.5f))
		* (2.f * PixelR / FMath::Max(static_cast<float>(ViewY), 1.f));
	const float AcceptR = FMath::Max(WorldR, 120.f);
	if (Dist3DSq <= AcceptR * AcceptR)
	{
		// 与屏幕分数同量级：用归一化距离，便于和通道 1 比较
		OutScore = Dist3DSq / FMath::Max(AcceptR * AcceptR, 1.f) * 10000.f;
		return true;
	}

	return false;
}

bool APOIActor::GetMarkerScreenHit(const APlayerController* PC, FVector2D& OutCenter, float& OutRadius) const
{
	OutCenter = FVector2D::ZeroVector;
	OutRadius = 0.f;
	if (!PC || !MarkerWidget)
	{
		return false;
	}

	// Screen：每次按当前相机重算缩放，避免 Tick 未跑导致半径为 0/错位
	if (MarkerWidget->GetWidgetSpace() == EWidgetSpace::Screen)
	{
		FVector2D AnchorScreen;
		if (!PC->ProjectWorldLocationToScreen(GetActorLocation(), AnchorScreen, true))
		{
			return false;
		}
		FVector CamLoc = GetActorLocation();
		TryGetPreviewCameraLocation(CamLoc);
		const float Scale = ComputeMarkerDistanceScale(CamLoc);
		const FVector2D DrawSize = Display.WidgetDrawSize * Scale;
		const FVector2D Pivot = MarkerWidget->GetPivot();
		OutCenter = AnchorScreen + (FVector2D(0.5f, 0.5f) - Pivot) * DrawSize;
		OutRadius = FMath::Max(0.5f * DrawSize.Size(), Display.ScreenHitRadius * Scale) * 1.15f;
		return OutRadius > 0.f;
	}

	/**
	 * World 标签：屏幕命中必须投影 3D 四角。
	 * 局部布局与 UWidgetComponent::CalcBounds 一致（Y=宽、Z=高，Pivot 钉点）。
	 */
	const FVector2D DrawSize = MarkerWidget->GetDrawSize();
	if (DrawSize.X < KINDA_SMALL_NUMBER || DrawSize.Y < KINDA_SMALL_NUMBER)
	{
		return false;
	}

	const FVector2D Pivot = MarkerWidget->GetPivot();
	const FVector LocalOrigin(
		0.5f,
		-(DrawSize.X * 0.5f) + (DrawSize.X * Pivot.X),
		-(DrawSize.Y * 0.5f) + (DrawSize.Y * Pivot.Y));
	const FVector LocalExtent(0.f, DrawSize.X * 0.5f, DrawSize.Y * 0.5f);

	const FVector LocalCorners[4] = {
		LocalOrigin + FVector(0.f, -LocalExtent.Y, -LocalExtent.Z),
		LocalOrigin + FVector(0.f, LocalExtent.Y, -LocalExtent.Z),
		LocalOrigin + FVector(0.f, LocalExtent.Y, LocalExtent.Z),
		LocalOrigin + FVector(0.f, -LocalExtent.Y, LocalExtent.Z),
	};

	const FTransform& TM = MarkerWidget->GetComponentTransform();
	FVector2D ScreenMin(TNumericLimits<float>::Max(), TNumericLimits<float>::Max());
	FVector2D ScreenMax(TNumericLimits<float>::Lowest(), TNumericLimits<float>::Lowest());
	int32 NumProjected = 0;

	for (const FVector& LocalCorner : LocalCorners)
	{
		FVector2D ScreenPt;
		if (!PC->ProjectWorldLocationToScreen(TM.TransformPosition(LocalCorner), ScreenPt, true))
		{
			continue;
		}
		ScreenMin.X = FMath::Min(ScreenMin.X, ScreenPt.X);
		ScreenMin.Y = FMath::Min(ScreenMin.Y, ScreenPt.Y);
		ScreenMax.X = FMath::Max(ScreenMax.X, ScreenPt.X);
		ScreenMax.Y = FMath::Max(ScreenMax.Y, ScreenPt.Y);
		++NumProjected;
	}

	if (NumProjected < 2)
	{
		return false;
	}

	OutCenter = (ScreenMin + ScreenMax) * 0.5f;
	const FVector2D HalfSize = (ScreenMax - ScreenMin) * 0.5f;
	// 外接圆半径，略放大便于点中竖条标签
	OutRadius = FMath::Max(HalfSize.Size(), Display.ScreenHitRadius * 0.25f) * 1.08f;
	return OutRadius > 0.f;
}

FString APOIActor::GetPowerTypeDisplayName() const
{
	const UEnum* Enum = StaticEnum<EPowerPOIType>();
	return Enum ? Enum->GetDisplayNameTextByValue(static_cast<int64>(Power.PowerType)).ToString() : TEXT("通用");
}

FString APOIActor::GetPowerStatusDisplayName() const
{
	const UEnum* Enum = StaticEnum<EPowerPOIStatus>();
	return Enum ? Enum->GetDisplayNameTextByValue(static_cast<int64>(Power.PowerStatus)).ToString() : TEXT("未知");
}

FString APOIActor::BuildSubtitleLine() const
{
	if (!TextStyle.bShowSubtitle)
	{
		return FString();
	}
	if (!TextStyle.Subtitle.IsEmpty())
	{
		return TextStyle.Subtitle.ToString();
	}
	return TEXT("副标题");
}

FString APOIActor::BuildSearchBlob() const
{
	return FString::Join(TArray<FString>{
		Display.DisplayName.ToString(),
		TextStyle.Subtitle.ToString(),
		Display.SearchKeywords,
		GetName(),
		GetActorLabel(),
		GetPowerTypeDisplayName(),
		GetPowerStatusDisplayName(),
		Power.DeviceId,
		Power.AssetCode,
		Power.VoltageLevel,
		Power.StationName,
		Power.BayName,
		Power.FeederName,
		Power.PowerRemark
	}, TEXT(" "));
}

namespace
{
	static const TArray<FString> GKnownMarkerLayers = {
		TEXT("视频"),
		TEXT("动环"),
		TEXT("消防"),
		TEXT("安防"),
		TEXT("在线监测")
	};

	static bool BlobContainsAny(const FString& Blob, const TArray<FString>& Keys)
	{
		for (const FString& Key : Keys)
		{
			if (!Key.IsEmpty() && Blob.Contains(Key, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	}

	static void AddLayerIfMissing(TArray<FString>& Layers, const FString& Layer)
	{
		if (!Layer.IsEmpty())
		{
			Layers.AddUnique(Layer);
		}
	}
}

TArray<FString> APOIActor::GetMarkerCategoryOptions()
{
	return UPOIMarkerCategorySettings::GetCategoryList();
}

TArray<FString> APOIActor::GetEffectiveMarkerLayers() const
{
	// 避免命名 Layers：会遮蔽 AActor::Layers
	TArray<FString> MarkerLayerNames;

	// 优先使用编辑器手动指定的业务类别
	const FString ManualCategory = MarkerCategory.TrimStartAndEnd();
	if (!ManualCategory.IsEmpty())
	{
		AddLayerIfMissing(MarkerLayerNames, ManualCategory);
		return MarkerLayerNames;
	}

	for (const FName& Tag : Tags)
	{
		const FString TagStr = Tag.ToString();
		if (GKnownMarkerLayers.Contains(TagStr))
		{
			AddLayerIfMissing(MarkerLayerNames, TagStr);
		}
	}
	{
		const TArray<FString> ConfigCats = UPOIMarkerCategorySettings::GetCategoryList();
		for (const FName& Tag : Tags)
		{
			const FString TagStr = Tag.ToString();
			if (ConfigCats.Contains(TagStr))
			{
				AddLayerIfMissing(MarkerLayerNames, TagStr);
			}
		}
	}

	const FString Blob = BuildSearchBlob();
	if (BlobContainsAny(Blob, { TEXT("视频"), TEXT("摄像"), TEXT("CAMERA"), TEXT("CCTV"), TEXT("监控"), TEXT("球机"), TEXT("枪机"), TEXT("IPC") }))
	{
		AddLayerIfMissing(MarkerLayerNames, TEXT("视频"));
	}
	if (BlobContainsAny(Blob, { TEXT("动环"), TEXT("环境监控"), TEXT("温湿度"), TEXT("空调"), TEXT("环控") }))
	{
		AddLayerIfMissing(MarkerLayerNames, TEXT("动环"));
	}
	if (BlobContainsAny(Blob, { TEXT("消防"), TEXT("火灾"), TEXT("烟感"), TEXT("喷淋"), TEXT("FIRE") }))
	{
		AddLayerIfMissing(MarkerLayerNames, TEXT("消防"));
	}
	if (BlobContainsAny(Blob, { TEXT("安防"), TEXT("门禁"), TEXT("周界"), TEXT("SECURITY"), TEXT("报警主机") }))
	{
		AddLayerIfMissing(MarkerLayerNames, TEXT("安防"));
	}
	if (BlobContainsAny(Blob, { TEXT("在线监测"), TEXT("在线监控"), TEXT("监测"), TEXT("传感器"), TEXT("MONITOR") }))
	{
		AddLayerIfMissing(MarkerLayerNames, TEXT("在线监测"));
	}

	// 自定义类别（厂房/变电站等）：名称或 Tag 含类别名即归入
	{
		const TArray<FString> ConfigCats = UPOIMarkerCategorySettings::GetCategoryList();
		for (const FString& Cat : ConfigCats)
		{
			if (!Cat.IsEmpty()
				&& !GKnownMarkerLayers.Contains(Cat)
				&& BlobContainsAny(Blob, { Cat }))
			{
				AddLayerIfMissing(MarkerLayerNames, Cat);
			}
		}
	}

	if (GetEffectiveMarkerKind() == EPOIMarkerKind::Camera)
	{
		AddLayerIfMissing(MarkerLayerNames, TEXT("视频"));
	}

	return MarkerLayerNames;
}

void APOIActor::ApplyMarkerLayerVisibilityToWorld(
	UWorld* World,
	const TMap<FString, bool>& LayerStates,
	bool bForceShowAll)
{
	if (!World)
	{
		UE_LOG(LogTemp, Warning, TEXT("[POI] Layer vis skipped: World is null"));
		return;
	}

	bool bAnyEnabled = false;
	bool bAllKnownEnabled = LayerStates.Num() > 0;
	for (const TPair<FString, bool>& Pair : LayerStates)
	{
		if (Pair.Value)
		{
			bAnyEnabled = true;
		}
		else
		{
			bAllKnownEnabled = false;
		}
	}
	if (bForceShowAll)
	{
		bAnyEnabled = true;
		bAllKnownEnabled = true;
	}

	int32 PoiCount = 0;
	int32 Shown = 0;
	int32 Hidden = 0;
	for (TActorIterator<APOIActor> It(World); It; ++It)
	{
		APOIActor* POI = *It;
		if (!IsValid(POI))
		{
			continue;
		}
		++PoiCount;

		// 默认显示；Web 勾选某类只切换该类 POI，不影响其它类 / 未归类
		bool bShow = true;
		if (bForceShowAll || bAllKnownEnabled)
		{
			bShow = true;
		}
		else if (!bAnyEnabled)
		{
			// 「隐藏所有」或全部取消：全部隐藏
			bShow = false;
		}
		else
		{
			const TArray<FString> POILayers = POI->GetEffectiveMarkerLayers();
			bool bBelongsToTrackedLayer = false;
			bool bMatchedEnabledLayer = false;
			for (const FString& Layer : POILayers)
			{
				if (const bool* bEnabled = LayerStates.Find(Layer))
				{
					bBelongsToTrackedLayer = true;
					if (*bEnabled)
					{
						bMatchedEnabledLayer = true;
						break;
					}
				}
			}
			if (bBelongsToTrackedLayer)
			{
				// 视频/厂房等：跟随对应复选框
				bShow = bMatchedEnabledLayer;
			}
			else
			{
				// 未归类：保持默认显示，不受「视频/厂房」勾选影响
				bShow = true;
			}
		}

		POI->SetHiddenByMarkerFilter(!bShow);
		if (bShow) { ++Shown; } else { ++Hidden; }
	}

	UE_LOG(LogTemp, Display,
		TEXT("[POI] Layer vis world=%s poi=%d any=%d all=%d force=%d shown=%d hidden=%d"),
		*World->GetName(), PoiCount,
		bAnyEnabled ? 1 : 0, bAllKnownEnabled ? 1 : 0, bForceShowAll ? 1 : 0, Shown, Hidden);

	if (UUDTCommunicationSubsystem* UDT = UUDTCommunicationSubsystem::Get())
	{
		UDT->PrintSceneLog(
			TEXT("POI"),
			FString::Printf(
				TEXT("图层标记 %s · POI%d · 显示%d · 隐藏%d"),
				bAllKnownEnabled ? TEXT("全部显示") : (bAnyEnabled ? TEXT("部分显示") : TEXT("全部隐藏")),
				PoiCount, Shown, Hidden),
			FLinearColor(0.4f, 0.9f, 1.f));
	}
}

void APOIActor::SetMarkerHiddenForWebOverlay(bool /*bHideForOverlay*/)
{
	bMarkerHiddenForWebOverlay = false;
	ApplySceneVisibility();
}

EPOIMarkerKind APOIActor::GetEffectiveMarkerKind() const
{
	if (MarkerKind == EPOIMarkerKind::Interest || MarkerKind == EPOIMarkerKind::Camera)
	{
		return MarkerKind;
	}

	FString Blob = GetActorLabel();
	Blob += TEXT(" ");
	Blob += GetName();
	Blob += TEXT(" ");
	Blob += Display.DisplayName.ToString();
	Blob += TEXT(" ");
	Blob += Display.SearchKeywords;
	Blob += TEXT(" ");
	Blob += Power.DeviceId;
	Blob += TEXT(" ");
	Blob += Power.PowerRemark;
	for (const FName& Tag : Tags)
	{
		Blob += TEXT(" ");
		Blob += Tag.ToString();
	}

	const FString U = Blob.ToUpper();
	if (U.Contains(TEXT("摄像"))
		|| U.Contains(TEXT("CAMERA"))
		|| U.Contains(TEXT("CCTV"))
		|| U.Contains(TEXT("监控"))
		|| U.Contains(TEXT("视频"))
		|| U.Contains(TEXT("球机"))
		|| U.Contains(TEXT("枪机"))
		|| U.Contains(TEXT("IPC"))
		|| U.Contains(TEXT("CAM_"))
		|| U.Contains(TEXT("_CAM"))
		|| U.Contains(TEXT("CAM")))
	{
		return EPOIMarkerKind::Camera;
	}
	return EPOIMarkerKind::Interest;
}

bool APOIActor::ShouldShowMarkerInScene() const
{
	return Display.bShowPOIInScene && !bHiddenByMarkerFilter;
}

void APOIActor::ApplySceneVisibility()
{
	if (!MarkerWidget)
	{
		return;
	}
	const bool bShow = ShouldShowMarkerInScene();
	MarkerWidget->SetVisibility(bShow);
	MarkerWidget->SetHiddenInGame(!bShow);
	if (PickSphere)
	{
		PickSphere->SetCollisionEnabled(bShow ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	}
}

void APOIActor::SetHiddenByMarkerFilter(bool bHideMarker)
{
	bHiddenByMarkerFilter = bHideMarker;
	ApplySceneVisibility();
}

void APOIActor::ApplyMarkerVisibilityToWorld(UWorld* World, bool bShowCamera, bool bShowInterest)
{
	if (!World)
	{
		return;
	}

	int32 Shown = 0;
	int32 Hidden = 0;
	int32 CamCount = 0;
	int32 InterestCount = 0;
	for (TActorIterator<APOIActor> It(World); It; ++It)
	{
		APOIActor* POI = *It;
		if (!IsValid(POI))
		{
			continue;
		}
		const EPOIMarkerKind Kind = POI->GetEffectiveMarkerKind();
		const bool bIsCamera = (Kind == EPOIMarkerKind::Camera);
		if (bIsCamera) { ++CamCount; } else { ++InterestCount; }
		const bool bShow = bIsCamera ? bShowCamera : bShowInterest;
		POI->SetHiddenByMarkerFilter(!bShow);
		if (bShow) { ++Shown; } else { ++Hidden; }
	}

	UE_LOG(LogTemp, Display,
		TEXT("[POI] Marker vis cam=%d interest=%d (camN=%d intN=%d) shown=%d hidden=%d"),
		bShowCamera ? 1 : 0, bShowInterest ? 1 : 0, CamCount, InterestCount, Shown, Hidden);

	if (UUDTCommunicationSubsystem* UDT = UUDTCommunicationSubsystem::Get())
	{
		UDT->PrintSceneLog(
			TEXT("POI"),
			FString::Printf(
				TEXT("标记显隐 摄像%s 兴趣%s · 显示%d · 隐藏%d（摄像%d/兴趣%d）"),
				bShowCamera ? TEXT("开") : TEXT("关"),
				bShowInterest ? TEXT("开") : TEXT("关"),
				Shown, Hidden, CamCount, InterestCount),
			FLinearColor(0.4f, 0.9f, 1.f));
	}
}

void APOIActor::ApplyMarkerKindFilterToWorld(UWorld* World, FName FilterType)
{
	const FString Filter = FilterType.ToString().ToUpper();
	const bool bShowAll = Filter.IsEmpty()
		|| Filter == TEXT("ALL")
		|| Filter == TEXT("SHOW_ALL")
		|| Filter == TEXT("NONE");
	const bool bCameraOnly = Filter == TEXT("CAMERA") || Filter == TEXT("CAM");
	const bool bInterestOnly = Filter == TEXT("INTEREST") || Filter == TEXT("POI") || Filter == TEXT("POINT");

	bool bShowCamera = true;
	bool bShowInterest = true;
	if (bCameraOnly)
	{
		bShowCamera = true;
		bShowInterest = false;
	}
	else if (bInterestOnly)
	{
		bShowCamera = false;
		bShowInterest = true;
	}
	else if (!bShowAll)
	{
		// 未知类型：保持全显示
		bShowCamera = true;
		bShowInterest = true;
	}

	ApplyMarkerVisibilityToWorld(World, bShowCamera, bShowInterest);
}

UTexture2D* APOIActor::ResolveMarkerIconForStatus(EPowerPOIStatus InStatus) const
{
	UTexture2D* StatusIcon = nullptr;
	switch (InStatus)
	{
	case EPowerPOIStatus::Alarm:
		StatusIcon = StatusIcons.AlarmIcon;
		break;
	case EPowerPOIStatus::Fault:
		StatusIcon = StatusIcons.FaultIcon;
		break;
	case EPowerPOIStatus::Maintenance:
		StatusIcon = StatusIcons.MaintenanceIcon;
		break;
	case EPowerPOIStatus::Offline:
		StatusIcon = StatusIcons.OfflineIcon;
		break;
	default:
		// 正常 / 未知：始终用默认 POI 图标
		break;
	}

	return IsValid(StatusIcon) ? StatusIcon : Display.MarkerIcon.Get();
}

void APOIActor::RefreshMarkerAppearance()
{
	if (!MarkerWidget)
	{
		return;
	}

	ConfigureMarkerSpace();

	const FVector2D SafeDraw(
		FMath::Max(Display.WidgetDrawSize.X, 32.f),
		FMath::Max(Display.WidgetDrawSize.Y, 32.f));
	const FVector2D SafeIcon(
		FMath::Max(Display.IconSize.X, 8.f),
		FMath::Max(Display.IconSize.Y, 8.f));
	const FVector2D RenderDrawSize = SafeDraw * POIMarkerRenderDpi;
	const FVector2D RenderIconSize = SafeIcon * POIMarkerRenderDpi;
	const FPOIMarkerTextStyle RenderTextStyle =
		MakeDpiScaledTextStyle(TextStyle, POIMarkerRenderDpi);

	MarkerWidget->SetDrawSize(RenderDrawSize);
	MarkerWidget->SetWidgetClass(UPOIMarkerWidget::StaticClass());
	MarkerWidget->InitWidget();

	if (UPOIMarkerWidget* Marker = Cast<UPOIMarkerWidget>(MarkerWidget->GetWidget()))
	{
		Marker->ApplyAppearance(
			Display.DisplayName,
			ResolveMarkerIconForStatus(Power.PowerStatus),
			Display.MarkerColor,
			RenderIconSize,
			Display.bShowLabel,
			Display.bShowIcon,
			Power.PowerStatus,
			RenderTextStyle,
			true);
		Marker->SetVisualScale(1.f);
	}

	UpdateMarkerWorldTransform();
	BindMarkerOwnerPlayer();
	bMarkerHiddenForWebOverlay = false;
	ApplySceneVisibility();
	MarkerWidget->RequestRenderUpdate();
	MarkerWidget->RequestRedraw();
}

