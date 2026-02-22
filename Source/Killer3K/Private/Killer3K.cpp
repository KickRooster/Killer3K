#include "Killer3K.h"
#include "Killer3KStyle.h"
#include "Killer3KCommands.h"
#include "SKiller3KChatWidget.h"
#include "Killer3KCommandRegistry.h"
#include "Killer3KMaterialExecutor.h"
#include "Killer3KLightingExecutor.h"
#include "Killer3KLevelExecutor.h"
#include "Killer3KLandscapeExecutor.h"
#include "Killer3KSceneQueryExecutor.h"
#include "Killer3KModifyActorExecutor.h"
#include "Killer3KEnvironmentExecutor.h"
#include "Killer3KPythonExecutor.h"
#include "Killer3KPCGExecutor.h"
#include "Killer3KGrassExecutor.h"
#include "Killer3KEditorExecutor.h"
#include "Killer3KSummerSceneExecutor.h"
#include "LevelEditor.h"
#include "Widgets/Docking/SDockTab.h"
#include "ToolMenus.h"

static const FName Killer3KTabName("Killer3K");

#define LOCTEXT_NAMESPACE "FKiller3KModule"

void FKiller3KModule::StartupModule()
{
	// Register style and commands
	FKiller3KStyle::Initialize();
	FKiller3KStyle::ReloadTextures();
	FKiller3KCommands::Register();

	// Register command executors
	FKiller3KCommandRegistry& Registry = FKiller3KCommandRegistry::Get();
	Registry.RegisterExecutor(MakeShared<FKiller3KMaterialExecutor>());
	Registry.RegisterExecutor(MakeShared<FKiller3KLightingExecutor>());
	Registry.RegisterExecutor(MakeShared<FKiller3KLevelExecutor>());
	Registry.RegisterExecutor(MakeShared<FKiller3KLandscapeExecutor>());
	Registry.RegisterExecutor(MakeShared<FKiller3KSceneQueryExecutor>());
	Registry.RegisterExecutor(MakeShared<FKiller3KModifyActorExecutor>());
	Registry.RegisterExecutor(MakeShared<FKiller3KEnvironmentExecutor>());
	Registry.RegisterExecutor(MakeShared<FKiller3KPythonExecutor>());
	Registry.RegisterExecutor(MakeShared<FKiller3KPCGExecutor>());
	Registry.RegisterExecutor(MakeShared<FKiller3KGrassExecutor>());
	Registry.RegisterExecutor(MakeShared<FKiller3KEditorExecutor>());
	Registry.RegisterExecutor(MakeShared<FKiller3KSummerSceneExecutor>());

	// Start HTTP Bridge for MCP integration
	HttpBridge.Start(8559);

	PluginCommands = MakeShareable(new FUICommandList);
	PluginCommands->MapAction(
		FKiller3KCommands::Get().OpenPluginWindow,
		FExecuteAction::CreateRaw(this, &FKiller3KModule::OnOpenAIPanel),
		FCanExecuteAction());

	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FKiller3KModule::RegisterMenus));

	FGlobalTabmanager::Get()->RegisterNomadTabSpawner(Killer3KTabName, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs& Args)
	{
		return SNew(SDockTab)
			.TabRole(ETabRole::NomadTab)
			[
				SNew(SKiller3KChatWidget)
			];
	}))
	.SetDisplayName(LOCTEXT("FKiller3KTabTitle", "Killer3K"))
	.SetMenuType(ETabSpawnerMenuType::Hidden);
}

void FKiller3KModule::ShutdownModule()
{
	HttpBridge.Stop();
	UToolMenus::UnRegisterStartupCallback(this);
	UToolMenus::UnregisterOwner(this);
	FKiller3KStyle::Shutdown();
	FKiller3KCommands::Unregister();
	FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(Killer3KTabName);
	FKiller3KCommandRegistry::Get().Clear();
}

void FKiller3KModule::RegisterMenus()
{
	FToolMenuOwnerScoped OwnerScoped(this);

	{
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Window");
		{
			FToolMenuSection& Section = Menu->FindOrAddSection("WindowLayout");
			Section.AddMenuEntryWithCommandList(FKiller3KCommands::Get().OpenPluginWindow, PluginCommands);
		}
	}

	{
		UToolMenu* ToolbarMenu = UToolMenus::Get()->ExtendMenu("LevelEditor.LevelEditorToolBar");
		{
			FToolMenuSection& Section = ToolbarMenu->FindOrAddSection("Settings");
			{
				FToolMenuEntry& Entry = Section.AddEntry(FToolMenuEntry::InitToolBarButton(FKiller3KCommands::Get().OpenPluginWindow));
				Entry.SetCommandList(PluginCommands);
			}
		}
	}
}

void FKiller3KModule::OnOpenAIPanel()
{
	FGlobalTabmanager::Get()->TryInvokeTab(Killer3KTabName);
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FKiller3KModule, Killer3K)
