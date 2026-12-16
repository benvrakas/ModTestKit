#include "MTKCommands.h"
#include "MTKUtil.h"
#include "Hologram/FGRailroadVehicleHologram.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "FGBuildableSubsystem.h"
#include "FGConstructDisqualifier.h"
#include "FGRailroadTrackConnectionComponent.h"
#include "FGRecipe.h"
#include "FGRailroadSubsystem.h"
#include "FGLocomotive.h"
#include "FGTrain.h"
#include "Buildables/FGBuildableRailroadSwitchControl.h"
#include "Buildables/FGBuildableRailroadTrack.h"
#include "Components/SplineComponent.h"
#include "Hologram/FGHologram.h"
#include "Resources/FGBuildDescriptor.h"

namespace
{
	/** Reaches the vehicle hologram's track direction (+1/-1), which ScrollRotate leaves alone without a player. */
	struct FVehicleHologramAccess : AFGRailroadVehicleHologram
	{
		static int32& TrackDirection(AFGRailroadVehicleHologram* H)
		{
			return H->*(&FVehicleHologramAccess::mScrollTrackDirection);
		}
	};

	constexpr double JoinRadius = 50.0;

	/** Names of the checks blocking H; bHardOnly skips soft warnings and the first-frames "initializing" flag. */
	FString Disqualifiers(AFGHologram* H, bool bHardOnly)
	{
		TArray<TSubclassOf<UFGConstructDisqualifier>> List;
		H->GetConstructDisqualifiers(List);
		FString Out;
		for (const TSubclassOf<UFGConstructDisqualifier>& D : List)
		{
			if (!D || (bHardOnly && (UFGConstructDisqualifier::GetIsSoftDisqualifier(D) || D->GetName().Contains(TEXT("Initializing")))))
			{
				continue;
			}
			Out += (Out.IsEmpty() ? TEXT("") : TEXT(", ")) + D->GetName();
		}
		return Out;
	}

	/** Lets a fresh hologram finish its first-frame set-up, then constructs it. bForce builds despite failed checks. */
	AActor* ConstructHologram(AFGHologram* H, bool bForce, TArray<AActor*>& OutChildren, FString& OutWhy)
	{
		if (!H->HasActorBegunPlay())
		{
			H->DispatchBeginPlay();
		}
		for (int32 i = 0; i < 30 && !H->CanConstruct(); ++i)
		{
			H->Tick(0.05f);
		}
		if (!H->CanConstruct())
		{
			OutWhy = Disqualifiers(H, true);
			if (!OutWhy.IsEmpty() && !bForce)
			{
				H->Destroy();
				return nullptr;
			}
			H->ResetConstructDisqualifiers();
		}
		// The authority builds directly; GetNewNetConstructionID needs a local player, which a dedicated server lacks.
		AActor* Built = H->Construct(OutChildren, FNetConstructionID());
		H->Destroy();
		return Built;
	}

	TSubclassOf<UFGRecipe> RecipeArg(FMTKContext& Ctx)
	{
		TArray<FString> Near;
		TSubclassOf<UFGRecipe> Recipe = MTK::FindRecipe(Ctx.World, Ctx.Args->GetStringField(TEXT("recipe")), Near);
		if (!Recipe)
		{
			Ctx.Fail(TEXT("no recipe matched; near: ") + FString::Join(Near, TEXT(", ")));
		}
		return Recipe;
	}

	UClass* BuildClassOf(TSubclassOf<UFGRecipe> Recipe)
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

	void AddBuilt(FMTKContext& Ctx, AActor* Built, const TArray<AActor*>& Children)
	{
		Ctx.Result->SetObjectField(TEXT("built"), MTK::DescribeActor(Built));
		TArray<TSharedPtr<FJsonValue>> Kids;
		for (AActor* C : Children)
		{
			if (IsValid(C))
			{
				Kids.Add(MakeShared<FJsonValueObject>(MTK::DescribeActor(C)));
			}
		}
		Ctx.Result->SetArrayField(TEXT("children"), Kids);
	}

