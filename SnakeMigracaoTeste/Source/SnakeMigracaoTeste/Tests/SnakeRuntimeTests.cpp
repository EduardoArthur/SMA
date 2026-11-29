#include "../SnakeRunController.h"
#include "../SnakeSaveGame.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/Guid.h"

namespace
{
	const FIntPoint LandscapeViewport(1280, 720);
	const FIntPoint PortraitViewport(720, 1280);

	void AdvanceMoves(FSnakeRunController& Run, int32 Moves)
	{
		for (int32 Move = 0; Move < Moves; ++Move)
		{
			Run.Advance(1.0 / Run.GetModel().GetMovesPerSecond());
		}
	}

	void PlayOneFruitRun(FSnakeRunController& Run, int32 InitialBest)
	{
		Run.Initialize(LandscapeViewport, InitialBest);
		Run.HandleKeyPressed(EKeys::Enter);
		Run.HandleKeyPressed(EKeys::D);
		AdvanceMoves(Run, 10);
		Run.Advance(FSnakeRunController::DeathSequenceSeconds);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeRuntimeReferenceTest, "SnakeMigration.Runtime.Reference",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSnakeRuntimeReferenceTest::RunTest(const FString& Parameters)
{
	FSnakeRunController Run(42);
	Run.Initialize(LandscapeViewport, 0);
	TestTrue(TEXT("Main runtime initializes in Title"), Run.GetState() == ESnakeRunState::Title);
	Run.HandleKeyPressed(EKeys::Enter);
	TestTrue(TEXT("Enter opens Ready"), Run.GetState() == ESnakeRunState::Ready);
	Run.Advance(0.75);
	TestTrue(TEXT("Ready does not start before one second"), Run.GetState() == ESnakeRunState::Ready);
	Run.Advance(0.25);
	TestTrue(TEXT("The one-second ready interval starts Playing"), Run.GetState() == ESnakeRunState::Playing);

	const FIntPoint Head = Run.GetModel().GetBody()[0];
	Run.HandleKeyPressed(EKeys::Up);
	Run.HandleKeyPressed(EKeys::Left);
	Run.HandleKeyPressed(EKeys::Up);
	AdvanceMoves(Run, 1);
	TestTrue(TEXT("The first tick applies Up"), Run.GetModel().GetBody()[0] == Head + FIntPoint(0, -1));
	AdvanceMoves(Run, 1);
	TestTrue(TEXT("The next tick applies Left"), Run.GetModel().GetBody()[0] == Head + FIntPoint(-1, -1));
	AdvanceMoves(Run, 1);
	TestTrue(TEXT("The third turn was dropped"), Run.GetModel().GetBody()[0] == Head + FIntPoint(-2, -1));

	Run.HandleKeyPressed(EKeys::P);
	const FIntPoint PausedHead = Run.GetModel().GetBody()[0];
	AdvanceMoves(Run, 2);
	TestTrue(TEXT("P pauses movement"),
		Run.GetState() == ESnakeRunState::Paused && Run.GetModel().GetBody()[0] == PausedHead);
	Run.HandleKeyPressed(EKeys::Escape);
	TestTrue(TEXT("Escape resumes play"), Run.GetState() == ESnakeRunState::Playing);
	AdvanceMoves(Run, PausedHead.X + 1);
	TestTrue(TEXT("Wall collision enters Dying"), Run.GetState() == ESnakeRunState::Dying);
	Run.Advance(FSnakeRunController::DeathSequenceSeconds);
	TestTrue(TEXT("The 1.2-second death sequence reaches Game Over"), Run.GetState() == ESnakeRunState::GameOver);
	Run.HandleKeyPressed(EKeys::Enter);
	TestTrue(TEXT("An immediate retry is locked"), Run.GetState() == ESnakeRunState::GameOver);
	Run.Advance(FSnakeRunController::RetryLockSeconds);
	Run.HandleKeyPressed(EKeys::Enter);
	TestTrue(TEXT("Retry after 0.5 seconds resets the run"),
		Run.GetState() == ESnakeRunState::Ready && Run.GetModel().GetScore() == 0 && Run.GetModel().GetBody().Num() == 3);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeRuntimeDesktopTest, "SnakeMigration.Runtime.Desktop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSnakeRuntimeDesktopTest::RunTest(const FString& Parameters)
{
	FSnakeRunController Run(42);
	Run.Initialize(LandscapeViewport, 0);
	Run.OnFocusLost();
	TestTrue(TEXT("Focus loss leaves Title alone"), Run.GetState() == ESnakeRunState::Title);
	TestFalse(TEXT("Right click is not a game tap"), Run.HandleKeyPressed(EKeys::RightMouseButton));
	Run.HandleKeyPressed(EKeys::O);
	TestTrue(TEXT("O opens Settings on Title"), Run.IsSettingsOpen());
	Run.HandleKeyPressed(EKeys::LeftMouseButton);
	TestTrue(TEXT("Modal Settings blocks click-to-start"), Run.GetState() == ESnakeRunState::Title);
	Run.HandleKeyPressed(EKeys::Escape);
	TestFalse(TEXT("Escape closes Settings"), Run.IsSettingsOpen());
	Run.HandleKeyPressed(EKeys::LeftMouseButton);
	TestTrue(TEXT("Left click starts Ready"), Run.GetState() == ESnakeRunState::Ready);
	Run.Advance(0.25);
	Run.UpdateViewportSize(PortraitViewport);
	TestTrue(TEXT("Resizing during Ready selects the portrait model and retains the Ready timer"),
		Run.GetState() == ESnakeRunState::Ready && Run.GetModel().GetGridSize() == FSnakeModel::PortraitGrid
		&& Run.GetStateSeconds() == 0.25);
	Run.HandleKeyPressed(EKeys::S);
	TestTrue(TEXT("A direction during Ready starts play even if the turn reverses the initial heading"),
		Run.GetState() == ESnakeRunState::Playing);
	AdvanceMoves(Run, 1);
	TestTrue(TEXT("The portrait model starts upward and rejects reversal"),
		Run.GetModel().GetDirection() == FIntPoint(0, -1));

	FSnakeRunController Layout(42);
	Layout.Initialize(FIntPoint(720, 720), 0);
	TestTrue(TEXT("A square viewport uses the landscape grid"), Layout.GetModel().GetGridSize() == FSnakeModel::LandscapeGrid);
	Layout.HandleKeyPressed(EKeys::Up);
	TestTrue(TEXT("A direction on Title opens Ready without moving"), Layout.GetState() == ESnakeRunState::Ready);
	Layout.HandleKeyPressed(EKeys::W);
	Layout.HandleKeyPressed(EKeys::S);
	Layout.HandleKeyPressed(EKeys::A);
	Layout.UpdateViewportSize(LandscapeViewport);
	Layout.UpdateViewportSize(FIntPoint::ZeroValue);
	TestTrue(TEXT("Same-orientation and transient zero-size changes leave play running"),
		Layout.GetState() == ESnakeRunState::Playing);
	AdvanceMoves(Layout, 2);
	TestTrue(TEXT("The queue validates reversals against the last planned direction"),
		Layout.GetModel().GetBody()[0] == FIntPoint(9, 6));
	const TArray<FIntPoint> Body = Layout.GetModel().GetBody();
	Layout.UpdateViewportSize(PortraitViewport);
	TestTrue(TEXT("An orientation change pauses and retains the active grid and body"),
		Layout.GetState() == ESnakeRunState::Paused && Layout.GetModel().GetGridSize() == FSnakeModel::LandscapeGrid
		&& Layout.GetModel().GetBody() == Body);
	Layout.HandleKeyPressed(EKeys::Enter);
	TestTrue(TEXT("An arbitrary key does not resume a paused run"), Layout.GetState() == ESnakeRunState::Paused);
	Layout.HandleKeyPressed(EKeys::O);
	TestTrue(TEXT("O opens Settings on Pause"), Layout.IsSettingsOpen());
	Layout.HandleKeyPressed(EKeys::P);
	TestTrue(TEXT("P closes Settings while leaving the run paused"),
		!Layout.IsSettingsOpen() && Layout.GetState() == ESnakeRunState::Paused);
	Layout.HandleKeyPressed(EKeys::LeftMouseButton);
	TestTrue(TEXT("A background click resumes play"), Layout.GetState() == ESnakeRunState::Playing);
	Layout.OnFocusLost();
	TestTrue(TEXT("Focus loss pauses active play"), Layout.GetState() == ESnakeRunState::Paused);

	FSnakeRunController Clock(42);
	Clock.Initialize(LandscapeViewport, 0);
	Clock.HandleKeyPressed(EKeys::Enter);
	Clock.HandleKeyPressed(EKeys::D);
	Clock.Advance(2.0);
	TestTrue(TEXT("A lag spike advances at most two cells"), Clock.GetModel().GetBody()[0] == FIntPoint(12, 7));
	TestEqual(TEXT("A lag spike retains at most one interval of debt"), Clock.GetTickAlpha(), 1.0);
	Clock.Advance(0.0);
	TestTrue(TEXT("Only one interval of debt remains for the next frame"), Clock.GetModel().GetBody()[0] == FIntPoint(13, 7));

	FSnakeRunController NearMiss(42);
	TArray<FIntPoint> Misses;
	NearMiss.OnNearMiss.AddLambda([&Misses](FIntPoint Cell) { Misses.Add(Cell); });
	NearMiss.Initialize(LandscapeViewport, 0);
	NearMiss.HandleKeyPressed(EKeys::Enter);
	NearMiss.HandleKeyPressed(EKeys::D);
	AdvanceMoves(NearMiss, 9);
	NearMiss.HandleKeyPressed(EKeys::W);
	AdvanceMoves(NearMiss, 7);
	NearMiss.HandleKeyPressed(EKeys::A);
	AdvanceMoves(NearMiss, 1);
	TestTrue(TEXT("The first near miss emits its cell and another within 1.5 seconds is suppressed"),
		Misses.Num() == 1 && Misses[0] == FIntPoint(20, 7));
	AdvanceMoves(NearMiss, 18);
	NearMiss.HandleKeyPressed(EKeys::S);
	AdvanceMoves(NearMiss, 1);
	TestTrue(TEXT("After cooldown another near miss is emitted"), Misses.Num() == 2 && Misses[1] == FIntPoint(-1, 0));
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeRuntimePersistenceTest, "SnakeMigration.Runtime.Persistence",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSnakeRuntimePersistenceTest::RunTest(const FString& Parameters)
{
	const FString SlotName = FString::Printf(TEXT("SnakeRuntimeTest_%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
	USnakeSaveGame* Save = USnakeSaveGame::LoadOrCreate(SlotName);
	TestEqual(TEXT("An empty slot starts with best score 0"), Save->GetBestScore(), 0);
	TestEqual(TEXT("Default music volume"), Save->GetMusicVolume(), 0.8f);
	TestEqual(TEXT("Default SFX volume"), Save->GetSfxVolume(), 0.8f);
	TestTrue(TEXT("Shake defaults to enabled"), Save->IsScreenShakeEnabled());
	Save->SetMusicVolume(0.35f);
	Save->SetSfxVolume(0.65f);
	Save->SetScreenShakeEnabled(false);

	FSnakeRunController SettingsRun;
	bool bSavedSettings = false;
	SettingsRun.OnSettingsVisibilityChanged.AddLambda([&](bool bOpen)
	{
		if (!bOpen)
		{
			bSavedSettings = Save->SaveToSlot(SlotName);
		}
	});
	SettingsRun.Initialize(LandscapeViewport, Save->GetBestScore());
	SettingsRun.HandleKeyPressed(EKeys::O);
	SettingsRun.HandleKeyPressed(EKeys::Escape);
	TestTrue(TEXT("Settings can be saved when the modal closes"), bSavedSettings);
	USnakeSaveGame* SettingsOnly = USnakeSaveGame::LoadOrCreate(SlotName);
	TestEqual(TEXT("Saved settings can be loaded before any score"), SettingsOnly->GetMusicVolume(), 0.35f);

	// Candidate seed 14 places the Ready fruit directly in the initial path.
	FSnakeRunController ScoringRun(14);
	int32 NewBestEvents = 0;
	bool bSavedNewBest = false;
	ScoringRun.OnNewBest.AddLambda([&](int32 Score)
	{
		++NewBestEvents;
		bSavedNewBest = Save->RecordBestScore(Score) && Save->SaveToSlot(SlotName);
	});
	PlayOneFruitRun(ScoringRun, Save->GetBestScore());
	TestTrue(TEXT("A real run scores ten and reaches Game Over"),
		ScoringRun.GetState() == ESnakeRunState::GameOver && ScoringRun.GetModel().GetScore() == 10);
	TestTrue(TEXT("A strict new best emits and saves once"),
		NewBestEvents == 1 && ScoringRun.WasNewBest() && bSavedNewBest);

	USnakeSaveGame* Reloaded = USnakeSaveGame::LoadOrCreate(SlotName);
	TestEqual(TEXT("Best score survives loading a new save object"), Reloaded->GetBestScore(), 10);
	TestEqual(TEXT("Music volume round trips"), Reloaded->GetMusicVolume(), 0.35f);
	TestEqual(TEXT("SFX volume round trips"), Reloaded->GetSfxVolume(), 0.65f);
	TestFalse(TEXT("Shake toggle round trips"), Reloaded->IsScreenShakeEnabled());
	FSnakeRunController Tie(14);
	Tie.OnNewBest.AddLambda([&NewBestEvents](int32) { ++NewBestEvents; });
	PlayOneFruitRun(Tie, Reloaded->GetBestScore());
	TestTrue(TEXT("A tied score does not mark or emit a new best"),
		Tie.GetModel().GetScore() == 10 && Tie.GetBestScore() == 10 && !Tie.WasNewBest() && NewBestEvents == 1);
	TestFalse(TEXT("The save rejects a lower best score"), Reloaded->RecordBestScore(5));
	TestTrue(TEXT("The isolated test slot was cleaned up"), UGameplayStatics::DeleteGameInSlot(SlotName, 0));
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS
