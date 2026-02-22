#include "Killer3KContextCollector.h"
#include "Editor.h"
#include "Selection.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "ContentBrowserModule.h"
#include "IContentBrowserSingleton.h"

FString UKiller3KContextCollector::CollectEditorContext()
{
	TArray<FString> ContextParts;

	ContextParts.Add(TEXT("=== Unreal Editor Context ===\n"));
	ContextParts.Add(GetCurrentLevelInfo());
	ContextParts.Add(GetSelectedActorsInfo());
	ContextParts.Add(GetContentBrowserSelection());

	return FString::Join(ContextParts, TEXT("\n"));
}

FString UKiller3KContextCollector::GetCurrentLevelInfo()
{
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World)
		return TEXT("No active level");

	return FString::Printf(TEXT("Current Level: %s"), *World->GetName());
}

FString UKiller3KContextCollector::GetSelectedActorsInfo()
{
	TArray<FString> ActorInfos;
	USelection* SelectedActors = GEditor->GetSelectedActors();

	if (SelectedActors->Num() == 0)
		return TEXT("No actors selected");

	ActorInfos.Add(FString::Printf(TEXT("Selected Actors (%d):"), SelectedActors->Num()));

	for (FSelectionIterator It(*SelectedActors); It; ++It)
	{
		AActor* Actor = Cast<AActor>(*It);
		if (Actor)
		{
			FVector Location = Actor->GetActorLocation();
			ActorInfos.Add(FString::Printf(TEXT("  - %s (Class: %s, Location: %s)"),
				*Actor->GetActorLabel(),
				*Actor->GetClass()->GetName(),
				*Location.ToString()));
		}
	}

	return FString::Join(ActorInfos, TEXT("\n"));
}

FString UKiller3KContextCollector::GetContentBrowserSelection()
{
	FContentBrowserModule& ContentBrowserModule = FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser");
	TArray<FAssetData> SelectedAssets;
	ContentBrowserModule.Get().GetSelectedAssets(SelectedAssets);

	if (SelectedAssets.Num() == 0)
		return TEXT("No assets selected in Content Browser");

	TArray<FString> AssetInfos;
	AssetInfos.Add(FString::Printf(TEXT("Selected Assets (%d):"), SelectedAssets.Num()));

	for (const FAssetData& Asset : SelectedAssets)
	{
		AssetInfos.Add(FString::Printf(TEXT("  - %s (Type: %s)"),
			*Asset.AssetName.ToString(),
			*Asset.AssetClassPath.ToString()));
	}

	return FString::Join(AssetInfos, TEXT("\n"));
}
