#include "CBGSplitCatalog.h"

#include "CesiumGeoreference.h"
#include "FCBGBuildingRegistry.h"
#include "CBGBuildingTypes.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "DrawDebugHelpers.h"
#include "Editor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"

DEFINE_LOG_CATEGORY_STATIC(LogCBGSplit, Log, All);

namespace
{
	constexpr double CmPerMeter = 100.0;
	constexpr double HalfExtentCmPerMeter = 50.0;
	/** White-model geometry is a simplified TIN, so allow a generous tolerance. */
	constexpr double PointToleranceCm = 500.0;

	const TCHAR* SplitActorTag = TEXT("CBG_SplitBuilding");
}

FCBGSplitCatalog& FCBGSplitCatalog::Get()
{
	static FCBGSplitCatalog Instance;
	return Instance;
}

FString FCBGSplitCatalog::ResolveDefaultCatalogPath()
{
	const FString ProjectCopy = FPaths::Combine(
		FPaths::ProjectSavedDir(), TEXT("CesiumBuildingGenerator"), TEXT("cesium_buildings.json"));
	if (IFileManager::Get().FileExists(*ProjectCopy))
	{
		return ProjectCopy;
	}
	const FString OfflineCopy = TEXT("E:/GBA/cbg_extraction_out/cesium_buildings.json");
	if (IFileManager::Get().FileExists(*OfflineCopy))
	{
		return OfflineCopy;
	}
	return ProjectCopy;
}

FString FCBGSplitCatalog::GetCatalogPath() const
{
	if (!CatalogPathOverride.IsEmpty())
	{
		return CatalogPathOverride;
	}
	return LoadedPath.IsEmpty() ? ResolveDefaultCatalogPath() : LoadedPath;
}

ACesiumGeoreference* FCBGSplitCatalog::FindGeoreference(UWorld* World) const
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<ACesiumGeoreference> It(World); It; ++It)
	{
		return *It;
	}
	return ACesiumGeoreference::GetDefaultGeoreference(World);
}