	AFGBuildableRailroadTrack* NearestTrack(UWorld* World, const FVector& Point, FVector& OutOnTrack)
	{
		AFGBuildableRailroadTrack* Best = nullptr;
		double BestDist = 1e20;
		for (TActorIterator<AFGBuildableRailroadTrack> It(World); It; ++It)
		{
			if (!IsValid(*It) || !It->GetSplineComponent())
			{
				continue;
			}
			const FVector P = It->GetSplineComponent()->FindLocationClosestToWorldLocation(Point, ESplineCoordinateSpace::World);
			const double D = FVector::DistSquared(P, Point);
			if (D < BestDist)
			{
				BestDist = D;
				Best = *It;
				OutOnTrack = P;
			}
		}
		return Best;
	}

	/** Gives every turnout among Connections a switch lever, as the game does when a player builds it. */
	/** The switch lever class the track hologram places at turnouts (its mDefaultSwitchControlRecipe). */
	UClass* SwitchLeverClass(TSubclassOf<UFGRecipe> TrackRecipe)
	{
		for (const FItemAmount& P : UFGRecipe::GetProducts(TrackRecipe))
		{
			if (!P.ItemClass || !P.ItemClass->IsChildOf(UFGBuildDescriptor::StaticClass()))
			{
				continue;
			}
			UClass* HoloClass = UFGBuildDescriptor::GetHologramClass(TSubclassOf<UFGBuildDescriptor>(P.ItemClass));
			const FClassProperty* Prop = HoloClass ? FindFProperty<FClassProperty>(HoloClass, TEXT("mDefaultSwitchControlRecipe")) : nullptr;
			UClass* LeverRecipe = Prop ? Cast<UClass>(Prop->GetObjectPropertyValue_InContainer(HoloClass->GetDefaultObject())) : nullptr;
			if (LeverRecipe)
			{
				return BuildClassOf(LeverRecipe);
			}
		}
		return nullptr;
	}

	void AddSwitchControls(UWorld* World, const TArray<UFGRailroadTrackConnectionComponent*>& Connections, UClass* LeverClass, TArray<AActor*>& OutSpawned)
	{
		AFGBuildableSubsystem* Sub = AFGBuildableSubsystem::Get(World);
		for (UFGRailroadTrackConnectionComponent* Conn : Connections)
		{
			if (!Conn || Conn->GetConnections().Num() < 2 || Conn->GetSwitchControl() || !Sub)
			{
				continue;
			}
			UClass* Cls = LeverClass;
			if (!Cls)
			{
				UE_LOG(LogModTestKit, Warning, TEXT("Switch lever class not loaded; turnout at %s has no lever"), *Conn->GetConnectorLocation().ToString());
				continue;
			}
			const FVector Side = FVector::CrossProduct(Conn->GetConnectorNormal(), FVector::UpVector).GetSafeNormal();
			const FTransform T(Conn->GetConnectorNormal().Rotation(), Conn->GetConnectorLocation() + Side * 300.0 - Conn->GetConnectorNormal() * 200.0);
			AFGBuildable* B = Sub->BeginSpawnBuildable(Cls, T);
			if (AFGBuildableRailroadSwitchControl* SC = Cast<AFGBuildableRailroadSwitchControl>(B))
			{
				SC->AddControlledConnection(Conn);
				SC->FinishSpawning(T);
				OutSpawned.Add(SC);
			}
		}
	}
}

