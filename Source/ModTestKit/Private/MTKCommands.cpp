#include "MTKCommands.h"

DEFINE_LOG_CATEGORY(LogModTestKit);

FMTKCommands& FMTKCommands::Get()
{
	static FMTKCommands Instance;
	return Instance;
}

void FMTKCommands::Register(const FString& Name, const FString& Help, FMTKHandler Handler)
{
	Entries.Add(Name, FEntry{ Help, MoveTemp(Handler) });
}

bool FMTKCommands::Run(const FString& Name, FMTKContext& Context) const
{
	const FEntry* Entry = Entries.Find(Name);
	if (!Entry)
	{
		return Context.Fail(FString::Printf(TEXT("unknown command '%s' (try 'help')"), *Name));
	}
	return Entry->Handler(Context);
}

void FMTKCommands::List(TArray<TPair<FString, FString>>& Out) const
{
	for (const TPair<FString, FEntry>& E : Entries)
	{
		Out.Emplace(E.Key, E.Value.Help);
	}
	Out.Sort([](const TPair<FString, FString>& A, const TPair<FString, FString>& B) { return A.Key < B.Key; });
}
