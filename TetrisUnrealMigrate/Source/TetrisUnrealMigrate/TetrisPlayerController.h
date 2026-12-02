#pragma once

#include "GameFramework/PlayerController.h"
#include "TetrisMatch.h"
#include "TetrisPlayerController.generated.h"

class STetrisGameView;
class UAudioComponent;
class UEnhancedInputLocalPlayerSubsystem;
class UGameViewportClient;
class UInputMappingContext;
class UTexture2D;

UCLASS()
class ATetrisPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ATetrisPlayerController();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaSeconds) override;
	virtual void FlushPressedKeys() override;
	virtual void ReceivedPlayer() override;

private:
#if UE_BUILD_DEVELOPMENT && !WITH_EDITOR
	friend struct FTetrisValidation;
	bool bValidationFixtureStarted = false;
#endif

	void InitializeGameplay();
	void HandleMatchEvent(ETetrisMatchEvent Event);
	void HandleHorizontal(int32 Direction, bool bPressed);
	void HandleSoftDrop(bool bPressed);
	void HandleRotate();
	void HandleHardDrop();
	void HandleHold();
	void ToggleMatchPause();
	void ConfirmClearFlash();

	FTetrisMatch Match;
	TSharedPtr<STetrisGameView> GameView;
	TWeakObjectPtr<UGameViewportClient> GameplayViewport;
	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> BoundInputSubsystem;

	UPROPERTY()
	TObjectPtr<UInputMappingContext> InputContext;

	UPROPERTY()
	TObjectPtr<UTexture2D> HorizonTexture;

	UPROPERTY()
	TObjectPtr<UAudioComponent> MusicComponent;

	UPROPERTY()
	TObjectPtr<UAudioComponent> ClearCueComponent;
};
