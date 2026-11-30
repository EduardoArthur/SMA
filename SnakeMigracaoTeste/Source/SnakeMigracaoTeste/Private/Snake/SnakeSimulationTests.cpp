#include "SnakeSimulation.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

namespace SnakeRuleFixtures
{
const FIntPoint Landscape(20, 15);
const FIntPoint Right(1, 0);
const FIntPoint Left(-1, 0);
const FIntPoint Up(0, -1);
const FIntPoint Down(0, 1);

FSnakeSimulation MakeFixture(FIntPoint GridSize, TArray<FIntPoint> Body, FIntPoint Direction,
	FIntPoint Fruit = FIntPoint(0, 0), int32 FruitsEaten = 0)
{
	FSnakeSimulation Simulation({}, TOptional<int32>(1234));
	FSnakeSimulationState State;
	State.GridSize = GridSize;
	State.Body = MoveTemp(Body);
	State.Direction = Direction;
	State.Fruit = Fruit;
	State.FruitsEaten = FruitsEaten;
	State.Score = FruitsEaten * Simulation.GetConfig().PointsPerFruit;
	Simulation.SetFixture(MoveTemp(State));
	return Simulation;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeRulesResetTest, "SnakeMigration.Rules.Reset",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSnakeRulesResetTest::RunTest(const FString& Parameters)
{
	FSnakeSimulation Simulation({}, TOptional<int32>(1));
	const FSnakeConfig& Config = Simulation.GetConfig();
	Simulation.Reset(Config.LandscapeGrid);
	const FSnakeSimulationState& State = Simulation.GetState();
	TestTrue(TEXT("Landscape uses a 20x15 board"), State.GridSize == Landscape);
	TestTrue(TEXT("Landscape starts at the center and trails to the left"),
		State.Body == TArray<FIntPoint>{{10, 7}, {9, 7}, {8, 7}});
	TestTrue(TEXT("Landscape faces right"), State.Direction == Right);
	TestTrue(TEXT("The previous body matches at reset"), State.PreviousBody == State.Body);
	TestTrue(TEXT("Landscape fruit is legal"), State.Fruit != FIntPoint::NoneValue && !State.Body.Contains(State.Fruit));

	Simulation = MakeFixture(Landscape, {{5, 5}, {4, 5}, {3, 5}}, Right, {6, 5}, 5);
	Simulation.Reset(Config.PortraitGrid);
	TestTrue(TEXT("Portrait uses a 15x20 board"), State.GridSize == FIntPoint(15, 20));
	TestTrue(TEXT("Portrait starts at the center and trails down"),
		State.Body == TArray<FIntPoint>{{7, 10}, {7, 11}, {7, 12}});
	TestTrue(TEXT("Portrait faces up"), State.Direction == Up);
	TestEqual(TEXT("Reset clears the score"), State.Score, 0);
	TestEqual(TEXT("Reset clears the fruit count"), State.FruitsEaten, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeRulesMovementTest, "SnakeMigration.Rules.Movement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSnakeRulesMovementTest::RunTest(const FString& Parameters)
{
	FSnakeSimulation Simulation = MakeFixture(Landscape, {{10, 7}, {9, 7}, {8, 7}}, Right);
	FSnakeStepResult Result = Simulation.Step(Left);
	TestFalse(TEXT("Reversing does not register a turn"), Result.bTurned);
	TestTrue(TEXT("Reversal input still moves forward"), !Result.Died() && Simulation.GetState().Body[0] == FIntPoint(11, 7));
	TestTrue(TEXT("Reversal input keeps the direction"), Simulation.GetState().Direction == Right);
	Result = Simulation.Step(Right);
	TestFalse(TEXT("Repeating the current direction does not register a turn"), Result.bTurned);

	Simulation = MakeFixture(Landscape, {{18, 7}, {17, 7}, {16, 7}}, Right);
	Result = Simulation.Step();
	TestFalse(TEXT("Moving to the last in-bounds cell is safe"), Result.Died());
	const FSnakeSimulationState BeforeWall = Simulation.GetState();
	Result = Simulation.Step();
	TestTrue(TEXT("Moving into the wall causes a wall death"), Result.Died() && Result.DeathCause == ESnakeDeathCause::Wall);
	TestTrue(TEXT("Wall death retains the body"), Simulation.GetState().Body == BeforeWall.Body);
	TestTrue(TEXT("Wall death retains interpolation history"), Simulation.GetState().PreviousBody == BeforeWall.PreviousBody);

	const TArray<FIntPoint> TailLoop{{5, 5}, {5, 6}, {6, 6}, {6, 5}};
	Simulation = MakeFixture(Landscape, TailLoop, Up);
	Result = Simulation.Step(Right);
	TestFalse(TEXT("Moving into the vacating tail is safe"), Result.Died());
	TestTrue(TEXT("The head advances to the old tail cell"), Simulation.GetState().Body[0] == FIntPoint(6, 5));
	TestEqual(TEXT("A non-growing move retains length"), Simulation.GetState().Body.Num(), 4);

	Simulation = MakeFixture(Landscape, TailLoop, Up, {6, 5});
	Result = Simulation.Step(Right);
	TestTrue(TEXT("Moving into the tail while growing is fatal"), Result.DeathCause == ESnakeDeathCause::Self);
	TestTrue(TEXT("Fatal turn is registered before testing the collision"), Result.bTurned && Simulation.GetState().Direction == Right);
	TestTrue(TEXT("Self collision retains the body and interpolation history"),
		Simulation.GetState().Body == TailLoop && Simulation.GetState().PreviousBody == TailLoop);

	const TArray<FIntPoint> BodyLoop{{5, 5}, {4, 5}, {4, 4}, {5, 4}, {6, 4}, {6, 5}, {6, 6}};
	Simulation = MakeFixture(Landscape, BodyLoop, Right);
	TestTrue(TEXT("Moving into a body segment other than the tail is fatal"),
		Simulation.Step().DeathCause == ESnakeDeathCause::Self);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeRulesNearMissTest, "SnakeMigration.Rules.NearMiss",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSnakeRulesNearMissTest::RunTest(const FString& Parameters)
{
	const TArray<FIntPoint> WallApproach{{19, 7}, {18, 7}, {17, 7}};
	FSnakeSimulation Simulation = MakeFixture(Landscape, WallApproach, Right);
	FSnakeStepResult Result = Simulation.Step(Up);
	TestTrue(TEXT("A successful turn away from the wall reports a near miss"), !Result.Died() && Result.bTurned && Result.bNearMiss);
	TestTrue(TEXT("Wall near miss reports the cell ahead"), Result.NearMissCell == FIntPoint(20, 7));

	Simulation = MakeFixture(Landscape, {{5, 5}, {4, 5}, {4, 4}, {5, 4}, {6, 4}, {6, 5}, {6, 6}}, Right);
	Result = Simulation.Step(Down);
	TestTrue(TEXT("A successful turn away from the body reports a near miss"), !Result.Died() && Result.bNearMiss);
	TestTrue(TEXT("Body near miss reports the cell ahead"), Result.NearMissCell == FIntPoint(6, 5));

	Simulation = MakeFixture(Landscape, {{10, 7}, {9, 7}, {8, 7}}, Right);
	Result = Simulation.Step(Up);
	TestTrue(TEXT("An open-space turn is not a near miss"), Result.bTurned && !Result.bNearMiss);

	Simulation = MakeFixture(Landscape, WallApproach, Right, {19, 6});
	Result = Simulation.Step(Up);
	TestTrue(TEXT("Eating suppresses a near miss on the same step"), Result.bAte && !Result.bNearMiss);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeRulesGrowthTest, "SnakeMigration.Rules.GrowthAndProgression",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSnakeRulesGrowthTest::RunTest(const FString& Parameters)
{
	const TArray<FIntPoint> InitialBody{{5, 5}, {4, 5}, {3, 5}};
	FSnakeSimulation Simulation = MakeFixture(Landscape, InitialBody, Right, {6, 5});
	FSnakeStepResult Result = Simulation.Step();
	const FSnakeSimulationState& State = Simulation.GetState();
	TestTrue(TEXT("The fruit is eaten"), Result.bAte);
	TestEqual(TEXT("Eating grows the body by one"), State.Body.Num(), 4);
	TestTrue(TEXT("The tail stays in place on growth"), State.Body.Last() == InitialBody.Last());
	TestTrue(TEXT("Successful movement retains the previous cells"), State.PreviousBody == InitialBody);
	TestEqual(TEXT("Points awarded per fruit"), State.Score, 10);
	TestEqual(TEXT("Fruit count increases"), State.FruitsEaten, 1);
	TestTrue(TEXT("The next fruit is on a free cell"), State.Fruit != FIntPoint::NoneValue && !State.Body.Contains(State.Fruit));

	Simulation = MakeFixture({3, 1}, {{1, 0}, {0, 0}}, Right, {2, 0});
	Result = Simulation.Step();
	TestTrue(TEXT("Eating the final fruit clears the board"), Result.bAte && Result.bBoardCleared);
	TestTrue(TEXT("A cleared board has no fruit"), State.Fruit == FIntPoint::NoneValue);

	const FSnakeConfig& Config = Simulation.GetConfig();
	TestEqual(TEXT("Initial speed"), Config.MovesPerSecond(0), 7.0f);
	TestEqual(TEXT("Two fruits keep the initial speed"), Config.MovesPerSecond(2), 7.0f);
	TestEqual(TEXT("Three fruits step speed up"), Config.MovesPerSecond(3), 7.5f);
	TestEqual(TEXT("Six fruits step speed again"), Config.MovesPerSecond(6), 8.0f);
	TestEqual(TEXT("Speed reaches its cap at 48 fruits"), Config.MovesPerSecond(48), 15.0f);
	TestEqual(TEXT("Late speed remains at the cap"), Config.MovesPerSecond(99), 15.0f);

	Simulation = MakeFixture(Landscape, InitialBody, Right, {6, 5}, 1);
	Result = Simulation.Step();
	TestFalse(TEXT("The second fruit does not emit a speed change"), Result.bSpeedChanged);
	FSnakeSimulationState BeforeThirdFruit = Simulation.GetState();
	BeforeThirdFruit.Fruit = BeforeThirdFruit.Body[0] + Right;
	Simulation.SetFixture(MoveTemp(BeforeThirdFruit));
	Result = Simulation.Step();
	TestTrue(TEXT("The third fruit emits a speed change"), Result.bSpeedChanged);
	TestEqual(TEXT("The third fruit increases speed to 7.5"), Simulation.MovesPerSecond(), 7.5f);

	Simulation = MakeFixture(Landscape, InitialBody, Right, {6, 5}, 47);
	Result = Simulation.Step();
	TestTrue(TEXT("Reaching the cap emits a speed change"), Result.bSpeedChanged);
	Simulation = MakeFixture(Landscape, InitialBody, Right, {6, 5}, 50);
	Result = Simulation.Step();
	TestFalse(TEXT("Crossing an additional speed step at the cap emits no change"), Result.bSpeedChanged);

	for (const int32 Milestone : {10, 25, 50, 100})
	{
		TArray<FIntPoint> Body;
		for (int32 X = Milestone - 1; X > 0; --X)
		{
			Body.Emplace(X, 1);
		}
		Simulation = MakeFixture({Milestone + 1, 3}, MoveTemp(Body), Right, {Milestone, 1});
		Result = Simulation.Step();
		TestEqual(FString::Printf(TEXT("Reaching length %d announces a milestone"), Milestone), Result.Milestone, Milestone);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeRulesSeededSpawnTest, "SnakeMigration.Rules.SeededSpawn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSnakeRulesSeededSpawnTest::RunTest(const FString& Parameters)
{
	FSnakeSimulation First({}, TOptional<int32>(42));
	FSnakeSimulation Second({}, TOptional<int32>(42));
	First.Reset(Landscape);
	Second.Reset(Landscape);
	bool bMatches = true;
	bool bAllLegal = true;
	for (int32 Sample = 0; Sample < 10; ++Sample)
	{
		const FSnakeSimulationState& A = First.GetState();
		const FSnakeSimulationState& B = Second.GetState();
		bMatches &= A.Fruit == B.Fruit && A.FruitType == B.FruitType;
		bAllLegal &= A.Fruit.X >= 0 && A.Fruit.X < Landscape.X && A.Fruit.Y >= 0 && A.Fruit.Y < Landscape.Y
			&& !A.Body.Contains(A.Fruit) && A.FruitType >= 0 && A.FruitType < 3;
		First.SpawnFruit();
		Second.SpawnFruit();
	}
	TestTrue(TEXT("Equal seeds produce equal fruit cells and types over repeated spawns"), bMatches);
	TestTrue(TEXT("Fruit always uses an in-bounds unoccupied cell and a known type"), bAllLegal);
	return true;
}
}

#endif
