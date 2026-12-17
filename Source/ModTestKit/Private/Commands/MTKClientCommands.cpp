#include "MTKCommands.h"
#include "MTKUtil.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/WidgetPath.h"
#include "InputCoreTypes.h"
#include "Components/TextBlock.h"
#include "UObject/UObjectIterator.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Character.h"
#include "FGHUD.h"
#include "UI/FGGameUI.h"
#include "UI/FGInteractWidget.h"
#include "FGSaveSystem.h"
#include "FGPlayerController.h"
#include "Player/SMLRemoteCallObject.h"

namespace
{
	APlayerController* LocalController(UWorld* World)
	{
		APlayerController* PC = World->GetFirstPlayerController();
		return PC && PC->IsLocalController() ? PC : nullptr;
	}

	/** The interact widget class an actor declares (mInteractWidgetClass or mInteractWidgetSoftClass). */
	UClass* InteractWidgetClassOf(AActor* Actor)
	{
		for (TFieldIterator<FProperty> It(Actor->GetClass()); It; ++It)
		{
			if (!It->GetName().Contains(TEXT("InteractWidget")))
			{
				continue;
			}
			if (const FSoftClassProperty* Soft = CastField<FSoftClassProperty>(*It))
			{
				if (UClass* C = Cast<UClass>(Soft->GetPropertyValue_InContainer(Actor).LoadSynchronous()))
				{
					return C;
				}
			}
			else if (const FClassProperty* Hard = CastField<FClassProperty>(*It))
			{
				if (UClass* C = Cast<UClass>(Hard->GetObjectPropertyValue_InContainer(Actor)))
				{
					return C;
				}
			}
		}
		return nullptr;
	}

	/** The widget holding W: its panel, or across a user widget's tree, that user widget. */
	UWidget* ParentOf(UWidget* W)
	{
		if (UWidget* Panel = W->GetParent())
		{
			return Panel;
		}
		UWidgetTree* Tree = Cast<UWidgetTree>(W->GetOuter());
		return Tree ? Cast<UWidget>(Tree->GetOuter()) : nullptr;
	}

	FString ScreenshotDir()
	{
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("ModTestKit") / TEXT("Screenshots"));
	}
}

MTK_COMMAND(view, "Client: moves the local player to {at} (m), flying, looking at {look_at} or along {yaw, pitch}.")
{
	APlayerController* PC = LocalController(Ctx.World);
	ACharacter* Pawn = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	if (!Pawn)
	{
		return Ctx.Fail(TEXT("no local player"));
	}
	FVector At = Pawn->GetActorLocation();
	MTK::ReadVector(*Ctx.Args, TEXT("at"), At);
	FRotator Rot = PC->GetControlRotation();
	FVector LookAt;
	if (MTK::ReadVector(*Ctx.Args, TEXT("look_at"), LookAt))
	{
		Rot = (LookAt - At).Rotation();
	}
	else
	{
		double Yaw = Rot.Yaw, Pitch = Rot.Pitch;
		Ctx.Args->TryGetNumberField(TEXT("yaw"), Yaw);
		Ctx.Args->TryGetNumberField(TEXT("pitch"), Pitch);
		Rot = FRotator(Pitch, Yaw, 0.0);
	}
	if (UCharacterMovementComponent* Move = Pawn->GetCharacterMovement())
	{
		Move->SetMovementMode(MOVE_Flying);
		Move->StopMovementImmediately();
	}
	Pawn->TeleportTo(At, FRotator(0.0, Rot.Yaw, 0.0), false, true);
	PC->SetControlRotation(Rot);
	Ctx.Result->SetArrayField(TEXT("at"), MTK::VectorToJson(Pawn->GetActorLocation()));
	Ctx.Result->SetNumberField(TEXT("yaw"), Rot.Yaw);
	Ctx.Result->SetNumberField(TEXT("pitch"), Rot.Pitch);
	return true;
}

