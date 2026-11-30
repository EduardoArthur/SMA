#pragma once

#include "CoreMinimal.h"
#include "Delegates/Delegate.h"
#include "SnakeSaveGame.h"
#include "SnakeSimulation.h"

struct FKey;

enum class ESnakeRunState : uint8
{
	Title,
	Ready,
	Playing,
	Paused,
	Dying,
	GameOver,
};

class FSnakeDesktopController
{
public:
	explicit FSnakeDesktopController(FString InSaveSlot = TEXT("SnakeDesktop"), FSnakeConfig InConfig = {},
		TOptional<int32> Seed = {});

	void Initialize(FIntPoint InViewportSize);
	void Tick(double DeltaSeconds);
	bool HandleKeyDown(const FKey& Key, bool bIsRepeat = false);
	void OnFocusLost();
	void SetViewportSize(FIntPoint InViewportSize);
	void RequestTurn(FIntPoint Direction);
	void TogglePause();
	void TapBoard();
	bool OpenSettings();
	bool CloseSettings();
	void SetMusicVolume(float Volume);
	void SetSfxVolume(float Volume);
	void SetScreenShake(bool bEnabled);

	[[nodiscard]] ESnakeRunState GetRunState() const { return RunState; }
	[[nodiscard]] const FSnakeSimulationState& GetSimulationState() const { return Simulation.GetState(); }
	[[nodiscard]] const FSnakeConfig& GetConfig() const { return Simulation.GetConfig(); }
	[[nodiscard]] const FSnakeSaveSettings& GetSettings() const { return Settings; }
	[[nodiscard]] FIntPoint GetViewportSize() const { return ViewportSize; }
	[[nodiscard]] double GetStateTime() const { return StateTime; }
	[[nodiscard]] float GetTickAlpha() const { return TickAlpha; }
	[[nodiscard]] bool IsSettingsOpen() const { return bSettingsOpen; }
	[[nodiscard]] bool WasLastRunNewBest() const { return bLastRunNewBest; }
	[[nodiscard]] bool WasLastRunPerfect() const { return bLastRunPerfect; }

#if UE_BUILD_DEVELOPMENT || WITH_DEV_AUTOMATION_TESTS
	void SetSimulationFixture(FSnakeSimulationState Fixture);
	void StartPerfectFixture();
#endif

	DECLARE_MULTICAST_DELEGATE(FSignal);
	DECLARE_MULTICAST_DELEGATE_OneParam(FStateChanged, ESnakeRunState);
	DECLARE_MULTICAST_DELEGATE_OneParam(FGridSignal, FIntPoint);
	DECLARE_MULTICAST_DELEGATE_OneParam(FCountSignal, int32);
	DECLARE_MULTICAST_DELEGATE_TwoParams(FFruitEaten, FIntPoint, int32);
	DECLARE_MULTICAST_DELEGATE_OneParam(FSpeedChanged, float);
	DECLARE_MULTICAST_DELEGATE_OneParam(FDied, ESnakeDeathCause);
	DECLARE_MULTICAST_DELEGATE_OneParam(FSettingsChanged, const FSnakeSaveSettings&);
	DECLARE_MULTICAST_DELEGATE_OneParam(FSettingsVisibilityChanged, bool);

	FStateChanged OnStateChanged;
	FCountSignal OnScoreChanged;
	FSignal OnRunStarted;
	FGridSignal OnTurned;
	FFruitEaten OnFruitEaten;
	FGridSignal OnNearMiss;
	FCountSignal OnMilestoneReached;
	FSpeedChanged OnSpeedChanged;
	FDied OnDied;
	FSignal OnBoardCleared;
	FCountSignal OnNewBest;
	FGridSignal OnBoardLayoutChanged;
	FSettingsChanged OnSettingsChanged;
	FSettingsVisibilityChanged OnSettingsVisibilityChanged;
	FSignal OnUiClick;

private:
	void ActivateBoard(bool bFromKeyboard);
	void EnterState(ESnakeRunState NewState);
	void ResetRun();
	void ResetRunTiming();
	void RunTicks(double DeltaSeconds);
	void StepOnce();
	void FinishRun();
	void PersistSettings() const;

	FSnakeSimulation Simulation;
	FString SaveSlot;
	FSnakeSaveSettings Settings;
	ESnakeRunState RunState = ESnakeRunState::Title;
	FIntPoint ViewportSize{1280, 720};
	TArray<FIntPoint> TurnBuffer;
	double StateTime = 0.0;
	double MoveAccumulator = 0.0;
	double MoveInterval = 1.0;
	double NearMissTimeRemaining = 0.0;
	float TickAlpha = 0.0f;
	bool bSettingsOpen = false;
	bool bLastRunNewBest = false;
	bool bLastRunPerfect = false;
};
