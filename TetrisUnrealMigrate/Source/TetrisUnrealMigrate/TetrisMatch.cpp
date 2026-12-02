#include "TetrisMatch.h"

#include "Kismet/GameplayStatics.h"
#include "Logging/LogMacros.h"
#include "Math/UnrealMathUtility.h"
#include "TetrisHighScoreSave.h"

DEFINE_LOG_CATEGORY_STATIC(LogTetrisMatch, Log, All);

namespace
{
	const FIntPoint Down(0, 1);
	constexpr int32 SquarePieceId = 1;
	constexpr int64 PointsByClearedLineCount[] = {0, 100, 300, 500, 800};
	const FIntPoint SpawnCells[FTetrisMatch::PieceCount][FTetrisBoardState::ActiveCellCount] = {
		{{4, 1}, {3, 1}, {5, 1}, {6, 1}}, // I
		{{4, 0}, {5, 0}, {4, 1}, {5, 1}}, // O
		{{4, 1}, {3, 1}, {5, 1}, {4, 0}}, // T
		{{4, 1}, {3, 1}, {4, 0}, {5, 0}}, // S
		{{4, 1}, {3, 0}, {4, 0}, {5, 1}}, // Z
		{{4, 1}, {3, 1}, {5, 1}, {3, 0}}, // J
		{{4, 1}, {3, 1}, {5, 1}, {5, 0}}  // L
	};
}

int64 UTetrisHighScoreSave::Load(const FString& SlotName, int32 LocalUserIndex)
{
	const UTetrisHighScoreSave* Saved = Cast<UTetrisHighScoreSave>(
		UGameplayStatics::LoadGameFromSlot(SlotName, LocalUserIndex));
	return Saved ? FMath::Max<int64>(0, Saved->HighScore) : 0;
}

bool UTetrisHighScoreSave::Store(const FString& SlotName, int32 LocalUserIndex, int64 NewHighScore)
{
	UTetrisHighScoreSave* Save = Cast<UTetrisHighScoreSave>(
		UGameplayStatics::CreateSaveGameObject(StaticClass()));
	if (!Save)
	{
		return false;
	}

	Save->HighScore = NewHighScore;
	return UGameplayStatics::SaveGameToSlot(Save, SlotName, LocalUserIndex);
}

FTetrisMatch::FTetrisMatch(const FString& InSaveSlot, int32 InLocalUserIndex)
	: SaveSlot(InSaveSlot)
	, LocalUserIndex(InLocalUserIndex)
{
}

void FTetrisMatch::StartMatch(TOptional<int32> RandomSeed)
{
	if (RandomSeed.IsSet())
	{
		Random.Initialize(RandomSeed.GetValue());
	}
	else
	{
		Random.GenerateNewSeed();
	}

	HighScore = UTetrisHighScoreSave::Load(SaveSlot, LocalUserIndex);
	OnEvent.Broadcast(ETetrisMatchEvent::HighScoreChanged);

	Board.Reset();
	PieceBag.Reset();
	NextPieceId = DrawPieceId();
	ActivePieceId = NoPieceId;
	HeldPieceId = NoPieceId;
	bHoldLocked = false;
	bWaitingForClear = false;
	bFinished = false;
	bPaused = false;
	Score = 0;
	ElapsedSeconds = 0.0;
	HeldHorizontalDirection = 0;
	HorizontalRepeatRemaining = 0.0;
	bSoftDropHeld = false;
	PendingRows.Reset();
	OnEvent.Broadcast(ETetrisMatchEvent::ScoreChanged);
	OnEvent.Broadcast(ETetrisMatchEvent::HoldChanged);
	SpawnNextPiece();
}

void FTetrisMatch::AdvanceTime(double DeltaSeconds)
{
	if (!CanPlay() || DeltaSeconds <= 0.0 || !FMath::IsFinite(DeltaSeconds))
	{
		return;
	}

	ElapsedSeconds += DeltaSeconds;
	UpdateFallInterval();
	ProcessHorizontalRepeat(DeltaSeconds);

	if (!Board.CanMove(Down))
	{
		GroundedTime += DeltaSeconds;
		if (GroundedTime >= LockDelay)
		{
			LockActivePiece();
			return;
		}
	}

	FallTimeRemaining -= DeltaSeconds;
	if (FallTimeRemaining <= 0.0)
	{
		// Like the source timer, dispatch at most one gravity step per frame.
		FallTimeRemaining += FallInterval;
		if (Board.TryMove(Down))
		{
			GroundedTime = 0.0;
			OnEvent.Broadcast(ETetrisMatchEvent::BoardChanged);
		}
	}
}

