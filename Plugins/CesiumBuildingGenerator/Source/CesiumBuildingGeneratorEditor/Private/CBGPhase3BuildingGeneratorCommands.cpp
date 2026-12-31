#include "CesiumBuildingGeneratorEditor.h"
#include "FCBGBuildingRegistry.h"
#include "CBGBuildingMeshBuilder.h"
#include "CBGMockData.h"
#include "CBGPreviewWorld.h"
#include "CBGSplitCatalog.h"
#include "CBGTilesetScanTypes.h"
#include "CBGTilesetScanner.h"
#include "CesiumBuildingGenerator.h"
#include "Cesium3DTileset.h"
#include "CesiumGeoreference.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Containers/Ticker.h"
#include "DrawDebugHelpers.h"
#include "Editor.h"
#include "EditorViewportClient.h"
#include "LevelEditorViewport.h"
#include "Engine/Engine.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogCesiumBuildingGeneratorPhase3, Log, All);

static FAutoConsoleCommand CBGPhase3BuildCommand(
	TEXT("CBG.Phase3.Build"),
	TEXT("Build Phase 3 building registry entries from a Cesium tileset scan. Usage: CBG.Phase3.Build [quit]"),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		UWorld* World = GEditor->GetEditorWorldContext().World();
		const FCBGTilesetScanReport Report = FCBGTilesetScanner::ScanWorld(World, nullptr);
		TArray<FCBGBuildingRecord> Built = FCBGBuildingRegistry::BuildFromScan(Report);
		int32 Registered = 0;
		for (const FCBGBuildingRecord& Record : Built)
		{
			FCBGBuildingRegistry::RegisterBuilding(Record);
			++Registered;
		}
		UE_LOG(LogCesiumBuildingGeneratorPhase3, Display,
			TEXT("[Phase3] registry built from scan: scanned=%d entries=%d registered=%d status=%d feat=%lld"),
			Report.LoadedTileCount,
			Built.Num(),
			Registered,
			static_cast<int32>(Report.Status),
			Report.TotalFeatureIdsReported);
		if (Args.Num() > 0 && Args[0].Equals(TEXT("quit"), ESearchCase::IgnoreCase))
		{
			if (GEngine)
			{
				GEngine->Exec(nullptr, TEXT("QUIT_EDITOR"));
			}
		}
	})
	);

static FAutoConsoleCommand CBGB030ApplyCommand(
	TEXT("CBG.B030.Apply"),
	TEXT("Generate and apply the dynamic B030_Base mesh to the B030 preview actor. Usage: CBG.B030.Apply [quit]"),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		if (!World)
		{
			UE_LOG(LogCesiumBuildingGeneratorPhase3, Error, TEXT("[B030] no editor world"));
			return;
		}

		TArray<FCBGBuildingRecord> Buildings = FCBGMockData::BuildCity();
		FCBGBuildingRecord* Record = Buildings.FindByPredicate(
			[](const FCBGBuildingRecord& B) { return B.Id == TEXT("B030"); });
		if (!Record)
		{
			UE_LOG(LogCesiumBuildingGeneratorPhase3, Error, TEXT("[B030] record not found in mock city"));
			return;
		}

		FCBGPreviewWorld Preview;
		Preview.EnsurePreviewActors(World, Buildings, 3.6f);
		AActor* Actor = Preview.FindActor(Record->Id);
		if (!Actor)
		{
			UE_LOG(LogCesiumBuildingGeneratorPhase3, Error, TEXT("[B030] preview actor not found"));
			return;
		}

		const FCBGBuildingMeshStats Stats =
			FCBGBuildingMeshBuilder::ApplyToActor(Actor, *Record, 3.6f);
		UE_LOG(LogCesiumBuildingGeneratorPhase3, Display,
			TEXT("[B030] applied=%d component=%s size=%.2fx%.2fx%.2f m verts=%d tris=%d msg=%s actor=%s"),
			Stats.bSuccess ? 1 : 0,
			*Stats.ComponentName,
			Stats.SizeMeters.X,
			Stats.SizeMeters.Y,
			Stats.SizeMeters.Z,
			Stats.VertexCount,
			Stats.TriangleCount,
			*Stats.Message,
			*Actor->GetActorLabel());

		if (Args.Num() > 0 && Args[0].Equals(TEXT("quit"), ESearchCase::IgnoreCase))
		{
			if (GEngine)
			{
				GEngine->Exec(nullptr, TEXT("QUIT_EDITOR"));
			}
		}
	})
	);

