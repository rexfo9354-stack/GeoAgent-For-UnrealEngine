#include "CBGMockData.h"

namespace CBGMockPrivate
{
	struct FMulberry32
	{
		uint32 State = 0;
		explicit FMulberry32(uint32 Seed) : State(Seed) {}
		float Next()
		{
			State += 0x6D2B79F5u;
			uint32 T = State;
			T = (T ^ (T >> 15)) * (T | 1u);
			T ^= T + ((T ^ (T >> 7)) * (T | 61u));
			return float((T ^ (T >> 14)) >> 0) / 4294967296.f;
		}
	};

	float Clamp01(float V) { return FMath::Clamp(V, 0.f, 1.f); }
}

FLinearColor FCBGMockData::ParseHexColor(const TCHAR* Hex)
{
	FString S(Hex);
	S.ReplaceInline(TEXT("#"), TEXT(""));
	if (S.Len() < 6)
	{
		return FLinearColor::Gray;
	}
	auto HexVal = [](TCHAR C) -> int32
	{
		if (C >= '0' && C <= '9') return C - '0';
		if (C >= 'a' && C <= 'f') return C - 'a' + 10;
		if (C >= 'A' && C <= 'F') return C - 'A' + 10;
		return 0;
	};
	const int32 R = HexVal(S[0]) * 16 + HexVal(S[1]);
	const int32 G = HexVal(S[2]) * 16 + HexVal(S[3]);
	const int32 B = HexVal(S[4]) * 16 + HexVal(S[5]);
	return FLinearColor(R / 255.f, G / 255.f, B / 255.f, 1.f);
}

const TArray<FCBGStyleDef>& FCBGMockData::GetStyles()
{
	static TArray<FCBGStyleDef> Styles;
	if (Styles.Num() == 0)
	{
		auto Add = [](const TCHAR* CN, const TCHAR* EN, const TCHAR* Wall, const TCHAR* Glass,
			int32 Cell, float WR, float HR, ECBGRoofKind Roof, bool bBal)
		{
			FCBGStyleDef S;
			S.NameCN = CN;
			S.NameEN = EN;
			S.WallColor = ParseHexColor(Wall);
			S.GlassColor = ParseHexColor(Glass);
			S.Cell = Cell;
			S.WindowRatio = WR;
			S.HeightRatio = HR;
			S.Roof = Roof;
			S.bBalcony = bBal;
			Styles.Add(S);
		};

		Add(TEXT("现代玻璃塔"), TEXT("Modern Glass"), TEXT("#8e99a8"), TEXT("#5d7f9d"), 13, 0.80f, 0.74f, ECBGRoofKind::Flat, false);
		Add(TEXT("新古典住宅"), TEXT("Neo-Classical"), TEXT("#c8bfae"), TEXT("#6a6b64"), 12, 0.44f, 0.66f, ECBGRoofKind::Cornice, true);
		Add(TEXT("红砖公寓"), TEXT("Brick Apartment"), TEXT("#9b6a58"), TEXT("#53626a"), 11, 0.40f, 0.60f, ECBGRoofKind::Flat, true);
		Add(TEXT("装饰艺术"), TEXT("Art Deco"), TEXT("#b8a894"), TEXT("#5b6a77"), 12, 0.50f, 0.70f, ECBGRoofKind::Step, true);
		Add(TEXT("高层办公"), TEXT("Office Tower"), TEXT("#7f8b98"), TEXT("#527390"), 13, 0.86f, 0.80f, ECBGRoofKind::Flat, false);
		Add(TEXT("工业厂房"), TEXT("Industrial"), TEXT("#8a8a83"), TEXT("#4c5e67"), 16, 0.70f, 0.44f, ECBGRoofKind::Saw, false);
		Add(TEXT("当代中国住宅"), TEXT("CN Residential"), TEXT("#d4cec2"), TEXT("#6c8496"), 12, 0.54f, 0.62f, ECBGRoofKind::Flat, true);
		Add(TEXT("商业综合体"), TEXT("Mixed Use"), TEXT("#93a0ab"), TEXT("#5c849f"), 12, 0.74f, 0.62f, ECBGRoofKind::Flat, false);
		Add(TEXT("新中式"), TEXT("New Chinese"), TEXT("#b9af9f"), TEXT("#5a6b6a"), 11, 0.42f, 0.58f, ECBGRoofKind::Eave, true);
		Add(TEXT("极简白盒"), TEXT("Minimal"), TEXT("#d7d8d5"), TEXT("#78888f"), 18, 0.30f, 0.50f, ECBGRoofKind::Flat, false);
		Add(TEXT("玻璃幕墙"), TEXT("Curtain Wall"), TEXT("#6c8195"), TEXT("#4e7ea3"), 9, 0.94f, 0.88f, ECBGRoofKind::Flat, false);
		Add(TEXT("旧城改造"), TEXT("Urban Renewal"), TEXT("#a89a88"), TEXT("#5e6e74"), 10, 0.36f, 0.55f, ECBGRoofKind::Cornice, true);
	}
	return Styles;
}

const TArray<FCBGPartDef>& FCBGMockData::GetParts()
{
	static TArray<FCBGPartDef> Parts;
	if (Parts.Num() == 0)
	{
		Parts.Add({TEXT("窗户"), TEXT("Window_Punch_A")});
		Parts.Add({TEXT("窗户"), TEXT("Window_Ribbon_B")});
		Parts.Add({TEXT("窗户"), TEXT("Window_Curtain_C")});
		Parts.Add({TEXT("阳台"), TEXT("Balcony_Concrete")});
		Parts.Add({TEXT("栏杆"), TEXT("Railing_Glass")});
		Parts.Add({TEXT("栏杆"), TEXT("Railing_Metal")});
		Parts.Add({TEXT("屋顶"), TEXT("Roof_Flat_Para")});
		Parts.Add({TEXT("屋顶"), TEXT("Roof_Cornice")});
		Parts.Add({TEXT("屋顶"), TEXT("Roof_Sawtooth")});
		Parts.Add({TEXT("檐口"), TEXT("Cornice_Band")});
	}
	return Parts;
}

