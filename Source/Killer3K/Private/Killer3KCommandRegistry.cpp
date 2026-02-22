#include "Killer3KCommandRegistry.h"

FKiller3KCommandRegistry& FKiller3KCommandRegistry::Get()
{
	static FKiller3KCommandRegistry Instance;
	return Instance;
}

void FKiller3KCommandRegistry::RegisterExecutor(TSharedPtr<IKiller3KCommandExecutor> Executor)
{
	if (Executor.IsValid())
	{
		Executors.Add(Executor);
		UE_LOG(LogTemp, Log, TEXT("Killer3K: Registered executor for: %s"),
			*FString::Join(Executor->GetSupportedCommandTypes(), TEXT(", ")));
	}
}

bool FKiller3KCommandRegistry::DispatchCommand(const FKiller3KCommand& Command, FString& OutResult)
{
	IKiller3KCommandExecutor* Executor = FindExecutor(Command.CommandType);
	if (!Executor)
	{
		OutResult = FString::Printf(TEXT("No executor found for command: %s"), *Command.CommandType);
		return false;
	}

	return Executor->Execute(Command, OutResult);
}

FString FKiller3KCommandRegistry::BuildCommandDescriptions() const
{
	FString Result;
	for (const auto& Executor : Executors)
	{
		Result += Executor->GetCommandDescription();
		Result += TEXT("\n\n");
	}
	return Result;
}

void FKiller3KCommandRegistry::Clear()
{
	Executors.Empty();
}

IKiller3KCommandExecutor* FKiller3KCommandRegistry::FindExecutor(const FString& CommandType) const
{
	for (const auto& Executor : Executors)
	{
		for (const FString& Type : Executor->GetSupportedCommandTypes())
		{
			if (Type.Equals(CommandType, ESearchCase::IgnoreCase))
			{
				return Executor.Get();
			}
		}
	}
	return nullptr;
}
