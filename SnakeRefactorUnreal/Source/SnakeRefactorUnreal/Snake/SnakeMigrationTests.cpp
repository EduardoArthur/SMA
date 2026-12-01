#include "SnakeMigrationTests.h"

#if UE_BUILD_DEVELOPMENT
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "SSnakeBoard.h"
#include "SnakeAudioSubsystem.h"
#include "SnakeGameMode.h"
#include "SnakePlayerController.h"
#include "SnakeSaveGame.h"
#include "UObject/Package.h"

namespace
{
const FIntPoint Right(1, 0);
const FIntPoint Left(-1, 0);
const FIntPoint Up(0, -1);
const FIntPoint Down(0, 1);
constexpr double Frame = 1.0 / 60.0;
constexpr double Step = 1.0 / 7.0;

struct FFixtureGroup
{
	explicit FFixtureGroup(const TCHAR* InId) : Id(InId) {}

	void Expect(bool bMatches, const TCHAR* Description)
	{
		++Checks;
		if (!bMatches)
		{
			Failures.Add(Description);
		}
	}

	FString Id;
	int32 Checks = 0;
	TArray<FString> Failures;
	TArray<FString> Observations;
};

FSnakeModelState MakeFixture(FIntPoint Grid, TArray<FIntPoint> Body, FIntPoint Direction, FIntPoint Fruit)
{
	FSnakeModelState Fixture;
	Fixture.GridSize = Grid;
	Fixture.Body = MoveTemp(Body);
	Fixture.Direction = Direction;
	Fixture.Fruit = Fruit;
	return Fixture;
}

FSnakeModelState WallFixture(int32 Score = 0)
{
	FSnakeModelState Fixture = MakeFixture({20, 15}, {{19, 7}, {18, 7}, {17, 7}}, Right, {0, 0});
	Fixture.Score = Score;
	return Fixture;
}

FSnakeModelState ClearFixture()
{
	return MakeFixture({3, 1}, {{1, 0}, {0, 0}}, Right, {2, 0});
}

FSnakeModelState GrowthFixture(int32 Length = 3, int32 FruitsEaten = 0)
{
	FSnakeModelState Fixture = MakeFixture({20, 15}, {}, Right, {11, 7});
	for (int32 X = 10; X >= 0 && Fixture.Body.Num() < Length; --X)
	{
		Fixture.Body.Emplace(X, 7);
	}
	for (int32 Y = 8; Fixture.Body.Num() < Length; ++Y)
	{
		for (int32 X = 0; X < 20 && Fixture.Body.Num() < Length; ++X)
		{
			Fixture.Body.Emplace(Y % 2 == 0 ? X : 19 - X, Y);
		}
	}
	Fixture.FruitsEaten = FruitsEaten;
	Fixture.Score = FruitsEaten * FSnakeRules::PointsPerFruit;
	return Fixture;
}

double AdvancePastState(FSnakeRun& Run, ESnakeRunState OldState)
{
	for (int32 Iteration = 1; Iteration <= 90; ++Iteration)
	{
		Run.Update(Frame);
		if (Run.GetState() != OldState)
		{
			return Iteration * Frame;
		}
	}
	return -1.0;
}

bool AtThreshold(double Observed, double Expected)
{
	return Observed >= Expected - 1.e-8 && Observed <= Expected + Frame + 1.e-8;
}

bool Near(float Observed, float Expected)
{
	return FMath::IsNearlyEqual(Observed, Expected, 0.0001f);
}

void CheckStartup(FFixtureGroup& Group, ASnakeGameMode& Mode, const USnakeAudioSubsystem* Audio)
{
	const FString WorldPath = Mode.GetWorld()->GetPackage()->GetName();
	Group.Expect(WorldPath == TEXT("/Game/Snake/Maps/SnakeStartup"), TEXT("The cooked startup world was selected by project configuration"));
	Group.Expect(Mode.GetRun().GetState() == ESnakeRunState::Title, TEXT("The native game mode entered Title at startup"));
	Group.Expect(Cast<ASnakePlayerController>(Mode.GetWorld()->GetFirstPlayerController()) != nullptr, TEXT("The native player controller spawned"));
	Group.Expect(Audio && Audio->GetLoadedSoundCount() == 14, TEXT("All 14 SoundWaves loaded using their packaged asset paths"));
	Group.Observations.Add(WorldPath);
}

void CheckGrid(FFixtureGroup& Group)
{
	FSnakeModel Model(1234);
	Model.Reset(FSnakeRules::GridLandscape);
	Group.Expect(Model.GetState().Body == TArray<FIntPoint>{{10, 7}, {9, 7}, {8, 7}} && Model.GetState().Direction == Right, TEXT("Landscape reset uses the three source cells and right heading"));
	Model.Reset(FSnakeRules::GridPortrait);
	Group.Expect(Model.GetState().Body == TArray<FIntPoint>{{7, 10}, {7, 11}, {7, 12}} && Model.GetState().Direction == Up, TEXT("Portrait reset uses the three source cells and up heading"));
	Group.Expect(Model.GetState().PreviousBody == Model.GetState().Body, TEXT("Reset initializes both interpolation snapshots"));
	Model.LoadFixture(MakeFixture({20, 15}, {{10, 7}, {9, 7}, {8, 7}}, Right, {0, 0}));
	const FSnakeStepResult Reverse = Model.Step(Left);
	Group.Expect(!Reverse.bTurned && !Reverse.bDied && Model.GetState().Body[0] == FIntPoint(11, 7), TEXT("A reversal advances in the existing heading"));
	const FSnakeModelState Wall = WallFixture();
	Model.LoadFixture(Wall);
	const FSnakeStepResult WallDeath = Model.Step();
	Group.Expect(WallDeath.bDied && WallDeath.DeathCause == ESnakeDeathCause::Wall && Model.GetState().Body == Wall.Body
		&& Model.GetState().PreviousBody == Wall.Body, TEXT("Wall death keeps both body snapshots fixed"));
	FSnakeModelState Tail = MakeFixture({20, 15}, {{5, 5}, {5, 6}, {6, 6}, {6, 5}}, Up, {0, 0});
	Model.LoadFixture(Tail);
	const FSnakeStepResult TailMove = Model.Step(Right);
	Group.Expect(!TailMove.bDied && Model.GetState().Body[0] == FIntPoint(6, 5) && Model.GetState().Body.Num() == 4, TEXT("A vacating tail permits entry"));
	Tail.Fruit = Tail.Body.Last();
	Model.LoadFixture(Tail);
	const FSnakeStepResult SelfDeath = Model.Step(Right);
	Group.Expect(SelfDeath.bDied && SelfDeath.DeathCause == ESnakeDeathCause::Self && Model.GetState().Body == Tail.Body, TEXT("A growing tail remains occupied and self death keeps the body fixed"));
	const FSnakeModelState Growth = MakeFixture({20, 15}, {{5, 5}, {4, 5}, {3, 5}}, Right, {6, 5});
	Model.LoadFixture(Growth);
	const FSnakeStepResult Ate = Model.Step();
	const FSnakeModelState& Eaten = Model.GetState();
	Group.Expect(Ate.bAte && Eaten.Body.Num() == 4 && Eaten.Body.Last() == Growth.Body.Last() && Eaten.Score == 10 && Eaten.FruitsEaten == 1
		&& Eaten.PreviousBody == Growth.Body, TEXT("Fruit grows by one, retains the tail and adds ten points"));
	Group.Expect(!Eaten.Body.Contains(Eaten.Fruit) && Eaten.Fruit.X >= 0 && Eaten.Fruit.Y >= 0
		&& Eaten.Fruit.X < 20 && Eaten.Fruit.Y < 15 && Eaten.FruitType >= 0 && Eaten.FruitType < 3, TEXT("Fruit respawns on a free grid cell with a valid cosmetic type"));
	FSnakeModel A(42);
	FSnakeModel B(42);
	A.Reset({20, 15});
	B.Reset({20, 15});
	for (int32 Index = 0; Index < 10; ++Index)
	{
		Group.Expect(A.GetState().Fruit == B.GetState().Fruit && A.GetState().FruitType == B.GetState().FruitType,
			TEXT("Equal seeds give the same position and type within Unreal"));
		A.SpawnFruit();
		B.SpawnFruit();
	}
}

void CheckProgress(FFixtureGroup& Group)
{
	FSnakeModel Model(1234);
	Model.LoadFixture(WallFixture());
	const FSnakeStepResult WallAvoided = Model.Step(Up);
	Group.Expect(WallAvoided.bNearMiss && WallAvoided.NearMissCell == FIntPoint(20, 7), TEXT("Turning away from the wall reports the avoided cell"));
	Model.LoadFixture(MakeFixture({20, 15}, {{5, 5}, {4, 5}, {4, 4}, {5, 4}, {6, 4}, {6, 5}, {6, 6}}, Right, {0, 0}));
	const FSnakeStepResult BodyAvoided = Model.Step(Down);
	Group.Expect(BodyAvoided.bNearMiss && BodyAvoided.NearMissCell == FIntPoint(6, 5), TEXT("Turning away from body reports the avoided segment"));
	Model.LoadFixture(GrowthFixture());
	Group.Expect(!Model.Step(Up).bNearMiss, TEXT("Ordinary turns give no near miss"));
	FSnakeModelState WallWithFruit = WallFixture();
	WallWithFruit.Fruit = {19, 6};
	Model.LoadFixture(WallWithFruit);
	const FSnakeStepResult SafeEat = Model.Step(Up);
	Group.Expect(SafeEat.bAte && !SafeEat.bNearMiss, TEXT("Eating suppresses a near miss on the same move"));
	for (int32 Length : {10, 25, 50, 100})
	{
		Model.LoadFixture(GrowthFixture(Length - 1));
		Group.Expect(Model.Step().Milestone == Length, TEXT("Milestone reports the reached snake length"));
	}
	Group.Expect(FSnakeRules::MovesPerSecond(0) == 7.0 && FSnakeRules::MovesPerSecond(2) == 7.0
		&& FSnakeRules::MovesPerSecond(3) == 7.5 && FSnakeRules::MovesPerSecond(6) == 8.0
		&& FSnakeRules::MovesPerSecond(47) == 14.5 && FSnakeRules::MovesPerSecond(48) == 15.0
		&& FSnakeRules::MovesPerSecond(99) == 15.0, TEXT("Speed ramp matches the source thresholds and cap"));
	Model.LoadFixture(GrowthFixture(3, 1));
	Group.Expect(!Model.Step().bSpeedChanged, TEXT("Second fruit has no speed event"));
	Model.LoadFixture(GrowthFixture(3, 2));
	Group.Expect(Model.Step().bSpeedChanged && Model.GetMovesPerSecond() == 7.5, TEXT("Third fruit raises speed and flags the event"));
	FSnakeRun Run(1234);
	int32 NearMisses = 0;
	Run.GetEvents().NearMiss.AddLambda([&NearMisses](FIntPoint) { ++NearMisses; });
	Run.LoadPlayingFixture(MakeFixture({20, 15}, {{19, 12}, {18, 12}, {17, 12}}, Right, {0, 0}));
	Run.RequestTurn(Down);
	Run.Update(Step);
	Group.Expect(NearMisses == 1, TEXT("First danger-avoidance cue fires"));
	Run.Update(Step);
	Run.RequestTurn(Left);
	Run.Update(Step);
	Group.Expect(NearMisses == 1, TEXT("Second near miss within the cooldown is suppressed"));
	for (int32 Index = 0; Index < 18; ++Index)
	{
		Run.Update(Step);
	}
	Run.RequestTurn(Up);
	Run.Update(Step);
	Group.Expect(NearMisses == 2, TEXT("A new near miss fires after the 1.5 second cooldown"));
	Run.LoadPlayingFixture(ClearFixture());
	TArray<FString> ClearEvents;
	Run.GetEvents().FruitEaten.AddLambda([&ClearEvents](FIntPoint, int32) { ClearEvents.Add(TEXT("fruit")); });
	Run.GetEvents().BoardCleared.AddLambda([&ClearEvents] { ClearEvents.Add(TEXT("clear")); });
	Run.GetEvents().StateChanged.AddLambda([&ClearEvents](ESnakeRunState State) { if (State == ESnakeRunState::GameOver) { ClearEvents.Add(TEXT("game-over")); } });
	Run.Update(Step);
	Group.Expect(Run.GetState() == ESnakeRunState::GameOver && Run.WasLastRunPerfect()
		&& Run.GetModel().GetState().Fruit == FSnakeModelState::NoFruit
		&& ClearEvents == TArray<FString>{TEXT("fruit"), TEXT("clear"), TEXT("game-over")}, TEXT("The final fruit clears 3×1 and immediately reports PERFECT in event order"));
}

void CheckTiming(FFixtureGroup& Group)
{
	FSnakeRun Run(1234);
	Run.Start({1280, 720}, 0);
	Run.Tap(true);
	Group.Expect(Run.GetState() == ESnakeRunState::Ready && Run.GetModel().GetState().Score == 0, TEXT("Title tap creates a zero-score Ready run"));
	const double Ready = AdvancePastState(Run, ESnakeRunState::Ready);
	Group.Expect(AtThreshold(Ready, 1.0) && Run.GetState() == ESnakeRunState::Playing, TEXT("Ready lasts one second within one simulated update"));
	Run.Start({1280, 720}, 0);
	Run.Tap(true);
	Run.RequestTurn(Up);
	Group.Expect(Run.GetState() == ESnakeRunState::Playing && Run.GetPendingTurns() == TArray<FIntPoint>{Up}, TEXT("A direction starts Ready immediately and queues the turn"));
	Run.LoadPlayingFixture(MakeFixture({20, 15}, {{10, 7}, {9, 7}, {8, 7}}, Right, {0, 0}));
	Run.RequestTurn(Left);
	Run.RequestTurn(Up);
	Run.RequestTurn(Left);
	Run.RequestTurn(Down);
	Group.Expect(Run.GetPendingTurns() == TArray<FIntPoint>{Up, Left}, TEXT("A reversal and extra command are rejected by the two-turn queue"));
	Run.Update(0.9);
	Group.Expect(Run.GetModel().GetState().Body[0] == FIntPoint(9, 6) && Run.GetPendingTurns().IsEmpty()
		&& FMath::IsNearlyEqual(Run.GetTickAccumulator(), Step), TEXT("A lag spike consumes two ordered ticks and clamps excess time"));
	const TArray<FIntPoint> Before = Run.GetModel().GetState().Body;
	const double Accumulator = Run.GetTickAccumulator();
	Run.LoseFocus();
	Run.Update(0.25);
	Run.Tap(true);
	Group.Expect(Run.GetState() == ESnakeRunState::Paused && Run.GetModel().GetState().Body == Before
		&& Run.GetTickAccumulator() == Accumulator, TEXT("Focus loss pauses without altering body or tick time; ordinary key cannot resume"));
	Run.Tap();
	Group.Expect(Run.GetState() == ESnakeRunState::Playing, TEXT("Pointer tap resumes a paused run"));
	Run.LoadPlayingFixture(WallFixture());
	Run.Update(Step);
	Group.Expect(Run.GetState() == ESnakeRunState::Dying && Run.GetModel().GetState().Body[0] == FIntPoint(19, 7), TEXT("Fatal wall tick enters Dying without moving"));
	const double Dying = AdvancePastState(Run, ESnakeRunState::Dying);
	Group.Expect(AtThreshold(Dying, 1.2) && Run.GetState() == ESnakeRunState::GameOver, TEXT("Dying lasts 1.20 seconds within one update"));
	Run.Tap();
	Group.Expect(Run.GetState() == ESnakeRunState::GameOver, TEXT("Immediate retry is locked"));
	double Retry = -1.0;
	for (int32 Index = 1; Index <= 32; ++Index)
	{
		Run.Update(Frame);
		Run.Tap();
		if (Run.GetState() == ESnakeRunState::Ready)
		{
			Retry = Index * Frame;
			break;
		}
	}
	Group.Expect(AtThreshold(Retry, 0.5), TEXT("Retry unlocks at 0.50 seconds within one update"));
	Group.Observations.Add(FString::Printf(TEXT("Simulated seconds at transition: Ready %.6f, Dying %.6f, retry %.6f"), Ready, Dying, Retry));
}

void CheckInput(FFixtureGroup& Group, ASnakeGameMode& Mode)
{
	FSnakeRun Run(1234);
	Run.Start({1280, 720}, 0);
	FSnakePointerInput Pointer;
	const FInputDeviceId Device = FInputDeviceId::CreateFromInternalId(0);
	const FTouchId Primary(Device, ETouchIndex::Touch1);
	const FTouchId Secondary(Device, ETouchIndex::Touch2);
	Pointer.Touch(Run, Secondary, ETouchType::Began, {0, 0});
	Group.Expect(Run.GetState() == ESnakeRunState::Title, TEXT("Secondary touch cannot start a run"));
	Pointer.PressMouse(Run, {0, 0}, true);
	Group.Expect(Run.GetState() == ESnakeRunState::Title && !Pointer.IsMouseDown(), TEXT("Touch-emulated mouse press is ignored"));
	Pointer.Touch(Run, Primary, ETouchType::Began, {0, 0});
	Group.Expect(Run.GetState() == ESnakeRunState::Ready, TEXT("An actual primary touch starts once"));
	Pointer.PressMouse(Run, {0, 0});
	Group.Expect(!Pointer.IsMouseDown(), TEXT("A simultaneous mouse press cannot duplicate the touch"));
	Pointer.Touch(Run, Primary, ETouchType::Moved, {0, -29});
	Group.Expect(Run.GetState() == ESnakeRunState::Ready, TEXT("29 canvas units do not qualify as a swipe"));
	Pointer.Touch(Run, Primary, ETouchType::Moved, {0, -30});
	Pointer.Touch(Run, Secondary, ETouchType::Moved, {55, -30});
	Pointer.Touch(Run, Primary, ETouchType::Moved, {-30, -30});
	Group.Expect(Run.GetPendingTurns() == TArray<FIntPoint>{Up, Left}, TEXT("A primary L swipe with 30-unit legs turns twice; secondary movement has no effect"));
	Pointer.Touch(Run, Primary, ETouchType::Ended, {-30, -30});
	Run.LoadPlayingFixture(MakeFixture({20, 15}, {{10, 7}, {9, 7}, {8, 7}}, Right, {0, 0}));
	Pointer.PressMouse(Run, {0, 0});
	Pointer.MoveMouse(Run, {-100, 0});
	Pointer.MoveMouse(Run, {-100, -30});
	Pointer.ReleaseMouse();
	Group.Expect(Run.GetPendingTurns() == TArray<FIntPoint>{Up}, TEXT("Mouse swipe re-anchors after a rejected reversal"));
	Run.TogglePause();
	Run.OpenSettings();
	Pointer.PressMouse(Run, {0, 0});
	Pointer.Touch(Run, Primary, ETouchType::Began, {0, 0});
	Pointer.Touch(Run, Primary, ETouchType::Moved, {60, 0});
	Group.Expect(Run.IsSettingsOpen() && Run.GetState() == ESnakeRunState::Paused && !Pointer.IsMouseDown()
		&& Run.GetPendingTurns() == TArray<FIntPoint>{Up}, TEXT("The settings overlay blocks gameplay starts, taps and drags"));

	ASnakePlayerController* Controller = Cast<ASnakePlayerController>(Mode.GetWorld()->GetFirstPlayerController());
	if (!Controller)
	{
		Group.Expect(false, TEXT("Native controller required for mapped-key fixtures"));
		return;
	}
	FSnakeRun& RealRun = Mode.GetRun();
	RealRun.Start({1280, 720}, Mode.GetSaveData().BestScore);
	const auto Key = [&](const FKey& Pressed, EInputEvent Event = IE_Pressed)
	{
		Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Pressed, Event, 1.0f));
	};
	Key(EKeys::O);
	Key(EKeys::SpaceBar);
	Group.Expect(RealRun.IsSettingsOpen() && RealRun.GetState() == ESnakeRunState::Title, TEXT("O opens settings; an ordinary key is consumed"));
	Key(EKeys::Escape);
	Key(EKeys::SpaceBar, IE_Repeat);
	Group.Expect(!RealRun.IsSettingsOpen() && RealRun.GetState() == ESnakeRunState::Title, TEXT("Escape closes settings and an echoed key is ignored"));
	Key(EKeys::SpaceBar);
	Key(EKeys::W);
	Key(EKeys::Left);
	Group.Expect(RealRun.GetState() == ESnakeRunState::Playing && RealRun.GetPendingTurns() == TArray<FIntPoint>{Up, Left},
		TEXT("The native mapping routes a fresh key, WASD and arrows in arrival order"));
	Key(EKeys::P);
	Key(EKeys::O);
	Key(EKeys::P);
	Group.Expect(!RealRun.IsSettingsOpen() && RealRun.GetState() == ESnakeRunState::Paused, TEXT("P pauses play and closes settings without changing the paused state"));
	Key(EKeys::Escape);
	Controller->FlushPressedKeys();
	Group.Expect(RealRun.GetState() == ESnakeRunState::Paused, TEXT("The controller key flush invokes pause on focus loss"));
}

void CheckSaveAndOrientation(FFixtureGroup& Group, ASnakeGameMode& Mode)
{
	FSnakeRun Run(1234);
	Run.Start({1280, 720}, 0);
	Run.ResizeViewport({720, 1280});
	Group.Expect(Run.GetModel().GetState().GridSize == FIntPoint(15, 20) && Run.GetModel().GetState().Direction == Up, TEXT("Title resize selects and resets the portrait board"));
	Run.Tap(true);
	Run.Update(0.20);
	Run.ResizeViewport({1280, 720});
	Group.Expect(Run.GetState() == ESnakeRunState::Ready && Run.GetModel().GetState().GridSize == FIntPoint(20, 15)
		&& Run.GetModel().GetState().Direction == Right && FMath::IsNearlyEqual(Run.GetStateElapsed(), 0.20),
		TEXT("A Ready orientation flip changes the grid and preserves Ready time"));
	Run.RequestTurn(Up);
	const TArray<FIntPoint> Body = Run.GetModel().GetState().Body;
	Run.ResizeViewport({720, 1280});
	Group.Expect(Run.GetState() == ESnakeRunState::Paused && Run.GetModel().GetState().GridSize == FIntPoint(20, 15)
		&& Run.GetModel().GetState().Body == Body, TEXT("A Playing orientation flip pauses and preserves the current run"));

	const auto ReadSave = [] { return Cast<USnakeSaveGame>(UGameplayStatics::LoadGameFromSlot(USnakeSaveGame::SlotName, USnakeSaveGame::UserIndex)); };
	const USnakeSaveGame& Fresh = Mode.GetSaveData();
	Group.Expect(!UGameplayStatics::DoesSaveGameExist(USnakeSaveGame::SlotName, USnakeSaveGame::UserIndex) && Fresh.BestScore == 0
		&& Near(Fresh.MusicVolume, 0.8f) && Near(Fresh.SfxVolume, 0.8f) && Fresh.bScreenShake, TEXT("Fresh isolated profile uses all four source save defaults"));
	FSnakeRun& RealRun = Mode.GetRun();
	RealRun.OpenSettings();
	Mode.SetMusicVolume(0.27f);
	Mode.SetSfxVolume(0.64f);
	Mode.SetScreenShake(false);
	Group.Expect(Near(Fresh.MusicVolume, 0.25f) && Near(Fresh.SfxVolume, 0.65f) && !Fresh.bScreenShake
		&& !UGameplayStatics::DoesSaveGameExist(USnakeSaveGame::SlotName, USnakeSaveGame::UserIndex), TEXT("Settings update immediately at 0.05 steps and persist on close"));
	RealRun.CloseSettings();
	if (const USnakeSaveGame* Saved = ReadSave())
	{
		Group.Expect(Near(Saved->MusicVolume, 0.25f) && Near(Saved->SfxVolume, 0.65f) && !Saved->bScreenShake && Saved->BestScore == 0,
			TEXT("Reloading the serialized slot recovers all options"));
	}
	else
	{
		Group.Expect(false, TEXT("Closing settings writes a loadable slot"));
	}
	const auto EndWithScore = [&](int32 Score)
	{
		RealRun.LoadPlayingFixture(WallFixture(Score));
		RealRun.Update(Step);
		AdvancePastState(RealRun, ESnakeRunState::Dying);
	};
	EndWithScore(10);
	const USnakeSaveGame* Best = ReadSave();
	Group.Expect(Best && Best->BestScore == 10 && RealRun.WasLastRunNewBest(), TEXT("A higher score writes the saved best and announces it"));
	Mode.SetMusicVolume(0.55f);
	EndWithScore(10);
	const USnakeSaveGame* Equal = ReadSave();
	Group.Expect(Equal && Equal->BestScore == 10 && Near(Equal->MusicVolume, 0.25f) && !RealRun.WasLastRunNewBest(),
		TEXT("An equal score leaves the existing slot untouched"));
	EndWithScore(0);
	Group.Expect(RealRun.GetBestScore() == 10 && !RealRun.WasLastRunNewBest(), TEXT("A lower score preserves the best and emits no new-best state"));
}

void CheckBoardLayout(FFixtureGroup& Group)
{
	const FSnakeBoardLayout Landscape = SSnakeBoard::Measure({1280, 720}, {20, 15});
	const FSnakeBoardLayout Portrait = SSnakeBoard::Measure({720, 1280}, {15, 20});
	Group.Expect(Landscape.HudHeight == 80.0 && Landscape.Cell == 39.0 && Landscape.Origin == FVector2D(250.0, 99.0),
		TEXT("Landscape board coordinates match the source fitting formula"));
	Group.Expect(FMath::IsNearlyEqual(Portrait.Scale, 0.5625) && FMath::IsNearlyEqual(Portrait.Cell, 43.875)
		&& Portrait.Origin == FVector2D(30.9375, 218.8125) && Portrait.HudHeight == 45.0, TEXT("Portrait board keeps the source canvas scale and HUD band"));
	for (const FSnakeBoardLayout& Layout : {Landscape, Portrait})
	{
		const bool bLandscape = Layout.Scale == 1.0;
		const FVector2D Limit = bLandscape ? FVector2D(1280, 720) : FVector2D(720, 1280);
		const FVector2D Grid = bLandscape ? FVector2D(20, 15) : FVector2D(15, 20);
		const FVector2D HedgeEnd = Layout.Origin + (Grid + FVector2D(0.5, 0.5)) * Layout.Cell;
		Group.Expect(Layout.Origin.Y >= Layout.HudHeight && Layout.Origin.X - Layout.Cell * 0.5 >= 0
			&& HedgeEnd.X <= Limit.X && HedgeEnd.Y <= Limit.Y, TEXT("The grid and hedge fit the viewport below the reserved HUD row"));
	}
	Group.Observations.Add(TEXT("Measured source-derived geometry in the packaged binary. Rendered art and HUD input are live review items."));
}

