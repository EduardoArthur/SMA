#pragma once

#include "CoreMinimal.h"
#include "Containers/ArrayView.h"
#include "Math/RandomStream.h"

class AActor;
class FSnakeDesktopController;

enum class ESnakeAudioCue : uint8
{
	UiClick,
	Pop,
	SpeedUp,
	Chomp,
	Gasp,
	Milestone,
	Bonk,
	SlideDown,
	Music,
	GameOver,
	NewBest,
	Perfect,
};

namespace SnakeAudio
{
struct FSoundBinding
{
	ESnakeAudioCue Cue;
	const TCHAR* ObjectPath;
};

struct FVoiceState
{
	ESnakeAudioCue Cue = ESnakeAudioCue::UiClick;
	bool bActive = false;
};

TConstArrayView<FSoundBinding> SoundBindings();
const FSoundBinding* SelectSound(ESnakeAudioCue Cue, const FRandomStream& Random);
int32 SelectVoiceSlot(TConstArrayView<FVoiceState> Voices, ESnakeAudioCue Cue);
float MusicGain(float Slider);
float EffectGain(float Slider, float RelativeDb = 0.0f);
ESnakeAudioCue ResultJingle(bool bPerfect, bool bNewBest);
}

class FSnakeAudioPresenter
{
public:
	FSnakeAudioPresenter();
	~FSnakeAudioPresenter();

	FSnakeAudioPresenter(const FSnakeAudioPresenter&) = delete;
	FSnakeAudioPresenter& operator=(const FSnakeAudioPresenter&) = delete;

	bool Attach(AActor& Owner, const TSharedRef<FSnakeDesktopController>& Controller);
	// Advance the audio clock before the desktop controller, including while the pause screen is open.
	void Tick(float DeltaSeconds);
	void Detach();

private:
	struct FRuntimeAudio;
	TUniquePtr<FRuntimeAudio> Runtime;
};