MTK_COMMAND(build, "Builds {recipe} at {at:[x,y,z]} (m) facing {yaw}; {trace} aims down onto the floor below at; {snap_to: id, snap_at:[x,y,z]} snaps it to another buildable; {force} ignores failed placement checks.")
{
	const TSubclassOf<UFGRecipe> Recipe = RecipeArg(Ctx);
	if (!Recipe)
	{
		return false;
	}
	FVector At;
	if (!MTK::ReadVector(*Ctx.Args, TEXT("at"), At))
	{
		return Ctx.Fail(TEXT("need at"));
	}
	double Yaw = 0;
	Ctx.Args->TryGetNumberField(TEXT("yaw"), Yaw);
	bool bForce = false;
	Ctx.Args->TryGetBoolField(TEXT("force"), bForce);
	AActor* SnapTo = MTK::FindActor(Ctx.World, Ctx.Args->GetStringField(TEXT("snap_to")));
	FVector SnapAt = At;
	MTK::ReadVector(*Ctx.Args, TEXT("snap_at"), SnapAt);

	// {trace}: aim straight down from 2 m above {at} like a player's build gun, so the floor (foundation, ground) is hit.
	bool bTrace = false;
	Ctx.Args->TryGetBoolField(TEXT("trace"), bTrace);
	FHitResult Hit = MTK::MakeHit(SnapTo ? SnapAt : At, SnapTo);
	if (bTrace)
	{
		FCollisionQueryParams Params(TEXT("MTKBuildTrace"), true);
		if (!Ctx.World->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 200), At - FVector(0, 0, 5000), ECC_Visibility, Params))
		{
			return Ctx.Fail(TEXT("trace hit nothing below at"));
		}
	}
	AFGHologram* H = AFGHologram::SpawnHologramFromRecipe(Recipe, Ctx.World->GetWorldSettings(), Hit.Location, nullptr);
	if (!H)
	{
		return Ctx.Fail(TEXT("hologram did not spawn"));
	}
	if (!H->HasActorBegunPlay())
	{
		H->DispatchBeginPlay();
	}
	H->SetActorRotation(FRotator(0.0, Yaw, 0.0));
	if (!SnapTo)
	{
		// Buildings with integrated parts (station track) build those from the scroll rotation, not the actor's.
		H->SetScrollRotateValue(FMath::RoundToInt(FRotator::NormalizeAxis(Yaw)));
	}
	H->UpdateHologramPlacement(Hit);
	if (!SnapTo)
	{
		// Rotation: the hologram turns by scroll steps; set the wanted yaw on top of where the hit put it.
		H->SetActorRotation(FRotator(0.0, Yaw, 0.0));
		if (!bTrace)
		{
			H->SetActorLocation(At);
		}
	}
	TArray<AActor*> Children;
	FString Why;
	AActor* Built = ConstructHologram(H, bForce, Children, Why);
	if (!Built)
	{
		return Ctx.Fail(TEXT("placement rejected: ") + Why);
	}
	AddBuilt(Ctx, Built, Children);
	if (!Why.IsEmpty())
	{
		Ctx.Result->SetStringField(TEXT("forcedPast"), Why);
	}
	return true;
}

