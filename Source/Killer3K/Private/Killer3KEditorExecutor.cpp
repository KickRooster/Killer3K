#include "Killer3KEditorExecutor.h"
#include "Framework/Docking/TabManager.h"

TSharedPtr<FJsonObject> FKiller3KEditorExecutor::GetInputSchema() const
{
	auto Schema = MakeShared<FJsonObject>();
	Schema->SetStringField(TEXT("type"), TEXT("object"));
	auto Props = MakeShared<FJsonObject>();
	auto TabNameProp = MakeShared<FJsonObject>();
	TabNameProp->SetStringField(TEXT("type"), TEXT("string"));
	TabNameProp->SetStringField(TEXT("description"), TEXT("Tab spawner name, e.g. FabTab, BridgeTab"));
	Props->SetObjectField(TEXT("TabName"), TabNameProp);
	Schema->SetObjectField(TEXT("properties"), Props);
	TArray<TSharedPtr<FJsonValue>> Req;
	Req.Add(MakeShared<FJsonValueString>(TEXT("TabName")));
	Schema->SetArrayField(TEXT("required"), Req);
	return Schema;
}

bool FKiller3KEditorExecutor::Execute(const FKiller3KCommand& Command, FString& OutResult)
{
	FString TabName = Command.Parameters.FindRef(TEXT("TabName"));
	if (TabName.IsEmpty())
	{
		OutResult = TEXT("TabName parameter is required");
		return false;
	}

	TSharedPtr<SDockTab> Tab = FGlobalTabmanager::Get()->TryInvokeTab(FName(*TabName));
	if (Tab.IsValid())
	{
		OutResult = FString::Printf(TEXT("Opened tab: %s"), *TabName);
		return true;
	}

	OutResult = FString::Printf(TEXT("Failed to open tab: %s (tab spawner not registered)"), *TabName);
	return false;
}