// ---------------------------------------------------------------------------
// CBG.Extract.Verify
//
// 用离线 b3dm 解析/聚类得到的建筑清单（Tools/CBGExtraction/validate_extraction.py
// 导出的 cesium_buildings.json）在真实 UE 场景中做坐标与对齐验证：
//   lon/lat/alt --CesiumGeoreference--> Unreal 世界坐标
//   -> 绘制持久调试盒（按真实足迹 W/D/H + yaw）
//   -> 视口相机飞到焦点建筑，等待 Tileset 流式加载后 HighResShot 截图
//   -> 输出含正/反向转换误差的 JSON 报告
// ---------------------------------------------------------------------------

namespace
{
	struct FCBGExtractVerifyState
	{
		TWeakObjectPtr<UWorld> World;
		FVector Focus = FVector::ZeroVector;
		double StartSeconds = 0.0;
		bool bShot = false;
		bool bQuit = false;
	};

	TSharedPtr<FCBGExtractVerifyState> GExtractVerifyState;

	bool SaveUtf8(const FString& Text, const FString& Path)
	{
		return FFileHelper::SaveStringToFile(
			Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	FString JsonEscape(const FString& S)
	{
		return S.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\""));
	}
}

static FAutoConsoleCommand CBGExtractVerifyCommand(
	TEXT("CBG.Extract.Verify"),
	TEXT("Verify offline b3dm building extraction in the live Cesium scene. Usage: CBG.Extract.Verify <jsonPath> [quit]"),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		if (!World)
		{
			UE_LOG(LogCesiumBuildingGeneratorPhase3, Error, TEXT("[ExtractVerify] no editor world"));
			return;
		}
		if (Args.Num() == 0)
		{
			UE_LOG(LogCesiumBuildingGeneratorPhase3, Error,
				TEXT("[ExtractVerify] missing json path. Usage: CBG.Extract.Verify <jsonPath> [quit]"));
			return;
		}

		const FString JsonPath = Args[0];
		FString JsonText;
		if (!FFileHelper::LoadFileToString(JsonText, *JsonPath))
		{
			UE_LOG(LogCesiumBuildingGeneratorPhase3, Error,
				TEXT("[ExtractVerify] cannot read json: %s"), *JsonPath);
			return;
		}
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			UE_LOG(LogCesiumBuildingGeneratorPhase3, Error, TEXT("[ExtractVerify] invalid json"));
			return;
		}
		const TArray<TSharedPtr<FJsonValue>>* Buildings = nullptr;
		if (!Root->TryGetArrayField(TEXT("buildings"), Buildings) || !Buildings)
		{
			UE_LOG(LogCesiumBuildingGeneratorPhase3, Error, TEXT("[ExtractVerify] no buildings array"));
			return;
		}

		ACesiumGeoreference* Georef = nullptr;
		for (TActorIterator<ACesiumGeoreference> It(World); It; ++It)
		{
			Georef = *It;
			break;
		}
		if (!Georef)
		{
			Georef = ACesiumGeoreference::GetDefaultGeoreference(World);
		}
		if (!Georef)
		{
			UE_LOG(LogCesiumBuildingGeneratorPhase3, Error, TEXT("[ExtractVerify] no CesiumGeoreference"));
			return;
		}
		const FTransform GeorefTransform = Georef->GetActorTransform();
		UE_LOG(LogCesiumBuildingGeneratorPhase3, Display,
			TEXT("[ExtractVerify] georef origin lon/lat/h = %.6f / %.6f / %.2f, actor loc = %s"),
			Georef->GetOriginLongitude(), Georef->GetOriginLatitude(), Georef->GetOriginHeight(),
			*GeorefTransform.GetLocation().ToString());
		for (TActorIterator<ACesium3DTileset> It(World); It; ++It)
		{
			UE_LOG(LogCesiumBuildingGeneratorPhase3, Display,
				TEXT("[ExtractVerify] tileset %s loc=%s scale=%s"),
				*It->GetActorLabel(), *It->GetActorLocation().ToString(),
				*It->GetActorScale3D().ToString());
		}

		struct FEntry
		{
			FString Id;
			double Lon = 0.0, Lat = 0.0, Alt = 0.0;
			double W = 0.0, D = 0.0, H = 0.0, Yaw = 0.0;
			FVector WorldCenter = FVector::ZeroVector;
		};
		TArray<FEntry> Entries;
		for (const TSharedPtr<FJsonValue>& Value : *Buildings)
		{
			const TSharedPtr<FJsonObject>* Obj = nullptr;
			if (!Value.IsValid() || !Value->TryGetObject(Obj) || !Obj)
			{
				continue;
			}
			const TSharedPtr<FJsonObject>& O = *Obj;
			FEntry E;
			E.Id = O->GetStringField(TEXT("id"));
			E.Lon = O->GetNumberField(TEXT("lon"));
			E.Lat = O->GetNumberField(TEXT("lat"));
			E.Alt = O->GetNumberField(TEXT("alt"));
			E.W = O->GetNumberField(TEXT("w"));
			E.D = O->GetNumberField(TEXT("d"));
			E.H = O->GetNumberField(TEXT("h"));
			E.Yaw = O->GetNumberField(TEXT("yaw_deg"));
			// Cesium UE 本地轴为 East-South-Up（+Y=South），ENU 的 North 对应 UE -Y，
			// 因此 OBB yaw 在 UE 中需要取负；导出清单同时提供 ue_yaw_deg 字段。
			double UeYaw = 0.0;
			E.Yaw = O->TryGetNumberField(TEXT("ue_yaw_deg"), UeYaw) ? UeYaw : -E.Yaw;
			const FVector Llh(E.Lon, E.Lat, E.Alt + E.H * 0.5);
			const FVector UnrealLocal = Georef->TransformLongitudeLatitudeHeightPositionToUnreal(Llh);
			E.WorldCenter = GeorefTransform.TransformPosition(UnrealLocal);
			Entries.Add(E);
		}
		if (Entries.Num() == 0)
		{
			UE_LOG(LogCesiumBuildingGeneratorPhase3, Error, TEXT("[ExtractVerify] no entries parsed"));
			return;
		}

		// 焦点建筑：清单中最高的一栋（也可作为后续程序化建模的示范对象）。
		int32 FocusIndex = 0;
		for (int32 i = 1; i < Entries.Num(); ++i)
		{
			if (Entries[i].H > Entries[FocusIndex].H)
			{
				FocusIndex = i;
			}
		}
		const FEntry& Focus = Entries[FocusIndex];

		// 反向转换误差：验证 lon/lat/alt -> Unreal -> lon/lat/alt 是否闭合。
		const FVector UnrealLocalFocus = GeorefTransform.InverseTransformPosition(Focus.WorldCenter);
		const FVector BackLlh = Georef->TransformUnrealPositionToLongitudeLatitudeHeight(UnrealLocalFocus);
		const double LatM = (BackLlh.Y - Focus.Lat) * 111320.0;
		const double LonM = (BackLlh.X - Focus.Lon) * 111320.0 * FMath::Cos(FMath::DegreesToRadians(Focus.Lat));
		const double HgtM = BackLlh.Z - (Focus.Alt + Focus.H * 0.5);

		// 绘制持久调试盒：焦点建筑亮绿粗线，周边建筑橙色细线（限制数量与半径）。
		FlushPersistentDebugLines(World);
		int32 Drawn = 0;
		constexpr double RadiusUU = 150000.0; // 1.5 km
		for (const FEntry& E : Entries)
		{
			if (Drawn >= 400)
			{
				break;
			}
			if (FVector::DistSquared(E.WorldCenter, Focus.WorldCenter) > RadiusUU * RadiusUU)
			{
				continue;
			}
			const bool bIsFocus = E.Id == Focus.Id;
			DrawDebugBox(
				World,
				E.WorldCenter,
				FVector(E.W * 50.0, E.D * 50.0, E.H * 50.0),
				FQuat(FRotator(0.0, E.Yaw, 0.0)),
				bIsFocus ? FColor(80, 255, 120) : FColor(255, 160, 40),
				/*bPersistentLines=*/true,
				/*LifeTime=*/-1.0f,
				/*DepthPriority=*/0,
				bIsFocus ? 5.0f : 1.5f);
			++Drawn;
		}
		DrawDebugSphere(World, Focus.WorldCenter, 1200.0, 16, FColor(80, 255, 120), true, -1.0f, 0, 3.0f);

		// 生成真正的线框网格 Actor（调试线不会被 HighResShot 捕获，网格会）。
		// 立方体原始尺寸 100cm，故 Scale = 米制 W/D/H。
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (IsValid(*It) && It->ActorHasTag(FName(TEXT("CBG_ExtractVerify"))))
			{
				It->Destroy();
			}
		}
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		UMaterialInterface* WireMat = LoadObject<UMaterialInterface>(
			nullptr, TEXT("/Engine/EngineDebugMaterials/WireframeMaterial.WireframeMaterial"));
		int32 MeshesSpawned = 0;
		if (Cube)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Params.ObjectFlags |= RF_Transient;
			Params.bCreateActorPackage = false;
			for (const FEntry& E : Entries)
			{
				if (MeshesSpawned >= 60)
				{
					break;
				}
				if (FVector::DistSquared(E.WorldCenter, Focus.WorldCenter) > RadiusUU * RadiusUU)
				{
					continue;
				}
				AStaticMeshActor* Box = World->SpawnActor<AStaticMeshActor>(
					AStaticMeshActor::StaticClass(), E.WorldCenter,
					FRotator(0.0, E.Yaw, 0.0), Params);
				if (!Box)
				{
					continue;
				}
				Box->SetActorLabel(FString::Printf(TEXT("CBG ExtractVerify %s"), *E.Id));
				Box->Tags.Add(FName(TEXT("CBG_ExtractVerify")));
				Box->SetFolderPath(FName(TEXT("CBG_ExtractVerify")));
				UStaticMeshComponent* Comp = Box->GetStaticMeshComponent();
				Comp->SetStaticMesh(Cube);
				Comp->SetMobility(EComponentMobility::Movable);
				Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Comp->SetWorldScale3D(FVector(E.W, E.D, E.H));
				if (WireMat)
				{
					Comp->SetMaterial(0, WireMat);
				}
				++MeshesSpawned;
			}
		}
		UE_LOG(LogCesiumBuildingGeneratorPhase3, Display,
			TEXT("[ExtractVerify] wireframe meshes spawned=%d"), MeshesSpawned);

		// 视口相机飞到焦点建筑附近，供 Cesium Tileset 流式加载与截图。
		if (FLevelEditorViewportClient* ViewportClient = GCurrentLevelEditingViewportClient)
		{
			const FVector CamLoc = Focus.WorldCenter + FVector(-45000.0, -45000.0, 30000.0);
			ViewportClient->SetViewLocation(CamLoc);
			ViewportClient->SetViewRotation((Focus.WorldCenter - CamLoc).Rotation());
			ViewportClient->Invalidate();
		}

		// 输出验证报告（正/反向坐标 + 误差）。
		const FString ReportDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("CesiumBuildingGenerator"));
		IFileManager::Get().MakeDirectory(*ReportDir, true);
		const FString ReportPath = FPaths::Combine(
			ReportDir,
			FString::Printf(TEXT("ExtractVerify_%s.json"), *FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"))));
		FString Report = TEXT("{\n");
		Report += FString::Printf(TEXT("  \"json\": \"%s\",\n"), *JsonEscape(JsonPath));
		Report += FString::Printf(TEXT("  \"entries\": %d,\n  \"boxesDrawn\": %d,\n  \"wireframeMeshes\": %d,\n"),
			Entries.Num(), Drawn, MeshesSpawned);
		Report += FString::Printf(TEXT("  \"focus\": \"%s\",\n"), *JsonEscape(Focus.Id));
		Report += FString::Printf(TEXT("  \"focusLLH\": [%.8f, %.8f, %.2f],\n"), Focus.Lon, Focus.Lat, Focus.Alt);
		Report += FString::Printf(TEXT("  \"focusWDH\": [%.2f, %.2f, %.2f],\n"), Focus.W, Focus.D, Focus.H);
		Report += FString::Printf(TEXT("  \"focusUnreal\": [%.2f, %.2f, %.2f],\n"),
			Focus.WorldCenter.X, Focus.WorldCenter.Y, Focus.WorldCenter.Z);
		Report += FString::Printf(TEXT("  \"roundTripErrorMeters\": [%.4f, %.4f, %.4f],\n"), LonM, LatM, HgtM);
		Report += FString::Printf(TEXT("  \"georefOrigin\": [%.8f, %.8f, %.2f]\n"),
			Georef->GetOriginLongitude(), Georef->GetOriginLatitude(), Georef->GetOriginHeight());
		Report += TEXT("}\n");
		SaveUtf8(Report, ReportPath);

		UE_LOG(LogCesiumBuildingGeneratorPhase3, Display,
			TEXT("[ExtractVerify] entries=%d boxes=%d focus=%s llh=(%.6f,%.6f,%.1f) wdh=(%.1f,%.1f,%.1f) unreal=%s roundtripErr=(%.3f, %.3f, %.3f)m report=%s"),
			Entries.Num(), Drawn, *Focus.Id, Focus.Lon, Focus.Lat, Focus.Alt,
			Focus.W, Focus.D, Focus.H, *Focus.WorldCenter.ToString(),
			LonM, LatM, HgtM, *ReportPath);

		// 延时截图：等 Cesium Tileset 按新相机位置流式加载完成后截屏，再按需退出。
		GExtractVerifyState = MakeShared<FCBGExtractVerifyState>();
		GExtractVerifyState->World = World;
		GExtractVerifyState->Focus = Focus.WorldCenter;
		GExtractVerifyState->StartSeconds = FPlatformTime::Seconds();
		GExtractVerifyState->bQuit = Args.ContainsByPredicate([](const FString& A)
		{
			return A.Equals(TEXT("quit"), ESearchCase::IgnoreCase);
		});
		FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateLambda([](float) -> bool
			{
				if (!GExtractVerifyState.IsValid())
				{
					return false;
				}
				FCBGExtractVerifyState& S = *GExtractVerifyState;
				const double Elapsed = FPlatformTime::Seconds() - S.StartSeconds;
				if (Elapsed >= 30.0 && !S.bShot)
				{
					S.bShot = true;
					if (GEngine && S.World.IsValid())
					{
						GEngine->Exec(S.World.Get(), TEXT("HighResShot 1920x1080"));
						UE_LOG(LogCesiumBuildingGeneratorPhase3, Display,
							TEXT("[ExtractVerify] HighResShot requested after %.1fs"), Elapsed);
					}
				}
				if (Elapsed >= 40.0)
				{
					if (S.bQuit && GEngine)
					{
						GEngine->Exec(nullptr, TEXT("QUIT_EDITOR"));
					}
					GExtractVerifyState.Reset();
					return false;
				}
				return true;
			}),
			1.0f);
	})
	);

