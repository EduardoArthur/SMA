#include "../SnakeModel.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

struct FSnakeRulesTestAccess
{
	static FSnakeModel Make(FIntPoint Grid, TArray<FIntPoint> Body, FIntPoint Direction,
		FIntPoint Fruit = FIntPoint::ZeroValue)
	{
		FSnakeModel Model(1234);
		Model.GridSize = Grid;
		Model.Body = MoveTemp(Body);
		Model.PreviousBody = Model.Body;
		Model.Direction = Direction;
		Model.FruitCell = Fruit;
		return Model;
	}

	static void SpawnFruit(FSnakeModel& Model) { Model.SpawnFruit(); }
	static void SetFruit(FSnakeModel& Model, FIntPoint Cell) { Model.FruitCell = Cell; }
	static void SetFruitsEaten(FSnakeModel& Model, int32 Count) { Model.FruitsEaten = Count; }
};

namespace
{
	const FIntPoint Right(1, 0);
	const FIntPoint Left(-1, 0);
	const FIntPoint Up(0, -1);
	const FIntPoint Down(0, 1);

	bool HasFreeFruit(const FSnakeModel& Model)
	{
		return Model.GetFruitCell() != FSnakeModel::NoFruit && !Model.GetBody().Contains(Model.GetFruitCell());
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeRulesTest, "SnakeMigration.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSnakeRulesTest::RunTest(const FString& Parameters)
{
	const FIntPoint Landscape = FSnakeModel::LandscapeGrid;
	const TArray<FIntPoint> CenteredBody{{10, 7}, {9, 7}, {8, 7}};
	const TArray<FIntPoint> WallBody{{19, 7}, {18, 7}, {17, 7}};
	const TArray<FIntPoint> LoopBody{{5, 5}, {5, 6}, {6, 6}, {6, 5}};
	const TArray<FIntPoint> BodyBeforeFruit{{5, 5}, {4, 5}, {3, 5}};

	// Reset initializes both orientations using the same rule model.
	{
		FSnakeModel Model(1);
		Model.Reset(Landscape);
		TestEqual(TEXT("Reset: starting length"), Model.GetBody().Num(), 3);
		TestTrue(TEXT("Reset: head at landscape grid center"), Model.GetBody()[0] == FIntPoint(10, 7));
		TestTrue(TEXT("Reset: landscape heads right"), Model.GetDirection() == Right);
		TestTrue(TEXT("Reset: landscape tail trails behind"), Model.GetBody().Last() == FIntPoint(8, 7));
		TestTrue(TEXT("Reset: fruit is placed on a free cell"), HasFreeFruit(Model));
		Model.Reset(FSnakeModel::PortraitGrid);
		TestTrue(TEXT("Reset: portrait heads up"), Model.GetDirection() == Up);
		TestTrue(TEXT("Reset: portrait body trails below the head"),
			Model.GetBody()[1] == Model.GetBody()[0] + Down);
	}

	// T1-T5 cover turns, collision and growth.
	{
		FSnakeModel Model = FSnakeRulesTestAccess::Make(Landscape, CenteredBody, Right);
		const FSnakeStepResult Result = Model.Step(Left);
		TestFalse(TEXT("T1: a reversal does not turn"), Result.bTurned);
		TestTrue(TEXT("T1: direction stays right"), Model.GetDirection() == Right);
		TestTrue(TEXT("T1: snake survives and moves forward"),
			!Result.DidDie() && Model.GetBody()[0] == FIntPoint(11, 7));
	}
	{
		FSnakeModel Model = FSnakeRulesTestAccess::Make(Landscape, WallBody, Right);
		const FSnakeStepResult Result = Model.Step();
		TestTrue(TEXT("T2: wall collision kills"), Result.DidDie());
		TestTrue(TEXT("T2: death cause is wall"), Result.DeathCause == ESnakeDeathCause::Wall);
		TestTrue(TEXT("T2: head stays in its last valid cell"), Model.GetBody()[0] == FIntPoint(19, 7));
	}
	{
		FSnakeModel Model = FSnakeRulesTestAccess::Make(Landscape, LoopBody, Up);
		const FSnakeStepResult Result = Model.Step(Right);
		TestFalse(TEXT("T3: entering the vacated tail cell is safe"), Result.DidDie());
		TestTrue(TEXT("T3: head moves to the old tail cell"), Model.GetBody()[0] == FIntPoint(6, 5));
		TestEqual(TEXT("T3: length stays the same"), Model.GetBody().Num(), 4);
	}
	{
		FSnakeModel Model = FSnakeRulesTestAccess::Make(Landscape, LoopBody, Up, FIntPoint(6, 5));
		const FSnakeStepResult Result = Model.Step(Right);
		TestTrue(TEXT("T4: the tail blocks growth into its cell"), Result.DidDie());
		TestTrue(TEXT("T4: death cause is self"), Result.DeathCause == ESnakeDeathCause::Self);
	}
	{
		FSnakeModel Model = FSnakeRulesTestAccess::Make(Landscape, BodyBeforeFruit, Right, FIntPoint(6, 5));
		const FSnakeStepResult Result = Model.Step();
		TestTrue(TEXT("T5: movement into fruit eats it"), Result.bAte);
		TestEqual(TEXT("T5: fruit adds a segment"), Model.GetBody().Num(), 4);
		TestTrue(TEXT("T5: the tail stays in place"), Model.GetBody().Last() == FIntPoint(3, 5));
		TestEqual(TEXT("T5: score increases by ten"), Model.GetScore(), 10);
		TestEqual(TEXT("T5: fruit count increases"), Model.GetFruitsEaten(), 1);
		TestTrue(TEXT("T5: new fruit is placed on a free cell"), HasFreeFruit(Model));
	}

	// T6-T9 cover near misses and exhaustion of free cells.
	{
		FSnakeModel Model = FSnakeRulesTestAccess::Make(Landscape, WallBody, Right);
		const FSnakeStepResult Result = Model.Step(Up);
		TestFalse(TEXT("T6: turning away from the wall is safe"), Result.DidDie());
		TestTrue(TEXT("T6: turn is accepted"), Result.bTurned);
		TestTrue(TEXT("T6: turning away from a wall reports a near miss"), Result.bNearMiss);
		TestTrue(TEXT("T6: near miss identifies the wall cell"), Result.NearMissCell == FIntPoint(20, 7));
	}
	{
		const TArray<FIntPoint> Body{{5, 5}, {4, 5}, {4, 4}, {5, 4}, {6, 4}, {6, 5}, {6, 6}};
		FSnakeModel Model = FSnakeRulesTestAccess::Make(Landscape, Body, Right);
		const FSnakeStepResult Result = Model.Step(Down);
		TestFalse(TEXT("T6b: steering away from a body segment is safe"), Result.DidDie());
		TestTrue(TEXT("T6b: avoiding self-collision reports a near miss"), Result.bNearMiss);
		TestTrue(TEXT("T6b: near miss identifies the body cell"), Result.NearMissCell == FIntPoint(6, 5));
	}
	{
		FSnakeModel Model = FSnakeRulesTestAccess::Make(Landscape, CenteredBody, Right);
		const FSnakeStepResult Result = Model.Step(Up);
		TestTrue(TEXT("T7: turn in open space is accepted"), Result.bTurned);
		TestFalse(TEXT("T7: turning in open space is not a near miss"), Result.bNearMiss);
	}
	{
		FSnakeModel Model = FSnakeRulesTestAccess::Make(Landscape, WallBody, Right, FIntPoint(19, 6));
		const FSnakeStepResult Result = Model.Step(Up);
		TestTrue(TEXT("T8: turning into fruit eats it"), Result.bAte);
		TestFalse(TEXT("T8: eating suppresses an otherwise valid near miss"), Result.bNearMiss);
	}
	{
		FSnakeModel Model = FSnakeRulesTestAccess::Make(FIntPoint(3, 1), {{1, 0}, {0, 0}}, Right, FIntPoint(2, 0));
		const FSnakeStepResult Result = Model.Step();
		TestTrue(TEXT("T9: the last fruit is eaten"), Result.bAte);
		TestTrue(TEXT("T9: the last fruit clears the board"), Result.bBoardCleared);
		TestTrue(TEXT("T9: the full board has no fruit"), Model.GetFruitCell() == FSnakeModel::NoFruit);
	}

	TestEqual(TEXT("T10: speed at 0 fruits"), FSnakeModel::MovesPerSecondForFruitCount(0), 7.0f);
	TestEqual(TEXT("T10: speed at 2 fruits"), FSnakeModel::MovesPerSecondForFruitCount(2), 7.0f);
	TestEqual(TEXT("T10: speed at 3 fruits"), FSnakeModel::MovesPerSecondForFruitCount(3), 7.5f);
	TestEqual(TEXT("T10: speed at 6 fruits"), FSnakeModel::MovesPerSecondForFruitCount(6), 8.0f);
	TestEqual(TEXT("T10: speed at 48 fruits"), FSnakeModel::MovesPerSecondForFruitCount(48), 15.0f);
	TestEqual(TEXT("T10: speed at 99 fruits"), FSnakeModel::MovesPerSecondForFruitCount(99), 15.0f);
	{
		FSnakeModel First(42);
		FSnakeModel Second(42);
		First.Reset(Landscape);
		Second.Reset(Landscape);
		bool bSameSequence = true;
		for (int32 Index = 0; Index < 10; ++Index)
		{
			bSameSequence &= First.GetFruitCell() == Second.GetFruitCell()
				&& First.GetFruitType() == Second.GetFruitType();
			FSnakeRulesTestAccess::SpawnFruit(First);
			FSnakeRulesTestAccess::SpawnFruit(Second);
		}
		TestTrue(TEXT("T11: seed 42 repeats the first ten fruit cells and types"), bSameSequence);
	}

	// The length-10 fixture matches the source suite. The plan also covers the longer thresholds.
	{
		TArray<FIntPoint> Body;
		for (int32 X = 10; X >= 2; --X)
		{
			Body.Emplace(X, 7);
		}
		FSnakeModel Model = FSnakeRulesTestAccess::Make(Landscape, MoveTemp(Body), Right, FIntPoint(11, 7));
		TestEqual(TEXT("Milestone: reaching length 10"), Model.Step().Milestone, 10);
	}
	{
		FSnakeModel Model = FSnakeRulesTestAccess::Make(Landscape, BodyBeforeFruit, Right, FIntPoint(6, 5));
		FSnakeRulesTestAccess::SetFruitsEaten(Model, 1);
		TestFalse(TEXT("Speed flag: the second fruit does not increase speed"), Model.Step().bSpeedChanged);
		FSnakeRulesTestAccess::SetFruit(Model, Model.GetBody()[0] + Right);
		TestTrue(TEXT("Speed flag: the third fruit increases speed"), Model.Step().bSpeedChanged);
		TestEqual(TEXT("Speed flag: speed now equals 7.5 moves/sec"), Model.GetMovesPerSecond(), 7.5f);
	}
	for (const int32 Milestone : {25, 50, 100})
	{
		TArray<FIntPoint> Body;
		for (int32 X = Milestone - 1; X > 0; --X)
		{
			Body.Emplace(X, 1);
		}
		FSnakeModel Model = FSnakeRulesTestAccess::Make(FIntPoint(Milestone + 1, 3), MoveTemp(Body),
			Right, FIntPoint(Milestone, 1));
		TestEqual(FString::Printf(TEXT("Milestone: reaching length %d"), Milestone), Model.Step().Milestone, Milestone);
	}

	AddInfo(TEXT("Executed the 49 Godot reference assertions and the length 25, 50 and 100 milestone assertions."));
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS
