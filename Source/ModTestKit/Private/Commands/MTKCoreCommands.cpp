#include "MTKCommands.h"
#include "MTKUtil.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "FGRecipe.h"
#include "FGRecipeManager.h"
#include "UObject/UnrealType.h"

namespace
{
	FString ExportProperty(const FProperty* Prop, const void* Container)
	{
		FString Text;
		Prop->ExportText_InContainer(0, Text, Container, nullptr, nullptr, PPF_None);
		return Text.Len() > 4000 ? Text.Left(4000) + TEXT("...") : Text;
	}

	/** Resolves "id" to an actor, or "id.Component" to one of its components. */
	UObject* ResolveTarget(UWorld* World, const FString& Id)
	{
		FString ActorId = Id, Component;
		Id.Split(TEXT("."), &ActorId, &Component);
		AActor* Actor = MTK::FindActor(World, ActorId);
		if (!Actor || Component.IsEmpty())
		{
			return Actor;
		}
		for (UActorComponent* C : Actor->GetComponents())
		{
			if (C && C->GetName() == Component)
			{
				return C;
			}
		}
		return nullptr;
	}
}

MTK_COMMAND(help, "Lists commands.")
{
	TArray<TPair<FString, FString>> All;
	FMTKCommands::Get().List(All);
	for (const TPair<FString, FString>& E : All)
	{
		Ctx.Result->SetStringField(E.Key, E.Value);
	}
	return true;
}

MTK_COMMAND(ping, "World name, net mode, game time.")
{
	Ctx.Result->SetStringField(TEXT("map"), Ctx.World->GetMapName());
	Ctx.Result->SetStringField(TEXT("netMode"), Ctx.World->GetNetMode() == NM_DedicatedServer ? TEXT("dedicated") : Ctx.World->GetNetMode() == NM_ListenServer ? TEXT("listen") : Ctx.World->GetNetMode() == NM_Client ? TEXT("client") : TEXT("standalone"));
	Ctx.Result->SetNumberField(TEXT("time"), Ctx.World->GetTimeSeconds());
	return true;
}

MTK_COMMAND(exec, "Runs a console command {command}; returns its output.")
{
	const FString Command = Ctx.Args->GetStringField(TEXT("command"));
	FStringOutputDevice Out;
	Out.SetAutoEmitLineTerminator(true);
	const bool bHandled = GEngine->Exec(Ctx.World, *Command, Out);
	Ctx.Result->SetBoolField(TEXT("handled"), bHandled);
	Ctx.Result->SetStringField(TEXT("output"), Out);
	return true;
}

MTK_COMMAND(find, "Actors whose class name contains {class}; optional {near:[x,y,z], radius (m), limit}.")
{
	const FString ClassFilter = Ctx.Args->GetStringField(TEXT("class"));
	FVector Near;
	const bool bNear = MTK::ReadVector(*Ctx.Args, TEXT("near"), Near);
	double Radius = 0;
	Ctx.Args->TryGetNumberField(TEXT("radius"), Radius);
	const double RadiusUU = (Radius > 0 ? Radius : 100.0) * 100.0;
	int32 Limit = 200;
	Ctx.Args->TryGetNumberField(TEXT("limit"), Limit);

	TArray<AActor*> Found;
	for (TActorIterator<AActor> It(Ctx.World); It; ++It)
	{
		if (!IsValid(*It) || !It->GetClass()->GetName().Contains(ClassFilter))
		{
			continue;
		}
		if (bNear && FVector::Dist(It->GetActorLocation(), Near) > RadiusUU)
		{
			continue;
		}
		Found.Add(*It);
	}
	if (bNear)
	{
		Found.Sort([&Near](const AActor& A, const AActor& B) { return FVector::DistSquared(A.GetActorLocation(), Near) < FVector::DistSquared(B.GetActorLocation(), Near); });
	}
	TArray<TSharedPtr<FJsonValue>> List;
	for (int32 i = 0; i < Found.Num() && i < Limit; ++i)
	{
		List.Add(MakeShared<FJsonValueObject>(MTK::DescribeActor(Found[i])));
	}
	Ctx.Result->SetNumberField(TEXT("count"), Found.Num());
	Ctx.Result->SetArrayField(TEXT("actors"), List);
	return true;
}

