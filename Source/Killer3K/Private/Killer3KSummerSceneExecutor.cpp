#include "Killer3KSummerSceneExecutor.h"
#include "Killer3KCommandRegistry.h"
#include "Landscape.h"
#include "LandscapeProxy.h"
#include "LandscapeComponent.h"
#include "LandscapeInfo.h"
#include "LandscapeEdit.h"
#include "LandscapeLayerInfoObject.h"
#include "ScopedTransaction.h"
#include "Materials/MaterialInterface.h"
#include "EngineUtils.h"
#include "Editor.h"
#include "Dom/JsonObject.h"

TArray<FString> FKiller3KSummerSceneExecutor::GetSupportedCommandTypes() const
{
	return { TEXT("CreateSummerScene") };
}

FString FKiller3KSummerSceneExecutor::GetCommandDescription() const
{
	return TEXT(
		"## CreateSummerScene\n"
		"Creates a complete summer terrain scene with landscape, vegetation, and environment.\n"
		"No volumetric clouds. Uses Advanced_Auto_Material terrain and KiteDemo foliage.\n"
		"Parameters (all optional):\n"
		"- LevelName: Name for the level (default: SummerTerrain)\n"
		"- Amplitude: Terrain height variation (default: 3000)\n"
		"- Roughness: Terrain roughness 0-1 (default: 0.4)\n"
	);
}

TSharedPtr<FJsonObject> FKiller3KSummerSceneExecutor::GetInputSchema() const
{
	auto Schema = MakeShared<FJsonObject>();
	Schema->SetStringField(TEXT("type"), TEXT("object"));

	auto Props = MakeShared<FJsonObject>();

	auto LevelName = MakeShared<FJsonObject>();
	LevelName->SetStringField(TEXT("type"), TEXT("string"));
	LevelName->SetStringField(TEXT("description"), TEXT("Level name (default: SummerTerrain)"));
	Props->SetObjectField(TEXT("LevelName"), LevelName);

	auto Amplitude = MakeShared<FJsonObject>();
	Amplitude->SetStringField(TEXT("type"), TEXT("string"));
	Amplitude->SetStringField(TEXT("description"), TEXT("Terrain height variation (default: 3000)"));
	Props->SetObjectField(TEXT("Amplitude"), Amplitude);

	Schema->SetObjectField(TEXT("properties"), Props);
	return Schema;
}

bool FKiller3KSummerSceneExecutor::Execute(const FKiller3KCommand& Command, FString& OutResult)
{
	if (Command.CommandType.Equals(TEXT("CreateSummerScene"), ESearchCase::IgnoreCase))
	{
		return CreateSummerScene(Command.Parameters, OutResult);
	}
	OutResult = TEXT("Unknown command");
	return false;
}

bool FKiller3KSummerSceneExecutor::DispatchStep(const FString& CommandType, const TMap<FString, FString>& Params, FString& StepResult)
{
	FKiller3KCommand Cmd;
	Cmd.CommandType = CommandType;
	Cmd.Parameters = Params;
	return FKiller3KCommandRegistry::Get().DispatchCommand(Cmd, StepResult);
}

bool FKiller3KSummerSceneExecutor::AssignLandscapeMaterial(FString& OutResult)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World)
	{
		OutResult = TEXT("No editor world");
		return false;
	}

	ALandscape* Landscape = nullptr;
	for (TActorIterator<ALandscape> It(World); It; ++It)
	{
		Landscape = *It;
		break;
	}
	if (!Landscape)
	{
		OutResult = TEXT("No landscape found in scene");
		return false;
	}

	const FString MatPath = TEXT("/Game/Advanced_Auto_Material/Landscape_Material_Instances/MI_Adv_MM_Landscape_28_Island_MultiGrass");
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, *MatPath);
	if (!Mat)
	{
		OutResult = FString::Printf(TEXT("Failed to load material: %s"), *MatPath);
		return false;
	}

	Landscape->LandscapeMaterial = Mat;

	TArray<ULandscapeComponent*> Components;
	Landscape->GetComponents<ULandscapeComponent>(Components);
	for (ULandscapeComponent* Comp : Components)
	{
		if (Comp)
		{
			Comp->UpdateMaterialInstances();
		}
	}

	OutResult = TEXT("Landscape material assigned successfully");
	return true;
}

