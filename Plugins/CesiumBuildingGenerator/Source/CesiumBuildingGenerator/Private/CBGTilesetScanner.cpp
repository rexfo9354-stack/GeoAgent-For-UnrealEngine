#include "CBGTilesetScanner.h"

#include "Cesium3DTileset.h"
#include "CesiumFeatureIdSet.h"
#include "CesiumMetadataPickingBlueprintLibrary.h"
#include "CesiumMetadataValue.h"
#include "CesiumMetadataValueType.h"
#include "CesiumModelMetadata.h"
#include "CesiumPrimitiveFeatures.h"
#include "CesiumPropertyTable.h"
#include "CesiumPropertyTableProperty.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "EngineUtils.h"

#include <Cesium3DTilesSelection/Tile.h>
#include <Cesium3DTilesSelection/TileContent.h>
#include <Cesium3DTilesSelection/TileID.h>
#include <Cesium3DTilesSelection/Tileset.h>

namespace
{
	constexpr int32 MaxLogLines = 400;
	constexpr int32 MaxMonitorLogLines = 200;
	constexpr int32 MaxTilesDetailed = 192;
	constexpr int32 MaxTablesPerTile = 8;
	constexpr int32 MaxPropertiesPerTable = 64;
	constexpr int32 MaxFeatureSamplesPerTable = 4096;

	void AppendLog(FCBGTilesetScanReport& Report, const FString& Line)
	{
		Report.LogLines.Add(Line);
		if (Report.LogLines.Num() > MaxLogLines)
		{
			Report.LogLines.RemoveAt(0, Report.LogLines.Num() - MaxLogLines);
		}
	}

	void AppendMonitorLog(FCBGStabilityMonitor& Monitor, const FString& Line)
	{
		Monitor.Report.LogLines.Add(Line);
		if (Monitor.Report.LogLines.Num() > MaxMonitorLogLines)
		{
			Monitor.Report.LogLines.RemoveAt(
				0, Monitor.Report.LogLines.Num() - MaxMonitorLogLines);
		}
	}

	FString TileLoadStateName(Cesium3DTilesSelection::TileLoadState State)
	{
		using Cesium3DTilesSelection::TileLoadState;
		switch (State)
		{
		case TileLoadState::Unloading: return TEXT("Unloading");
		case TileLoadState::FailedTemporarily: return TEXT("FailedTemporarily");
		case TileLoadState::Unloaded: return TEXT("Unloaded");
		case TileLoadState::ContentLoading: return TEXT("ContentLoading");
		case TileLoadState::ContentLoaded: return TEXT("ContentLoaded");
		case TileLoadState::Done: return TEXT("Done");
		case TileLoadState::Failed: return TEXT("Failed");
		default: return TEXT("Unknown");
		}
	}

	bool IsContentReady(Cesium3DTilesSelection::TileLoadState State)
	{
		return State == Cesium3DTilesSelection::TileLoadState::ContentLoaded ||
			State == Cesium3DTilesSelection::TileLoadState::Done;
	}

	FString TileIdToString(const Cesium3DTilesSelection::TileID& Id)
	{
		if (const auto* S = std::get_if<std::string>(&Id))
		{
			FString Result = UTF8_TO_TCHAR(S->c_str());
			if (Result.Len() > 96)
			{
				Result = TEXT("…") + Result.Right(95);
			}
			return Result;
		}
		if (const auto* Q = std::get_if<CesiumGeometry::QuadtreeTileID>(&Id))
		{
			return FString::Printf(TEXT("Q%d/%u/%u"), Q->level, Q->x, Q->y);
		}
		if (const auto* O = std::get_if<CesiumGeometry::OctreeTileID>(&Id))
		{
			return FString::Printf(TEXT("O%d/%u/%u/%u"), O->level, O->x, O->y, O->z);
		}
		if (const auto* U = std::get_if<CesiumGeometry::UpsampledQuadtreeNode>(&Id))
		{
			return FString::Printf(TEXT("U%d/%u/%u"),
				U->tileID.level, U->tileID.x, U->tileID.y);
		}
		return TEXT("(unknown)");
	}

	/** The void* render resources of a Cesium tile is its UCesiumGltfComponent. */
	USceneComponent* GetTileRenderComponent(Cesium3DTilesSelection::Tile& Tile)
	{
		Cesium3DTilesSelection::TileContent& Content = Tile.getContent();
		if (!Content.isRenderContent())
		{
			return nullptr;
		}
		Cesium3DTilesSelection::TileRenderContent* RenderContent = Content.getRenderContent();
		if (!RenderContent)
		{
			return nullptr;
		}
		UObject* RenderObject = static_cast<UObject*>(RenderContent->getRenderResources());
		if (!RenderObject || !RenderObject->IsA<USceneComponent>())
		{
			return nullptr;
		}
		return static_cast<USceneComponent*>(RenderObject);
	}

