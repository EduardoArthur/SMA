#include "SnakeAudioSubsystem.h"

#include "Components/AudioComponent.h"
#include "Math/UnrealMathUtility.h"
#include "SnakeGameMode.h"
#include "SnakeSaveGame.h"
#include "Sound/SoundWave.h"

namespace
{
struct FSoundBinding
{
	ESnakeAudioCue Cue;
	const TCHAR* Path;
};

constexpr FSoundBinding SoundBindings[] = {
	{ESnakeAudioCue::Chomp, TEXT("/Game/Snake/Audio/Sfx/sfx_chomp_a.sfx_chomp_a")},
	{ESnakeAudioCue::Chomp, TEXT("/Game/Snake/Audio/Sfx/sfx_chomp_b.sfx_chomp_b")},
	{ESnakeAudioCue::Chomp, TEXT("/Game/Snake/Audio/Sfx/sfx_chomp_c.sfx_chomp_c")},
	{ESnakeAudioCue::Gasp, TEXT("/Game/Snake/Audio/Sfx/sfx_gasp.sfx_gasp")},
	{ESnakeAudioCue::Bonk, TEXT("/Game/Snake/Audio/Sfx/sfx_bonk.sfx_bonk")},
	{ESnakeAudioCue::SlideDown, TEXT("/Game/Snake/Audio/Sfx/sfx_slide_down.sfx_slide_down")},
	{ESnakeAudioCue::Milestone, TEXT("/Game/Snake/Audio/Sfx/sfx_milestone.sfx_milestone")},
	{ESnakeAudioCue::SpeedUp, TEXT("/Game/Snake/Audio/Sfx/sfx_speed_up.sfx_speed_up")},
	{ESnakeAudioCue::UiClick, TEXT("/Game/Snake/Audio/Sfx/sfx_ui_click.sfx_ui_click")},
	{ESnakeAudioCue::Pop, TEXT("/Game/Snake/Audio/Sfx/sfx_pop.sfx_pop")},
	{ESnakeAudioCue::Music, TEXT("/Game/Snake/Audio/Music/music_garden_loop.music_garden_loop")},
	{ESnakeAudioCue::GameOver, TEXT("/Game/Snake/Audio/Music/jingle_game_over.jingle_game_over")},
	{ESnakeAudioCue::NewBest, TEXT("/Game/Snake/Audio/Music/jingle_new_best.jingle_new_best")},
	{ESnakeAudioCue::Perfect, TEXT("/Game/Snake/Audio/Music/jingle_perfect.jingle_perfect")},
};

constexpr int32 SfxPriorities[] = {0, 1, 2, 3, 4, 5, 7, 7};
constexpr double PitchTweenDuration = 0.5;

int32 PriorityOf(ESnakeAudioCue Cue)
{
	return SfxPriorities[static_cast<int32>(Cue)];
}

float LinearGain(float Decibels)
{
	return FMath::Pow(10.0f, Decibels / 20.0f);
}

UAudioComponent* MakeAudioComponent(ASnakeGameMode& Owner)
{
	UAudioComponent* Component = NewObject<UAudioComponent>(&Owner);
	Component->SetAutoActivate(false);
	Component->bAutoDestroy = false;
	Component->bAllowSpatialization = false;
	Component->SetUISound(true);
	Component->RegisterComponentWithWorld(Owner.GetWorld());
	return Component;
}
}

void USnakeAudioSubsystem::Attach(ASnakeGameMode& InGameMode)
{
	Detach();
	GameMode = &InGameMode;
	Sounds.Reserve(UE_ARRAY_COUNT(SoundBindings));
	for (const FSoundBinding& Binding : SoundBindings)
	{
		USoundWave* Sound = LoadObject<USoundWave>(nullptr, Binding.Path);
		if (Sound)
		{
			Sound->bLooping = Binding.Cue == ESnakeAudioCue::Music;
		}
		Sounds.Add(Sound);
	}
	VoiceComponents.Reserve(VoiceLimit);
	for (int32 Index = 0; Index < VoiceLimit; ++Index)
	{
		VoiceComponents.Add(MakeAudioComponent(InGameMode));
	}
	MusicComponent = MakeAudioComponent(InGameMode);
	JingleComponent = MakeAudioComponent(InGameMode);
	Elapsed = 0.0;
	ApplyVolumes();
	SetLowPass(false);
#if !UE_BUILD_SHIPPING
	DispatchTrace.Reset();
#endif

	FSnakeRunEvents& Events = InGameMode.GetRun().GetEvents();
	Events.RunStarted.AddUObject(this, &USnakeAudioSubsystem::OnRunStarted);
	Events.FruitEaten.AddUObject(this, &USnakeAudioSubsystem::OnFruitEaten);
	Events.NearMiss.AddUObject(this, &USnakeAudioSubsystem::OnNearMiss);
	Events.MilestoneReached.AddUObject(this, &USnakeAudioSubsystem::OnMilestone);
	Events.SpeedChanged.AddUObject(this, &USnakeAudioSubsystem::OnSpeedChanged);
	Events.Died.AddUObject(this, &USnakeAudioSubsystem::OnDied);
	Events.BoardCleared.AddUObject(this, &USnakeAudioSubsystem::StopMusic);
	Events.StateChanged.AddUObject(this, &USnakeAudioSubsystem::OnStateChanged);
	Events.SettingsVisibilityChanged.AddUObject(this, &USnakeAudioSubsystem::OnSettingsVisibilityChanged);
	InGameMode.OnSettingsChanged().AddUObject(this, &USnakeAudioSubsystem::OnSettingsChanged);
}

