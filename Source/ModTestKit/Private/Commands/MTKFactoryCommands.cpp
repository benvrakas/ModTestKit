#include "MTKCommands.h"
#include "MTKUtil.h"
#include "MTKCommandSender.h"
#include "Engine/World.h"
#include "FGBuildableSubsystem.h"
#include "FGFactoryConnectionComponent.h"
#include "FGPipeConnectionComponent.h"
#include "FGInventoryComponent.h"
#include "FGRecipe.h"
#include "Resources/FGItemDescriptor.h"
#include "Resources/FGBuildDescriptor.h"
#include "Buildables/FGBuildableConveyorBelt.h"
#include "Buildables/FGBuildablePipeline.h"
#include "Command/ChatCommandLibrary.h"

namespace
{
	const TCHAR* DirectionName(EFactoryConnectionDirection D)
	{
		switch (D)
		{
		case EFactoryConnectionDirection::FCD_INPUT: return TEXT("input");
		case EFactoryConnectionDirection::FCD_OUTPUT: return TEXT("output");
		case EFactoryConnectionDirection::FCD_ANY: return TEXT("any");
		default: return TEXT("snap only");
		}
	}

	/** "ActorId.ComponentName" to the component. */
	template <class T>
	T* FindConnection(UWorld* World, const FString& Ref)
	{
		FString ActorId, Name;
		if (!Ref.Split(TEXT("."), &ActorId, &Name, ESearchCase::IgnoreCase, ESearchDir::FromEnd))
		{
			return nullptr;
		}
		AActor* Actor = MTK::FindActor(World, ActorId);
		if (!Actor)
		{
			return nullptr;
		}
		TInlineComponentArray<T*> All(Actor);
		for (T* C : All)
		{
			if (C->GetName() == Name)
			{
				return C;
			}
		}
		return nullptr;
	}

	UClass* BuildClassOfRecipe(TSubclassOf<UFGRecipe> Recipe)
	{
		for (const FItemAmount& P : UFGRecipe::GetProducts(Recipe))
		{
			if (P.ItemClass && P.ItemClass->IsChildOf(UFGBuildDescriptor::StaticClass()))
			{
				return UFGBuildDescriptor::GetBuildClass(TSubclassOf<UFGBuildDescriptor>(P.ItemClass));
			}
		}
		return nullptr;
	}

	/** Spawns a spline buildable (belt or pipe) from A to B, leaving A along NA and arriving at B against NB. */
	template <class T>
	T* SpawnSpline(FMTKContext& Ctx, const FString& DefaultRecipe, const FVector& A, const FVector& NA, const FVector& B, const FVector& NB)
	{
		TArray<FString> Near;
		const TSubclassOf<UFGRecipe> Recipe = MTK::FindRecipe(Ctx.World, Ctx.Args->HasField(TEXT("recipe")) ? Ctx.Args->GetStringField(TEXT("recipe")) : DefaultRecipe, Near);
		UClass* Class = Recipe ? BuildClassOfRecipe(Recipe) : nullptr;
		AFGBuildableSubsystem* Sub = AFGBuildableSubsystem::Get(Ctx.World);
		if (!Class || !Class->IsChildOf(T::StaticClass()) || !Sub)
		{
			Ctx.Fail(TEXT("no buildable class for the recipe"));
			return nullptr;
		}
		const double Dist = FVector::Dist(A, B);
		const FTransform Xf(FRotator::ZeroRotator, A);
		T* Built = Cast<T>(Sub->BeginSpawnBuildable(Class, Xf));
		if (!Built)
		{
			Ctx.Fail(TEXT("did not spawn"));
			return nullptr;
		}
		TArray<FSplinePointData>* Data = Built->GetMutableSplinePointData();
		Data->Reset();
		FSplinePointData P0, P1;
		P0.Location = FVector::ZeroVector;
		P0.ArriveTangent = P0.LeaveTangent = NA * Dist;
		P1.Location = B - A;
		P1.ArriveTangent = P1.LeaveTangent = -NB * Dist;
		Data->Add(P0);
		Data->Add(P1);
		Built->SetBuiltWithRecipe(Recipe);
		return Built;
	}
}

