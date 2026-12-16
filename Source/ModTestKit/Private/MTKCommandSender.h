#pragma once

#include "CoreMinimal.h"
#include "Command/CommandSender.h"
#include "MTKCommandSender.generated.h"

/** Runs chat commands for the kit and keeps their replies. */
UCLASS()
class UMTKCommandSender : public UCommandSender
{
	GENERATED_BODY()
public:
	virtual FString GetSenderName() const override { return TEXT("ModTestKit"); }
	virtual bool IsPlayerSender() const override { return false; }
	virtual class AFGPlayerController* GetPlayer() const override { return nullptr; }
	virtual void SendChatMessage(const FString& Message, const FLinearColor PrefixColor) override { Replies.Add(Message); }

	TArray<FString> Replies;
};