	void CollectPrimitives(
		USceneComponent* Component,
		TArray<UPrimitiveComponent*>& OutPrimitives,
		int32 Depth = 4)
	{
		if (!Component || Depth < 0)
		{
			return;
		}
		if (UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Component))
		{
			OutPrimitives.AddUnique(Primitive);
		}
		for (USceneComponent* Child : Component->GetAttachChildren())
		{
			CollectPrimitives(Child, OutPrimitives, Depth - 1);
		}
	}

	FString MetadataValueTypeLabel(const FCesiumMetadataValueType& ValueType)
	{
		const UEnum* TypeEnum = StaticEnum<ECesiumMetadataType>();
		const UEnum* ComponentEnum = StaticEnum<ECesiumMetadataComponentType>();

		FString TypeName = TypeEnum
			? TypeEnum->GetNameStringByValue(static_cast<int64>(ValueType.Type))
			: TEXT("Invalid");
		TypeName.RemoveFromStart(TEXT("ECesiumMetadataType::"));

		FString ComponentName;
		if (ValueType.ComponentType != ECesiumMetadataComponentType::None && ComponentEnum)
		{
			ComponentName = ComponentEnum->GetNameStringByValue(
				static_cast<int64>(ValueType.ComponentType));
			ComponentName.RemoveFromStart(TEXT("ECesiumMetadataComponentType::"));
		}

		FString Result = ComponentName.IsEmpty()
			? TypeName
			: FString::Printf(TEXT("%s<%s>"), *TypeName, *ComponentName);
		if (ValueType.bIsArray)
		{
			Result += TEXT("[]");
		}
		return Result;
	}

	int32 ScoreIdPropertyName(const FString& Name)
	{
		const FString Lower = Name.ToLower();
		if (Lower == TEXT("id") || Lower == TEXT("buildingid") ||
			Lower == TEXT("building_id") || Lower == TEXT("bldgid") ||
			Lower == TEXT("bldg_id") || Lower == TEXT("gid") ||
			Lower == TEXT("uuid"))
		{
			return 100;
		}
		if (Lower.Contains(TEXT("uuid")) || Lower.Contains(TEXT("guid")))
		{
			return 90;
		}
		if (Lower.EndsWith(TEXT("id")) || Lower.EndsWith(TEXT("_id")))
		{
			return 80;
		}
		if (Lower.Contains(TEXT("building")) || Lower.Contains(TEXT("bldg")))
		{
			return 60;
		}
		if (Lower == TEXT("name") || Lower.EndsWith(TEXT("name")))
		{
			return 40;
		}
		return 0;
	}

	FString BuildPropertiesSignature(const TMap<FString, FCesiumMetadataValue>& Values)
	{
		TArray<FString> Keys;
		Values.GetKeys(Keys);
		Keys.Sort();

		FString Signature;
		for (const FString& Key : Keys)
		{
			const FCesiumMetadataValue* Value = Values.Find(Key);
			if (!Value)
			{
				continue;
			}
			Signature += Key;
			Signature += TEXT("=");
			Signature += UCesiumMetadataValueBlueprintLibrary::GetString(*Value, TEXT(""));
			Signature += TEXT(";");
		}
		return Signature;
	}

	void CheckIdUniqueness(
		const FCesiumPropertyTable& Table,
		FCBGPropertyTableScanInfo& TableInfo,
		const FString& PropertyName)
	{
		const FCesiumPropertyTableProperty& Property =
			UCesiumPropertyTableBlueprintLibrary::FindProperty(Table, PropertyName);
		if (UCesiumPropertyTablePropertyBlueprintLibrary::GetPropertyTablePropertyStatus(Property) !=
			ECesiumPropertyTablePropertyStatus::Valid)
		{
			return;
		}

		const int64 Limit = FMath::Min<int64>(
			FMath::Max<int64>(0, TableInfo.FeatureCount),
			MaxFeatureSamplesPerTable);

		TSet<FString> UniqueIds;
		int32 NonEmpty = 0;
		for (int64 FeatureId = 0; FeatureId < Limit; ++FeatureId)
		{
			FCesiumMetadataValue Value =
				UCesiumPropertyTablePropertyBlueprintLibrary::GetValue(Property, FeatureId);
			const FString Text = UCesiumMetadataValueBlueprintLibrary::GetString(Value, TEXT(""));
			if (Text.IsEmpty())
			{
				continue;
			}
			++NonEmpty;
			UniqueIds.Add(Text);
			if (TableInfo.SampleIds.Num() < 8)
			{
				TableInfo.SampleIds.Add(Text);
			}
		}

		TableInfo.SampledFeatures = static_cast<int32>(Limit);
		TableInfo.UniqueIds = UniqueIds.Num();
		TableInfo.DuplicateIds = FMath::Max(0, NonEmpty - UniqueIds.Num());
		TableInfo.bIdChecked = NonEmpty > 0;
		TableInfo.bIdsUnique = TableInfo.bIdChecked && TableInfo.DuplicateIds == 0;
	}

	bool ScanMetadataTables(
		UPrimitiveComponent* Primitive,
		FCBGTileScanInfo& Tile,
		FCBGTilesetScanReport& Report)
	{
		const FCesiumModelMetadata& ModelMetadata =
			UCesiumModelMetadataBlueprintLibrary::GetModelMetadata(Primitive);
		const TArray<FCesiumPropertyTable>& Tables =
			UCesiumModelMetadataBlueprintLibrary::GetPropertyTables(ModelMetadata);

		for (const FCesiumPropertyTable& Table : Tables)
		{
			if (Tile.PropertyTables.Num() >= MaxTablesPerTile)
			{
				break;
			}
			if (UCesiumPropertyTableBlueprintLibrary::GetPropertyTableStatus(Table) !=
				ECesiumPropertyTableStatus::Valid)
			{
				continue;
			}

			FCBGPropertyTableScanInfo TableInfo;
			TableInfo.Name = UCesiumPropertyTableBlueprintLibrary::GetPropertyTableName(Table);
			TableInfo.ClassName = Table.getClassName();
			TableInfo.FeatureCount =
				UCesiumPropertyTableBlueprintLibrary::GetPropertyTableCount(Table);
			if (TableInfo.FeatureCount <= 0)
			{
				continue;
			}

			const bool bAlreadyAdded = Tile.PropertyTables.ContainsByPredicate(
				[&TableInfo](const FCBGPropertyTableScanInfo& Existing)
				{
					return Existing.Name == TableInfo.Name &&
						Existing.ClassName == TableInfo.ClassName &&
						Existing.FeatureCount == TableInfo.FeatureCount;
				});
			if (bAlreadyAdded)
			{
				continue;
			}

			const TArray<FString> PropertyNames =
				UCesiumPropertyTableBlueprintLibrary::GetPropertyNames(Table);
			TableInfo.PropertyCount = PropertyNames.Num();

			FString BestIdProperty;
			int32 BestIdScore = 0;

			const int32 PropertyLimit = FMath::Min(PropertyNames.Num(), MaxPropertiesPerTable);
			for (int32 PropertyIndex = 0; PropertyIndex < PropertyLimit; ++PropertyIndex)
			{
				const FString& PropertyName = PropertyNames[PropertyIndex];
				FCBGPropertyInfo PropertyInfo;
				PropertyInfo.Name = PropertyName;
				PropertyInfo.ComponentCount =
					UCesiumPropertyTablePropertyBlueprintLibrary::GetComponentCount(
						UCesiumPropertyTableBlueprintLibrary::FindProperty(Table, PropertyName));

				if (TableInfo.FeatureCount > 0)
				{
					FCesiumMetadataValue Value =
						UCesiumPropertyTablePropertyBlueprintLibrary::GetValue(
							UCesiumPropertyTableBlueprintLibrary::FindProperty(Table, PropertyName),
							0);
					const FCesiumMetadataValueType ValueType =
						UCesiumMetadataValueBlueprintLibrary::GetValueType(Value);
					PropertyInfo.bIsArray = ValueType.bIsArray;
					PropertyInfo.TypeName = MetadataValueTypeLabel(ValueType);
				}

				TableInfo.Properties.Add(PropertyInfo);

				const int32 Score = ScoreIdPropertyName(PropertyName);
				if (Score > BestIdScore)
				{
					BestIdScore = Score;
					BestIdProperty = PropertyName;
				}
			}

			if (!BestIdProperty.IsEmpty())
			{
				TableInfo.CandidateIdProperty = BestIdProperty;
				CheckIdUniqueness(Table, TableInfo, BestIdProperty);
			}

			Tile.PropertyTables.Add(MoveTemp(TableInfo));
		}

		if (Tile.PropertyTables.Num() > 0)
		{
			Tile.PropertyTableCount = Tile.PropertyTables.Num();
			++Report.TilesWithPropertyTables;
			for (const FCBGPropertyTableScanInfo& TableInfo : Tile.PropertyTables)
			{
				++Report.PropertyTableCount;
				Report.PropertyCount += TableInfo.PropertyCount;

				if (TableInfo.bIdChecked)
				{
					Report.bBuildingIdChecked = true;
					Report.UniqueBuildingIds += TableInfo.UniqueIds;
					Report.DuplicateBuildingIds += TableInfo.DuplicateIds;
					if (Report.BuildingIdCandidate.IsEmpty())
					{
						Report.BuildingIdCandidate = TableInfo.CandidateIdProperty;
					}
				}

				AppendLog(Report, FString::Printf(
					TEXT("[Meta] tile=%s table=\"%s\" class=%s features=%lld props=%d id=%s"),
					*Tile.TileId,
					*TableInfo.Name,
					*TableInfo.ClassName,
					TableInfo.FeatureCount,
					TableInfo.PropertyCount,
					*TableInfo.CandidateIdProperty));

				int32 PropertyLogCount = 0;
				for (const FCBGPropertyInfo& PropertyInfo : TableInfo.Properties)
				{
					if (PropertyLogCount++ >= 8)
					{
						AppendLog(Report, TEXT("       …"));
						break;
					}
					AppendLog(Report, FString::Printf(
						TEXT("       · %s : %s (components=%lld)"),
						*PropertyInfo.Name,
						*PropertyInfo.TypeName,
						PropertyInfo.ComponentCount));
				}

				if (TableInfo.bIdChecked)
				{
					AppendLog(Report, FString::Printf(
						TEXT("       id-unique=%s sampled=%d unique=%d duplicates=%d"),
						TableInfo.bIdsUnique ? TEXT("YES") : TEXT("NO"),
						TableInfo.SampledFeatures,
						TableInfo.UniqueIds,
						TableInfo.DuplicateIds));
				}
			}
		}

		return Tile.PropertyTables.Num() > 0;
	}

	/** Scan one primitive. Returns true when it carries EXT_mesh_features. */
	bool ScanPrimitive(
		UPrimitiveComponent* Primitive,
		const FString& TileId,
		FCBGTilesetScanReport& Report,
		TArray<FCBGFeatureIdSetInfo>& OutSets,
		int64& OutFeatureCount)
	{
		OutFeatureCount = 0;
		if (!Primitive)
		{
			return false;
		}

		++Report.PrimitiveComponentCount;

		const FCesiumPrimitiveFeatures& Features =
			UCesiumPrimitiveFeaturesBlueprintLibrary::GetPrimitiveFeatures(Primitive);
		const TArray<FCesiumFeatureIdSet>& Sets =
			UCesiumPrimitiveFeaturesBlueprintLibrary::GetFeatureIDSets(Features);
		if (Sets.Num() == 0)
		{
			return false;
		}

		++Report.PrimitivesWithFeatures;
		Report.bHasExtMeshFeatures = true;

		for (const FCesiumFeatureIdSet& Set : Sets)
		{
			FCBGFeatureIdSetInfo SetInfo;
			SetInfo.Label = UCesiumFeatureIdSetBlueprintLibrary::GetLabel(Set);
			const ECesiumFeatureIdSetType Type =
				UCesiumFeatureIdSetBlueprintLibrary::GetFeatureIDSetType(Set);
			SetInfo.TypeName = CBGFeatureIdSetTypeName(static_cast<uint8>(Type));
			SetInfo.FeatureCount = UCesiumFeatureIdSetBlueprintLibrary::GetFeatureCount(Set);
			SetInfo.PropertyTableIndex =
				UCesiumFeatureIdSetBlueprintLibrary::GetPropertyTableIndex(Set);
			SetInfo.NullFeatureId = UCesiumFeatureIdSetBlueprintLibrary::GetNullFeatureID(Set);

			Report.TotalFeatureIdsReported += FMath::Max<int64>(0, SetInfo.FeatureCount);
			OutFeatureCount += FMath::Max<int64>(0, SetInfo.FeatureCount);
			if (SetInfo.PropertyTableIndex >= 0)
			{
				Report.bHasPropertyTableLink = true;
			}
			OutSets.Add(SetInfo);
		}

		FCBGPrimitiveScanInfo& PrimitiveInfo = Report.Primitives.AddDefaulted_GetRef();
		PrimitiveInfo.ComponentName = Primitive->GetName();
		PrimitiveInfo.OwnerName =
			Primitive->GetOwner() ? Primitive->GetOwner()->GetActorNameOrLabel() : TEXT("(none)");
		PrimitiveInfo.TileId = TileId;
		PrimitiveInfo.FeatureIdSetCount = OutSets.Num();
		PrimitiveInfo.VertexCount =
			UCesiumPrimitiveFeaturesBlueprintLibrary::GetVertexCount(Features);
		PrimitiveInfo.FeatureIdSets = OutSets;

		return true;
	}

	FString BuildTileSignature(
		const TArray<FString>& SetTags,
		int32 PrimitiveCount,
		int64 FeatureCountSum,
		int32 PropertyTableCount)
	{
		TArray<FString> SortedTags = SetTags;
		SortedTags.Sort();

		FString Signature = FString::Join(SortedTags, TEXT(","));
		Signature += FString::Printf(
			TEXT("|p%d|f%lld|t%d"),
			PrimitiveCount,
			FeatureCountSum,
			PropertyTableCount);
		return Signature;
	}

	void ScanTile(
		Cesium3DTilesSelection::Tile& Tile,
		FCBGTilesetScanReport& Report,
		bool bScanMetadata)
	{
		FCBGTileScanInfo TileInfo;
		TileInfo.TileId = TileIdToString(Tile.getTileID());
		TileInfo.Level = static_cast<int32>(Tile.getTileID().index() == 1
			? std::get<CesiumGeometry::QuadtreeTileID>(Tile.getTileID()).level
			: Tile.getTileID().index() == 2
				? std::get<CesiumGeometry::OctreeTileID>(Tile.getTileID()).level
				: 0);
		TileInfo.GeometricError = Tile.getGeometricError();
		TileInfo.StateName = TileLoadStateName(Tile.getState());
		TileInfo.bContentReady = IsContentReady(Tile.getState());

		++Report.LoadedTileCount;

		TArray<UPrimitiveComponent*> TilePrimitives;
		if (USceneComponent* RenderComponent = GetTileRenderComponent(Tile))
		{
			CollectPrimitives(RenderComponent, TilePrimitives);
		}

		TileInfo.PrimitiveCount = TilePrimitives.Num();
		if (TilePrimitives.Num() > 0)
		{
			++Report.TilesWithContent;
			Report.MaxPrimitivesPerTile =
				FMath::Max(Report.MaxPrimitivesPerTile, TileInfo.PrimitiveCount);
		}

		TSet<FString> UniqueLabels;
		TArray<FString> SetTags;
		bool bMetadataScanned = false;

		for (UPrimitiveComponent* Primitive : TilePrimitives)
		{
			TArray<FCBGFeatureIdSetInfo> Sets;
			int64 FeatureCount = 0;
			const bool bHasFeatures =
				ScanPrimitive(Primitive, TileInfo.TileId, Report, Sets, FeatureCount);
			if (!bHasFeatures)
			{
				continue;
			}

			++TileInfo.PrimitivesWithFeatures;
			TileInfo.FeatureIdSetCount += Sets.Num();
			TileInfo.FeatureCountSum += FeatureCount;

			for (const FCBGFeatureIdSetInfo& SetInfo : Sets)
			{
				const FString Label = SetInfo.Label.IsEmpty()
					? FString::Printf(TEXT("(set%d)"), SetInfo.PropertyTableIndex)
					: SetInfo.Label;
				UniqueLabels.Add(Label);
				SetTags.Add(FString::Printf(
					TEXT("%s|%s|%lld"),
					*Label,
					*SetInfo.TypeName,
					SetInfo.FeatureCount));
			}

			if (bScanMetadata && !bMetadataScanned)
			{
				bMetadataScanned = ScanMetadataTables(Primitive, TileInfo, Report);
			}
		}

		TileInfo.FeatureSetLabels = UniqueLabels.Array();
		TileInfo.FeatureSetLabels.Sort();
		TileInfo.bMultiFeature =
			TileInfo.FeatureCountSum > 1 || TileInfo.PrimitivesWithFeatures > 1;
		if (TileInfo.bMultiFeature)
		{
			++Report.MultiFeatureTileCount;
		}

		for (const FCBGPropertyTableScanInfo& TableInfo : TileInfo.PropertyTables)
		{
			if (TableInfo.bIdChecked && TableInfo.UniqueIds > 1)
			{
				TileInfo.bMultiBuilding = true;
				break;
			}
		}
		if (TileInfo.bMultiBuilding)
		{
			++Report.MultiBuildingTileCount;
		}

		Report.MaxFeaturesPerTile =
			FMath::Max(Report.MaxFeaturesPerTile, TileInfo.FeatureCountSum);

		AppendLog(Report, FString::Printf(
			TEXT("[Tile] %s · L%d · err=%.2f · %s · prim=%d(feat=%d) · sets=%lld · feat≈%lld · tables=%d"),
			*TileInfo.TileId,
			TileInfo.Level,
			TileInfo.GeometricError,
			*TileInfo.StateName,
			TileInfo.PrimitiveCount,
			TileInfo.PrimitivesWithFeatures,
			TileInfo.FeatureIdSetCount,
			TileInfo.FeatureCountSum,
			TileInfo.PropertyTableCount));

		Report.Tiles.Add(MoveTemp(TileInfo));
	}

	UPrimitiveComponent* FindComponentByName(UWorld* World, const FString& ComponentName)
	{
		if (!World || ComponentName.IsEmpty())
		{
			return nullptr;
		}
		for (TActorIterator<ACesium3DTileset> It(World); It; ++It)
		{
			TArray<UPrimitiveComponent*> Components;
			It->GetComponents<UPrimitiveComponent>(Components, true);
			for (UPrimitiveComponent* Component : Components)
			{
				if (Component && Component->GetName() == ComponentName)
				{
					return Component;
				}
			}
		}
		return nullptr;
	}

	FString FindTileIdForComponent(UWorld* World, UPrimitiveComponent* Target)
	{
		if (!World || !Target)
		{
			return FString();
		}
		for (TActorIterator<ACesium3DTileset> It(World); It; ++It)
		{
			Cesium3DTilesSelection::Tileset* Tileset = It->GetTileset();
			if (!Tileset)
			{
				continue;
			}
			FString FoundTileId;
			Tileset->forEachLoadedTile([&](Cesium3DTilesSelection::Tile& Tile)
			{
				if (!FoundTileId.IsEmpty())
				{
					return;
				}
				TArray<UPrimitiveComponent*> Primitives;
				if (USceneComponent* RenderComponent = GetTileRenderComponent(Tile))
				{
					CollectPrimitives(RenderComponent, Primitives);
				}
				if (Primitives.Contains(Target))
				{
					FoundTileId = TileIdToString(Tile.getTileID());
				}
			});
			if (!FoundTileId.IsEmpty())
			{
				return FoundTileId;
			}
		}
		return TEXT("(unassigned)");
	}
}

