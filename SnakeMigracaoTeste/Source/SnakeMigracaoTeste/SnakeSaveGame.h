#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "SnakeSaveGame.generated.h"

UCLASS()
class USnakeSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	static USnakeSaveGame* LoadOrCreate(const FString& SlotName);
	bool SaveToSlot(const FString& SlotName);

	int32 GetBestScore() const { return BestScore; }
	float GetMusicVolume() const { return MusicVolume; }
	float GetSfxVolume() const { return SfxVolume; }
	bool IsScreenShakeEnabled() const { return bScreenShakeEnabled; }

	bool RecordBestScore(int32 Score);
	void SetMusicVolume(float Volume);
	void SetSfxVolume(float Volume);
	void SetScreenShakeEnabled(bool bEnabled) { bScreenShakeEnabled = bEnabled; }

private:
	UPROPERTY()
	int32 BestScore = 0;

	UPROPERTY()
	float MusicVolume = 0.8f;

	UPROPERTY()
	float SfxVolume = 0.8f;

	UPROPERTY()
	bool bScreenShakeEnabled = true;
};