const FSnakeAudioDispatch* FindCue(const USnakeAudioSubsystem& Audio, ESnakeAudioCue Cue)
{
	const TArray<FSnakeAudioDispatch>& Trace = Audio.GetDispatchTrace();
	for (int32 Index = Trace.Num() - 1; Index >= 0; --Index)
	{
		if (Trace[Index].Cue == Cue)
		{
			return &Trace[Index];
		}
	}
	return nullptr;
}

void ExpectDelayedCue(FFixtureGroup& Group, const USnakeAudioSubsystem& Audio, ESnakeAudioCue Cue, double At, double Delay, const TCHAR* Label)
{
	const FSnakeAudioDispatch* Trace = FindCue(Audio, Cue);
	Group.Expect(Trace && Trace->bAccepted && FMath::IsNearlyEqual(Trace->DueTime - At, Delay, 1.e-8)
		&& AtThreshold(Trace->DispatchTime - At, Delay), Label);
	if (Trace)
	{
		Group.Observations.Add(FString::Printf(TEXT("%s scheduled %.6f s, dispatched %.6f s"), *Trace->Asset.ToString(),
			Trace->DueTime - At, Trace->DispatchTime - At));
	}
}

void CheckAudio(FFixtureGroup& Group, ASnakeGameMode& Mode, USnakeAudioSubsystem* Audio)
{
	if (!Audio)
	{
		Group.Expect(false, TEXT("The attached audio subsystem is available"));
		return;
	}
	FSnakeRun& Run = Mode.GetRun();
	Audio->Attach(Mode);
	Run.Start({1280, 720}, Mode.GetSaveData().BestScore);
	const FSnakeAudioDispatch* TitleMusic = FindCue(*Audio, ESnakeAudioCue::Music);
	Group.Expect(TitleMusic && TitleMusic->bAccepted && TitleMusic->Asset == TEXT("music_garden_loop") && Audio->IsMusicPlaying()
		&& Audio->IsLowPassEnabled() && USnakeAudioSubsystem::LowPassFrequency == 800.0f, TEXT("Title routes the intended loop through an 800 Hz low-pass"));
	Run.Tap(true);
	Run.RequestTurn(Up);
	Group.Expect(!Audio->IsLowPassEnabled() && FindCue(*Audio, ESnakeAudioCue::UiClick) != nullptr, TEXT("Ready dispatches UI audio and play clears the filter"));
	Run.TogglePause();
	Group.Expect(Audio->IsLowPassEnabled(), TEXT("Pausing enables the music filter"));
	Run.TogglePause();
	Group.Expect(!Audio->IsLowPassEnabled(), TEXT("Resuming clears the filter"));
	Mode.SetMusicVolume(0.0f);
	Mode.SetSfxVolume(0.5f);
	Group.Expect(Audio->GetMusicGain() == 0.0f && Near(Audio->GetSfxGain(), FMath::Pow(10.0f, -4.0f / 20.0f) * 0.5f),
		TEXT("Music mute leaves the independently adjusted SFX gain active"));
	Mode.SetMusicVolume(0.8f);
	Mode.SetSfxVolume(0.0f);
	Group.Expect(Audio->GetSfxGain() == 0.0f && Near(Audio->GetMusicGain(), FMath::Pow(10.0f, -10.0f / 20.0f) * 0.8f),
		TEXT("SFX mute leaves the independently adjusted music gain active"));

	Audio->Advance(1.0);
	Run.LoadPlayingFixture(GrowthFixture(9, 47));
	const double FoodAt = Audio->GetElapsed();
	Run.Update(1.0 / 14.5);
	const FSnakeAudioDispatch* Chomp = FindCue(*Audio, ESnakeAudioCue::Chomp);
	Group.Expect(Chomp && Chomp->bAccepted && Chomp->Asset.ToString().StartsWith(TEXT("sfx_chomp_")), TEXT("Eating dispatches one of three chomp assets"));
	Group.Expect(FindCue(*Audio, ESnakeAudioCue::Milestone) != nullptr && FindCue(*Audio, ESnakeAudioCue::SpeedUp) != nullptr,
		TEXT("The same growth tick routes milestone and speed cues"));
	for (int32 Index = 0; Index < 31; ++Index)
	{
		Audio->Advance(Frame);
	}
	ExpectDelayedCue(Group, *Audio, ESnakeAudioCue::Pop, FoodAt, 0.05, TEXT("Pop dispatches at 0.05 seconds within one update"));
	Group.Expect(Near(Audio->GetMusicPitch(), 1.08f), TEXT("The music pitch reaches the 1.08 cap after the speed tween"));

	Run.LoadPlayingFixture(WallFixture());
	Run.RequestTurn(Up);
	Run.Update(Step);
	Group.Expect(FindCue(*Audio, ESnakeAudioCue::Gasp) != nullptr, TEXT("Near-miss event reaches the gasp route"));
	Run.LoadPlayingFixture(WallFixture());
	const double DeathAt = Audio->GetElapsed();
	Run.Update(Step);
	Group.Expect(!Audio->IsMusicPlaying(), TEXT("Death stops music before the delayed cues"));
	for (int32 Index = 0; Index < 30; ++Index)
	{
		Audio->Advance(Frame);
	}
	ExpectDelayedCue(Group, *Audio, ESnakeAudioCue::Bonk, DeathAt, 0.30, TEXT("Bonk dispatches at 0.30 seconds within one update"));
	ExpectDelayedCue(Group, *Audio, ESnakeAudioCue::SlideDown, DeathAt, 0.45, TEXT("Slide dispatches at 0.45 seconds within one update"));
	AdvancePastState(Run, ESnakeRunState::Dying);
	Group.Expect(FindCue(*Audio, ESnakeAudioCue::GameOver) != nullptr, TEXT("Ordinary game-over jingle is selected"));
	Run.LoadPlayingFixture(WallFixture(Run.GetBestScore() + 10));
	Run.Update(Step);
	AdvancePastState(Run, ESnakeRunState::Dying);
	Group.Expect(FindCue(*Audio, ESnakeAudioCue::NewBest) != nullptr, TEXT("A new best selects its own terminal jingle"));
	FSnakeModelState Perfect = ClearFixture();
	Perfect.Score = Run.GetBestScore();
	Run.LoadPlayingFixture(MoveTemp(Perfect));
	const int32 TraceBeforePerfect = Audio->GetDispatchTrace().Num();
	Run.Update(Step);
	int32 TerminalCues = 0;
	for (int32 Index = TraceBeforePerfect; Index < Audio->GetDispatchTrace().Num(); ++Index)
	{
		TerminalCues += Audio->GetDispatchTrace()[Index].Cue >= ESnakeAudioCue::GameOver;
	}
	Group.Expect(Run.WasLastRunNewBest() && FindCue(*Audio, ESnakeAudioCue::Perfect) != nullptr && TerminalCues == 1,
		TEXT("Perfect takes precedence over a simultaneous new best and emits one terminal jingle"));

	Audio->Attach(Mode);
	Run.Start({1280, 720}, Mode.GetSaveData().BestScore);
	Run.OpenSettings();
	Run.CloseSettings();
	Run.OpenSettings();
	const FSnakeAudioDispatch* Duplicate = FindCue(*Audio, ESnakeAudioCue::UiClick);
	Group.Expect(Audio->GetActiveVoiceCount(ESnakeAudioCue::UiClick) == 2 && Duplicate && !Duplicate->bAccepted,
		TEXT("The third simultaneous UI sound is blocked by the two-per-cue limit"));
	Run.CloseSettings();
	Run.LoadPlayingFixture(GrowthFixture(9, 2));
	Run.Update(Step);
	const FSnakeAudioDispatch* Replacement = FindCue(*Audio, ESnakeAudioCue::SpeedUp);
	Group.Expect(Audio->GetActiveVoiceCount() == 4 && Audio->GetActiveVoiceCount(ESnakeAudioCue::UiClick) == 1
		&& Replacement && Replacement->bAccepted, TEXT("A priority cue displaces one lower-priority effect in the four-voice pool"));
	Group.Observations.Add(TEXT("Recorded scheduling, routing, gains and active-voice policy with audio output disabled."));
}

