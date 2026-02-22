#pragma once

#include "CoreMinimal.h"
#include "Killer3KCommandHandler.h"
#include "Dom/JsonObject.h"

/**
 * Base class for all command executors.
 * Each executor handles a specific domain (lighting, landscape, etc.)
 * and self-describes its capabilities for the AI system prompt and MCP tools.
 */
class KILLER3K_API IKiller3KCommandExecutor
{
public:
	virtual ~IKiller3KCommandExecutor() {}

	/** Returns the command types this executor can handle (e.g. "CreateLight", "CreateLandscape") */
	virtual TArray<FString> GetSupportedCommandTypes() const = 0;

	/** Returns a description of capabilities and JSON format for the AI system prompt */
	virtual FString GetCommandDescription() const = 0;

	/** Returns JSON Schema for input parameters (used by MCP tool registration) */
	virtual TSharedPtr<FJsonObject> GetInputSchema() const { return MakeShared<FJsonObject>(); }

	/** Execute a command. Returns true on success. OutResult contains feedback for the AI. */
	virtual bool Execute(const FKiller3KCommand& Command, FString& OutResult) = 0;
};