void USnakeAudioSubsystem::Detach()
{
	if (ASnakeGameMode* Mode = GameMode.Get())
	{
		FSnakeRunEvents& Events = Mode->GetRun().GetEvents();
		Events.RunStarted.RemoveAll(this);
		Events.FruitEaten.RemoveAll(this);
		Events.NearMiss.RemoveAll(this);
		Events.MilestoneReached.RemoveAll(this);
		Events.SpeedChanged.RemoveAll(this);
		Events.Died.RemoveAll(this);
		Events.BoardCleared.RemoveAll(this);
		Events.StateChanged.RemoveAll(this);
		Events.SettingsVisibilityChanged.RemoveAll(this);
		Mode->OnSettingsChanged().RemoveAll(this);
	}
	GameMode.Reset();
	for (UAudioComponent* Component : VoiceComponents)
	{
		if (IsValid(Component))
		{
			Component->DestroyComponent();
		}
	}
	if (IsValid(MusicComponent))
	{
		MusicComponent->DestroyComponent();
	}
	if (IsValid(JingleComponent))
	{
		JingleComponent->DestroyComponent();
	}
	MusicComponent = nullptr;
	JingleComponent = nullptr;
	bMusicPlaying = false;
	MusicPitch = 1.0f;
	PitchTweenTime = 0.0;
	Scheduled.Reset();
	Sounds.Reset();
	VoiceComponents.Reset();
	for (FVoice& Voice : Voices)
	{
		Voice = FVoice{};
	}
}

void USnakeAudioSubsystem::Deinitialize()
{
	Detach();
	Super::Deinitialize();
}

void USnakeAudioSubsystem::Advance(double DeltaSeconds)
{
	Elapsed += DeltaSeconds;
	while (!Scheduled.IsEmpty() && Scheduled[0].Due <= Elapsed)
	{
		const FScheduledCue Cue = Scheduled[0];
		Scheduled.RemoveAt(0, EAllowShrinking::No);
		DispatchSfx(Cue);
	}
	if (PitchTweenTime > 0.0 && MusicComponent)
	{
		PitchTweenTime = FMath::Max(PitchTweenTime - DeltaSeconds, 0.0);
		MusicPitch = FMath::Lerp(PitchTweenStart, PitchTweenTarget, static_cast<float>(1.0 - PitchTweenTime / PitchTweenDuration));
		MusicComponent->SetPitchMultiplier(MusicPitch);
	}
}

int32 USnakeAudioSubsystem::GetLoadedSoundCount() const
{
	int32 Loaded = 0;
	for (const USoundWave* Wave : Sounds)
	{
		Loaded += Wave != nullptr;
	}
	return Loaded;
}

int32 USnakeAudioSubsystem::GetActiveVoiceCount() const
{
	int32 Active = 0;
	for (const FVoice& Voice : Voices)
	{
		Active += Voice.EndTime > Elapsed;
	}
	return Active;
}

int32 USnakeAudioSubsystem::GetActiveVoiceCount(ESnakeAudioCue Cue) const
{
	int32 Active = 0;
	for (const FVoice& Voice : Voices)
	{
		Active += Voice.EndTime > Elapsed && Voice.Cue == Cue;
	}
	return Active;
}

void USnakeAudioSubsystem::OnRunStarted()
{
	JingleComponent->Stop();
	PlayMusic();
}

