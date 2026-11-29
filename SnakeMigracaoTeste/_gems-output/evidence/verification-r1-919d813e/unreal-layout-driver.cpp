#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Input/Events.h"
#include "Misc/Paths.h"
#include "SnakePlayerController.h"
#include "SnakeSaveGame.h"
#include "UnrealClient.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	TSharedPtr<SWidget> FindVisible(const TSharedRef<SWidget>& Widget, FName Type, const FString& Label)
	{
		if (!Widget->GetVisibility().IsVisible())
		{
			return nullptr;
		}
		if (Widget->GetType() == Type && (Label.IsEmpty()
			|| StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString() == Label))
		{
			return Widget;
		}
		if (FChildren* Children = Widget->GetChildren())
		{
			for (int32 Index = 0; Index < Children->Num(); ++Index)
			{
				if (TSharedPtr<SWidget> Match = FindVisible(Children->GetChildAt(Index), Type, Label))
				{
					return Match;
				}
			}
		}
		return nullptr;
	}

	void Click(const TSharedRef<SWindow>& Window, FVector2D Position)
	{
		FSlateApplication& Slate = FSlateApplication::Get();
		const TSet<FKey> Pressed{EKeys::LeftMouseButton};
		const TSet<FKey> Released;
		Slate.ProcessMouseMoveEvent(FPointerEvent(0, Position, Position, Released, EKeys::Invalid, 0.0f, {}));
		Slate.ProcessMouseButtonDownEvent(Window->GetNativeWindow(),
			FPointerEvent(0, Position, Position, Pressed, EKeys::LeftMouseButton, 0.0f, {}));
		Slate.ProcessMouseButtonUpEvent(
			FPointerEvent(0, Position, Position, Released, EKeys::LeftMouseButton, 0.0f, {}));
	}

	void Press(FKey Key)
	{
		const FKeyEvent Event(Key, FModifierKeysState(), FInputDeviceId::CreateFromInternalId(0), false, 0, 0, 0);
		FSlateApplication::Get().ProcessKeyDownEvent(Event);
		FSlateApplication::Get().ProcessKeyUpEvent(Event);
	}

	struct FLayoutProbe
	{
		FString Folder;
		int32 Stage = 0;
		int32 Warmup = 0;
		int32 ResizeFrames = 0;
		bool bStartedLandscape = false;
		FIntPoint ActiveGrid;
		bool bChangedMusic = false;

		bool Fail(const TCHAR* Reason)
		{
			UE_LOG(LogTemp, Error, TEXT("LAYOUT SMOKE FAIL stage %d: %s"), Stage, Reason);
			FPlatformMisc::RequestExitWithStatus(false, 1);
			return false;
		}

		FString CapturePath(const TCHAR* Name) const { return Folder / (FString(Name) + TEXT(".png")); }

		void Capture(const TCHAR* Name)
		{
			FScreenshotRequest::RequestScreenshot(CapturePath(Name), true, false);
		}

		bool Tick()
		{
			UGameViewportClient* Game = GEngine ? GEngine->GameViewport : nullptr;
			UWorld* World = Game ? Game->GetWorld() : nullptr;
			ASnakePlayerController* Player = World ? Cast<ASnakePlayerController>(World->GetFirstPlayerController()) : nullptr;
			const TSharedPtr<SViewport> Viewport = Game ? Game->GetGameViewportWidget() : nullptr;
			const TSharedPtr<SWindow> Window = Viewport ? FSlateApplication::Get().FindWidgetWindow(Viewport.ToSharedRef()) : nullptr;
			if (!Player || !Player->GetSaveData() || !Viewport || !Window || Viewport->GetCachedGeometry().GetLocalSize().X < 400)
			{
				return ++Warmup < 80 ? true : Fail(TEXT("viewport or presentation did not initialize"));
			}
			const auto Text = [&](const TCHAR* Label) { return FindVisible(Viewport.ToSharedRef(), TEXT("STextBlock"), Label); };
			const auto ClickWidget = [&](const TSharedPtr<SWidget>& Widget, double Fraction)
			{
				if (!Widget || Widget->GetCachedGeometry().GetLocalSize().X < 2)
				{
					return false;
				}
				const FGeometry& Geometry = Widget->GetCachedGeometry();
				const FVector2D Size = Geometry.GetLocalSize();
				Click(Window.ToSharedRef(), Geometry.LocalToAbsolute(FVector2D(Size.X * Fraction, Size.Y * 0.5)));
				return true;
			};
			const auto Backdrop = [&]
			{
				Click(Window.ToSharedRef(), Viewport->GetCachedGeometry().LocalToAbsolute(FVector2D(50.0, 100.0)));
			};
			FSnakeRunController& Run = Player->GetRunController();
			switch (Stage)
			{
			case 0:
			{
				if (!Text(TEXT("SNAKE")) || !Text(TEXT("Score: 0")) || !Text(TEXT("Best: 0")))
				{
					return ++Warmup < 80 ? true : Fail(TEXT("Title and HUD did not become visible"));
				}
				const FIntPoint Size = Game->Viewport->GetSizeXY();
				UE_LOG(LogTemp, Display, TEXT("LAYOUT SMOKE viewport %dx%d"), Size.X, Size.Y);
				Capture(TEXT("title"));
				break;
			}
			case 1:
				if (!ClickWidget(Text(TEXT("Settings (O)")), 0.5) || !Run.IsSettingsOpen())
				{
					return Fail(TEXT("Title Settings button did not open its overlay"));
				}
				break;
			case 2:
			{
				if (!Text(TEXT("Settings")) || !Text(TEXT("Music")) || !Text(TEXT("Sound effects")) || !Text(TEXT("Screen shake")))
				{
					return Fail(TEXT("Settings controls are absent"));
				}
				Backdrop();
				Press(EKeys::Enter);
				Press(EKeys::Up);
				if (!Run.IsSettingsOpen() || Run.GetState() != ESnakeRunState::Title)
				{
					return Fail(TEXT("Settings allowed gameplay input through"));
				}
				bChangedMusic = ClickWidget(FindVisible(Viewport.ToSharedRef(), TEXT("SSlider"), FString()), 0.32)
					&& !FMath::IsNearlyEqual(Player->GetSaveData()->GetMusicVolume(), 0.8f);
				if (!bChangedMusic || !FMath::IsNearlyEqual(Player->GetSaveData()->GetSfxVolume(), 0.8f))
				{
					return Fail(TEXT("Music slider did not change independently"));
				}
				Capture(TEXT("settings"));
				break;
			}
			case 3:
				if (!ClickWidget(Text(TEXT("Back")), 0.5) || Run.IsSettingsOpen() || Run.GetState() != ESnakeRunState::Title)
				{
					return Fail(TEXT("Back did not restore Title"));
				}
				break;
			case 4:
				Backdrop();
				if (Run.GetState() != ESnakeRunState::Ready)
				{
					return Fail(TEXT("Backdrop click did not start Ready"));
				}
				Press(EKeys::Right);
				if (Run.GetState() != ESnakeRunState::Playing)
				{
					return Fail(TEXT("Direction input did not start Playing"));
				}
				break;
			case 5:
				if (!ClickWidget(Text(TEXT("II")), 0.5) || Run.GetState() != ESnakeRunState::Paused)
				{
					return Fail(TEXT("Pause HUD button did not pause the run"));
				}
				break;
			case 6:
				if (!Text(TEXT("Paused")))
				{
					return Fail(TEXT("Paused card did not appear"));
				}
				Capture(TEXT("paused"));
				break;
			case 7:
				if (!ClickWidget(Text(TEXT("Settings (O)")), 0.5) || !Run.IsSettingsOpen())
				{
					return Fail(TEXT("Paused Settings button did not open"));
				}
				Press(EKeys::Escape);
				if (Run.IsSettingsOpen() || Run.GetState() != ESnakeRunState::Paused)
				{
					return Fail(TEXT("Escape did not close Settings and preserve Pause"));
				}
				break;

			case 8:
				Backdrop();
				if (Run.GetState() != ESnakeRunState::Playing)
				{
					return Fail(TEXT("Clicking the backdrop did not resume"));
				}
				Capture(TEXT("playing"));
				break;
			case 9:
			{
				const FIntPoint Size = Game->Viewport->GetSizeXY();
				bStartedLandscape = Size.X >= Size.Y;
				ActiveGrid = Run.GetModel().GetGridSize();
				if (ActiveGrid != (bStartedLandscape ? FSnakeModel::LandscapeGrid : FSnakeModel::PortraitGrid))
				{
					return Fail(TEXT("the fresh run has the wrong grid"));
				}
				for (int32 Tick = 0; Tick < 40 && Run.GetState() == ESnakeRunState::Playing; ++Tick)
				{
					Run.Advance(1.0 / Run.GetModel().GetMovesPerSecond());
				}
				Run.Advance(FSnakeRunController::DeathSequenceSeconds);
				if (Run.GetState() != ESnakeRunState::GameOver)
				{
					return Fail(TEXT("the fixture did not complete the run"));
				}
				UE_LOG(LogTemp, Display, TEXT("GRID %dx%d at %dx%d. Mouse start, Pause and resume reached Game Over."),
					ActiveGrid.X, ActiveGrid.Y, Size.X, Size.Y);
				Capture(TEXT("game-over"));
				break;
			}
			case 10:
			{
				Run.Advance(FSnakeRunController::RetryLockSeconds);
				Backdrop();
				if (Run.GetState() != ESnakeRunState::Ready)
				{
					return Fail(TEXT("mouse retry did not open Ready"));
				}
				if (!bStartedLandscape)
				{
					UE_LOG(LogTemp, Display, TEXT("LAYOUT VERIFICATION PASS: portrait captures, input and fresh 15x20 grid."));
					FPlatformMisc::RequestExitWithStatus(false, 0);
					return false;
				}
				Press(EKeys::D);
				if (Run.GetState() != ESnakeRunState::Playing)
				{
					return Fail(TEXT("WASD did not start play"));
				}
				FSystemResolution::RequestResolutionChange(1152, 648, EWindowMode::Windowed);
				break;
			}
			case 11:
				if (Game->Viewport->GetSizeXY() != FIntPoint(1152, 648))
				{
					return ++ResizeFrames < 60 ? true : Fail(TEXT("landscape resize did not reach the viewport"));
				}
				if (Run.GetState() != ESnakeRunState::Playing || Run.GetModel().GetGridSize() != ActiveGrid)
				{
					return Fail(TEXT("same-orientation resize changed the active run"));
				}
				UE_LOG(LogTemp, Display, TEXT("SAME ORIENTATION 1152x648 retains Playing and grid %dx%d."), ActiveGrid.X, ActiveGrid.Y);
				ResizeFrames = 0;
				Capture(TEXT("resized-landscape"));
				break;
			case 12:
				Window->Resize(FVector2D(720, 1280));
				break;
			case 13:
				if (Game->Viewport->GetSizeXY().X >= Game->Viewport->GetSizeXY().Y)
				{
					return ++ResizeFrames < 60 ? true : Fail(TEXT("portrait resize did not reach the viewport"));
				}
				if (Run.GetState() != ESnakeRunState::Paused || Run.GetModel().GetGridSize() != ActiveGrid)
				{
					return Fail(TEXT("orientation crossing did not pause and retain the active grid"));
				}
				UE_LOG(LogTemp, Display, TEXT("ORIENTATION CROSSING %dx%d pauses and retains grid %dx%d."), Game->Viewport->GetSizeXY().X, Game->Viewport->GetSizeXY().Y, ActiveGrid.X, ActiveGrid.Y);
				Capture(TEXT("resized-portrait-paused"));
				break;
			case 14:
				UE_LOG(LogTemp, Display, TEXT("LAYOUT VERIFICATION PASS: landscape captures, mouse retry, WASD, and both resize paths."));
				FPlatformMisc::RequestExitWithStatus(false, 0);
				return false;
			default:
				return Fail(TEXT("unexpected stage"));
			}
			++Stage;
			return true;
		}
	};

	FAutoConsoleCommandWithWorldAndArgs LayoutCommand(TEXT("Snake.LayoutVerification"), TEXT("Exercise and capture the presentation"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() != 1)
			{
				UE_LOG(LogTemp, Error, TEXT("Snake.LayoutVerification needs a capture directory."));
				FPlatformMisc::RequestExitWithStatus(false, 1);
				return;
			}
			const TSharedRef<FLayoutProbe> Probe = MakeShared<FLayoutProbe>();
			Probe->Folder = Args[0];
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Probe](float) { return Probe->Tick(); }), 0.18f);
		}));
}