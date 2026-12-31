#include "AIMCPBridge.h"

#include "AIUEBridge.h"
#include "AIUEBridgeHelpers.h"
#include "AIToolRegistry.h"
#include "HttpPath.h"
#include "HttpServerModule.h"
#include "HttpServerRequest.h"
#include "HttpServerResponse.h"
#include "IHttpRouter.h"

void FAIMCPBridge::Start(const int32 Port)
{
	if (bIsRunning)
	{
		return;
	}

	ServerPort = Port;
	FHttpServerModule& HttpServerModule = FHttpServerModule::Get();
	TSharedPtr<IHttpRouter> Router = HttpServerModule.GetHttpRouter(Port);

	if (!Router.IsValid())
	{
		UE_LOG(LogAIUEBridge, Error, TEXT("Failed to get HTTP router on port %d"), Port);
		return;
	}

	Router->BindRoute(
		FHttpPath(TEXT("/api/health")),
		EHttpServerRequestVerbs::VERB_GET,
		FHttpRequestHandler([this](const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
		{
			return HandleHealth(Request, OnComplete);
		}));

	Router->BindRoute(
		FHttpPath(TEXT("/api/tools")),
		EHttpServerRequestVerbs::VERB_GET,
		FHttpRequestHandler([this](const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
		{
			return HandleListTools(Request, OnComplete);
		}));

	Router->BindRoute(
		FHttpPath(TEXT("/api/tool/execute")),
		EHttpServerRequestVerbs::VERB_POST,
		FHttpRequestHandler([this](const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
		{
			return HandleExecuteTool(Request, OnComplete);
		}));

	HttpServerModule.StartAllListeners();
	bIsRunning = true;

	UE_LOG(LogAIUEBridge, Log, TEXT("AIUEBridge MCP server started on port %d"), Port);
}

void FAIMCPBridge::Stop()
{
	if (!bIsRunning)
	{
		return;
	}

	FHttpServerModule& HttpServerModule = FHttpServerModule::Get();
	HttpServerModule.StopAllListeners();
	bIsRunning = false;

	UE_LOG(LogAIUEBridge, Log, TEXT("AIUEBridge MCP server stopped"));
}

bool FAIMCPBridge::HandleHealth(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("status"), TEXT("ok"));
	Body->SetStringField(TEXT("service"), TEXT("AIUEBridge"));
	Body->SetNumberField(TEXT("port"), ServerPort);
	OnComplete(MakeJsonResponse(Body));
	return true;
}

bool FAIMCPBridge::HandleListTools(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
{
	const TSharedPtr<FJsonObject> Tools = FAIToolRegistry::Get().ListTools();
	OnComplete(MakeJsonResponse(Tools));
	return true;
}

bool FAIMCPBridge::HandleExecuteTool(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
{
	const FString BodyString = RequestBodyToString(Request);
	const TSharedPtr<FJsonObject> RequestJson = AIUEBridgeHelpers::ParseJsonObject(BodyString);

	if (!RequestJson.IsValid())
	{
		TSharedPtr<FJsonObject> ErrorBody = MakeShared<FJsonObject>();
		ErrorBody->SetBoolField(TEXT("success"), false);
		ErrorBody->SetStringField(TEXT("message"), TEXT("Invalid JSON body"));
		OnComplete(MakeJsonResponse(ErrorBody, EHttpServerResponseCodes::BadRequest));
		return true;
	}

	FString ToolName;
	if (!RequestJson->TryGetStringField(TEXT("tool"), ToolName) || ToolName.IsEmpty())
	{
		TSharedPtr<FJsonObject> ErrorBody = MakeShared<FJsonObject>();
		ErrorBody->SetBoolField(TEXT("success"), false);
		ErrorBody->SetStringField(TEXT("message"), TEXT("Missing required field: tool"));
		OnComplete(MakeJsonResponse(ErrorBody, EHttpServerResponseCodes::BadRequest));
		return true;
	}

	TSharedPtr<FJsonObject> Params;
	const TSharedPtr<FJsonObject>* ParamsPtr = nullptr;
	if (RequestJson->TryGetObjectField(TEXT("params"), ParamsPtr) && ParamsPtr && ParamsPtr->IsValid())
	{
		Params = *ParamsPtr;
	}
	else
	{
		Params = MakeShared<FJsonObject>();
	}

	const FAIToolResponse ToolResponse = FAIToolRegistry::Get().ExecuteTool(ToolName, Params);
	const EHttpServerResponseCodes StatusCode = ToolResponse.bSuccess
		? EHttpServerResponseCodes::Ok
		: EHttpServerResponseCodes::BadRequest;

	OnComplete(MakeJsonResponse(ToolResponse.ToJson(), StatusCode));
	return true;
}

TUniquePtr<FHttpServerResponse> FAIMCPBridge::MakeJsonResponse(
	const TSharedPtr<FJsonObject>& JsonBody,
	const EHttpServerResponseCodes StatusCode) const
{
	TUniquePtr<FHttpServerResponse> Response = MakeUnique<FHttpServerResponse>();
	Response->Code = StatusCode;
	Response->Headers.Add(TEXT("Content-Type"), { TEXT("application/json") });

	const FString JsonString = AIUEBridgeHelpers::JsonObjectToString(JsonBody);
	FTCHARToUTF8 UTF8String(*JsonString);
	Response->Body.Append(reinterpret_cast<const uint8*>(UTF8String.Get()), UTF8String.Length());
	return Response;
}

FString FAIMCPBridge::RequestBodyToString(const FHttpServerRequest& Request) const
{
	if (Request.Body.Num() == 0)
	{
		return FString();
	}

	FUTF8ToTCHAR Convert(reinterpret_cast<const ANSICHAR*>(Request.Body.GetData()), Request.Body.Num());
	return FString(Convert.Length(), Convert.Get());
}
