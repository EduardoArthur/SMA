#include "SnakeHud.h"

#include "SSnakeScreen.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"

bool ASnakeHud::AttachController(const TSharedRef<FSnakeDesktopController>& Controller)
{
	APlayerController* Player = GetOwningPlayerController();
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Player || !Player->IsLocalPlayerController() || !Viewport || !FSlateApplication::IsInitialized())
	{
		return false;
	}

	RemoveScreen();
	SAssignNew(Screen, SSnakeScreen).Controller(Controller);
	ScreenViewport = Viewport;
	Viewport->AddViewportWidgetContent(Screen.ToSharedRef());

	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(Screen)
		.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock)
		.SetHideCursorDuringCapture(false);
	Player->SetInputMode(InputMode);
	Player->SetShowMouseCursor(true);
	return true;
}

void ASnakeHud::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveScreen();
	Super::EndPlay(EndPlayReason);
}

void ASnakeHud::RemoveScreen()
{
	if (UGameViewportClient* Viewport = ScreenViewport.Get(); Viewport && Screen)
	{
		Viewport->RemoveViewportWidgetContent(Screen.ToSharedRef());
	}
	Screen.Reset();
	ScreenViewport.Reset();
}
