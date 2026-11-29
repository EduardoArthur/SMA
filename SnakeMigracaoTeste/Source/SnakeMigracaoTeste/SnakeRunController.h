#pragma once

#include "Delegates/Delegate.h"
#include "InputCoreTypes.h"
#include "SnakeModel.h"

enum class ESnakeRunState : uint8
{
	Title,
	Ready,
	Playing,
	Paused,
	Dying,
	GameOver
};

class FSnakeRunController
{
public:
	static constexpr double ReadySeconds = 1.0;
	static constexpr double DeathSequenceSeconds = 1.2;
	static constexpr double RetryLockSeconds = 0.5;
	static constexpr double NearMissCooldownSeconds = 1.5;

	FSnakeRunController() = default;
	explicit FSnakeRunController(int32 Seed) : Model(Seed) {}

	void Initialize(FIntPoint InitialViewportSize, int32 InitialBestScore);
	void Advance(double DeltaSeconds);
	void UpdateViewportSize(FIntPoint Size);
	void OnFocusLost();
	bool HandleKeyPressed(const FKey& Key);
	void RequestTurn(FIntPoint Direction);
	void Tap(bool bFromKeyboard = false);
	void TogglePause();
	bool OpenSettings();
	void CloseSettings();

	const FSnakeModel& GetModel() const { return Model; }
	ESnakeRunState GetState() const { return State; }
	double GetStateSeconds() const { return StateSeconds; }
	double GetTickAlpha() const { return TickAlpha; }
	int32 GetBestScore() const { return BestScore; }
	bool IsSettingsOpen() const { return bSettingsOpen; }
	bool WasNewBest() const { return bNewBest; }
	bool WasPerfect() const { return bPerfect; }

	DECLARE_EVENT(FSnakeRunController, FRunStarted);
	DECLARE_EVENT_OneParam(FSnakeRunController, FTurned, FIntPoint);
	DECLARE_EVENT_TwoParams(FSnakeRunController, FFruitEaten, FIntPoint, int32);
	DECLARE_EVENT_OneParam(FSnakeRunController, FScoreChanged, int32);
	DECLARE_EVENT_OneParam(FSnakeRunController, FNearMiss, FIntPoint);
	DECLARE_EVENT_OneParam(FSnakeRunController, FMilestoneReached, int32);
	DECLARE_EVENT_OneParam(FSnakeRunController, FSpeedChanged, float);
	DECLARE_EVENT_OneParam(FSnakeRunController, FDied, ESnakeDeathCause);
	DECLARE_EVENT(FSnakeRunController, FBoardCleared);
	DECLARE_EVENT_OneParam(FSnakeRunController, FNewBest, int32);
	DECLARE_EVENT_OneParam(FSnakeRunController, FStateChanged, ESnakeRunState);
	DECLARE_EVENT_OneParam(FSnakeRunController, FSettingsVisibilityChanged, bool);

	FRunStarted OnRunStarted;
	FTurned OnTurned;
	FFruitEaten OnFruitEaten;
	FScoreChanged OnScoreChanged;
	FNearMiss OnNearMiss;
	FMilestoneReached OnMilestoneReached;
	FSpeedChanged OnSpeedChanged;
	FDied OnDied;
	FBoardCleared OnBoardCleared;
	FNewBest OnNewBest;
	FStateChanged OnStateChanged;
	FSettingsVisibilityChanged OnSettingsVisibilityChanged;

private:
	static constexpr int32 TurnQueueCapacity = 2;

	void EnterState(ESnakeRunState NewState);
	void ResetRun();
	void AdvancePlaying(double DeltaSeconds);
	void Move();

	FSnakeModel Model;
	TArray<FIntPoint, TInlineAllocator<TurnQueueCapacity>> TurnQueue;
	FIntPoint ViewportSize{1280, 720};
	ESnakeRunState State = ESnakeRunState::Title;
	double StateSeconds = 0.0;
	double Accumulator = 0.0;
	double MoveInterval = 0.0;
	double TickAlpha = 0.0;
	double NearMissRemaining = 0.0;
	int32 BestScore = 0;
	bool bSettingsOpen = false;
	bool bNewBest = false;
	bool bPerfect = false;
};