// ---------------------------------------------------------------------------
// CBG.Split.* — console equivalents of the viewport right-click split action.
// Also used for headless verification (no mouse interaction required).
// ---------------------------------------------------------------------------
static FAutoConsoleCommand CBGSplitCatalogCommand(
	TEXT("CBG.Split.Catalog"),
	TEXT("Set / show the offline building catalogue. Usage: CBG.Split.Catalog [jsonPath]"),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		FCBGSplitCatalog& Catalog = FCBGSplitCatalog::Get();
		if (Args.Num() > 0)
		{
			Catalog.SetCatalogPath(Args[0]);
		}
		FString Message;
		Catalog.EnsureLoaded(FString(), &Message);
		UE_LOG(LogCesiumBuildingGeneratorPhase3, Display,
			TEXT("[Split.Catalog] %s"), *Message);
	}));

static FAutoConsoleCommand CBGSplitAtCommand(
	TEXT("CBG.Split.At"),
	TEXT("Split the building whose OBB contains a UE world point (cm). Usage: CBG.Split.At <x> <y> <z>"),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		if (Args.Num() < 3)
		{
			UE_LOG(LogCesiumBuildingGeneratorPhase3, Warning,
				TEXT("[Split.At] usage: CBG.Split.At <x> <y> <z> (UE world cm)"));
			return;
		}
		const FVector Point(
			FCString::Atod(*Args[0]), FCString::Atod(*Args[1]), FCString::Atod(*Args[2]));
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		const FCBGSplitResult Result = FCBGSplitCatalog::Get().SplitAtWorldPoint(Point, World);
		UE_LOG(LogCesiumBuildingGeneratorPhase3, Display,
			TEXT("[Split.At] ok=%d point=%s %s"),
			Result.bSuccess ? 1 : 0, *Point.ToString(), *Result.Message);
	}));

