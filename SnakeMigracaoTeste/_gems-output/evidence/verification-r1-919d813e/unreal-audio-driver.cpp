#if WITH_DEV_AUTOMATION_TESTS
#include "AudioMixerBlueprintLibrary.h"
#include "Components/AudioComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/App.h"
#include "Sound/SoundWave.h"
#include "../SnakePlayerController.h"

namespace
{
	struct FAudioEquivalence
	{
		FString Folder;
		int32 Stage = 0;
		double Start = 0.0;
		double Next = 0.0;
		double Stop = 0.0;
		int32 Warmup = 0;

		double Clock() const { return FPlatformTime::Seconds() - Start; }
		void Mark(const TCHAR* Name) const
		{
			UE_LOG(LogTemp, Display, TEXT("AUDIO EQUIVALENCE %.6f %s"), Clock(), Name);
		}

		void InspectMusic(ASnakePlayerController* Player, const TCHAR* Label) const
		{
			TArray<UAudioComponent*> Components;
			Player->GetComponents(Components);
			for (const UAudioComponent* Component : Components)
			{
				if (Component->Sound && Component->Sound->GetFName() == TEXT("music_garden_loop"))
				{
					UE_LOG(LogTemp, Display, TEXT("AUDIO EQUIVALENCE %.6f %s filter=%d cutoff=%.1f pitch=%.6f"),
						Clock(), Label, Component->bEnableLowPassFilter, Component->LowPassFilterFrequency, Component->PitchMultiplier);
					return;
				}
			}
		}

