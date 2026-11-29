#include "SnakeAudioDirector.h"

#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "SnakePlayerController.h"
#include "SnakeSaveGame.h"
#include "Sound/SoundWave.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogSnakeAudio, Log, All);

namespace
{
	constexpr const TCHAR* AssetNames[] = {TEXT("music_garden_loop"), TEXT("jingle_game_over"),
		TEXT("jingle_new_best"), TEXT("jingle_perfect"), TEXT("sfx_bonk"), TEXT("sfx_chomp_a"),
		TEXT("sfx_chomp_b"), TEXT("sfx_chomp_c"), TEXT("sfx_gasp"), TEXT("sfx_milestone"),
		TEXT("sfx_pop"), TEXT("sfx_slide_down"), TEXT("sfx_speed_up"), TEXT("sfx_ui_click")};
	static_assert(UE_ARRAY_COUNT(AssetNames) == static_cast<int32>(ESnakeAudioCue::Count));
	constexpr float LowPassHz = 800.0f;
	constexpr float MusicBaseDb = -10.0f;
	constexpr float SfxBaseDb = -4.0f;

	float DbToGain(float Db)
	{
		return FMath::Pow(10.0f, Db / 20.0f);
	}

	float ChannelGain(float Level, float BaseDb)
	{
		return Level <= 0.001f ? 0.0f : FMath::Clamp(Level, 0.0f, 1.0f) * DbToGain(BaseDb);
	}

	ESnakeAudioCue EffectGroup(ESnakeAudioCue Cue)
	{
		return Cue == ESnakeAudioCue::ChompB || Cue == ESnakeAudioCue::ChompC ? ESnakeAudioCue::ChompA : Cue;
	}

	int32 EffectPriority(ESnakeAudioCue Group)
	{
		switch (Group)
		{
		case ESnakeAudioCue::Pop: return 1;
		case ESnakeAudioCue::SpeedUp: return 2;
		case ESnakeAudioCue::ChompA: return 3;
		case ESnakeAudioCue::Gasp: return 4;
		case ESnakeAudioCue::Milestone: return 5;
		case ESnakeAudioCue::Bonk:
		case ESnakeAudioCue::Slide: return 7;
		default: return 0;
		}
	}

	UAudioComponent* CreateAudioComponent(ASnakePlayerController& Player)
	{
		UAudioComponent* Component = NewObject<UAudioComponent>(&Player);
		Component->bAutoActivate = false;
		Component->bAutoDestroy = false;
		Component->bAllowSpatialization = false;
		Component->SetUISound(true);
		Component->RegisterComponent();
		return Component;
	}
}

void USnakeAudioDirector::Initialize(ASnakePlayerController& Player)
{
	Owner = &Player;
	Waves.SetNum(static_cast<int32>(ESnakeAudioCue::Count));
	for (int32 Index = 0; Index < Waves.Num(); ++Index)
	{
		const FString Path = AssetPath(static_cast<ESnakeAudioCue>(Index));
		Waves[Index] = LoadObject<USoundWave>(nullptr, *Path);
		if (USoundWave* Wave = Waves[Index])
		{
			Wave->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
		}
		else
		{
			UE_LOG(LogSnakeAudio, Warning, TEXT("Could not load Snake SoundWave %s."), *Path);
		}
	}
	if (USoundWave* Loop = GetWave(ESnakeAudioCue::Music))
	{
		Loop->bLooping = true;
	}

	MusicComponent = CreateAudioComponent(Player);
	JingleComponent = CreateAudioComponent(Player);
	for (int32 Index = 0; Index < EffectVoiceCount; ++Index)
	{
		EffectComponents.Add(CreateAudioComponent(Player));
	}
	const USnakeSaveGame* Save = Player.GetSaveData();
	ApplyVolumes(Save->GetMusicVolume(), Save->GetSfxVolume());

	FSnakeRunController& Run = Player.GetRunController();
	Run.OnRunStarted.AddUObject(this, &USnakeAudioDirector::RunStarted);
	Run.OnFruitEaten.AddUObject(this, &USnakeAudioDirector::FruitEaten);
	Run.OnNearMiss.AddUObject(this, &USnakeAudioDirector::NearMiss);
	Run.OnMilestoneReached.AddUObject(this, &USnakeAudioDirector::MilestoneReached);
	Run.OnSpeedChanged.AddUObject(this, &USnakeAudioDirector::SpeedChanged);
	Run.OnDied.AddUObject(this, &USnakeAudioDirector::Died);
	Run.OnBoardCleared.AddUObject(this, &USnakeAudioDirector::BoardCleared);
	Run.OnStateChanged.AddUObject(this, &USnakeAudioDirector::StateChanged);
	Run.OnSettingsVisibilityChanged.AddUObject(this, &USnakeAudioDirector::SettingsVisibilityChanged);
}

