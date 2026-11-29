#include "SnakeGameMode.h"

#include "SnakePlayerController.h"

ASnakeGameMode::ASnakeGameMode()
{
	PlayerControllerClass = ASnakePlayerController::StaticClass();
	DefaultPawnClass = nullptr;
}
