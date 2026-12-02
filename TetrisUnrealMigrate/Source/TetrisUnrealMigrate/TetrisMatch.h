#pragma once

#include "Containers/UnrealString.h"
#include "Delegates/Delegate.h"
#include "Math/RandomStream.h"
#include "Misc/Optional.h"
#include "TetrisBoardState.h"

enum class ETetrisMatchEvent : uint8
{
	BoardChanged,
	NextChanged,
	HoldChanged,
	ScoreChanged,
	HighScoreChanged,
	RowsPendingClear,
	RowsCleared,
	PauseChanged,
	MatchFinished
};

struct FTetrisMatchSnapshot
{
	FTetrisBoardState::FGrid Grid;
	TArray<FIntPoint> ActiveCells;
	TArray<int32> PendingRows;
	int32 ActivePieceId = FTetrisBoardState::NoPieceId;
	int32 NextPieceId = FTetrisBoardState::NoPieceId;
	int32 HeldPieceId = FTetrisBoardState::NoPieceId;
	int32 DropDistance = 0;
	int64 Score = 0;
	int64 HighScore = 0;
	double FallInterval = 1.0;
	bool bHoldLocked = false;
	bool bWaitingForClear = false;
	bool bPaused = false;
	bool bFinished = true;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnTetrisMatchEvent, ETetrisMatchEvent);

class FTetrisMatch
{
public:
	static constexpr int32 NoPieceId = FTetrisBoardState::NoPieceId;
	static constexpr int32 PieceCount = 7;

	explicit FTetrisMatch(const FString& InSaveSlot = TEXT("TetrisHighScore"), int32 InLocalUserIndex = 0);

	// The owner subscribes before starting and can read a snapshot from each event.
	FOnTetrisMatchEvent OnEvent;

	void StartMatch(TOptional<int32> RandomSeed = {});
	void AdvanceTime(double DeltaSeconds);
	void SetPaused(bool bInPaused);
	void SetHorizontalInput(int32 Direction, bool bPressed);
	void SetSoftDropInput(bool bPressed);
	void RotateClockwise();
	void HardDrop();
	void HoldPiece();
	void ConfirmClearAnimation();

	FTetrisMatchSnapshot GetSnapshot() const;
	static TConstArrayView<FIntPoint> GetSpawnCells(int32 PieceId);

private:
#if !UE_BUILD_SHIPPING
	friend struct FTetrisMatchFixture;
#endif

	static constexpr double InitialFallInterval = 1.0;
	static constexpr double MinimumFallInterval = 0.2;
	static constexpr double FallIntervalStep = 0.1;
	static constexpr double FallIntervalStepSeconds = 30.0;
	static constexpr double HorizontalInitialRepeatDelay = 0.18;
	static constexpr double HorizontalRepeatInterval = 0.08;
	static constexpr double SoftDropInterval = 0.05;
	static constexpr double LockDelay = 0.45;
	static constexpr int32 GroundedLockResets = 5;

	bool CanPlay() const;
	int32 DrawPieceId();
	void SpawnNextPiece();
	void SpawnPiece(int32 PieceId);
	void LockActivePiece();
	void ProcessHorizontalRepeat(double DeltaSeconds);
	void TryMoveHorizontal(int32 Direction);
	void OnPieceAdjusted(bool bWasGrounded);
	void UpdateFallInterval();
	void AddScoreFor(int32 ClearedLineCount);

	const FString SaveSlot;
	const int32 LocalUserIndex;
	FTetrisBoardState Board;
	FRandomStream Random;
	TArray<int32> PieceBag;
	TArray<int32> PendingRows;
	int32 ActivePieceId = NoPieceId;
	int32 NextPieceId = NoPieceId;
	int32 HeldPieceId = NoPieceId;
	int32 HeldHorizontalDirection = 0;
	int32 LockResetsRemaining = 0;
	int64 Score = 0;
	int64 HighScore = 0;
	double ElapsedSeconds = 0.0;
	double HorizontalRepeatRemaining = 0.0;
	double GroundedTime = 0.0;
	double FallInterval = InitialFallInterval;
	double FallTimeRemaining = InitialFallInterval;
	bool bSoftDropHeld = false;
	bool bHoldLocked = false;
	bool bWaitingForClear = false;
	bool bPaused = false;
	bool bFinished = true;
};
