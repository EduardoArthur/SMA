#include "SnakeDesktopGameMode.h"

#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "SnakeDesktopController.h"
#include "SnakeHud.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogSnakeIntegration, Log, All);

namespace
{
const TCHAR* StateName(ESnakeRunState State)
{
	switch (State)
	{
	case ESnakeRunState::Title: return TEXT("Title");
	case ESnakeRunState::Ready: return TEXT("Ready");
	case ESnakeRunState::Playing: return TEXT("Playing");
	case ESnakeRunState::Paused: return TEXT("Paused");
	case ESnakeRunState::Dying: return TEXT("Dying");
	case ESnakeRunState::GameOver: return TEXT("GameOver");
	}
	return TEXT("Unknown");
}
}

ASnakeDesktopGameMode::ASnakeDesktopGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	PrimaryActorTick.bAllowTickOnDedicatedServer = false;
	HUDClass = ASnakeHud::StaticClass();
	DefaultPawnClass = nullptr;
	SpectatorClass = nullptr;
	bStartPlayersAsSpectators = true;
}

void ASnakeDesktopGameMode::StartPlay()
{
	Super::StartPlay();
	UE_LOG(LogSnakeIntegration, Display, TEXT("Startup map=%s mode=%s"),
		*GetWorld()->GetOutermost()->GetName(), *GetClass()->GetPathName());
	TryAttachDesktop();
}

void ASnakeDesktopGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!AttachedHud.IsValid())
	{
		TryAttachDesktop();
	}
	if (Controller && AttachedHud.IsValid())
	{
		Audio.Tick(DeltaSeconds);
		Controller->Tick(DeltaSeconds);
	}
}

void ASnakeDesktopGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ActivationChangedHandle.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().OnApplicationActivationStateChanged().Remove(ActivationChangedHandle);
	}
	ActivationChangedHandle.Reset();
	Audio.Detach();
	if (Controller)
	{
		Controller->OnStateChanged.RemoveAll(this);
		Controller->OnScoreChanged.RemoveAll(this);
		Controller.Reset();
	}
	AttachedHud.Reset();
	Super::EndPlay(EndPlayReason);
}

void ASnakeDesktopGameMode::TryAttachDesktop()
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
	ASnakeHud* Hud = Player && Player->IsLocalPlayerController() ? Cast<ASnakeHud>(Player->GetHUD()) : nullptr;
	if (!Viewport || !Hud || !FSlateApplication::IsInitialized())
	{
		UE_LOG(LogSnakeIntegration, VeryVerbose, TEXT("Waiting for desktop viewport=%d player=%d local=%d hud=%d slate=%d"),
			Viewport != nullptr, Player != nullptr, Player && Player->IsLocalPlayerController(),
			Hud != nullptr, FSlateApplication::IsInitialized());
		return;
	}

	FVector2D ViewportSize = FVector2D::ZeroVector;
	Viewport->GetViewportSize(ViewportSize);
	if (ViewportSize.X < 1.0 || ViewportSize.Y < 1.0)
	{
		UE_LOG(LogSnakeIntegration, VeryVerbose, TEXT("Waiting for positive desktop viewport size"));
		return;
	}

#if UE_BUILD_DEVELOPMENT
	FString Reference;
	const bool bPerfectFixture = FParse::Value(FCommandLine::Get(), TEXT("SnakeReference="), Reference)
		&& Reference.Equals(TEXT("Perfect"), ESearchCase::IgnoreCase);
	const TCHAR* SaveSlot = bPerfectFixture ? TEXT("SnakeDesktop-Perfect") : TEXT("SnakeDesktop");
#else
	const TCHAR* SaveSlot = TEXT("SnakeDesktop");
#endif
	const TSharedRef<FSnakeDesktopController> Game = Controller ? Controller.ToSharedRef() : MakeShared<FSnakeDesktopController>(SaveSlot);
	if (!Hud->AttachController(Game))
	{
		return;
	}
	AttachedHud = Hud;
	if (Controller)
	{
		return;
	}

	Controller = Game;
	Controller->OnStateChanged.AddUObject(this, &ASnakeDesktopGameMode::LogState);
	Controller->OnScoreChanged.AddUObject(this, &ASnakeDesktopGameMode::LogScore);
	Controller->Initialize(FIntPoint(FMath::RoundToInt32(ViewportSize.X), FMath::RoundToInt32(ViewportSize.Y)));
	ActivationChangedHandle = FSlateApplication::Get().OnApplicationActivationStateChanged().AddUObject(
		this, &ASnakeDesktopGameMode::OnApplicationActivationChanged);
	UE_LOG(LogSnakeIntegration, Display, TEXT("HUD attached to the local viewport"));

	if (Audio.Attach(*this, Game))
	{
		UE_LOG(LogSnakeIntegration, Display, TEXT("Audio bound: %d SoundWaves"), SnakeAudio::SoundBindings().Num());
	}
	else
	{
		UE_LOG(LogSnakeIntegration, Error, TEXT("Failed to bind Snake audio"));
	}

