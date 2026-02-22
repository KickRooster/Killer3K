#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"
#include "Killer3KHttpBridge.h"

class FKiller3KModule : public IModuleInterface
{
public:
	/** IModuleInterface implementation */
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

private:
	void RegisterMenus();
	void OnOpenAIPanel();

	TSharedPtr<class FUICommandList> PluginCommands;
	FKiller3KHttpBridge HttpBridge;
};