MTK_COMMAND(connections, "Belt and pipe connections of {id}: name (use as id.name), kind, direction, position, outward direction, connected to.")
{
	AActor* Actor = MTK::FindActor(Ctx.World, Ctx.Args->GetStringField(TEXT("id")));
	if (!Actor)
	{
		return Ctx.Fail(TEXT("no such actor"));
	}
	TArray<TSharedPtr<FJsonValue>> List;
	TInlineComponentArray<UFGFactoryConnectionComponent*> Belts(Actor);
	for (UFGFactoryConnectionComponent* C : Belts)
	{
		TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("name"), C->GetName());
		O->SetStringField(TEXT("kind"), TEXT("belt"));
		O->SetStringField(TEXT("direction"), DirectionName(C->GetDirection()));
		O->SetArrayField(TEXT("at"), MTK::VectorToJson(C->GetConnectorLocation()));
		O->SetArrayField(TEXT("dir"), MTK::VectorToJson(C->GetConnectorNormal() * 100.0));
		O->SetStringField(TEXT("to"), C->GetConnection() ? C->GetConnection()->GetOwner()->GetName() + TEXT(".") + C->GetConnection()->GetName() : TEXT(""));
		List.Add(MakeShared<FJsonValueObject>(O));
	}
	TInlineComponentArray<UFGPipeConnectionComponent*> Pipes(Actor);
	for (UFGPipeConnectionComponent* C : Pipes)
	{
		TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("name"), C->GetName());
		O->SetStringField(TEXT("kind"), TEXT("pipe"));
		O->SetArrayField(TEXT("at"), MTK::VectorToJson(C->GetConnectorLocation()));
		O->SetArrayField(TEXT("dir"), MTK::VectorToJson(C->GetConnectorNormal() * 100.0));
		O->SetStringField(TEXT("to"), C->GetConnection() ? C->GetConnection()->GetOwner()->GetName() + TEXT(".") + C->GetConnection()->GetName() : TEXT(""));
		List.Add(MakeShared<FJsonValueObject>(O));
	}
	Ctx.Result->SetArrayField(TEXT("connections"), List);
	return true;
}

MTK_COMMAND(belt, "Conveyor belt from output {from} to input {to} (each \"actorId.ConnectionName\", see connections); optional {recipe} (default Mk1).")
{
	UFGFactoryConnectionComponent* From = FindConnection<UFGFactoryConnectionComponent>(Ctx.World, Ctx.Args->GetStringField(TEXT("from")));
	UFGFactoryConnectionComponent* To = FindConnection<UFGFactoryConnectionComponent>(Ctx.World, Ctx.Args->GetStringField(TEXT("to")));
	if (!From || !To)
	{
		return Ctx.Fail(TEXT("from or to connection not found"));
	}
	if (From->IsConnected() || To->IsConnected())
	{
		return Ctx.Fail(TEXT("a connection is already in use"));
	}
	AFGBuildableConveyorBelt* Belt = SpawnSpline<AFGBuildableConveyorBelt>(Ctx, TEXT("Recipe_ConveyorBeltMk1_C"),
		From->GetConnectorLocation(), From->GetConnectorNormal(), To->GetConnectorLocation(), To->GetConnectorNormal());
	if (!Belt)
	{
		return false;
	}
	Belt->FinishSpawning(Belt->GetActorTransform());
	// Links made before spawning finishes are lost; link now, then re-add the belt so its tick group sees them.
	Belt->GetConnection0()->SetConnection(From);
	Belt->GetConnection1()->SetConnection(To);
	if (AFGBuildableSubsystem* Sub = AFGBuildableSubsystem::Get(Ctx.World))
	{
		Sub->RemoveConveyor(Belt);
		Sub->AddConveyor(Belt);
	}
	Ctx.Result->SetObjectField(TEXT("built"), MTK::DescribeActor(Belt));
	Ctx.Result->SetNumberField(TEXT("length"), Belt->GetLength() / 100.0);
	return true;
}

MTK_COMMAND(pipe, "Untested: pipeline from pipe connection {from} to {to} (\"actorId.ConnectionName\"); optional {recipe} (default Mk1).")
{
	UFGPipeConnectionComponent* From = FindConnection<UFGPipeConnectionComponent>(Ctx.World, Ctx.Args->GetStringField(TEXT("from")));
	UFGPipeConnectionComponent* To = FindConnection<UFGPipeConnectionComponent>(Ctx.World, Ctx.Args->GetStringField(TEXT("to")));
	if (!From || !To)
	{
		return Ctx.Fail(TEXT("from or to connection not found"));
	}
	AFGBuildablePipeline* Pipe = SpawnSpline<AFGBuildablePipeline>(Ctx, TEXT("Recipe_Pipeline_C"),
		From->GetConnectorLocation(), From->GetConnectorNormal(), To->GetConnectorLocation(), To->GetConnectorNormal());
	if (!Pipe)
	{
		return false;
	}
	Pipe->FinishSpawning(Pipe->GetActorTransform());
	Pipe->GetPipeConnection0()->SetConnection(From);
	Pipe->GetPipeConnection1()->SetConnection(To);
	Ctx.Result->SetObjectField(TEXT("built"), MTK::DescribeActor(Pipe));
	return true;
}

