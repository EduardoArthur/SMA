#pragma once

#include "Delegates/Delegate.h"
#include "SnakeModel.h"

enum class ESnakeRunState : uint8
{
	Title,
	Ready,
	Playing,
	Paused,
	Dying,
	GameOver,
};

class FSnakeRun;

struct FSnakeRunEvents
{
	DECLARE_EVENT(FSnakeRun, FRunStarted);
	DECLARE_EVENT_OneParam(FSnakeRun, FTurned, FIntPoint);
	DECLARE_EVENT_TwoParams(FSnakeRun, FFruitEaten, FIntPoint, int32);
	DECLARE_EVENT_OneParam(FSnakeRun, FNearMiss, FIntPoint);
	DECLARE_EVENT_OneParam(FSnakeRun, FMilestoneReached, int32);
	DECLARE_EVENT_OneParam(FSnakeRun, FSpeedChanged, double);
	DECLARE_EVENT_OneParam(FSnakeRun, FDied, ESnakeDeathCause);
	DECLARE_EVENT(FSnakeRun, FBoardCleared);
	DECLARE_EVENT_OneParam(FSnakeRun, FNewBest, int32);
	DECLARE_EVENT_OneParam(FSnakeRun, FScoreChanged, int32);
	DECLARE_EVENT_OneParam(FSnakeRun, FStateChanged, ESnakeRunState);
	DECLARE_EVENT(FSnakeRun, FBoardLayoutChanged);
	DECLARE_EVENT_OneParam(FSnakeRun, FSettingsVisibilityChanged, bool);

	FRunStarted RunStarted;
	FTurned Turned;
	FFruitEaten FruitEaten;
	FNearMiss NearMiss;
	FMilestoneReached MilestoneReached;
	FSpeedChanged SpeedChanged;
	FDied Died;
	FBoardCleared BoardCleared;
	FNewBest NewBest;
	FScoreChanged ScoreChanged;
	FStateChanged StateChanged;
	FBoardLayoutChanged BoardLayoutChanged;
	FSettingsVisibilityChanged SettingsVisibilityChanged;
};

class FSnakeRun
{
public:
	inline static const FIntPoint ReferenceViewportSize{1280, 720};

	FSnakeRun() = default;
	explicit FSnakeRun(int32 Seed) : Model(Seed) {}

	void Start(FIntPoint InitialViewportSize, int32 InitialBestScore);
	void Update(double DeltaSeconds);
	void ResizeViewport(FIntPoint NewSize);
	void LoseFocus();
	void RequestTurn(FIntPoint Direction);
	void Tap(bool bFromKey = false);
	void TogglePause();
	void OpenSettings();
	void CloseSettings();

	FSnakeRunEvents& GetEvents() { return Events; }
	const FSnakeModel& GetModel() const { return Model; }
	ESnakeRunState GetState() const { return State; }
	FIntPoint GetViewportSize() const { return ViewportSize; }
	double GetStateElapsed() const { return StateElapsed; }
	double GetTickAccumulator() const { return TickAccumulator; }
	double GetTickAlpha() const { return TickAlpha; }
	const TArray<FIntPoint>& GetPendingTurns() const { return PendingTurns; }
	int32 GetBestScore() const { return BestScore; }
	bool WasLastRunNewBest() const { return bLastRunNewBest; }
	bool WasLastRunPerfect() const { return bLastRunPerfect; }
	bool IsSettingsOpen() const { return bSettingsOpen; }
	bool CanOpenSettings() const;

#if !UE_BUILD_SHIPPING
	void LoadPlayingFixture(FSnakeModelState Fixture);
#endif

private:
	void EnterState(ESnakeRunState NewState);
	void NewRun();
	void FinishRun();
	void RunTicks(double DeltaSeconds);
	void StepOnce();

	FSnakeModel Model;
	FSnakeRunEvents Events;
	ESnakeRunState State = ESnakeRunState::Title;
	FIntPoint ViewportSize = ReferenceViewportSize;
	TArray<FIntPoint> PendingTurns;
	double StateElapsed = 0.0;
	double TickInterval = 1.0;
	double TickAccumulator = 0.0;
	double TickAlpha = 0.0;
	double NearMissCooldown = 0.0;
	int32 BestScore = 0;
	bool bLastRunNewBest = false;
	bool bLastRunPerfect = false;
	bool bSettingsOpen = false;
};
