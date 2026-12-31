#include "CBGP1P2Catalog.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	constexpr double WGS84_A = 6378137.0;
	constexpr double WGS84_E2 = 0.00669437999014;

	FVector3d EcefOf(double LonDeg, double LatDeg, double H)
	{
		const double Lo = FMath::DegreesToRadians(LonDeg);
		const double La = FMath::DegreesToRadians(LatDeg);
		const double Sl = FMath::Sin(Lo);
		const double Cl = FMath::Cos(Lo);
		const double Sp = FMath::Sin(La);
		const double Cp = FMath::Cos(La);
		const double N = WGS84_A / FMath::Sqrt(1.0 - WGS84_E2 * Sp * Sp);
		return FVector3d((N + H) * Cp * Cl, (N + H) * Cp * Sl, (N * (1.0 - WGS84_E2) + H) * Sp);
	}

	void EnuBasis(double LonDeg, double LatDeg, FVector3d& OutE, FVector3d& OutN, FVector3d& OutU)
	{
		const double Lo = FMath::DegreesToRadians(LonDeg);
		const double La = FMath::DegreesToRadians(LatDeg);
		const double Sl = FMath::Sin(Lo);
		const double Cl = FMath::Cos(Lo);
		const double Sp = FMath::Sin(La);
		const double Cp = FMath::Cos(La);
		OutE = FVector3d(-Sl, Cl, 0.0);
		OutN = FVector3d(-Sp * Cl, -Sp * Sl, Cp);
		OutU = FVector3d(Cp * Cl, Cp * Sl, Sp);
	}

	FVector LlHToUeCm(double Lon, double Lat, double AltM, const FVector3d& OriginEcef, const FVector3d& E, const FVector3d& N, const FVector3d& U)
	{
		const FVector3d P = EcefOf(Lon, Lat, AltM);
		const FVector3d D = P - OriginEcef;
		const double East = FVector3d::DotProduct(D, E);
		const double North = FVector3d::DotProduct(D, N);
		const double Up = FVector3d::DotProduct(D, U);
		return FVector(static_cast<float>(East * 100.0), static_cast<float>(-North * 100.0), static_cast<float>(Up * 100.0));
	}

	TArray<FString> SplitCsvLine(const FString& Line)
	{
		TArray<FString> Fields;
		FString Current;
		bool bInQuotes = false;
		for (int32 i = 0; i < Line.Len(); ++i)
		{
			const TCHAR C = Line[i];
			if (C == TEXT('"'))
			{
				bInQuotes = !bInQuotes;
				continue;
			}
			if (C == TEXT(',') && !bInQuotes)
			{
				Fields.Add(Current);
				Current.Reset();
				continue;
			}
			Current.AppendChar(C);
		}
		Fields.Add(Current);
		return Fields;
	}

	float ParseFloatField(const TMap<FString, int32>& Col, const TArray<FString>& Fields, const TCHAR* Name, float Default = 0.f)
	{
		if (const int32* Idx = Col.Find(Name))
		{
			if (Fields.IsValidIndex(*Idx))
			{
				return FCString::Atof(*Fields[*Idx]);
			}
		}
		return Default;
	}

	FString ParseStringField(const TMap<FString, int32>& Col, const TArray<FString>& Fields, const TCHAR* Name)
	{
		if (const int32* Idx = Col.Find(Name))
		{
			if (Fields.IsValidIndex(*Idx))
			{
				return Fields[*Idx].TrimStartAndEnd();
			}
		}
		return FString();
	}

	bool HasColumn(const TMap<FString, int32>& Col, const TCHAR* Name)
	{
		return Col.Contains(Name);
	}
}

FString FCBGP1P2Catalog::DefaultCsvPath()
{
	const FString Dir = FPaths::ProjectDir() / TEXT("Data/ShushanPCG/p1p2_tif_region");
	const FString Preferred = FPaths::ConvertRelativePathToFull(Dir / TEXT("tif_region_buildings_ue.csv"));
	if (FPaths::FileExists(Preferred))
	{
		return Preferred;
	}
	return FPaths::ConvertRelativePathToFull(Dir / TEXT("buildings_with_template.csv"));
}

