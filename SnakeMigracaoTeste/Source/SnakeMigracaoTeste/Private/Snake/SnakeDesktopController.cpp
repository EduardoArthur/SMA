#include "SnakeDesktopController.h"

#include "InputCoreTypes.h"

DEFINE_LOG_CATEGORY_STATIC(LogSnakeDesktop, Log, All);

namespace SnakeDesktopInput
{
FIntPoint DirectionForKey(const FKey& Key)
{
	if (Key == EKeys::Up || Key == EKeys::W)
	{
		return {0, -1};
	}
	if (Key == EKeys::Down || Key == EKeys::S)
	{
		return {0, 1};
	}
	if (Key == EKeys::Left || Key == EKeys::A)
	{
		return {-1, 0};
	}
	if (Key == EKeys::Right || Key == EKeys::D)
	{
		return {1, 0};
	}
	return FIntPoint::ZeroValue;
}
}

FSnakeDesktopController::FSnakeDesktopController(FString InSaveSlot, FSnakeConfig InConfig, TOptional<int32> Seed)
	: Simulation(MoveTemp(InConfig), Seed)
	, SaveSlot(MoveTemp(InSaveSlot))
{
}

void FSnakeDesktopController::Initialize(FIntPoint InViewportSize)
{
	if (InViewportSize.X > 0 && InViewportSize.Y > 0)
	{
		ViewportSize = InViewportSize;
	}
	bSettingsOpen = false;
	Settings = USnakeSaveGame::LoadSettings(SaveSlot);
	OnSettingsChanged.Broadcast(Settings);
	EnterState(ESnakeRunState::Title);
}

void FSnakeDesktopController::Tick(double DeltaSeconds)
{
	StateTime += DeltaSeconds;
	const float Elapsed = static_cast<float>(StateTime);
	switch (RunState)
	{
	case ESnakeRunState::Ready:
		if (Elapsed >= GetConfig().StartDelay)
		{
			EnterState(ESnakeRunState::Playing);
		}
		break;
	case ESnakeRunState::Playing:
		NearMissTimeRemaining = FMath::Max(0.0, NearMissTimeRemaining - DeltaSeconds);
		RunTicks(DeltaSeconds);
		break;
	case ESnakeRunState::Dying:
		if (Elapsed >= GetConfig().DeathSequence)
		{
			EnterState(ESnakeRunState::GameOver);
		}
		break;
	default:
		break;
	}
}

bool FSnakeDesktopController::HandleKeyDown(const FKey& Key, bool bIsRepeat)
{
	if (!Key.IsValid())
	{
		return false;
	}
	const bool bPauseKey = Key == EKeys::Escape || Key == EKeys::P;
	const bool bSettingsKey = Key == EKeys::O;
	const bool bMouseButton = Key.IsMouseButton();
	const bool bKeyboardButton = !bMouseButton && Key.IsDigital() && !Key.IsGamepadKey() && !Key.IsTouch()
		&& !Key.IsGesture() && !Key.IsVirtual();
	if (bSettingsOpen)
	{
		if (!bIsRepeat && (bPauseKey || bSettingsKey))
		{
			CloseSettings();
		}
		return bKeyboardButton || bMouseButton;
	}
	if (bIsRepeat)
	{
		return false;
	}
	if (bSettingsKey)
	{
		return OpenSettings();
	}
	if (bPauseKey)
	{
		TogglePause();
		return true;
	}
	if (Key == EKeys::LeftMouseButton)
	{
		TapBoard();
		return true;
	}
	if (!bKeyboardButton)
	{
		return false;
	}

	const FIntPoint Direction = SnakeDesktopInput::DirectionForKey(Key);
	if (Direction != FIntPoint::ZeroValue)
	{
		RequestTurn(Direction);
	}
	else
	{
		ActivateBoard(true);
	}
	return true;
}

void FSnakeDesktopController::OnFocusLost()
{
	if (RunState == ESnakeRunState::Playing)
	{
		EnterState(ESnakeRunState::Paused);
	}
}

void FSnakeDesktopController::SetViewportSize(FIntPoint InViewportSize)
{
	if (InViewportSize == ViewportSize || InViewportSize.X <= 0 || InViewportSize.Y <= 0)
	{
		return;
	}
	ViewportSize = InViewportSize;
	const FIntPoint GridSize = GetSimulationState().GridSize;
	const bool bViewportLandscape = ViewportSize.X >= ViewportSize.Y;
	const bool bGridLandscape = GridSize.X >= GridSize.Y;
	const bool bOrientationChanged = bViewportLandscape != bGridLandscape;
	if (RunState == ESnakeRunState::Title || (RunState == ESnakeRunState::Ready && bOrientationChanged))
	{
		ResetRun();
		return;
	}

	OnBoardLayoutChanged.Broadcast(GridSize);
	if (RunState == ESnakeRunState::Playing && bOrientationChanged)
	{
		EnterState(ESnakeRunState::Paused);
	}
}

