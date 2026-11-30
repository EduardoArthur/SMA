#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include "Misc/Optional.h"

struct FSnakeConfig
{
	FIntPoint LandscapeGrid{20, 15};
	FIntPoint PortraitGrid{15, 20};
	int32 StartLength = 3;
	int32 PointsPerFruit = 10;
	int32 FruitsPerSpeedStep = 3;
	float StartMovesPerSecond = 7.0f;
	float SpeedStep = 0.5f;
	float MaxMovesPerSecond = 15.0f;
	TArray<int32> Milestones{10, 25, 50, 100};

	int32 InputBufferSize = 2;
	int32 FruitPanicRange = 3;
	float StartDelay = 1.0f;
	float NearMissCooldown = 1.5f;
	float DeathFreeze = 0.3f;
	float DeathSequence = 1.2f;
	float GameOverInputLock = 0.5f;

	[[nodiscard]] float MovesPerSecond(int32 FruitsEaten) const;
};

enum class ESnakeDeathCause : uint8
{
	None,
	Wall,
	Self,
};

struct FSnakeStepResult
{
	bool bTurned = false;
	bool bAte = false;
	ESnakeDeathCause DeathCause = ESnakeDeathCause::None;
	bool bNearMiss = false;
	FIntPoint NearMissCell{0, 0};
	bool bBoardCleared = false;
	int32 Milestone = 0;
	bool bSpeedChanged = false;

	[[nodiscard]] bool Died() const { return DeathCause != ESnakeDeathCause::None; }
};

struct FSnakeSimulationState
{
	FIntPoint GridSize{0, 0};
	TArray<FIntPoint> Body; // Head first, tail last.
	TArray<FIntPoint> PreviousBody;
	FIntPoint Direction{1, 0};
	FIntPoint Fruit = FIntPoint::NoneValue;
	int32 FruitType = 0; // Apple, cherry, or grapes.
	int32 FruitsEaten = 0;
	int32 Score = 0;
};

class FSnakeSimulation
{
public:
	explicit FSnakeSimulation(FSnakeConfig InConfig = {}, TOptional<int32> Seed = {});

	void Reset(FIntPoint GridSize);
	// Turn is a cardinal direction or ZeroValue for no input.
	FSnakeStepResult Step(FIntPoint Turn = FIntPoint::ZeroValue);
	bool SpawnFruit();

	[[nodiscard]] const FSnakeConfig& GetConfig() const { return Config; }
	[[nodiscard]] const FSnakeSimulationState& GetState() const { return State; }
	[[nodiscard]] float MovesPerSecond() const { return Config.MovesPerSecond(State.FruitsEaten); }

	// Loads explicit cells for deterministic scenarios, including a 3x1 Perfect run.
	void SetFixture(FSnakeSimulationState InState);

private:
	[[nodiscard]] bool IsInBounds(FIntPoint Cell) const;
	[[nodiscard]] bool IsBlockedByBody(FIntPoint Cell, bool bGrowing) const;

	FSnakeConfig Config;
	FSnakeSimulationState State;
	FRandomStream Random;
};
