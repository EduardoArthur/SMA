#include "SnakeRun.h"

#include "Math/UnrealMathUtility.h"

void FSnakeRun::Start(FIntPoint InitialViewportSize, int32 InitialBestScore)
{
	if (InitialViewportSize.X > 0 && InitialViewportSize.Y > 0)
	{
		ViewportSize = InitialViewportSize;
	}
	BestScore = InitialBestScore;
	EnterState(ESnakeRunState::Title);
}

void FSnakeRun::Update(double DeltaSeconds)
{
	StateElapsed += DeltaSeconds;
	switch (State)
	{
	case ESnakeRunState::Ready:
		if (StateElapsed >= FSnakeRules::StartDelay)
		{
			EnterState(ESnakeRunState::Playing);
		}
		break;
	case ESnakeRunState::Playing:
		NearMissCooldown = FMath::Max(NearMissCooldown - DeltaSeconds, 0.0);
		RunTicks(DeltaSeconds);
		break;
	case ESnakeRunState::Dying:
		if (StateElapsed >= FSnakeRules::DeathSequence)
		{
			EnterState(ESnakeRunState::GameOver);
		}
		break;
	default:
		break;
	}
}

void FSnakeRun::ResizeViewport(FIntPoint NewSize)
{
	if (NewSize.X <= 0 || NewSize.Y <= 0 || NewSize == ViewportSize)
	{
		return;
	}

	ViewportSize = NewSize;
	const FIntPoint Grid = Model.GetState().GridSize;
	const bool bOrientationChanged = (NewSize.X >= NewSize.Y) != (Grid.X >= Grid.Y);
	if (State == ESnakeRunState::Title || (State == ESnakeRunState::Ready && bOrientationChanged))
	{
		NewRun();
		return;
	}

	Events.BoardLayoutChanged.Broadcast();
	if (State == ESnakeRunState::Playing && bOrientationChanged)
	{
		TogglePause();
	}
}

void FSnakeRun::LoseFocus()
{
	if (State == ESnakeRunState::Playing)
	{
		TogglePause();
	}
}

void FSnakeRun::RequestTurn(FIntPoint Direction)
{
	if (bSettingsOpen || Direction == FIntPoint::ZeroValue)
	{
		return;
	}
	if (State == ESnakeRunState::Title || State == ESnakeRunState::GameOver)
	{
		Tap(true);
		return;
	}
	if (State == ESnakeRunState::Ready)
	{
		EnterState(ESnakeRunState::Playing);
	}
	if (State != ESnakeRunState::Playing)
	{
		return;
	}

	const FIntPoint LastDirection = PendingTurns.IsEmpty() ? Model.GetState().Direction : PendingTurns.Last();
	if (Direction != LastDirection && Direction != LastDirection * -1 && PendingTurns.Num() < FSnakeRules::InputBufferSize)
	{
		PendingTurns.Add(Direction);
	}
}

void FSnakeRun::Tap(bool bFromKey)
{
	if (bSettingsOpen)
	{
		return;
	}
	if (State == ESnakeRunState::Title || (State == ESnakeRunState::GameOver && StateElapsed >= FSnakeRules::GameOverInputLock))
	{
		EnterState(ESnakeRunState::Ready);
	}
	else if (State == ESnakeRunState::Paused && !bFromKey)
	{
		TogglePause();
	}
}

void FSnakeRun::TogglePause()
{
	if (bSettingsOpen)
	{
		return;
	}
	if (State == ESnakeRunState::Playing)
	{
		EnterState(ESnakeRunState::Paused);
	}
	else if (State == ESnakeRunState::Paused)
	{
		EnterState(ESnakeRunState::Playing);
	}
}

bool FSnakeRun::CanOpenSettings() const
{
	return State == ESnakeRunState::Title || State == ESnakeRunState::Paused;
}

void FSnakeRun::OpenSettings()
{
	if (!bSettingsOpen && CanOpenSettings())
	{
		bSettingsOpen = true;
		Events.SettingsVisibilityChanged.Broadcast(true);
	}
}

void FSnakeRun::CloseSettings()
{
	if (bSettingsOpen)
	{
		bSettingsOpen = false;
		Events.SettingsVisibilityChanged.Broadcast(false);
	}
}

