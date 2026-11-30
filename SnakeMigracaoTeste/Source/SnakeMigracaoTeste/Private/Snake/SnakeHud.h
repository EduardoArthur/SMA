#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "SnakeHud.generated.h"

class FSnakeDesktopController;
class SSnakeScreen;
class UGameViewportClient;

UCLASS()
class ASnakeHud : public AHUD
{
	GENERATED_BODY()

public:
	bool AttachController(const TSharedRef<FSnakeDesktopController>& Controller);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void RemoveScreen();

	TWeakObjectPtr<UGameViewportClient> ScreenViewport;
	TSharedPtr<SSnakeScreen> Screen;
};
