#include "TetrisGameMode.h"

#include "TetrisPlayerController.h"

ATetrisGameMode::ATetrisGameMode()
{
	PlayerControllerClass = ATetrisPlayerController::StaticClass();
	// All interaction and drawing take place in the local controller's viewport.
	DefaultPawnClass = nullptr;
	SpectatorClass = nullptr;
	bStartPlayersAsSpectators = true;
}
