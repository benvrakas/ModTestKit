#include "MTKCommands.h"
#include "MTKUtil.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Containers/Ticker.h"
#include "FGBuildableSubsystem.h"
#include "FGPipeSubsystem.h"
#include "FGInventoryComponent.h"
#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableTrainPlatform.h"
#include "Buildables/FGBuildableTrainPlatformCargo.h"
#include "Resources/FGItemDescriptor.h"

namespace
{
	/** While frozen the buildable subsystem's factory tick is off and the kit ticks only these buildings. */
	bool GFrozen = false;
	TArray<UClass*> GExempt;
	TArray<TWeakObjectPtr<AFGBuildable>> GTicked;
	FTSTicker::FDelegateHandle GFreezeTicker;
	TWeakObjectPtr<UWorld> GFreezeWorld;
	double GFreezeLastTime = -1;
	double GFreezeListedAt = -1;

	bool IsExempt(const AFGBuildable* B)
	{
		for (UClass* C : GExempt)
		{
			if (B->IsA(C))
			{
				return true;
			}
		}
		return false;
	}

	FTickFunction* SubsystemFactoryTick(AFGBuildableSubsystem* Sub)
	{
		const FStructProperty* Prop = FindFProperty<FStructProperty>(AFGBuildableSubsystem::StaticClass(), TEXT("mFactoryTickFunction"));
		return Prop ? Prop->ContainerPtrToValuePtr<FTickFunction>(Sub) : nullptr;
	}

	void ListExempt(UWorld* World)
	{
		GTicked.Reset();
		for (TActorIterator<AFGBuildable> It(World); It; ++It)
		{
			if (IsExempt(*It))
			{
				GTicked.Add(*It);
			}
		}
	}

	bool TickExempt(float)
	{
		UWorld* World = GFreezeWorld.Get();
		if (!World || !GFrozen)
		{
			GFreezeTicker.Reset();
			return false;
		}
		const double Now = World->GetTimeSeconds();
		const double Dt = GFreezeLastTime < 0 ? 0 : Now - GFreezeLastTime;
		GFreezeLastTime = Now;
		// Platforms built after freezing join within 10 s.
		if (Now - GFreezeListedAt > 10.0)
		{
			GFreezeListedAt = Now;
			ListExempt(World);
		}
		if (Dt <= 0)
		{
			return true;
		}
		for (const TWeakObjectPtr<AFGBuildable>& B : GTicked)
		{
			if (B.IsValid())
			{
				B->TickFactory(Dt, LEVELTICK_All);
			}
		}
		return true;
	}

	/** A platform being filled or emptied at a rate on game time. */
	struct FFlow
	{
		TWeakObjectPtr<AFGBuildable> Target;
		TSubclassOf<UFGItemDescriptor> Item;  // drain: null = any item
		double PerSecond = 0;                 // items (fluids: inventory units) per second
		bool bFill = true;
		double Owed = 0;
		int64 Moved = 0;
	};
	TArray<FFlow> GFlows;
	FTSTicker::FDelegateHandle GFlowTicker;
	TWeakObjectPtr<UWorld> GFlowWorld;
	double GFlowLastTime = -1;

	UFGInventoryComponent* InventoryOf(AFGBuildable* B)
	{
		if (AFGBuildableTrainPlatformCargo* P = Cast<AFGBuildableTrainPlatformCargo>(B))
		{
			return P->GetInventory();
		}
		TInlineComponentArray<UFGInventoryComponent*> All(B);
		UFGInventoryComponent* Best = nullptr;
		for (UFGInventoryComponent* I : All)
		{
			Best = !Best || I->GetSizeLinear() > Best->GetSizeLinear() ? I : Best;
		}
		return Best;
	}

	void StepFlow(FFlow& F, double Dt)
	{
		AFGBuildable* B = F.Target.Get();
		UFGInventoryComponent* Inv = B ? InventoryOf(B) : nullptr;
		if (!Inv)
		{
			return;
		}
		F.Owed += F.PerSecond * Dt;
		const int32 Want = (int32)F.Owed;
		if (Want <= 0)
		{
			return;
		}
		int32 Done = 0;
		if (F.bFill)
		{
			Done = Inv->AddStack(FInventoryStack(Want, F.Item), true);
		}
		else
		{
			TArray<FInventoryStack> Stacks;
			Inv->GetInventoryStacks(Stacks);
			for (const FInventoryStack& S : Stacks)
			{
				if (Done >= Want || !S.HasItems() || (F.Item && S.Item.GetItemClass() != F.Item))
				{
					continue;
				}
				const int32 Take = FMath::Min(Want - Done, Inv->GetNumItems(S.Item.GetItemClass()));
				Inv->Remove(S.Item.GetItemClass(), Take);
				Done += Take;
			}
		}
		F.Moved += Done;
		// What can't move now (platform full or empty, e.g. while a train transfers) is not owed later.
		F.Owed = Done < Want ? 0 : F.Owed - Want;
	}

	bool TickFlows(float)
	{
		UWorld* World = GFlowWorld.Get();
		if (!World)
		{
			GFlows.Reset();
			GFlowTicker.Reset();
			GFlowLastTime = -1;
			return false;
		}
		const double Now = World->GetTimeSeconds();
		const double Dt = GFlowLastTime < 0 ? 0 : Now - GFlowLastTime;
		GFlowLastTime = Now;
		for (FFlow& F : GFlows)
		{
			StepFlow(F, Dt);
		}
		return true;
	}