FString QuoteJson(FString Value)
{
	Value.ReplaceInline(TEXT("\\"), TEXT("\\\\"));
	Value.ReplaceInline(TEXT("\""), TEXT("\\\""));
	Value.ReplaceInline(TEXT("\n"), TEXT("\\n"));
	Value.ReplaceInline(TEXT("\r"), TEXT("\\r"));
	Value.ReplaceInline(TEXT("\t"), TEXT("\\t"));
	return TEXT("\"") + Value + TEXT("\"");
}

FString JsonStrings(const TArray<FString>& Values)
{
	TArray<FString> Encoded;
	Encoded.Reserve(Values.Num());
	for (const FString& Value : Values)
	{
		Encoded.Add(QuoteJson(Value));
	}
	return TEXT("[") + FString::Join(Encoded, TEXT(",")) + TEXT("]");
}

void RunPackagedFixtures(ASnakeGameMode& Mode, const FString& ReportPath)
{
	USnakeAudioSubsystem* Audio = UGameInstance::GetSubsystem<USnakeAudioSubsystem>(Mode.GetGameInstance());
	FFixtureGroup Startup(TEXT("startup-assets")); CheckStartup(Startup, Mode, Audio);
	FFixtureGroup Grid(TEXT("grid-rules")); CheckGrid(Grid);
	FFixtureGroup Progress(TEXT("progress-and-board-clear")); CheckProgress(Progress);
	FFixtureGroup Timing(TEXT("desktop-run-and-timing")); CheckTiming(Timing);
	FFixtureGroup Save(TEXT("orientation-settings-and-best")); CheckSaveAndOrientation(Save, Mode);
	FFixtureGroup Input(TEXT("windows-input-and-gestures")); CheckInput(Input, Mode);
	FFixtureGroup Board(TEXT("board-layout")); CheckBoardLayout(Board);
	FFixtureGroup AudioResult(TEXT("audio-events-and-mix")); CheckAudio(AudioResult, Mode, Audio);
	TArray<FString> Results;
	bool bPassed = true;
	for (const FFixtureGroup* Group : {&Startup, &Grid, &Progress, &Timing, &Input, &Save, &Board, &AudioResult})
	{
		const bool bGroupPassed = Group->Checks > 0 && Group->Failures.IsEmpty();
		bPassed &= bGroupPassed;
		Results.Add(FString::Printf(TEXT("{\"id\":%s,\"checks\":%d,\"passed\":%s,\"failures\":%s,\"observations\":%s}"),
			*QuoteJson(Group->Id), Group->Checks, bGroupPassed ? TEXT("true") : TEXT("false"),
			*JsonStrings(Group->Failures), *JsonStrings(Group->Observations)));
	}
	const FString Report = FString::Printf(TEXT("{\"schema_version\":1,\"passed\":%s,\"groups\":[%s]}\n"),
		bPassed ? TEXT("true") : TEXT("false"), *FString::Join(Results, TEXT(",\n")));
	const bool bWritten = FFileHelper::SaveStringToFile(Report, *ReportPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	if (!bWritten)
	{
		UE_LOG(LogTemp, Error, TEXT("Could not write the Snake fixture results to %s"), *ReportPath);
	}
	FPlatformMisc::RequestExitWithStatus(false, bWritten && bPassed ? 0 : 1, TEXT("Snake packaged migration fixtures"));
}

void LoadRenderedFixture(ASnakeGameMode& Mode, const FString& Name)
{
	FSnakeModelState Fixture;
	if (Name == TEXT("clear")) { Fixture = ClearFixture(); }
	else if (Name == TEXT("milestone")) { Fixture = GrowthFixture(9); }
	else if (Name == TEXT("speed")) { Fixture = GrowthFixture(3, 2); }
	else if (Name == TEXT("death") || Name == TEXT("near-miss")) { Fixture = WallFixture(); }
	else if (Name == TEXT("new-best")) { Fixture = WallFixture(Mode.GetSaveData().BestScore + 10); }
	else if (Name == TEXT("fruit-apple") || Name == TEXT("fruit-cherry") || Name == TEXT("fruit-grapes"))
	{
		Fixture = GrowthFixture();
		Fixture.FruitType = Name == TEXT("fruit-apple") ? 0 : Name == TEXT("fruit-cherry") ? 1 : 2;
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("Unknown Snake migration fixture %s"), *Name);
		return;
	}
	FSnakeRun& Run = Mode.GetRun();
	Run.LoadPlayingFixture(MoveTemp(Fixture));
	if (Name == TEXT("near-miss"))
	{
		Run.RequestTurn(Up);
	}
	Run.TogglePause();
	UE_LOG(LogTemp, Display, TEXT("Loaded rendered Snake fixture %s. Use Escape or P to resume."), *Name);
}
}