void FSnakeDesktopController::RequestTurn(FIntPoint Direction)
{
	if (bSettingsOpen || FMath::Abs(Direction.X) + FMath::Abs(Direction.Y) != 1)
	{
		return;
	}
	if (RunState == ESnakeRunState::Title || RunState == ESnakeRunState::GameOver)
	{
		ActivateBoard(true);
		return;
	}
	if (RunState == ESnakeRunState::Ready)
	{
		EnterState(ESnakeRunState::Playing);
	}
	if (RunState != ESnakeRunState::Playing)
	{
		return;
	}

	// Compare with the last queued direction so a two-turn sequence can be planned before the next tick.
	const FIntPoint LastDirection = TurnBuffer.IsEmpty() ? GetSimulationState().Direction : TurnBuffer.Last();
	if (Direction != LastDirection && Direction != LastDirection * -1 && TurnBuffer.Num() < GetConfig().InputBufferSize)
	{
		TurnBuffer.Add(Direction);
	}
}

void FSnakeDesktopController::TogglePause()
{
	if (bSettingsOpen)
	{
		return;
	}
	if (RunState == ESnakeRunState::Playing)
	{
		EnterState(ESnakeRunState::Paused);
	}
	else if (RunState == ESnakeRunState::Paused)
	{
		EnterState(ESnakeRunState::Playing);
	}
}

void FSnakeDesktopController::TapBoard()
{
	ActivateBoard(false);
}

void FSnakeDesktopController::ActivateBoard(bool bFromKeyboard)
{
	if (bSettingsOpen)
	{
		return;
	}
	if (RunState == ESnakeRunState::Title || (RunState == ESnakeRunState::GameOver
		&& static_cast<float>(StateTime) >= GetConfig().GameOverInputLock))
	{
		EnterState(ESnakeRunState::Ready);
	}
	else if (RunState == ESnakeRunState::Paused && !bFromKeyboard)
	{
		EnterState(ESnakeRunState::Playing);
	}
}

bool FSnakeDesktopController::OpenSettings()
{
	if (bSettingsOpen || (RunState != ESnakeRunState::Title && RunState != ESnakeRunState::Paused))
	{
		return false;
	}
	OnUiClick.Broadcast();
	bSettingsOpen = true;
	OnSettingsVisibilityChanged.Broadcast(true);
	return true;
}

bool FSnakeDesktopController::CloseSettings()
{
	if (!bSettingsOpen)
	{
		return false;
	}
	OnUiClick.Broadcast();
	PersistSettings();
	bSettingsOpen = false;
	OnSettingsVisibilityChanged.Broadcast(false);
	return true;
}

void FSnakeDesktopController::SetMusicVolume(float Volume)
{
	if (!bSettingsOpen || !FMath::IsFinite(Volume))
	{
		return;
	}
	const float ClampedVolume = FMath::Clamp(Volume, 0.0f, 1.0f);
	if (Settings.MusicVolume != ClampedVolume)
	{
		Settings.MusicVolume = ClampedVolume;
		OnSettingsChanged.Broadcast(Settings);
	}
}

void FSnakeDesktopController::SetSfxVolume(float Volume)
{
	if (!bSettingsOpen || !FMath::IsFinite(Volume))
	{
		return;
	}
	const float ClampedVolume = FMath::Clamp(Volume, 0.0f, 1.0f);
	if (Settings.SfxVolume != ClampedVolume)
	{
		Settings.SfxVolume = ClampedVolume;
		OnSettingsChanged.Broadcast(Settings);
		OnUiClick.Broadcast();
	}
}

void FSnakeDesktopController::SetScreenShake(bool bEnabled)
{
	if (bSettingsOpen && Settings.bScreenShake != bEnabled)
	{
		Settings.bScreenShake = bEnabled;
		OnSettingsChanged.Broadcast(Settings);
	}
}

void FSnakeDesktopController::EnterState(ESnakeRunState NewState)
{
	const ESnakeRunState Previous = RunState;
	RunState = NewState;
	StateTime = 0.0;
	switch (NewState)
	{
	case ESnakeRunState::Title:
	case ESnakeRunState::Ready:
		ResetRun();
		break;
	case ESnakeRunState::Playing:
		if (Previous == ESnakeRunState::Ready)
		{
			OnRunStarted.Broadcast();
		}
		break;
	case ESnakeRunState::GameOver:
		FinishRun();
		break;
	default:
		break;
	}
	OnStateChanged.Broadcast(NewState);
}