void FSnakeRun::EnterState(ESnakeRunState NewState)
{
	const ESnakeRunState PreviousState = State;
	State = NewState;
	StateElapsed = 0.0;
	if (State == ESnakeRunState::Title || State == ESnakeRunState::Ready)
	{
		NewRun();
	}
	else if (State == ESnakeRunState::Playing && PreviousState == ESnakeRunState::Ready)
	{
		Events.RunStarted.Broadcast();
	}
	else if (State == ESnakeRunState::GameOver)
	{
		FinishRun();
	}
	Events.StateChanged.Broadcast(State);
}

void FSnakeRun::NewRun()
{
	Model.Reset(ViewportSize.X >= ViewportSize.Y ? FSnakeRules::GridLandscape : FSnakeRules::GridPortrait);
	PendingTurns.Reset(FSnakeRules::InputBufferSize);
	TickAccumulator = 0.0;
	TickAlpha = 0.0;
	TickInterval = 1.0 / Model.GetMovesPerSecond();
	NearMissCooldown = 0.0;
	bLastRunNewBest = false;
	bLastRunPerfect = false;
	Events.BoardLayoutChanged.Broadcast();
	Events.ScoreChanged.Broadcast(Model.GetState().Score);
}

void FSnakeRun::FinishRun()
{
	const int32 Score = Model.GetState().Score;
	if (Score > BestScore)
	{
		BestScore = Score;
		bLastRunNewBest = true;
		Events.NewBest.Broadcast(Score);
	}
}

void FSnakeRun::RunTicks(double DeltaSeconds)
{
	constexpr int32 MaxTicksPerUpdate = 2;
	TickAccumulator += DeltaSeconds;
	int32 Ticks = 0;
	while (TickAccumulator >= TickInterval && Ticks < MaxTicksPerUpdate)
	{
		TickAccumulator -= TickInterval;
		StepOnce();
		++Ticks;
		if (State != ESnakeRunState::Playing)
		{
			return;
		}
	}
	if (Ticks == MaxTicksPerUpdate)
	{
		TickAccumulator = FMath::Min(TickAccumulator, TickInterval);
	}
	TickAlpha = TickAccumulator / TickInterval;
}

void FSnakeRun::StepOnce()
{
	const int32 EatenType = Model.GetState().FruitType;
	FIntPoint Turn = FIntPoint::ZeroValue;
	if (!PendingTurns.IsEmpty())
	{
		Turn = PendingTurns[0];
		PendingTurns.RemoveAt(0, EAllowShrinking::No);
	}

	const FSnakeStepResult Result = Model.Step(Turn);
	if (Result.bDied)
	{
		Events.Died.Broadcast(Result.DeathCause);
		EnterState(ESnakeRunState::Dying);
		return;
	}

	const FSnakeModelState& ModelState = Model.GetState();
	if (Result.bTurned)
	{
		Events.Turned.Broadcast(ModelState.Direction);
	}
	if (Result.bAte)
	{
		Events.FruitEaten.Broadcast(ModelState.Body[0], EatenType);
		Events.ScoreChanged.Broadcast(ModelState.Score);
	}
	if (Result.bNearMiss && NearMissCooldown <= 0.0)
	{
		Events.NearMiss.Broadcast(Result.NearMissCell);
		NearMissCooldown = FSnakeRules::NearMissCooldown;
	}
	if (Result.Milestone > 0)
	{
		Events.MilestoneReached.Broadcast(Result.Milestone);
	}
	if (Result.bSpeedChanged)
	{
		const double MovesPerSecond = Model.GetMovesPerSecond();
		TickInterval = 1.0 / MovesPerSecond;
		Events.SpeedChanged.Broadcast(MovesPerSecond);
	}
	if (Result.bBoardCleared)
	{
		bLastRunPerfect = true;
		Events.BoardCleared.Broadcast();
		EnterState(ESnakeRunState::GameOver);
	}
}

#if !UE_BUILD_SHIPPING
void FSnakeRun::LoadPlayingFixture(FSnakeModelState Fixture)
{
	CloseSettings();
	EnterState(ESnakeRunState::Ready);
	Model.LoadFixture(MoveTemp(Fixture));
	TickInterval = 1.0 / Model.GetMovesPerSecond();
	Events.BoardLayoutChanged.Broadcast();
	Events.ScoreChanged.Broadcast(Model.GetState().Score);
	EnterState(ESnakeRunState::Playing);
}
#endif
