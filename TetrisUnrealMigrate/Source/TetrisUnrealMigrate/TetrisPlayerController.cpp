#include "TetrisPlayerController.h"

#include "Components/AudioComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Framework/Application/SlateApplication.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "Sound/SoundWave.h"
#include "TetrisAudio.h"
#include "TetrisGameView.h"
#include "TetrisValidation.h"
#include "UObject/ConstructorHelpers.h"

ATetrisPlayerController::ATetrisPlayerController()
#if UE_BUILD_DEVELOPMENT && !WITH_EDITOR
	: Match(FTetrisValidation::SelectSaveSlot())
#endif
{
	bShowMouseCursor = true;
	MusicComponent = CreateDefaultSubobject<UAudioComponent>(TEXT("Music"));
	MusicComponent->bAutoActivate = false;
	ClearCueComponent = CreateDefaultSubobject<UAudioComponent>(TEXT("LineClear"));
	ClearCueComponent->bAutoActivate = false;

	static const ConstructorHelpers::FObjectFinder<UTexture2D> Horizon(
		TEXT("/Game/Tetris/Media/T_Horizon.T_Horizon"));
	HorizonTexture = Horizon.Object;
	static const ConstructorHelpers::FObjectFinder<USoundWave> Music(
		TEXT("/Game/Tetris/Media/SW_MainTheme.SW_MainTheme"));
	MusicComponent->SetSound(Music.Object);
}

void ATetrisPlayerController::BeginPlay()
{
	Super::BeginPlay();
	InitializeGameplay();
}

void ATetrisPlayerController::ReceivedPlayer()
{
	Super::ReceivedPlayer();
	if (HasActorBegunPlay())
	{
		InitializeGameplay();
	}
}

void ATetrisPlayerController::InitializeGameplay()
{
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (GameView || !LocalPlayer || !LocalPlayer->ViewportClient || !FSlateApplication::IsInitialized())
	{
		return;
	}

	GameView = SNew(STetrisGameView)
		.HorizonTexture(HorizonTexture.Get())
		.OnPauseRequested(FSimpleDelegate::CreateUObject(this, &ATetrisPlayerController::ToggleMatchPause))
		.OnClearFlashFinished(FSimpleDelegate::CreateUObject(this, &ATetrisPlayerController::ConfirmClearFlash));
	LocalPlayer->ViewportClient->AddViewportWidgetContent(GameView.ToSharedRef());
	GameplayViewport = LocalPlayer->ViewportClient.Get();
	Match.OnEvent.AddUObject(this, &ATetrisPlayerController::HandleMatchEvent);

	FInputModeGameAndUI InputMode;
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
	FSlateApplication::Get().SetAllUserFocusToGameViewport();

	Match.StartMatch();
	TetrisAudio::StartMusic(*MusicComponent);
}

void ATetrisPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Match.OnEvent.RemoveAll(this);
#if UE_BUILD_DEVELOPMENT && !WITH_EDITOR
	if (bValidationFixtureStarted)
	{
		FTetrisValidation::DiscardFixtureSave(Match);
	}
#endif
	if (GameView)
	{
		if (UGameViewportClient* Viewport = GameplayViewport.Get())
		{
			Viewport->RemoveViewportWidgetContent(GameView.ToSharedRef());
		}
		GameView.Reset();
	}
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = BoundInputSubsystem.Get(); Subsystem && InputContext)
	{
		Subsystem->RemoveMappingContext(InputContext);
	}
	Super::EndPlay(EndPlayReason);
}

void ATetrisPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	UEnhancedInputComponent* Enhanced = Cast<UEnhancedInputComponent>(InputComponent);
	UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
	if (!Enhanced || !Subsystem || InputContext)
	{
		return;
	}

	InputContext = NewObject<UInputMappingContext>(this, TEXT("TetrisKeyboard"));
	const auto AddKey = [this](FName Name, const FKey& Key, bool bWhilePaused = false)
	{
		UInputAction* Action = NewObject<UInputAction>(InputContext.Get(), Name);
		Action->ValueType = EInputActionValueType::Boolean;
		Action->bTriggerWhenPaused = bWhilePaused;
		InputContext->MapKey(Action, Key);
		return Action;
	};

	const auto BindHorizontal = [this, Enhanced](UInputAction* Action, int32 Direction)
	{
		Enhanced->BindAction(Action, ETriggerEvent::Started, this, &ATetrisPlayerController::HandleHorizontal, Direction, true);
		Enhanced->BindAction(Action, ETriggerEvent::Completed, this, &ATetrisPlayerController::HandleHorizontal, Direction, false);
		Enhanced->BindAction(Action, ETriggerEvent::Canceled, this, &ATetrisPlayerController::HandleHorizontal, Direction, false);
	};
	BindHorizontal(AddKey(TEXT("MoveLeft"), EKeys::Left), -1);
	BindHorizontal(AddKey(TEXT("MoveRight"), EKeys::Right), 1);

	const UInputAction* SoftDrop = AddKey(TEXT("SoftDrop"), EKeys::Down);
	Enhanced->BindAction(SoftDrop, ETriggerEvent::Started, this, &ATetrisPlayerController::HandleSoftDrop, true);
	Enhanced->BindAction(SoftDrop, ETriggerEvent::Completed, this, &ATetrisPlayerController::HandleSoftDrop, false);
	Enhanced->BindAction(SoftDrop, ETriggerEvent::Canceled, this, &ATetrisPlayerController::HandleSoftDrop, false);

	Enhanced->BindAction(AddKey(TEXT("Rotate"), EKeys::Up), ETriggerEvent::Started, this, &ATetrisPlayerController::HandleRotate);
	Enhanced->BindAction(AddKey(TEXT("HardDrop"), EKeys::SpaceBar), ETriggerEvent::Started, this, &ATetrisPlayerController::HandleHardDrop);
	Enhanced->BindAction(AddKey(TEXT("Hold"), EKeys::C), ETriggerEvent::Started, this, &ATetrisPlayerController::HandleHold);
	Enhanced->BindAction(AddKey(TEXT("Pause"), EKeys::Escape, true), ETriggerEvent::Started, this, &ATetrisPlayerController::ToggleMatchPause);
	Subsystem->AddMappingContext(InputContext, 0);
	BoundInputSubsystem = Subsystem;
}

void ATetrisPlayerController::PlayerTick(float DeltaSeconds)
{
	Super::PlayerTick(DeltaSeconds);
	if (GameView)
	{
#if UE_BUILD_DEVELOPMENT && !WITH_EDITOR
		const ETetrisFixtureMode FixtureMode = FTetrisValidation::GetMode();
		if (FixtureMode == ETetrisFixtureMode::Smoke)
		{
			if (!bValidationFixtureStarted)
			{
				bValidationFixtureStarted = true;
				FTetrisValidation::RunPackagedSmoke(*this);
			}
			return;
		}
		if (!bValidationFixtureStarted && FixtureMode != ETetrisFixtureMode::None)
		{
			bValidationFixtureStarted = true;
			FTetrisValidation::ConfigureVisibleFixture(Match, FixtureMode);
			return;
		}
#endif
		GameView->AdvanceFlash(DeltaSeconds);
		Match.AdvanceTime(DeltaSeconds);
	}
}

void ATetrisPlayerController::FlushPressedKeys()
{
	Super::FlushPressedKeys();
	Match.SetHorizontalInput(-1, false);
	Match.SetHorizontalInput(1, false);
	Match.SetSoftDropInput(false);
}

void ATetrisPlayerController::HandleMatchEvent(ETetrisMatchEvent Event)
{
	const FTetrisMatchSnapshot Snapshot = Match.GetSnapshot();
	GameView->SetSnapshot(Snapshot);
	switch (Event)
	{
	case ETetrisMatchEvent::RowsPendingClear:
		GameView->StartClearFlash(Snapshot.PendingRows);
		break;
	case ETetrisMatchEvent::RowsCleared:
		TetrisAudio::PlayLineClear(*ClearCueComponent);
		break;
	case ETetrisMatchEvent::PauseChanged:
		MusicComponent->SetPaused(Snapshot.bPaused);
		ClearCueComponent->SetPaused(Snapshot.bPaused);
		break;
	default:
		break;
	}
}

void ATetrisPlayerController::HandleHorizontal(int32 Direction, bool bPressed)
{
	Match.SetHorizontalInput(Direction, bPressed);
}

void ATetrisPlayerController::HandleSoftDrop(bool bPressed)
{
	Match.SetSoftDropInput(bPressed);
}

void ATetrisPlayerController::HandleRotate()
{
	Match.RotateClockwise();
}

void ATetrisPlayerController::HandleHardDrop()
{
	Match.HardDrop();
}

void ATetrisPlayerController::HandleHold()
{
	Match.HoldPiece();
}

void ATetrisPlayerController::ToggleMatchPause()
{
	Match.SetPaused(!Match.GetSnapshot().bPaused);
}

void ATetrisPlayerController::ConfirmClearFlash()
{
	Match.ConfirmClearAnimation();
}
