#include "SnakeAudioPresenter.h"

#include "SnakeDesktopController.h"

#include "AudioDefines.h"
#include "Components/AudioComponent.h"
#include "GameFramework/Actor.h"
#include "Sound/SoundCue.h"
#include "Sound/SoundNodeWavePlayer.h"
#include "Sound/SoundWave.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectGlobals.h"

DEFINE_LOG_CATEGORY_STATIC(LogSnakeAudio, Log, All);

namespace SnakeAudio
{
namespace
{
using ECue = ESnakeAudioCue;

constexpr int32 VoiceCount = 4;
constexpr int32 MaxCopiesPerEffect = 2;
constexpr float MusicBaseDb = -10.0f;
constexpr float EffectsBaseDb = -4.0f;
constexpr float LowPassFrequency = 800.0f;
constexpr float MusicPitchLimit = 1.08f;
constexpr float PitchTweenDuration = 0.5f;

constexpr FSoundBinding Bindings[] =
{
	{ECue::UiClick, TEXT("/Game/Snake/Audio/sfx_ui_click.sfx_ui_click")},
	{ECue::Pop, TEXT("/Game/Snake/Audio/sfx_pop.sfx_pop")},
	{ECue::SpeedUp, TEXT("/Game/Snake/Audio/sfx_speed_up.sfx_speed_up")},
	{ECue::Chomp, TEXT("/Game/Snake/Audio/sfx_chomp_a.sfx_chomp_a")},
	{ECue::Chomp, TEXT("/Game/Snake/Audio/sfx_chomp_b.sfx_chomp_b")},
	{ECue::Chomp, TEXT("/Game/Snake/Audio/sfx_chomp_c.sfx_chomp_c")},
	{ECue::Gasp, TEXT("/Game/Snake/Audio/sfx_gasp.sfx_gasp")},
	{ECue::Milestone, TEXT("/Game/Snake/Audio/sfx_milestone.sfx_milestone")},
	{ECue::Bonk, TEXT("/Game/Snake/Audio/sfx_bonk.sfx_bonk")},
	{ECue::SlideDown, TEXT("/Game/Snake/Audio/sfx_slide_down.sfx_slide_down")},
	{ECue::Music, TEXT("/Game/Snake/Audio/music_garden_loop.music_garden_loop")},
	{ECue::GameOver, TEXT("/Game/Snake/Audio/jingle_game_over.jingle_game_over")},
	{ECue::NewBest, TEXT("/Game/Snake/Audio/jingle_new_best.jingle_new_best")},
	{ECue::Perfect, TEXT("/Game/Snake/Audio/jingle_perfect.jingle_perfect")},
};

int32 Priority(ECue Cue)
{
	switch (Cue)
	{
	case ECue::UiClick:   return 0;
	case ECue::Pop:       return 1;
	case ECue::SpeedUp:   return 2;
	case ECue::Chomp:     return 3;
	case ECue::Gasp:      return 4;
	case ECue::Milestone: return 5;
	case ECue::Bonk:
	case ECue::SlideDown: return 7;
	default:             return INDEX_NONE;
	}
}

float Gain(float Slider, float Decibels)
{
	return Slider > 0.001f ? FMath::Min(1.0f, Slider) * FMath::Pow(10.0f, Decibels / 20.0f) : 0.0f;
}

UAudioComponent* CreateChannel(AActor& Owner)
{
	UAudioComponent* Channel = NewObject<UAudioComponent>(&Owner, NAME_None, RF_Transient);
	Channel->bAutoActivate = false;
	Channel->bAutoDestroy = false;
	Channel->bAllowSpatialization = false;
	Channel->bIsUISound = true;
	Channel->bStopWhenOwnerDestroyed = true;
	Channel->RegisterComponent();
	return Channel;
}

void DestroyChannel(TStrongObjectPtr<UAudioComponent>& Channel)
{
	if (UAudioComponent* Component = Channel.Get(); IsValid(Component))
	{
		Component->Stop();
		Component->DestroyComponent();
	}
	Channel.Reset();
}

void SetMusicFilter(UAudioComponent& Channel, bool bEnabled)
{
	Channel.SetLowPassFilterFrequency(LowPassFrequency);
	Channel.SetLowPassFilterEnabled(bEnabled);
}
}

TConstArrayView<FSoundBinding> SoundBindings()
{
	return MakeArrayView(Bindings);
}

const FSoundBinding* SelectSound(ECue Cue, const FRandomStream& Random)
{
	TArray<const FSoundBinding*, TInlineAllocator<3>> Choices;
	for (const FSoundBinding& Binding : Bindings)
	{
		if (Binding.Cue == Cue)
		{
			Choices.Add(&Binding);
		}
	}
	return Choices.IsEmpty() ? nullptr : Choices[Random.RandHelper(Choices.Num())];
}

int32 SelectVoiceSlot(TConstArrayView<FVoiceState> Voices, ECue Cue)
{
	int32 LowestPriority = Priority(Cue);
	if (LowestPriority == INDEX_NONE)
	{
		return INDEX_NONE;
	}

	int32 FirstFree = INDEX_NONE;
	int32 Replacement = INDEX_NONE;
	int32 Copies = 0;
	for (int32 Index = 0; Index < FMath::Min(VoiceCount, Voices.Num()); ++Index)
	{
		const FVoiceState& Voice = Voices[Index];
		if (!Voice.bActive)
		{
			if (FirstFree == INDEX_NONE)
			{
				FirstFree = Index;
			}
			continue;
		}
		if (Voice.Cue == Cue && ++Copies >= MaxCopiesPerEffect)
		{
			return INDEX_NONE;
		}
		const int32 CurrentPriority = Priority(Voice.Cue);
		if (CurrentPriority < LowestPriority)
		{
			Replacement = Index;
			LowestPriority = CurrentPriority;
		}
	}
	return FirstFree != INDEX_NONE ? FirstFree : Replacement;
}

float MusicGain(float Slider)
{
	return Gain(Slider, MusicBaseDb);
}

float EffectGain(float Slider, float RelativeDb)
{
	return Gain(Slider, EffectsBaseDb + RelativeDb);
}

ECue ResultJingle(bool bPerfect, bool bNewBest)
{
	if (bPerfect)
	{
		return ECue::Perfect;
	}
	return bNewBest ? ECue::NewBest : ECue::GameOver;
}
}