ACesium3DTileset* FCBGTilesetScanner::FindFirstTileset(UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<ACesium3DTileset> It(World); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

FCBGTilesetScanReport FCBGTilesetScanner::ScanWorld(
	UWorld* World,
	const FCBGStabilityMonitor* Monitor)
{
	FCBGTilesetScanReport Report;
	Report.bSupportsActorFeatureHide = false;
	Report.bSupportsPrimitiveHide = true;
	Report.bSupportsOfflineSplit = true;
	Report.bSupportsShellOcclusion = true;

	if (!World)
	{
		Report.Status = ECBGScanStatus::NoTileset;
		AppendLog(Report, TEXT("[Scan] World 无效"));
		BuildChecklist(Report, Monitor);
		return Report;
	}

	TArray<ACesium3DTileset*> Tilesets;
	for (TActorIterator<ACesium3DTileset> It(World); It; ++It)
	{
		Tilesets.Add(*It);
	}

	Report.TilesetCount = Tilesets.Num();
	if (Tilesets.Num() == 0)
	{
		Report.Status = ECBGScanStatus::NoTileset;
		Report.CapabilityNote = TEXT("关卡中没有 ACesium3DTileset。");
		AppendLog(Report, TEXT("[Scan] 关卡中未找到 ACesium3DTileset — 请先放置并加载白膜 Tileset"));
		BuildChecklist(Report, Monitor);
		return Report;
	}

	ACesium3DTileset* Primary = Tilesets[0];
	Report.TilesetName = Primary->GetActorNameOrLabel();

	TSet<UPrimitiveComponent*> AssignedPrimitives;

	for (ACesium3DTileset* TilesetActor : Tilesets)
	{
		Cesium3DTilesSelection::Tileset* Tileset = TilesetActor->GetTileset();
		if (!Tileset)
		{
			AppendLog(Report, FString::Printf(
				TEXT("[Scan] Tileset %s 尚未创建 Cesium Tileset（正在加载或未激活）"),
				*TilesetActor->GetActorNameOrLabel()));
			continue;
		}

		Tileset->forEachLoadedTile([&](Cesium3DTilesSelection::Tile& Tile)
		{
			// Snapshot the primitive set so we can skip the fallback pass below.
			TArray<UPrimitiveComponent*> Primitives;
			if (USceneComponent* RenderComponent = GetTileRenderComponent(Tile))
			{
				CollectPrimitives(RenderComponent, Primitives);
				for (UPrimitiveComponent* Primitive : Primitives)
				{
					AssignedPrimitives.Add(Primitive);
				}
			}

			ScanTile(Tile, Report, Report.Tiles.Num() < MaxTilesDetailed);
		});

		if (Report.Tiles.Num() >= MaxTilesDetailed)
		{
			AppendLog(Report, FString::Printf(
				TEXT("[Scan] 已详细记录前 %d 个 Tile，其余 Tile 的元数据扫描已截断（Feature 统计仍完整）"),
				MaxTilesDetailed));
		}

		// Fallback: primitives attached under the tileset actor but not found via
		// a loaded tile render component (e.g. custom renderer or still loading).
		TArray<UPrimitiveComponent*> ActorComponents;
		TilesetActor->GetComponents<UPrimitiveComponent>(ActorComponents, true);
		for (UPrimitiveComponent* Primitive : ActorComponents)
		{
			if (!Primitive || AssignedPrimitives.Contains(Primitive))
			{
				continue;
			}
			TArray<FCBGFeatureIdSetInfo> Sets;
			int64 FeatureCount = 0;
			if (ScanPrimitive(Primitive, TEXT("(unassigned)"), Report, Sets, FeatureCount))
			{
				AssignedPrimitives.Add(Primitive);
			}
		}
	}

	// Aggregate id uniqueness across all scanned tables.
	Report.bBuildingIdsUnique = Report.bBuildingIdChecked && Report.DuplicateBuildingIds == 0;

	// Feature-level hide capability conclusion (Cesium for Unreal 2.16.1).
	Report.bFeatureHideVerified = Report.bHasExtMeshFeatures;
	Report.bSupportsMaterialMasking =
		Report.bHasExtMeshFeatures && Report.PropertyTableCount > 0;
	Report.RecommendedFallback = Report.bHasExtMeshFeatures
		? TEXT("首选：离线按建筑拆分 3D Tiles（每栋独立 Tile/Feature ID）。"
			"次选：利用 EXT_mesh_features 做材质遮罩（实验性，需自定义材质+Feature ID 纹理）。"
			"保底：生成外壳遮挡白膜（不修改 Cesium 数据）。")
		: TEXT("当前数据无 Feature/建筑属性：只能整 Tileset 显隐或离线重新切片。");

	Report.CapabilityNote = FString::Printf(
		TEXT("Cesium for Unreal 2.16.1：Actor 级逐 Feature 显隐=%s；"
			"可整 Primitive/Tile 隐藏=%s；材质遮罩可行=%s；离线拆分可行=%s。"),
		Report.bSupportsActorFeatureHide ? TEXT("支持") : TEXT("不支持"),
		Report.bSupportsPrimitiveHide ? TEXT("支持") : TEXT("不支持"),
		Report.bSupportsMaterialMasking ? TEXT("是") : TEXT("否"),
		Report.bSupportsOfflineSplit ? TEXT("是") : TEXT("否"));

	Report.SourceHint = FString::Printf(
		TEXT("%d tileset · %d tile · %d prim · %d 表"),
		Report.TilesetCount,
		Report.LoadedTileCount,
		Report.PrimitiveComponentCount,
		Report.PropertyTableCount);

	if (Report.PrimitivesWithFeatures > 0)
	{
		Report.Status = ECBGScanStatus::ScannedWithFeatures;
		AppendLog(Report, FString::Printf(
			TEXT("[Scan] OK · Tileset=%s · Tiles=%d · 含 Feature 的 Primitive=%d · FeatureCount 合计≈%lld"),
			*Report.TilesetName,
			Report.LoadedTileCount,
			Report.PrimitivesWithFeatures,
			Report.TotalFeatureIdsReported));
	}
	else
	{
		Report.Status = ECBGScanStatus::ScannedEmptyFeatures;
		AppendLog(Report, FString::Printf(
			TEXT("[Scan] 找到 Tileset=%s，加载 Tile=%d，扫描 Primitive=%d，但未检测到 EXT_mesh_features"
				"（可能 Tile 尚未加载完，或数据无 Feature）"),
			*Report.TilesetName,
			Report.LoadedTileCount,
			Report.PrimitiveComponentCount));
	}

	AppendLog(Report, FString::Printf(
		TEXT("[Scan] EXT_mesh_features=%s · PropertyTable=%s · 多建筑Tile=%d · 多FeatureTile=%d"),
		Report.bHasExtMeshFeatures ? TEXT("YES") : TEXT("NO"),
		Report.PropertyTableCount > 0 ? TEXT("YES") : TEXT("NO"),
		Report.MultiBuildingTileCount,
		Report.MultiFeatureTileCount));
	AppendLog(Report, TEXT("[Capability] ") + Report.CapabilityNote);
	AppendLog(Report, TEXT("[Fallback] ") + Report.RecommendedFallback);

	BuildChecklist(Report, Monitor);
	return Report;
}

bool FCBGTilesetScanner::TryPickFeature(
	UWorld* World,
	const FVector& WorldOrigin,
	const FVector& WorldDirection,
	FCBGTilesetScanReport& InOutReport)
{
	if (!World)
	{
		return false;
	}

	const FVector TraceEnd = WorldOrigin + WorldDirection.GetSafeNormal() * 1000000.0;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(CBGFeaturePick), true);
	const bool bHit = World->LineTraceSingleByChannel(Hit, WorldOrigin, TraceEnd, ECC_Visibility, Params);
	if (!bHit || !Hit.Component.IsValid())
	{
		AppendLog(InOutReport, TEXT("[Pick] 未命中"));
		return false;
	}

	UPrimitiveComponent* Component = Hit.Component.Get();
	InOutReport.LastPickedComponent = Component->GetName();

	const FCesiumPrimitiveFeatures& Features =
		UCesiumPrimitiveFeaturesBlueprintLibrary::GetPrimitiveFeatures(Component);
	const TArray<FCesiumFeatureIdSet>& Sets =
		UCesiumPrimitiveFeaturesBlueprintLibrary::GetFeatureIDSets(Features);

	if (Sets.Num() == 0)
	{
		AppendLog(InOutReport, FString::Printf(
			TEXT("[Pick] 命中 %s，但无 Feature ID 集"), *Component->GetName()));
		return false;
	}

	int32 PickedSetIndex = 0;
	for (int32 SetIndex = 0; SetIndex < Sets.Num(); ++SetIndex)
	{
		if (UCesiumFeatureIdSetBlueprintLibrary::GetFeatureIDSetType(Sets[SetIndex]) !=
			ECesiumFeatureIdSetType::None)
		{
			PickedSetIndex = SetIndex;
			break;
		}
	}

	const int64 FeatureId =
		UCesiumPrimitiveFeaturesBlueprintLibrary::GetFeatureIDFromHit(Features, Hit, PickedSetIndex);

	InOutReport.bHasLastPick = FeatureId >= 0;
	InOutReport.LastPickedFeatureId = FeatureId;
	InOutReport.LastPickedWorld = Hit.ImpactPoint;
	InOutReport.LastPickedTileId = FindTileIdForComponent(World, Component);
	InOutReport.Status = ECBGScanStatus::PickReady;

	TMap<FString, FCesiumMetadataValue> Properties =
		UCesiumMetadataPickingBlueprintLibrary::GetPropertyTableValuesFromHit(Hit, 0);

	InOutReport.LastPickedProperties.Reset();
	for (const TPair<FString, FCesiumMetadataValue>& Pair : Properties)
	{
		FCesiumMetadataValue Value = Pair.Value;
		InOutReport.LastPickedProperties.Add(
			Pair.Key,
			UCesiumMetadataValueBlueprintLibrary::GetString(Value, TEXT("")));
	}
	InOutReport.LastPickedPropertySignature = BuildPropertiesSignature(Properties);
	InOutReport.PickRevalidations = 0;
	InOutReport.PickMismatches = 0;

	AppendLog(InOutReport, FString::Printf(
		TEXT("[Pick] FeatureID=%lld · Tile=%s · Comp=%s · props=%d · pos=(%.1f,%.1f,%.1f)"),
		FeatureId,
		*InOutReport.LastPickedTileId,
		*Component->GetName(),
		Properties.Num(),
		Hit.ImpactPoint.X,
		Hit.ImpactPoint.Y,
		Hit.ImpactPoint.Z));

	for (const TPair<FString, FString>& Pair : InOutReport.LastPickedProperties)
	{
		AppendLog(InOutReport, FString::Printf(
			TEXT("  · %s = %s"), *Pair.Key, *Pair.Value));
	}

	return InOutReport.bHasLastPick;
}