static FAutoConsoleCommand CBGSplitAtLonLatCommand(
	TEXT("CBG.Split.AtLonLat"),
	TEXT("Split the building nearest to a lon/lat (degrees). Usage: CBG.Split.AtLonLat <lon> <lat>"),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		if (Args.Num() < 2)
		{
			UE_LOG(LogCesiumBuildingGeneratorPhase3, Warning,
				TEXT("[Split.AtLonLat] usage: CBG.Split.AtLonLat <lon> <lat>"));
			return;
		}
		const double Lon = FCString::Atod(*Args[0]);
		const double Lat = FCString::Atod(*Args[1]);
		FCBGSplitCatalog& Catalog = FCBGSplitCatalog::Get();
		FString Message;
		if (!Catalog.EnsureLoaded(FString(), &Message))
		{
			UE_LOG(LogCesiumBuildingGeneratorPhase3, Warning, TEXT("[Split.AtLonLat] %s"), *Message);
			return;
		}
		FCBGSplitEntry Entry;
		if (!Catalog.FindNearestLonLat(Lon, Lat, Entry, &Message))
		{
			UE_LOG(LogCesiumBuildingGeneratorPhase3, Warning, TEXT("[Split.AtLonLat] %s"), *Message);
			return;
		}
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		const FCBGSplitResult Result = Catalog.Split(Entry, World);
		UE_LOG(LogCesiumBuildingGeneratorPhase3, Display,
			TEXT("[Split.AtLonLat] %s | %s"), *Message, *Result.Message);
	}));