struct FSnakeAudioPresenter::FRuntimeAudio
{
	using ECue = ESnakeAudioCue;

	struct FVoice
	{
		TStrongObjectPtr<UAudioComponent> Channel;
		ECue Cue = ECue::UiClick;
		float RelativeDb = 0.0f;
	};

	struct FPendingEffect
	{
		double PlayAt;
		ECue Cue;
		float RelativeDb;
		float PitchVariation;
	};

	explicit FRuntimeAudio(const TSharedRef<FSnakeDesktopController>& InController)
		: Controller(InController)
	{
		Random.GenerateNewSeed();
	}

	~FRuntimeAudio()
	{
		if (const TSharedPtr<FSnakeDesktopController> Game = Controller.Pin())
		{
			Game->OnRunStarted.RemoveAll(this);
			Game->OnFruitEaten.RemoveAll(this);
			Game->OnNearMiss.RemoveAll(this);
			Game->OnMilestoneReached.RemoveAll(this);
			Game->OnSpeedChanged.RemoveAll(this);
			Game->OnDied.RemoveAll(this);
			Game->OnBoardCleared.RemoveAll(this);
			Game->OnStateChanged.RemoveAll(this);
			Game->OnSettingsChanged.RemoveAll(this);
			Game->OnUiClick.RemoveAll(this);
		}
		for (FVoice& Voice : Voices)
		{
			SnakeAudio::DestroyChannel(Voice.Channel);
		}
		SnakeAudio::DestroyChannel(Jingle);
		SnakeAudio::DestroyChannel(Music);
	}

