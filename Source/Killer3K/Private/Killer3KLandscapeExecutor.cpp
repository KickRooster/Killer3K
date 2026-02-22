#include "Killer3KLandscapeExecutor.h"
#include "Editor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Landscape.h"
#include "LandscapeProxy.h"
#include "LandscapeInfo.h"
#include "LandscapeEdit.h"
#include "ScopedTransaction.h"
#include "Dom/JsonObject.h"

TArray<FString> FKiller3KLandscapeExecutor::GetSupportedCommandTypes() const
{
	return { TEXT("CreateLandscape"), TEXT("SculptLandscape"), TEXT("PaintLandscape") };
}

FString FKiller3KLandscapeExecutor::GetCommandDescription() const
{
	return TEXT(
		"CreateLandscape: Create a landscape/terrain in the current level.\n"
		"  params:\n"
		"    Terrain (optional): 'Flat', 'Random', 'Mountains', 'Islands', 'Valley', 'Terraced'. Default 'Flat'\n"
		"    Amplitude (optional): Height variation, default 5000\n"
		"    Roughness (optional): Terrain roughness 0.0-1.0, default 0.5\n"
		"    Seed (optional): Random seed for reproducibility\n"
		"    SectionsPerComponent (optional): default 1. Values: 1, 3, 5, 7\n"
		"    ComponentCountX (optional): default 8\n"
		"    ComponentCountY (optional): default 8\n"
		"    QuadsPerSection (optional): default 63. Values: 7, 15, 31, 63, 127, 255\n"
		"    LocationX, LocationY, LocationZ (optional): World position\n"
		"    ScaleX, ScaleY, ScaleZ (optional): default 100, 100, 100\n"
		"\n"
		"SculptLandscape: Modify an existing landscape heightmap with a brush.\n"
		"  params:\n"
		"    TargetLandscape (optional): Actor label of landscape. Uses first found if omitted\n"
		"    Operation (required): 'Raise', 'Lower', 'Smooth', 'Flatten'\n"
		"    CenterX, CenterY (required): World-space brush center\n"
		"    Radius (optional): Brush radius in world units, default 1000\n"
		"    Strength (optional): Effect strength 0.0-1.0, default 0.5\n"
		"\n"
		"PaintLandscape: Auto-paint landscape layer based on height/slope rules.\n"
		"  params:\n"
		"    TargetLandscape (optional): Actor label of landscape. Uses first found if omitted\n"
		"    LayerName (required): Name of the landscape layer to paint\n"
		"    HeightMin (optional): Minimum height for painting, default -999999\n"
		"    HeightMax (optional): Maximum height for painting, default 999999\n"
		"    SlopeMin (optional): Minimum slope angle in degrees, default 0\n"
		"    SlopeMax (optional): Maximum slope angle in degrees, default 90"
	);
}

bool FKiller3KLandscapeExecutor::Execute(const FKiller3KCommand& Command, FString& OutResult)
{
	if (Command.CommandType.Equals(TEXT("SculptLandscape"), ESearchCase::IgnoreCase))
		return SculptLandscape(Command.Parameters, OutResult);
	if (Command.CommandType.Equals(TEXT("PaintLandscape"), ESearchCase::IgnoreCase))
		return PaintLandscape(Command.Parameters, OutResult);
	return CreateLandscape(Command.Parameters, OutResult);
}