bool FKiller3KSummerSceneExecutor::ConfigureLandscapeLayers(FString& OutResult)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World) { OutResult = TEXT("No editor world"); return false; }

	ALandscape* Landscape = nullptr;
	for (TActorIterator<ALandscape> It(World); It; ++It)
	{
		Landscape = *It;
		break;
	}
	if (!Landscape) { OutResult = TEXT("No landscape found"); return false; }

	ULandscapeInfo* LandscapeInfo = Landscape->GetLandscapeInfo();
	if (!LandscapeInfo) { OutResult = TEXT("No landscape info"); return false; }

	// Layer info assets from Advanced_Auto_Material Island tutorial
	const FString LayerBasePath = TEXT("/Game/Advanced_Auto_Material/Levels/Island_sharedassets/");

	struct FLayerDef { FString AssetName; FString LayerName; };
	TArray<FLayerDef> LayerDefs = {
		{ TEXT("Base_Layer_LayerInfo"),              TEXT("Base_Layer") },
		{ TEXT("Intermediate_Layer_LayerInfo"),      TEXT("Intermediate_Layer") },
		{ TEXT("Material_A_LayerInfo"),              TEXT("Material_A") },
		{ TEXT("Material_B_LayerInfo"),              TEXT("Material_B") },
		{ TEXT("No_Grass_LayerInfo"),                TEXT("No_Grass") },
		{ TEXT("Painted_Grass_LayerInfo"),           TEXT("Painted_Grass") },
		{ TEXT("Triplanar_Painted_Layer_LayerInfo"), TEXT("Triplanar_Painted_Layer") },
		{ TEXT("Water_Mask_LayerInfo"),              TEXT("Water_Mask") },
	};

	FScopedTransaction Transaction(FText::FromString(TEXT("Killer3K: Configure Landscape Layers")));

	int32 MinX, MinY, MaxX, MaxY;
	if (!LandscapeInfo->GetLandscapeExtent(MinX, MinY, MaxX, MaxY))
	{
		OutResult = TEXT("Failed to get landscape extents");
		return false;
	}

	int32 Width  = MaxX - MinX + 1;
	int32 Height = MaxY - MinY + 1;

	FLandscapeEditDataInterface EditData(LandscapeInfo);

	// Paint Base_Layer with full weight so the material has valid data at all LODs
	ULandscapeLayerInfoObject* BaseLayerInfo = LoadObject<ULandscapeLayerInfoObject>(
		nullptr, *(LayerBasePath + TEXT("Base_Layer_LayerInfo")));
	if (!BaseLayerInfo)
	{
		BaseLayerInfo = NewObject<ULandscapeLayerInfoObject>(GetTransientPackage(), TEXT("Base_Layer"));
		BaseLayerInfo->LayerName = FName(TEXT("Base_Layer"));
	}

	TArray<uint8> FullWeight;
	FullWeight.SetNum(Width * Height);
	FMemory::Memset(FullWeight.GetData(), 255, FullWeight.Num());
	EditData.SetAlphaData(BaseLayerInfo, MinX, MinY, MaxX, MaxY, FullWeight.GetData(), 0);

	// Register remaining layers with zero weight so the material knows about them
	TArray<uint8> ZeroWeight;
	ZeroWeight.SetNum(Width * Height);
	FMemory::Memzero(ZeroWeight.GetData(), ZeroWeight.Num());

	int32 RegisteredCount = 1; // Base_Layer already done
	for (const auto& Def : LayerDefs)
	{
		if (Def.LayerName == TEXT("Base_Layer")) continue;

		ULandscapeLayerInfoObject* Info = LoadObject<ULandscapeLayerInfoObject>(
			nullptr, *(LayerBasePath + Def.AssetName));
		if (!Info)
		{
			Info = NewObject<ULandscapeLayerInfoObject>(GetTransientPackage(), *Def.LayerName);
			Info->LayerName = FName(*Def.LayerName);
		}
		EditData.SetAlphaData(Info, MinX, MinY, MaxX, MaxY, ZeroWeight.GetData(), 0);
		RegisteredCount++;
	}

	OutResult = FString::Printf(TEXT("Configured %d layers, painted Base_Layer (%dx%d vertices)"),
		RegisteredCount, Width, Height);
	return true;
}

