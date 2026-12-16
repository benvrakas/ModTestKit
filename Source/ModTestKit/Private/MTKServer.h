#pragma once

#include "CoreMinimal.h"
#include "HttpRouteHandle.h"
#include "HttpResultCallback.h"

class IHttpRouter;
struct FHttpServerRequest;

/** Local HTTP endpoint: POST /mtk {"cmd": "...", "args": {...}} with "Authorization: Bearer <token>". */
class FMTKServer : public TSharedFromThis<FMTKServer>
{
public:
	bool Start(uint32 InPort);
	void Stop();
	uint32 GetPort() const { return Port; }
	const FString& GetTokenPath() const { return TokenPath; }

private:
	bool HandleCommand(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete);
	bool HandleHealth(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete);
	static UWorld* GameWorld();
	static void Reply(const FHttpResultCallback& OnComplete, const FString& Body);

	TSharedPtr<IHttpRouter> Router;
	TArray<FHttpRouteHandle> Routes;
	FString Token;
	FString TokenPath;
	uint32 Port = 0;
};