TSharedPtr<FJsonObject> FKiller3KLandscapeExecutor::GetInputSchema() const
{
	auto Schema = MakeShared<FJsonObject>();
	Schema->SetStringField(TEXT("type"), TEXT("object"));
	auto Props = MakeShared<FJsonObject>();

	auto Terrain = MakeShared<FJsonObject>();
	Terrain->SetStringField(TEXT("type"), TEXT("string"));
	Terrain->SetStringField(TEXT("description"), TEXT("Flat or Random, default Flat"));
	TArray<TSharedPtr<FJsonValue>> TerrainEnum;
	TerrainEnum.Add(MakeShared<FJsonValueString>(TEXT("Flat")));
	TerrainEnum.Add(MakeShared<FJsonValueString>(TEXT("Random")));
	TerrainEnum.Add(MakeShared<FJsonValueString>(TEXT("Mountains")));
	TerrainEnum.Add(MakeShared<FJsonValueString>(TEXT("Islands")));
	TerrainEnum.Add(MakeShared<FJsonValueString>(TEXT("Valley")));
	TerrainEnum.Add(MakeShared<FJsonValueString>(TEXT("Terraced")));
	Terrain->SetArrayField(TEXT("enum"), TerrainEnum);
	Props->SetObjectField(TEXT("Terrain"), Terrain);

	auto Amplitude = MakeShared<FJsonObject>();
	Amplitude->SetStringField(TEXT("type"), TEXT("number"));
	Amplitude->SetStringField(TEXT("description"), TEXT("Height variation for Random, default 5000"));
	Props->SetObjectField(TEXT("Amplitude"), Amplitude);

	auto Roughness = MakeShared<FJsonObject>();
	Roughness->SetStringField(TEXT("type"), TEXT("number"));
	Roughness->SetStringField(TEXT("description"), TEXT("Terrain roughness 0-1, default 0.5"));
	Props->SetObjectField(TEXT("Roughness"), Roughness);

	auto SeedProp = MakeShared<FJsonObject>();
	SeedProp->SetStringField(TEXT("type"), TEXT("integer"));
	SeedProp->SetStringField(TEXT("description"), TEXT("Random seed"));
	Props->SetObjectField(TEXT("Seed"), SeedProp);

	for (const auto& [Key, Desc] : TArray<TPair<FString,FString>>{
		{TEXT("SectionsPerComponent"), TEXT("default 1. Values: 1,3,5,7")},
		{TEXT("ComponentCountX"), TEXT("default 8")},
		{TEXT("ComponentCountY"), TEXT("default 8")},
		{TEXT("QuadsPerSection"), TEXT("default 63. Values: 7,15,31,63,127,255")}})
	{
		auto F = MakeShared<FJsonObject>();
		F->SetStringField(TEXT("type"), TEXT("integer"));
		F->SetStringField(TEXT("description"), Desc);
		Props->SetObjectField(Key, F);
	}
	for (const FString& P : {TEXT("LocationX"),TEXT("LocationY"),TEXT("LocationZ"),
		TEXT("ScaleX"),TEXT("ScaleY"),TEXT("ScaleZ")})
	{
		auto F = MakeShared<FJsonObject>();
		F->SetStringField(TEXT("type"), TEXT("number"));
		Props->SetObjectField(P, F);
	}
	// SculptLandscape params
	auto Operation = MakeShared<FJsonObject>();
	Operation->SetStringField(TEXT("type"), TEXT("string"));
	Operation->SetStringField(TEXT("description"), TEXT("Raise, Lower, Smooth, or Flatten"));
	Props->SetObjectField(TEXT("Operation"), Operation);

	auto TargetLandscape = MakeShared<FJsonObject>();
	TargetLandscape->SetStringField(TEXT("type"), TEXT("string"));
	TargetLandscape->SetStringField(TEXT("description"), TEXT("Actor label of target landscape"));
	Props->SetObjectField(TEXT("TargetLandscape"), TargetLandscape);

	for (const FString& P : {TEXT("CenterX"), TEXT("CenterY"), TEXT("Radius"), TEXT("Strength")})
	{
		auto F = MakeShared<FJsonObject>();
		F->SetStringField(TEXT("type"), TEXT("number"));
		Props->SetObjectField(P, F);
	}

	// PaintLandscape params
	auto LayerName = MakeShared<FJsonObject>();
	LayerName->SetStringField(TEXT("type"), TEXT("string"));
	LayerName->SetStringField(TEXT("description"), TEXT("Landscape layer name to paint"));
	Props->SetObjectField(TEXT("LayerName"), LayerName);

	for (const FString& P : {TEXT("HeightMin"), TEXT("HeightMax"), TEXT("SlopeMin"), TEXT("SlopeMax")})
	{
		auto F = MakeShared<FJsonObject>();
		F->SetStringField(TEXT("type"), TEXT("number"));
		Props->SetObjectField(P, F);
	}

	Schema->SetObjectField(TEXT("properties"), Props);
	return Schema;
}