void FSnakeDesktopController::ResetRun()
{
	const FSnakeConfig& Config = GetConfig();
	Simulation.Reset(ViewportSize.X >= ViewportSize.Y ? Config.LandscapeGrid : Config.PortraitGrid);
	bLastRunNewBest = false;
	bLastRunPerfect = false;
	ResetRunTiming();
	OnBoardLayoutChanged.Broadcast(GetSimulationState().GridSize);
	OnScoreChanged.Broadcast(GetSimulationState().Score);
}

void FSnakeDesktopController::ResetRunTiming()
{
	TurnBuffer.Reset(GetConfig().InputBufferSize);
	MoveAccumulator = 0.0;
	MoveInterval = 1.0 / Simulation.MovesPerSecond();
	NearMissTimeRemaining = 0.0;
	TickAlpha = 0.0f;
}

void FSnakeDesktopController::RunTicks(double DeltaSeconds)
{
	constexpr int32 MaxTicksPerUpdate = 2;
	MoveAccumulator += DeltaSeconds;
	int32 Ticks = 0;
	while (MoveAccumulator >= MoveInterval && Ticks < MaxTicksPerUpdate)
	{
		MoveAccumulator -= MoveInterval;
		StepOnce();
		++Ticks;
		if (RunState != ESnakeRunState::Playing)
		{
			return;
		}
	}
	if (Ticks == MaxTicksPerUpdate)
	{
		// Retain at most one tick of accumulated time after a hitch.
		MoveAccumulator = FMath::Min(MoveAccumulator, MoveInterval);
	}
	TickAlpha = static_cast<float>(MoveAccumulator / MoveInterval);
}

void FSnakeDesktopController::StepOnce()
{
	FIntPoint Turn = FIntPoint::ZeroValue;
	if (!TurnBuffer.IsEmpty())
	{
		Turn = TurnBuffer[0];
		TurnBuffer.RemoveAt(0, 1, EAllowShrinking::No);
	}
	const int32 EatenFruitType = GetSimulationState().FruitType;
	const FSnakeStepResult Result = Simulation.Step(Turn);
	if (Result.Died())
	{
		OnDied.Broadcast(Result.DeathCause);
		EnterState(ESnakeRunState::Dying);
		return;
	}

	const FSnakeSimulationState& State = GetSimulationState();
	if (Result.bTurned)
	{
		OnTurned.Broadcast(State.Direction);
	}
	if (Result.bAte)
	{
		OnFruitEaten.Broadcast(State.Body[0], EatenFruitType);
		OnScoreChanged.Broadcast(State.Score);
	}
	if (Result.bNearMiss && NearMissTimeRemaining <= 0.0)
	{
		OnNearMiss.Broadcast(Result.NearMissCell);
		NearMissTimeRemaining = GetConfig().NearMissCooldown;
	}
	if (Result.Milestone > 0)
	{
		OnMilestoneReached.Broadcast(Result.Milestone);
	}
	if (Result.bSpeedChanged)
	{
		const float Speed = Simulation.MovesPerSecond();
		MoveInterval = 1.0 / Speed;
		OnSpeedChanged.Broadcast(Speed);
	}
	if (Result.bBoardCleared)
	{
		bLastRunPerfect = true;
		OnBoardCleared.Broadcast();
		EnterState(ESnakeRunState::GameOver);
	}
}

void FSnakeDesktopController::FinishRun()
{
	const int32 Score = GetSimulationState().Score;
	if (Score > Settings.BestScore)
	{
		Settings.BestScore = Score;
		PersistSettings();
		bLastRunNewBest = true;
		OnNewBest.Broadcast(Score);
	}
}

void FSnakeDesktopController::PersistSettings() const
{
	if (!USnakeSaveGame::SaveSettings(SaveSlot, Settings))
	{
		UE_LOG(LogSnakeDesktop, Warning, TEXT("Could not save Snake settings to slot '%s'."), *SaveSlot);
	}
}

#if UE_BUILD_DEVELOPMENT || WITH_DEV_AUTOMATION_TESTS
void FSnakeDesktopController::SetSimulationFixture(FSnakeSimulationState Fixture)
{
	Simulation.SetFixture(MoveTemp(Fixture));
	ResetRunTiming();
	OnBoardLayoutChanged.Broadcast(GetSimulationState().GridSize);
	OnScoreChanged.Broadcast(GetSimulationState().Score);
}

void FSnakeDesktopController::StartPerfectFixture()
{
	if (bSettingsOpen)
	{
		return;
	}
	EnterState(ESnakeRunState::Ready);
	FSnakeSimulationState Fixture;
	Fixture.GridSize = FIntPoint(3, 1);
	Fixture.Body = {{1, 0}, {0, 0}};
	Fixture.Direction = FIntPoint(1, 0);
	Fixture.Fruit = FIntPoint(2, 0);
	SetSimulationFixture(MoveTemp(Fixture));
	EnterState(ESnakeRunState::Playing);
}
#endif
