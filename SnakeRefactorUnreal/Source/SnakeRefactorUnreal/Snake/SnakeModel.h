#pragma once

#include "Containers/Array.h"
#include "Math/IntPoint.h"
#include "Math/RandomStream.h"

struct FSnakeRules
{
	inline static const FIntPoint GridLandscape{20, 15};
	inline static const FIntPoint GridPortrait{15, 20};
	static constexpr int32 StartLength = 3;
	static constexpr double StartDelay = 1.0;
	static constexpr double SpeedStart = 7.0;
	static constexpr double SpeedStep = 0.5;
	static constexpr int32 FruitsPerStep = 3;
	static constexpr double SpeedCap = 15.0;
	static constexpr int32 InputBufferSize = 2;
	static constexpr int32 PointsPerFruit = 10;
	static constexpr int32 Milestones[] = {10, 25, 50, 100};
	static constexpr double NearMissCooldown = 1.5;
	static constexpr int32 FruitPanicRange = 3;
	static constexpr double SwipeThreshold = 30.0;
	static constexpr double GameOverInputLock = 0.5;
	static constexpr double DeathFreeze = 0.3;
	static constexpr double DeathSequence = 1.2;
	static constexpr int32 FruitTypeCount = 3;

	static double MovesPerSecond(int32 FruitsEaten);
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
	bool bDied = false;
	ESnakeDeathCause DeathCause = ESnakeDeathCause::None;
	bool bNearMiss = false;
	FIntPoint NearMissCell{0, 0};
	bool bBoardCleared = false;
	int32 Milestone = 0;
	bool bSpeedChanged = false;
};

struct FSnakeModelState
{
	inline static const FIntPoint NoFruit{-1, -1};

	FIntPoint GridSize{0, 0};
	TArray<FIntPoint> Body; // Head first, tail last.
	TArray<FIntPoint> PreviousBody; // Last successful move's starting cells, for interpolation.
	FIntPoint Direction{1, 0};
	FIntPoint Fruit = NoFruit;
	int32 FruitType = 0;
	int32 FruitsEaten = 0;
	int32 Score = 0;
};

class FSnakeModel
{
public:
	FSnakeModel();
	explicit FSnakeModel(int32 Seed);

	void Reset(FIntPoint GridSize);
	FSnakeStepResult Step(FIntPoint Turn = FIntPoint::ZeroValue);
	bool SpawnFruit();
	double GetMovesPerSecond() const;
	const FSnakeModelState& GetState() const { return State; }

	// Fixtures can place fruit on the tail to exercise the growth collision rule.
	void LoadFixture(FSnakeModelState Fixture);

private:
	bool IsInBounds(FIntPoint Cell) const;
	bool IsBlockedByBody(FIntPoint Cell, bool bGrowing) const;

	FSnakeModelState State;
	FRandomStream Random;
};