bool FKiller3KLandscapeExecutor::CreateLandscape(const TMap<FString, FString>& Params, FString& OutResult)
{
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World)
	{
		OutResult = TEXT("No active world");
		return false;
	}

	FString SectionsStr = Params.FindRef(TEXT("SectionsPerComponent"));
	int32 SectionsPerComponent = SectionsStr.IsEmpty() ? 1 : FCString::Atoi(*SectionsStr);

	FString CompXStr = Params.FindRef(TEXT("ComponentCountX"));
	FString CompYStr = Params.FindRef(TEXT("ComponentCountY"));
	int32 ComponentCountX = CompXStr.IsEmpty() ? 8 : FCString::Atoi(*CompXStr);
	int32 ComponentCountY = CompYStr.IsEmpty() ? 8 : FCString::Atoi(*CompYStr);

	FString QuadsStr = Params.FindRef(TEXT("QuadsPerSection"));
	int32 QuadsPerSection = QuadsStr.IsEmpty() ? 63 : FCString::Atoi(*QuadsStr);
	// Validate: must be (2^n - 1) so that WeightmapSize is power of 2
	TArray<int32> ValidQuads = {7, 15, 31, 63, 127, 255};
	if (!ValidQuads.Contains(QuadsPerSection))
	{
		QuadsPerSection = 63;
	}

	int32 QuadsPerComponent = SectionsPerComponent * QuadsPerSection;
	int32 SizeX = ComponentCountX * QuadsPerComponent + 1;
	int32 SizeY = ComponentCountY * QuadsPerComponent + 1;

	// Generate heightmap
	TArray<uint16> HeightData;
	HeightData.SetNum(SizeX * SizeY);

	FString TerrainType = Params.FindRef(TEXT("Terrain"));

	// Parse shared noise parameters
	FString AmpStr = Params.FindRef(TEXT("Amplitude"));
	FString RoughStr = Params.FindRef(TEXT("Roughness"));
	FString SeedStr = Params.FindRef(TEXT("Seed"));
	float Amplitude = AmpStr.IsEmpty() ? 5000.0f : FCString::Atof(*AmpStr);
	float Roughness = FMath::Clamp(RoughStr.IsEmpty() ? 0.5f : FCString::Atof(*RoughStr), 0.0f, 1.0f);
	float Seed = SeedStr.IsEmpty() ? FMath::FRand() * 10000.0f : FCString::Atof(*SeedStr);

	if (TerrainType.Equals(TEXT("Random"), ESearchCase::IgnoreCase))
	{
		// Multi-octave Perlin noise
		float BaseFreq = 0.002f + Roughness * 0.008f;
		int32 Octaves = 4 + FMath::RoundToInt(Roughness * 4);

		for (int32 Y = 0; Y < SizeY; Y++)
		{
			for (int32 X = 0; X < SizeX; X++)
			{
				float NoiseVal = 0.0f;
				float Freq = BaseFreq;
				float Amp = 1.0f;
				float TotalAmp = 0.0f;

				for (int32 Oct = 0; Oct < Octaves; Oct++)
				{
					FVector2D Pos((X + Seed) * Freq, (Y + Seed) * Freq);
					NoiseVal += FMath::PerlinNoise2D(Pos) * Amp;
					TotalAmp += Amp;
					Freq *= 2.0f;
					Amp *= 0.5f;
				}

				NoiseVal /= TotalAmp;
				float HeightNorm = (NoiseVal + 1.0f) * 0.5f;
				float HeightScaled = HeightNorm * Amplitude;
				HeightData[Y * SizeX + X] = FMath::Clamp<uint16>(32768 + (int32)HeightScaled, 0, 65535);
			}
		}
	}
	else if (TerrainType.Equals(TEXT("Mountains"), ESearchCase::IgnoreCase))
	{
		GenerateMountains(HeightData, SizeX, SizeY, Amplitude, Roughness, Seed);
	}
	else if (TerrainType.Equals(TEXT("Islands"), ESearchCase::IgnoreCase))
	{
		GenerateIslands(HeightData, SizeX, SizeY, Amplitude, Roughness, Seed);
	}
	else if (TerrainType.Equals(TEXT("Valley"), ESearchCase::IgnoreCase))
	{
		GenerateValley(HeightData, SizeX, SizeY, Amplitude, Roughness, Seed);
	}
	else if (TerrainType.Equals(TEXT("Terraced"), ESearchCase::IgnoreCase))
	{
		GenerateTerraced(HeightData, SizeX, SizeY, Amplitude, Roughness, Seed);
	}
	else
	{
		// Flat heightmap at mid-height
		for (int32 i = 0; i < HeightData.Num(); i++)
		{
			HeightData[i] = 32768;
		}
	}

	float LocX = FCString::Atof(*Params.FindRef(TEXT("LocationX")));
	float LocY = FCString::Atof(*Params.FindRef(TEXT("LocationY")));
	float LocZ = FCString::Atof(*Params.FindRef(TEXT("LocationZ")));

	FString ScaleXStr = Params.FindRef(TEXT("ScaleX"));
	FString ScaleYStr = Params.FindRef(TEXT("ScaleY"));
	FString ScaleZStr = Params.FindRef(TEXT("ScaleZ"));
	float ScaleX = ScaleXStr.IsEmpty() ? 100.0f : FCString::Atof(*ScaleXStr);
	float ScaleY = ScaleYStr.IsEmpty() ? 100.0f : FCString::Atof(*ScaleYStr);
	float ScaleZ = ScaleZStr.IsEmpty() ? 100.0f : FCString::Atof(*ScaleZStr);

	FScopedTransaction Transaction(FText::FromString(TEXT("Killer3K: Create Landscape")));

	FVector Location(LocX, LocY, LocZ);

	ALandscape* Landscape = World->SpawnActor<ALandscape>(Location, FRotator::ZeroRotator);
	if (!Landscape)
	{
		OutResult = TEXT("Failed to spawn landscape actor");
		return false;
	}

	// Create a valid GUID for the landscape (default is all-zeros = invalid)
	FGuid LandscapeGuid = FGuid::NewGuid();

	// UE 5.7 Import() looks up heightmap data with FGuid() (empty GUID = final/merged layer)
	FGuid FinalLayerGuid;  // default = invalid/empty, which is what Import expects
	TMap<FGuid, TArray<uint16>> HeightDataPerLayers;
	HeightDataPerLayers.Add(FinalLayerGuid, MoveTemp(HeightData));

	TMap<FGuid, TArray<FLandscapeImportLayerInfo>> MaterialLayerDataPerLayers;
	MaterialLayerDataPerLayers.Add(FinalLayerGuid, TArray<FLandscapeImportLayerInfo>());

	int32 MinX = 0;
	int32 MinY = 0;
	int32 MaxX = SizeX - 1;
	int32 MaxY = SizeY - 1;

	// Pass empty layers - Import() will call CreateDefaultLayer() automatically
	TArrayView<const FLandscapeLayer> EmptyLayers;

	Landscape->Import(
		LandscapeGuid,
		MinX, MinY, MaxX, MaxY,
		SectionsPerComponent, QuadsPerSection,
		HeightDataPerLayers,
		nullptr,
		MaterialLayerDataPerLayers,
		ELandscapeImportAlphamapType::Additive,
		EmptyLayers
	);

	Landscape->SetActorScale3D(FVector(ScaleX, ScaleY, ScaleZ));
	Landscape->RegisterAllComponents();

	FString Label = Params.FindRef(TEXT("Label"));
	if (!Label.IsEmpty())
	{
		Landscape->SetActorLabel(Label);
	}

	ULandscapeInfo* LandscapeInfo = Landscape->GetLandscapeInfo();
	if (LandscapeInfo)
	{
		LandscapeInfo->UpdateLayerInfoMap(Landscape);
	}

	OutResult = FString::Printf(TEXT("Created landscape: %dx%d components, resolution %dx%d at (%g, %g, %g)"),
		ComponentCountX, ComponentCountY, SizeX, SizeY, LocX, LocY, LocZ);
	return true;
}