MTK_COMMAND(props, "Properties of {id} (actor, or actor.Component) whose name contains {filter}; also lists components.")
{
	UObject* Target = ResolveTarget(Ctx.World, Ctx.Args->GetStringField(TEXT("id")));
	if (!Target)
	{
		return Ctx.Fail(TEXT("no such actor or component"));
	}
	const FString Filter = Ctx.Args->GetStringField(TEXT("filter"));
	TSharedRef<FJsonObject> Props = MakeShared<FJsonObject>();
	for (TFieldIterator<FProperty> It(Target->GetClass()); It; ++It)
	{
		if (Filter.IsEmpty() || It->GetName().Contains(Filter))
		{
			Props->SetStringField(It->GetName(), ExportProperty(*It, Target));
		}
	}
	Ctx.Result->SetStringField(TEXT("class"), Target->GetClass()->GetName());
	Ctx.Result->SetObjectField(TEXT("props"), Props);
	if (AActor* Actor = Cast<AActor>(Target))
	{
		TArray<TSharedPtr<FJsonValue>> Comps;
		for (UActorComponent* C : Actor->GetComponents())
		{
			if (C)
			{
				Comps.Add(MakeShared<FJsonValueString>(C->GetName() + TEXT(" (") + C->GetClass()->GetName() + TEXT(")")));
			}
		}
		Ctx.Result->SetArrayField(TEXT("components"), Comps);
	}
	return true;
}

MTK_COMMAND(set, "Sets property {prop} of {id} from Unreal export text {value}.")
{
	UObject* Target = ResolveTarget(Ctx.World, Ctx.Args->GetStringField(TEXT("id")));
	if (!Target)
	{
		return Ctx.Fail(TEXT("no such actor or component"));
	}
	FProperty* Prop = Target->GetClass()->FindPropertyByName(FName(*Ctx.Args->GetStringField(TEXT("prop"))));
	if (!Prop)
	{
		return Ctx.Fail(TEXT("no such property"));
	}
	const FString Value = Ctx.Args->GetStringField(TEXT("value"));
	if (!Prop->ImportText_InContainer(*Value, Target, Target, PPF_None))
	{
		return Ctx.Fail(TEXT("value not accepted"));
	}
	Ctx.Result->SetStringField(TEXT("value"), ExportProperty(Prop, Target));
	return true;
}