void USnakeAudioDirector::Shutdown()
{
	if (ASnakePlayerController* Player = Owner.Get())
	{
		if (UWorld* World = Player->GetWorld())
		{
			World->GetTimerManager().ClearAllTimersForObject(this);
		}
		FSnakeRunController& Run = Player->GetRunController();
		Run.OnRunStarted.RemoveAll(this);
		Run.OnFruitEaten.RemoveAll(this);
		Run.OnNearMiss.RemoveAll(this);
		Run.OnMilestoneReached.RemoveAll(this);
		Run.OnSpeedChanged.RemoveAll(this);
		Run.OnDied.RemoveAll(this);
		Run.OnBoardCleared.RemoveAll(this);
		Run.OnStateChanged.RemoveAll(this);
		Run.OnSettingsVisibilityChanged.RemoveAll(this);
	}
	for (UAudioComponent* Component : EffectComponents)
	{
		Component->DestroyComponent();
	}
	EffectComponents.Reset();
	MusicComponent->DestroyComponent();
	JingleComponent->DestroyComponent();
	Owner.Reset();
}

void USnakeAudioDirector::Advance(float DeltaSeconds)
{
	if (PitchElapsed < PitchRampSeconds)
	{
		PitchElapsed = FMath::Min(PitchElapsed + DeltaSeconds, PitchRampSeconds);
		CurrentPitch = FMath::Lerp(PitchStart, PitchTarget, PitchElapsed / PitchRampSeconds);
		MusicComponent->SetPitchMultiplier(CurrentPitch);
	}
}

void USnakeAudioDirector::ApplyVolumes(float Music, float Sfx)
{
	MusicGain = ChannelGain(Music, MusicBaseDb);
	SfxGain = ChannelGain(Sfx, SfxBaseDb);
	MusicComponent->SetVolumeMultiplier(MusicGain);
	JingleComponent->SetVolumeMultiplier(MusicGain);
	for (int32 Index = 0; Index < EffectComponents.Num(); ++Index)
	{
		EffectComponents[Index]->SetVolumeMultiplier(SfxGain * EffectVoices[Index].CueGain);
	}
}

void USnakeAudioDirector::PreviewSfx()
{
	PlayEffect(ESnakeAudioCue::Click, -6.0f, 0.03f);
}

FString USnakeAudioDirector::AssetPath(ESnakeAudioCue Cue)
{
	const TCHAR* Name = AssetNames[static_cast<int32>(Cue)];
	return FString::Printf(TEXT("/Game/Snake/Audio/%s.%s"), Name, Name);
}

ESnakeAudioCue USnakeAudioDirector::SelectOutcomeJingle(bool bPerfect, bool bNewBest)
{
	if (bPerfect)
	{
		return ESnakeAudioCue::Perfect;
	}
	return bNewBest ? ESnakeAudioCue::NewBest : ESnakeAudioCue::GameOver;
}

float USnakeAudioDirector::MusicPitchForSpeed(float MovesPerSecond)
{
	return FMath::GetMappedRangeValueClamped(FVector2f(7.0f, 15.0f), FVector2f(1.0f, 1.08f), MovesPerSecond);
}

void USnakeAudioDirector::RunStarted()
{
	JingleComponent->Stop();
	StartMusic();
}

void USnakeAudioDirector::FruitEaten(FIntPoint Cell, int32 FruitType)
{
	const ESnakeAudioCue Chomps[] = {ESnakeAudioCue::ChompA, ESnakeAudioCue::ChompB, ESnakeAudioCue::ChompC};
	PlayEffect(Chomps[FMath::RandHelper(UE_ARRAY_COUNT(Chomps))], 0.0f, 0.08f);
	ScheduleEffect(ESnakeAudioCue::Pop, -12.0f, 0.10f, 0.05f);
}

void USnakeAudioDirector::NearMiss(FIntPoint Cell)
{
	PlayEffect(ESnakeAudioCue::Gasp, -2.0f, 0.05f);
}

void USnakeAudioDirector::MilestoneReached(int32 Length)
{
	PlayEffect(ESnakeAudioCue::Milestone, -2.0f, 0.0f);
}

void USnakeAudioDirector::SpeedChanged(float MovesPerSecond)
{
	PlayEffect(ESnakeAudioCue::SpeedUp, -8.0f, 0.05f);
	PitchStart = CurrentPitch;
	PitchTarget = MusicPitchForSpeed(MovesPerSecond);
	PitchElapsed = 0.0f;
}

void USnakeAudioDirector::Died(ESnakeDeathCause Cause)
{
	MusicComponent->Stop();
	PitchElapsed = PitchRampSeconds;
	ScheduleEffect(ESnakeAudioCue::Bonk, 0.0f, 0.0f, 0.30f);
	ScheduleEffect(ESnakeAudioCue::Slide, -3.0f, 0.0f, 0.45f);
}

void USnakeAudioDirector::BoardCleared()
{
	MusicComponent->Stop();
	PitchElapsed = PitchRampSeconds;
}