// ============================================================
// Terrain Generation Algorithms
// ============================================================

void FKiller3KLandscapeExecutor::GenerateMountains(TArray<uint16>& HeightData, int32 SizeX, int32 SizeY, float Amplitude, float Roughness, float Seed)
{
	float BaseFreq = 0.003f + Roughness * 0.005f;
	int32 Octaves = 5 + FMath::RoundToInt(Roughness * 3);

	for (int32 Y = 0; Y < SizeY; Y++)
	{
		for (int32 X = 0; X < SizeX; X++)
		{
			float NoiseVal = 0.0f;
			float Freq = BaseFreq;
			float Amp = 1.0f;
			float TotalAmp = 0.0f;

			for (int32 Oct = 0; Oct < Octaves; Oct++)
			{
				FVector2D Pos((X + Seed) * Freq, (Y + Seed) * Freq);
				float N = FMath::Abs(FMath::PerlinNoise2D(Pos));
				N = 1.0f - N;  // Invert so ridges are peaks
				N = N * N;     // Sharpen ridges
				NoiseVal += N * Amp;
				TotalAmp += Amp;
				Freq *= 2.0f;
				Amp *= 0.5f;
			}

			NoiseVal /= TotalAmp;
			float HeightScaled = NoiseVal * Amplitude;
			HeightData[Y * SizeX + X] = FMath::Clamp<uint16>(32768 + (int32)HeightScaled, 0, 65535);
		}
	}
}

void FKiller3KLandscapeExecutor::GenerateIslands(TArray<uint16>& HeightData, int32 SizeX, int32 SizeY, float Amplitude, float Roughness, float Seed)
{
	float BaseFreq = 0.002f + Roughness * 0.008f;
	int32 Octaves = 4 + FMath::RoundToInt(Roughness * 4);
	float CenterX = SizeX * 0.5f;
	float CenterY = SizeY * 0.5f;
	float MaxRadius = FMath::Min(CenterX, CenterY);

	for (int32 Y = 0; Y < SizeY; Y++)
	{
		for (int32 X = 0; X < SizeX; X++)
		{
			float NoiseVal = 0.0f;
			float Freq = BaseFreq;
			float Amp = 1.0f;
			float TotalAmp = 0.0f;
			for (int32 Oct = 0; Oct < Octaves; Oct++)
			{
				FVector2D Pos((X + Seed) * Freq, (Y + Seed) * Freq);
				NoiseVal += FMath::PerlinNoise2D(Pos) * Amp;
				TotalAmp += Amp;
				Freq *= 2.0f;
				Amp *= 0.5f;
			}
			NoiseVal = (NoiseVal / TotalAmp + 1.0f) * 0.5f;

			// Radial falloff: 1.0 at center, 0.0 at edges
			float Dx = (X - CenterX) / MaxRadius;
			float Dy = (Y - CenterY) / MaxRadius;
			float Dist = FMath::Sqrt(Dx * Dx + Dy * Dy);
			float Falloff = FMath::Clamp(1.0f - Dist, 0.0f, 1.0f);
			Falloff = Falloff * Falloff;

			float HeightScaled = NoiseVal * Falloff * Amplitude;
			HeightData[Y * SizeX + X] = FMath::Clamp<uint16>(32768 + (int32)HeightScaled, 0, 65535);
		}
	}
}

void FKiller3KLandscapeExecutor::GenerateValley(TArray<uint16>& HeightData, int32 SizeX, int32 SizeY, float Amplitude, float Roughness, float Seed)
{
	float BaseFreq = 0.003f + Roughness * 0.005f;
	int32 Octaves = 5 + FMath::RoundToInt(Roughness * 3);

	for (int32 Y = 0; Y < SizeY; Y++)
	{
		for (int32 X = 0; X < SizeX; X++)
		{
			float NoiseVal = 0.0f;
			float Freq = BaseFreq;
			float Amp = 1.0f;
			float TotalAmp = 0.0f;

			for (int32 Oct = 0; Oct < Octaves; Oct++)
			{
				FVector2D Pos((X + Seed) * Freq, (Y + Seed) * Freq);
				float N = FMath::Abs(FMath::PerlinNoise2D(Pos));
				N = N * N;  // Valleys are the low points
				NoiseVal += N * Amp;
				TotalAmp += Amp;
				Freq *= 2.0f;
				Amp *= 0.5f;
			}

			NoiseVal /= TotalAmp;
			float HeightScaled = (1.0f - NoiseVal) * Amplitude;
			HeightData[Y * SizeX + X] = FMath::Clamp<uint16>(32768 + (int32)(HeightScaled - Amplitude * 0.5f), 0, 65535);
		}
	}
}

