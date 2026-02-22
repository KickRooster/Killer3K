#include "Killer3KGrassExecutor.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "LandscapeProxy.h"
#include "LandscapeComponent.h"
#include "LandscapeGrassType.h"
#include "ScopedTransaction.h"
#include "Dom/JsonObject.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "UObject/SavePackage.h"

// Material includes
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionSine.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionAppendVector.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Materials/MaterialExpressionLandscapeGrassOutput.h"
#include "Materials/MaterialExpressionSetMaterialAttributes.h"
#include "Materials/MaterialExpressionLandscapeLayerBlend.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionNoise.h"
#include "Materials/MaterialExpressionPower.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceConstant.h"

TArray<FString> FKiller3KGrassExecutor::GetSupportedCommandTypes() const
{
	return { TEXT("CreateLandscapeGrass"), TEXT("SetGrassStyle"), TEXT("CleanMaterialGrassOutput"), TEXT("RepairMaterialConnections"), TEXT("CreateSimpleLandscapeMaterial") };
}

FString FKiller3KGrassExecutor::GetCommandDescription() const
{
	return TEXT(
		"CreateLandscapeGrass: Create grass on a landscape with seasonal style and wind.\n"
		"  params:\n"
		"    TargetLandscape (optional): Label of landscape actor\n"
		"    Density (optional): Instances per 10m^2, default 400\n"
		"    Style (optional): Spring/Summer/Autumn/Winter, default Summer\n"
		"    WindStrength (optional): 0-1, default 0.3\n"
		"    MinScale/MaxScale (optional): Scale range\n"
		"    CullDistance (optional): Cull distance, default 12000\n"
		"\n"
		"SetGrassStyle: Change grass seasonal style.\n"
		"  params:\n"
		"    Style (required): Spring/Summer/Autumn/Winter/Custom\n"
		"    BaseColor (optional): R,G,B (0-1) e.g. '0.1,0.5,0.05'\n"
		"    TipColor (optional): R,G,B (0-1)\n"
		"    WindStrength (optional): 0-1\n"
		"    WindSpeed (optional): 0-5\n"
	);
}

TSharedPtr<FJsonObject> FKiller3KGrassExecutor::GetInputSchema() const
{
	auto Schema = MakeShared<FJsonObject>();
	Schema->SetStringField(TEXT("type"), TEXT("object"));
	auto Props = MakeShared<FJsonObject>();

	for (const auto& [Key, Desc] : TArray<TPair<FString,FString>>{
		{TEXT("TargetLandscape"), TEXT("Label of target landscape")},
		{TEXT("Style"), TEXT("Spring/Summer/Autumn/Winter/Custom")},
		{TEXT("BaseColor"), TEXT("R,G,B (0-1) for Custom style")},
		{TEXT("TipColor"), TEXT("R,G,B (0-1) grass tip color")},
		{TEXT("GrassMesh"), TEXT("Static mesh path for grass")}})
	{
		auto F = MakeShared<FJsonObject>();
		F->SetStringField(TEXT("type"), TEXT("string"));
		F->SetStringField(TEXT("description"), Desc);
		Props->SetObjectField(Key, F);
	}

	for (const auto& [Key, Desc] : TArray<TPair<FString,FString>>{
		{TEXT("Density"), TEXT("Instances per 10m^2, default 400")},
		{TEXT("WindStrength"), TEXT("Wind strength 0-1, default 0.3")},
		{TEXT("WindSpeed"), TEXT("Wind speed 0-5, default 1.0")},
		{TEXT("MinScale"), TEXT("Min scale, default 0.8")},
		{TEXT("MaxScale"), TEXT("Max scale, default 1.2")},
		{TEXT("CullDistance"), TEXT("Cull distance, default 12000")}})
	{
		auto F = MakeShared<FJsonObject>();
		F->SetStringField(TEXT("type"), TEXT("number"));
		F->SetStringField(TEXT("description"), Desc);
		Props->SetObjectField(Key, F);
	}

	Schema->SetObjectField(TEXT("properties"), Props);
	return Schema;
}

bool FKiller3KGrassExecutor::Execute(const FKiller3KCommand& Command, FString& OutResult)
{
	if (Command.CommandType == TEXT("CreateLandscapeGrass"))
		return CreateLandscapeGrass(Command.Parameters, OutResult);
	if (Command.CommandType == TEXT("SetGrassStyle"))
		return SetGrassStyle(Command.Parameters, OutResult);
	if (Command.CommandType == TEXT("CleanMaterialGrassOutput"))
		return CleanMaterialGrassOutput(Command.Parameters, OutResult);
	if (Command.CommandType == TEXT("RepairMaterialConnections"))
		return RepairMaterialConnections(Command.Parameters, OutResult);
	if (Command.CommandType == TEXT("CreateSimpleLandscapeMaterial"))
		return CreateSimpleLandscapeMaterial(Command.Parameters, OutResult);
	OutResult = TEXT("Unknown command");
	return false;
}

ALandscapeProxy* FKiller3KGrassExecutor::FindLandscapeByLabel(UWorld* World, const FString& Label)
{
	for (TActorIterator<ALandscapeProxy> It(World); It; ++It)
	{
		if (Label.IsEmpty() || (*It)->GetActorLabel().Equals(Label, ESearchCase::IgnoreCase))
			return *It;
	}
	return nullptr;
}

// ============================================================
// Asset Creation Helpers
// ============================================================

