#include "MTKCommands.h"
#include "MTKUtil.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "FGRailroadSubsystem.h"
#include "FGRailroadTimeTable.h"
#include "FGRailroadVehicle.h"
#include "FGRailroadVehicleMovementComponent.h"
#include "FGRailroadTrackConnectionComponent.h"
#include "Buildables/FGBuildableRailroadTrack.h"
#include "FGTrain.h"
#include "FGLocomotive.h"
#include "FGTrainStationIdentifier.h"
#include "Buildables/FGBuildableRailroadStation.h"
#include "RailroadNavigation.h"
#include "Buildables/FGBuildableTrainPlatformCargo.h"

namespace
{
	AFGTrainStationIdentifier* FindStation(UWorld* World, const FString& NameOrId)
	{
		TArray<AFGTrainStationIdentifier*> All;
		if (AFGRailroadSubsystem* RS = AFGRailroadSubsystem::Get(World))
		{
			RS->GetAllTrainStations(All);
		}
		for (AFGTrainStationIdentifier* S : All)
		{
			if (S && (S->GetStationName().ToString() == NameOrId || S->GetName() == NameOrId || (S->GetStation() && S->GetStation()->GetName() == NameOrId)))
			{
				return S;
			}
		}
		return nullptr;
	}

	AFGTrain* FindTrain(UWorld* World, const FString& NameOrId)
	{
		for (TActorIterator<AFGTrain> It(World); It; ++It)
		{
			if (IsValid(*It) && (It->GetName() == NameOrId || It->GetTrainName().ToString() == NameOrId))
			{
				return *It;
			}
		}
		// A vehicle id names its train too.
		if (AFGRailroadVehicle* V = Cast<AFGRailroadVehicle>(MTK::FindActor(World, NameOrId)))
		{
			return V->GetTrain();
		}
		return nullptr;
	}
}

MTK_COMMAND(stations, "Lists train stations; {rename:{id_or_name: new name}} renames first.")
{
	const TSharedPtr<FJsonObject>* Rename;
	if (Ctx.Args->TryGetObjectField(TEXT("rename"), Rename))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& R : (*Rename)->Values)
		{
			if (AFGTrainStationIdentifier* S = FindStation(Ctx.World, R.Key))
			{
				S->SetStationName(FText::FromString(R.Value->AsString()));
			}
		}
	}
	TArray<AFGTrainStationIdentifier*> All;
	if (AFGRailroadSubsystem* RS = AFGRailroadSubsystem::Get(Ctx.World))
	{
		RS->GetAllTrainStations(All);
	}
	TArray<TSharedPtr<FJsonValue>> List;
	for (AFGTrainStationIdentifier* S : All)
	{
		if (!S || !S->GetStation())
		{
			continue;
		}
		TSharedRef<FJsonObject> O = MTK::DescribeActor(S->GetStation());
		O->SetStringField(TEXT("name"), S->GetStationName().ToString());
		O->SetStringField(TEXT("identifier"), S->GetName());
		List.Add(MakeShared<FJsonValueObject>(O));
	}
	Ctx.Result->SetArrayField(TEXT("stations"), List);
	return true;
}

MTK_COMMAND(trains, "Lists trains: id, name, vehicles, self-driving, error, docked, speed (m/s), stops.")
{
	TMap<AFGTrain*, TArray<AFGRailroadVehicle*>> Vehicles;
	for (TActorIterator<AFGRailroadVehicle> It(Ctx.World); It; ++It)
	{
		if (IsValid(*It) && It->GetTrain())
		{
			Vehicles.FindOrAdd(It->GetTrain()).Add(*It);
		}
	}
	TArray<TSharedPtr<FJsonValue>> List;
	for (TActorIterator<AFGTrain> It(Ctx.World); It; ++It)
	{
		AFGTrain* T = *It;
		if (!IsValid(T))
		{
			continue;
		}
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("id"), T->GetName());
		O->SetStringField(TEXT("name"), T->GetTrainName().ToString());
		O->SetBoolField(TEXT("selfDriving"), T->IsSelfDrivingEnabled());
		O->SetNumberField(TEXT("error"), static_cast<int32>(T->GetSelfDrivingError()));
		O->SetBoolField(TEXT("docked"), T->IsDocked());
		const AFGRailroadVehicle* First = T->GetFirstVehicle();
		const UFGRailroadVehicleMovementComponent* Move = First ? First->GetRailroadVehicleMovementComponent() : nullptr;
		O->SetNumberField(TEXT("speed"), Move ? FMath::RoundToDouble(Move->GetForwardSpeed()) / 100.0 : 0.0);
		O->SetNumberField(TEXT("graph"), T->GetTrackGraphID());
		TArray<TSharedPtr<FJsonValue>> VList;
		for (AFGRailroadVehicle* V : Vehicles.FindRef(T))
		{
			VList.Add(MakeShared<FJsonValueObject>(MTK::DescribeActor(V)));
		}
		O->SetArrayField(TEXT("vehicles"), VList);
		TArray<TSharedPtr<FJsonValue>> Stops;
		if (AFGRailroadTimeTable* TT = T->GetTimeTable())
		{
			TArray<FTimeTableStop> S;
			TT->GetStops(S);
			for (const FTimeTableStop& Stop : S)
			{
				Stops.Add(MakeShared<FJsonValueString>(Stop.Station ? Stop.Station->GetStationName().ToString() : TEXT("?")));
			}
		}
		O->SetArrayField(TEXT("stops"), Stops);
		List.Add(MakeShared<FJsonValueObject>(O));
	}
	Ctx.Result->SetArrayField(TEXT("trains"), List);
	return true;
}