void FKiller3KLandscapeExecutor::GenerateTerraced(TArray<uint16>& HeightData, int32 SizeX, int32 SizeY, float Amplitude, float Roughness, float Seed)
{
	float BaseFreq = 0.002f + Roughness * 0.008f;
	int32 Octaves = 4 + FMath::RoundToInt(Roughness * 4);
	int32 TerraceCount = 8;

	for (int32 Y = 0; Y < SizeY; Y++)
	{
		for (int32 X = 0; X < SizeX; X++)
		{
			float NoiseVal = 0.0f;
			float Freq = BaseFreq;
			float Amp = 1.0f;
			float TotalAmp = 0.0f;
			for (int32 Oct = 0; Oct < Octaves; Oct++)
			{
				FVector2D Pos((X + Seed) * Freq, (Y + Seed) * Freq);
				NoiseVal += FMath::PerlinNoise2D(Pos) * Amp;
				TotalAmp += Amp;
				Freq *= 2.0f;
				Amp *= 0.5f;
			}
			NoiseVal = (NoiseVal / TotalAmp + 1.0f) * 0.5f;

			float Terraced = FMath::Floor(NoiseVal * TerraceCount) / (float)TerraceCount;
			float HeightScaled = Terraced * Amplitude;
			HeightData[Y * SizeX + X] = FMath::Clamp<uint16>(32768 + (int32)HeightScaled, 0, 65535);
		}
	}
}

// ============================================================
// Helper
// ============================================================

ALandscapeProxy* FKiller3KLandscapeExecutor::FindLandscapeByLabel(UWorld* World, const FString& Label)
{
	for (TActorIterator<ALandscapeProxy> It(World); It; ++It)
	{
		if (Label.IsEmpty() || (*It)->GetActorLabel().Equals(Label, ESearchCase::IgnoreCase))
		{
			return *It;
		}
	}
	return nullptr;
}

// ============================================================
// SculptLandscape
// ============================================================