	TSharedPtr<FJsonObject> DescribeFlow(const FFlow& F)
	{
		TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("id"), F.Target.IsValid() ? F.Target->GetName() : TEXT("(gone)"));
		O->SetStringField(TEXT("mode"), F.bFill ? TEXT("fill") : TEXT("drain"));
		O->SetStringField(TEXT("item"), F.Item ? F.Item->GetName() : TEXT("any"));
		O->SetNumberField(TEXT("perMinute"), F.PerSecond * 60.0);
		O->SetNumberField(TEXT("moved"), (double)F.Moved);
		return O;
	}
}

MTK_COMMAND(freeze, "{on}: stops the factory tick of every building (machines, belts, extractors, generators, storage) and pipe flow; {except:[class names]} keeps those ticking (default: train stations and platforms). No args: state.")
{
	AFGBuildableSubsystem* Sub = AFGBuildableSubsystem::Get(Ctx.World);
	FTickFunction* FactoryTick = Sub ? SubsystemFactoryTick(Sub) : nullptr;
	if (!FactoryTick)
	{
		return Ctx.Fail(TEXT("buildable subsystem factory tick not found"));
	}
	bool bOn;
	if (Ctx.Args->TryGetBoolField(TEXT("on"), bOn))
	{
		GExempt.Reset();
		const TArray<TSharedPtr<FJsonValue>>* Except;
		if (Ctx.Args->TryGetArrayField(TEXT("except"), Except))
		{
			for (const TSharedPtr<FJsonValue>& V : *Except)
			{
				UClass* C = MTK::FindClassByName(V->AsString(), AFGBuildable::StaticClass());
				if (!C)
				{
					return Ctx.Fail(TEXT("unknown buildable class ") + V->AsString());
				}
				GExempt.Add(C);
			}
		}
		else
		{
			GExempt.Add(AFGBuildableTrainPlatform::StaticClass());
		}
		GFrozen = bOn;
		FactoryTick->SetTickFunctionEnable(!bOn);
		if (AFGPipeSubsystem* Pipes = AFGPipeSubsystem::Get(Ctx.World))
		{
			Pipes->SetActorTickEnabled(!bOn);
		}
		GTicked.Reset();
		if (bOn)
		{
			ListExempt(Ctx.World);
			GFreezeWorld = Ctx.World;
			GFreezeLastTime = -1;
			GFreezeListedAt = Ctx.World->GetTimeSeconds();
			if (!GFreezeTicker.IsValid())
			{
				GFreezeTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&TickExempt), 0.0f);
			}
		}
	}
	int32 Total = 0;
	for (TActorIterator<AFGBuildable> It(Ctx.World); It; ++It)
	{
		++Total;
	}
	Ctx.Result->SetBoolField(TEXT("on"), GFrozen);
	Ctx.Result->SetBoolField(TEXT("factoryTickEnabled"), FactoryTick->IsTickFunctionEnabled());
	Ctx.Result->SetNumberField(TEXT("buildings"), Total);
	Ctx.Result->SetNumberField(TEXT("tickedByKit"), GTicked.Num());
	TArray<TSharedPtr<FJsonValue>> Names;
	for (UClass* C : GExempt)
	{
		Names.Add(MakeShared<FJsonValueString>(C->GetName()));
	}
	Ctx.Result->SetArrayField(TEXT("except"), Names);
	return true;
}

MTK_COMMAND(flow, "Fills or drains {id} (a platform or any building's biggest inventory) on game time: {fill: item} or {drain: item | \"any\"}, {per_minute} (fluids in m3). {stop} ends flows on id; no args lists flows.")
{
	FString Id;
	if (Ctx.Args->TryGetStringField(TEXT("id"), Id))
	{
		AFGBuildable* B = Cast<AFGBuildable>(MTK::FindActor(Ctx.World, Id));
		if (!B || !InventoryOf(B))
		{
			return Ctx.Fail(TEXT("no building with an inventory: ") + Id);
		}
		bool bStop = false;
		Ctx.Args->TryGetBoolField(TEXT("stop"), bStop);
		if (bStop)
		{
			GFlows.RemoveAll([B](const FFlow& F) { return F.Target.Get() == B; });
		}
		else
		{
			FFlow F;
			F.Target = B;
			FString ItemName;
			F.bFill = Ctx.Args->TryGetStringField(TEXT("fill"), ItemName);
			if (!F.bFill && !Ctx.Args->TryGetStringField(TEXT("drain"), ItemName))
			{
				return Ctx.Fail(TEXT("need fill or drain"));
			}
			if (!(ItemName == TEXT("any") && !F.bFill))
			{
				F.Item = MTK::FindClassByName(ItemName, UFGItemDescriptor::StaticClass());
				if (!F.Item)
				{
					return Ctx.Fail(TEXT("unknown item ") + ItemName);
				}
			}
			double PerMinute = 0;
			Ctx.Args->TryGetNumberField(TEXT("per_minute"), PerMinute);
			const EResourceForm Form = F.Item ? UFGItemDescriptor::GetForm(F.Item) : EResourceForm::RF_SOLID;
			const double Units = Form == EResourceForm::RF_LIQUID || Form == EResourceForm::RF_GAS ? 1000.0 : 1.0;
			F.PerSecond = PerMinute * Units / 60.0;
			GFlows.Add(F);
			if (!GFlowTicker.IsValid() || GFlowWorld.Get() != Ctx.World)
			{
				if (GFlowTicker.IsValid())
				{
					FTSTicker::GetCoreTicker().RemoveTicker(GFlowTicker);
				}
				GFlowWorld = Ctx.World;
				GFlowLastTime = -1;
				GFlowTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&TickFlows), 1.0f);
			}
		}
	}
	TArray<TSharedPtr<FJsonValue>> List;
	for (const FFlow& F : GFlows)
	{
		List.Add(MakeShared<FJsonValueObject>(DescribeFlow(F)));
	}
	Ctx.Result->SetArrayField(TEXT("flows"), List);
	return true;
}
