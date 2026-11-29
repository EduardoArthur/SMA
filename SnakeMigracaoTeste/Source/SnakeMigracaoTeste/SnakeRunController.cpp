#include "SnakeRunController.h"

namespace
{
	bool IsLandscape(FIntPoint Size)
	{
		return Size.X >= Size.Y;
	}
}

void FSnakeRunController::Initialize(FIntPoint InitialViewportSize, int32 InitialBestScore)
{
	if (InitialViewportSize.X > 0 && InitialViewportSize.Y > 0)
	{
		ViewportSize = InitialViewportSize;
	}
	BestScore = InitialBestScore;
	bSettingsOpen = false;
	EnterState(ESnakeRunState::Title);
}

void FSnakeRunController::Advance(double DeltaSeconds)
{
	StateSeconds += DeltaSeconds;
	switch (State)
	{
	case ESnakeRunState::Ready:
		if (StateSeconds >= ReadySeconds)
		{
			EnterState(ESnakeRunState::Playing);
		}
		break;
	case ESnakeRunState::Playing:
		AdvancePlaying(DeltaSeconds);
		break;
	case ESnakeRunState::Dying:
		if (StateSeconds >= DeathSequenceSeconds)
		{
			EnterState(ESnakeRunState::GameOver);
		}
		break;
	default:
		break;
	}
}

void FSnakeRunController::UpdateViewportSize(FIntPoint Size)
{
	if (Size.X <= 0 || Size.Y <= 0 || Size == ViewportSize)
	{
		return;
	}
	ViewportSize = Size;
	const bool bMatchesRunGrid = IsLandscape(ViewportSize) == IsLandscape(Model.GetGridSize());
	if (State == ESnakeRunState::Title || (State == ESnakeRunState::Ready && !bMatchesRunGrid))
	{
		ResetRun();
	}
	else if (State == ESnakeRunState::Playing && !bMatchesRunGrid)
	{
		EnterState(ESnakeRunState::Paused);
	}
}

void FSnakeRunController::OnFocusLost()
{
	if (State == ESnakeRunState::Playing)
	{
		EnterState(ESnakeRunState::Paused);
	}
}

bool FSnakeRunController::HandleKeyPressed(const FKey& Key)
{
	const bool bClick = Key == EKeys::LeftMouseButton;
	if (!Key.IsValid() || Key.IsGamepadKey() || Key.IsTouch() || Key.IsAnalog() || (Key.IsMouseButton() && !bClick))
	{
		return false;
	}
	const bool bPauseKey = Key == EKeys::Escape || Key == EKeys::P;
	if (bSettingsOpen)
	{
		if (bPauseKey || Key == EKeys::O)
		{
			CloseSettings();
		}
		return true;
	}

	if (Key == EKeys::O)
	{
		OpenSettings();
	}
	else if (bPauseKey)
	{
		TogglePause();
	}
	else if (Key == EKeys::Up || Key == EKeys::W)
	{
		RequestTurn(FIntPoint(0, -1));
	}
	else if (Key == EKeys::Down || Key == EKeys::S)
	{
		RequestTurn(FIntPoint(0, 1));
	}
	else if (Key == EKeys::Left || Key == EKeys::A)
	{
		RequestTurn(FIntPoint(-1, 0));
	}
	else if (Key == EKeys::Right || Key == EKeys::D)
	{
		RequestTurn(FIntPoint(1, 0));
	}
	else
	{
		Tap(!bClick);
	}
	return true;
}

void FSnakeRunController::RequestTurn(FIntPoint Direction)
{
	const bool bCardinal = (Direction.X == 0 && (Direction.Y == -1 || Direction.Y == 1))
		|| (Direction.Y == 0 && (Direction.X == -1 || Direction.X == 1));
	if (bSettingsOpen || !bCardinal)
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
	if (State == ESnakeRunState::Playing && TurnQueue.Num() < TurnQueueCapacity)
	{
		const FIntPoint Last = TurnQueue.IsEmpty() ? Model.GetDirection() : TurnQueue.Last();
		if (Direction != Last && Direction != FIntPoint::ZeroValue - Last)
		{
			TurnQueue.Add(Direction);
		}
	}
}