	bool Initialize(AActor& Owner, FSnakeDesktopController& Game)
	{
		for (const SnakeAudio::FSoundBinding& Binding : SnakeAudio::SoundBindings())
		{
			USoundWave* Wave = LoadObject<USoundWave>(nullptr, Binding.ObjectPath);
			if (!Wave)
			{
				UE_LOG(LogSnakeAudio, Error, TEXT("Missing Snake SoundWave %s"), Binding.ObjectPath);
				return false;
			}
			Sounds.Emplace(Wave);
		}

		Music.Reset(SnakeAudio::CreateChannel(Owner));
		Jingle.Reset(SnakeAudio::CreateChannel(Owner));
		for (FVoice& Voice : Voices)
		{
			Voice.Channel.Reset(SnakeAudio::CreateChannel(Owner));
		}

		// Loop through a transient cue so the SoundWave package can be reused as imported.
		USoundCue* Loop = NewObject<USoundCue>(Music.Get(), NAME_None, RF_Transient);
		USoundNodeWavePlayer* Player = NewObject<USoundNodeWavePlayer>(Loop, NAME_None, RF_Transient);
		Player->SetSoundWave(Sound(ECue::Music));
		Player->bLooping = true;
		Loop->FirstNode = Player;
		Loop->VolumeMultiplier = 1.0f;
		Loop->PitchMultiplier = 1.0f;
		Loop->Duration = INDEFINITELY_LOOPING_DURATION;
		Loop->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
		Music->SetSound(Loop);

		Game.OnRunStarted.AddRaw(this, &FRuntimeAudio::OnRunStarted);
		Game.OnFruitEaten.AddRaw(this, &FRuntimeAudio::OnFruitEaten);
		Game.OnNearMiss.AddRaw(this, &FRuntimeAudio::OnNearMiss);
		Game.OnMilestoneReached.AddRaw(this, &FRuntimeAudio::OnMilestoneReached);
		Game.OnSpeedChanged.AddRaw(this, &FRuntimeAudio::OnSpeedChanged);
		Game.OnDied.AddRaw(this, &FRuntimeAudio::OnDied);
		Game.OnBoardCleared.AddRaw(this, &FRuntimeAudio::StopMusic);
		Game.OnStateChanged.AddRaw(this, &FRuntimeAudio::OnStateChanged);
		Game.OnSettingsChanged.AddRaw(this, &FRuntimeAudio::ApplySettings);
		Game.OnUiClick.AddRaw(this, &FRuntimeAudio::OnUiClick);
		ApplySettings(Game.GetSettings());
		if (Game.GetRunState() == ESnakeRunState::Playing || Game.GetRunState() == ESnakeRunState::Paused)
		{
			StartMusic();
		}
		OnStateChanged(Game.GetRunState());
		return true;
	}

	void Tick(float DeltaSeconds)
	{
		Clock += DeltaSeconds;
		for (int32 Index = 0; Index < PendingEffects.Num();)
		{
			if (const FPendingEffect Effect = PendingEffects[Index]; Effect.PlayAt <= Clock)
			{
				PendingEffects.RemoveAt(Index, 1, EAllowShrinking::No);
				PlayEffect(Effect.Cue, Effect.RelativeDb, Effect.PitchVariation);
			}
			else
			{
				++Index;
			}
		}

		if (PitchElapsed < SnakeAudio::PitchTweenDuration)
		{
			PitchElapsed = FMath::Min(PitchElapsed + DeltaSeconds, SnakeAudio::PitchTweenDuration);
			CurrentPitch = FMath::Lerp(StartPitch, TargetPitch, PitchElapsed / SnakeAudio::PitchTweenDuration);
			if (IsValid(Music.Get()))
			{
				Music->SetPitchMultiplier(CurrentPitch);
			}
		}
	}

private:
	USoundWave* Sound(ECue Cue) const
	{
		const SnakeAudio::FSoundBinding* Binding = SnakeAudio::SelectSound(Cue, Random);
		return Binding ? Sounds[static_cast<int32>(Binding - SnakeAudio::SoundBindings().GetData())].Get() : nullptr;
	}

