#include "SnakePlayerController.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "InputKeyEventArgs.h"
#include "SnakeAudioDirector.h"
#include "SnakeGameWidget.h"
#include "SnakeSaveGame.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogSnakeRuntime, Log, All);

namespace
{
	const FString SnakeSaveSlot = TEXT("SnakeDesktop");
}

void ASnakePlayerController::ReceivedPlayer()
{
	Super::ReceivedPlayer();
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!LocalPlayer || SaveData)
	{
		return;
	}

	FIntPoint ViewportSize = FIntPoint::ZeroValue;
	if (UGameViewportClient* GameViewport = LocalPlayer->ViewportClient)
	{
		bShowMouseCursor = true;
		GameViewport->SetMouseCaptureMode(EMouseCaptureMode::CaptureDuringMouseDown);
		GameViewport->SetMouseLockMode(EMouseLockMode::DoNotLock);
		GameViewport->SetHideCursorDuringCapture(false);
		if (const FViewport* Viewport = GameViewport->Viewport)
		{
			ViewportSize = Viewport->GetSizeXY();
			bViewportWasForeground = Viewport->IsForegroundWindow();
		}
	}

	SaveData = USnakeSaveGame::LoadOrCreate(SnakeSaveSlot);
	RunController.OnNewBest.AddUObject(this, &ASnakePlayerController::HandleNewBest);
	RunController.OnSettingsVisibilityChanged.AddUObject(this, &ASnakePlayerController::HandleSettingsVisibilityChanged);
	if (GEngine && GEngine->UseSound())
	{
		AudioDirector = NewObject<USnakeAudioDirector>(this);
		AudioDirector->Initialize(*this);
	}
	RunController.Initialize(ViewportSize, SaveData->GetBestScore());
	if (UGameViewportClient* GameViewport = LocalPlayer->ViewportClient)
	{
		Presentation = SNew(SSnakeGameWidget).Owner(this);
		PresentationViewport = GameViewport;
		GameViewport->AddViewportWidgetContent(Presentation.ToSharedRef());
		FInputModeGameAndUI InputMode;
		InputMode.SetWidgetToFocus(Presentation);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		InputMode.SetHideCursorDuringCapture(false);
		SetInputMode(InputMode);
	}
	const FIntPoint GridSize = RunController.GetModel().GetGridSize();
	UE_LOG(LogSnakeRuntime, Display, TEXT("Snake runtime initialized in Title on a %dx%d grid."), GridSize.X, GridSize.Y);
}

void ASnakePlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AudioDirector)
	{
		AudioDirector->Shutdown();
		AudioDirector = nullptr;
	}
	if (Presentation.IsValid())
	{
		if (UGameViewportClient* GameViewport = PresentationViewport.Get())
		{
			GameViewport->RemoveViewportWidgetContent(Presentation.ToSharedRef());
		}
		Presentation.Reset();
		PresentationViewport.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void ASnakePlayerController::SetMusicVolume(float Volume)
{
	if (SaveData)
	{
		SaveData->SetMusicVolume(Volume);
		if (AudioDirector)
		{
			AudioDirector->ApplyVolumes(SaveData->GetMusicVolume(), SaveData->GetSfxVolume());
		}
	}
}

void ASnakePlayerController::SetSfxVolume(float Volume)
{
	if (SaveData)
	{
		SaveData->SetSfxVolume(Volume);
		if (AudioDirector)
		{
			AudioDirector->ApplyVolumes(SaveData->GetMusicVolume(), SaveData->GetSfxVolume());
			AudioDirector->PreviewSfx();
		}
	}
}

bool ASnakePlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	const bool bPressed = Params.Event == IE_Pressed
		|| (Params.Event == IE_DoubleClick && Params.Key == EKeys::LeftMouseButton);
	if (SaveData && bPressed && RunController.HandleKeyPressed(Params.Key))
	{
		return true;
	}
	return Super::InputKey(Params);
}

void ASnakePlayerController::PlayerTick(float DeltaSeconds)
{
	Super::PlayerTick(DeltaSeconds);
	if (!SaveData)
	{
		return;
	}
	if (const ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (const UGameViewportClient* GameViewport = LocalPlayer->ViewportClient)
		{
			if (const FViewport* Viewport = GameViewport->Viewport)
			{
				RunController.UpdateViewportSize(Viewport->GetSizeXY());
				const bool bForeground = Viewport->IsForegroundWindow();
				if (bViewportWasForeground && !bForeground)
				{
					RunController.OnFocusLost();
				}
				bViewportWasForeground = bForeground;
			}
		}
	}
	RunController.Advance(DeltaSeconds);
	if (AudioDirector)
	{
		AudioDirector->Advance(DeltaSeconds);
	}
}

void ASnakePlayerController::HandleNewBest(int32 Score)
{
	if (SaveData->RecordBestScore(Score))
	{
		PersistSave();
	}
}

void ASnakePlayerController::HandleSettingsVisibilityChanged(bool bOpen)
{
	if (!bOpen)
	{
		PersistSave();
	}
}

void ASnakePlayerController::PersistSave()
{
	if (!SaveData->SaveToSlot(SnakeSaveSlot))
	{
		UE_LOG(LogSnakeRuntime, Warning, TEXT("Could not write the Snake desktop save slot."));
	}
}
