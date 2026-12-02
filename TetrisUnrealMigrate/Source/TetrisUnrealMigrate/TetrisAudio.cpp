#include "TetrisAudio.h"

#include "Components/AudioComponent.h"
#include "Math/UnrealMathUtility.h"
#include "Sound/SoundWaveProcedural.h"

namespace
{
	constexpr int32 ClearSampleRate = 22050;
	constexpr double ClearNoteSeconds = 0.09;
	constexpr double ClearNotes[] = {523.25, 659.25, 783.99};

	TArray<int16> MakeClearSamples()
	{
		const int32 FramesPerNote = FMath::RoundToInt32(ClearSampleRate * ClearNoteSeconds);
		TArray<int16> Samples;
		Samples.Reserve(FramesPerNote * static_cast<int32>(UE_ARRAY_COUNT(ClearNotes)));
		for (const double Frequency : ClearNotes)
		{
			for (int32 Frame = 0; Frame < FramesPerNote; ++Frame)
			{
				const double Time = static_cast<double>(Frame) / ClearSampleRate;
				const double Attack = FMath::Min(Time / 0.005, 1.0);
				const double Decay = FMath::Pow(1.0 - Time / ClearNoteSeconds, 1.5);
				const double Phase = 2.0 * UE_DOUBLE_PI * Frequency * Time;
				const double Sample = (FMath::Sin(Phase) + 0.25 * FMath::Sin(2.0 * Phase)) * Attack * Decay * 0.65;
				Samples.Add(static_cast<int16>(FMath::RoundToInt32(Sample * 32767.0)));
			}
		}
		return Samples;
	}
}

void TetrisAudio::StartMusic(UAudioComponent& Component)
{
	if (Component.GetSound())
	{
		Component.SetVolumeMultiplier(FMath::Pow(10.0f, -9.0f / 20.0f));
		Component.Play();
	}
}

void TetrisAudio::PlayLineClear(UAudioComponent& Component)
{
	static const TArray<int16> Samples = MakeClearSamples();
	USoundWaveProcedural* Cue = NewObject<USoundWaveProcedural>(&Component);
	Cue->SetSampleRate(ClearSampleRate);
	Cue->NumChannels = 1;
	Cue->Duration = static_cast<float>(Samples.Num()) / ClearSampleRate;
	Cue->QueueAudio(reinterpret_cast<const uint8*>(Samples.GetData()), Samples.Num() * static_cast<int32>(sizeof(int16)));

	Component.Stop();
	Component.SetSound(Cue);
	Component.SetVolumeMultiplier(FMath::Pow(10.0f, -8.0f / 20.0f));
	Component.Play();
	Component.StopDelayed(Cue->Duration);
}