TArray<FCBGBuildingRecord> FCBGMockData::BuildCity(uint32 Seed)
{
	using namespace CBGMockPrivate;
	FMulberry32 Rng(Seed);
	TArray<FCBGBuildingRecord> Buildings;

	constexpr float CITY = 640.f;
	constexpr int32 N = 5;
	constexpr float BL = 108.f;
	constexpr float GAP = 20.f;

	auto StylePool = [](ECBGBuildingType Type) -> TArray<int32>
	{
		switch (Type)
		{
		case ECBGBuildingType::Residential: return {1, 2, 6, 8, 11};
		case ECBGBuildingType::Commercial:  return {7, 3, 0};
		case ECBGBuildingType::Office:      return {4, 0, 10};
		case ECBGBuildingType::Industrial:  return {5, 11};
		default: return {0};
		}
	};

	int32 Id = 1;
	for (int32 Gy = 0; Gy < N; ++Gy)
	{
		for (int32 Gx = 0; Gx < N; ++Gx)
		{
			const float Bx = 20.f + Gx * (BL + GAP);
			const float By = 20.f + Gy * (BL + GAP);
			const float Cx = CITY * 0.5f;
			const float Cy = CITY * 0.5f;
			const float Dc = FMath::Sqrt(FMath::Square(Bx + BL * 0.5f - Cx) + FMath::Square(By + BL * 0.5f - Cy));
			const float Core = 1.f - Clamp01(Dc / 470.f);

			const bool bTwo = Rng.Next() < 0.34f;
			const float W1 = bTwo ? (52.f + Rng.Next() * 22.f) : (62.f + Rng.Next() * 26.f);
			const float D1 = bTwo ? (52.f + Rng.Next() * 22.f) : (62.f + Rng.Next() * 26.f);
			const float Tier = Rng.Next();
			int32 Floors1;
			if (Tier < 0.30f)
			{
				Floors1 = 3 + int32(Rng.Next() * 4.f);
			}
			else if (Tier < 0.78f)
			{
				Floors1 = 8 + int32(Rng.Next() * 8.f);
			}
			else
			{
				Floors1 = FMath::RoundToInt(18.f + Core * 12.f + Rng.Next() * 5.f);
			}
			Floors1 = FMath::Max(3, Floors1);

			ECBGBuildingType Type = Floors1 >= 17
				? ECBGBuildingType::Office
				: (Floors1 >= 11 ? ECBGBuildingType::Commercial : ECBGBuildingType::Residential);
			const TArray<int32> Pool = StylePool(Type);
			const int32 Style = Pool[FMath::Clamp(int32(Rng.Next() * Pool.Num()), 0, Pool.Num() - 1)];
			const ECBGBuildingStatus Status = Rng.Next() < 0.52f ? ECBGBuildingStatus::Done : ECBGBuildingStatus::Raw;

			FCBGBuildingRecord A;
			A.Id = FString::Printf(TEXT("B%03d"), Id);
			A.Num = Id;
			A.X = Bx + (BL - W1) * 0.5f + (Rng.Next() - 0.5f) * 8.f;
			A.Y = By + (BL - D1) * 0.5f + (Rng.Next() - 0.5f) * 8.f;
			A.W = W1;
			A.D = D1;
			A.Floors = Floors1;
			A.Type = Type;
			A.StyleIndex = Style;
			A.Status = Status;
			A.FeatureId = FString::Printf(TEXT("0x%X"), 0x1F00 + Id * 7);
			A.Primitive = FString::Printf(TEXT("0%d"), 1 + (Id % 9));
			A.Lod = 1 + (Id % 3);
			Buildings.Add(A);
			++Id;

			if (bTwo)
			{
				const float W2 = 26.f + Rng.Next() * 16.f;
				const float D2 = 26.f + Rng.Next() * 16.f;
				FCBGBuildingRecord B;
				B.Id = FString::Printf(TEXT("B%03d"), Id);
				B.Num = Id;
				B.X = Bx + (Rng.Next() < 0.5f ? 6.f : BL - W2 - 6.f);
				B.Y = By + (Rng.Next() < 0.5f ? 6.f : BL - D2 - 6.f);
				B.W = W2;
				B.D = D2;
				B.Floors = FMath::Max(2, FMath::RoundToInt(3.f + Rng.Next() * 6.f));
				B.Type = ECBGBuildingType::Commercial;
				B.StyleIndex = 7;
				B.Status = Rng.Next() < 0.55f ? ECBGBuildingStatus::Done : ECBGBuildingStatus::Raw;
				B.FeatureId = FString::Printf(TEXT("0x%X"), 0x1F00 + Id * 7);
				B.Primitive = FString::Printf(TEXT("0%d"), 1 + (Id % 9));
				B.Lod = 1 + (Id % 2);
				Buildings.Add(B);
				++Id;
			}
		}
	}

	Buildings.Sort([](const FCBGBuildingRecord& L, const FCBGBuildingRecord& R)
	{
		return (L.X + L.Y) < (R.X + R.Y);
	});

	if (Buildings.Num() > 0)
	{
		const int32 Mid = Buildings.Num() / 2;
		if (Buildings[Mid].Status != ECBGBuildingStatus::Done)
		{
			Buildings[Mid].Status = ECBGBuildingStatus::Done;
			Buildings[Mid].StyleIndex = 0;
		}
	}

	return Buildings;
}