MTK_COMMAND(inv, "Inventories of {id}: lists contents; {add:[[item, count], ...]} adds items, {clear} empties first; {inventory} picks one by name.")
{
	AActor* Actor = MTK::FindActor(Ctx.World, Ctx.Args->GetStringField(TEXT("id")));
	if (!Actor)
	{
		return Ctx.Fail(TEXT("no such actor"));
	}
	FString Only;
	Ctx.Args->TryGetStringField(TEXT("inventory"), Only);
	bool bClear = false;
	Ctx.Args->TryGetBoolField(TEXT("clear"), bClear);
	const TArray<TSharedPtr<FJsonValue>>* Add = nullptr;
	Ctx.Args->TryGetArrayField(TEXT("add"), Add);
	TArray<TSharedPtr<FJsonValue>> Out;
	TInlineComponentArray<UFGInventoryComponent*> Found(Actor);
	TArray<UFGInventoryComponent*> Inventories;
	for (UFGInventoryComponent* Inv : Found)
	{
		if (Only.IsEmpty() || Inv->GetName() == Only)
		{
			Inventories.Add(Inv);
		}
	}
	// Items go to the biggest inventory first (a storage box before its power-shard slots), overflow to the next.
	Inventories.Sort([](const UFGInventoryComponent& A, const UFGInventoryComponent& B) { return A.GetSizeLinear() > B.GetSizeLinear(); });
	if (bClear)
	{
		for (UFGInventoryComponent* Inv : Inventories)
		{
			Inv->Empty();
		}
	}
	int32 NotAdded = 0;
	for (int32 i = 0; Add && i < Add->Num(); ++i)
	{
		const TArray<TSharedPtr<FJsonValue>>& Pair = (*Add)[i]->AsArray();
		UClass* Item = Pair.Num() == 2 ? MTK::FindClassByName(Pair[0]->AsString(), UFGItemDescriptor::StaticClass()) : nullptr;
		if (!Item)
		{
			return Ctx.Fail(TEXT("unknown item ") + (Pair.Num() ? Pair[0]->AsString() : FString()));
		}
		int32 Left = (int32)Pair[1]->AsNumber();
		for (UFGInventoryComponent* Inv : Inventories)
		{
			Left -= Left > 0 ? Inv->AddStack(FInventoryStack(Left, Item), true) : 0;
		}
		NotAdded += Left;
	}
	Ctx.Result->SetNumberField(TEXT("notAdded"), NotAdded);
	for (UFGInventoryComponent* Inv : Inventories)
	{
		TMap<FString, int32> Counts;
		TArray<FInventoryStack> Stacks;
		Inv->GetInventoryStacks(Stacks);
		for (const FInventoryStack& S : Stacks)
		{
			if (S.HasItems())
			{
				Counts.FindOrAdd(S.Item.GetItemClass()->GetName()) += S.NumItems;
			}
		}
		TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("name"), Inv->GetName());
		O->SetNumberField(TEXT("slots"), Inv->GetSizeLinear());
		TSharedPtr<FJsonObject> Items = MakeShared<FJsonObject>();
		for (const TPair<FString, int32>& C : Counts)
		{
			Items->SetNumberField(C.Key, C.Value);
		}
		O->SetObjectField(TEXT("items"), Items);
		Out.Add(MakeShared<FJsonValueObject>(O));
	}
	Ctx.Result->SetArrayField(TEXT("inventories"), Out);
	return true;
}

MTK_COMMAND(chat, "Runs chat command {text} (e.g. \"/st monitor\") as the server console; returns its replies.")
{
	AChatCommandSubsystem* Chat = AChatCommandSubsystem::Get(Ctx.World);
	if (!Chat)
	{
		return Ctx.Fail(TEXT("no chat command subsystem"));
	}
	FString Text = Ctx.Args->GetStringField(TEXT("text"));
	Text.RemoveFromStart(TEXT("/"));
	UMTKCommandSender* Sender = NewObject<UMTKCommandSender>(Chat);
	const EExecutionStatus Status = Chat->RunChatCommand(Text, Sender);
	TArray<TSharedPtr<FJsonValue>> Replies;
	for (const FString& R : Sender->Replies)
	{
		Replies.Add(MakeShared<FJsonValueString>(R));
	}
	Ctx.Result->SetArrayField(TEXT("replies"), Replies);
	Ctx.Result->SetNumberField(TEXT("status"), (int32)Status);
	return true;
}