static FAutoConsoleCommand CBGSplitFocusCommand(
	TEXT("CBG.Split.Focus"),
	TEXT("Split the tallest building in the catalogue (headless smoke test)."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>&)
	{
		FCBGSplitCatalog& Catalog = FCBGSplitCatalog::Get();
		FString Message;
		if (!Catalog.EnsureLoaded(FString(), &Message))
		{
			UE_LOG(LogCesiumBuildingGeneratorPhase3, Warning, TEXT("[Split.Focus] %s"), *Message);
			return;
		}
		FCBGSplitEntry Entry;
		if (!Catalog.FindTallest(Entry))
		{
			UE_LOG(LogCesiumBuildingGeneratorPhase3, Warning, TEXT("[Split.Focus] empty catalogue"));
			return;
		}
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		const FCBGSplitResult Result = Catalog.Split(Entry, World);
		UE_LOG(LogCesiumBuildingGeneratorPhase3, Display,
			TEXT("[Split.Focus] tallest=%s h=%.1fm | %s"), *Entry.Id, Entry.H, *Result.Message);
	}));

static FAutoConsoleCommand CBGSplitUnsplitCommand(
	TEXT("CBG.Split.Unsplit"),
	TEXT("Remove a previously split shell. Usage: CBG.Split.Unsplit <catalogueId>"),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		if (Args.Num() == 0)
		{
			return;
		}
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		FString Message;
		FCBGSplitCatalog::Get().Unsplit(Args[0], World, &Message);
		UE_LOG(LogCesiumBuildingGeneratorPhase3, Display, TEXT("[Split.Unsplit] %s"), *Message);
	}));
