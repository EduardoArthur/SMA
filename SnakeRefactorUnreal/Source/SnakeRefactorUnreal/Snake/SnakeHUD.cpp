#include "SnakeHUD.h"

#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "SSnakeBoard.h"
#include "SSnakeScreens.h"
#include "SnakeGameMode.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SOverlay.h"

void ASnakeHUD::BeginPlay()
{
	Super::BeginPlay();
	APlayerController* Player = GetOwningPlayerController();
	ASnakeGameMode* Mode = GetWorld()->GetAuthGameMode<ASnakeGameMode>();
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	if (!Player || !Player->IsLocalController() || !Mode || !Viewport || !FSlateApplication::IsInitialized())
	{
		return;
	}
	ViewportWidget = SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()
		[
			SAssignNew(Board, SSnakeBoard).GameMode(Mode).Visibility(EVisibility::HitTestInvisible)
		]
		+ SOverlay::Slot()
		[
			SNew(SDPIScaler).Visibility(EVisibility::SelfHitTestInvisible)
			.DPIScale_Lambda([WeakMode = TWeakObjectPtr<ASnakeGameMode>(Mode)]
			{
				const ASnakeGameMode* LocalMode = WeakMode.Get();
				if (!LocalMode) { return 1.0f; }
				const FIntPoint Size = LocalMode->GetRun().GetViewportSize();
				const FIntPoint Reference = FSnakeRun::ReferenceViewportSize;
				return FMath::Min(static_cast<float>(Size.X) / Reference.X, static_cast<float>(Size.Y) / Reference.Y);
			})
			[
				SNew(SSnakeScreens).GameMode(Mode).Visibility(EVisibility::SelfHitTestInvisible)
			]
		];
	Viewport->AddViewportWidgetContent(ViewportWidget.ToSharedRef());
}

void ASnakeHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport(); Viewport && ViewportWidget)
	{
		Viewport->RemoveViewportWidgetContent(ViewportWidget.ToSharedRef());
	}
	ViewportWidget.Reset();
	Board.Reset();
	Super::EndPlay(EndPlayReason);
}