MTK_COMMAND(call, "Calls UFUNCTION {function} on {id} with {params:{name: export text}}; returns out values.")
{
	UObject* Target = ResolveTarget(Ctx.World, Ctx.Args->GetStringField(TEXT("id")));
	if (!Target)
	{
		return Ctx.Fail(TEXT("no such actor or component"));
	}
	UFunction* Func = Target->FindFunction(FName(*Ctx.Args->GetStringField(TEXT("function"))));
	if (!Func)
	{
		return Ctx.Fail(TEXT("no such function"));
	}
	const TSharedPtr<FJsonObject>* Params = nullptr;
	Ctx.Args->TryGetObjectField(TEXT("params"), Params);

	uint8* Buffer = static_cast<uint8*>(FMemory_Alloca(FMath::Max<int32>(Func->ParmsSize, 1)));
	FMemory::Memzero(Buffer, Func->ParmsSize);
	for (TFieldIterator<FProperty> It(Func); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
	{
		It->InitializeValue_InContainer(Buffer);
		FString Text;
		if (Params && (*Params)->TryGetStringField(It->GetName(), Text))
		{
			It->ImportText_InContainer(*Text, Buffer, nullptr, PPF_None);
		}
	}
	Target->ProcessEvent(Func, Buffer);
	TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	for (TFieldIterator<FProperty> It(Func); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
	{
		if (It->HasAnyPropertyFlags(CPF_OutParm | CPF_ReturnParm))
		{
			Out->SetStringField(It->GetName(), ExportProperty(*It, Buffer));
		}
		It->DestroyValue_InContainer(Buffer);
	}
	Ctx.Result->SetObjectField(TEXT("out"), Out);
	return true;
}

MTK_COMMAND(destroy, "Destroys actors {ids:[...]}.")
{
	int32 Count = 0;
	for (const TSharedPtr<FJsonValue>& V : Ctx.Args->GetArrayField(TEXT("ids")))
	{
		if (AActor* A = MTK::FindActor(Ctx.World, V->AsString()))
		{
			A->Destroy();
			++Count;
		}
	}
	Ctx.Result->SetNumberField(TEXT("destroyed"), Count);
	return true;
}

MTK_COMMAND(recipes, "Recipes whose class or product name contains {filter}.")
{
	const FString Filter = Ctx.Args->GetStringField(TEXT("filter"));
	TArray<FString> Near;
	MTK::FindRecipe(Ctx.World, Filter, Near);
	TArray<TSharedPtr<FJsonValue>> List;
	for (const FString& N : Near)
	{
		List.Add(MakeShared<FJsonValueString>(N));
	}
	Ctx.Result->SetArrayField(TEXT("recipes"), List);
	return true;
}

MTK_COMMAND(components, "Components of {id} whose class or name contains {filter}: name, class, world position, forward direction.")
{
	AActor* Actor = MTK::FindActor(Ctx.World, Ctx.Args->GetStringField(TEXT("id")));
	if (!Actor)
	{
		return Ctx.Fail(TEXT("no such actor"));
	}
	const FString Filter = Ctx.Args->GetStringField(TEXT("filter"));
	TArray<TSharedPtr<FJsonValue>> List;
	for (UActorComponent* C : Actor->GetComponents())
	{
		if (!C || (!Filter.IsEmpty() && !C->GetName().Contains(Filter) && !C->GetClass()->GetName().Contains(Filter)))
		{
			continue;
		}
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("name"), C->GetName());
		O->SetStringField(TEXT("class"), C->GetClass()->GetName());
		if (const USceneComponent* S = Cast<USceneComponent>(C))
		{
			O->SetArrayField(TEXT("at"), MTK::VectorToJson(S->GetComponentLocation()));
			O->SetArrayField(TEXT("dir"), MTK::VectorToJson(S->GetForwardVector() * 100.0));
		}
		List.Add(MakeShared<FJsonValueObject>(O));
	}
	Ctx.Result->SetArrayField(TEXT("components"), List);
	return true;
}

MTK_COMMAND(trace, "Line trace from {from} to {to} (m): what it hits first (actor, component, position, normal).")
{
	FVector From, To;
	if (!MTK::ReadVector(*Ctx.Args, TEXT("from"), From) || !MTK::ReadVector(*Ctx.Args, TEXT("to"), To))
	{
		return Ctx.Fail(TEXT("need from and to"));
	}
	FHitResult Hit;
	FCollisionQueryParams Params(TEXT("MTKTrace"), true);
	const bool bHit = Ctx.World->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params);
	Ctx.Result->SetBoolField(TEXT("hit"), bHit);
	if (bHit)
	{
		Ctx.Result->SetArrayField(TEXT("at"), MTK::VectorToJson(Hit.Location));
		Ctx.Result->SetArrayField(TEXT("normal"), MTK::VectorToJson(Hit.Normal * 100.0));
		Ctx.Result->SetStringField(TEXT("actor"), Hit.GetActor() ? Hit.GetActor()->GetName() : TEXT(""));
		Ctx.Result->SetStringField(TEXT("component"), Hit.GetComponent() ? Hit.GetComponent()->GetName() : TEXT(""));
	}
	return true;
}