UMaterialParameterCollection* FKiller3KGrassExecutor::FindOrCreateMPC(const FString& PackagePath, const FString& AssetName)
{
	FString FullPath = PackagePath / AssetName + TEXT(".") + AssetName;

	// Always recreate to ensure parameter GUIDs are valid
	FString PackageName = PackagePath / AssetName;
	UPackage* Package = CreatePackage(*PackageName);
	UMaterialParameterCollection* MPC = NewObject<UMaterialParameterCollection>(Package, *AssetName, RF_Public | RF_Standalone);

	// Seasonal color parameters (must set Id for material expression lookup)
	{
		FCollectionVectorParameter P;
		P.ParameterName = FName(TEXT("GrassBaseColor"));
		P.DefaultValue = FLinearColor(0.1f, 0.5f, 0.05f, 1.0f);
		P.Id = FGuid::NewGuid();
		MPC->VectorParameters.Add(P);
	}
	{
		FCollectionVectorParameter P;
		P.ParameterName = FName(TEXT("GrassTipColor"));
		P.DefaultValue = FLinearColor(0.3f, 0.7f, 0.1f, 1.0f);
		P.Id = FGuid::NewGuid();
		MPC->VectorParameters.Add(P);
	}
	// Wind parameters
	{
		FCollectionScalarParameter P;
		P.ParameterName = FName(TEXT("WindStrength"));
		P.DefaultValue = 0.3f;
		P.Id = FGuid::NewGuid();
		MPC->ScalarParameters.Add(P);
	}
	{
		FCollectionScalarParameter P;
		P.ParameterName = FName(TEXT("WindSpeed"));
		P.DefaultValue = 1.0f;
		P.Id = FGuid::NewGuid();
		MPC->ScalarParameters.Add(P);
	}

	MPC->PreEditChange(nullptr);
	MPC->PostEditChange();

	FAssetRegistryModule::AssetCreated(MPC);
	Package->MarkPackageDirty();
	return MPC;
}

ULandscapeGrassType* FKiller3KGrassExecutor::CreateGrassType(
	const FString& PackagePath, const FString& AssetName,
	UStaticMesh* Mesh, float Density, float MinScale, float MaxScale, int32 CullDistance)
{
	FString PackageName = PackagePath / AssetName;
	UPackage* Package = CreatePackage(*PackageName);
	ULandscapeGrassType* GrassType = NewObject<ULandscapeGrassType>(Package, *AssetName, RF_Public | RF_Standalone);

	FGrassVariety& V = GrassType->GrassVarieties.AddDefaulted_GetRef();
	V.GrassMesh = Mesh;
	V.GrassDensity = FPerPlatformFloat(Density);
	V.StartCullDistance = FPerPlatformInt(FMath::Max(0, CullDistance - 2000));
	V.EndCullDistance = FPerPlatformInt(CullDistance);
	V.Scaling = EGrassScaling::Uniform;
	V.ScaleX = FFloatInterval(MinScale, MaxScale);
	V.ScaleY = FFloatInterval(MinScale, MaxScale);
	V.ScaleZ = FFloatInterval(MinScale, MaxScale);
	V.RandomRotation = true;
	V.AlignToSurface = false;
	V.bUseLandscapeLightmap = true;
	V.bCastDynamicShadow = false;
	V.bReceivesDecals = true;

	FAssetRegistryModule::AssetCreated(GrassType);
	Package->MarkPackageDirty();
	return GrassType;
}

