#pragma once

#include "Containers/Array.h"
#include "Math/IntPoint.h"
#include "Math/RandomStream.h"

enum class ESnakeDeathCause : uint8
{
	None,
	Wall,
	Self
};

struct FSnakeStepResult
{
	ESnakeDeathCause DeathCause = ESnakeDeathCause::None;
	FIntPoint NearMissCell = FIntPoint::ZeroValue;
	int32 Milestone = 0;
	bool bTurned = false;
	bool bAte = false;
	bool bNearMiss = false;
	bool bBoardCleared = false;
	bool bSpeedChanged = false;

	bool DidDie() const { return DeathCause != ESnakeDeathCause::None; }
};

class FSnakeModel
{
public:
	inline static const FIntPoint LandscapeGrid{20, 15};
	inline static const FIntPoint PortraitGrid{15, 20};
	inline static const FIntPoint NoFruit{-1, -1};
	static constexpr int32 FruitTypeCount = 3;

	FSnakeModel();
	explicit FSnakeModel(int32 Seed);

	// The grid must fit the centered starting snake. Reset before stepping.
	void Reset(FIntPoint InGridSize);
	FSnakeStepResult Step(FIntPoint RequestedTurn = FIntPoint::ZeroValue);

	FIntPoint GetGridSize() const { return GridSize; }
	const TArray<FIntPoint>& GetBody() const { return Body; }
	const TArray<FIntPoint>& GetPreviousBody() const { return PreviousBody; }
	FIntPoint GetDirection() const { return Direction; }
	FIntPoint GetFruitCell() const { return FruitCell; }
	int32 GetFruitType() const { return FruitType; }
	int32 GetFruitsEaten() const { return FruitsEaten; }
	int32 GetScore() const { return Score; }
	float GetMovesPerSecond() const { return MovesPerSecondForFruitCount(FruitsEaten); }
	static float MovesPerSecondForFruitCount(int32 FruitCount);

private:
	friend struct FSnakeRulesTestAccess;

	bool IsInBounds(FIntPoint Cell) const;
	bool IsBlockedByBody(FIntPoint Cell, bool bGrowing) const;
	bool SpawnFruit();

	FRandomStream RandomStream;
	TArray<FIntPoint> Body;
	TArray<FIntPoint> PreviousBody;
	FIntPoint GridSize = FIntPoint::ZeroValue;
	FIntPoint Direction{1, 0};
	FIntPoint FruitCell = NoFruit;
	int32 FruitType = 0;
	int32 FruitsEaten = 0;
	int32 Score = 0;
};
