#pragma once

#include "GameFramework/PlayerController.h"
#include "SnakeRunController.h"
#include "SnakePlayerController.generated.h"

class USnakeSaveGame;
class USnakeAudioDirector;
class SSnakeGameWidget;
class UGameViewportClient;

UCLASS()
class ASnakePlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	FSnakeRunController& GetRunController() { return RunController; }
	const FSnakeRunController& GetRunController() const { return RunController; }
	USnakeSaveGame* GetSaveData() const { return SaveData; }
	void SetMusicVolume(float Volume);
	void SetSfxVolume(float Volume);

	virtual bool InputKey(const FInputKeyEventArgs& Params) override;
	virtual void PlayerTick(float DeltaSeconds) override;

protected:
	virtual void ReceivedPlayer() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandleNewBest(int32 Score);
	void HandleSettingsVisibilityChanged(bool bOpen);
	void PersistSave();

	FSnakeRunController RunController;

	UPROPERTY(Transient)
	TObjectPtr<USnakeSaveGame> SaveData;

	UPROPERTY(Transient)
	TObjectPtr<USnakeAudioDirector> AudioDirector;

	TWeakObjectPtr<UGameViewportClient> PresentationViewport;
	TSharedPtr<SSnakeGameWidget> Presentation;
	bool bViewportWasForeground = false;
};
