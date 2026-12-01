#pragma once

class ASnakeGameMode;

#if UE_BUILD_DEVELOPMENT
namespace SnakeMigrationTests
{
	void HandleStartup(ASnakeGameMode& Mode);
}
#endif