bool FKiller3KSummerSceneExecutor::CreateSummerScene(const TMap<FString, FString>& Params, FString& OutResult)
{
	FString StepResult;
	TArray<FString> Log;

	const FString LevelName = Params.Contains(TEXT("LevelName")) ? Params[TEXT("LevelName")] : TEXT("SummerTerrain");
	const FString Amplitude = Params.Contains(TEXT("Amplitude")) ? Params[TEXT("Amplitude")] : TEXT("3000");
	const FString Roughness = Params.Contains(TEXT("Roughness")) ? Params[TEXT("Roughness")] : TEXT("0.4");

	// Step 1: Create new level
	{
		TMap<FString, FString> P;
		P.Add(TEXT("LevelName"), LevelName);
		P.Add(TEXT("SavePath"), TEXT("/Game/Maps"));
		if (DispatchStep(TEXT("CreateNewLevel"), P, StepResult))
		{
			Log.Add(FString::Printf(TEXT("[OK] Level: %s"), *StepResult));
		}
		else
		{
			Log.Add(FString::Printf(TEXT("[WARN] Level: %s (continuing)"), *StepResult));
		}
	}

	// Step 2: Create landscape
	{
		TMap<FString, FString> P;
		P.Add(TEXT("Terrain"), TEXT("Mountains"));
		P.Add(TEXT("Amplitude"), Amplitude);
		P.Add(TEXT("Roughness"), Roughness);
		P.Add(TEXT("ComponentCountX"), TEXT("8"));
		P.Add(TEXT("ComponentCountY"), TEXT("8"));
		P.Add(TEXT("QuadsPerSection"), TEXT("63"));
		P.Add(TEXT("Label"), TEXT("SummerLandscape"));
		if (!DispatchStep(TEXT("CreateLandscape"), P, StepResult))
		{
			OutResult = FString::Printf(TEXT("Failed at CreateLandscape: %s"), *StepResult);
			return false;
		}
		Log.Add(FString::Printf(TEXT("[OK] Landscape: %s"), *StepResult));
	}

	// Step 3: Assign landscape material
	{
		if (AssignLandscapeMaterial(StepResult))
		{
			Log.Add(FString::Printf(TEXT("[OK] Material: %s"), *StepResult));
		}
		else
		{
			Log.Add(FString::Printf(TEXT("[WARN] Material: %s"), *StepResult));
		}
	}

	// Step 3b: Configure landscape layers (paint Base_Layer so material renders at all distances)
	{
		if (ConfigureLandscapeLayers(StepResult))
		{
			Log.Add(FString::Printf(TEXT("[OK] Layers: %s"), *StepResult));
		}
		else
		{
			Log.Add(FString::Printf(TEXT("[WARN] Layers: %s"), *StepResult));
		}
	}

	// Step 4: Create environment (no volumetric clouds)
	{
		TMap<FString, FString> P;
		P.Add(TEXT("SunPitch"), TEXT("-50"));
		P.Add(TEXT("SunYaw"), TEXT("170"));
		P.Add(TEXT("SunIntensity"), TEXT("10"));
		P.Add(TEXT("SkipClouds"), TEXT("true"));
		P.Add(TEXT("FogDensity"), TEXT("0.005"));
		P.Add(TEXT("FogHeightFalloff"), TEXT("0.2"));
		if (DispatchStep(TEXT("CreateEnvironment"), P, StepResult))
		{
			Log.Add(FString::Printf(TEXT("[OK] Environment: %s"), *StepResult));
		}
		else
		{
			Log.Add(FString::Printf(TEXT("[WARN] Environment: %s"), *StepResult));
		}
	}

	// Step 5: Create landscape grass (Summer style)
	{
		TMap<FString, FString> P;
		P.Add(TEXT("Style"), TEXT("Summer"));
		P.Add(TEXT("Density"), TEXT("400"));
		P.Add(TEXT("WindStrength"), TEXT("0.3"));
		P.Add(TEXT("GrassMesh"), TEXT("/Game/Advanced_Auto_Material/Models/Grass/SM_Grass_Thin_B7_Short.SM_Grass_Thin_B7_Short"));
		P.Add(TEXT("CullDistance"), TEXT("12000"));
		if (DispatchStep(TEXT("CreateLandscapeGrass"), P, StepResult))
		{
			Log.Add(FString::Printf(TEXT("[OK] Grass: %s"), *StepResult));
		}
		else
		{
			Log.Add(FString::Printf(TEXT("[WARN] Grass: %s"), *StepResult));
		}
	}

	// Step 6-10: PCG Vegetation
	struct FVegetationEntry
	{
		FString Label;
		FString MeshPath;
		FString Density;
		FString MinScale;
		FString MaxScale;
		FString AlignToSurface;
	};

	TArray<FVegetationEntry> Vegetation = {
		{
			TEXT("PCG_HillTrees"),
			TEXT("/Game/KiteDemo/Environments/Trees/HillTree_02/HillTree_02.HillTree_02"),
			TEXT("0.005"), TEXT("0.8"), TEXT("1.3"), TEXT("true")
		},
		{
			TEXT("PCG_ScotsPines"),
			TEXT("/Game/KiteDemo/Environments/Trees/ScotsPine_01/ScotsPine_01.ScotsPine_01"),
			TEXT("0.003"), TEXT("0.7"), TEXT("1.2"), TEXT("true")
		},
		{
			TEXT("PCG_Bushes"),
			TEXT("/Game/KiteDemo/Environments/Foliage/BogMyrtleBush_01/BogMyrtleBush_01.BogMyrtleBush_01"),
			TEXT("0.02"), TEXT("0.6"), TEXT("1.0"), TEXT("true")
		},
		{
			TEXT("PCG_Ferns"),
			TEXT("/Game/KiteDemo/Environments/Foliage/Ferns/SM_Fern_01.SM_Fern_01"),
			TEXT("0.03"), TEXT("0.5"), TEXT("1.0"), TEXT("true")
		},
		{
			TEXT("PCG_Flowers"),
			TEXT("/Game/KiteDemo/Environments/Foliage/Flowers/Buttercup/SM_Buttercup_Patch_01.SM_Buttercup_Patch_01"),
			TEXT("0.015"), TEXT("0.8"), TEXT("1.2"), TEXT("true")
		}
	};

	for (const auto& Veg : Vegetation)
	{
		TMap<FString, FString> P;
		P.Add(TEXT("MeshPath"), Veg.MeshPath);
		P.Add(TEXT("Density"), Veg.Density);
		P.Add(TEXT("MinScale"), Veg.MinScale);
		P.Add(TEXT("MaxScale"), Veg.MaxScale);
		P.Add(TEXT("AlignToSurface"), Veg.AlignToSurface);
		P.Add(TEXT("RandomYaw"), TEXT("true"));
		P.Add(TEXT("Label"), Veg.Label);
		if (DispatchStep(TEXT("CreatePCGVegetation"), P, StepResult))
		{
			Log.Add(FString::Printf(TEXT("[OK] %s: %s"), *Veg.Label, *StepResult));
		}
		else
		{
			Log.Add(FString::Printf(TEXT("[WARN] %s: %s"), *Veg.Label, *StepResult));
		}
	}

	OutResult = FString::Join(Log, TEXT("\n"));
	return true;
}