bool FCBGP1P2Catalog::LoadBuildingsWithTemplate(
	const FString& CsvPath,
	TArray<FCBGBuildingRecord>& OutBuildings,
	FString& OutError)
{
	OutBuildings.Reset();
	OutError.Reset();

	if (!FPaths::FileExists(CsvPath))
	{
		OutError = FString::Printf(TEXT("TIF-region CSV not found: %s"), *CsvPath);
		return false;
	}

	FString Content;
	if (!FFileHelper::LoadFileToString(Content, *CsvPath))
	{
		OutError = FString::Printf(TEXT("Failed to read CSV: %s"), *CsvPath);
		return false;
	}

	TArray<FString> Lines;
	Content.ParseIntoArrayLines(Lines, /*bCullEmpty=*/true);
	if (Lines.Num() < 2)
	{
		OutError = TEXT("CSV has no data rows");
		return false;
	}

	const TArray<FString> Header = SplitCsvLine(Lines[0]);
	TMap<FString, int32> Col;
	for (int32 i = 0; i < Header.Num(); ++i)
	{
		Col.Add(Header[i].TrimStartAndEnd(), i);
	}

	const bool bHasUe = HasColumn(Col, TEXT("UE_X")) && HasColumn(Col, TEXT("UE_Y")) && HasColumn(Col, TEXT("UE_Z"));
	const bool bHasLonLat =
		(HasColumn(Col, TEXT("obb_lon")) || HasColumn(Col, TEXT("Lon")))
		&& (HasColumn(Col, TEXT("obb_lat")) || HasColumn(Col, TEXT("Lat")));
	const bool bHasSize =
		(HasColumn(Col, TEXT("w_m")) || HasColumn(Col, TEXT("W_m")))
		&& (HasColumn(Col, TEXT("d_m")) || HasColumn(Col, TEXT("D_m")))
		&& (HasColumn(Col, TEXT("h_m")) || HasColumn(Col, TEXT("H_m")));

	if (!bHasSize || (!bHasUe && !bHasLonLat))
	{
		OutError = TEXT("CSV missing size (W/D/H) or pose (UE_XYZ / lon-lat) columns");
		return false;
	}

	FVector3d OriginEcef = EcefOf(OriginLon, OriginLat, OriginH);
	FVector3d E, N, U;
	EnuBasis(OriginLon, OriginLat, E, N, U);

	for (int32 Li = 1; Li < Lines.Num(); ++Li)
	{
		const TArray<FString> Fields = SplitCsvLine(Lines[Li]);
		if (Fields.Num() < 3)
		{
			continue;
		}

		FString ObjectIdStr = ParseStringField(Col, Fields, TEXT("objectid"));
		if (ObjectIdStr.IsEmpty())
		{
			ObjectIdStr = ParseStringField(Col, Fields, TEXT("ObjectId"));
		}
		const int32 ObjectId = FCString::Atoi(*ObjectIdStr);

		float W = ParseFloatField(Col, Fields, TEXT("w_m"));
		if (W <= 0.f) W = ParseFloatField(Col, Fields, TEXT("W_m"));
		float D = ParseFloatField(Col, Fields, TEXT("d_m"));
		if (D <= 0.f) D = ParseFloatField(Col, Fields, TEXT("D_m"));
		float H = ParseFloatField(Col, Fields, TEXT("h_m"));
		if (H <= 0.f) H = ParseFloatField(Col, Fields, TEXT("H_m"));
		if (W <= 0.05f || D <= 0.05f || H <= 0.05f)
		{
			continue;
		}

		float YawEnu = ParseFloatField(Col, Fields, TEXT("yaw_deg"));
		if (YawEnu == 0.f && HasColumn(Col, TEXT("YawEnuDeg")))
		{
			YawEnu = ParseFloatField(Col, Fields, TEXT("YawEnuDeg"));
		}
		float UeYaw = ParseFloatField(Col, Fields, TEXT("YawDeg"), -YawEnu);
		if (!HasColumn(Col, TEXT("YawDeg")))
		{
			UeYaw = -YawEnu;
		}

		FString TemplateId = ParseStringField(Col, Fields, TEXT("template_id"));
		if (TemplateId.IsEmpty())
		{
			TemplateId = ParseStringField(Col, Fields, TEXT("TemplateId"));
		}
		int32 Cluster = static_cast<int32>(ParseFloatField(Col, Fields, TEXT("cluster_index"), -1.f));
		if (Cluster < 0 && HasColumn(Col, TEXT("ClusterIndex")))
		{
			Cluster = static_cast<int32>(ParseFloatField(Col, Fields, TEXT("ClusterIndex"), -1.f));
		}
		const int32 KeepWhite = static_cast<int32>(ParseFloatField(Col, Fields, TEXT("keep_white"), 0.f));
		int32 FloorsEst = FMath::Max(1, static_cast<int32>(ParseFloatField(Col, Fields, TEXT("floors_est"), 0.f)));
		if (FloorsEst <= 0)
		{
			FloorsEst = FMath::Max(1, static_cast<int32>(ParseFloatField(Col, Fields, TEXT("Floors"), FMath::RoundToFloat(H / 3.3f))));
		}
		FString Gml = ParseStringField(Col, Fields, TEXT("gml_id"));
		if (Gml.IsEmpty())
		{
			Gml = ParseStringField(Col, Fields, TEXT("GmlId"));
		}

		FVector WorldCm;
		if (bHasUe)
		{
			WorldCm = FVector(
				ParseFloatField(Col, Fields, TEXT("UE_X")),
				ParseFloatField(Col, Fields, TEXT("UE_Y")),
				ParseFloatField(Col, Fields, TEXT("UE_Z")));
		}
		else
		{
			double Lon = ParseFloatField(Col, Fields, TEXT("obb_lon"));
			if (Lon == 0.0) Lon = ParseFloatField(Col, Fields, TEXT("Lon"));
			double Lat = ParseFloatField(Col, Fields, TEXT("obb_lat"));
			if (Lat == 0.0) Lat = ParseFloatField(Col, Fields, TEXT("Lat"));
			const double CenterAlt = GroundAlt + static_cast<double>(H) * 0.5;
			WorldCm = LlHToUeCm(Lon, Lat, CenterAlt, OriginEcef, E, N, U);
		}

		FCBGBuildingRecord Rec;
		Rec.Id = FString::Printf(TEXT("OID_%d"), ObjectId);
		Rec.Num = ObjectId;
		Rec.W = W;
		Rec.D = D;
		Rec.HeightM = H;
		Rec.Floors = FloorsEst;
		Rec.YawDeg = -UeYaw; // PreviewWorld applies UE yaw as -YawDeg (ENU); store ENU here.
		// If CSV already gave UE yaw in YawDeg, Preview uses SetActorRotation(0, -B.YawDeg).
		// We want final actor yaw = UeYaw, so store YawDeg such that -YawDeg == UeYaw => YawDeg = -UeYaw.
		Rec.TemplateId = TemplateId;
		Rec.ClusterIndex = Cluster;
		Rec.FeatureId = Gml.IsEmpty() ? FString::Printf(TEXT("%d"), ObjectId) : Gml;
		Rec.Primitive = TemplateId.IsEmpty() ? TEXT("TIF") : TemplateId;
		Rec.Lod = 1;
		Rec.bWorldPose = true;
		Rec.WorldLocationCm = WorldCm;
		Rec.StyleIndex = FMath::Max(0, Cluster);
		Rec.Status = KeepWhite != 0 ? ECBGBuildingStatus::Raw : ECBGBuildingStatus::Done;

		if (H >= 50.f)
		{
			Rec.Type = ECBGBuildingType::Office;
		}
		else if (FMath::Max(W, D) / FMath::Max(FMath::Min(W, D), 0.1f) >= 3.5f)
		{
			Rec.Type = ECBGBuildingType::Commercial;
		}
		else
		{
			Rec.Type = ECBGBuildingType::Residential;
		}

		OutBuildings.Add(Rec);
	}

	if (OutBuildings.Num() == 0)
	{
		OutError = TEXT("CSV parsed 0 buildings");
		return false;
	}

	OutBuildings.Sort([](const FCBGBuildingRecord& A, const FCBGBuildingRecord& B)
	{
		if (A.TemplateId == B.TemplateId)
		{
			return A.Num < B.Num;
		}
		return A.TemplateId < B.TemplateId;
	});

	return true;
}