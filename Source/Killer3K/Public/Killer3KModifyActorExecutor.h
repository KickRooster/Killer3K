#pragma once

#include "IKiller3KCommandExecutor.h"

class FKiller3KModifyActorExecutor : public IKiller3KCommandExecutor
{
public:
	virtual TArray<FString> GetSupportedCommandTypes() const override;
	virtual FString GetCommandDescription() const override;
	virtual TSharedPtr<FJsonObject> GetInputSchema() const override;
	virtual bool Execute(const FKiller3KCommand& Command, FString& OutResult) override;

private:
	AActor* FindActorByLabel(UWorld* World, const FString& Label);
};