#if UE_BUILD_DEVELOPMENT
	if (bPerfectFixture)
	{
		UE_LOG(LogSnakeIntegration, Display, TEXT("Reference fixture=Perfect"));
		Controller->StartPerfectFixture();
	}
#endif
}

void ASnakeDesktopGameMode::OnApplicationActivationChanged(bool bIsActive)
{
	if (!bIsActive && Controller)
	{
		Controller->OnFocusLost();
	}
}

void ASnakeDesktopGameMode::LogState(ESnakeRunState State)
{
	UE_LOG(LogSnakeIntegration, Display, TEXT("State=%s Score=%d Best=%d Perfect=%d NewBest=%d"), StateName(State),
		Controller->GetSimulationState().Score, Controller->GetSettings().BestScore,
		Controller->WasLastRunPerfect(), Controller->WasLastRunNewBest());
}

void ASnakeDesktopGameMode::LogScore(int32 Score)
{
	UE_LOG(LogSnakeIntegration, Display, TEXT("Score=%d"), Score);
}

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
ASnakeDesktopGameMode* FindSnakeGame()
{
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::Game && Context.World())
		{
			return Context.World()->GetAuthGameMode<ASnakeDesktopGameMode>();
		}
	}
	return nullptr;
}

void RouteSlateKey(const FKey& Key)
{
	const FKeyEvent Event(Key, FModifierKeysState(), uint32{0}, false, 0, 0);
	FSlateApplication::Get().ProcessKeyDownEvent(Event);
	FSlateApplication::Get().ProcessKeyUpEvent(Event);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeConfiguredSceneTest, "SnakeMigration.Integration.ConfiguredScene",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSnakeConfiguredSceneTest::RunTest(const FString& Parameters)
{
	ASnakeDesktopGameMode* Game = FindSnakeGame();
	if (!TestTrue(TEXT("The configured standalone game has a mounted local HUD"),
		Game && Game->Controller && Game->AttachedHud.IsValid()))
	{
		return false;
	}

	TestEqual(TEXT("Startup uses the configured level package"), Game->GetWorld()->GetOutermost()->GetName(),
		FString(TEXT("/Game/Snake/Maps/SnakeDesktop")));
	TestTrue(TEXT("The normal launch leaves the Perfect fixture inactive"),
		Game->Controller->GetRunState() == ESnakeRunState::Title && !Game->Controller->WasLastRunPerfect());
	TestEqual(TEXT("The normal title starts at score zero"), Game->Controller->GetSimulationState().Score, 0);
	TInlineComponentArray<UAudioComponent*> Channels(Game);
	TestEqual(TEXT("The presenter registered its music, jingle and four effects channels"), Channels.Num(), 6);

	const FString Capture = FPaths::ProjectSavedDir() / TEXT("SnakeDesktop-Title.png");
	FScreenshotRequest::RequestScreenshot(Capture, true, false);
	const double Deadline = FPlatformTime::Seconds() + 10.0;
	const TWeakObjectPtr<ASnakeDesktopGameMode> WeakGame(Game);
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, WeakGame, Capture, Deadline]()
	{
		if (!FPaths::FileExists(Capture) && FPlatformTime::Seconds() < Deadline)
		{
			return false;
		}
		TestTrue(TEXT("The game window rendered a title screenshot"), FPaths::FileExists(Capture));
		ASnakeDesktopGameMode* LiveGame = WeakGame.Get();
		if (!TestTrue(TEXT("The startup game is still running"), LiveGame && LiveGame->Controller))
		{
			return true;
		}

		FSnakeDesktopController& Controller = *LiveGame->Controller;
		RouteSlateKey(EKeys::O);
		TestTrue(TEXT("O opens the settings overlay through Slate"), Controller.IsSettingsOpen());
		Controller.SetMusicVolume(0.35f);
		Controller.SetSfxVolume(0.65f);
		Controller.SetScreenShake(false);
		RouteSlateKey(EKeys::Escape);
		TestFalse(TEXT("Escape closes and saves the settings overlay"), Controller.IsSettingsOpen());
		RouteSlateKey(EKeys::Z);
		TestTrue(TEXT("A game-window key down opens Ready"), Controller.GetRunState() == ESnakeRunState::Ready);
		RouteSlateKey(EKeys::D);
		TestTrue(TEXT("A direction starts play through Slate"), Controller.GetRunState() == ESnakeRunState::Playing);
		FSnakeSimulationState ScoringStep = Controller.GetSimulationState();
		ScoringStep.Fruit = ScoringStep.Body[0] + ScoringStep.Direction;
		Controller.SetSimulationFixture(MoveTemp(ScoringStep));
		LiveGame->Tick(0.15f);
		TestEqual(TEXT("The game awards ten points for the controlled fruit"), Controller.GetSimulationState().Score, 10);
		RouteSlateKey(EKeys::P);
		TestTrue(TEXT("P pauses through Slate"), Controller.GetRunState() == ESnakeRunState::Paused);
		RouteSlateKey(EKeys::Escape);
		TestTrue(TEXT("Escape resumes through Slate"), Controller.GetRunState() == ESnakeRunState::Playing);
		for (int32 Step = 0; Step < 25 && Controller.GetRunState() == ESnakeRunState::Playing; ++Step)
		{
			LiveGame->Tick(0.15f);
		}
		TestTrue(TEXT("The native game enters Dying at a wall"), Controller.GetRunState() == ESnakeRunState::Dying);
		LiveGame->Tick(1.21f);
		TestTrue(TEXT("The game reaches Game Over"), Controller.GetRunState() == ESnakeRunState::GameOver);
		TestTrue(TEXT("A scored run writes the best score"), Controller.GetSettings().BestScore >= 10);
		LiveGame->Tick(0.51f);
		RouteSlateKey(EKeys::Enter);
		TestTrue(TEXT("Enter retries through Slate after the input lock"), Controller.GetRunState() == ESnakeRunState::Ready);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakePerfectSceneTest, "SnakeMigration.Integration.Perfect",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSnakePerfectSceneTest::RunTest(const FString& Parameters)
{
	const ASnakeDesktopGameMode* Game = FindSnakeGame();
	if (!TestTrue(TEXT("The Perfect fixture has a mounted local HUD"),
		Game && Game->Controller && Game->AttachedHud.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("The Development fixture finishes the board"), Game->Controller->WasLastRunPerfect()
		&& Game->Controller->GetRunState() == ESnakeRunState::GameOver);
	TestEqual(TEXT("The final fruit adds ten points"), Game->Controller->GetSimulationState().Score, 10);
	TestEqual(TEXT("The result persists the best score in the fixture profile"), Game->Controller->GetSettings().BestScore, 10);
	const FString Capture = FPaths::ProjectSavedDir() / TEXT("SnakeDesktop-Perfect.png");
	FScreenshotRequest::RequestScreenshot(Capture, true, false);
	const double Deadline = FPlatformTime::Seconds() + 10.0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Capture, Deadline]()
	{
		if (!FPaths::FileExists(Capture) && FPlatformTime::Seconds() < Deadline)
		{
			return false;
		}
		TestTrue(TEXT("The game window rendered a Perfect screenshot"), FPaths::FileExists(Capture));
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSnakeRestoredSceneTest, "SnakeMigration.Integration.Restored",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSnakeRestoredSceneTest::RunTest(const FString& Parameters)
{
	const ASnakeDesktopGameMode* Game = FindSnakeGame();
	if (!TestTrue(TEXT("The relaunched game has a mounted local HUD"), Game && Game->Controller && Game->AttachedHud.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("The game relaunches at Title"), Game->Controller->GetRunState() == ESnakeRunState::Title);
	const FSnakeSaveSettings& Settings = Game->Controller->GetSettings();
	TestTrue(TEXT("The scored run survives relaunch"), Settings.BestScore >= 10);
	TestEqual(TEXT("The Music setting survives relaunch"), Settings.MusicVolume, 0.35f);
	TestEqual(TEXT("The Sound effects setting survives relaunch"), Settings.SfxVolume, 0.65f);
	TestFalse(TEXT("The Screen shake setting survives relaunch"), Settings.bScreenShake);
	return true;
}
#endif
