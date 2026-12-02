#pragma once

#include "GameFramework/SaveGame.h"
#include "TetrisHighScoreSave.generated.h"

UCLASS()
class UTetrisHighScoreSave : public USaveGame
{
	GENERATED_BODY()

public:
	static int64 Load(const FString& SlotName, int32 LocalUserIndex);
	static bool Store(const FString& SlotName, int32 LocalUserIndex, int64 NewHighScore);

private:
	UPROPERTY(SaveGame)
	int64 HighScore = 0;
};
