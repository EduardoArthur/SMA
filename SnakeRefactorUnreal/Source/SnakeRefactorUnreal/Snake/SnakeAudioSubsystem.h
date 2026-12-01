#pragma once

#include "SnakeRun.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "SnakeAudioSubsystem.generated.h"

class ASnakeGameMode;
class UAudioComponent;
class USoundWave;
enum class ESnakeSetting : uint8;

enum class ESnakeAudioCue : uint8
{
	UiClick, Pop, SpeedUp, Chomp, Gasp, Milestone, Bonk, SlideDown,
	Music, GameOver, NewBest, Perfect,
};

struct FSnakeAudioDispatch
{
	ESnakeAudioCue Cue;
	FName Asset;
	double DueTime;
	double DispatchTime;
	int32 VoiceIndex;
	bool bAccepted;
};

UCLASS()
class USnakeAudioSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static constexpr float LowPassFrequency = 800.0f;
	static constexpr float MaximumMusicPitch = 1.08f;
	static constexpr int32 VoiceLimit = 4;
	static constexpr int32 SameCueLimit = 2;

	void Attach(ASnakeGameMode& InGameMode);
	void Detach();
	void Advance(double DeltaSeconds);
	void Deinitialize() override;

	int32 GetLoadedSoundCount() const;
	int32 GetActiveVoiceCount() const;
	int32 GetActiveVoiceCount(ESnakeAudioCue Cue) const;
	bool IsMusicPlaying() const { return bMusicPlaying; }
	bool IsLowPassEnabled() const { return bLowPassEnabled; }
	float GetMusicGain() const { return MusicGain; }
	float GetSfxGain() const { return SfxGain; }
	float GetMusicPitch() const { return MusicPitch; }
	double GetElapsed() const { return Elapsed; }
#if !UE_BUILD_SHIPPING
	const TArray<FSnakeAudioDispatch>& GetDispatchTrace() const { return DispatchTrace; }
#endif

private:
	struct FVoice
	{
		ESnakeAudioCue Cue = ESnakeAudioCue::UiClick;
		double EndTime = 0.0;
		float Gain = 1.0f;
	};
	struct FScheduledCue
	{
		ESnakeAudioCue Cue;
		double Due;
		float Decibels;
		float PitchVariation;
	};

	void OnRunStarted();
	void OnFruitEaten(FIntPoint Cell, int32 Type);
	void OnNearMiss(FIntPoint Cell);
	void OnMilestone(int32 Length);
	void OnSpeedChanged(double MovesPerSecond);
	void OnDied(ESnakeDeathCause Cause);
	void OnStateChanged(ESnakeRunState State);
	void OnSettingsChanged(ESnakeSetting Setting);
	void OnSettingsVisibilityChanged(bool bOpen);
	void ApplyVolumes();
	void SetLowPass(bool bEnabled);
	void PlayMusic();
	void StopMusic();
	void PlayJingle(ESnakeAudioCue Cue);
	void QueueSfx(ESnakeAudioCue Cue, double Delay, float Decibels, float PitchVariation);
	void PlaySfx(ESnakeAudioCue Cue, float Decibels = 0.0f, float PitchVariation = 0.0f);
	void DispatchSfx(const FScheduledCue& Sound);
	USoundWave* SelectSound(ESnakeAudioCue Cue) const;
	void RecordDispatch(ESnakeAudioCue Cue, const USoundWave* Asset, double Due, int32 VoiceIndex, bool bAccepted);

	TWeakObjectPtr<ASnakeGameMode> GameMode;
	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundWave>> Sounds;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAudioComponent>> VoiceComponents;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MusicComponent;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> JingleComponent;

	FVoice Voices[VoiceLimit];
	TArray<FScheduledCue> Scheduled;
#if !UE_BUILD_SHIPPING
	TArray<FSnakeAudioDispatch> DispatchTrace;
#endif
	double Elapsed = 0.0;
	double PitchTweenTime = 0.0;
	float MusicPitch = 1.0f;
	float PitchTweenStart = 1.0f;
	float PitchTweenTarget = 1.0f;
	float MusicGain = 0.0f;
	float SfxGain = 0.0f;
	bool bMusicPlaying = false;
	bool bLowPassEnabled = false;
};
