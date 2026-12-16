#include "MTKUtil.h"
#include "EngineUtils.h"
#include "FGRecipe.h"
#include "FGRecipeManager.h"
#include "Resources/FGBuildDescriptor.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/UObjectIterator.h"

namespace MTK
{
	FVector VectorFromJson(const TSharedPtr<FJsonValue>& Value)
	{
		if (!Value.IsValid())
		{
			return FVector::ZeroVector;
		}
		if (Value->Type == EJson::Array)
		{
			const TArray<TSharedPtr<FJsonValue>>& A = Value->AsArray();
			return FVector(A.Num() > 0 ? A[0]->AsNumber() : 0.0, A.Num() > 1 ? A[1]->AsNumber() : 0.0, A.Num() > 2 ? A[2]->AsNumber() : 0.0) * 100.0;
		}
		if (Value->Type == EJson::Object)
		{
			const TSharedPtr<FJsonObject> O = Value->AsObject();
			return FVector(O->GetNumberField(TEXT("x")), O->GetNumberField(TEXT("y")), O->GetNumberField(TEXT("z"))) * 100.0;
		}
		return FVector::ZeroVector;
	}

	bool ReadVector(const FJsonObject& Args, const FString& Field, FVector& Out)
	{
		const TSharedPtr<FJsonValue> V = Args.TryGetField(Field);
		if (!V.IsValid())
		{
			return false;
		}
		Out = VectorFromJson(V);
		return true;
	}

	TArray<TSharedPtr<FJsonValue>> VectorToJson(const FVector& V)
	{
		return {
			MakeShared<FJsonValueNumber>(FMath::RoundToDouble(V.X) / 100.0),
			MakeShared<FJsonValueNumber>(FMath::RoundToDouble(V.Y) / 100.0),
			MakeShared<FJsonValueNumber>(FMath::RoundToDouble(V.Z) / 100.0)
		};
	}

	AActor* FindActor(UWorld* World, const FString& Id)
	{
		if (!World || Id.IsEmpty())
		{
			return nullptr;
		}
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (IsValid(*It) && It->GetName() == Id)
			{
				return *It;
			}
		}
		return nullptr;
	}

	TSharedRef<FJsonObject> DescribeActor(const AActor* Actor)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("id"), Actor->GetName());
		O->SetStringField(TEXT("class"), Actor->GetClass()->GetName());
		O->SetArrayField(TEXT("at"), VectorToJson(Actor->GetActorLocation()));
		O->SetNumberField(TEXT("yaw"), FMath::RoundToDouble(Actor->GetActorRotation().Yaw * 10.0) / 10.0);
		return O;
	}

	static FString Lower(const FString& S)
	{
		return S.ToLower();
	}

	TSubclassOf<UFGRecipe> FindRecipe(UWorld* World, const FString& Query, TArray<FString>& NearMatches)
	{
		if (Query.StartsWith(TEXT("/")))
		{
			return LoadObject<UClass>(nullptr, *Query);
		}
		const FString Q = Lower(Query);
		TArray<TSubclassOf<UFGRecipe>> Candidates;
		if (AFGRecipeManager* RM = World ? AFGRecipeManager::Get(World) : nullptr)
		{
			RM->GetAllAvailableRecipes(Candidates);
		}
		// Recipes not unlocked in this world are still usable for building through the kit.
		for (TObjectIterator<UClass> It; It; ++It)
		{
			if (It->IsChildOf(UFGRecipe::StaticClass()) && !It->HasAnyClassFlags(CLASS_Abstract | CLASS_NewerVersionExists) && *It != UFGRecipe::StaticClass())
			{
				Candidates.AddUnique(*It);
			}
		}
		// Several packages can hold a class of the same name (mods copy recipes); the game's own wins.
		TSubclassOf<UFGRecipe> Exact;
		TSubclassOf<UFGRecipe> Partial;
		for (const TSubclassOf<UFGRecipe>& R : Candidates)
		{
			if (!R)
			{
				continue;
			}
			const FString RName = Lower(R->GetName());
			bool bExact = RName == Q || RName == Q + TEXT("_c");
			bool bPartial = RName.Contains(Q);
			for (const FItemAmount& P : UFGRecipe::GetProducts(R))
			{
				if (!P.ItemClass)
				{
					continue;
				}
				const FString Display = Lower(UFGItemDescriptor::GetItemName(P.ItemClass).ToString());
				const FString Desc = Lower(P.ItemClass->GetName());
				bExact |= Display == Q || Desc == Q || Desc == Q + TEXT("_c");
				bPartial |= Display.Contains(Q) || Desc.Contains(Q);
			}
			if (bExact && (!Exact || (!Exact->GetPathName().StartsWith(TEXT("/Game/")) && R->GetPathName().StartsWith(TEXT("/Game/")))))
			{
				Exact = R;
			}
			if (bPartial)
			{
				Partial = Partial ? Partial : R;
				if (NearMatches.Num() < 12)
				{
					NearMatches.AddUnique(R->GetPathName());
				}
			}
		}
		if (Exact)
		{
			return Exact;
		}
		return NearMatches.Num() == 1 ? Partial : nullptr;
	}

	UClass* FindClassByName(const FString& NameOrPath, UClass* MustBeChildOf)
	{
		if (NameOrPath.StartsWith(TEXT("/")))
		{
			UClass* C = LoadObject<UClass>(nullptr, *NameOrPath);
			return (C && (!MustBeChildOf || C->IsChildOf(MustBeChildOf))) ? C : nullptr;
		}
		for (TObjectIterator<UClass> It; It; ++It)
		{
			if (It->GetName() == NameOrPath && (!MustBeChildOf || It->IsChildOf(MustBeChildOf)))
			{
				return *It;
			}
		}
		return nullptr;
	}

	FHitResult MakeHit(const FVector& Location, AActor* HitActor, const FVector& Normal)
	{
		FHitResult Hit;
		Hit.Init(Location, Location);
		Hit.bBlockingHit = true;
		Hit.Location = Location;
		Hit.ImpactPoint = Location;
		Hit.Normal = Normal.GetSafeNormal();
		Hit.ImpactNormal = Hit.Normal;
		if (HitActor)
		{
			Hit.HitObjectHandle = FActorInstanceHandle(HitActor);
			Hit.Component = HitActor->GetRootComponent() ? Cast<UPrimitiveComponent>(HitActor->GetRootComponent()) : nullptr;
		}
		return Hit;
	}
}
