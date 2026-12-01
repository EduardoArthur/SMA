#include "SnakeGameMode.h"

#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Math/UnrealMathUtility.h"
#include "SnakeAudioSubsystem.h"
#include "SnakeHUD.h"
#include "SnakeMigrationTests.h"
#include "SnakePlayerController.h"
#include "SnakeSaveGame.h"
#include "UnrealClient.h"

ASnakeGameMode::ASnakeGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	PlayerControllerClass = ASnakePlayerController::StaticClass();
	HUDClass = ASnakeHUD::StaticClass();
	DefaultPawnClass = APawn::StaticClass();
}

void ASnakeGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	if (UGameplayStatics::DoesSaveGameExist(USnakeSaveGame::SlotName, USnakeSaveGame::UserIndex))
	{
		SaveData = Cast<USnakeSaveGame>(UGameplayStatics::LoadGameFromSlot(USnakeSaveGame::SlotName, USnakeSaveGame::UserIndex));
	}
	if (!SaveData)
	{
		SaveData = NewObject<USnakeSaveGame>(this);
	}
	Run.GetEvents().NewBest.AddUObject(this, &ASnakeGameMode::OnNewBest);
	Run.GetEvents().SettingsVisibilityChanged.AddUObject(this, &ASnakeGameMode::OnSettingsVisibilityChanged);
}

void ASnakeGameMode::StartPlay()
{
	if (USnakeAudioSubsystem* Audio = UGameInstance::GetSubsystem<USnakeAudioSubsystem>(GetGameInstance()))
	{
		Audio->Attach(*this);
	}
	Super::StartPlay();
	const FViewport* Viewport = FindViewport();
	Run.Start(Viewport ? Viewport->GetSizeXY() : FSnakeRun::ReferenceViewportSize, SaveData->BestScore);
	ViewportResizedHandle = FViewport::ViewportResizedEvent.AddUObject(this, &ASnakeGameMode::OnViewportResized);
#if UE_BUILD_DEVELOPMENT
	SnakeMigrationTests::HandleStartup(*this);
#endif
}

void ASnakeGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (USnakeAudioSubsystem* Audio = UGameInstance::GetSubsystem<USnakeAudioSubsystem>(GetGameInstance()))
	{
		Audio->Advance(DeltaSeconds);
	}
	Run.Update(DeltaSeconds);
}

void ASnakeGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FViewport::ViewportResizedEvent.Remove(ViewportResizedHandle);
	if (USnakeAudioSubsystem* Audio = UGameInstance::GetSubsystem<USnakeAudioSubsystem>(GetGameInstance()))
	{
		Audio->Detach();
	}
	Super::EndPlay(EndPlayReason);
}

FViewport* ASnakeGameMode::FindViewport() const
{
	const UWorld* World = GetWorld();
	const UGameViewportClient* GameViewport = World ? World->GetGameViewport() : nullptr;
	return GameViewport ? GameViewport->Viewport : nullptr;
}

void ASnakeGameMode::OnViewportResized(FViewport* ResizedViewport, uint32 Unused)
{
	if (ResizedViewport && ResizedViewport == FindViewport())
	{
		Run.ResizeViewport(ResizedViewport->GetSizeXY());
	}
}

void ASnakeGameMode::SetMusicVolume(float Value)
{
	SaveData->MusicVolume = FMath::GridSnap(FMath::Clamp(Value, 0.0f, 1.0f), USnakeSaveGame::VolumeStep);
	SettingsChanged.Broadcast(ESnakeSetting::MusicVolume);
}

void ASnakeGameMode::SetSfxVolume(float Value)
{
	SaveData->SfxVolume = FMath::GridSnap(FMath::Clamp(Value, 0.0f, 1.0f), USnakeSaveGame::VolumeStep);
	SettingsChanged.Broadcast(ESnakeSetting::SfxVolume);
}

void ASnakeGameMode::SetScreenShake(bool bEnabled)
{
	SaveData->bScreenShake = bEnabled;
	SettingsChanged.Broadcast(ESnakeSetting::ScreenShake);
}

void ASnakeGameMode::OnNewBest(int32 Score)
{
	SaveData->BestScore = Score;
	SaveProgress();
}

void ASnakeGameMode::OnSettingsVisibilityChanged(bool bOpen)
{
	if (ASnakePlayerController* Player = Cast<ASnakePlayerController>(GetWorld()->GetFirstPlayerController()))
	{
		Player->ResetPointerInput();
	}
	if (!bOpen)
	{
		SaveProgress();
	}
}

void ASnakeGameMode::SaveProgress() const
{
	if (!UGameplayStatics::SaveGameToSlot(SaveData, USnakeSaveGame::SlotName, USnakeSaveGame::UserIndex))
	{
		UE_LOG(LogTemp, Warning, TEXT("Could not save Snake progress and settings."));
	}
}