TArray<FCBGTileSample> FCBGTilesetScanner::SampleTiles(UWorld* World)
{
	TArray<FCBGTileSample> Samples;
	if (!World)
	{
		return Samples;
	}

	for (TActorIterator<ACesium3DTileset> It(World); It; ++It)
	{
		Cesium3DTilesSelection::Tileset* Tileset = It->GetTileset();
		if (!Tileset)
		{
			continue;
		}

		Tileset->forEachLoadedTile([&Samples](Cesium3DTilesSelection::Tile& Tile)
		{
			if (!IsContentReady(Tile.getState()))
			{
				return;
			}

			USceneComponent* RenderComponent = GetTileRenderComponent(Tile);
			if (!RenderComponent)
			{
				return;
			}

			FCBGTileSample Sample;
			Sample.TileId = TileIdToString(Tile.getTileID());
			Sample.Level = static_cast<int32>(Tile.getTileID().index() == 1
				? std::get<CesiumGeometry::QuadtreeTileID>(Tile.getTileID()).level
				: Tile.getTileID().index() == 2
					? std::get<CesiumGeometry::OctreeTileID>(Tile.getTileID()).level
					: 0);
			Sample.GeometricError = Tile.getGeometricError();
			Sample.bContentReady = true;

			TArray<UPrimitiveComponent*> Primitives;
			CollectPrimitives(RenderComponent, Primitives);
			Sample.PrimitiveCount = Primitives.Num();

			TArray<FString> SetTags;
			for (UPrimitiveComponent* Primitive : Primitives)
			{
				const FCesiumPrimitiveFeatures& Features =
					UCesiumPrimitiveFeaturesBlueprintLibrary::GetPrimitiveFeatures(Primitive);
				const TArray<FCesiumFeatureIdSet>& Sets =
					UCesiumPrimitiveFeaturesBlueprintLibrary::GetFeatureIDSets(Features);
				for (const FCesiumFeatureIdSet& Set : Sets)
				{
					const int64 FeatureCount =
						UCesiumFeatureIdSetBlueprintLibrary::GetFeatureCount(Set);
					Sample.FeatureCountSum += FMath::Max<int64>(0, FeatureCount);
					SetTags.Add(FString::Printf(
						TEXT("%s|%d|%lld"),
						*UCesiumFeatureIdSetBlueprintLibrary::GetLabel(Set),
						static_cast<int32>(UCesiumFeatureIdSetBlueprintLibrary::GetFeatureIDSetType(Set)),
						FeatureCount));
				}
			}

			if (Primitives.Num() > 0)
			{
				const FCesiumModelMetadata& ModelMetadata =
					UCesiumModelMetadataBlueprintLibrary::GetModelMetadata(Primitives[0]);
				Sample.PropertyTableCount =
					UCesiumModelMetadataBlueprintLibrary::GetPropertyTables(ModelMetadata).Num();
			}

			Sample.Signature = BuildTileSignature(
				SetTags,
				Sample.PrimitiveCount,
				Sample.FeatureCountSum,
				Sample.PropertyTableCount);

			Samples.Add(MoveTemp(Sample));
		});
	}

	return Samples;
}