void USnakeAudioSubsystem::OnFruitEaten(FIntPoint Cell, int32 Type)
{
	PlaySfx(ESnakeAudioCue::Chomp, 0.0f, 0.08f);
	QueueSfx(ESnakeAudioCue::Pop, 0.05, -12.0f, 0.1f);
}

void USnakeAudioSubsystem::OnNearMiss(FIntPoint Cell)
{
	PlaySfx(ESnakeAudioCue::Gasp, -2.0f, 0.05f);
}

void USnakeAudioSubsystem::OnMilestone(int32 Length)
{
	PlaySfx(ESnakeAudioCue::Milestone, -2.0f);
}

void USnakeAudioSubsystem::OnSpeedChanged(double MovesPerSecond)
{
	PlaySfx(ESnakeAudioCue::SpeedUp, -8.0f, 0.05f);
	const double SpeedAlpha = FMath::Clamp((MovesPerSecond - FSnakeRules::SpeedStart) / (FSnakeRules::SpeedCap - FSnakeRules::SpeedStart), 0.0, 1.0);
	PitchTweenStart = MusicPitch;
	PitchTweenTarget = FMath::Lerp(1.0f, MaximumMusicPitch, static_cast<float>(SpeedAlpha));
	PitchTweenTime = PitchTweenDuration;
}

void USnakeAudioSubsystem::OnDied(ESnakeDeathCause Cause)
{
	StopMusic();
	QueueSfx(ESnakeAudioCue::Bonk, FSnakeRules::DeathFreeze, 0.0f, 0.0f);
	QueueSfx(ESnakeAudioCue::SlideDown, 0.45, -3.0f, 0.0f);
}

void USnakeAudioSubsystem::OnStateChanged(ESnakeRunState State)
{
	switch (State)
	{
	case ESnakeRunState::Title:
		SetLowPass(true);
		if (!bMusicPlaying)
		{
			PlayMusic();
		}
		break;
	case ESnakeRunState::Paused:
		SetLowPass(true);
		break;
	case ESnakeRunState::Ready:
		PlaySfx(ESnakeAudioCue::UiClick, -6.0f, 0.03f);
		SetLowPass(false);
		break;
	case ESnakeRunState::Playing:
		SetLowPass(false);
		break;
	case ESnakeRunState::GameOver:
		if (const ASnakeGameMode* Mode = GameMode.Get())
		{
			const FSnakeRun& Run = Mode->GetRun();
			PlayJingle(Run.WasLastRunPerfect() ? ESnakeAudioCue::Perfect
				: Run.WasLastRunNewBest() ? ESnakeAudioCue::NewBest : ESnakeAudioCue::GameOver);
		}
		break;
	default:
		break;
	}
}

void USnakeAudioSubsystem::OnSettingsChanged(ESnakeSetting Setting)
{
	if (Setting == ESnakeSetting::ScreenShake)
	{
		return;
	}
	ApplyVolumes();
	if (Setting == ESnakeSetting::SfxVolume)
	{
		PlaySfx(ESnakeAudioCue::UiClick, -6.0f, 0.03f);
	}
}

void USnakeAudioSubsystem::OnSettingsVisibilityChanged(bool bOpen)
{
	PlaySfx(ESnakeAudioCue::UiClick, -6.0f, 0.03f);
}

void USnakeAudioSubsystem::ApplyVolumes()
{
	const USnakeSaveGame& Save = GameMode->GetSaveData();
	MusicGain = Save.MusicVolume <= 0.001f ? 0.0f : LinearGain(-10.0f) * Save.MusicVolume;
	SfxGain = Save.SfxVolume <= 0.001f ? 0.0f : LinearGain(-4.0f) * Save.SfxVolume;
	MusicComponent->SetVolumeMultiplier(MusicGain);
	JingleComponent->SetVolumeMultiplier(MusicGain);
	for (int32 Index = 0; Index < VoiceComponents.Num(); ++Index)
	{
		VoiceComponents[Index]->SetVolumeMultiplier(Voices[Index].Gain * SfxGain);
	}
}

void USnakeAudioSubsystem::SetLowPass(bool bEnabled)
{
	bLowPassEnabled = bEnabled;
	for (UAudioComponent* Component : {MusicComponent.Get(), JingleComponent.Get()})
	{
		Component->SetLowPassFilterFrequency(LowPassFrequency);
		Component->SetLowPassFilterEnabled(bEnabled);
	}
}