UMaterial* FKiller3KGrassExecutor::CreateGrassMaterial(
	const FString& PackagePath, const FString& AssetName,
	ULandscapeGrassType* GrassType, UMaterialParameterCollection* MPC)
{
	FString FullPath = PackagePath / AssetName + TEXT(".") + AssetName;

	// Always recreate to ensure correct parameter bindings
	FString PackageName = PackagePath / AssetName;
	UPackage* Package = CreatePackage(*PackageName);
	UMaterial* Mat = NewObject<UMaterial>(Package, *AssetName, RF_Public | RF_Standalone | RF_Transactional);
	Mat->TwoSided = true;
	Mat->SetShadingModel(MSM_DefaultLit);

	// --- BaseColor: Lerp(BaseColor, TipColor, 0.5) using VectorParameters ---

	auto* BaseColorParam = NewObject<UMaterialExpressionVectorParameter>(Mat);
	BaseColorParam->ParameterName = FName(TEXT("GrassBaseColor"));
	BaseColorParam->DefaultValue = FLinearColor(0.1f, 0.5f, 0.05f, 1.0f);
	Mat->GetExpressionCollection().AddExpression(BaseColorParam);

	auto* TipColorParam = NewObject<UMaterialExpressionVectorParameter>(Mat);
	TipColorParam->ParameterName = FName(TEXT("GrassTipColor"));
	TipColorParam->DefaultValue = FLinearColor(0.3f, 0.7f, 0.1f, 1.0f);
	Mat->GetExpressionCollection().AddExpression(TipColorParam);

	auto* LerpAlpha = NewObject<UMaterialExpressionConstant>(Mat);
	LerpAlpha->R = 0.5f;
	Mat->GetExpressionCollection().AddExpression(LerpAlpha);

	auto* Lerp = NewObject<UMaterialExpressionLinearInterpolate>(Mat);
	Lerp->A.Connect(0, BaseColorParam);
	Lerp->B.Connect(0, TipColorParam);
	Lerp->Alpha.Connect(0, LerpAlpha);
	Mat->GetExpressionCollection().AddExpression(Lerp);

	Mat->GetEditorOnlyData()->BaseColor.Connect(0, Lerp);

	// --- Wind WPO: sin(time*speed + worldpos.x*0.01) * strength ---

	auto* TimeNode = NewObject<UMaterialExpressionTime>(Mat);
	Mat->GetExpressionCollection().AddExpression(TimeNode);

	auto* SpeedParam = NewObject<UMaterialExpressionScalarParameter>(Mat);
	SpeedParam->ParameterName = FName(TEXT("WindSpeed"));
	SpeedParam->DefaultValue = 1.0f;
	Mat->GetExpressionCollection().AddExpression(SpeedParam);

	auto* TimeSpeed = NewObject<UMaterialExpressionMultiply>(Mat);
	TimeSpeed->A.Connect(0, TimeNode);
	TimeSpeed->B.Connect(0, SpeedParam);
	Mat->GetExpressionCollection().AddExpression(TimeSpeed);

	auto* WorldPos = NewObject<UMaterialExpressionWorldPosition>(Mat);
	Mat->GetExpressionCollection().AddExpression(WorldPos);

	auto* FreqScale = NewObject<UMaterialExpressionConstant>(Mat);
	FreqScale->R = 0.01f;
	Mat->GetExpressionCollection().AddExpression(FreqScale);

	auto* PosScaled = NewObject<UMaterialExpressionMultiply>(Mat);
	PosScaled->A.Connect(0, WorldPos);
	PosScaled->B.Connect(0, FreqScale);
	Mat->GetExpressionCollection().AddExpression(PosScaled);

	auto* MaskX = NewObject<UMaterialExpressionComponentMask>(Mat);
	MaskX->R = true; MaskX->G = false; MaskX->B = false; MaskX->A = false;
	MaskX->Input.Connect(0, PosScaled);
	Mat->GetExpressionCollection().AddExpression(MaskX);

	auto* AddNode = NewObject<UMaterialExpressionAdd>(Mat);
	AddNode->A.Connect(0, TimeSpeed);
	AddNode->B.Connect(0, MaskX);
	Mat->GetExpressionCollection().AddExpression(AddNode);

	auto* SineNode = NewObject<UMaterialExpressionSine>(Mat);
	SineNode->Input.Connect(0, AddNode);
	Mat->GetExpressionCollection().AddExpression(SineNode);

	auto* StrengthParam = NewObject<UMaterialExpressionScalarParameter>(Mat);
	StrengthParam->ParameterName = FName(TEXT("WindStrength"));
	StrengthParam->DefaultValue = 0.3f;
	Mat->GetExpressionCollection().AddExpression(StrengthParam);

	auto* DisplacementScale = NewObject<UMaterialExpressionConstant>(Mat);
	DisplacementScale->R = 30.0f;
	Mat->GetExpressionCollection().AddExpression(DisplacementScale);

	auto* MulStrength = NewObject<UMaterialExpressionMultiply>(Mat);
	MulStrength->A.Connect(0, SineNode);
	MulStrength->B.Connect(0, StrengthParam);
	Mat->GetExpressionCollection().AddExpression(MulStrength);

	auto* MulScale = NewObject<UMaterialExpressionMultiply>(Mat);
	MulScale->A.Connect(0, MulStrength);
	MulScale->B.Connect(0, DisplacementScale);
	Mat->GetExpressionCollection().AddExpression(MulScale);

	// Build WPO vector (X displacement, 0, 0)
	auto* ZeroConst = NewObject<UMaterialExpressionConstant>(Mat);
	ZeroConst->R = 0.0f;
	Mat->GetExpressionCollection().AddExpression(ZeroConst);

	auto* AppendXY = NewObject<UMaterialExpressionAppendVector>(Mat);
	AppendXY->A.Connect(0, MulScale);
	AppendXY->B.Connect(0, ZeroConst);
	Mat->GetExpressionCollection().AddExpression(AppendXY);

	auto* AppendXYZ = NewObject<UMaterialExpressionAppendVector>(Mat);
	AppendXYZ->A.Connect(0, AppendXY);
	AppendXYZ->B.Connect(0, ZeroConst);
	Mat->GetExpressionCollection().AddExpression(AppendXYZ);

	Mat->GetEditorOnlyData()->WorldPositionOffset.Connect(0, AppendXYZ);

	// --- LandscapeGrassOutput ---
	auto* GrassOutput = NewObject<UMaterialExpressionLandscapeGrassOutput>(Mat);
	FGrassInput& GrassInput = GrassOutput->GrassTypes.AddDefaulted_GetRef();
	GrassInput.Name = FName(TEXT("Grass"));
	GrassInput.GrassType = GrassType;
	// Connect constant 1.0 as weight
	auto* WeightConst = NewObject<UMaterialExpressionConstant>(Mat);
	WeightConst->R = 1.0f;
	Mat->GetExpressionCollection().AddExpression(WeightConst);
	GrassInput.Input.Connect(0, WeightConst);
	Mat->GetExpressionCollection().AddExpression(GrassOutput);

	// Compile
	Mat->PreEditChange(nullptr);
	Mat->PostEditChange();

	FAssetRegistryModule::AssetCreated(Mat);
	Package->MarkPackageDirty();
	return Mat;
}

// ============================================================
// Season Presets
// ============================================================

