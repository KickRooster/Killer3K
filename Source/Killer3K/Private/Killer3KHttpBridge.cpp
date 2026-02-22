#include "Killer3KHttpBridge.h"
#include "Killer3KCommandRegistry.h"
#include "IKiller3KCommandExecutor.h"
#include "HttpServerModule.h"
#include "IHttpRouter.h"
#include "HttpPath.h"
#include "HttpServerResponse.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Serialization/JsonReader.h"

FOnMcpTraffic FKiller3KHttpBridge::OnMcpTraffic;

void FKiller3KHttpBridge::Start(uint32 Port)
{
	BoundPort = Port;
	TSharedPtr<IHttpRouter> Router = FHttpServerModule::Get().GetHttpRouter(Port);
	if (!Router)
	{
		UE_LOG(LogTemp, Error, TEXT("Killer3K: Failed to create HTTP router on port %d"), Port);
		return;
	}

	RouteHandles.Add(Router->BindRoute(
		FHttpPath(TEXT("/api/tools")),
		EHttpServerRequestVerbs::VERB_GET,
		FHttpRequestHandler::CreateStatic(&FKiller3KHttpBridge::HandleToolsRequest)
	));

	RouteHandles.Add(Router->BindRoute(
		FHttpPath(TEXT("/api/execute")),
		EHttpServerRequestVerbs::VERB_POST,
		FHttpRequestHandler::CreateStatic(&FKiller3KHttpBridge::HandleExecuteRequest)
	));

	FHttpServerModule::Get().StartAllListeners();
	UE_LOG(LogTemp, Log, TEXT("Killer3K: HTTP Bridge started on port %d"), Port);
}

void FKiller3KHttpBridge::Stop()
{
	if (BoundPort > 0)
	{
		FHttpServerModule::Get().StopAllListeners();
		UE_LOG(LogTemp, Log, TEXT("Killer3K: HTTP Bridge stopped"));
		BoundPort = 0;
	}
}

bool FKiller3KHttpBridge::HandleToolsRequest(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
{
	FKiller3KCommandRegistry& Registry = FKiller3KCommandRegistry::Get();
	TArray<TSharedPtr<FJsonValue>> ToolsArray;

	for (const auto& Executor : Registry.GetExecutors())
	{
		for (const FString& CmdType : Executor->GetSupportedCommandTypes())
		{
			auto ToolObj = MakeShared<FJsonObject>();
			ToolObj->SetStringField(TEXT("name"), CmdType);
			ToolObj->SetStringField(TEXT("description"), Executor->GetCommandDescription());
			ToolObj->SetObjectField(TEXT("input_schema"), Executor->GetInputSchema());
			ToolsArray.Add(MakeShared<FJsonValueObject>(ToolObj));
		}
	}

	auto RootObj = MakeShared<FJsonObject>();
	RootObj->SetArrayField(TEXT("tools"), ToolsArray);

	FString ResponseBody;
	auto Writer = TJsonWriterFactory<>::Create(&ResponseBody);
	FJsonSerializer::Serialize(RootObj, *Writer, true);

	auto Response = FHttpServerResponse::Create(ResponseBody, TEXT("application/json"));
	OnComplete(MoveTemp(Response));
	return true;
}

bool FKiller3KHttpBridge::HandleExecuteRequest(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
{
	// Parse body with proper null-termination
	FString Body;
	if (Request.Body.Num() > 0)
	{
		FUTF8ToTCHAR Converter(reinterpret_cast<const char*>(Request.Body.GetData()), Request.Body.Num());
		Body = FString(Converter.Length(), Converter.Get());
	}

	TSharedPtr<FJsonObject> JsonBody;
	auto Reader = TJsonReaderFactory<>::Create(Body);
	if (!FJsonSerializer::Deserialize(Reader, JsonBody) || !JsonBody.IsValid())
	{
		auto Resp = FHttpServerResponse::Create(TEXT("{\"success\":false,\"result\":\"Invalid JSON\"}"), TEXT("application/json"));
		OnComplete(MoveTemp(Resp));
		return true;
	}

	FString ToolName = JsonBody->GetStringField(TEXT("tool"));
	const TSharedPtr<FJsonObject>* InputObj = nullptr;
	JsonBody->TryGetObjectField(TEXT("input"), InputObj);

	// Log incoming MCP request
	OnMcpTraffic.Broadcast(TEXT("MCP >>>"), Body);

	FKiller3KCommand Cmd;
	Cmd.CommandType = ToolName;
	if (InputObj && (*InputObj).IsValid())
	{
		for (const auto& Pair : (*InputObj)->Values)
		{
			FString Val;
			if (Pair.Value->TryGetString(Val))
			{
				Cmd.Parameters.Add(Pair.Key, Val);
			}
			else
			{
				double NumVal;
				if (Pair.Value->TryGetNumber(NumVal))
				{
					Cmd.Parameters.Add(Pair.Key, FString::SanitizeFloat(NumVal));
				}
			}
		}
	}

	// Suppress all interactive dialogs during automated execution
	bool bWasUnattended = GIsRunningUnattendedScript;
	GIsRunningUnattendedScript = true;

	FString Result;
	bool bSuccess = FKiller3KCommandRegistry::Get().DispatchCommand(Cmd, Result);

	GIsRunningUnattendedScript = bWasUnattended;

	auto RespObj = MakeShared<FJsonObject>();
	RespObj->SetBoolField(TEXT("success"), bSuccess);
	RespObj->SetStringField(TEXT("result"), Result);

	FString ResponseBody;
	auto Writer = TJsonWriterFactory<>::Create(&ResponseBody);
	FJsonSerializer::Serialize(RespObj, *Writer, true);

	// Log outgoing MCP response
	OnMcpTraffic.Broadcast(TEXT("MCP <<<"), ResponseBody);

	auto Resp = FHttpServerResponse::Create(ResponseBody, TEXT("application/json"));
	OnComplete(MoveTemp(Resp));
	return true;
}