MTK_COMMAND(train_set, "For {train} (id, name, or a vehicle id) sets {name}, {stops:[station names]}, {master: locomotive id}, {self_driving}.")
{
	AFGTrain* T = FindTrain(Ctx.World, Ctx.Args->GetStringField(TEXT("train")));
	if (!T)
	{
		return Ctx.Fail(TEXT("no such train"));
	}
	FString Name;
	if (Ctx.Args->TryGetStringField(TEXT("name"), Name))
	{
		T->SetTrainName(FText::FromString(Name));
	}
	const TArray<TSharedPtr<FJsonValue>>* StopsJson;
	if (Ctx.Args->TryGetArrayField(TEXT("stops"), StopsJson))
	{
		TArray<FTimeTableStop> Stops;
		for (const TSharedPtr<FJsonValue>& V : *StopsJson)
		{
			AFGTrainStationIdentifier* S = FindStation(Ctx.World, V->AsString());
			if (!S)
			{
				return Ctx.Fail(TEXT("no station ") + V->AsString());
			}
			FTimeTableStop Stop;
			Stop.Station = S;
			Stops.Add(Stop);
		}
		AFGRailroadTimeTable* TT = T->GetTimeTable() ? T->GetTimeTable() : T->NewTimeTable();
		if (!TT || !TT->SetStops(Stops))
		{
			return Ctx.Fail(TEXT("stops not accepted"));
		}
	}
	FString Master;
	if (Ctx.Args->TryGetStringField(TEXT("master"), Master))
	{
		AFGLocomotive* Loco = Cast<AFGLocomotive>(MTK::FindActor(Ctx.World, Master));
		if (!Loco || !T->SetMultipleUnitMaster(Loco, true))
		{
			return Ctx.Fail(TEXT("master not set"));
		}
	}
	bool bSelf;
	if (Ctx.Args->TryGetBoolField(TEXT("self_driving"), bSelf))
	{
		T->SetSelfDrivingEnabled(bSelf);
	}
	Ctx.Result->SetStringField(TEXT("train"), T->GetName());
	return true;
}

MTK_COMMAND(track_ends, "Track ends: {free_only} (default true); optional {near, radius}. Each: track id, end index, position, outward direction, connected count.")
{
	bool bFreeOnly = true;
	Ctx.Args->TryGetBoolField(TEXT("free_only"), bFreeOnly);
	FVector Near;
	const bool bNear = MTK::ReadVector(*Ctx.Args, TEXT("near"), Near);
	double Radius = 100;
	Ctx.Args->TryGetNumberField(TEXT("radius"), Radius);
	TArray<TSharedPtr<FJsonValue>> List;
	for (TActorIterator<AFGBuildableRailroadTrack> It(Ctx.World); It; ++It)
	{
		for (int32 c = 0; c < 2 && IsValid(*It); ++c)
		{
			const UFGRailroadTrackConnectionComponent* Conn = It->GetConnection(c);
			if (!Conn || (bFreeOnly && Conn->GetConnections().Num() > 0))
			{
				continue;
			}
			if (bNear && FVector::Dist(Conn->GetConnectorLocation(), Near) > Radius * 100.0)
			{
				continue;
			}
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("track"), It->GetName());
			O->SetNumberField(TEXT("end"), c);
			O->SetArrayField(TEXT("at"), MTK::VectorToJson(Conn->GetConnectorLocation()));
			O->SetArrayField(TEXT("dir"), MTK::VectorToJson(Conn->GetConnectorNormal() * 100.0));
			O->SetNumberField(TEXT("connected"), Conn->GetConnections().Num());
			O->SetNumberField(TEXT("graph"), It->GetTrackGraphID());
			List.Add(MakeShared<FJsonValueObject>(O));
		}
	}
	Ctx.Result->SetArrayField(TEXT("ends"), List);
	return true;
}