void USnakeAudioSubsystem::PlayMusic()
{
	USoundWave* Sound = SelectSound(ESnakeAudioCue::Music);
	RecordDispatch(ESnakeAudioCue::Music, Sound, Elapsed, INDEX_NONE, Sound != nullptr);
	if (Sound)
	{
		MusicComponent->Stop();
		MusicComponent->SetSound(Sound);
		PitchTweenTime = 0.0;
		MusicPitch = 1.0f;
		MusicComponent->SetPitchMultiplier(MusicPitch);
		MusicComponent->Play();
		bMusicPlaying = true;
	}
}

void USnakeAudioSubsystem::StopMusic()
{
	PitchTweenTime = 0.0;
	MusicComponent->Stop();
	bMusicPlaying = false;
}

void USnakeAudioSubsystem::PlayJingle(ESnakeAudioCue Cue)
{
	USoundWave* Sound = SelectSound(Cue);
	RecordDispatch(Cue, Sound, Elapsed, INDEX_NONE, Sound != nullptr);
	if (Sound)
	{
		JingleComponent->Stop();
		JingleComponent->SetSound(Sound);
		JingleComponent->Play();
	}
}

void USnakeAudioSubsystem::QueueSfx(ESnakeAudioCue Cue, double Delay, float Decibels, float PitchVariation)
{
	Scheduled.Add({Cue, Elapsed + Delay, Decibels, PitchVariation});
	Scheduled.StableSort([](const FScheduledCue& A, const FScheduledCue& B) { return A.Due < B.Due; });
}

void USnakeAudioSubsystem::PlaySfx(ESnakeAudioCue Cue, float Decibels, float PitchVariation)
{
	DispatchSfx({Cue, Elapsed, Decibels, PitchVariation});
}

void USnakeAudioSubsystem::DispatchSfx(const FScheduledCue& Sound)
{
	if (GetActiveVoiceCount(Sound.Cue) >= SameCueLimit)
	{
		RecordDispatch(Sound.Cue, nullptr, Sound.Due, INDEX_NONE, false);
		return;
	}
	int32 Available = INDEX_NONE;
	int32 Replacement = INDEX_NONE;
	int32 LowestPriority = PriorityOf(Sound.Cue);
	for (int32 Index = 0; Index < VoiceLimit; ++Index)
	{
		if (Voices[Index].EndTime <= Elapsed)
		{
			Available = Index;
			break;
		}
		const int32 Priority = PriorityOf(Voices[Index].Cue);
		if (Priority < LowestPriority)
		{
			LowestPriority = Priority;
			Replacement = Index;
		}
	}
	const int32 Index = Available != INDEX_NONE ? Available : Replacement;
	USoundWave* Wave = Index != INDEX_NONE ? SelectSound(Sound.Cue) : nullptr;
	RecordDispatch(Sound.Cue, Wave, Sound.Due, Index, Wave != nullptr);
	if (Wave)
	{
		const float Pitch = 1.0f + FMath::FRandRange(-Sound.PitchVariation, Sound.PitchVariation);
		const float Gain = LinearGain(Sound.Decibels);
		Voices[Index] = {Sound.Cue, Elapsed + Wave->GetDuration() / Pitch, Gain};
		UAudioComponent* Component = VoiceComponents[Index];
		Component->Stop();
		Component->SetSound(Wave);
		Component->SetVolumeMultiplier(SfxGain * Gain);
		Component->SetPitchMultiplier(Pitch);
		Component->Play();
	}
}

USoundWave* USnakeAudioSubsystem::SelectSound(ESnakeAudioCue Cue) const
{
	TArray<USoundWave*, TInlineAllocator<3>> Variants;
	for (int32 Index = 0; Index < Sounds.Num(); ++Index)
	{
		if (SoundBindings[Index].Cue == Cue && Sounds[Index])
		{
			Variants.Add(Sounds[Index]);
		}
	}
	return Variants.IsEmpty() ? nullptr : Variants[FMath::RandHelper(Variants.Num())];
}

void USnakeAudioSubsystem::RecordDispatch(ESnakeAudioCue Cue, const USoundWave* Asset, double Due, int32 VoiceIndex, bool bAccepted)
{
#if !UE_BUILD_SHIPPING
	constexpr int32 TraceLimit = 128;
	if (DispatchTrace.Num() == TraceLimit)
	{
		DispatchTrace.RemoveAt(0, EAllowShrinking::No);
	}
	DispatchTrace.Add({Cue, Asset ? Asset->GetFName() : NAME_None, Due, Elapsed, VoiceIndex, bAccepted});
#endif
}