MTK_COMMAND(ui_open, "Client: opens the menu of {id} as a player's interact would ({widget}: another widget class name or path).")
{
	APlayerController* PC = LocalController(Ctx.World);
	AFGHUD* HUD = PC ? Cast<AFGHUD>(PC->GetHUD()) : nullptr;
	if (!HUD)
	{
		return Ctx.Fail(TEXT("no local player HUD"));
	}
	AActor* Actor = MTK::FindActor(Ctx.World, Ctx.Args->GetStringField(TEXT("id")));
	if (!Actor)
	{
		return Ctx.Fail(TEXT("no such actor"));
	}
	FString WidgetName;
	UClass* Widget = Ctx.Args->TryGetStringField(TEXT("widget"), WidgetName)
		? MTK::FindClassByName(WidgetName, UFGInteractWidget::StaticClass())
		: InteractWidgetClassOf(Actor);
	if (!Widget)
	{
		return Ctx.Fail(TEXT("no interact widget class"));
	}
	HUD->OpenInteractUI(Widget, Actor);
	Ctx.Result->SetStringField(TEXT("widget"), Widget->GetPathName());
	return true;
}

MTK_COMMAND(ui_chat, "Client: sends chat command {text} (e.g. \"/at monitor\") as the local player, as typing it would.")
{
	AFGPlayerController* PC = Cast<AFGPlayerController>(LocalController(Ctx.World));
	USMLRemoteCallObject* RCO = PC ? PC->GetRemoteCallObjectOfClass<USMLRemoteCallObject>() : nullptr;
	if (!RCO)
	{
		return Ctx.Fail(TEXT("no local player with SML's remote call object"));
	}
	FString Text = Ctx.Args->GetStringField(TEXT("text"));
	Text.RemoveFromStart(TEXT("/"));
	RCO->HandleChatCommand(Text);
	return true;
}

MTK_COMMAND(ui_close, "Client: closes every open menu.")
{
	APlayerController* PC = LocalController(Ctx.World);
	AFGHUD* HUD = PC ? Cast<AFGHUD>(PC->GetHUD()) : nullptr;
	if (!HUD || !HUD->GetGameUI())
	{
		return Ctx.Fail(TEXT("no local player HUD"));
	}
	HUD->GetGameUI()->PopAllWidgets();
	return true;
}

MTK_COMMAND(ui_click, "Client: clicks the shown label {text} (a menu tab, say) with the mouse, as a player would.")
{
	const FString Text = Ctx.Args->GetStringField(TEXT("text"));
	FSlateApplication& App = FSlateApplication::Get();
	bool bLabel = false;
	for (TObjectIterator<UTextBlock> It; It; ++It)
	{
		UTextBlock* Label = *It;
		if (!IsValid(Label) || Label->GetWorld() != Ctx.World || !Label->GetCachedWidget().IsValid() || !Label->IsVisible()
			|| !Label->GetText().ToString().TrimStartAndEnd().Equals(Text, ESearchCase::IgnoreCase))
		{
			continue;
		}
		bLabel = true;
		const FVector2D At = Label->GetCachedGeometry().GetAbsolutePositionAtCoordinates(FVector2D(0.5f, 0.5f));
		const FWidgetPath Path = App.LocateWindowUnderMouse(At, App.GetInteractiveTopLevelWindows(), true);
		// The label counts as shown when what lies under its centre is the label or one of the widgets holding it.
		TArray<TSharedPtr<FJsonValue>> Chain;
		bool bShown = false;
		for (UWidget* W = Label; W && !bShown; W = ParentOf(W))
		{
			Chain.Add(MakeShared<FJsonValueString>(W->GetClass()->GetName() + TEXT(" ") + W->GetName()));
			const TSharedPtr<SWidget> Slate = W->GetCachedWidget();
			bShown = Slate.IsValid() && Path.IsValid() && Path.ContainsWidget(Slate.Get());
		}
		if (!bShown)
		{
			continue;
		}
		// A button clicks on release only while hovered, so the pointer moves onto it first.
		App.ProcessMouseMoveEvent(FPointerEvent(0, FSlateApplication::CursorPointerIndex, At, At, TSet<FKey>(), EKeys::Invalid,
			0.f, FModifierKeysState()));
		const TSet<FKey> Pressed({EKeys::LeftMouseButton});
		App.ProcessMouseButtonDownEvent(nullptr, FPointerEvent(0, FSlateApplication::CursorPointerIndex, At, At, Pressed,
			EKeys::LeftMouseButton, 0.f, FModifierKeysState()));
		App.ProcessMouseButtonUpEvent(FPointerEvent(0, FSlateApplication::CursorPointerIndex, At, At, TSet<FKey>(),
			EKeys::LeftMouseButton, 0.f, FModifierKeysState()));
		Ctx.Result->SetArrayField(TEXT("chain"), Chain);
		TArray<TSharedPtr<FJsonValue>> AtJson;
		AtJson.Add(MakeShared<FJsonValueNumber>(At.X));
		AtJson.Add(MakeShared<FJsonValueNumber>(At.Y));
		Ctx.Result->SetArrayField(TEXT("at"), AtJson);
		return true;
	}
	return Ctx.Fail(bLabel ? TEXT("labels with that text exist but none is shown on top") : TEXT("no shown label with that text"));
}