MTK_COMMAND(track, "Builds one track piece through {points:[[x,y,z],...]} (m), optional {tangents}; ends within 0.5 m of other track ends join them (turnouts get a lever).")
{
	const TArray<TSharedPtr<FJsonValue>>* PointsJson;
	if (!Ctx.Args->TryGetArrayField(TEXT("points"), PointsJson) || PointsJson->Num() < 2)
	{
		return Ctx.Fail(TEXT("need at least 2 points"));
	}
	TArray<FVector> Points;
	for (const TSharedPtr<FJsonValue>& V : *PointsJson)
	{
		Points.Add(MTK::VectorFromJson(V));
	}
	const int32 N = Points.Num();
	TArray<FVector> Tangents;
	const TArray<TSharedPtr<FJsonValue>>* TangentsJson;
	if (Ctx.Args->TryGetArrayField(TEXT("tangents"), TangentsJson) && TangentsJson->Num() == N)
	{
		for (const TSharedPtr<FJsonValue>& V : *TangentsJson)
		{
			Tangents.Add(MTK::VectorFromJson(V));
		}
	}
	else
	{
		for (int32 i = 0; i < N; ++i)
		{
			Tangents.Add(i == 0 ? Points[1] - Points[0] : i == N - 1 ? Points[N - 1] - Points[N - 2] : (Points[i + 1] - Points[i - 1]) * 0.5);
		}
	}

	// Ends meeting existing track continue its direction, so joins are smooth.
	TArray<UFGRailroadTrackConnectionComponent*> Existing;
	for (TActorIterator<AFGBuildableRailroadTrack> It(Ctx.World); It; ++It)
	{
		for (int32 c = 0; c < 2; ++c)
		{
			if (IsValid(*It) && It->GetConnection(c))
			{
				Existing.Add(It->GetConnection(c));
			}
		}
	}
	auto NearEnd = [&Existing](const FVector& P)
	{
		TArray<UFGRailroadTrackConnectionComponent*> Out;
		for (UFGRailroadTrackConnectionComponent* C : Existing)
		{
			if (FVector::Dist(C->GetConnectorLocation(), P) < JoinRadius)
			{
				Out.Add(C);
			}
		}
		return Out;
	};
	const TArray<UFGRailroadTrackConnectionComponent*> AtStart = NearEnd(Points[0]);
	const TArray<UFGRailroadTrackConnectionComponent*> AtEnd = NearEnd(Points[N - 1]);
	bool bKeepTangents = false;
	Ctx.Args->TryGetBoolField(TEXT("keep_tangents"), bKeepTangents);
	if (!bKeepTangents && AtStart.Num() > 0)
	{
		Points[0] = AtStart[0]->GetConnectorLocation();
		Tangents[0] = AtStart[0]->GetConnectorNormal() * Tangents[0].Size();
	}
	if (!bKeepTangents && AtEnd.Num() > 0)
	{
		Points[N - 1] = AtEnd[0]->GetConnectorLocation();
		Tangents[N - 1] = -AtEnd[0]->GetConnectorNormal() * Tangents[N - 1].Size();
	}

	TArray<FString> Near;
	const TSubclassOf<UFGRecipe> Recipe = MTK::FindRecipe(Ctx.World, Ctx.Args->HasField(TEXT("recipe")) ? Ctx.Args->GetStringField(TEXT("recipe")) : TEXT("/Game/FactoryGame/Recipes/Buildings/Recipe_RailroadTrack.Recipe_RailroadTrack_C"), Near);
	UClass* TrackClass = Recipe ? BuildClassOf(Recipe) : nullptr;
	AFGBuildableSubsystem* Sub = AFGBuildableSubsystem::Get(Ctx.World);
	if (!TrackClass || !TrackClass->IsChildOf(AFGBuildableRailroadTrack::StaticClass()) || !Sub)
	{
		return Ctx.Fail(FString::Printf(TEXT("no track class: recipe %s, class %s"), Recipe ? *Recipe->GetPathName() : TEXT("none"), TrackClass ? *TrackClass->GetPathName() : TEXT("none")));
	}

	const FTransform T(FRotator::ZeroRotator, Points[0]);
	AFGBuildableRailroadTrack* Track = Cast<AFGBuildableRailroadTrack>(Sub->BeginSpawnBuildable(TrackClass, T));
	if (!Track)
	{
		return Ctx.Fail(TEXT("track did not spawn"));
	}
	TArray<FSplinePointData>* Data = Track->GetMutableSplinePointData();
	Data->Reset();
	for (int32 i = 0; i < N; ++i)
	{
		FSplinePointData P;
		P.Location = Points[i] - Points[0];
		P.ArriveTangent = Tangents[i];
		P.LeaveTangent = Tangents[i];
		Data->Add(P);
	}
	Track->SetBuiltWithRecipe(Recipe);
	Track->FinishSpawning(T);

	TArray<UFGRailroadTrackConnectionComponent*> Touched;
	for (int32 c = 0; c < 2; ++c)
	{
		UFGRailroadTrackConnectionComponent* Mine = Track->GetConnection(c);
		if (!Mine)
		{
			continue;
		}
		for (UFGRailroadTrackConnectionComponent* Other : (c == 0 ? AtStart : AtEnd))
		{
			Mine->AddConnection(Other);
			Touched.Add(Other);
		}
		Touched.Add(Mine);
	}
	TArray<AActor*> Levers;
	AddSwitchControls(Ctx.World, Touched, SwitchLeverClass(Recipe), Levers);
	// Joins made after spawning don't reach the path graph by themselves.
	if (AtStart.Num() + AtEnd.Num() > 0)
	{
		if (AFGRailroadSubsystem* RS = AFGRailroadSubsystem::Get(Ctx.World))
		{
			RS->Debug_MarkAllGraphsForFullRebuild();
		}
	}

	AddBuilt(Ctx, Track, Levers);
	Ctx.Result->SetNumberField(TEXT("length"), Track->GetLength() / 100.0);
	Ctx.Result->SetNumberField(TEXT("joinedStart"), AtStart.Num());
	Ctx.Result->SetNumberField(TEXT("joinedEnd"), AtEnd.Num());
	Ctx.Result->SetNumberField(TEXT("graph"), Track->GetTrackGraphID());
	return true;
}