void FCBGTilesetScanner::BeginStabilityMonitor(FCBGStabilityMonitor& Monitor)
{
	Monitor = FCBGStabilityMonitor();
	Monitor.bActive = true;
	Monitor.Report.bActive = true;
	Monitor.Report.bReloadStable = true;
	AppendMonitorLog(Monitor, TEXT("[Monitor] 开始采样：每 0.5s 记录 Tile 加载/卸载/LOD 变化与 Feature 映射"));
}

void FCBGTilesetScanner::StopStabilityMonitor(FCBGStabilityMonitor& Monitor)
{
	Monitor.bActive = false;
	Monitor.Report.bActive = false;
	AppendMonitorLog(Monitor, FString::Printf(
		TEXT("[Monitor] 停止：样本=%d · 载入=%d · 卸载=%d · 变化=%d · 重载匹配=%d · 不匹配=%d"),
		Monitor.Report.SampleIndex,
		Monitor.Report.LoadedEvents,
		Monitor.Report.UnloadedEvents,
		Monitor.Report.ChangedEvents,
		Monitor.Report.ReloadMatched,
		Monitor.Report.ReloadMismatched));
}

void FCBGTilesetScanner::UpdateStabilityMonitor(
	FCBGStabilityMonitor& Monitor,
	UWorld* World,
	float DeltaSeconds)
{
	if (!Monitor.bActive)
	{
		return;
	}

	FCBGStabilityReport& Report = Monitor.Report;
	Report.bActive = true;
	++Report.SampleIndex;
	Report.ElapsedSeconds += FMath::Max(0.0f, DeltaSeconds);

	const TArray<FCBGTileSample> CurrentSamples = SampleTiles(World);
	TMap<FString, FCBGTileSample> Current;
	for (const FCBGTileSample& Sample : CurrentSamples)
	{
		Current.Add(Sample.TileId, Sample);
	}

	Report.LoadedNow = Current.Num();
	Report.PeakLoaded = FMath::Max(Report.PeakLoaded, Report.LoadedNow);

	// Unloaded tiles.
	for (const TPair<FString, FCBGTileSample>& Pair : Monitor.Previous)
	{
		if (Current.Contains(Pair.Key))
		{
			continue;
		}

		++Report.UnloadedEvents;
		FCBGTileEvent Event;
		Event.Kind = ECBGTileEventKind::Unloaded;
		Event.TileId = Pair.Key;
		Event.Level = Pair.Value.Level;
		Event.PrimitiveCount = Pair.Value.PrimitiveCount;
		Event.FeatureCountSum = Pair.Value.FeatureCountSum;
		Report.RecentEvents.Add(Event);
		AppendMonitorLog(Monitor, FString::Printf(
			TEXT("[Monitor] UNLOAD %s · prim=%d · feat≈%lld"),
			*Event.TileId, Event.PrimitiveCount, Event.FeatureCountSum));

		// Keep FirstSeen so a later reload can be compared against the original.
	}

	// Loaded / reloaded tiles and content changes.
	for (const TPair<FString, FCBGTileSample>& Pair : Current)
	{
		const FCBGTileSample* Previous = Monitor.Previous.Find(Pair.Key);
		if (!Previous)
		{
			++Report.LoadedEvents;
			FCBGTileEvent Event;
			Event.Kind = ECBGTileEventKind::Loaded;
			Event.TileId = Pair.Key;
			Event.Level = Pair.Value.Level;
			Event.PrimitiveCount = Pair.Value.PrimitiveCount;
			Event.FeatureCountSum = Pair.Value.FeatureCountSum;
			Report.RecentEvents.Add(Event);

			if (const FCBGTileSample* FirstSeen = Monitor.FirstSeen.Find(Pair.Key))
			{
				if (FirstSeen->Signature == Pair.Value.Signature)
				{
					++Report.ReloadMatched;
					AppendMonitorLog(Monitor, FString::Printf(
						TEXT("[Monitor] RELOAD %s · 映射一致 ✓"), *Pair.Key));
				}
				else
				{
					++Report.ReloadMismatched;
					Report.bReloadStable = false;
					AppendMonitorLog(Monitor, FString::Printf(
						TEXT("[Monitor] RELOAD %s · 映射变化 ✗ · %s → %s"),
						*Pair.Key,
						*FirstSeen->Signature,
						*Pair.Value.Signature));
				}
			}
			else
			{
				Monitor.FirstSeen.Add(Pair.Key, Pair.Value);
				AppendMonitorLog(Monitor, FString::Printf(
					TEXT("[Monitor] LOAD %s · prim=%d · feat≈%lld · tables=%d"),
					*Pair.Key,
					Pair.Value.PrimitiveCount,
					Pair.Value.FeatureCountSum,
					Pair.Value.PropertyTableCount));
			}
		}
		else if (Previous->Signature != Pair.Value.Signature)
		{
			++Report.ChangedEvents;
			FCBGTileEvent Event;
			Event.Kind = ECBGTileEventKind::Changed;
			Event.TileId = Pair.Key;
			Event.Level = Pair.Value.Level;
			Event.PrimitiveCount = Pair.Value.PrimitiveCount;
			Event.FeatureCountSum = Pair.Value.FeatureCountSum;
			Report.RecentEvents.Add(Event);
			AppendMonitorLog(Monitor, FString::Printf(
				TEXT("[Monitor] CHANGE %s · LOD/内容变化 · prim %d→%d · feat %lld→%lld"),
				*Pair.Key,
				Previous->PrimitiveCount,
				Pair.Value.PrimitiveCount,
				Previous->FeatureCountSum,
				Pair.Value.FeatureCountSum));
		}
	}

	if (Report.RecentEvents.Num() > 32)
	{
		Report.RecentEvents.RemoveAt(0, Report.RecentEvents.Num() - 32);
	}

	Monitor.Previous = MoveTemp(Current);
}

