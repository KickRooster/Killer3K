#include "Killer3KAISubsystem.h"
#include "Killer3KCommandRegistry.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Json.h"
#include "JsonUtilities.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

void UKiller3KAISubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	FString ConfigPath = FPaths::ProjectPluginsDir() / TEXT("Killer3K/Config/APIConfig.ini");
	if (FPaths::FileExists(ConfigPath))
	{
		FString ConfigContent;
		if (FFileHelper::LoadFileToString(ConfigContent, *ConfigPath))
		{
			TArray<FString> Lines;
			ConfigContent.ParseIntoArrayLines(Lines);
			for (const FString& Line : Lines)
			{
				if (Line.StartsWith(TEXT("APIKey=")))
				{
					APIKey = Line.RightChop(7).TrimStartAndEnd();
				}
				else if (Line.StartsWith(TEXT("APIEndpoint=")))
				{
					APIEndpoint = Line.RightChop(12).TrimStartAndEnd();
				}
			}
		}
	}

	if (APIEndpoint.IsEmpty())
	{
		APIEndpoint = TEXT("https://api.anthropic.com/v1/messages");
	}
}

void UKiller3KAISubsystem::Deinitialize()
{
	Super::Deinitialize();
}

void UKiller3KAISubsystem::ClearConversationHistory()
{
	ConversationHistory.Empty();
}

void UKiller3KAISubsystem::SendPromptToClaude(const FString& Prompt, const FString& Context)
{
	if (APIKey.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("Killer3K: API Key not configured"));
		OnAIResponseReceived.Broadcast(false, TEXT("API Key not configured. Please set up Config/APIConfig.ini"));
		OnAIResponseReceivedNative.Broadcast(false, TEXT("API Key not configured. Please set up Config/APIConfig.ini"));
		return;
	}

	// Add user message to history
	FChatMessage UserMsg;
	UserMsg.Role = TEXT("user");
	UserMsg.Content = Context.IsEmpty() ? Prompt : FString::Printf(TEXT("%s\n\nEditor Context:\n%s"), *Prompt, *Context);
	ConversationHistory.Add(UserMsg);

	// Trim history if too long
	while (ConversationHistory.Num() > MaxHistoryMessages)
	{
		ConversationHistory.RemoveAt(0);
	}

	TSharedRef<IHttpRequest> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(APIEndpoint);
	Request->SetVerb(TEXT("POST"));
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Request->SetHeader(TEXT("x-api-key"), APIKey);
	Request->SetHeader(TEXT("anthropic-version"), TEXT("2023-06-01"));

	// Build request body with full conversation history
	TSharedPtr<FJsonObject> JsonObject = MakeShareable(new FJsonObject);
	JsonObject->SetStringField(TEXT("model"), TEXT("claude-sonnet-4-20250514"));
	JsonObject->SetNumberField(TEXT("max_tokens"), 4096);

	// Dynamic system prompt built from registered executors
	FString CommandDescriptions = FKiller3KCommandRegistry::Get().BuildCommandDescriptions();
	FString SystemPrompt = FString::Printf(TEXT(
		"You are Killer3K, an AI assistant embedded in Unreal Engine Editor. "
		"You help users create game content through natural language.\n\n"
		"When the user asks you to create or modify content, respond with a JSON command block. "
		"Format your response as normal text explanation followed by a JSON command block:\n"
		"```json\n"
		"{\"commands\": [{\"type\": \"CommandType\", \"params\": {\"key\": \"value\"}}]}\n"
		"```\n\n"
		"Available commands:\n%s\n"
		"If the user is just chatting or asking questions, respond normally without commands. "
		"Be concise and helpful. Respond in the same language the user uses."),
		*CommandDescriptions);

	JsonObject->SetStringField(TEXT("system"), SystemPrompt);

	TArray<TSharedPtr<FJsonValue>> Messages;
	for (const FChatMessage& Msg : ConversationHistory)
	{
		TSharedPtr<FJsonObject> MsgObj = MakeShareable(new FJsonObject);
		MsgObj->SetStringField(TEXT("role"), Msg.Role);
		MsgObj->SetStringField(TEXT("content"), Msg.Content);
		Messages.Add(MakeShareable(new FJsonValueObject(MsgObj)));
	}
	JsonObject->SetArrayField(TEXT("messages"), Messages);

	FString RequestBody;
	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&RequestBody);
	FJsonSerializer::Serialize(JsonObject.ToSharedRef(), Writer);

	Request->SetContentAsString(RequestBody);
	Request->OnProcessRequestComplete().BindUObject(this, &UKiller3KAISubsystem::OnResponseReceived);
	Request->ProcessRequest();
}

void UKiller3KAISubsystem::OnResponseReceived(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bWasSuccessful)
{
	if (!bWasSuccessful || !Response.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("Killer3K: HTTP request failed"));
		OnAIResponseReceived.Broadcast(false, TEXT("HTTP request failed"));
		OnAIResponseReceivedNative.Broadcast(false, TEXT("HTTP request failed"));
		return;
	}

	int32 ResponseCode = Response->GetResponseCode();
	FString ResponseContent = Response->GetContentAsString();

	if (ResponseCode != 200)
	{
		UE_LOG(LogTemp, Error, TEXT("Killer3K: API error %d: %s"), ResponseCode, *ResponseContent);
		OnAIResponseReceived.Broadcast(false, FString::Printf(TEXT("API error (%d)"), ResponseCode));
		OnAIResponseReceivedNative.Broadcast(false, FString::Printf(TEXT("API error (%d)"), ResponseCode));
		return;
	}

	TSharedPtr<FJsonObject> JsonObject;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(ResponseContent);

	if (FJsonSerializer::Deserialize(Reader, JsonObject) && JsonObject.IsValid())
	{
		const TArray<TSharedPtr<FJsonValue>>* ContentArray;
		if (JsonObject->TryGetArrayField(TEXT("content"), ContentArray) && ContentArray->Num() > 0)
		{
			TSharedPtr<FJsonObject> ContentObj = (*ContentArray)[0]->AsObject();
			FString Text;
			if (ContentObj->TryGetStringField(TEXT("text"), Text))
			{
				// Add assistant response to history
				FChatMessage AssistantMsg;
				AssistantMsg.Role = TEXT("assistant");
				AssistantMsg.Content = Text;
				ConversationHistory.Add(AssistantMsg);

				OnAIResponseReceived.Broadcast(true, Text);
				OnAIResponseReceivedNative.Broadcast(true, Text);
				return;
			}
		}
	}

	UE_LOG(LogTemp, Error, TEXT("Killer3K: Failed to parse response"));
	OnAIResponseReceived.Broadcast(false, TEXT("Failed to parse response"));
	OnAIResponseReceivedNative.Broadcast(false, TEXT("Failed to parse response"));
}
