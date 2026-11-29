#if WITH_DEV_AUTOMATION_TESTS
#include "../SnakeRunController.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeSteppedEquivalenceTest, "SnakeVerification.Stepped",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSnakeSteppedEquivalenceTest::RunTest(const FString& Parameters)
{
	auto SeedTrace = [this]()
	{
		FSnakeModel Model(42);
		Model.Reset(FSnakeModel::LandscapeGrid);
		TArray<FString> Pairs;
		for (int32 Index = 0; Index < 10; ++Index)
		{
			const FIntPoint Cell = Model.GetFruitCell();
			const int32 Type = Model.GetFruitType();
			TestTrue(TEXT("Fruit is inside the board, on a free cell, and has a valid type"),
				Cell.X >= 0 && Cell.X < 20 && Cell.Y >= 0 && Cell.Y < 15
				&& !Model.GetBody().Contains(Cell) && Type >= 0 && Type < 3);
			Pairs.Add(FString::Printf(TEXT("[%d,%d,%d]"), Cell.X, Cell.Y, Type));
			FSnakeRulesTestAccess::SpawnFruit(Model);
		}
		return FString::Printf(TEXT("[%s]"), *FString::Join(Pairs, TEXT(",")));
	};
	const FString First = SeedTrace();
	const FString Second = SeedTrace();
	AddInfo(FString::Printf(TEXT("UE seed 42 first=%s second=%s"), *First, *Second));
	TestEqual(TEXT("Seed 42 repeats ten fruit cell/type pairs"), First, Second);

	FSnakeRunController Run(42);
	Run.Initialize(FIntPoint(1280, 720), 1000);
	auto Head = [&]() { return Run.GetModel().GetBody()[0]; };
	auto Frames = [&](int32 Count)
	{
		for (int32 Frame = 0; Frame < Count; ++Frame)
		{
			Run.Advance(1.0 / 64.0);
		}
	};
	auto SetFruit = [&](FIntPoint Cell)
	{
		FSnakeRulesTestAccess::SetFruit(const_cast<FSnakeModel&>(Run.GetModel()), Cell);
	};
	TestTrue(TEXT("Initial Title"), Run.GetState() == ESnakeRunState::Title);
	Run.HandleKeyPressed(EKeys::Enter);
	Frames(63);
	TestTrue(TEXT("Ready at frame 63"), Run.GetState() == ESnakeRunState::Ready);
	Frames(1);
	TestTrue(TEXT("Playing at frame 64"), Run.GetState() == ESnakeRunState::Playing);
	SetFruit(FIntPoint::ZeroValue);
	Run.HandleKeyPressed(EKeys::Up);
	Run.HandleKeyPressed(EKeys::Left);
	Run.HandleKeyPressed(EKeys::Up);
	TArray<FIntPoint> Heads;
	for (int32 Frame = 0; Frame < 28; ++Frame)
	{
		const FIntPoint OldHead = Head();
		Frames(1);
		if (Head() != OldHead)
		{
			Heads.Add(Head());
		}
	}
	TestTrue(TEXT("Three moves are (10,6), (9,6), (8,6) with only two turns"),
		Heads == TArray<FIntPoint>{FIntPoint(10, 6), FIntPoint(9, 6), FIntPoint(8, 6)});
	Run.HandleKeyPressed(EKeys::P);
	const TArray<FIntPoint> PausedBody = Run.GetModel().GetBody();
	Frames(64);
	TestTrue(TEXT("P freezes body"), Run.GetState() == ESnakeRunState::Paused && Run.GetModel().GetBody() == PausedBody);
	Run.HandleKeyPressed(EKeys::Escape);
	TestTrue(TEXT("Esc resumes"), Run.GetState() == ESnakeRunState::Playing);
	TArray<FIntPoint> BeforeDeath;
	for (int32 Frame = 0; Frame < 200 && Run.GetState() == ESnakeRunState::Playing; ++Frame)
	{
		BeforeDeath = Run.GetModel().GetBody();
		Frames(1);
	}
	TestTrue(TEXT("Wall death preserves last body"), Run.GetState() == ESnakeRunState::Dying
		&& Run.GetModel().GetBody() == BeforeDeath && Head() == FIntPoint(0, 6));
	Frames(76);
	TestTrue(TEXT("Dying at frame 76"), Run.GetState() == ESnakeRunState::Dying);
	Frames(1);
	TestTrue(TEXT("Game Over at frame 77"), Run.GetState() == ESnakeRunState::GameOver);
	Run.HandleKeyPressed(EKeys::Enter);
	Frames(31);
	Run.HandleKeyPressed(EKeys::Enter);
	TestTrue(TEXT("Retry locked at frame 31"), Run.GetState() == ESnakeRunState::GameOver);
	Frames(1);
	Run.HandleKeyPressed(EKeys::Enter);
	TestTrue(TEXT("Retry at frame 32 resets"), Run.GetState() == ESnakeRunState::Ready
		&& Run.GetModel().GetBody().Num() == 3 && Run.GetModel().GetScore() == 0);
	Run.HandleKeyPressed(EKeys::D);
	const FIntPoint Start = Head();
	SetFruit(FIntPoint::ZeroValue);
	Run.Advance(2.0);
	TestTrue(TEXT("2 s lag spike advances two cells and retains one move"),
		Head() == Start + FIntPoint(2, 0) && Run.GetTickAlpha() == 1.0);
	Run.Advance(0.0);
	TestTrue(TEXT("Only one lag tick remains"), Head() == Start + FIntPoint(3, 0));

	const_cast<FSnakeModel&>(Run.GetModel()) = FSnakeRulesTestAccess::Make(
		FIntPoint(3, 1), {FIntPoint(1, 0), FIntPoint(0, 0)}, FIntPoint(1, 0), FIntPoint(2, 0));
	Run.Advance(1.0 / 7.0);
	TestTrue(TEXT("Last free cell directly clears board"),
		Run.GetState() == ESnakeRunState::GameOver && Run.WasPerfect()
		&& Run.GetModel().GetFruitCell() == FSnakeModel::NoFruit && Run.GetModel().GetScore() == 10);
	AddInfo(TEXT("Compared Ready(63,64), queue heads, pause and resume, death body, Dying(76,77), retry lock(31,32), lag cap, and direct perfect clear at 64 Hz."));
	return !HasAnyErrors();
}
#endif
