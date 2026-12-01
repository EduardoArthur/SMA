#pragma once

#include "GameFramework/GameModeBase.h"
#include "SnakeRun.h"
#include "SnakeGameMode.generated.h"

class FViewport;
class USnakeSaveGame;

enum class ESnakeSetting : uint8
{
	MusicVolume,
	SfxVolume,
	ScreenShake,
};

UCLASS()
class ASnakeGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASnakeGameMode();

	void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	void StartPlay() override;
	void Tick(float DeltaSeconds) override;
	void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	FSnakeRun& GetRun() { return Run; }
	const FSnakeRun& GetRun() const { return Run; }
	const USnakeSaveGame& GetSaveData() const { return *SaveData; }
	void SetMusicVolume(float Value);
	void SetSfxVolume(float Value);
	void SetScreenShake(bool bEnabled);

	DECLARE_EVENT_OneParam(ASnakeGameMode, FSettingsChanged, ESnakeSetting);
	FSettingsChanged& OnSettingsChanged() { return SettingsChanged; }

private:
	void OnViewportResized(FViewport* ResizedViewport, uint32 Unused);
	void OnNewBest(int32 Score);
	void OnSettingsVisibilityChanged(bool bOpen);
	void SaveProgress() const;
	FViewport* FindViewport() const;

	FSnakeRun Run;
	FSettingsChanged SettingsChanged;
	FDelegateHandle ViewportResizedHandle;

	UPROPERTY(Transient)
	TObjectPtr<USnakeSaveGame> SaveData;
};