void FKiller3KGrassExecutor::ApplySeasonPreset(UWorld* World, UMaterialParameterCollection* MPC, const FString& Style)
{
	FLinearColor BaseColor, TipColor;
	float WindStr = 0.3f, WindSpd = 1.0f;

	if (Style.Equals(TEXT("Spring"), ESearchCase::IgnoreCase))
	{
		BaseColor = FLinearColor(0.15f, 0.6f, 0.1f, 1.0f);
		TipColor = FLinearColor(0.4f, 0.8f, 0.2f, 1.0f);
		WindStr = 0.2f; WindSpd = 1.5f;
	}
	else if (Style.Equals(TEXT("Autumn"), ESearchCase::IgnoreCase))
	{
		BaseColor = FLinearColor(0.6f, 0.5f, 0.1f, 1.0f);
		TipColor = FLinearColor(0.8f, 0.6f, 0.15f, 1.0f);
		WindStr = 0.5f; WindSpd = 2.0f;
	}
	else if (Style.Equals(TEXT("Winter"), ESearchCase::IgnoreCase))
	{
		BaseColor = FLinearColor(0.4f, 0.35f, 0.2f, 1.0f);
		TipColor = FLinearColor(0.5f, 0.45f, 0.25f, 1.0f);
		WindStr = 0.7f; WindSpd = 3.0f;
	}
	else // Summer (default)
	{
		BaseColor = FLinearColor(0.1f, 0.5f, 0.05f, 1.0f);
		TipColor = FLinearColor(0.3f, 0.7f, 0.1f, 1.0f);
		WindStr = 0.3f; WindSpd = 1.0f;
	}

	// Modify material parameter defaults directly
	UMaterial* Mat = LoadObject<UMaterial>(nullptr, TEXT("/Game/Killer3K/M_LandscapeGrass.M_LandscapeGrass"));
	if (!Mat) return;

	for (UMaterialExpression* Expr : Mat->GetExpressionCollection().Expressions)
	{
		if (auto* VP = Cast<UMaterialExpressionVectorParameter>(Expr))
		{
			if (VP->ParameterName == FName(TEXT("GrassBaseColor")))
				VP->DefaultValue = BaseColor;
			else if (VP->ParameterName == FName(TEXT("GrassTipColor")))
				VP->DefaultValue = TipColor;
		}
		else if (auto* SP = Cast<UMaterialExpressionScalarParameter>(Expr))
		{
			if (SP->ParameterName == FName(TEXT("WindStrength")))
				SP->DefaultValue = WindStr;
			else if (SP->ParameterName == FName(TEXT("WindSpeed")))
				SP->DefaultValue = WindSpd;
		}
	}

	Mat->PreEditChange(nullptr);
	Mat->PostEditChange();

	// Update landscape material instances
	for (TActorIterator<ALandscapeProxy> It(World); It; ++It)
	{
		TArray<ULandscapeComponent*> Components;
		(*It)->GetComponents<ULandscapeComponent>(Components);
		for (ULandscapeComponent* Comp : Components)
		{
			Comp->UpdateMaterialInstances();
		}
	}
}

// ============================================================
// AddGrassOutputToMaterial
// ============================================================

bool FKiller3KGrassExecutor::AddGrassOutputToMaterial(UMaterial* Mat, ULandscapeGrassType* GrassType)
{
	if (!Mat || !GrassType) return false;

	// Notify material we're about to change it
	Mat->PreEditChange(nullptr);

	// Check if material already has a LandscapeGrassOutput — update it instead of adding a duplicate
	UMaterialExpressionLandscapeGrassOutput* ExistingGrassOutput = nullptr;
	for (UMaterialExpression* Expr : Mat->GetExpressionCollection().Expressions)
	{
		if (auto* GO = Cast<UMaterialExpressionLandscapeGrassOutput>(Expr))
		{
			ExistingGrassOutput = GO;
			break;
		}
	}

	if (ExistingGrassOutput)
	{
		// Update existing grass output's grass type reference
		if (ExistingGrassOutput->GrassTypes.Num() > 0)
		{
			ExistingGrassOutput->GrassTypes[0].GrassType = GrassType;
		}
		else
		{
			FGrassInput NewInput;
			NewInput.Name = FName(TEXT("Grass"));
			NewInput.GrassType = GrassType;
			ExistingGrassOutput->GrassTypes.Add(NewInput);
		}
		UE_LOG(LogTemp, Log, TEXT("Killer3K: Updated existing LandscapeGrassOutput in %s"), *Mat->GetName());
	}
	else
	{
		// Create new LandscapeGrassOutput expression
		auto* GrassOutput = NewObject<UMaterialExpressionLandscapeGrassOutput>(Mat);
		FGrassInput GrassInput;
		GrassInput.Name = FName(TEXT("Grass"));
		GrassInput.GrassType = GrassType;
		GrassOutput->GrassTypes.Add(GrassInput);
		Mat->GetExpressionCollection().AddExpression(GrassOutput);

		// Create constant 1.0 as weight and connect to grass output
		auto* WeightConst = NewObject<UMaterialExpressionConstant>(Mat);
		WeightConst->R = 1.0f;
		Mat->GetExpressionCollection().AddExpression(WeightConst);

		// Connect weight to grass output input pin 0
		GrassOutput->GrassTypes[0].Input.Connect(0, WeightConst);

		UE_LOG(LogTemp, Log, TEXT("Killer3K: Created new LandscapeGrassOutput in %s with %d grass types"),
			*Mat->GetName(), GrassOutput->GrassTypes.Num());
	}

	// Recompile the material and save
	Mat->PostEditChange();
	Mat->MarkPackageDirty();

	// Force save the material package so changes persist
	UPackage* Package = Mat->GetOutermost();
	if (Package)
	{
		FString PackageFilename;
		if (FPackageName::DoesPackageExist(Package->GetName(), &PackageFilename))
		{
			FSavePackageArgs SaveArgs;
			SaveArgs.TopLevelFlags = RF_Standalone;
			UPackage::SavePackage(Package, Mat, *PackageFilename, SaveArgs);
			UE_LOG(LogTemp, Log, TEXT("Killer3K: Saved material package %s"), *PackageFilename);
		}
	}

	return true;
}

