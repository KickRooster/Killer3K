#pragma once

#include "CoreMinimal.h"
#include "HttpRouteHandle.h"
#include "HttpServerRequest.h"
#include "HttpResultCallback.h"

/** Delegate fired when MCP communication occurs: (Direction, Content) */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnMcpTraffic, const FString& /*Direction*/, const FString& /*Content*/);

/**
 * HTTP Bridge that exposes Killer3K executor tools as REST API.
 * GET  /api/tools   - Returns list of available tools with schemas
 * POST /api/execute - Executes a tool: {"tool":"CreateLevel","input":{...}}
 */
class FKiller3KHttpBridge
{
public:
	void Start(uint32 Port = 8559);
	void Stop();

	/** Broadcast when MCP request/response traffic occurs */
	static FOnMcpTraffic OnMcpTraffic;

private:
	static bool HandleToolsRequest(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete);
	static bool HandleExecuteRequest(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete);

	TArray<FHttpRouteHandle> RouteHandles;
	uint32 BoundPort = 0;
};
