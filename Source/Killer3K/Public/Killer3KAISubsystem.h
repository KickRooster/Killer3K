#pragma once

#include "CoreMinimal.h"
#include "EditorSubsystem.h"
#include "Http.h"
#include "Killer3KAISubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnAIResponseReceived, bool, bSuccess, const FString&, Response);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnAIResponseReceivedNative, bool, const FString&);

USTRUCT()
struct FChatMessage
{
	GENERATED_BODY()

	FString Role;
	FString Content;
};

UCLASS()
class KILLER3K_API UKiller3KAISubsystem : public UEditorSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "Killer3K")
	void SendPromptToClaude(const FString& Prompt, const FString& Context);

	UFUNCTION(BlueprintCallable, Category = "Killer3K")
	void ClearConversationHistory();

	UPROPERTY(BlueprintAssignable, Category = "Killer3K")
	FOnAIResponseReceived OnAIResponseReceived;

	FOnAIResponseReceivedNative OnAIResponseReceivedNative;

private:
	void OnResponseReceived(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bWasSuccessful);

	FString APIKey;
	FString APIEndpoint;

	TArray<FChatMessage> ConversationHistory;
	static constexpr int32 MaxHistoryMessages = 20;
};