MTK_COMMAND(rail_fix, "Runs the game's fix-up of all track connections (adds missing switches) and rebuilds every track graph.")
{
	AFGRailroadSubsystem* RS = AFGRailroadSubsystem::Get(Ctx.World);
	if (!RS)
	{
		return Ctx.Fail(TEXT("no railroad subsystem"));
	}
	RS->ValidateAndFixupAllRailroadConnections();
	RS->Debug_MarkAllGraphsForFullRebuild();
	return true;
}

namespace
{
	TSharedPtr<FJsonObject> DescribeConnection(UFGRailroadTrackConnectionComponent* C)
	{
		TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
		if (!C)
		{
			return O;
		}
		O->SetStringField(TEXT("track"), C->GetOwner() ? C->GetOwner()->GetName() : TEXT(""));
		O->SetStringField(TEXT("name"), C->GetName());
		O->SetArrayField(TEXT("at"), MTK::VectorToJson(C->GetComponentLocation()));
		O->SetNumberField(TEXT("connections"), C->GetConnections().Num());
		O->SetBoolField(TEXT("station"), C->GetStation() != nullptr);
		return O;
	}
}

MTK_COMMAND(rail_path, "Pathfinding check for {train} to {station}: each vehicle's track position and the game's path result.")
{
	AFGTrain* Train = FindTrain(Ctx.World, Ctx.Args->GetStringField(TEXT("train")));
	AFGTrainStationIdentifier* Station = FindStation(Ctx.World, Ctx.Args->GetStringField(TEXT("station")));
	if (!Train || !Station || !Station->GetStation())
	{
		return Ctx.Fail(TEXT("train or station not found"));
	}
	TArray<TSharedPtr<FJsonValue>> Vehicles;
	TSet<AFGRailroadVehicle*> Seen;
	for (AFGRailroadVehicle* V = Train->GetFirstVehicle(); V && !Seen.Contains(V);)
	{
		Seen.Add(V);
		AFGRailroadVehicle* Next = V->GetCoupledVehicleAt(ERailroadVehicleCoupler::RVC_BACK);
		if (!Next || Seen.Contains(Next))
		{
			Next = V->GetCoupledVehicleAt(ERailroadVehicleCoupler::RVC_FRONT);
		}
		const FRailroadTrackPosition& P = V->GetTrackPosition();
		TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("id"), V->GetName());
		O->SetBoolField(TEXT("reversed"), V->IsOrientationReversed());
		O->SetStringField(TEXT("track"), P.Track.IsValid() ? P.Track->GetName() : TEXT(""));
		O->SetNumberField(TEXT("offset"), P.Offset / 100.f);
		O->SetNumberField(TEXT("forward"), P.Forward);
		O->SetObjectField(TEXT("ahead"), DescribeConnection(P.GetForwardConnection()));
		O->SetObjectField(TEXT("behind"), DescribeConnection(P.GetReverseConnection()));
		Vehicles.Add(MakeShared<FJsonValueObject>(O));
		V = Next;
	}
	Ctx.Result->SetArrayField(TEXT("vehicles"), Vehicles);
	AFGLocomotive* Master = Train->GetMultipleUnitMaster();
	Ctx.Result->SetStringField(TEXT("master"), Master ? Master->GetName() : TEXT(""));
	if (AFGBuildableRailroadTrack* T = Station->GetStation()->GetTrackPosition().Track.Get())
	{
		for (int32 i = 0; i < 2; ++i)
		{
			Ctx.Result->SetObjectField(FString::Printf(TEXT("stationEnd%d"), i), DescribeConnection(T->GetConnection(i)));
		}
	}
	if (Master)
	{
		const FRailroadPathFindingResult R = FRailroadNavigation::FindPathSync(Master, Station->GetStation());
		Ctx.Result->SetNumberField(TEXT("result"), (int32)R.Result);
		Ctx.Result->SetNumberField(TEXT("points"), R.Path.IsValid() ? R.Path->PathPoints.Num() : 0);
	}
	return true;
}

MTK_COMMAND(platform, "Freight or fluid platform {id}: sets {load} (true = load into trains, false = unload); returns its mode.")
{
	AFGBuildableTrainPlatformCargo* P = Cast<AFGBuildableTrainPlatformCargo>(MTK::FindActor(Ctx.World, Ctx.Args->GetStringField(TEXT("id"))));
	if (!P)
	{
		return Ctx.Fail(TEXT("no such freight or fluid platform"));
	}
	bool bLoad;
	if (Ctx.Args->TryGetBoolField(TEXT("load"), bLoad))
	{
		P->SetIsInLoadMode(bLoad);
	}
	Ctx.Result->SetBoolField(TEXT("load"), P->GetIsInLoadMode());
	return true;
}
