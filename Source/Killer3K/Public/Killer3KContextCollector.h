#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "Killer3KContextCollector.generated.h"

UCLASS()
class KILLER3K_API UKiller3KContextCollector : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Killer3K")
	static FString CollectEditorContext();

private:
	static FString GetCurrentLevelInfo();
	static FString GetSelectedActorsInfo();
	static FString GetContentBrowserSelection();
};