// ============================================================
// CleanMaterialGrassOutput — remove LandscapeGrassOutput from a material
// ============================================================

bool FKiller3KGrassExecutor::CleanMaterialGrassOutput(const TMap<FString, FString>& Params, FString& OutResult)
{
	FString MatPath = Params.FindRef(TEXT("MaterialPath"));
	if (MatPath.IsEmpty())
	{
		MatPath = TEXT("/Game/Advanced_Auto_Material/Landscape_Materials_Masters/MM_Adv_MM_Landscape_30");
	}

	UMaterial* Mat = LoadObject<UMaterial>(nullptr, *MatPath);
	if (!Mat)
	{
		OutResult = FString::Printf(TEXT("Material not found: %s"), *MatPath);
		return false;
	}

	Mat->PreEditChange(nullptr);

	int32 RemovedCount = 0;
	TArray<UMaterialExpression*> ToRemove;
	for (UMaterialExpression* Expr : Mat->GetExpressionCollection().Expressions)
	{
		if (Cast<UMaterialExpressionLandscapeGrassOutput>(Expr))
		{
			ToRemove.Add(Expr);
		}
	}

	for (UMaterialExpression* Expr : ToRemove)
	{
		Mat->GetExpressionCollection().RemoveExpression(Expr);
		Expr->MarkAsGarbage();
		RemovedCount++;
	}

	Mat->PostEditChange();
	Mat->MarkPackageDirty();

	// Save the cleaned material
	UPackage* Package = Mat->GetOutermost();
	if (Package)
	{
		FString PackageFilename;
		if (FPackageName::DoesPackageExist(Package->GetName(), &PackageFilename))
		{
			FSavePackageArgs SaveArgs;
			SaveArgs.TopLevelFlags = RF_Standalone;
			UPackage::SavePackage(Package, Mat, *PackageFilename, SaveArgs);
		}
	}

	OutResult = FString::Printf(TEXT("Removed %d LandscapeGrassOutput expressions from %s"), RemovedCount, *Mat->GetName());
	return true;
}

// ============================================================
// Commands
// ============================================================

bool FKiller3KGrassExecutor::CreateLandscapeGrass(const TMap<FString, FString>& Params, FString& OutResult)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World) { OutResult = TEXT("No active world"); return false; }

	ALandscapeProxy* Landscape = FindLandscapeByLabel(World, Params.FindRef(TEXT("TargetLandscape")));
	if (!Landscape) { OutResult = TEXT("No landscape found"); return false; }

	// Parse parameters
	FString DensityStr = Params.FindRef(TEXT("Density"));
	float Density = DensityStr.IsEmpty() ? 400.0f : FCString::Atof(*DensityStr);

	FString MinScaleStr = Params.FindRef(TEXT("MinScale"));
	FString MaxScaleStr = Params.FindRef(TEXT("MaxScale"));
	float MinScale = MinScaleStr.IsEmpty() ? 0.8f : FCString::Atof(*MinScaleStr);
	float MaxScale = MaxScaleStr.IsEmpty() ? 1.2f : FCString::Atof(*MaxScaleStr);

	FString CullStr = Params.FindRef(TEXT("CullDistance"));
	int32 CullDistance = CullStr.IsEmpty() ? 12000 : FCString::Atoi(*CullStr);

	FString Style = Params.FindRef(TEXT("Style"));
	if (Style.IsEmpty()) Style = TEXT("Summer");

	FScopedTransaction Transaction(FText::FromString(TEXT("Killer3K: Create Landscape Grass")));

	// 1. Load or find grass mesh
	FString MeshPath = Params.FindRef(TEXT("GrassMesh"));
	UStaticMesh* GrassMesh = nullptr;
	if (!MeshPath.IsEmpty())
	{
		GrassMesh = LoadObject<UStaticMesh>(nullptr, *MeshPath);
	}
	if (!GrassMesh)
	{
		GrassMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	}
	if (!GrassMesh) { OutResult = TEXT("Failed to load grass mesh"); return false; }

	// 2. Create grass type
	ULandscapeGrassType* GrassType = CreateGrassType(
		TEXT("/Game/Killer3K"), TEXT("GT_Grass"),
		GrassMesh, Density, MinScale, MaxScale, CullDistance);
	if (!GrassType) { OutResult = TEXT("Failed to create grass type"); return false; }

	// 3. Add grass output to the existing landscape material's root UMaterial
	UMaterialInterface* ExistingMat = Landscape->LandscapeMaterial;
	if (ExistingMat)
	{
		UMaterial* RootMat = ExistingMat->GetMaterial();
		if (RootMat)
		{
			AddGrassOutputToMaterial(RootMat, GrassType);
			UE_LOG(LogTemp, Log, TEXT("Killer3K: Added grass output to %s"), *RootMat->GetName());
		}
	}
	else
	{
		// No existing material — fall back to creating a standalone grass material
		UMaterialParameterCollection* MPC = FindOrCreateMPC(TEXT("/Game/Killer3K"), TEXT("MPC_GrassSeason"));
		UMaterial* GrassMat = CreateGrassMaterial(
			TEXT("/Game/Killer3K"), TEXT("M_LandscapeGrass"), GrassType, MPC);
		if (!GrassMat) { OutResult = TEXT("Failed to create grass material"); return false; }
		Landscape->LandscapeMaterial = GrassMat;
	}

	// 4. Update all landscape components
	TArray<ULandscapeComponent*> Components;
	Landscape->GetComponents<ULandscapeComponent>(Components);
	for (ULandscapeComponent* Comp : Components)
	{
		Comp->UpdateMaterialInstances();
	}

	// 5. Apply season preset
	ApplySeasonPreset(World, nullptr, Style);

	// 6. Flush and rebuild grass
	Landscape->FlushGrassComponents();

	OutResult = FString::Printf(TEXT("Created grass on '%s': density=%.1f, style=%s, scale=%.1f-%.1f, cull=%d"),
		*Landscape->GetActorLabel(), Density, *Style, MinScale, MaxScale, CullDistance);
	return true;
}

