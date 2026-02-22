#pragma once

#include "CoreMinimal.h"
#include "Framework/Commands/Commands.h"
#include "Killer3KStyle.h"

class FKiller3KCommands : public TCommands<FKiller3KCommands>
{
public:
	FKiller3KCommands()
		: TCommands<FKiller3KCommands>(TEXT("Killer3K"), NSLOCTEXT("Contexts", "Killer3K", "Killer3K Plugin"), NAME_None, FKiller3KStyle::GetStyleSetName())
	{
	}

	virtual void RegisterCommands() override;

public:
	TSharedPtr<FUICommandInfo> OpenPluginWindow;
};