MTK_COMMAND(ui_list,"Client: user widgets on screen (class, name); {filter} on the class name.")
{
	FString Filter;
	Ctx.Args->TryGetStringField(TEXT("filter"), Filter);
	TArray<TSharedPtr<FJsonValue>> List;
	for (TObjectIterator<UUserWidget> It; It; ++It)
	{
		UUserWidget* W = *It;
		if (!IsValid(W) || W->GetWorld() != Ctx.World || !W->IsVisible() || !W->GetCachedWidget().IsValid())
		{
			continue;
		}
		const FString Class = W->GetClass()->GetName();
		if (!Filter.IsEmpty() && !Class.Contains(Filter))
		{
			continue;
		}
		TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("class"), Class);
		O->SetStringField(TEXT("name"), W->GetName());
		O->SetBoolField(TEXT("inViewport"), W->IsInViewport());
		List.Add(MakeShared<FJsonValueObject>(O));
	}
	Ctx.Result->SetArrayField(TEXT("widgets"), List);
	return true;
}

MTK_COMMAND(screenshot, "Client: saves the next frame as Saved/ModTestKit/Screenshots/{name}.png; {ui} (default true) includes menus and HUD.")
{
	if (!LocalController(Ctx.World))
	{
		return Ctx.Fail(TEXT("no local player"));
	}
	FString Name = TEXT("shot");
	Ctx.Args->TryGetStringField(TEXT("name"), Name);
	bool bUI = true;
	Ctx.Args->TryGetBoolField(TEXT("ui"), bUI);
	const FString Path = ScreenshotDir() / Name + TEXT(".png");
	FScreenshotRequest::RequestScreenshot(Path, bUI, false);
	Ctx.Result->SetStringField(TEXT("path"), Path);
	return true;
}

MTK_COMMAND(load_save, "Loads save {name} (file name without .sav, from this game's save folders) as a player would from the menu.")
{
	UFGSaveSystem* Saves = UFGSaveSystem::Get(Ctx.World);
	if (!Saves)
	{
		return Ctx.Fail(TEXT("no save system"));
	}
	FSaveHeader Header;
	if (!Saves->LoadSaveGameHeaderSync(Ctx.Args->GetStringField(TEXT("name")), Header))
	{
		return Ctx.Fail(TEXT("no such save"));
	}
	FLoadSaveFileParameters Params;
	Params.bEnableAdvancedGameSettings = true;
	Saves->LoadSaveFile(Header, Params, Ctx.World->GetFirstPlayerController());
	Ctx.Result->SetStringField(TEXT("session"), Header.SessionName);
	return true;
}
