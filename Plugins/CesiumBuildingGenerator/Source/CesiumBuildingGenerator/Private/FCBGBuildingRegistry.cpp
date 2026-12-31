#include "FCBGBuildingRegistry.h"

#include "CBGTilesetScanner.h"

FCBGBuildingRegistry& FCBGBuildingRegistry::GetInstance()
{
	static FCBGBuildingRegistry Instance;
	return Instance;
}

TArray<FCBGBuildingRecord> FCBGBuildingRegistry::BuildFromScan(const FCBGTilesetScanReport& Scan)
{
	TArray<FCBGBuildingRecord> Result;

	for (const FCBGTileScanInfo& Tile : Scan.Tiles)
	{
		// Only keep tiles that carry content or building semantics.
		if (Tile.PrimitiveCount <= 0 && Tile.PropertyTables.Num() == 0 &&
			Tile.PropertyTableCount <= 0 && Tile.FeatureIdSetCount <= 0)
		{
			continue;
		}

		FCBGBuildingRecord Record;
		Record.TileId = Tile.TileId;
		Record.Lod = Tile.Level;
		Record.Status = ECBGBuildingStatus::Raw;

		if (Tile.PropertyTables.Num() > 0)
		{
			// Feature-backed candidate: namespace by candidate building-id property.
			Record.FeatureId = Tile.PropertyTables[0].CandidateIdProperty;
			Record.Id = FString::Printf(TEXT("%s#%s"),
				*Tile.TileId, *Tile.PropertyTables[0].CandidateIdProperty);
		}
		else
		{
			// Fallback (real data may not carry EXT_mesh_features yet): tile-scoped key.
			Record.Id = Tile.TileId;
			Record.FeatureId = Tile.TileId;
		}

		Result.Add(Record);
	}

	return Result;
}

bool FCBGBuildingRegistry::FindByFeatureId(const FString& FeatureId, FCBGBuildingRecord& OutRecord)
{
	TArray<FCBGBuildingRecord>& Buildings = GetBuildings();
	for (const FCBGBuildingRecord& Record : Buildings)
	{
		if (Record.FeatureId == FeatureId || Record.Id == FeatureId)
		{
			OutRecord = Record;
			return true;
		}
	}
	return false;
}

bool FCBGBuildingRegistry::FindByTileId(const FString& TileId, FCBGBuildingRecord& OutRecord)
{
	TArray<FCBGBuildingRecord>& Buildings = GetBuildings();
	for (const FCBGBuildingRecord& Record : Buildings)
	{
		if (Record.TileId == TileId)
		{
			OutRecord = Record;
			return true;
		}
	}
	return false;
}

int32 FCBGBuildingRegistry::RegisterBuilding(const FCBGBuildingRecord& Record)
{
	TArray<FCBGBuildingRecord>& Buildings = GetBuildings();
	FCBGBuildingRecord Copy = Record;
	if (Copy.Id.IsEmpty())
	{
		Copy.Id = FString::Printf(TEXT("B%d"), Buildings.Num() + 1);
	}
	Buildings.Add(Copy);
	return Buildings.Num() - 1;
}

bool FCBGBuildingRegistry::UnregisterBuilding(const FString& BuildingId)
{
	TArray<FCBGBuildingRecord>& Buildings = GetBuildings();
	for (int32 Index = Buildings.Num() - 1; Index >= 0; --Index)
	{
		if (Buildings[Index].Id == BuildingId)
		{
			Buildings.RemoveAt(Index);
			return true;
		}
	}
	return false;
}

int32 FCBGBuildingRegistry::Count()
{
	return GetBuildings().Num();
}

TArray<FCBGBuildingRecord>& FCBGBuildingRegistry::GetBuildings()
{
	return GetInstance().Buildings;
}
