#include "Killer3KLevelExecutor.h"
#include "Editor.h"
#include "FileHelpers.h"
#include "Engine/World.h"
#include "EditorLevelUtils.h"
#include "ScopedTransaction.h"
#include "Misc/PackageName.h"
#include "Dom/JsonObject.h"
#include "Misc/CommandLine.h"

TArray<FString> FKiller3KLevelExecutor::GetSupportedCommandTypes() const
{
	return { TEXT("CreateLevel") };
}

FString FKiller3KLevelExecutor::GetCommandDescription() const
{
	return TEXT(
		"CreateLevel: Create a new empty level/map and open it in the editor.\n"
		"  params:\n"
		"    LevelName (optional): Name for the level, default \"NewLevel\"\n"
		"    SavePath (optional): Content path to save, e.g. \"/Game/Maps\". If empty, creates unsaved map."
	);
}

bool FKiller3KLevelExecutor::Execute(const FKiller3KCommand& Command, FString& OutResult)
{
	return CreateNewLevel(Command.Parameters, OutResult);
}

TSharedPtr<FJsonObject> FKiller3KLevelExecutor::GetInputSchema() const
{
	auto Schema = MakeShared<FJsonObject>();
	Schema->SetStringField(TEXT("type"), TEXT("object"));
	auto Props = MakeShared<FJsonObject>();
	auto LevelName = MakeShared<FJsonObject>();
	LevelName->SetStringField(TEXT("type"), TEXT("string"));
	LevelName->SetStringField(TEXT("description"), TEXT("Name for the level, default NewLevel"));
	Props->SetObjectField(TEXT("LevelName"), LevelName);
	auto SavePath = MakeShared<FJsonObject>();
	SavePath->SetStringField(TEXT("type"), TEXT("string"));
	SavePath->SetStringField(TEXT("description"), TEXT("Content path to save, e.g. /Game/Maps. If empty, creates unsaved map"));
	Props->SetObjectField(TEXT("SavePath"), SavePath);
	Schema->SetObjectField(TEXT("properties"), Props);
	return Schema;
}

bool FKiller3KLevelExecutor::CreateNewLevel(const TMap<FString, FString>& Params, FString& OutResult)
{
	if (!GEditor)
	{
		OutResult = TEXT("Editor not available");
		return false;
	}

	// Suppress all interactive dialogs during automated execution
	bool bWasUnattended = GIsRunningUnattendedScript;
	GIsRunningUnattendedScript = true;

	// Clear dirty flag on current world to suppress "Save current map?" dialog
	UWorld* CurrentWorld = GEditor->GetEditorWorldContext().World();
	if (CurrentWorld)
	{
		CurrentWorld->GetOutermost()->SetDirtyFlag(false);
	}

	// Create new empty map (this replaces the current map)
	UWorld* NewWorld = GEditor->NewMap();

	GIsRunningUnattendedScript = bWasUnattended;

	if (!NewWorld)
	{
		OutResult = TEXT("Failed to create new level");
		return false;
	}

	FString LevelName = Params.FindRef(TEXT("LevelName"));
	if (LevelName.IsEmpty())
	{
		LevelName = TEXT("NewLevel");
	}

	// If SavePath is provided, save the map
	FString SavePath = Params.FindRef(TEXT("SavePath"));
	if (!SavePath.IsEmpty())
	{
		FString FullPath = SavePath / LevelName;
		FString PackageFilename;
		if (FPackageName::TryConvertLongPackageNameToFilename(FullPath, PackageFilename, FPackageName::GetMapPackageExtension()))
		{
			FEditorFileUtils::SaveMap(NewWorld, PackageFilename);
			OutResult = FString::Printf(TEXT("Created and saved new level: %s"), *FullPath);
			return true;
		}
	}

	OutResult = FString::Printf(TEXT("Created new empty level (unsaved). Use File > Save As to save it."));
	return true;
}