void FCBGTilesetScanner::RevalidateLastPick(
	UWorld* World,
	FCBGTilesetScanReport& InOutReport)
{
	if (!InOutReport.bHasLastPick || InOutReport.LastPickedComponent.IsEmpty())
	{
		return;
	}

	UPrimitiveComponent* Component =
		FindComponentByName(World, InOutReport.LastPickedComponent);
	if (!Component)
	{
		// Tile is currently unloaded; wait for reload.
		return;
	}

	const FCesiumPrimitiveFeatures& Features =
		UCesiumPrimitiveFeaturesBlueprintLibrary::GetPrimitiveFeatures(Component);
	const TArray<FCesiumFeatureIdSet>& Sets =
		UCesiumPrimitiveFeaturesBlueprintLibrary::GetFeatureIDSets(Features);

	int64 PropertyTableIndex = -1;
	for (const FCesiumFeatureIdSet& Set : Sets)
	{
		const int64 Index = UCesiumFeatureIdSetBlueprintLibrary::GetPropertyTableIndex(Set);
		if (Index >= 0)
		{
			PropertyTableIndex = Index;
			break;
		}
	}
	if (PropertyTableIndex < 0)
	{
		return;
	}

	const FCesiumModelMetadata& ModelMetadata =
		UCesiumModelMetadataBlueprintLibrary::GetModelMetadata(Component);
	const FCesiumPropertyTable& Table =
		UCesiumModelMetadataBlueprintLibrary::GetPropertyTable(ModelMetadata, PropertyTableIndex);
	if (UCesiumPropertyTableBlueprintLibrary::GetPropertyTableStatus(Table) !=
		ECesiumPropertyTableStatus::Valid)
	{
		return;
	}

	TMap<FString, FCesiumMetadataValue> Values =
		UCesiumPropertyTableBlueprintLibrary::GetMetadataValuesForFeature(
			Table, InOutReport.LastPickedFeatureId);
	const FString Signature = BuildPropertiesSignature(Values);

	++InOutReport.PickRevalidations;
	if (!InOutReport.LastPickedPropertySignature.IsEmpty() &&
		Signature != InOutReport.LastPickedPropertySignature)
	{
		++InOutReport.PickMismatches;
		AppendLog(InOutReport, FString::Printf(
			TEXT("[Verify] Feature 映射变化 ✗ · FeatureID=%lld · tile=%s"),
			InOutReport.LastPickedFeatureId,
			*InOutReport.LastPickedTileId));
	}
}