bool FKiller3KGrassExecutor::SetGrassStyle(const TMap<FString, FString>& Params, FString& OutResult)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World) { OutResult = TEXT("No active world"); return false; }

	FString Style = Params.FindRef(TEXT("Style"));
	if (Style.IsEmpty()) { OutResult = TEXT("Style parameter is required"); return false; }

	if (Style.Equals(TEXT("Custom"), ESearchCase::IgnoreCase))
	{
		// Load material and modify parameters directly
		UMaterial* Mat = LoadObject<UMaterial>(nullptr, TEXT("/Game/Killer3K/M_LandscapeGrass.M_LandscapeGrass"));
		if (!Mat) { OutResult = TEXT("Grass material not found. Run CreateLandscapeGrass first."); return false; }

		FString BaseStr = Params.FindRef(TEXT("BaseColor"));
		FString TipStr = Params.FindRef(TEXT("TipColor"));
		FString WindStr = Params.FindRef(TEXT("WindStrength"));
		FString SpeedStr = Params.FindRef(TEXT("WindSpeed"));

		for (UMaterialExpression* Expr : Mat->GetExpressionCollection().Expressions)
		{
			if (auto* VP = Cast<UMaterialExpressionVectorParameter>(Expr))
			{
				if (VP->ParameterName == FName(TEXT("GrassBaseColor")) && !BaseStr.IsEmpty())
				{
					TArray<FString> Parts;
					BaseStr.ParseIntoArray(Parts, TEXT(","));
					if (Parts.Num() >= 3)
						VP->DefaultValue = FLinearColor(FCString::Atof(*Parts[0]), FCString::Atof(*Parts[1]), FCString::Atof(*Parts[2]), 1.0f);
				}
				else if (VP->ParameterName == FName(TEXT("GrassTipColor")) && !TipStr.IsEmpty())
				{
					TArray<FString> Parts;
					TipStr.ParseIntoArray(Parts, TEXT(","));
					if (Parts.Num() >= 3)
						VP->DefaultValue = FLinearColor(FCString::Atof(*Parts[0]), FCString::Atof(*Parts[1]), FCString::Atof(*Parts[2]), 1.0f);
				}
			}
			else if (auto* SP = Cast<UMaterialExpressionScalarParameter>(Expr))
			{
				if (SP->ParameterName == FName(TEXT("WindStrength")) && !WindStr.IsEmpty())
					SP->DefaultValue = FCString::Atof(*WindStr);
				else if (SP->ParameterName == FName(TEXT("WindSpeed")) && !SpeedStr.IsEmpty())
					SP->DefaultValue = FCString::Atof(*SpeedStr);
			}
		}

		Mat->PreEditChange(nullptr);
		Mat->PostEditChange();

		for (TActorIterator<ALandscapeProxy> It(World); It; ++It)
		{
			TArray<ULandscapeComponent*> Components;
			(*It)->GetComponents<ULandscapeComponent>(Components);
			for (ULandscapeComponent* Comp : Components)
				Comp->UpdateMaterialInstances();
		}
	}
	else
	{
		ApplySeasonPreset(World, nullptr, Style);
	}

	// Also apply individual wind overrides on top of preset
	FString WindStr = Params.FindRef(TEXT("WindStrength"));
	FString SpeedStr = Params.FindRef(TEXT("WindSpeed"));
	if ((!WindStr.IsEmpty() || !SpeedStr.IsEmpty()) && !Style.Equals(TEXT("Custom"), ESearchCase::IgnoreCase))
	{
		UMaterial* Mat = LoadObject<UMaterial>(nullptr, TEXT("/Game/Killer3K/M_LandscapeGrass.M_LandscapeGrass"));
		if (Mat)
		{
			for (UMaterialExpression* Expr : Mat->GetExpressionCollection().Expressions)
			{
				if (auto* SP = Cast<UMaterialExpressionScalarParameter>(Expr))
				{
					if (SP->ParameterName == FName(TEXT("WindStrength")) && !WindStr.IsEmpty())
						SP->DefaultValue = FCString::Atof(*WindStr);
					else if (SP->ParameterName == FName(TEXT("WindSpeed")) && !SpeedStr.IsEmpty())
						SP->DefaultValue = FCString::Atof(*SpeedStr);
				}
			}
			Mat->PreEditChange(nullptr);
			Mat->PostEditChange();
		}
	}

	OutResult = FString::Printf(TEXT("Grass style set to '%s'"), *Style);
	return true;
}

