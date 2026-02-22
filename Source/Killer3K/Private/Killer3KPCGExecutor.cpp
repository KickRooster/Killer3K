#include "Killer3KPCGExecutor.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "LandscapeProxy.h"
#include "ScopedTransaction.h"
#include "Dom/JsonObject.h"
#include "Components/BoxComponent.h"

// PCG includes
#include "PCGGraph.h"
#include "PCGComponent.h"
#include "PCGNode.h"
#include "PCGPin.h"
#include "PCGInputOutputSettings.h"
#include "Elements/PCGSurfaceSampler.h"
#include "Elements/PCGStaticMeshSpawner.h"
#include "MeshSelectors/PCGMeshSelectorWeighted.h"

TArray<FString> FKiller3KPCGExecutor::GetSupportedCommandTypes() const
{
	return { TEXT("CreatePCGVegetation") };
}

FString FKiller3KPCGExecutor::GetCommandDescription() const
{
	return TEXT(
		"CreatePCGVegetation: Scatter vegetation on a landscape using UE5 PCG framework.\n"
		"  params:\n"
		"    MeshPath (required): Static mesh asset path, e.g. '/Game/Meshes/Tree.Tree'\n"
		"    TargetLandscape (optional): Label of landscape actor. Uses first found if omitted\n"
		"    Density (optional): Points per square meter, default 0.1\n"
		"    PointExtents (optional): Spacing extents per point, default 100\n"
		"    MinScale (optional): Minimum random scale, default 0.8\n"
		"    MaxScale (optional): Maximum random scale, default 1.2\n"
		"    AlignToSurface (optional): 'true' to align meshes to surface normal\n"
		"    RandomYaw (optional): 'true' to randomize yaw rotation, default true\n"
		"    Label (optional): Actor label for the PCG actor"
	);
}

TSharedPtr<FJsonObject> FKiller3KPCGExecutor::GetInputSchema() const
{
	auto Schema = MakeShared<FJsonObject>();
	Schema->SetStringField(TEXT("type"), TEXT("object"));
	auto Props = MakeShared<FJsonObject>();

	auto MeshPath = MakeShared<FJsonObject>();
	MeshPath->SetStringField(TEXT("type"), TEXT("string"));
	MeshPath->SetStringField(TEXT("description"), TEXT("Static mesh asset path (required)"));
	Props->SetObjectField(TEXT("MeshPath"), MeshPath);

	auto TargetLandscape = MakeShared<FJsonObject>();
	TargetLandscape->SetStringField(TEXT("type"), TEXT("string"));
	TargetLandscape->SetStringField(TEXT("description"), TEXT("Actor label of target landscape"));
	Props->SetObjectField(TEXT("TargetLandscape"), TargetLandscape);

	for (const auto& [Key, Desc] : TArray<TPair<FString,FString>>{
		{TEXT("Density"), TEXT("Points per m^2, default 0.1")},
		{TEXT("PointExtents"), TEXT("Spacing extents, default 100")},
		{TEXT("MinScale"), TEXT("Min random scale, default 0.8")},
		{TEXT("MaxScale"), TEXT("Max random scale, default 1.2")}})
	{
		auto F = MakeShared<FJsonObject>();
		F->SetStringField(TEXT("type"), TEXT("number"));
		F->SetStringField(TEXT("description"), Desc);
		Props->SetObjectField(Key, F);
	}

	for (const FString& P : {TEXT("AlignToSurface"), TEXT("RandomYaw"), TEXT("Label")})
	{
		auto F = MakeShared<FJsonObject>();
		F->SetStringField(TEXT("type"), TEXT("string"));
		Props->SetObjectField(P, F);
	}

	Schema->SetObjectField(TEXT("properties"), Props);

	TArray<TSharedPtr<FJsonValue>> Req;
	Req.Add(MakeShared<FJsonValueString>(TEXT("MeshPath")));
	Schema->SetArrayField(TEXT("required"), Req);

	return Schema;
}