void SnakeMigrationTests::HandleStartup(ASnakeGameMode& Mode)
{
	const TCHAR* CommandLine = FCommandLine::Get();
	const bool bRunTests = FParse::Param(CommandLine, TEXT("SnakeMigrationTests"));
	FString Fixture;
	if (!bRunTests && !FParse::Value(CommandLine, TEXT("SnakeMigrationFixture="), Fixture))
	{
		return;
	}
	FString UserDirectory;
	if (!FParse::Value(CommandLine, TEXT("UserDir="), UserDirectory) || FPaths::IsRelative(UserDirectory))
	{
		UE_LOG(LogTemp, Error, TEXT("Snake migration fixtures require an absolute, isolated -UserDir."));
		if (bRunTests) { FPlatformMisc::RequestExitWithStatus(false, 1, TEXT("Snake fixture user directory missing")); }
		return;
	}
	FString SavedDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir());
	FPaths::MakeStandardFilename(UserDirectory);
	FPaths::MakeStandardFilename(SavedDirectory);
	if (!FPaths::IsUnderDirectory(SavedDirectory, UserDirectory))
	{
		UE_LOG(LogTemp, Error, TEXT("Snake migration fixtures could not isolate the native save directory."));
		if (bRunTests) { FPlatformMisc::RequestExitWithStatus(false, 1, TEXT("Snake fixture user directory ineffective")); }
		return;
	}
	if (!bRunTests)
	{
		LoadRenderedFixture(Mode, Fixture);
		return;
	}
	FString ReportPath;
	if (!FParse::Value(CommandLine, TEXT("SnakeMigrationReport="), ReportPath) || FPaths::IsRelative(ReportPath))
	{
		UE_LOG(LogTemp, Error, TEXT("Snake migration tests require an absolute -SnakeMigrationReport."));
		FPlatformMisc::RequestExitWithStatus(false, 1, TEXT("Snake fixture report path missing"));
		return;
	}
	RunPackagedFixtures(Mode, ReportPath);
}
#endif
