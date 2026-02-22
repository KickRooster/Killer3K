#include "Killer3KCommandHandler.h"
#include "Killer3KCommandRegistry.h"
#include "Json.h"
#include "JsonUtilities.h"

bool UKiller3KCommandHandler::ParseCommands(const FString& AIResponse, TArray<FKiller3KCommand>& OutCommands, FString& OutError)
{
	// Look for JSON command blocks in the response
	int32 StartIndex = AIResponse.Find(TEXT("```json"));
	if (StartIndex == INDEX_NONE)
	{
		// Try to find raw JSON object
		StartIndex = AIResponse.Find(TEXT("{\"commands\""));
		if (StartIndex == INDEX_NONE)
		{
			OutError = TEXT("No commands found in response");
			return false;
		}
		// Find matching closing brace
		int32 BraceCount = 0;
		int32 EndIndex = StartIndex;
		for (int32 i = StartIndex; i < AIResponse.Len(); i++)
		{
			if (AIResponse[i] == '{') BraceCount++;
			else if (AIResponse[i] == '}') BraceCount--;
			if (BraceCount == 0) { EndIndex = i + 1; break; }
		}
		FString JsonString = AIResponse.Mid(StartIndex, EndIndex - StartIndex);
		TSharedPtr<FJsonObject> JsonObject;
		TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonString);
		if (!FJsonSerializer::Deserialize(Reader, JsonObject) || !JsonObject.IsValid())
		{
			OutError = TEXT("Failed to parse JSON");
			return false;
		}
		const TArray<TSharedPtr<FJsonValue>>* CommandsArray;
		if (!JsonObject->TryGetArrayField(TEXT("commands"), CommandsArray))
		{
			OutError = TEXT("No commands array found");
			return false;
		}
		for (const auto& CmdVal : *CommandsArray)
		{
			TSharedPtr<FJsonObject> CmdObj = CmdVal->AsObject();
			if (!CmdObj.IsValid()) continue;
			FKiller3KCommand Cmd;
			CmdObj->TryGetStringField(TEXT("type"), Cmd.CommandType);
			const TSharedPtr<FJsonObject>* ParamsObj;
			if (CmdObj->TryGetObjectField(TEXT("params"), ParamsObj))
			{
				for (const auto& Pair : (*ParamsObj)->Values)
				{
					FString Value;
					if (Pair.Value->TryGetString(Value))
					{
						Cmd.Parameters.Add(Pair.Key, Value);
					}
					else
					{
						// Handle numeric values
						double NumVal;
						if (Pair.Value->TryGetNumber(NumVal))
						{
							Cmd.Parameters.Add(Pair.Key, FString::SanitizeFloat(NumVal));
						}
					}
				}
			}
			OutCommands.Add(Cmd);
		}
		return OutCommands.Num() > 0;
	}

	// Parse from ```json block
	StartIndex += 7;
	int32 EndIndex = AIResponse.Find(TEXT("```"), ESearchCase::IgnoreCase, ESearchDir::FromStart, StartIndex);
	if (EndIndex == INDEX_NONE)
	{
		OutError = TEXT("Malformed command block");
		return false;
	}

	FString JsonString = AIResponse.Mid(StartIndex, EndIndex - StartIndex).TrimStartAndEnd();
	TSharedPtr<FJsonObject> JsonObject;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonString);

	if (!FJsonSerializer::Deserialize(Reader, JsonObject) || !JsonObject.IsValid())
	{
		OutError = TEXT("Failed to parse JSON commands");
		return false;
	}

	const TArray<TSharedPtr<FJsonValue>>* CommandsArray;
	if (!JsonObject->TryGetArrayField(TEXT("commands"), CommandsArray))
	{
		OutError = TEXT("No commands array found");
		return false;
	}

	for (const auto& CmdVal : *CommandsArray)
	{
		TSharedPtr<FJsonObject> CmdObj = CmdVal->AsObject();
		if (!CmdObj.IsValid()) continue;

		FKiller3KCommand Cmd;
		CmdObj->TryGetStringField(TEXT("type"), Cmd.CommandType);

		const TSharedPtr<FJsonObject>* ParamsObj;
		if (CmdObj->TryGetObjectField(TEXT("params"), ParamsObj))
		{
			for (const auto& Pair : (*ParamsObj)->Values)
			{
				FString Value;
				if (Pair.Value->TryGetString(Value))
				{
					Cmd.Parameters.Add(Pair.Key, Value);
				}
				else
				{
					double NumVal;
					if (Pair.Value->TryGetNumber(NumVal))
					{
						Cmd.Parameters.Add(Pair.Key, FString::SanitizeFloat(NumVal));
					}
				}
			}
		}
		OutCommands.Add(Cmd);
	}

	return OutCommands.Num() > 0;
}

bool UKiller3KCommandHandler::ParseAndExecuteCommands(const FString& AIResponse, FString& OutResult)
{
	TArray<FKiller3KCommand> Commands;
	FString ParseError;

	if (!ParseCommands(AIResponse, Commands, ParseError))
	{
		OutResult = ParseError;
		return false;
	}

	TArray<FString> Results;
	bool bAllSuccess = true;

	for (const FKiller3KCommand& Cmd : Commands)
	{
		FString CmdResult;
		if (FKiller3KCommandRegistry::Get().DispatchCommand(Cmd, CmdResult))
		{
			Results.Add(FString::Printf(TEXT("[%s] Success: %s"), *Cmd.CommandType, *CmdResult));
		}
		else
		{
			Results.Add(FString::Printf(TEXT("[%s] Failed: %s"), *Cmd.CommandType, *CmdResult));
			bAllSuccess = false;
		}
	}

	OutResult = FString::Join(Results, TEXT("\n"));
	return bAllSuccess;
}
