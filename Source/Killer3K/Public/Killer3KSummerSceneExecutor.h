#pragma once

#include "IKiller3KCommandExecutor.h"

class FKiller3KSummerSceneExecutor : public IKiller3KCommandExecutor
{
public:
	virtual TArray<FString> GetSupportedCommandTypes() const override;
	virtual FString GetCommandDescription() const override;
	virtual TSharedPtr<FJsonObject> GetInputSchema() const override;
	virtual bool Execute(const FKiller3KCommand& Command, FString& OutResult) override;

private:
	bool CreateSummerScene(const TMap<FString, FString>& Params, FString& OutResult);

	/** Helper: build and dispatch a command through the registry */
	bool DispatchStep(const FString& CommandType, const TMap<FString, FString>& Params, FString& StepResult);

	/** Assign landscape material after landscape creation */
	bool AssignLandscapeMaterial(FString& OutResult);

	/** Load layer info assets and paint Base_Layer so the material renders correctly at all distances */
	bool ConfigureLandscapeLayers(FString& OutResult);
};
