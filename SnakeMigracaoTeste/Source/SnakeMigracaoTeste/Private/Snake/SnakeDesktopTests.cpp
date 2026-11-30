#include "SnakeDesktopController.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"

namespace SnakeDesktopFixtures
{
const FIntPoint LandscapeViewport(1280, 720);
const FIntPoint LandscapeGrid(20, 15);
const FIntPoint PortraitViewport(720, 1280);
const FIntPoint PortraitGrid(15, 20);

struct FIsolatedSaveSlot
{
	FString Name = TEXT("SnakeDesktopTest-") + FGuid::NewGuid().ToString(EGuidFormats::Digits);

	~FIsolatedSaveSlot()
	{
		UGameplayStatics::DeleteGameInSlot(Name, 0);
	}
};

FSnakeSimulationState MakeFixture(TArray<FIntPoint> Body, FIntPoint Fruit = FIntPoint(0, 0))
{
	FSnakeSimulationState State;
	State.GridSize = LandscapeGrid;
	State.Body = MoveTemp(Body);
	State.Fruit = Fruit;
	return State;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeDesktopInputTest, "SnakeMigration.Desktop.InputAndReady",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSnakeDesktopInputTest::RunTest(const FString& Parameters)
{
	const FIsolatedSaveSlot Slot;
	FSnakeDesktopController Controller(Slot.Name);
	Controller.Initialize(LandscapeViewport);
	int32 Starts = 0;
	Controller.OnRunStarted.AddLambda([&Starts]() { ++Starts; });

	TestTrue(TEXT("The game opens on Title"), Controller.GetRunState() == ESnakeRunState::Title);
	Controller.HandleKeyDown(EKeys::Escape);
	Controller.HandleKeyDown(EKeys::P);
	Controller.HandleKeyDown(EKeys::W, true);
	Controller.HandleKeyDown(EKeys::Gamepad_FaceButton_Bottom);
	TestTrue(TEXT("Pause, repeated movement and gamepad input leave Title visible"),
		Controller.GetRunState() == ESnakeRunState::Title);

	Controller.HandleKeyDown(EKeys::Z);
	TestTrue(TEXT("An unbound keyboard press opens Ready"), Controller.GetRunState() == ESnakeRunState::Ready);
	Controller.Tick(0.75);
	TestTrue(TEXT("The Ready delay reaches one second"), Controller.GetRunState() == ESnakeRunState::Ready);
	Controller.Tick(0.25);
	TestTrue(TEXT("Ready starts automatically after the delay"), Controller.GetRunState() == ESnakeRunState::Playing);
	TestTrue(TEXT("The automatic start does not move the snake in the same frame"),
		Controller.GetSimulationState().Body[0] == FIntPoint(10, 7));
	TestEqual(TEXT("The run-start signal is emitted once"), Starts, 1);

	FSnakeDesktopController ClickController(Slot.Name);
	ClickController.Initialize(LandscapeViewport);
	ClickController.HandleKeyDown(EKeys::LeftMouseButton);
	TestTrue(TEXT("Click opens Ready"), ClickController.GetRunState() == ESnakeRunState::Ready);
	ClickController.HandleKeyDown(EKeys::W);
	TestTrue(TEXT("A direction starts play immediately from Ready"), ClickController.GetRunState() == ESnakeRunState::Playing);
	ClickController.Tick(0.15);
	TestTrue(TEXT("The direction used to start also steers the first tick"),
		ClickController.GetSimulationState().Body[0] == FIntPoint(10, 6));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeDesktopTicksTest, "SnakeMigration.Desktop.BufferedTurnsAndCatchUp",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSnakeDesktopTicksTest::RunTest(const FString& Parameters)
{
	const FIsolatedSaveSlot Slot;
	FSnakeDesktopController Controller(Slot.Name);
	Controller.Initialize(LandscapeViewport);
	Controller.TapBoard();
	Controller.Tick(1.0);
	Controller.SetSimulationFixture(MakeFixture({{10, 7}, {9, 7}, {8, 7}}));

	Controller.HandleKeyDown(EKeys::Up);
	Controller.HandleKeyDown(EKeys::S);
	Controller.HandleKeyDown(EKeys::A);
	Controller.HandleKeyDown(EKeys::Down);
	Controller.Tick(0.15);
	TestTrue(TEXT("The first buffered direction is applied on the first tick"),
		Controller.GetSimulationState().Body[0] == FIntPoint(10, 6));
	Controller.Tick(0.15);
	TestTrue(TEXT("The reversal of the last planned direction is ignored"),
		Controller.GetSimulationState().Body[0] == FIntPoint(9, 6));
	Controller.Tick(0.15);
	TestTrue(TEXT("The two-entry buffer drops a third planned direction"),
		Controller.GetSimulationState().Body[0] == FIntPoint(8, 6));

	Controller.SetSimulationFixture(MakeFixture({{10, 7}, {9, 7}, {8, 7}}));
	Controller.Tick(2.0);
	TestTrue(TEXT("A stalled frame processes at most two moves"),
		Controller.GetSimulationState().Body[0] == FIntPoint(12, 7));
	TestTrue(TEXT("A stalled frame keeps interpolation within one step"), Controller.GetTickAlpha() <= 1.0);
	Controller.Tick(0.01);
	TestTrue(TEXT("Catch-up retains only one interval of backlog"),
		Controller.GetSimulationState().Body[0] == FIntPoint(13, 7));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeDesktopPauseTest, "SnakeMigration.Desktop.PauseFocusAndResize",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSnakeDesktopPauseTest::RunTest(const FString& Parameters)
{
	const FIsolatedSaveSlot Slot;
	FSnakeDesktopController Controller(Slot.Name);
	Controller.Initialize(LandscapeViewport);
	Controller.SetViewportSize(PortraitViewport);
	TestTrue(TEXT("Title uses the viewport orientation"), Controller.GetSimulationState().GridSize == PortraitGrid);
	Controller.TapBoard();
	Controller.SetViewportSize(LandscapeViewport);
	TestTrue(TEXT("Ready can still choose a landscape grid"), Controller.GetSimulationState().GridSize == LandscapeGrid);
	Controller.Tick(1.0);

	Controller.SetViewportSize({1200, 720});
	TestTrue(TEXT("Resizing within the current orientation leaves play active"), Controller.GetRunState() == ESnakeRunState::Playing);
	Controller.OnFocusLost();
	Controller.OnFocusLost();
	const TArray<FIntPoint> PausedBody = Controller.GetSimulationState().Body;
	Controller.Tick(2.0);
	Controller.HandleKeyDown(EKeys::W);
	TestTrue(TEXT("Focus loss pauses once and direction input cannot resume play"),
		Controller.GetRunState() == ESnakeRunState::Paused && Controller.GetSimulationState().Body == PausedBody);
	Controller.HandleKeyDown(EKeys::LeftMouseButton);
	TestTrue(TEXT("Board click resumes from Pause"), Controller.GetRunState() == ESnakeRunState::Playing);
	Controller.HandleKeyDown(EKeys::P);
	TestTrue(TEXT("P pauses active play"), Controller.GetRunState() == ESnakeRunState::Paused);
	Controller.HandleKeyDown(EKeys::Escape);
	TestTrue(TEXT("Escape resumes from Pause"), Controller.GetRunState() == ESnakeRunState::Playing);

	Controller.SetViewportSize(PortraitViewport);
	TestTrue(TEXT("Changing orientation during play pauses the run"), Controller.GetRunState() == ESnakeRunState::Paused);
	TestTrue(TEXT("An in-progress run keeps its original grid"), Controller.GetSimulationState().GridSize == LandscapeGrid);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeDesktopDeathTest, "SnakeMigration.Desktop.DeathAndRetry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSnakeDesktopDeathTest::RunTest(const FString& Parameters)
{
	const FIsolatedSaveSlot Slot;
	FSnakeDesktopController Controller(Slot.Name);
	Controller.Initialize(LandscapeViewport);
	Controller.TapBoard();
	Controller.Tick(1.0);
	Controller.SetViewportSize(PortraitViewport);
	Controller.TogglePause();
	Controller.SetSimulationFixture(MakeFixture({{19, 7}, {18, 7}, {17, 7}}));
	ESnakeDeathCause DeathCause = ESnakeDeathCause::None;
	Controller.OnDied.AddLambda([&DeathCause](ESnakeDeathCause Cause) { DeathCause = Cause; });

	Controller.Tick(0.15);
	TestTrue(TEXT("Wall contact enters Dying and sends the wall cause"),
		Controller.GetRunState() == ESnakeRunState::Dying && DeathCause == ESnakeDeathCause::Wall);
	TestTrue(TEXT("Wall contact keeps the head in bounds"), Controller.GetSimulationState().Body[0] == FIntPoint(19, 7));
	Controller.Tick(1.0);
	TestTrue(TEXT("The death sequence remains active before 1.2 seconds"), Controller.GetRunState() == ESnakeRunState::Dying);
	Controller.Tick(0.21);
	TestTrue(TEXT("The death sequence ends in Game Over"), Controller.GetRunState() == ESnakeRunState::GameOver);
	Controller.Tick(0.49);
	Controller.HandleKeyDown(EKeys::Enter);
	TestTrue(TEXT("A key cannot retry before the input lock expires"), Controller.GetRunState() == ESnakeRunState::GameOver);
	Controller.Tick(0.02);
	Controller.HandleKeyDown(EKeys::LeftMouseButton);
	TestTrue(TEXT("Click retries after the lock"), Controller.GetRunState() == ESnakeRunState::Ready);
	TestTrue(TEXT("The new run uses the portrait grid and faces up"),
		Controller.GetSimulationState().GridSize == PortraitGrid && Controller.GetSimulationState().Direction == FIntPoint(0, -1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeDesktopNearMissTest, "SnakeMigration.Desktop.NearMissCooldown",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSnakeDesktopNearMissTest::RunTest(const FString& Parameters)
{
	const FIsolatedSaveSlot Slot;
	FSnakeDesktopController Controller(Slot.Name);
	Controller.Initialize(LandscapeViewport);
	Controller.TapBoard();
	Controller.Tick(1.0);
	Controller.SetSimulationFixture(MakeFixture({{19, 1}, {18, 1}, {17, 1}}, {6, 8}));
	TArray<FIntPoint> NearMisses;
	Controller.OnNearMiss.AddLambda([&NearMisses](FIntPoint Cell) { NearMisses.Add(Cell); });
	Controller.HandleKeyDown(EKeys::Up);
	Controller.Tick(0.15);
	TestTrue(TEXT("A qualifying turn publishes the wall cell"), NearMisses == TArray<FIntPoint>{{20, 1}});
	Controller.HandleKeyDown(EKeys::Left);
	Controller.Tick(0.15);
	TestTrue(TEXT("The snake makes a second qualifying turn at the corner"),
		Controller.GetSimulationState().Body[0] == FIntPoint(18, 0));
	TestEqual(TEXT("The cooldown suppresses the second near-miss signal"), NearMisses.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeDesktopSaveTest, "SnakeMigration.Desktop.SettingsAndSave",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSnakeDesktopSaveTest::RunTest(const FString& Parameters)
{
	const FIsolatedSaveSlot Slot;
	FSnakeDesktopController Controller(Slot.Name);
	Controller.Initialize(LandscapeViewport);
	const FSnakeSaveSettings& Defaults = Controller.GetSettings();
	TestEqual(TEXT("Fresh saves start with best zero"), Defaults.BestScore, 0);
	TestEqual(TEXT("Fresh saves default music to 0.8"), Defaults.MusicVolume, 0.8f);
	TestEqual(TEXT("Fresh saves default sound effects to 0.8"), Defaults.SfxVolume, 0.8f);
	TestTrue(TEXT("Fresh saves enable screen shake"), Defaults.bScreenShake);

	Controller.HandleKeyDown(EKeys::O);
	TestTrue(TEXT("O opens Settings on the title"), Controller.IsSettingsOpen());
	Controller.HandleKeyDown(EKeys::W);
	Controller.HandleKeyDown(EKeys::LeftMouseButton);
	TestTrue(TEXT("The modal blocks both movement and board clicks"), Controller.GetRunState() == ESnakeRunState::Title);
	Controller.SetMusicVolume(0.35f);
	Controller.SetSfxVolume(0.65f);
	Controller.SetScreenShake(false);
	TestEqual(TEXT("Music changes immediately"), Controller.GetSettings().MusicVolume, 0.35f);
	TestFalse(TEXT("Slider changes remain in memory while Settings stays open"),
		UGameplayStatics::DoesSaveGameExist(Slot.Name, 0));
	Controller.HandleKeyDown(EKeys::Escape);
	TestFalse(TEXT("Escape closes Settings"), Controller.IsSettingsOpen());
	TestTrue(TEXT("Closing Settings writes the isolated save slot"), UGameplayStatics::DoesSaveGameExist(Slot.Name, 0));

	TArray<FName> ResultEvents;
	Controller.OnBoardCleared.AddLambda([&ResultEvents]() { ResultEvents.Add(FName(TEXT("Perfect"))); });
	Controller.OnNewBest.AddLambda([&ResultEvents](int32 Score) { ResultEvents.Add(FName(TEXT("NewBest"))); });
	Controller.OnStateChanged.AddLambda([&ResultEvents](ESnakeRunState State)
	{
		if (State == ESnakeRunState::GameOver)
		{
			ResultEvents.Add(FName(TEXT("GameOver")));
		}
	});
	Controller.StartPerfectFixture();
	TestFalse(TEXT("Settings is unavailable during play"), Controller.OpenSettings());
	Controller.TogglePause();
	TestTrue(TEXT("Settings opens from Pause"), Controller.OpenSettings());
	Controller.HandleKeyDown(EKeys::LeftMouseButton);
	TestTrue(TEXT("A click inside the modal leaves the game paused"), Controller.GetRunState() == ESnakeRunState::Paused);
	Controller.HandleKeyDown(EKeys::P);
	TestTrue(TEXT("P closes Settings and leaves the game paused"),
		!Controller.IsSettingsOpen() && Controller.GetRunState() == ESnakeRunState::Paused);
	Controller.TogglePause();
	Controller.Tick(0.15);
	TestTrue(TEXT("Completing the fixture is both Perfect and a record"),
		Controller.GetRunState() == ESnakeRunState::GameOver && Controller.WasLastRunPerfect() && Controller.WasLastRunNewBest());
	const TArray<FName> ExpectedEvents{FName(TEXT("Perfect")), FName(TEXT("NewBest")), FName(TEXT("GameOver"))};
	TestTrue(TEXT("Perfect and record signals arrive before the result state"), ResultEvents == ExpectedEvents);

	FSnakeDesktopController Reloaded(Slot.Name);
	Reloaded.Initialize(LandscapeViewport);
	TestEqual(TEXT("The best score survives reopening the save"), Reloaded.GetSettings().BestScore, 10);
	TestEqual(TEXT("Music volume survives reopening the save"), Reloaded.GetSettings().MusicVolume, 0.35f);
	TestEqual(TEXT("Effects volume survives reopening the save"), Reloaded.GetSettings().SfxVolume, 0.65f);
	TestFalse(TEXT("The shake preference survives reopening the save"), Reloaded.GetSettings().bScreenShake);
	Reloaded.StartPerfectFixture();
	Reloaded.Tick(0.15);
	TestFalse(TEXT("Tying the best does not create a new record"), Reloaded.WasLastRunNewBest());
	return true;
}
}

#endif
