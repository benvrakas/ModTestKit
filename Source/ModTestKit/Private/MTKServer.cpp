#include "MTKServer.h"
#include "MTKCommands.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HttpPath.h"
#include "HttpServerModule.h"
#include "HttpServerRequest.h"
#include "HttpServerResponse.h"
#include "IHttpRouter.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

bool FMTKServer::Start(uint32 InPort)
{
	Port = InPort;
	TokenPath = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("ModTestKit"), TEXT("token.txt")));
	if (!FFileHelper::LoadFileToString(Token, *TokenPath) || Token.TrimStartAndEnd().IsEmpty())
	{
		Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
		FFileHelper::SaveStringToFile(Token, *TokenPath);
	}
	Token.TrimStartAndEndInline();

	TArray<FString> Overrides;
	GConfig->GetArray(TEXT("HTTPServer.Listeners"), TEXT("ListenerOverrides"), Overrides, GEngineIni);
	const FString Override = FString::Printf(TEXT("(Port=%u,BindAddress=127.0.0.1)"), Port);
	if (!Overrides.Contains(Override))
	{
		Overrides.Add(Override);
		GConfig->SetArray(TEXT("HTTPServer.Listeners"), TEXT("ListenerOverrides"), Overrides, GEngineIni);
	}

	Router = FHttpServerModule::Get().GetHttpRouter(Port, true);
	if (!Router.IsValid())
	{
		UE_LOG(LogModTestKit, Error, TEXT("Could not open port %u"), Port);
		return false;
	}
	const TSharedRef<FMTKServer> Self = AsShared();
	Routes.Add(Router->BindRoute(FHttpPath(TEXT("/mtk")), EHttpServerRequestVerbs::VERB_POST, FHttpRequestHandler::CreateSP(Self, &FMTKServer::HandleCommand)));
	Routes.Add(Router->BindRoute(FHttpPath(TEXT("/health")), EHttpServerRequestVerbs::VERB_GET, FHttpRequestHandler::CreateSP(Self, &FMTKServer::HandleHealth)));
	FHttpServerModule::Get().StartAllListeners();
	UE_LOG(LogModTestKit, Log, TEXT("Control endpoint at http://127.0.0.1:%u/mtk, token in %s"), Port, *TokenPath);
	return true;
}

void FMTKServer::Stop()
{
	if (Router.IsValid())
	{
		for (const FHttpRouteHandle& H : Routes)
		{
			if (H.IsValid())
			{
				Router->UnbindRoute(H);
			}
		}
	}
	Routes.Empty();
	Router.Reset();
}

UWorld* FMTKServer::GameWorld()
{
	if (!GEngine)
	{
		return nullptr;
	}
	for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
	{
		UWorld* W = Ctx.World();
		if (W && (Ctx.WorldType == EWorldType::Game || Ctx.WorldType == EWorldType::PIE) && W->GetAuthGameMode())
		{
			return W;
		}
	}
	for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
	{
		if (Ctx.World() && (Ctx.WorldType == EWorldType::Game || Ctx.WorldType == EWorldType::PIE))
		{
			return Ctx.World();
		}
	}
	return nullptr;
}

void FMTKServer::Reply(const FHttpResultCallback& OnComplete, const FString& Body)
{
	TUniquePtr<FHttpServerResponse> Response = FHttpServerResponse::Create(Body, TEXT("application/json"));
	OnComplete(MoveTemp(Response));
}

bool FMTKServer::HandleHealth(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
{
	UWorld* W = GameWorld();
	Reply(OnComplete, FString::Printf(TEXT("{\"ok\":true,\"world\":\"%s\"}"), W ? *W->GetMapName() : TEXT("")));
	return true;
}

bool FMTKServer::HandleCommand(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
{
	const TArray<FString>* Auth = Request.Headers.Find(TEXT("Authorization"));
	if (!Auth || Auth->Num() == 0 || (*Auth)[0] != TEXT("Bearer ") + Token)
	{
		TUniquePtr<FHttpServerResponse> Response = FHttpServerResponse::Create(FString(TEXT("{\"ok\":false,\"error\":\"bad token\"}")), FString(TEXT("application/json")));
		Response->Code = EHttpServerResponseCodes::Denied;
		OnComplete(MoveTemp(Response));
		return true;
	}

	const FUTF8ToTCHAR Converted(reinterpret_cast<const ANSICHAR*>(Request.Body.GetData()), Request.Body.Num());
	const FString Body(Converted.Length(), Converted.Get());
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Root) || !Root.IsValid())
	{
		Reply(OnComplete, TEXT("{\"ok\":false,\"error\":\"body is not JSON\"}"));
		return true;
	}

	FMTKContext Ctx;
	Ctx.World = GameWorld();
	const TSharedPtr<FJsonObject>* Args;
	if (Root->TryGetObjectField(TEXT("args"), Args) && Args->IsValid())
	{
		Ctx.Args = Args->ToSharedRef();
	}
	const FString Cmd = Root->GetStringField(TEXT("cmd"));
	bool bOk = false;
	if (!Ctx.World && Cmd != TEXT("help"))
	{
		Ctx.Error = TEXT("no game world loaded");
	}
	else
	{
		bOk = FMTKCommands::Get().Run(Cmd, Ctx);
	}

	TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	Out->SetBoolField(TEXT("ok"), bOk);
	if (bOk)
	{
		Out->SetObjectField(TEXT("result"), Ctx.Result);
	}
	else
	{
		Out->SetStringField(TEXT("error"), Ctx.Error);
		UE_LOG(LogModTestKit, Warning, TEXT("%s failed: %s"), *Cmd, *Ctx.Error);
	}
	FString Text;
	FJsonSerializer::Serialize(Out, TJsonWriterFactory<>::Create(&Text));
	Reply(OnComplete, Text);
	return true;
}