MTK_COMMAND(vehicle, "Places rail vehicle {recipe} (e.g. Recipe_Locomotive, Recipe_FreightWagon) on the track nearest {at}, facing {yaw} (or {reverse}: flipped from the default); {force}.")
{
	const TSubclassOf<UFGRecipe> Recipe = RecipeArg(Ctx);
	if (!Recipe)
	{
		return false;
	}
	FVector At;
	if (!MTK::ReadVector(*Ctx.Args, TEXT("at"), At))
	{
		return Ctx.Fail(TEXT("need at"));
	}
	FVector OnTrack;
	AFGBuildableRailroadTrack* Track = NearestTrack(Ctx.World, At, OnTrack);
	if (!Track)
	{
		return Ctx.Fail(TEXT("no track"));
	}
	AFGHologram* H = AFGHologram::SpawnHologramFromRecipe(Recipe, Ctx.World->GetWorldSettings(), OnTrack, nullptr);
	if (!H)
	{
		return Ctx.Fail(TEXT("hologram did not spawn"));
	}
	// The vehicle faces {yaw} as closely as the track allows; flip with ScrollRotate until it does.
	double Yaw = 0;
	const bool bYaw = Ctx.Args->TryGetNumberField(TEXT("yaw"), Yaw);
	bool bReverse = false;
	Ctx.Args->TryGetBoolField(TEXT("reverse"), bReverse);
	const FHitResult Hit = MTK::MakeHit(OnTrack, Track);
	H->SetActorRotation(FRotator(0.0, Yaw, 0.0));
	H->UpdateHologramPlacement(Hit);
	const FVector Want = FRotator(0.0, Yaw, 0.0).Vector();
	const bool bFacing = FVector::DotProduct(H->GetActorForwardVector(), Want) > 0.0;
	AFGRailroadVehicleHologram* VH = Cast<AFGRailroadVehicleHologram>(H);
	if (VH && (bYaw ? !bFacing : bReverse))
	{
		const FVector Before = H->GetActorForwardVector();
		int32& Dir = FVehicleHologramAccess::TrackDirection(VH);
		Ctx.Result->SetNumberField(TEXT("trackDirection"), Dir);
		Dir = Dir < 0 ? 1 : -1;
		H->UpdateHologramPlacement(Hit);
		if (FVector::DotProduct(H->GetActorForwardVector(), Before) > 0.0)
		{
			// Placement kept the old facing: turn the hologram itself; the vehicle spawns from its transform.
			H->SetActorRotation(H->GetActorRotation() + FRotator(0.0, 180.0, 0.0));
			Ctx.Result->SetBoolField(TEXT("turnedHologram"), true);
		}
	}
	Ctx.Result->SetNumberField(TEXT("placedYaw"), H->GetActorRotation().Yaw);
	bool bForce = false;
	Ctx.Args->TryGetBoolField(TEXT("force"), bForce);
	TArray<AActor*> Children;
	FString Why;
	AActor* Built = ConstructHologram(H, bForce, Children, Why);
	if (!Built)
	{
		return Ctx.Fail(TEXT("placement rejected: ") + Why);
	}
	// A player's first locomotive drives the train; self-driving needs that master.
	if (AFGLocomotive* Loco = Cast<AFGLocomotive>(Built))
	{
		AFGTrain* Train = Loco->GetTrain();
		if (Train && !Train->GetMultipleUnitMaster())
		{
			Train->SetMultipleUnitMaster(Loco, false);
		}
	}
	AddBuilt(Ctx, Built, Children);
	if (const AFGRailroadVehicle* V = Cast<AFGRailroadVehicle>(Built))
	{
		Ctx.Result->SetStringField(TEXT("train"), V->GetTrain() ? V->GetTrain()->GetName() : TEXT(""));
	}
	return true;
}

