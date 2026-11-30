#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "SnakeAudioPresenter.h"
#include "SnakeDesktopGameMode.generated.h"

class ASnakeHud;
class FSnakeDesktopController;
enum class ESnakeRunState : uint8;

UCLASS()
class ASnakeDesktopGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASnakeDesktopGameMode();
	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend class FSnakeConfiguredSceneTest;
	friend class FSnakePerfectSceneTest;
	friend class FSnakeRestoredSceneTest;
#endif

	void TryAttachDesktop();
	void OnApplicationActivationChanged(bool bIsActive);
	void LogState(ESnakeRunState State);
	void LogScore(int32 Score);

	TSharedPtr<FSnakeDesktopController> Controller;
	TWeakObjectPtr<ASnakeHud> AttachedHud;
	FDelegateHandle ActivationChangedHandle;
	FSnakeAudioPresenter Audio;
};