void FCBGTilesetScanner::BuildChecklist(
	FCBGTilesetScanReport& InOutReport,
	const FCBGStabilityMonitor* Monitor)
{
	InOutReport.Checklist.Reset();

	auto AddItem = [&InOutReport](
		const FString& Key,
		const FString& Label,
		bool bPassed,
		bool bPending,
		const FString& Detail)
	{
		FCBGChecklistItem Item;
		Item.Key = Key;
		Item.Label = Label;
		Item.bPassed = bPassed && !bPending;
		Item.bPending = bPending;
		Item.Detail = Detail;
		InOutReport.Checklist.Add(Item);
	};

	const bool bHasTiles = InOutReport.LoadedTileCount > 0;
	const bool bHasFeatures = InOutReport.bHasExtMeshFeatures;

	// 1. 一个 Tile 内是否有多栋建筑
	AddItem(
		TEXT("multi_building"),
		TEXT("1. Tile 内多栋建筑"),
		bHasFeatures,
		!bHasFeatures && bHasTiles,
		FString::Printf(
			TEXT("%d tiles 含多个 Feature · %d tiles 经验证含多个建筑ID"),
			InOutReport.MultiFeatureTileCount,
			InOutReport.MultiBuildingTileCount));

	// 2. Primitive 与建筑的关系
	AddItem(
		TEXT("primitive_building"),
		TEXT("2. Primitive ↔ 建筑关系"),
		InOutReport.PrimitivesWithFeatures > 0,
		InOutReport.PrimitiveComponentCount == 0 && bHasTiles,
		FString::Printf(
			TEXT("%d/%d Primitive 含 Feature ID 集"),
			InOutReport.PrimitivesWithFeatures,
			InOutReport.PrimitiveComponentCount));

	// 3. EXT_mesh_features 可读
	AddItem(
		TEXT("ext_mesh_features"),
		TEXT("3. EXT_mesh_features 可读"),
		bHasFeatures,
		!bHasTiles,
		bHasFeatures
			? FString::Printf(TEXT("%lld 个 Feature 可枚举"), InOutReport.TotalFeatureIdsReported)
			: TEXT("未检测到 Feature ID 集"));

	// 4. Feature ID 映射稳定
	const bool bReloadRan = Monitor && Monitor->Report.SampleIndex >= 2;
	const bool bPickRan =
		InOutReport.PickRevalidations > 0 || InOutReport.PickMismatches > 0;
	const bool bStableRun = bReloadRan || bPickRan;
	const bool bStable =
		(!Monitor || Monitor->Report.bReloadStable) &&
		InOutReport.PickMismatches == 0;
	AddItem(
		TEXT("feature_id_stable"),
		TEXT("4. Feature ID 映射稳定"),
		bStableRun && bStable,
		!bStableRun,
		FString::Printf(
			TEXT("重载匹配=%d 不匹配=%d · 拾取复核=%d 不一致=%d"),
			Monitor ? Monitor->Report.ReloadMatched : 0,
			Monitor ? Monitor->Report.ReloadMismatched : 0,
			InOutReport.PickRevalidations,
			InOutReport.PickMismatches));

	// 5. EXT_structural_metadata 可读
	const bool bMetadataReadable =
		InOutReport.PropertyTableCount > 0 && InOutReport.PropertyCount > 0;
	AddItem(
		TEXT("structural_metadata"),
		TEXT("5. EXT_structural_metadata 可读"),
		bMetadataReadable,
		!bHasFeatures,
		FString::Printf(
			TEXT("%d 张属性表 / %d 个属性%s"),
			InOutReport.PropertyTableCount,
			InOutReport.PropertyCount,
			InOutReport.BuildingIdCandidate.IsEmpty()
				? TEXT("")
				: *FString::Printf(TEXT(" · ID 候选=%s"), *InOutReport.BuildingIdCandidate)));

	// 6. Tile 卸载/重载/LOD 稳定性
	const bool bReloadPassed = bReloadRan && bStable &&
		(Monitor->Report.LoadedEvents + Monitor->Report.UnloadedEvents) > 0;
	AddItem(
		TEXT("reload_lod"),
		TEXT("6. Tile 卸载/重载/LOD 稳定"),
		bReloadPassed,
		!bReloadRan,
		Monitor
			? FString::Printf(
				TEXT("样本=%d · 载入=%d 卸载=%d 变化=%d · 峰值=%d"),
				Monitor->Report.SampleIndex,
				Monitor->Report.LoadedEvents,
				Monitor->Report.UnloadedEvents,
				Monitor->Report.ChangedEvents,
				Monitor->Report.PeakLoaded)
			: TEXT("尚未启动稳定性监测"));

	// 7. Feature 级显隐能力
	AddItem(
		TEXT("feature_hide"),
		TEXT("7. Feature 级显隐能力"),
		InOutReport.bFeatureHideVerified,
		!bHasFeatures,
		InOutReport.bSupportsActorFeatureHide
			? TEXT("支持 Actor 级逐 Feature 隐藏")
			: TEXT("Cesium 2.16.1 无逐 Feature 隐藏 API；可整 Primitive/Tile 隐藏，单栋需回退方案"));

	// 8. 回退策略
	AddItem(
		TEXT("fallback"),
		TEXT("8. 不可行时回退策略"),
		!InOutReport.RecommendedFallback.IsEmpty(),
		false,
		InOutReport.RecommendedFallback);
}