MTK_COMMAND(track_holo, "Builds track the way a player does: from {from:[x,y,z]} (snaps to a track end there) to {to:[x,y,z]} (snaps if one is there); the game routes the curve. {force}.")
{
	FVector From, To;
	if (!MTK::ReadVector(*Ctx.Args, TEXT("from"), From) || !MTK::ReadVector(*Ctx.Args, TEXT("to"), To))
	{
		return Ctx.Fail(TEXT("need from and to"));
	}
	TArray<FString> Near;
	const TSubclassOf<UFGRecipe> Recipe = MTK::FindRecipe(Ctx.World, TEXT("/Game/FactoryGame/Recipes/Buildings/Recipe_RailroadTrack.Recipe_RailroadTrack_C"), Near);
	if (!Recipe)
	{
		return Ctx.Fail(TEXT("track recipe not found"));
	}
	auto TrackAt = [&Ctx](const FVector& P) -> AActor*
	{
		for (TActorIterator<AFGBuildableRailroadTrack> It(Ctx.World); It; ++It)
		{
			for (int32 c = 0; c < 2 && IsValid(*It); ++c)
			{
				if (It->GetConnection(c) && FVector::Dist(It->GetConnection(c)->GetConnectorLocation(), P) < JoinRadius)
				{
					return *It;
				}
			}
		}
		return nullptr;
	};
	AFGHologram* H = AFGHologram::SpawnHologramFromRecipe(Recipe, Ctx.World->GetWorldSettings(), From, nullptr);
	if (!H)
	{
		return Ctx.Fail(TEXT("hologram did not spawn"));
	}
	if (!H->HasActorBegunPlay())
	{
		H->DispatchBeginPlay();
	}
	const FHitResult HitFrom = MTK::MakeHit(From, TrackAt(From));
	const FHitResult HitTo = MTK::MakeHit(To, TrackAt(To));
	H->UpdateHologramPlacement(HitFrom);
	H->Tick(0.05f);
	H->DoMultiStepPlacement(false);
	bool bDone = false;
	for (int32 i = 0; i < 40 && !bDone; ++i)
	{
		H->UpdateHologramPlacement(HitTo);
		H->Tick(0.05f);
		bDone = H->DoMultiStepPlacement(false);
	}
	if (!bDone)
	{
		const FString Why = Disqualifiers(H, false);
		H->Destroy();
		return Ctx.Fail(TEXT("placement did not finish: ") + Why);
	}
	bool bForce = false;
	Ctx.Args->TryGetBoolField(TEXT("force"), bForce);
	TArray<AActor*> Children;
	FString Why;
	AActor* Built = ConstructHologram(H, bForce, Children, Why);
	if (!Built)
	{
		return Ctx.Fail(TEXT("placement rejected: ") + Why);
	}
	AddBuilt(Ctx, Built, Children);
	if (const AFGBuildableRailroadTrack* T = Cast<AFGBuildableRailroadTrack>(Built))
	{
		Ctx.Result->SetNumberField(TEXT("length"), T->GetLength() / 100.0);
		Ctx.Result->SetNumberField(TEXT("graph"), T->GetTrackGraphID());
	}
	return true;
}
