#include "Killer3KCommands.h"

#define LOCTEXT_NAMESPACE "FKiller3KModule"

void FKiller3KCommands::RegisterCommands()
{
	UI_COMMAND(OpenPluginWindow, "Killer3K", "Open Killer3K AI Assistant", EUserInterfaceActionType::Button, FInputChord());
}

#undef LOCTEXT_NAMESPACE
