#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "SnakeSaveGame.generated.h"

USTRUCT()
struct FSnakeSaveSettings
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	int32 BestScore = 0;

	UPROPERTY(SaveGame)
	float MusicVolume = 0.8f;

	UPROPERTY(SaveGame)
	float SfxVolume = 0.8f;

	UPROPERTY(SaveGame)
	bool bScreenShake = true;
};

UCLASS()
class USnakeSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	static FSnakeSaveSettings LoadSettings(const FString& SlotName);
	static bool SaveSettings(const FString& SlotName, const FSnakeSaveSettings& Settings);

private:
	UPROPERTY(SaveGame)
	FSnakeSaveSettings SavedSettings;
};
