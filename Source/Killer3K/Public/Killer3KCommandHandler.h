#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "Killer3KCommandHandler.generated.h"

USTRUCT(BlueprintType)
struct FKiller3KCommand
{
	GENERATED_BODY()

	UPROPERTY()
	FString CommandType;

	UPROPERTY()
	TMap<FString, FString> Parameters;
};

/**
 * Parses AI responses into commands and dispatches them via the CommandRegistry.
 */
UCLASS()
class KILLER3K_API UKiller3KCommandHandler : public UObject
{
	GENERATED_BODY()

public:
	/** Parse AI response for JSON command blocks and execute via registry */
	UFUNCTION(BlueprintCallable, Category = "Killer3K")
	static bool ParseAndExecuteCommands(const FString& AIResponse, FString& OutResult);

	/** Parse commands from JSON string without executing */
	static bool ParseCommands(const FString& AIResponse, TArray<FKiller3KCommand>& OutCommands, FString& OutError);
};