bool FKiller3KLandscapeExecutor::SculptLandscape(const TMap<FString, FString>& Params, FString& OutResult)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World) { OutResult = TEXT("No active world"); return false; }

	ALandscapeProxy* Landscape = FindLandscapeByLabel(World, Params.FindRef(TEXT("TargetLandscape")));
	if (!Landscape) { OutResult = TEXT("No landscape found"); return false; }

	ULandscapeInfo* LandscapeInfo = Landscape->GetLandscapeInfo();
	if (!LandscapeInfo) { OutResult = TEXT("No landscape info"); return false; }

	FString OpStr = Params.FindRef(TEXT("Operation"));
	if (OpStr.IsEmpty()) { OutResult = TEXT("Operation is required (Raise/Lower/Smooth/Flatten)"); return false; }

	float CenterX = FCString::Atof(*Params.FindRef(TEXT("CenterX")));
	float CenterY = FCString::Atof(*Params.FindRef(TEXT("CenterY")));
	FString RadStr = Params.FindRef(TEXT("Radius"));
	float Radius = RadStr.IsEmpty() ? 1000.0f : FCString::Atof(*RadStr);
	FString StrStr = Params.FindRef(TEXT("Strength"));
	float Strength = FMath::Clamp(StrStr.IsEmpty() ? 0.5f : FCString::Atof(*StrStr), 0.0f, 1.0f);

	FScopedTransaction Transaction(FText::FromString(TEXT("Killer3K: Sculpt Landscape")));

	FTransform LandscapeTransform = Landscape->GetTransform();
	FVector LocalCenter = LandscapeTransform.InverseTransformPosition(FVector(CenterX, CenterY, 0));
	float LocalRadius = Radius / LandscapeTransform.GetScale3D().X;

	int32 X1 = FMath::FloorToInt(LocalCenter.X - LocalRadius);
	int32 Y1 = FMath::FloorToInt(LocalCenter.Y - LocalRadius);
	int32 X2 = FMath::CeilToInt(LocalCenter.X + LocalRadius);
	int32 Y2 = FMath::CeilToInt(LocalCenter.Y + LocalRadius);

	int32 Width = X2 - X1 + 1;
	int32 Height = Y2 - Y1 + 1;
	if (Width <= 0 || Height <= 0) { OutResult = TEXT("Brush area is empty"); return false; }

	FLandscapeEditDataInterface EditData(LandscapeInfo);
	TArray<uint16> HeightData;
	HeightData.SetNum(Width * Height);
	EditData.GetHeightDataFast(X1, Y1, X2, Y2, HeightData.GetData(), 0);

	// For Flatten: use center height as target
	int32 CenterIdxX = FMath::Clamp((int32)(LocalCenter.X - X1), 0, Width - 1);
	int32 CenterIdxY = FMath::Clamp((int32)(LocalCenter.Y - Y1), 0, Height - 1);
	uint16 FlattenHeight = HeightData[CenterIdxY * Width + CenterIdxX];

	for (int32 Y = 0; Y < Height; Y++)
	{
		for (int32 X = 0; X < Width; X++)
		{
			float Dx = (X + X1) - LocalCenter.X;
			float Dy = (Y + Y1) - LocalCenter.Y;
			float Dist = FMath::Sqrt(Dx * Dx + Dy * Dy);
			if (Dist > LocalRadius) continue;

			float Falloff = 1.0f - (Dist / LocalRadius);
			Falloff = Falloff * Falloff;
			float EffectStrength = Strength * Falloff;

			int32 Idx = Y * Width + X;
			uint16& H = HeightData[Idx];

			if (OpStr.Equals(TEXT("Raise"), ESearchCase::IgnoreCase))
			{
				H = (uint16)FMath::Clamp((int32)H + (int32)(EffectStrength * 500), 0, 65535);
			}
			else if (OpStr.Equals(TEXT("Lower"), ESearchCase::IgnoreCase))
			{
				H = (uint16)FMath::Clamp((int32)H - (int32)(EffectStrength * 500), 0, 65535);
			}
			else if (OpStr.Equals(TEXT("Flatten"), ESearchCase::IgnoreCase))
			{
				H = (uint16)FMath::Lerp((float)H, (float)FlattenHeight, EffectStrength);
			}
			else if (OpStr.Equals(TEXT("Smooth"), ESearchCase::IgnoreCase))
			{
				int32 Sum = 0;
				int32 Count = 0;
				for (int32 Dy2 = -1; Dy2 <= 1; Dy2++)
				{
					for (int32 Dx2 = -1; Dx2 <= 1; Dx2++)
					{
						int32 Nx = X + Dx2;
						int32 Ny = Y + Dy2;
						if (Nx >= 0 && Nx < Width && Ny >= 0 && Ny < Height)
						{
							Sum += HeightData[Ny * Width + Nx];
							Count++;
						}
					}
				}
				uint16 Avg = (uint16)(Sum / Count);
				H = (uint16)FMath::Lerp((float)H, (float)Avg, EffectStrength);
			}
		}
	}

	EditData.SetHeightData(X1, Y1, X2, Y2, HeightData.GetData(), 0, true);

	OutResult = FString::Printf(TEXT("Sculpted landscape '%s': %s at (%.0f, %.0f) radius=%.0f strength=%.2f"),
		*Landscape->GetActorLabel(), *OpStr, CenterX, CenterY, Radius, Strength);
	return true;
}

// ============================================================
// PaintLandscape
// ============================================================