		bool Tick()
		{
			UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
			ASnakePlayerController* Player = World ? Cast<ASnakePlayerController>(World->GetFirstPlayerController()) : nullptr;
			if (!Player || !Player->GetSaveData() || !GEngine->UseSound())
			{
				if (++Warmup < 800) { return true; }
				FPlatformMisc::RequestExitWithStatus(false, 1);
				return false;
			}
			if (Clock() < Next) { return true; }
			FSnakeRunController& Run = Player->GetRunController();
			double Delay = 0.65;
			switch (Stage)
			{
			case 0:
				FApp::SetUnfocusedVolumeMultiplier(1.0f);
				UAudioMixerBlueprintLibrary::StartRecordingOutput(World, 16.0f);
				Start = FPlatformTime::Seconds();
				Mark(TEXT("recording_start"));
				InspectMusic(Player, TEXT("title_low_pass"));
				Delay = 1.0;
				break;
			case 1:
				Mark(TEXT("run_started"));
				Run.OnRunStarted.Broadcast();
				Run.OnStateChanged.Broadcast(ESnakeRunState::Playing);
				InspectMusic(Player, TEXT("playing_low_pass"));
				break;
			case 2:
				Run.OnStateChanged.Broadcast(ESnakeRunState::Paused);
				InspectMusic(Player, TEXT("paused_low_pass"));
				break;
			case 3:
				Run.OnStateChanged.Broadcast(ESnakeRunState::Playing);
				Player->SetMusicVolume(0.0f);
				Mark(TEXT("music_muted"));
				Delay = 0.25;
				break;
			case 4:
				Mark(TEXT("fruit_eaten"));
				Run.OnFruitEaten.Broadcast(FIntPoint(10, 7), 0);
				break;
			case 5:
				Mark(TEXT("near_miss"));
				Run.OnNearMiss.Broadcast(FIntPoint(20, 7));
				break;
			case 6:
				Mark(TEXT("milestone_reached"));
				Run.OnMilestoneReached.Broadcast(10);
				break;
			case 7:
				Mark(TEXT("speed_changed"));
				Run.OnSpeedChanged.Broadcast(15.0f);
				break;
			case 8:
				InspectMusic(Player, TEXT("speed_pitch"));
				Mark(TEXT("died"));
				Run.OnDied.Broadcast(ESnakeDeathCause::Wall);
				Delay = 1.2;
				break;
			case 9:
				Player->SetMusicVolume(0.8f);
				Mark(TEXT("ordinary_jingle"));
				Run.OnStateChanged.Broadcast(ESnakeRunState::GameOver);
				Delay = 1.15;
				break;
			case 10:
				Run.OnRunStarted.Broadcast();
				Player->SetSfxVolume(0.0f);
				Mark(TEXT("sfx_muted"));
				Run.OnFruitEaten.Broadcast(FIntPoint(10, 7), 0);
				break;
			case 11:
				Player->SetMusicVolume(0.0f);
				Mark(TEXT("both_muted"));
				Run.OnFruitEaten.Broadcast(FIntPoint(10, 7), 1);
				break;
			case 12:
				Player->SetMusicVolume(0.8f);
				Player->SetSfxVolume(0.8f);
				Run.Initialize(FSnakeModel::LandscapeGrid, 0);
				Run.HandleKeyPressed(EKeys::Enter);
				Run.HandleKeyPressed(EKeys::D);
				FSnakeRulesTestAccess::SetFruit(const_cast<FSnakeModel&>(Run.GetModel()), FIntPoint(11, 7));
				for (int32 Tick = 0; Tick < 10; ++Tick)
				{
					Run.Advance(1.0 / Run.GetModel().GetMovesPerSecond());
					FSnakeRulesTestAccess::SetFruit(const_cast<FSnakeModel&>(Run.GetModel()), FIntPoint::ZeroValue);
				}
				Delay = 1.22;
				break;
			case 13:
				if (!Run.WasNewBest() || Run.WasPerfect())
				{
					FPlatformMisc::RequestExitWithStatus(false, 1);
					return false;
				}
				Mark(TEXT("new_best_jingle"));
				Delay = 1.15;
				break;
			case 14:
				Run.Initialize(FIntPoint(1280, 720), 0);
				Run.HandleKeyPressed(EKeys::Enter);
				Run.HandleKeyPressed(EKeys::D);
				const_cast<FSnakeModel&>(Run.GetModel()) = FSnakeRulesTestAccess::Make(FIntPoint(3, 1),
					{FIntPoint(1, 0), FIntPoint(0, 0)}, FIntPoint(1, 0), FIntPoint(2, 0));
				Mark(TEXT("perfect_jingle"));
				Run.Advance(1.0 / 7.0);
				if (!Run.WasPerfect() || !Run.WasNewBest())
				{
					FPlatformMisc::RequestExitWithStatus(false, 1);
					return false;
				}
				Delay = 1.25;
				break;
			case 15:
				Stop = Clock();
				Mark(TEXT("recording_stop"));
				UAudioMixerBlueprintLibrary::StopRecordingOutput(World, EAudioRecordingExportType::WavFile,
					TEXT("unreal-mixer-capture"), Folder);
				break;
			case 16:
				if (IFileManager::Get().FileSize(*(Folder / TEXT("unreal-mixer-capture.wav"))) < 44
					&& Clock() < Stop + 15.0) { return true; }
				FPlatformMisc::RequestExitWithStatus(false,
					IFileManager::Get().FileSize(*(Folder / TEXT("unreal-mixer-capture.wav"))) >= 44 ? 0 : 1);
				return false;
			default:
				return false;
			}
			++Stage;
			Next = Clock() + Delay;
			return true;
		}
	};

	FAutoConsoleCommandWithWorldAndArgs AudioEquivalenceCommand(TEXT("Snake.AudioEquivalence"),
		TEXT("Record the verification-only audio scenario."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			if (Args.Num() != 1)
			{
				FPlatformMisc::RequestExitWithStatus(false, 1);
				return;
			}
			const TSharedRef<FAudioEquivalence> Probe = MakeShared<FAudioEquivalence>();
			Probe->Folder = Args[0];
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Probe](float) { return Probe->Tick(); }), 0.01f);
		}));
}
#endif
