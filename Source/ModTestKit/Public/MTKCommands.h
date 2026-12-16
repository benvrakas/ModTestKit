#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

MODTESTKIT_API DECLARE_LOG_CATEGORY_EXTERN(LogModTestKit, Log, All);

class UWorld;

/** Arguments and result of one control command. Positions in commands are metres, angles degrees. */
struct MODTESTKIT_API FMTKContext
{
	UWorld* World = nullptr;
	TSharedRef<FJsonObject> Args = MakeShared<FJsonObject>();
	TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
	FString Error;

	bool Fail(const FString& Message)
	{
		Error = Message;
		return false;
	}
};

/** Handler of one command: fills Context.Result, or returns false with Context.Error set. */
using FMTKHandler = TFunction<bool(FMTKContext&)>;

/** Registry of control commands. Other test mods may add their own commands with Register. */
class MODTESTKIT_API FMTKCommands
{
public:
	static FMTKCommands& Get();

	void Register(const FString& Name, const FString& Help, FMTKHandler Handler);
	bool Run(const FString& Name, FMTKContext& Context) const;
	void List(TArray<TPair<FString, FString>>& Out) const;

private:
	struct FEntry
	{
		FString Help;
		FMTKHandler Handler;
	};
	TMap<FString, FEntry> Entries;
};

/** Registers a command at module load: MTK_COMMAND(name, help) { ... return true; } */
#define MTK_COMMAND(Name, Help) \
	static bool MTKCmd_##Name(FMTKContext& Ctx); \
	static struct FMTKReg_##Name { FMTKReg_##Name() { FMTKCommands::Get().Register(TEXT(#Name), TEXT(Help), &MTKCmd_##Name); } } GMTKReg_##Name; \
	static bool MTKCmd_##Name(FMTKContext& Ctx)