// ============================================================
// RepairMaterialConnections — reconnect SetMaterialAttributes to material output
// ============================================================

bool FKiller3KGrassExecutor::RepairMaterialConnections(const TMap<FString, FString>& Params, FString& OutResult)
{
	FString MatPath = Params.FindRef(TEXT("MaterialPath"));
	if (MatPath.IsEmpty())
	{
		MatPath = TEXT("/Game/Advanced_Auto_Material/Landscape_Materials_Masters/MM_Adv_MM_Landscape_30");
	}

	UMaterial* Mat = LoadObject<UMaterial>(nullptr, *MatPath);
	if (!Mat)
	{
		OutResult = FString::Printf(TEXT("Material not found: %s"), *MatPath);
		return false;
	}

	UMaterialEditorOnlyData* EditorData = Mat->GetEditorOnlyData();
	if (!EditorData)
	{
		OutResult = TEXT("No editor-only data on material");
		return false;
	}

	// Find the SetMaterialAttributes expression
	UMaterialExpressionSetMaterialAttributes* SetMatAttrs = nullptr;
	int32 ExprCount = 0;
	for (UMaterialExpression* Expr : Mat->GetExpressionCollection().Expressions)
	{
		ExprCount++;
		if (auto* SMA = Cast<UMaterialExpressionSetMaterialAttributes>(Expr))
		{
			SetMatAttrs = SMA;
		}
	}

	FString Report = FString::Printf(TEXT("Material: %s, Expressions: %d\n"), *Mat->GetName(), ExprCount);
	Report += FString::Printf(TEXT("bUseMaterialAttributes: %s\n"), Mat->bUseMaterialAttributes ? TEXT("true") : TEXT("false"));

	// Check current connection state
	bool MatAttrsConnected = EditorData->MaterialAttributes.Expression != nullptr;
	bool FrontMatConnected = EditorData->FrontMaterial.Expression != nullptr;
	Report += FString::Printf(TEXT("MaterialAttributes connected: %s\n"), MatAttrsConnected ? TEXT("true") : TEXT("false"));
	Report += FString::Printf(TEXT("FrontMaterial connected: %s\n"), FrontMatConnected ? TEXT("true") : TEXT("false"));

	if (!SetMatAttrs)
	{
		OutResult = Report + TEXT("ERROR: No UMaterialExpressionSetMaterialAttributes found in material!");
		return false;
	}

	Report += FString::Printf(TEXT("Found SetMaterialAttributes with %d inputs, %d attribute types\n"),
		SetMatAttrs->Inputs.Num(), SetMatAttrs->AttributeSetTypes.Num());

	bool bRepaired = false;

	// Reconnect MaterialAttributes if disconnected
	if (!MatAttrsConnected && Mat->bUseMaterialAttributes)
	{
		EditorData->MaterialAttributes.Connect(0, SetMatAttrs);
		Report += TEXT("REPAIRED: Connected SetMaterialAttributes -> MaterialAttributes\n");
		bRepaired = true;
	}

	// Also try FrontMaterial for Substrate
	if (!FrontMatConnected)
	{
		EditorData->FrontMaterial.Connect(0, SetMatAttrs);
		Report += TEXT("REPAIRED: Connected SetMaterialAttributes -> FrontMaterial (Substrate)\n");
		bRepaired = true;
	}

	// If bUseMaterialAttributes was somehow cleared, restore it
	if (!Mat->bUseMaterialAttributes)
	{
		Mat->bUseMaterialAttributes = true;
		Report += TEXT("REPAIRED: Set bUseMaterialAttributes = true\n");
		bRepaired = true;
	}

	if (bRepaired)
	{
		// Recompile without PreEditChange(nullptr) to avoid disconnecting again
		Mat->PostEditChange();
		Mat->MarkPackageDirty();

		// Save
		UPackage* Package = Mat->GetOutermost();
		if (Package)
		{
			FString PackageFilename;
			if (FPackageName::DoesPackageExist(Package->GetName(), &PackageFilename))
			{
				FSavePackageArgs SaveArgs;
				SaveArgs.TopLevelFlags = RF_Standalone;
				UPackage::SavePackage(Package, Mat, *PackageFilename, SaveArgs);
				Report += FString::Printf(TEXT("Saved to: %s\n"), *PackageFilename);
			}
		}

		// Update landscape components in the current world
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		if (World)
		{
			for (TActorIterator<ALandscapeProxy> It(World); It; ++It)
			{
				TArray<ULandscapeComponent*> Components;
				(*It)->GetComponents<ULandscapeComponent>(Components);
				for (ULandscapeComponent* Comp : Components)
				{
					Comp->UpdateMaterialInstances();
				}
			}
			Report += TEXT("Updated landscape material instances\n");
		}
	}
	else
	{
		Report += TEXT("No repairs needed - connections appear intact\n");
	}

	OutResult = Report;
	return true;
}