void FSnakeRunController::Tap(bool bFromKeyboard)
{
	if (bSettingsOpen)
	{
		return;
	}
	if (State == ESnakeRunState::Title || (State == ESnakeRunState::GameOver && StateSeconds >= RetryLockSeconds))
	{
		EnterState(ESnakeRunState::Ready);
	}
	else if (State == ESnakeRunState::Paused && !bFromKeyboard)
	{
		TogglePause();
	}
}

void FSnakeRunController::TogglePause()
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

bool FSnakeRunController::OpenSettings()
{
	if (bSettingsOpen || (State != ESnakeRunState::Title && State != ESnakeRunState::Paused))
	{
		return false;
	}
	bSettingsOpen = true;
	OnSettingsVisibilityChanged.Broadcast(true);
	return true;
}

void FSnakeRunController::CloseSettings()
{
	if (bSettingsOpen)
	{
		bSettingsOpen = false;
		OnSettingsVisibilityChanged.Broadcast(false);
	}
}

void FSnakeRunController::EnterState(ESnakeRunState NewState)
{
	const ESnakeRunState PreviousState = State;
	State = NewState;
	StateSeconds = 0.0;
	if (State == ESnakeRunState::Title || State == ESnakeRunState::Ready)
	{
		ResetRun();
	}
	else if (State == ESnakeRunState::Playing && PreviousState == ESnakeRunState::Ready)
	{
		OnRunStarted.Broadcast();
	}
	else if (State == ESnakeRunState::GameOver && Model.GetScore() > BestScore)
	{
		BestScore = Model.GetScore();
		bNewBest = true;
		OnNewBest.Broadcast(BestScore);
	}
	OnStateChanged.Broadcast(State);
}

void FSnakeRunController::ResetRun()
{
	Model.Reset(IsLandscape(ViewportSize) ? FSnakeModel::LandscapeGrid : FSnakeModel::PortraitGrid);
	TurnQueue.Reset();
	Accumulator = 0.0;
	MoveInterval = 1.0 / Model.GetMovesPerSecond();
	TickAlpha = 0.0;
	NearMissRemaining = 0.0;
	bNewBest = false;
	bPerfect = false;
	OnScoreChanged.Broadcast(Model.GetScore());
}

void FSnakeRunController::AdvancePlaying(double DeltaSeconds)
{
	NearMissRemaining = FMath::Max(0.0, NearMissRemaining - DeltaSeconds);
	Accumulator += DeltaSeconds;
	int32 Steps = 0;
	while (Accumulator >= MoveInterval && Steps < 2)
	{
		Accumulator -= MoveInterval;
		Move();
		++Steps;
		if (State != ESnakeRunState::Playing)
		{
			return;
		}
	}
	if (Steps == 2)
	{
		Accumulator = FMath::Min(Accumulator, MoveInterval);
	}
	TickAlpha = Accumulator / MoveInterval;
}

void FSnakeRunController::Move()
{
	FIntPoint Turn = FIntPoint::ZeroValue;
	if (!TurnQueue.IsEmpty())
	{
		Turn = TurnQueue[0];
		TurnQueue.RemoveAt(0, 1, EAllowShrinking::No);
	}
	const int32 PreviousFruitType = Model.GetFruitType();
	const FSnakeStepResult Result = Model.Step(Turn);
	if (Result.DidDie())
	{
		OnDied.Broadcast(Result.DeathCause);
		EnterState(ESnakeRunState::Dying);
		return;
	}
	if (Result.bTurned)
	{
		OnTurned.Broadcast(Model.GetDirection());
	}
	if (Result.bAte)
	{
		OnFruitEaten.Broadcast(Model.GetBody()[0], PreviousFruitType);
		OnScoreChanged.Broadcast(Model.GetScore());
	}
	if (Result.bNearMiss && NearMissRemaining <= 0.0)
	{
		OnNearMiss.Broadcast(Result.NearMissCell);
		NearMissRemaining = NearMissCooldownSeconds;
	}
	if (Result.Milestone > 0)
	{
		OnMilestoneReached.Broadcast(Result.Milestone);
	}
	if (Result.bSpeedChanged)
	{
		const float Speed = Model.GetMovesPerSecond();
		MoveInterval = 1.0 / Speed;
		OnSpeedChanged.Broadcast(Speed);
	}
	if (Result.bBoardCleared)
	{
		bPerfect = true;
		OnBoardCleared.Broadcast();
		EnterState(ESnakeRunState::GameOver);
	}
}
