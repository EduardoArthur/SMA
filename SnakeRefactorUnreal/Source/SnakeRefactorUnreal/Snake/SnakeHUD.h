#pragma once

#include "GameFramework/HUD.h"
#include "SnakeHUD.generated.h"

class SSnakeBoard;
class SWidget;

UCLASS()
class ASnakeHUD : public AHUD
{
	GENERATED_BODY()

public:
	const SSnakeBoard* GetBoardWidget() const { return Board.Get(); }

protected:
	void BeginPlay() override;
	void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TSharedPtr<SWidget> ViewportWidget;
	TSharedPtr<SSnakeBoard> Board;
};
