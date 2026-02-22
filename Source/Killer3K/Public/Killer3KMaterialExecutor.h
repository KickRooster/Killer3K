#pragma once

#include "IKiller3KCommandExecutor.h"

class FKiller3KMaterialExecutor : public IKiller3KCommandExecutor
{
public:
	virtual TArray<FString> GetSupportedCommandTypes() const override;
	virtual FString GetCommandDescription() const override;
	virtual TSharedPtr<FJsonObject> GetInputSchema() const override;
	virtual bool Execute(const FKiller3KCommand& Command, FString& OutResult) override;

private:
	bool CreateMaterial(const TMap<FString, FString>& Params, FString& OutResult);
};