void USnakeAudioDirector::StateChanged(ESnakeRunState State)
{
	switch (State)
	{
	case ESnakeRunState::Title:
		SetMusicLowPass(true);
		if (!MusicComponent->IsPlaying())
		{
			StartMusic();
		}
		break;
	case ESnakeRunState::Paused:
		SetMusicLowPass(true);
		break;
	case ESnakeRunState::Ready:
		PreviewSfx();
		SetMusicLowPass(false);
		break;
	case ESnakeRunState::Playing:
		SetMusicLowPass(false);
		break;
	case ESnakeRunState::GameOver:
		if (const ASnakePlayerController* Player = Owner.Get())
		{
			const FSnakeRunController& Run = Player->GetRunController();
			if (USoundWave* Wave = GetWave(SelectOutcomeJingle(Run.WasPerfect(), Run.WasNewBest())))
			{
				JingleComponent->SetSound(Wave);
				JingleComponent->Play();
			}
		}
		break;
	default:
		break;
	}
}

void USnakeAudioDirector::SettingsVisibilityChanged(bool bOpen)
{
	PreviewSfx();
}

void USnakeAudioDirector::StartMusic()
{
	if (USoundWave* Wave = GetWave(ESnakeAudioCue::Music))
	{
		MusicComponent->Stop();
		CurrentPitch = 1.0f;
		PitchElapsed = PitchRampSeconds;
		MusicComponent->SetPitchMultiplier(CurrentPitch);
		MusicComponent->SetSound(Wave);
		MusicComponent->Play();
	}
}

void USnakeAudioDirector::SetMusicLowPass(bool bEnabled)
{
	// The setters update active sounds. The fields are read when playback starts.
	for (UAudioComponent* Component : {MusicComponent.Get(), JingleComponent.Get()})
	{
		Component->bEnableLowPassFilter = bEnabled;
		Component->LowPassFilterFrequency = LowPassHz;
		Component->SetLowPassFilterFrequency(LowPassHz);
		Component->SetLowPassFilterEnabled(bEnabled);
	}
}

void USnakeAudioDirector::PlayEffect(ESnakeAudioCue Cue, float LevelDb, float PitchVariance)
{
	USoundWave* Wave = GetWave(Cue);
	const ESnakeAudioCue Group = EffectGroup(Cue);
	const int32 Voice = Wave ? FindEffectVoice(Group) : INDEX_NONE;
	if (Voice == INDEX_NONE)
	{
		return;
	}
	UAudioComponent* Component = EffectComponents[Voice];
	Component->Stop();
	EffectVoices[Voice] = {Group, DbToGain(LevelDb)};
	Component->SetVolumeMultiplier(SfxGain * EffectVoices[Voice].CueGain);
	Component->SetPitchMultiplier(1.0f + FMath::FRandRange(-PitchVariance, PitchVariance));
	Component->SetSound(Wave);
	Component->Play();
	UE_LOG(LogSnakeAudio, VeryVerbose, TEXT("Queued %s at gain %.3f."),
		AssetNames[static_cast<int32>(Cue)], SfxGain * EffectVoices[Voice].CueGain);
}

void USnakeAudioDirector::ScheduleEffect(ESnakeAudioCue Cue, float LevelDb, float PitchVariance, float Delay)
{
	if (const ASnakePlayerController* Player = Owner.Get())
	{
		FTimerHandle Timer;
		Player->GetWorld()->GetTimerManager().SetTimer(Timer,
			FTimerDelegate::CreateUObject(this, &USnakeAudioDirector::PlayEffect, Cue, LevelDb, PitchVariance), Delay, false);
	}
}

int32 USnakeAudioDirector::FindEffectVoice(ESnakeAudioCue CueGroup) const
{
	int32 FreeVoice = INDEX_NONE;
	int32 ReplaceableVoice = INDEX_NONE;
	int32 LowestPriority = EffectPriority(CueGroup);
	int32 MatchingVoices = 0;
	for (int32 Index = 0; Index < EffectComponents.Num(); ++Index)
	{
		if (!EffectComponents[Index]->IsPlaying())
		{
			if (FreeVoice == INDEX_NONE)
			{
				FreeVoice = Index;
			}
			continue;
		}
		const ESnakeAudioCue Group = EffectVoices[Index].Group;
		MatchingVoices += Group == CueGroup;
		const int32 Priority = EffectPriority(Group);
		if (Priority < LowestPriority)
		{
			ReplaceableVoice = Index;
			LowestPriority = Priority;
		}
	}
	if (MatchingVoices >= 2)
	{
		return INDEX_NONE;
	}
	return FreeVoice == INDEX_NONE ? ReplaceableVoice : FreeVoice;
}

USoundWave* USnakeAudioDirector::GetWave(ESnakeAudioCue Cue) const
{
	return Waves[static_cast<int32>(Cue)];
}
