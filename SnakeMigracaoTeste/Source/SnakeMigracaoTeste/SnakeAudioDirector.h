#pragma once

#include "CoreMinimal.h"
#include "SnakeAudioDirector.generated.h"

class ASnakePlayerController;
class UAudioComponent;
class USoundWave;
enum class ESnakeRunState : uint8;
enum class ESnakeDeathCause : uint8;

enum class ESnakeAudioCue : uint8
{
	Music,
	GameOver,
	NewBest,
	Perfect,
	Bonk,
	ChompA,
	ChompB,
	ChompC,
	Gasp,
	Milestone,
	Pop,
	Slide,
	SpeedUp,
	Click,
	Count
};

UCLASS()
class USnakeAudioDirector : public UObject
{
	GENERATED_BODY()

public:
	void Initialize(ASnakePlayerController& Player);
	void Shutdown();
	void Advance(float DeltaSeconds);
	void ApplyVolumes(float Music, float Sfx);
	void PreviewSfx();

	static FString AssetPath(ESnakeAudioCue Cue);
	static ESnakeAudioCue SelectOutcomeJingle(bool bPerfect, bool bNewBest);
	static float MusicPitchForSpeed(float MovesPerSecond);

private:
	static constexpr int32 EffectVoiceCount = 4;
	static constexpr float PitchRampSeconds = 0.5f;

	struct FEffectVoice
	{
		ESnakeAudioCue Group = ESnakeAudioCue::Count;
		float CueGain = 1.0f;
	};

	void RunStarted();
	void FruitEaten(FIntPoint Cell, int32 FruitType);
	void NearMiss(FIntPoint Cell);
	void MilestoneReached(int32 Length);
	void SpeedChanged(float MovesPerSecond);
	void Died(ESnakeDeathCause Cause);
	void BoardCleared();
	void StateChanged(ESnakeRunState State);
	void SettingsVisibilityChanged(bool bOpen);

	void StartMusic();
	void SetMusicLowPass(bool bEnabled);
	void PlayEffect(ESnakeAudioCue Cue, float LevelDb, float PitchVariance);
	void ScheduleEffect(ESnakeAudioCue Cue, float LevelDb, float PitchVariance, float Delay);
	int32 FindEffectVoice(ESnakeAudioCue CueGroup) const;
	USoundWave* GetWave(ESnakeAudioCue Cue) const;

	TWeakObjectPtr<ASnakePlayerController> Owner;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundWave>> Waves;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MusicComponent;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> JingleComponent;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UAudioComponent>> EffectComponents;

	FEffectVoice EffectVoices[EffectVoiceCount];
	float MusicGain = 0.0f;
	float SfxGain = 0.0f;
	float PitchStart = 1.0f;
	float PitchTarget = 1.0f;
	float CurrentPitch = 1.0f;
	float PitchElapsed = PitchRampSeconds;
};