// ============================================================
// CreateSimpleLandscapeMaterial — create a new landscape material from scratch
// ============================================================

bool FKiller3KGrassExecutor::CreateSimpleLandscapeMaterial(const TMap<FString, FString>& Params, FString& OutResult)
{
	FString MatName = Params.FindRef(TEXT("Name"));
	if (MatName.IsEmpty()) MatName = TEXT("M_SimpleLandscape");

	FString PackagePath = TEXT("/Game/Killer3K");
	FString PackageName = PackagePath / MatName;
	UPackage* Package = CreatePackage(*PackageName);
	UMaterial* Mat = NewObject<UMaterial>(Package, *MatName, RF_Public | RF_Standalone | RF_Transactional);
	Mat->SetShadingModel(MSM_DefaultLit);

	// === World-position UVs for tiling ===
	auto* WorldPos = NewObject<UMaterialExpressionWorldPosition>(Mat);
	Mat->GetExpressionCollection().AddExpression(WorldPos);

	// Mask XY for UV
	auto* MaskXY = NewObject<UMaterialExpressionComponentMask>(Mat);
	MaskXY->R = true; MaskXY->G = true; MaskXY->B = false; MaskXY->A = false;
	MaskXY->Input.Connect(0, WorldPos);
	Mat->GetExpressionCollection().AddExpression(MaskXY);

	// Scale for tiling (1/500 = tiles every 500 units = 5m)
	auto* UVScale = NewObject<UMaterialExpressionConstant>(Mat);
	UVScale->R = 0.002f;
	Mat->GetExpressionCollection().AddExpression(UVScale);

	auto* TiledUV = NewObject<UMaterialExpressionMultiply>(Mat);
	TiledUV->A.Connect(0, MaskXY);
	TiledUV->B.Connect(0, UVScale);
	Mat->GetExpressionCollection().AddExpression(TiledUV);

	// === BaseColor texture ===
	UTexture* DiffTex = LoadObject<UTexture>(nullptr,
		TEXT("/Game/Advanced_Auto_Material/Textures/Grass/Adv_Grass_Flux_A1/T_Adv_Grass_Flux_A1_BaseColor"));
	auto* DiffSample = NewObject<UMaterialExpressionTextureSample>(Mat);
	if (DiffTex) DiffSample->Texture = DiffTex;
	DiffSample->Coordinates.Connect(0, TiledUV);
	Mat->GetExpressionCollection().AddExpression(DiffSample);
	Mat->GetEditorOnlyData()->BaseColor.Connect(0, DiffSample);

	// === Normal texture ===
	UTexture* NormTex = LoadObject<UTexture>(nullptr,
		TEXT("/Game/Advanced_Auto_Material/Textures/Grass/Adv_Grass_Flux_A1/T_Adv_Grass_Flux_A1_Normal"));
	auto* NormSample = NewObject<UMaterialExpressionTextureSample>(Mat);
	if (NormTex) NormSample->Texture = NormTex;
	NormSample->SamplerType = SAMPLERTYPE_Normal;
	NormSample->Coordinates.Connect(0, TiledUV);
	Mat->GetExpressionCollection().AddExpression(NormSample);
	Mat->GetEditorOnlyData()->Normal.Connect(0, NormSample);

	// === Roughness texture ===
	UTexture* RoughTex = LoadObject<UTexture>(nullptr,
		TEXT("/Game/Advanced_Auto_Material/Textures/Grass/Adv_Grass_Flux_A1/T_Adv_Grass_Flux_A1_Roughness"));
	auto* RoughSample = NewObject<UMaterialExpressionTextureSample>(Mat);
	if (RoughTex) RoughSample->Texture = RoughTex;
	RoughSample->Coordinates.Connect(0, TiledUV);
	Mat->GetExpressionCollection().AddExpression(RoughSample);
	Mat->GetEditorOnlyData()->Roughness.Connect(0, RoughSample);

	// Compile and save
	Mat->PostEditChange();
	FAssetRegistryModule::AssetCreated(Mat);
	Package->MarkPackageDirty();

	FString PackageFilename;
	if (FPackageName::DoesPackageExist(Package->GetName(), &PackageFilename))
	{
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Standalone;
		UPackage::SavePackage(Package, Mat, *PackageFilename, SaveArgs);
	}
	else
	{
		FString FilePath = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Standalone;
		UPackage::SavePackage(Package, Mat, *FilePath, SaveArgs);
	}

	// Apply to landscape
	FString bApply = Params.FindRef(TEXT("ApplyToLandscape"));
	if (bApply.IsEmpty() || bApply.Equals(TEXT("true"), ESearchCase::IgnoreCase))
	{
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		if (World)
		{
			FString Label = Params.FindRef(TEXT("TargetLandscape"));
			ALandscapeProxy* Landscape = FindLandscapeByLabel(World, Label);
			if (Landscape)
			{
				Landscape->LandscapeMaterial = Mat;
				TArray<ULandscapeComponent*> Components;
				Landscape->GetComponents<ULandscapeComponent>(Components);
				for (ULandscapeComponent* Comp : Components)
				{
					Comp->UpdateMaterialInstances();
				}
				OutResult = FString::Printf(TEXT("Created %s and applied to %s"), *PackageName, *Landscape->GetActorLabel());
				return true;
			}
		}
	}

	OutResult = FString::Printf(TEXT("Created %s"), *PackageName);
	return true;
}