void FTetrisMatch::SetPaused(bool bInPaused)
{
	if (bFinished || bPaused == bInPaused)
	{
		return;
	}

	bPaused = bInPaused;
	if (bPaused)
	{
		HeldHorizontalDirection = 0;
		bSoftDropHeld = false;
	}
	OnEvent.Broadcast(ETetrisMatchEvent::PauseChanged);
}

void FTetrisMatch::SetHorizontalInput(int32 Direction, bool bPressed)
{
	if (bFinished || bPaused || (Direction != -1 && Direction != 1))
	{
		return;
	}

	if (!bPressed)
	{
		if (HeldHorizontalDirection == Direction)
		{
			HeldHorizontalDirection = 0;
			HorizontalRepeatRemaining = 0.0;
		}
		return;
	}

	if (!bWaitingForClear && HeldHorizontalDirection != Direction)
	{
		HeldHorizontalDirection = Direction;
		HorizontalRepeatRemaining = HorizontalInitialRepeatDelay;
		TryMoveHorizontal(Direction);
	}
}

void FTetrisMatch::SetSoftDropInput(bool bPressed)
{
	if (bFinished || bPaused || (bWaitingForClear && bPressed))
	{
		return;
	}

	bSoftDropHeld = bPressed;
	if (!bWaitingForClear)
	{
		UpdateFallInterval();
	}
}

void FTetrisMatch::RotateClockwise()
{
	if (!CanPlay() || ActivePieceId == SquarePieceId)
	{
		return;
	}

	const bool bWasGrounded = !Board.CanMove(Down);
	if (Board.TryRotateClockwise())
	{
		OnPieceAdjusted(bWasGrounded);
	}
}

void FTetrisMatch::HardDrop()
{
	if (CanPlay())
	{
		Board.HardDrop();
		LockActivePiece();
	}
}

void FTetrisMatch::HoldPiece()
{
	if (!CanPlay() || bHoldLocked || ActivePieceId == NoPieceId)
	{
		return;
	}

	const int32 PreviousHeldPieceId = HeldPieceId;
	bHoldLocked = true;
	HeldPieceId = ActivePieceId;
	if (PreviousHeldPieceId == NoPieceId)
	{
		SpawnNextPiece();
	}
	else
	{
		SpawnPiece(PreviousHeldPieceId);
	}
	OnEvent.Broadcast(ETetrisMatchEvent::HoldChanged);
}

void FTetrisMatch::ConfirmClearAnimation()
{
	if (!bWaitingForClear)
	{
		return;
	}

	Board.ClearRows(PendingRows);
	OnEvent.Broadcast(ETetrisMatchEvent::RowsCleared);
	AddScoreFor(PendingRows.Num());
	PendingRows.Reset();
	bWaitingForClear = false;
	SpawnNextPiece();
}

FTetrisMatchSnapshot FTetrisMatch::GetSnapshot() const
{
	FTetrisMatchSnapshot Snapshot;
	Snapshot.Grid = Board.GetGrid();
	Snapshot.ActiveCells = Board.GetActiveCells();
	Snapshot.PendingRows = PendingRows;
	Snapshot.ActivePieceId = ActivePieceId;
	Snapshot.NextPieceId = NextPieceId;
	Snapshot.HeldPieceId = HeldPieceId;
	Snapshot.DropDistance = Board.GetDropDistance();
	Snapshot.Score = Score;
	Snapshot.HighScore = HighScore;
	Snapshot.FallInterval = FallInterval;
	Snapshot.bHoldLocked = bHoldLocked;
	Snapshot.bWaitingForClear = bWaitingForClear;
	Snapshot.bPaused = bPaused;
	Snapshot.bFinished = bFinished;
	return Snapshot;
}

TConstArrayView<FIntPoint> FTetrisMatch::GetSpawnCells(int32 PieceId)
{
	if (PieceId < 0 || PieceId >= PieceCount)
	{
		return {};
	}
	return {SpawnCells[PieceId], FTetrisBoardState::ActiveCellCount};
}

bool FTetrisMatch::CanPlay() const
{
	return !bFinished && !bWaitingForClear && !bPaused;
}

int32 FTetrisMatch::DrawPieceId()
{
	if (PieceBag.IsEmpty())
	{
		for (int32 PieceId = 0; PieceId < PieceCount; ++PieceId)
		{
			PieceBag.Add(PieceId);
		}
		for (int32 Index = PieceBag.Num() - 1; Index > 0; --Index)
		{
			PieceBag.Swap(Index, Random.RandRange(0, Index));
		}
	}
	return PieceBag.Pop(EAllowShrinking::No);
}

void FTetrisMatch::SpawnNextPiece()
{
	const int32 PieceId = NextPieceId;
	NextPieceId = DrawPieceId();
	OnEvent.Broadcast(ETetrisMatchEvent::NextChanged);
	SpawnPiece(PieceId);
}

void FTetrisMatch::SpawnPiece(int32 PieceId)
{
	if (!Board.SpawnPiece(PieceId, GetSpawnCells(PieceId)))
	{
		bFinished = true;
		OnEvent.Broadcast(ETetrisMatchEvent::MatchFinished);
		return;
	}

	ActivePieceId = PieceId;
	GroundedTime = 0.0;
	LockResetsRemaining = GroundedLockResets;
	UpdateFallInterval();
	FallTimeRemaining = FallInterval;
	OnEvent.Broadcast(ETetrisMatchEvent::BoardChanged);
}

void FTetrisMatch::LockActivePiece()
{
	PendingRows = Board.LockActivePiece();
	ActivePieceId = NoPieceId;
	bHoldLocked = false;
	OnEvent.Broadcast(ETetrisMatchEvent::HoldChanged);
	OnEvent.Broadcast(ETetrisMatchEvent::BoardChanged);

	if (PendingRows.IsEmpty())
	{
		SpawnNextPiece();
		return;
	}

	bWaitingForClear = true;
	OnEvent.Broadcast(ETetrisMatchEvent::RowsPendingClear);
}

void FTetrisMatch::ProcessHorizontalRepeat(double DeltaSeconds)
{
	if (HeldHorizontalDirection == 0)
	{
		return;
	}

	HorizontalRepeatRemaining -= DeltaSeconds;
	while (HorizontalRepeatRemaining <= 0.0)
	{
		TryMoveHorizontal(HeldHorizontalDirection);
		HorizontalRepeatRemaining += HorizontalRepeatInterval;
	}
}

void FTetrisMatch::TryMoveHorizontal(int32 Direction)
{
	const bool bWasGrounded = !Board.CanMove(Down);
	if (Board.TryMove(FIntPoint(Direction, 0)))
	{
		OnPieceAdjusted(bWasGrounded);
	}
}

void FTetrisMatch::OnPieceAdjusted(bool bWasGrounded)
{
	if (bWasGrounded && LockResetsRemaining > 0)
	{
		--LockResetsRemaining;
		GroundedTime = 0.0;
	}
	OnEvent.Broadcast(ETetrisMatchEvent::BoardChanged);
}

void FTetrisMatch::UpdateFallInterval()
{
	const double SpeedSteps = FMath::FloorToDouble(ElapsedSeconds / FallIntervalStepSeconds);
	const double Interval = bSoftDropHeld
		? SoftDropInterval
		: FMath::Max(MinimumFallInterval, InitialFallInterval - SpeedSteps * FallIntervalStep);
	if (!FMath::IsNearlyEqual(FallInterval, Interval))
	{
		FallInterval = Interval;
		FallTimeRemaining = Interval;
	}
}

void FTetrisMatch::AddScoreFor(int32 ClearedLineCount)
{
	if (ClearedLineCount < 1 || ClearedLineCount >= static_cast<int32>(UE_ARRAY_COUNT(PointsByClearedLineCount)))
	{
		return;
	}

	Score += PointsByClearedLineCount[ClearedLineCount];
	OnEvent.Broadcast(ETetrisMatchEvent::ScoreChanged);
	if (Score > HighScore)
	{
		HighScore = Score;
		OnEvent.Broadcast(ETetrisMatchEvent::HighScoreChanged);
		if (!UTetrisHighScoreSave::Store(SaveSlot, LocalUserIndex, HighScore))
		{
			UE_LOG(LogTetrisMatch, Warning, TEXT("Could not save the high score in slot '%s'."), *SaveSlot);
		}
	}
}
