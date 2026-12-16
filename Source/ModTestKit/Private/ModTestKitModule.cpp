#include "MTKCommands.h"
#include "MTKServer.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Modules/ModuleManager.h"

class FModTestKitModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		WorldInitHandle = FWorldDelegates::OnPostWorldInitialization.AddRaw(this, &FModTestKitModule::OnWorldInit);
	}

	virtual void ShutdownModule() override
	{
		FWorldDelegates::OnPostWorldInitialization.Remove(WorldInitHandle);
		if (Server.IsValid())
		{
			Server->Stop();
			Server.Reset();
		}
	}

private:
	void OnWorldInit(UWorld* World, const UWorld::InitializationValues)
	{
		if (Server.IsValid() || !World || !World->IsGameWorld())
		{
			return;
		}
		// Dedicated servers and clients default to different ports so both can run on one PC.
		uint32 Port = IsRunningDedicatedServer() ? 8899 : 8897;
		FParse::Value(FCommandLine::Get(), TEXT("MTKPort="), Port);
		Server = MakeShared<FMTKServer>();
		if (!Server->Start(Port))
		{
			Server.Reset();
		}
	}

	FDelegateHandle WorldInitHandle;
	TSharedPtr<FMTKServer> Server;
};

IMPLEMENT_MODULE(FModTestKitModule, ModTestKit)
