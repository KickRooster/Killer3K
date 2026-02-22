#include "Killer3KSceneQueryExecutor.h"
#include "Editor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/Light.h"
#include "Landscape.h"
#include "Engine/StaticMeshActor.h"
#include "Dom/JsonObject.h"

TArray<FString> FKiller3KSceneQueryExecutor::GetSupportedCommandTypes() const
{
	return { TEXT("QueryScene") };
}

FString FKiller3KSceneQueryExecutor::GetCommandDescription() const
{
	return TEXT(
		"QueryScene: Query the current scene to see what actors exist.\n"
		"  params:\n"
		"    Filter (optional): 'All', 'Lights', 'Landscape', 'StaticMesh'. Default 'All'"
	);
}

TSharedPtr<FJsonObject> FKiller3KSceneQueryExecutor::GetInputSchema() const
{
	auto Schema = MakeShared<FJsonObject>();
	Schema->SetStringField(TEXT("type"), TEXT("object"));
	auto Props = MakeShared<FJsonObject>();
	auto Filter = MakeShared<FJsonObject>();
	Filter->SetStringField(TEXT("type"), TEXT("string"));
	Filter->SetStringField(TEXT("description"), TEXT("All, Lights, Landscape, or StaticMesh"));
	TArray<TSharedPtr<FJsonValue>> EnumVals;
	EnumVals.Add(MakeShared<FJsonValueString>(TEXT("All")));
	EnumVals.Add(MakeShared<FJsonValueString>(TEXT("Lights")));
	EnumVals.Add(MakeShared<FJsonValueString>(TEXT("Landscape")));
	EnumVals.Add(MakeShared<FJsonValueString>(TEXT("StaticMesh")));
	Filter->SetArrayField(TEXT("enum"), EnumVals);
	Props->SetObjectField(TEXT("Filter"), Filter);
	Schema->SetObjectField(TEXT("properties"), Props);
	return Schema;
}

bool FKiller3KSceneQueryExecutor::Execute(const FKiller3KCommand& Command, FString& OutResult)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World)
	{
		OutResult = TEXT("No active world");
		return false;
	}

	FString Filter = Command.Parameters.FindRef(TEXT("Filter"));
	if (Filter.IsEmpty()) Filter = TEXT("All");

	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("Scene: %s"), *World->GetMapName()));

	int32 Count = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!Actor) continue;

		bool bInclude = false;
		FString TypeTag;

		if (Filter.Equals(TEXT("All"), ESearchCase::IgnoreCase))
		{
			bInclude = true;
			TypeTag = Actor->GetClass()->GetName();
		}
		else if (Filter.Equals(TEXT("Lights"), ESearchCase::IgnoreCase))
		{
			if (Actor->IsA<ALight>())
			{
				bInclude = true;
				TypeTag = Actor->GetClass()->GetName();
			}
		}
		else if (Filter.Equals(TEXT("Landscape"), ESearchCase::IgnoreCase))
		{
			if (Actor->IsA<ALandscapeProxy>())
			{
				bInclude = true;
				TypeTag = TEXT("Landscape");
			}
		}
		else if (Filter.Equals(TEXT("StaticMesh"), ESearchCase::IgnoreCase))
		{
			if (Actor->IsA<AStaticMeshActor>())
			{
				bInclude = true;
				TypeTag = TEXT("StaticMesh");
			}
		}

		if (bInclude)
		{
			FVector Loc = Actor->GetActorLocation();
			Lines.Add(FString::Printf(TEXT("  [%s] %s @ (%.0f, %.0f, %.0f)"),
				*TypeTag, *Actor->GetActorLabel(), Loc.X, Loc.Y, Loc.Z));
			Count++;
		}
	}

	Lines.Insert(FString::Printf(TEXT("Found %d actors (filter: %s)"), Count, *Filter), 1);
	OutResult = FString::Join(Lines, TEXT("\n"));
	return true;
}
