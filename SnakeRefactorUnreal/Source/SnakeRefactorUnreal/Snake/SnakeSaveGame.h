#pragma once

#include "GameFramework/SaveGame.h"
#include "SnakeSaveGame.generated.h"

UCLASS()
class USnakeSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	inline static constexpr TCHAR SlotName[] = TEXT("Snake");
	static constexpr int32 UserIndex = 0;
	static constexpr float VolumeStep = 0.05f;

	UPROPERTY(SaveGame)
	int32 BestScore = 0;

	UPROPERTY(SaveGame)
	float MusicVolume = 0.8f;

	UPROPERTY(SaveGame)
	float SfxVolume = 0.8f;

	UPROPERTY(SaveGame)
	bool bScreenShake = true;
};
