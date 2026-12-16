#pragma once

#include "CoreMinimal.h"
#include "MTKCommands.h"
#include "Engine/HitResult.h"

class AActor;
class UFGRecipe;

namespace MTK
{
	/** Reads [x, y, z] metres (or {x, y, z}) from Args[Field] into Unreal units. */
	bool ReadVector(const FJsonObject& Args, const FString& Field, FVector& Out);
	FVector VectorFromJson(const TSharedPtr<FJsonValue>& Value);
	TArray<TSharedPtr<FJsonValue>> VectorToJson(const FVector& V);

	/** Finds an actor by the id other commands return (its object name). */
	AActor* FindActor(UWorld* World, const FString& Id);
	TSharedRef<FJsonObject> DescribeActor(const AActor* Actor);

	/** Finds a recipe by class name or product name, exact first, then partial. */
	TSubclassOf<UFGRecipe> FindRecipe(UWorld* World, const FString& Query, TArray<FString>& NearMatches);
	/** Finds a loaded class by name (e.g. "Build_TrainStation_C") or loads it by path. */
	UClass* FindClassByName(const FString& NameOrPath, UClass* MustBeChildOf = nullptr);

	FHitResult MakeHit(const FVector& Location, AActor* HitActor, const FVector& Normal = FVector::UpVector);
}