	void PlayEffect(ECue Cue, float RelativeDb = 0.0f, float PitchVariation = 0.0f)
	{
		SnakeAudio::FVoiceState States[SnakeAudio::VoiceCount];
		for (int32 Index = 0; Index < SnakeAudio::VoiceCount; ++Index)
		{
			const FVoice& Voice = Voices[Index];
			States[Index] = {Voice.Cue, IsValid(Voice.Channel.Get()) && Voice.Channel->IsPlaying()};
		}

		const int32 Slot = SnakeAudio::SelectVoiceSlot(MakeArrayView(States), Cue);
		if (Slot == INDEX_NONE)
		{
			return;
		}
		FVoice& Voice = Voices[Slot];
		USoundWave* Wave = Sound(Cue);
		if (!Wave || !IsValid(Voice.Channel.Get()))
		{
			return;
		}
		Voice.Cue = Cue;
		Voice.RelativeDb = RelativeDb;
		Voice.Channel->Stop();
		Voice.Channel->SetSound(Wave);
		Voice.Channel->SetVolumeMultiplier(SnakeAudio::EffectGain(EffectsVolume, RelativeDb));
		Voice.Channel->SetPitchMultiplier(1.0f + Random.FRandRange(-PitchVariation, PitchVariation));
		Voice.Channel->Play();
	}

	void StartMusic()
	{
		StopMusic();
		CurrentPitch = 1.0f;
		if (IsValid(Music.Get()))
		{
			Music->SetPitchMultiplier(CurrentPitch);
			Music->Play();
		}
	}

	void StopMusic()
	{
		PitchElapsed = SnakeAudio::PitchTweenDuration;
		if (IsValid(Music.Get()))
		{
			Music->Stop();
		}
	}

	void ApplySettings(const FSnakeSaveSettings& Settings)
	{
		EffectsVolume = Settings.SfxVolume;
		const float Gain = SnakeAudio::MusicGain(Settings.MusicVolume);
		if (IsValid(Music.Get()))
		{
			Music->SetVolumeMultiplier(Gain);
		}
		if (IsValid(Jingle.Get()))
		{
			Jingle->SetVolumeMultiplier(Gain);
		}
		for (const FVoice& Voice : Voices)
		{
			if (IsValid(Voice.Channel.Get()))
			{
				Voice.Channel->SetVolumeMultiplier(SnakeAudio::EffectGain(EffectsVolume, Voice.RelativeDb));
			}
		}
	}

	void OnRunStarted()
	{
		if (IsValid(Jingle.Get()))
		{
			Jingle->Stop();
		}
		StartMusic();
	}

	void OnFruitEaten(FIntPoint, int32)
	{
		PlayEffect(ECue::Chomp, 0.0f, 0.08f);
		PendingEffects.Add({Clock + 0.05, ECue::Pop, -12.0f, 0.10f});
	}

	void OnNearMiss(FIntPoint)
	{
		PlayEffect(ECue::Gasp, -2.0f, 0.05f);
	}

	void OnMilestoneReached(int32)
	{
		PlayEffect(ECue::Milestone, -2.0f);
	}

