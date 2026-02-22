#pragma once

#include "CoreMinimal.h"
#include "IKiller3KCommandExecutor.h"

/**
 * Central registry for command executors.
 * Manages executor registration, command dispatch, and system prompt generation.
 */
class KILLER3K_API FKiller3KCommandRegistry
{
public:
	static FKiller3KCommandRegistry& Get();

	/** Register an executor. Registry takes ownership. */
	void RegisterExecutor(TSharedPtr<IKiller3KCommandExecutor> Executor);

	/** Dispatch a command to the appropriate executor */
	bool DispatchCommand(const FKiller3KCommand& Command, FString& OutResult);

	/** Build aggregated command descriptions for the AI system prompt */
	FString BuildCommandDescriptions() const;

	/** Get all registered executors (for HTTP bridge tool listing) */
	const TArray<TSharedPtr<IKiller3KCommandExecutor>>& GetExecutors() const { return Executors; }

	/** Clear all registered executors */
	void Clear();

private:
	FKiller3KCommandRegistry() {}

	TArray<TSharedPtr<IKiller3KCommandExecutor>> Executors;

	/** Find executor that handles the given command type */
	IKiller3KCommandExecutor* FindExecutor(const FString& CommandType) const;
};
