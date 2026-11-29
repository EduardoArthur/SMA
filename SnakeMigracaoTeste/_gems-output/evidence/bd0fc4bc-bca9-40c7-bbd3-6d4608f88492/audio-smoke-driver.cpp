#include "CoreMinimal.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "SnakePlayerController.h"

namespace
{
	struct FSnakeAudioProbe
	{
		FString Folder;
		double Start = 0.0;
		double Death = 0.0;
		double EndRecording = 0.0;
		int32 Stage = 0;

		double Time() const { return FPlatformTime::Seconds() - Start; }
		void Mark(const TCHAR* Name)
		{
			UE_LOG(LogTemp, Display, TEXT("SNAKE AUDIO MARK %.4f %s"), Time(), Name);
		}

		bool Fail(const TCHAR* Reason)
		{
			UE_LOG(LogTemp, Error, TEXT("SNAKE AUDIO FAIL: %s"), Reason);
			FPlatformMisc::RequestExitWithStatus(false, 1);
			return false;
		}

		bool Tick(const TSharedRef<FSnakeAudioProbe>& Self)
		{
			UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
			ASnakePlayerController* Player = World ? Cast<ASnakePlayerController>(World->GetFirstPlayerController()) : nullptr;
			if (!Player || !Player->GetSaveData() || !GEngine->UseSound())
			{
				return Fail(TEXT("the standalone game has no Snake player or audio device"));
			}
			FSnakeRunController& Run = Player->GetRunController();
			switch (Stage)
			{
			case 0:
				if (Run.GetState() != ESnakeRunState::Title)
				{
					return Fail(TEXT("the game did not start in Title"));
				}
				FApp::SetUnfocusedVolumeMultiplier(1.0f);
				UAudioMixerBlueprintLibrary::StartRecordingOutput(World, 44.0f);
				Start = FPlatformTime::Seconds();
				Mark(TEXT("title_loop_recording"));
				break;
			case 1:
				if (Time() < 31.5) { return true; }
				Run.OpenSettings();
				Player->SetMusicVolume(0.0f);
				Mark(TEXT("music_muted"));
				break;
			case 2:
				if (Time() < 32.5) { return true; }
				Mark(TEXT("sfx_only_fruit"));
				Run.OnFruitEaten.Broadcast(FIntPoint(10, 7), 0);
				break;
			case 3:
				if (Time() < 33.5) { return true; }
				Player->SetSfxVolume(0.0f);
				Player->SetMusicVolume(0.8f);
				Mark(TEXT("sfx_muted"));
				break;
			case 4:
				if (Time() < 34.5) { return true; }
				Mark(TEXT("music_only_fruit"));
				Run.OnFruitEaten.Broadcast(FIntPoint(10, 7), 0);
				break;
			case 5:
				if (Time() < 35.5) { return true; }
				Player->SetMusicVolume(0.0f);
				Mark(TEXT("both_muted"));
				break;
			case 6:
				if (Time() < 36.1) { return true; }
				Mark(TEXT("both_muted_fruit"));
				Run.OnFruitEaten.Broadcast(FIntPoint(10, 7), 0);
				break;
			case 7:
			{
				if (Time() < 37.0) { return true; }
				Player->SetMusicVolume(0.8f);
				Player->SetSfxVolume(0.8f);
				Run.CloseSettings();
				TWeakPtr<FSnakeAudioProbe> Weak = Self;
				Run.OnDied.AddLambda([Weak](ESnakeDeathCause Cause)
				{
					if (const TSharedPtr<FSnakeAudioProbe> Probe = Weak.Pin())
					{
						Probe->Death = Probe->Time();
						Probe->Mark(TEXT("wall_death"));
					}
				});
				Run.OnStateChanged.AddLambda([Weak](ESnakeRunState State)
				{
					if (State == ESnakeRunState::GameOver)
					{
						if (const TSharedPtr<FSnakeAudioProbe> Probe = Weak.Pin())
						{
							Probe->Mark(TEXT("game_over"));
						}
					}
				});
				Run.HandleKeyPressed(EKeys::Enter);
				const FIntPoint Head = Run.GetModel().GetBody()[0];
				const FIntPoint Fruit = Run.GetModel().GetFruitCell();
				Run.HandleKeyPressed(Fruit.Y == Head.Y && Fruit.X > Head.X ? EKeys::Up : EKeys::Right);
				Mark(TEXT("actual_run_started"));
				break;
			}
			case 8:
				if (Time() > 42.0 && Death == 0.0)
				{
					return Fail(TEXT("the active run did not hit a wall"));
				}
				if (Death == 0.0 || Time() < Death + 3.5) { return true; }
				if (Run.GetState() != ESnakeRunState::GameOver)
				{
					return Fail(TEXT("the wall death did not reach Game Over"));
				}
				EndRecording = Time();
				UAudioMixerBlueprintLibrary::StopRecordingOutput(World, EAudioRecordingExportType::WavFile, TEXT("snake-audio-smoke"), Folder);
				break;
			case 9:
				if (IFileManager::Get().FileSize(*(Folder / TEXT("snake-audio-smoke.wav"))) < 44)
				{
					return Time() < EndRecording + 20.0 ? true : Fail(TEXT("the mixer did not write a WAV recording"));
				}
				UE_LOG(LogTemp, Display, TEXT("SNAKE AUDIO RECORDED %.4f seconds"), EndRecording);
				FPlatformMisc::RequestExitWithStatus(false, 0);
				return false;
			default:
				return Fail(TEXT("unexpected probe stage"));
			}
			++Stage;
			return true;
		}
	};

	FAutoConsoleCommandWithWorldAndArgs AudioProbeCommand(TEXT("Snake.AudioSmoke"), TEXT("Record the standalone Snake audio smoke"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() != 1)
			{
				UE_LOG(LogTemp, Error, TEXT("Snake.AudioSmoke needs a capture directory."));
				FPlatformMisc::RequestExitWithStatus(false, 1);
				return;
			}
			const TSharedRef<FSnakeAudioProbe> Probe = MakeShared<FSnakeAudioProbe>();
			Probe->Folder = Args[0];
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Probe](float) { return Probe->Tick(Probe); }), 0.05f);
		}));
}