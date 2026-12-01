#include "SnakeModel.h"

#include "Algo/Find.h"
#include "Math/UnrealMathUtility.h"

double FSnakeRules::MovesPerSecond(int32 FruitsEaten)
{
	const double Steps = FMath::FloorToDouble(static_cast<double>(FruitsEaten) / FruitsPerStep);
	return FMath::Min(SpeedStart + SpeedStep * Steps, SpeedCap);
}

FSnakeModel::FSnakeModel()
{
	Random.GenerateNewSeed();
}

FSnakeModel::FSnakeModel(int32 Seed)
	: Random(Seed)
{
}

void FSnakeModel::Reset(FIntPoint GridSize)
{
	State.GridSize = GridSize;
	State.Direction = GridSize.X >= GridSize.Y ? FIntPoint(1, 0) : FIntPoint(0, -1);
	State.Body.Reset(FSnakeRules::StartLength);
	const FIntPoint Head = GridSize / 2;
	for (int32 Segment = 0; Segment < FSnakeRules::StartLength; ++Segment)
	{
		State.Body.Add(Head - State.Direction * Segment);
	}
	State.PreviousBody = State.Body;
	State.FruitsEaten = 0;
	State.Score = 0;
	SpawnFruit();
}

FSnakeStepResult FSnakeModel::Step(FIntPoint Turn)
{
	FSnakeStepResult Result;
	const FIntPoint PreviousDirection = State.Direction;
	if (Turn != FIntPoint::ZeroValue && Turn != State.Direction && Turn != State.Direction * -1)
	{
		State.Direction = Turn;
		Result.bTurned = true;
	}

	const FIntPoint Head = State.Body[0];
	const FIntPoint NextHead = Head + State.Direction;
	const bool bGrowing = NextHead == State.Fruit;
	if (!IsInBounds(NextHead))
	{
		Result.bDied = true;
		Result.DeathCause = ESnakeDeathCause::Wall;
		return Result;
	}
	if (IsBlockedByBody(NextHead, bGrowing))
	{
		Result.bDied = true;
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

	State.PreviousBody = State.Body;
	State.Body.Insert(NextHead, 0);
	if (bGrowing)
	{
		Result.bAte = true;
		++State.FruitsEaten;
		State.Score += FSnakeRules::PointsPerFruit;
		Result.bSpeedChanged = GetMovesPerSecond() > FSnakeRules::MovesPerSecond(State.FruitsEaten - 1);
		if (Algo::Find(FSnakeRules::Milestones, State.Body.Num()))
		{
			Result.Milestone = State.Body.Num();
		}
		Result.bBoardCleared = !SpawnFruit();
	}
	else
	{
		State.Body.Pop(EAllowShrinking::No);
	}

	return Result;
}

bool FSnakeModel::SpawnFruit()
{
	TArray<FIntPoint> FreeCells;
	FreeCells.Reserve(State.GridSize.X * State.GridSize.Y);
	for (int32 Y = 0; Y < State.GridSize.Y; ++Y)
	{
		for (int32 X = 0; X < State.GridSize.X; ++X)
		{
			const FIntPoint Cell(X, Y);
			if (!State.Body.Contains(Cell))
			{
				FreeCells.Add(Cell);
			}
		}
	}

	if (FreeCells.IsEmpty())
	{
		State.Fruit = FSnakeModelState::NoFruit;
		return false;
	}

	State.Fruit = FreeCells[Random.RandRange(0, FreeCells.Num() - 1)];
	State.FruitType = Random.RandRange(0, FSnakeRules::FruitTypeCount - 1);
	return true;
}

double FSnakeModel::GetMovesPerSecond() const
{
	return FSnakeRules::MovesPerSecond(State.FruitsEaten);
}

void FSnakeModel::LoadFixture(FSnakeModelState Fixture)
{
	if (Fixture.PreviousBody.IsEmpty())
	{
		Fixture.PreviousBody = Fixture.Body;
	}
	State = MoveTemp(Fixture);
}

bool FSnakeModel::IsInBounds(FIntPoint Cell) const
{
	return Cell.X >= 0 && Cell.Y >= 0 && Cell.X < State.GridSize.X && Cell.Y < State.GridSize.Y;
}

bool FSnakeModel::IsBlockedByBody(FIntPoint Cell, bool bGrowing) const
{
	// The tail vacates its cell on every move that does not grow the snake.
	const int32 SegmentCount = bGrowing ? State.Body.Num() : State.Body.Num() - 1;
	for (int32 Segment = 0; Segment < SegmentCount; ++Segment)
	{
		if (State.Body[Segment] == Cell)
		{
			return true;
		}
	}
	return false;
}