	void OnSpeedChanged(float MovesPerSecond)
	{
		PlayEffect(ECue::SpeedUp, -8.0f, 0.05f);
		if (const TSharedPtr<FSnakeDesktopController> Game = Controller.Pin())
		{
			const FSnakeConfig& Config = Game->GetConfig();
			const float Range = Config.MaxMovesPerSecond - Config.StartMovesPerSecond;
			const float Progress = Range > 0.0f
				? FMath::Clamp((MovesPerSecond - Config.StartMovesPerSecond) / Range, 0.0f, 1.0f)
				: 0.0f;
			StartPitch = CurrentPitch;
			TargetPitch = FMath::Lerp(1.0f, SnakeAudio::MusicPitchLimit, Progress);
			PitchElapsed = 0.0f;
		}
	}

	void OnDied(ESnakeDeathCause)
	{
		StopMusic();
		PendingEffects.Add({Clock + 0.30, ECue::Bonk, 0.0f, 0.0f});
		PendingEffects.Add({Clock + 0.45, ECue::SlideDown, -3.0f, 0.0f});
	}

	void OnUiClick()
	{
		PlayEffect(ECue::UiClick, -6.0f, 0.03f);
	}

	void OnStateChanged(ESnakeRunState State)
	{
		switch (State)
		{
		case ESnakeRunState::Title:
		case ESnakeRunState::Paused:
		case ESnakeRunState::Ready:
		case ESnakeRunState::Playing:
		{
			const bool bFiltered = State == ESnakeRunState::Title || State == ESnakeRunState::Paused;
			if (IsValid(Music.Get()))
			{
				SnakeAudio::SetMusicFilter(*Music, bFiltered);
				if (State == ESnakeRunState::Title && !Music->IsPlaying())
				{
					StartMusic();
				}
			}
			if (IsValid(Jingle.Get()))
			{
				SnakeAudio::SetMusicFilter(*Jingle, bFiltered);
			}
			if (State == ESnakeRunState::Ready)
			{
				OnUiClick();
			}
			break;
		}
		case ESnakeRunState::GameOver:
		{
			const TSharedPtr<FSnakeDesktopController> Game = Controller.Pin();
			if (Game && IsValid(Jingle.Get()))
			{
				const ECue Cue = SnakeAudio::ResultJingle(Game->WasLastRunPerfect(), Game->WasLastRunNewBest());
				Jingle->Stop();
				Jingle->SetSound(Sound(Cue));
				Jingle->Play();
			}
			break;
		}
		default:
			break;
		}
	}

	TWeakPtr<FSnakeDesktopController> Controller;
	FRandomStream Random;
	TArray<TStrongObjectPtr<USoundWave>> Sounds;
	TStrongObjectPtr<UAudioComponent> Music;
	TStrongObjectPtr<UAudioComponent> Jingle;
	FVoice Voices[SnakeAudio::VoiceCount];
	TArray<FPendingEffect> PendingEffects;
	double Clock = 0.0;
	float EffectsVolume = 0.8f;
	float CurrentPitch = 1.0f;
	float StartPitch = 1.0f;
	float TargetPitch = 1.0f;
	float PitchElapsed = SnakeAudio::PitchTweenDuration;
};

FSnakeAudioPresenter::FSnakeAudioPresenter() = default;

FSnakeAudioPresenter::~FSnakeAudioPresenter() = default;

bool FSnakeAudioPresenter::Attach(AActor& Owner, const TSharedRef<FSnakeDesktopController>& Controller)
{
	Detach();
	if (!Owner.GetWorld())
	{
		return false;
	}
	TUniquePtr<FRuntimeAudio> NewRuntime = MakeUnique<FRuntimeAudio>(Controller);
	if (!NewRuntime->Initialize(Owner, *Controller))
	{
		return false;
	}
	Runtime = MoveTemp(NewRuntime);
	return true;
}

void FSnakeAudioPresenter::Tick(float DeltaSeconds)
{
	if (Runtime && DeltaSeconds > 0.0f && FMath::IsFinite(DeltaSeconds))
	{
		Runtime->Tick(DeltaSeconds);
	}
}

void FSnakeAudioPresenter::Detach()
{
	Runtime.Reset();
}
