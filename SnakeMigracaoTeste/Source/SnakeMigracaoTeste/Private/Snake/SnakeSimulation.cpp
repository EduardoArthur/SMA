#include "SnakeSimulation.h"

float FSnakeConfig::MovesPerSecond(int32 FruitsEaten) const
{
	const int32 SpeedSteps = FruitsEaten / FruitsPerSpeedStep;
	return FMath::Min(StartMovesPerSecond + SpeedStep * SpeedSteps, MaxMovesPerSecond);
}

FSnakeSimulation::FSnakeSimulation(FSnakeConfig InConfig, TOptional<int32> Seed)
	: Config(MoveTemp(InConfig))
{
	check(Config.StartLength > 0 && Config.FruitsPerSpeedStep > 0);
	if (Seed.IsSet())
	{
		Random.Initialize(Seed.GetValue());
	}
	else
	{
		Random.GenerateNewSeed();
	}
}

void FSnakeSimulation::Reset(FIntPoint GridSize)
{
	check(GridSize.X > 0 && GridSize.Y > 0);
	State.GridSize = GridSize;
	State.Direction = GridSize.X >= GridSize.Y ? FIntPoint(1, 0) : FIntPoint(0, -1);
	State.Body.Reset(Config.StartLength);

	const FIntPoint Head(GridSize.X / 2, GridSize.Y / 2);
	for (int32 Index = 0; Index < Config.StartLength; ++Index)
	{
		State.Body.Add(Head - State.Direction * Index);
	}

	State.PreviousBody = State.Body;
	State.FruitsEaten = 0;
	State.Score = 0;
	SpawnFruit();
}

FSnakeStepResult FSnakeSimulation::Step(FIntPoint Turn)
{
	check(!State.Body.IsEmpty());
	FSnakeStepResult Result;
	const FIntPoint PreviousDirection = State.Direction;
	if (Turn != FIntPoint::ZeroValue && Turn != State.Direction && Turn != State.Direction * -1)
	{
		State.Direction = Turn;
		Result.bTurned = true;
	}

	const FIntPoint Head = State.Body[0];
	const FIntPoint NewHead = Head + State.Direction;
	const bool bGrowing = NewHead == State.Fruit;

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
		const FIntPoint PreviousPath = Head + PreviousDirection;
		if (!IsInBounds(PreviousPath) || IsBlockedByBody(PreviousPath, false))
		{
			Result.bNearMiss = true;
			Result.NearMissCell = PreviousPath;
		}
	}

	State.PreviousBody = State.Body;
	State.Body.Insert(NewHead, 0);
	if (bGrowing)
	{
		Result.bAte = true;
		++State.FruitsEaten;
		State.Score += Config.PointsPerFruit;
		Result.bSpeedChanged = MovesPerSecond() > Config.MovesPerSecond(State.FruitsEaten - 1);
		if (Config.Milestones.Contains(State.Body.Num()))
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

bool FSnakeSimulation::SpawnFruit()
{
	TArray<FIntPoint> FreeCells;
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
		State.Fruit = FIntPoint::NoneValue;
		return false;
	}

	State.Fruit = FreeCells[Random.RandHelper(FreeCells.Num())];
	State.FruitType = Random.RandHelper(3);
	return true;
}

void FSnakeSimulation::SetFixture(FSnakeSimulationState InState)
{
	check(!InState.Body.IsEmpty());
	State = MoveTemp(InState);
	if (State.PreviousBody.IsEmpty())
	{
		State.PreviousBody = State.Body;
	}
}

bool FSnakeSimulation::IsInBounds(FIntPoint Cell) const
{
	return Cell.X >= 0 && Cell.Y >= 0 && Cell.X < State.GridSize.X && Cell.Y < State.GridSize.Y;
}

bool FSnakeSimulation::IsBlockedByBody(FIntPoint Cell, bool bGrowing) const
{
	// On a non-growing step the tail leaves its current cell.
	const int32 End = bGrowing ? State.Body.Num() : State.Body.Num() - 1;
	for (int32 Index = 0; Index < End; ++Index)
	{
		if (State.Body[Index] == Cell)
		{
			return true;
		}
	}
	return false;
}