bool FKiller3KLandscapeExecutor::PaintLandscape(const TMap<FString, FString>& Params, FString& OutResult)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World) { OutResult = TEXT("No active world"); return false; }

	ALandscapeProxy* Landscape = FindLandscapeByLabel(World, Params.FindRef(TEXT("TargetLandscape")));
	if (!Landscape) { OutResult = TEXT("No landscape found"); return false; }

	ULandscapeInfo* LandscapeInfo = Landscape->GetLandscapeInfo();
	if (!LandscapeInfo) { OutResult = TEXT("No landscape info"); return false; }

	FString LayerName = Params.FindRef(TEXT("LayerName"));
	if (LayerName.IsEmpty()) { OutResult = TEXT("LayerName is required"); return false; }

	FString HMinStr = Params.FindRef(TEXT("HeightMin"));
	FString HMaxStr = Params.FindRef(TEXT("HeightMax"));
	FString SMinStr = Params.FindRef(TEXT("SlopeMin"));
	FString SMaxStr = Params.FindRef(TEXT("SlopeMax"));
	float HeightMin = HMinStr.IsEmpty() ? -999999.0f : FCString::Atof(*HMinStr);
	float HeightMax = HMaxStr.IsEmpty() ? 999999.0f : FCString::Atof(*HMaxStr);
	float SlopeMin = SMinStr.IsEmpty() ? 0.0f : FCString::Atof(*SMinStr);
	float SlopeMax = SMaxStr.IsEmpty() ? 90.0f : FCString::Atof(*SMaxStr);

	// Find existing layer info or create new one
	ULandscapeLayerInfoObject* LayerInfo = nullptr;
	for (const FLandscapeInfoLayerSettings& LayerSettings : LandscapeInfo->Layers)
	{
		if (LayerSettings.LayerInfoObj && LayerSettings.LayerName.ToString().Equals(LayerName, ESearchCase::IgnoreCase))
		{
			LayerInfo = LayerSettings.LayerInfoObj;
			break;
		}
	}

	if (!LayerInfo)
	{
		LayerInfo = NewObject<ULandscapeLayerInfoObject>(GetTransientPackage(), *LayerName);
		LayerInfo->LayerName = FName(*LayerName);
	}

	FScopedTransaction Transaction(FText::FromString(TEXT("Killer3K: Paint Landscape")));

	int32 MinX, MinY, MaxX, MaxY;
	if (!LandscapeInfo->GetLandscapeExtent(MinX, MinY, MaxX, MaxY))
	{
		OutResult = TEXT("Failed to get landscape extents");
		return false;
	}

	int32 Width = MaxX - MinX + 1;
	int32 Height = MaxY - MinY + 1;

	FLandscapeEditDataInterface EditData(LandscapeInfo);
	TArray<uint16> HeightData;
	HeightData.SetNum(Width * Height);
	EditData.GetHeightDataFast(MinX, MinY, MaxX, MaxY, HeightData.GetData(), 0);

	TArray<uint8> WeightData;
	WeightData.SetNum(Width * Height);
	FMemory::Memzero(WeightData.GetData(), WeightData.Num());

	FTransform LandscapeTransform = Landscape->GetTransform();
	float ScaleZ = LandscapeTransform.GetScale3D().Z;
	int32 PaintedCount = 0;

	for (int32 Y = 0; Y < Height; Y++)
	{
		for (int32 X = 0; X < Width; X++)
		{
			int32 Idx = Y * Width + X;
			float WorldHeight = ((float)HeightData[Idx] - 32768.0f) * ScaleZ / 128.0f;

			if (WorldHeight < HeightMin || WorldHeight > HeightMax)
				continue;

			// Calculate slope from neighbors
			float SlopeAngle = 0.0f;
			if (X > 0 && X < Width - 1 && Y > 0 && Y < Height - 1)
			{
				float Hx = (float)HeightData[Y * Width + (X + 1)] - (float)HeightData[Y * Width + (X - 1)];
				float Hy = (float)HeightData[(Y + 1) * Width + X] - (float)HeightData[(Y - 1) * Width + X];
				float Gradient = FMath::Sqrt(Hx * Hx + Hy * Hy) * ScaleZ / 256.0f;
				SlopeAngle = FMath::RadiansToDegrees(FMath::Atan(Gradient));
			}

			if (SlopeAngle < SlopeMin || SlopeAngle > SlopeMax)
				continue;

			WeightData[Idx] = 255;
			PaintedCount++;
		}
	}

	EditData.SetAlphaData(LayerInfo, MinX, MinY, MaxX, MaxY, WeightData.GetData(), 0);

	OutResult = FString::Printf(TEXT("Painted layer '%s' on '%s': %d/%d vertices (height %.0f-%.0f, slope %.0f-%.0f deg)"),
		*LayerName, *Landscape->GetActorLabel(), PaintedCount, Width * Height,
		HeightMin, HeightMax, SlopeMin, SlopeMax);
	return true;
}