bool FCBGSplitCatalog::LoadInternal(const FString& Path, FString& OutMessage)
{
	FString JsonText;
	if (!FFileHelper::LoadFileToString(JsonText, *Path))
	{
		OutMessage = FString::Printf(TEXT("无法读取拆分清单：%s"), *Path);
		return false;
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutMessage = TEXT("拆分清单 JSON 解析失败");
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* Buildings = nullptr;
	if (!Root->TryGetArrayField(TEXT("buildings"), Buildings) || !Buildings)
	{
		OutMessage = TEXT("拆分清单缺少 buildings 数组");
		return false;
	}

	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	ACesiumGeoreference* Georef = FindGeoreference(World);
	if (!Georef)
	{
		OutMessage = TEXT("场景中找不到 CesiumGeoreference，无法把清单经纬度转成 UE 坐标");
		return false;
	}
	const FTransform GeorefTransform = Georef->GetActorTransform();

	Entries.Reset();
	MinLon = MaxLon = MinLat = MaxLat = 0.0;
	bool bFirst = true;
	for (const TSharedPtr<FJsonValue>& Value : *Buildings)
	{
		const TSharedPtr<FJsonObject>* Obj = nullptr;
		if (!Value.IsValid() || !Value->TryGetObject(Obj) || !Obj)
		{
			continue;
		}
		const TSharedPtr<FJsonObject>& O = *Obj;
		FCBGSplitEntry E;
		E.Id = O->GetStringField(TEXT("id"));
		E.Lon = O->GetNumberField(TEXT("lon"));
		E.Lat = O->GetNumberField(TEXT("lat"));
		E.Alt = O->GetNumberField(TEXT("alt"));
		E.W = O->GetNumberField(TEXT("w"));
		E.D = O->GetNumberField(TEXT("d"));
		E.H = O->GetNumberField(TEXT("h"));
		double UeYaw = 0.0;
		E.YawDeg = O->TryGetNumberField(TEXT("ue_yaw_deg"), UeYaw)
			? UeYaw
			: -O->GetNumberField(TEXT("yaw_deg"));
		const int32 HashPos = E.Id.Find(TEXT("#"));
		E.bFromLargeSplit = HashPos >= 0 && E.Id.Mid(HashPos + 1).Contains(TEXT("_"));

		const FVector Llh(E.Lon, E.Lat, E.Alt + E.H * 0.5);
		const FVector UnrealLocal = Georef->TransformLongitudeLatitudeHeightPositionToUnreal(Llh);
		E.Center = GeorefTransform.TransformPosition(UnrealLocal);

		if (bFirst)
		{
			MinLon = MaxLon = E.Lon;
			MinLat = MaxLat = E.Lat;
			bFirst = false;
		}
		else
		{
			MinLon = FMath::Min(MinLon, E.Lon);
			MaxLon = FMath::Max(MaxLon, E.Lon);
			MinLat = FMath::Min(MinLat, E.Lat);
			MaxLat = FMath::Max(MaxLat, E.Lat);
		}
		Entries.Add(E);
	}

	if (Entries.Num() == 0)
	{
		OutMessage = TEXT("拆分清单中没有建筑记录");
		return false;
	}

	LoadedPath = Path;
	OutMessage = FString::Printf(
		TEXT("已加载 %d 栋建筑 · 覆盖 lon %.6f..%.6f / lat %.6f..%.6f · %s"),
		Entries.Num(), MinLon, MaxLon, MinLat, MaxLat, *Path);
	return true;
}

bool FCBGSplitCatalog::EnsureLoaded(const FString& OverridePath, FString* OutMessage)
{
	if (!OverridePath.IsEmpty() && OverridePath != CatalogPathOverride)
	{
		CatalogPathOverride = OverridePath;
		bLoaded = false;
	}
	if (bLoaded && Entries.Num() > 0)
	{
		if (OutMessage)
		{
			*OutMessage = FString::Printf(TEXT("清单已缓存：%d 栋 · %s"), Entries.Num(), *LoadedPath);
		}
		return true;
	}

	const FString Path = !CatalogPathOverride.IsEmpty()
		? CatalogPathOverride
		: ResolveDefaultCatalogPath();
	FString Message;
	bLoaded = LoadInternal(Path, Message);
	if (OutMessage)
	{
		*OutMessage = Message;
	}
	UE_LOG(LogCBGSplit, Display, TEXT("[Split] %s"), *Message);
	return bLoaded;
}

bool FCBGSplitCatalog::FindAt(const FVector& WorldPoint, FCBGSplitEntry& Out, FString* OutMessage) const
{
	if (!bLoaded || Entries.Num() == 0)
	{
		if (OutMessage) *OutMessage = TEXT("拆分清单未加载（CBG.Split.Catalog <path>）");
		return false;
	}
	if (WorldPoint.IsNearlyZero())
	{
		if (OutMessage) *OutMessage = TEXT("右键未命中任何白膜表面（CursorWorldLocation 为空）");
		return false;
	}

	FCBGSplitEntry Best;
	double BestArea = TNumericLimits<double>::Max();
	bool bFound = false;
	for (const FCBGSplitEntry& E : Entries)
	{
		const FQuat Inverse = FQuat(FRotator(0.0, E.YawDeg, 0.0)).Inverse();
		const FVector Local = Inverse.RotateVector(WorldPoint - E.Center);
		if (FMath::Abs(Local.X) > E.W * HalfExtentCmPerMeter + PointToleranceCm ||
			FMath::Abs(Local.Y) > E.D * HalfExtentCmPerMeter + PointToleranceCm ||
			FMath::Abs(Local.Z) > E.H * HalfExtentCmPerMeter + PointToleranceCm)
		{
			continue;
		}
		const double Area = E.W * E.D;
		if (Area < BestArea)
		{
			BestArea = Area;
			Best = E;
			bFound = true;
		}
	}

	if (!bFound)
	{
		if (OutMessage)
		{
			*OutMessage = FString::Printf(
				TEXT("光标位置不在清单覆盖范围内（清单 lon %.6f..%.6f / lat %.6f..%.6f）。需要对该区域 Tile 重新运行 validate_extraction.py 并合并清单。"),
				MinLon, MaxLon, MinLat, MaxLat);
		}
		return false;
	}
	Out = Best;
	if (OutMessage)
	{
		*OutMessage = FString::Printf(
			TEXT("命中 %s · %.1f×%.1f×%.1f m · yaw %.1f°%s"),
			*Best.Id, Best.W, Best.D, Best.H, Best.YawDeg,
			Best.bFromLargeSplit ? TEXT(" · 大簇二次分割子块") : TEXT(""));
	}
	return true;
}

bool FCBGSplitCatalog::FindNearestLonLat(double Lon, double Lat, FCBGSplitEntry& Out, FString* OutMessage) const
{
	if (!bLoaded || Entries.Num() == 0)
	{
		if (OutMessage) *OutMessage = TEXT("拆分清单未加载");
		return false;
	}
	const FCBGSplitEntry* Best = nullptr;
	double BestD2 = TNumericLimits<double>::Max();
	for (const FCBGSplitEntry& E : Entries)
	{
		const double DLat = (E.Lat - Lat) * 111320.0;
		const double DLon = (E.Lon - Lon) * 111320.0 *
			FMath::Cos(FMath::DegreesToRadians(Lat));
		const double D2 = DLon * DLon + DLat * DLat;
		if (D2 < BestD2)
		{
			BestD2 = D2;
			Best = &E;
		}
	}
	if (!Best)
	{
		return false;
	}
	Out = *Best;
	if (OutMessage)
	{
		*OutMessage = FString::Printf(TEXT("最近建筑 %s · 距查询点 %.1f m · %.1f×%.1f×%.1f m"),
			*Best->Id, FMath::Sqrt(BestD2), Best->W, Best->D, Best->H);
	}
	return true;
}

bool FCBGSplitCatalog::FindTallest(FCBGSplitEntry& Out) const
{
	if (!bLoaded || Entries.Num() == 0)
	{
		return false;
	}
	const FCBGSplitEntry* Best = &Entries[0];
	for (const FCBGSplitEntry& E : Entries)
	{
		if (E.H > Best->H)
		{
			Best = &E;
		}
	}
	Out = *Best;
	return true;
}

FCBGSplitResult FCBGSplitCatalog::Split(const FCBGSplitEntry& Entry, UWorld* World)
{
	FCBGSplitResult R;
	R.BuildingId = Entry.Id;
	R.Center = Entry.Center;
	R.W = Entry.W;
	R.D = Entry.D;
	R.H = Entry.H;
	R.YawDeg = Entry.YawDeg;

	if (!World)
	{
		R.Message = TEXT("无法获取编辑器 World");
		return R;
	}

	const FString Label = MakeActorLabel(Entry.Id);
	// Idempotent: re-selecting an already split building never stacks shells.
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Existing = *It;
		if (IsValid(Existing) && Existing->ActorHasTag(FName(SplitActorTag)) &&
			Existing->GetActorLabel() == Label)
		{
			if (GEditor)
			{
				GEditor->SelectNone(true, true, false);
				GEditor->SelectActor(Existing, true, true, true);
			}
			R.bSuccess = true;
			R.Message = FString::Printf(TEXT("%s 已经拆分过，已重新选中独立对象"), *Entry.Id);
			return R;
		}
	}

	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		R.Message = TEXT("无法加载 /Engine/BasicShapes/Cube.Cube");
		return R;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.ObjectFlags |= RF_Transient;
	SpawnParams.bCreateActorPackage = false;

	AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(
		AStaticMeshActor::StaticClass(),
		Entry.Center,
		FRotator(0.0, Entry.YawDeg, 0.0),
		SpawnParams);
	if (!Actor)
	{
		R.Message = TEXT("生成独立外壳 Actor 失败");
		return R;
	}

	Actor->SetActorLabel(Label);
	Actor->Tags.Add(FName(SplitActorTag));
	Actor->SetFolderPath(FName(TEXT("CBG_Split")));

	UStaticMeshComponent* Comp = Actor->GetStaticMeshComponent();
	Comp->SetStaticMesh(Cube);
	Comp->SetMobility(EComponentMobility::Movable);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// Cube is 100 cm; scale = metres. Slight outward expansion avoids z-fighting
	// with the original white model that remains underneath.
	Comp->SetWorldScale3D(FVector(Entry.W * 1.02, Entry.D * 1.02, Entry.H * 1.01));
	if (UMaterialInterface* BaseMat = Comp->GetMaterial(0))
	{
		if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BaseMat, Actor))
		{
			MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.10f, 0.82f, 0.96f));
			Comp->SetMaterial(0, MID);
		}
	}

	if (GEditor)
	{
		GEditor->SelectNone(true, true, false);
		GEditor->SelectActor(Actor, true, true, true);
	}

	// Register a real building record (replaces the mock entry for this footprint).
	const FString RegistryId = FString::Printf(TEXT("SPLIT_%s"), *Entry.Id);
	FCBGBuildingRecord ExistingRecord;
	if (!FCBGBuildingRegistry::FindByFeatureId(Entry.Id, ExistingRecord))
	{
		FCBGBuildingRecord Record;
		Record.Id = RegistryId;
		Record.FeatureId = Entry.Id;
		Record.TileId = Entry.Id.Left(Entry.Id.Find(TEXT("#")) >= 0
			? Entry.Id.Find(TEXT("#")) : Entry.Id.Len());
		Record.W = static_cast<float>(Entry.W);
		Record.D = static_cast<float>(Entry.D);
		Record.Floors = FMath::Max(1, FMath::RoundToInt(Entry.H / 3.3));
		Record.Status = ECBGBuildingStatus::Done;
		Record.Type = ECBGBuildingType::Residential;
		FCBGBuildingRegistry::RegisterBuilding(Record);
	}

	DrawDebugBox(
		World,
		Entry.Center,
		FVector(Entry.W * HalfExtentCmPerMeter, Entry.D * HalfExtentCmPerMeter,
			Entry.H * HalfExtentCmPerMeter),
		FQuat(FRotator(0.0, Entry.YawDeg, 0.0)),
		FColor(30, 230, 255),
		true, -1.0f, 0, 3.0f);

	R.bSuccess = true;
	R.Message = FString::Printf(
		TEXT("已拆分 %s → 独立外壳 %s（%.1f×%.1f×%.1f m，≈%dF）并选中；原白膜仍在底层，需遮罩材质才能真正隐藏"),
		*Entry.Id, *Label, Entry.W, Entry.D, Entry.H,
		FMath::Max(1, FMath::RoundToInt(Entry.H / 3.3)));
	UE_LOG(LogCBGSplit, Display, TEXT("[Split] %s"), *R.Message);
	return R;
}

