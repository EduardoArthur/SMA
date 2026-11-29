#include "SnakeModel.h"

#include "Containers/ArrayView.h"

namespace
{
	constexpr int32 StartLength = 3;
	constexpr int32 PointsPerFruit = 10;
	constexpr int32 FruitsPerSpeedStep = 3;
	constexpr float StartSpeed = 7.0f;
	constexpr float SpeedStep = 0.5f;
	constexpr float SpeedCap = 15.0f;

	bool IsCardinal(FIntPoint Direction)
	{
		return (Direction.X == 0 && (Direction.Y == -1 || Direction.Y == 1))
			|| (Direction.Y == 0 && (Direction.X == -1 || Direction.X == 1));
	}
}

FSnakeModel::FSnakeModel()
{
	RandomStream.GenerateNewSeed();
}

FSnakeModel::FSnakeModel(int32 Seed)
	: RandomStream(Seed)
{
}

void FSnakeModel::Reset(FIntPoint InGridSize)
{
	GridSize = InGridSize;
	Direction = GridSize.X >= GridSize.Y ? FIntPoint(1, 0) : FIntPoint(0, -1);
	const FIntPoint Head(GridSize.X / 2, GridSize.Y / 2);
	checkf(IsInBounds(Head) && IsInBounds(Head - Direction * (StartLength - 1)),
		TEXT("The grid must fit the centered starting snake."));

	Body.Reset(StartLength);
	for (int32 Segment = 0; Segment < StartLength; ++Segment)
	{
		Body.Add(Head - Direction * Segment);
	}
	PreviousBody = Body;
	FruitsEaten = 0;
	Score = 0;
	SpawnFruit();
}

FSnakeStepResult FSnakeModel::Step(FIntPoint RequestedTurn)
{
	checkf(!Body.IsEmpty(), TEXT("Reset the model before stepping it."));

	FSnakeStepResult Result;
	const FIntPoint PreviousDirection = Direction;
	if (IsCardinal(RequestedTurn) && RequestedTurn != Direction && RequestedTurn != FIntPoint::ZeroValue - Direction)
	{
		Direction = RequestedTurn;
		Result.bTurned = true;
	}

	const FIntPoint Head = Body[0];
	const FIntPoint NewHead = Head + Direction;
	const bool bGrowing = NewHead == FruitCell;
	if (!IsInBounds(NewHead))
	{
		Result.DeathCause = ESnakeDeathCause::Wall;
		return Result;
	}
	if (IsBlockedByBody(NewHead, bGrowing))
	{
		Result.DeathCause = ESnakeDeathCause::Self;
		return Result;
	}

	if (Result.bTurned && !bGrowing)
	{
		const FIntPoint AvoidedCell = Head + PreviousDirection;
		if (!IsInBounds(AvoidedCell) || IsBlockedByBody(AvoidedCell, false))
		{
			Result.bNearMiss = true;
			Result.NearMissCell = AvoidedCell;
		}
	}

	PreviousBody = Body;
	Body.Insert(NewHead, 0);
	if (!bGrowing)
	{
		Body.Pop(EAllowShrinking::No);
		return Result;
	}

	Result.bAte = true;
	const float PreviousSpeed = GetMovesPerSecond();
	++FruitsEaten;
	Score += PointsPerFruit;
	Result.bSpeedChanged = GetMovesPerSecond() > PreviousSpeed;
	const int32 Length = Body.Num();
	if (Length == 10 || Length == 25 || Length == 50 || Length == 100)
	{
		Result.Milestone = Length;
	}
	Result.bBoardCleared = !SpawnFruit();
	return Result;
}

float FSnakeModel::MovesPerSecondForFruitCount(int32 FruitCount)
{
	const int32 SpeedSteps = FruitCount / FruitsPerSpeedStep;
	return FMath::Min(StartSpeed + SpeedStep * SpeedSteps, SpeedCap);
}

bool FSnakeModel::IsInBounds(FIntPoint Cell) const
{
	return Cell.X >= 0 && Cell.X < GridSize.X && Cell.Y >= 0 && Cell.Y < GridSize.Y;
}

bool FSnakeModel::IsBlockedByBody(FIntPoint Cell, bool bGrowing) const
{
	// On a non-growth step the current tail vacates its cell.
	const int32 BlockingSegments = bGrowing ? Body.Num() : Body.Num() - 1;
	return TConstArrayView<FIntPoint>(Body.GetData(), BlockingSegments).Contains(Cell);
}

bool FSnakeModel::SpawnFruit()
{
	TArray<FIntPoint> FreeCells;
	for (int32 Y = 0; Y < GridSize.Y; ++Y)
	{
		for (int32 X = 0; X < GridSize.X; ++X)
		{
			const FIntPoint Cell(X, Y);
			if (!Body.Contains(Cell))
			{
				FreeCells.Add(Cell);
			}
		}
	}
	if (FreeCells.IsEmpty())
	{
		FruitCell = NoFruit;
		return false;
	}

	FruitCell = FreeCells[RandomStream.RandRange(0, FreeCells.Num() - 1)];
	FruitType = RandomStream.RandRange(0, FruitTypeCount - 1);
	return true;
}
