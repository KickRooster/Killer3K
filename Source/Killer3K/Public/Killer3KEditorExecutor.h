#pragma once

#include "CoreMinimal.h"
#include "IKiller3KCommandExecutor.h"

class FKiller3KEditorExecutor : public IKiller3KCommandExecutor
{
public:
	virtual TArray<FString> GetSupportedCommandTypes() const override
	{
		return { TEXT("OpenTab") };
	}

	virtual FString GetCommandDescription() const override
	{
		return TEXT("OpenTab: Opens an editor tab by name. Params: TabName (e.g. FabTab, BridgeTab)");
	}

	virtual TSharedPtr<FJsonObject> GetInputSchema() const override;
	virtual bool Execute(const FKiller3KCommand& Command, FString& OutResult) override;
};