bool FCBGSplitCatalog::Unsplit(const FString& EntryId, UWorld* World, FString* OutMessage)
{
	if (!World)
	{
		if (OutMessage) *OutMessage = TEXT("无法获取编辑器 World");
		return false;
	}
	const FString Label = MakeActorLabel(EntryId);
	int32 Removed = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Existing = *It;
		if (IsValid(Existing) && Existing->ActorHasTag(FName(SplitActorTag)) &&
			Existing->GetActorLabel() == Label)
		{
			Existing->Destroy();
			++Removed;
		}
	}
	FCBGBuildingRegistry::UnregisterBuilding(FString::Printf(TEXT("SPLIT_%s"), *EntryId));
	if (OutMessage)
	{
		*OutMessage = Removed > 0
			? FString::Printf(TEXT("已撤销 %s 的拆分（移除 %d 个独立对象）"), *EntryId, Removed)
			: FString::Printf(TEXT("%s 尚未拆分"), *EntryId);
	}
	return Removed > 0;
}

FCBGSplitResult FCBGSplitCatalog::SplitAtWorldPoint(const FVector& WorldPoint, UWorld* World)
{
	FCBGSplitResult R;
	FString Message;
	if (!EnsureLoaded(FString(), &Message))
	{
		R.Message = Message;
		return R;
	}
	FCBGSplitEntry Entry;
	if (!FindAt(WorldPoint, Entry, &Message))
	{
		R.Message = Message;
		UE_LOG(LogCBGSplit, Warning, TEXT("[Split] %s"), *Message);
		return R;
	}
	R = Split(Entry, World);
	return R;
}