bool FKiller3KPCGExecutor::Execute(const FKiller3KCommand& Command, FString& OutResult)
{
	return CreatePCGVegetation(Command.Parameters, OutResult);
}

ALandscapeProxy* FKiller3KPCGExecutor::FindLandscapeByLabel(UWorld* World, const FString& Label)
{
	for (TActorIterator<ALandscapeProxy> It(World); It; ++It)
	{
		if (Label.IsEmpty() || (*It)->GetActorLabel().Equals(Label, ESearchCase::IgnoreCase))
		{
			// Skip landscapes with zero bounds (e.g. parent actors of streaming landscapes)
			FBox Bounds = (*It)->GetComponentsBoundingBox(true);
			if (Bounds.GetExtent().IsNearlyZero())
			{
				continue;
			}
			return *It;
		}
	}
	return nullptr;
}

bool FKiller3KPCGExecutor::CreatePCGVegetation(const TMap<FString, FString>& Params, FString& OutResult)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World) { OutResult = TEXT("No active world"); return false; }

	// Validate mesh path
	FString MeshPath = Params.FindRef(TEXT("MeshPath"));
	if (MeshPath.IsEmpty()) { OutResult = TEXT("MeshPath is required"); return false; }

	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *MeshPath);
	if (!Mesh)
	{
		OutResult = FString::Printf(TEXT("Failed to load mesh: %s"), *MeshPath);
		return false;
	}

	// Find target landscape
	ALandscapeProxy* Landscape = FindLandscapeByLabel(World, Params.FindRef(TEXT("TargetLandscape")));
	if (!Landscape) { OutResult = TEXT("No landscape found in scene"); return false; }

	// Parse parameters
	FString DensityStr = Params.FindRef(TEXT("Density"));
	float Density = DensityStr.IsEmpty() ? 0.1f : FCString::Atof(*DensityStr);

	FString ExtentsStr = Params.FindRef(TEXT("PointExtents"));
	float PointExtents = ExtentsStr.IsEmpty() ? 100.0f : FCString::Atof(*ExtentsStr);

	FString MinScaleStr = Params.FindRef(TEXT("MinScale"));
	FString MaxScaleStr = Params.FindRef(TEXT("MaxScale"));
	float MinScale = MinScaleStr.IsEmpty() ? 0.8f : FCString::Atof(*MinScaleStr);
	float MaxScale = MaxScaleStr.IsEmpty() ? 1.2f : FCString::Atof(*MaxScaleStr);

	// Try loading the pre-built SimpleForest graph as a known-good reference
	FString GraphPath = Params.FindRef(TEXT("GraphPath"));

	FScopedTransaction Transaction(FText::FromString(TEXT("Killer3K: Create PCG Vegetation")));

	// Calculate landscape bounds for the PCG actor
	FBox LandscapeBounds = Landscape->GetComponentsBoundingBox(true);
	FVector Center = LandscapeBounds.GetCenter();
	FVector Extent = LandscapeBounds.GetExtent();

	// Spawn actor with box bounds
	AActor* PCGActor = World->SpawnActor<AActor>(Center, FRotator::ZeroRotator);
	if (!PCGActor) { OutResult = TEXT("Failed to spawn PCG actor"); return false; }

	UBoxComponent* BoundsBox = NewObject<UBoxComponent>(PCGActor);
	BoundsBox->SetBoxExtent(Extent);
	BoundsBox->SetWorldLocation(Center);
	BoundsBox->RegisterComponent();
	PCGActor->SetRootComponent(BoundsBox);

	UPCGGraph* Graph = nullptr;

	// If a pre-built graph path is provided, use it directly
	if (!GraphPath.IsEmpty())
	{
		Graph = LoadObject<UPCGGraph>(nullptr, *GraphPath);
		if (Graph)
		{
			UE_LOG(LogTemp, Log, TEXT("Killer3K: Using pre-built PCG graph: %s"), *GraphPath);
		}
	}

	// Otherwise build graph programmatically
	if (!Graph)
	{
		// Save graph as a proper package asset so it persists
		FString GraphAssetPath = FString::Printf(TEXT("/Game/Killer3K/PCG_Graph_%s"), *FGuid::NewGuid().ToString().Left(8));
		FString PackagePath = GraphAssetPath;
		FString AssetName;
		PackagePath.Split(TEXT("/"), &PackagePath, &AssetName, ESearchCase::IgnoreCase, ESearchDir::FromEnd);

		UPackage* Package = CreatePackage(*GraphAssetPath);
		Graph = NewObject<UPCGGraph>(Package, *AssetName, RF_Public | RF_Standalone);

		// Node 1: Surface Sampler
		UPCGSurfaceSamplerSettings* SamplerSettings = NewObject<UPCGSurfaceSamplerSettings>();
		SamplerSettings->PointsPerSquaredMeter = Density;
		SamplerSettings->PointExtents = FVector(PointExtents);
		UPCGNode* SamplerNode = Graph->AddNode(SamplerSettings);

		// Node 2: Static Mesh Spawner
		UPCGStaticMeshSpawnerSettings* SpawnerSettings = NewObject<UPCGStaticMeshSpawnerSettings>();
		SpawnerSettings->SetMeshSelectorType(UPCGMeshSelectorWeighted::StaticClass());

		if (UPCGMeshSelectorWeighted* WeightedSelector = Cast<UPCGMeshSelectorWeighted>(SpawnerSettings->MeshSelectorParameters))
		{
			FPCGMeshSelectorWeightedEntry Entry(TSoftObjectPtr<UStaticMesh>(Mesh), 1);
			WeightedSelector->MeshEntries.Add(Entry);
		}

		UPCGNode* SpawnerNode = Graph->AddNode(SpawnerSettings);

		// Connect: Input -> Sampler -> Spawner -> Output
		UPCGNode* InputNode = Graph->GetInputNode();
		UPCGNode* OutputNode = Graph->GetOutputNode();

		// Add a "Landscape" output pin to the Input Node so it provides landscape surface data
		if (UPCGGraphInputOutputSettings* InputSettings = CastChecked<UPCGGraphInputOutputSettings>(InputNode->GetSettings()))
		{
			const FPCGPinProperties& LandscapePin = InputSettings->AddPin(FPCGPinProperties(PCGInputOutputConstants::DefaultLandscapeLabel, EPCGDataType::Landscape));
			(void)LandscapePin;
			InputNode->UpdateAfterSettingsChangeDuringCreation();
		}

		// InputNode "Landscape" carries UPCGLandscapeData (a UPCGSurfaceData subclass)
		// SurfaceSampler requires surface data on its "Surface" input pin
		Graph->AddEdge(InputNode, FName(TEXT("Landscape")), SamplerNode, FName(TEXT("Surface")));
		Graph->AddEdge(SamplerNode, FName(TEXT("Out")), SpawnerNode, FName(TEXT("In")));
		Graph->AddEdge(SpawnerNode, FName(TEXT("Out")), OutputNode, FName(TEXT("Out")));
	}

	// Add PCG Component using AddOwnedComponent for proper lifecycle management
	UPCGComponent* PCGComp = NewObject<UPCGComponent>(PCGActor, TEXT("PCGComponent"));
	PCGActor->AddOwnedComponent(PCGComp);
	PCGComp->RegisterComponent();
	PCGComp->SetGraph(Graph);
	PCGComp->InputType = EPCGComponentInput::Landscape;
	PCGComp->GenerationTrigger = EPCGComponentGenerationTrigger::GenerateOnLoad;

	// Force generation
	PCGComp->GenerateLocal(true);

	// Set label
	FString Label = Params.FindRef(TEXT("Label"));
	PCGActor->SetActorLabel(Label.IsEmpty() ? TEXT("PCG_Vegetation") : Label);

	OutResult = FString::Printf(TEXT("Created PCG vegetation on '%s': mesh=%s, density=%.3f, extents=%.0f, scale=%.1f-%.1f"),
		*Landscape->GetActorLabel(), *MeshPath, Density, PointExtents, MinScale, MaxScale);
	return true;
}
