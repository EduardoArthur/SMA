#include "SnakePlayerController.h"

#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputKeyEventArgs.h"
#include "InputMappingContext.h"
#include "Math/UnrealMathUtility.h"
#include "SnakeGameMode.h"
#include "UnrealClient.h"

void FSnakePointerInput::PressMouse(FSnakeRun& Run, const FVector2D& Position, bool bEmulatedFromTouch)
{
	if (bEmulatedFromTouch || bMouseDown || ActiveFinger.IsSet() || Run.IsSettingsOpen())
	{
		return;
	}
	bMouseDown = true;
	Anchor = Position;
	Run.Tap();
}

void FSnakePointerInput::MoveMouse(FSnakeRun& Run, const FVector2D& Position)
{
	if (bMouseDown)
	{
		Move(Run, Position);
	}
}

void FSnakePointerInput::ReleaseMouse()
{
	bMouseDown = false;
}

void FSnakePointerInput::Touch(FSnakeRun& Run, FTouchId Finger, ETouchType::Type Type, const FVector2D& Position)
{
	if (Finger.GetIndex() != ETouchIndex::Touch1)
	{
		return;
	}
	if (Type == ETouchType::Began)
	{
		if (!ActiveFinger.IsSet() && !bMouseDown && !Run.IsSettingsOpen())
		{
			ActiveFinger = Finger;
			Anchor = Position;
			Run.Tap();
		}
		return;
	}
	if (!ActiveFinger.IsSet() || ActiveFinger.GetValue() != Finger)
	{
		return;
	}
	if (Type == ETouchType::Ended)
	{
		ActiveFinger.Reset();
	}
	else if (Type == ETouchType::Moved || Type == ETouchType::FirstMove)
	{
		Move(Run, Position);
	}
}

void FSnakePointerInput::Move(FSnakeRun& Run, const FVector2D& Position)
{
	const FVector2D Delta = Position - Anchor;
	if (Run.IsSettingsOpen() || Delta.SizeSquared() < FMath::Square(FSnakeRules::SwipeThreshold))
	{
		return;
	}
	const FIntPoint Direction = FMath::Abs(Delta.Y) > FMath::Abs(Delta.X)
		? FIntPoint(0, Delta.Y > 0.0 ? 1 : -1)
		: FIntPoint(Delta.X > 0.0 ? 1 : -1, 0);
	Run.RequestTurn(Direction);
	Anchor = Position;
}

void FSnakePointerInput::Reset()
{
	ActiveFinger.Reset();
	bMouseDown = false;
}

void ASnakePlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController())
	{
		return;
	}
	bShowMouseCursor = true;
	FInputModeGameAndUI InputMode;
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	if (UGameViewportClient* GameViewport = GetWorld()->GetGameViewport())
	{
		if (FSceneViewport* Viewport = GameViewport->GetGameViewport())
		{
			InputMode.SetWidgetToFocus(Viewport->GetWidget().Pin());
		}
	}
	SetInputMode(InputMode);
}

void ASnakePlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Input = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(); Input && KeyMappings)
		{
			Input->RemoveMappingContext(KeyMappings);
		}
	}
	Super::EndPlay(EndPlayReason);
}

void ASnakePlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (KeyMappings)
	{
		return;
	}
	KeyMappings = NewObject<UInputMappingContext>(this);
	MapAction(TEXT("SnakeMoveUp"), ESnakeAction::Up, EKeys::Up, EKeys::W);
	MapAction(TEXT("SnakeMoveDown"), ESnakeAction::Down, EKeys::Down, EKeys::S);
	MapAction(TEXT("SnakeMoveLeft"), ESnakeAction::Left, EKeys::Left, EKeys::A);
	MapAction(TEXT("SnakeMoveRight"), ESnakeAction::Right, EKeys::Right, EKeys::D);
	MapAction(TEXT("SnakePause"), ESnakeAction::Pause, EKeys::Escape, EKeys::P);
	MapAction(TEXT("SnakeSettings"), ESnakeAction::Settings, EKeys::O);
	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Input = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
		{
			Input->AddMappingContext(KeyMappings, 0);
		}
	}
}

void ASnakePlayerController::MapAction(FName Name, ESnakeAction Action, const FKey& FirstKey, const FKey& SecondKey)
{
	UInputAction* InputAction = NewObject<UInputAction>(KeyMappings, Name);
	InputAction->ValueType = EInputActionValueType::Boolean;
	KeyMappings->MapKey(InputAction, FirstKey);
	if (SecondKey.IsValid())
	{
		KeyMappings->MapKey(InputAction, SecondKey);
	}
	Actions.Add(InputAction, Action);
}

bool ASnakePlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	const bool bEngineHandled = Super::InputKey(Params);
	FSnakeRun* Run = FindRun();
	if (!Run)
	{
		return bEngineHandled;
	}
	if (Params.Key == EKeys::LeftMouseButton)
	{
		if (Params.Event == IE_Released && !Params.bIsTouchEvent)
		{
			Pointer.ReleaseMouse();
		}
		else if (Params.Event == IE_Pressed || Params.Event == IE_DoubleClick)
		{
			FVector2D Position;
			if (GetMousePosition(Position.X, Position.Y))
			{
				Pointer.PressMouse(*Run, ToCanvas(*Run, Position), Params.bIsTouchEvent);
			}
		}
		return true;
	}
	if (Params.Key.IsValid() && Params.Key.IsDigital() && !Params.Key.IsMouseButton() && !Params.Key.IsTouch()
		&& !Params.Key.IsGamepadKey() && !Params.Key.IsGesture())
	{
		if (Params.Event == IE_Pressed)
		{
			RouteKeyboardPress(*Run, Params.Key);
		}
		return true;
	}
	return bEngineHandled;
}

void ASnakePlayerController::RouteKeyboardPress(FSnakeRun& Run, const FKey& Key) const
{
	if (KeyMappings)
	{
		// Route each mapped press in arrival order before Enhanced Input aggregates the frame's key states.
		for (const FEnhancedActionKeyMapping& Mapping : KeyMappings->GetMappings())
		{
			if (Mapping.Key == Key)
			{
				RouteAction(Run, Actions.FindChecked(Mapping.Action.Get()));
				return;
			}
		}
	}
	Run.Tap(true);
}

void ASnakePlayerController::RouteAction(FSnakeRun& Run, ESnakeAction Action) const
{
	switch (Action)
	{
	case ESnakeAction::Up:
		Run.RequestTurn(FIntPoint(0, -1));
		break;
	case ESnakeAction::Down:
		Run.RequestTurn(FIntPoint(0, 1));
		break;
	case ESnakeAction::Left:
		Run.RequestTurn(FIntPoint(-1, 0));
		break;
	case ESnakeAction::Right:
		Run.RequestTurn(FIntPoint(1, 0));
		break;
	case ESnakeAction::Pause:
		if (Run.IsSettingsOpen())
		{
			Run.CloseSettings();
		}
		else
		{
			Run.TogglePause();
		}
		break;
	case ESnakeAction::Settings:
		if (Run.IsSettingsOpen())
		{
			Run.CloseSettings();
		}
		else
		{
			Run.OpenSettings();
		}
		break;
	}
}

bool ASnakePlayerController::InputTouch(FTouchId TouchId, ETouchType::Type Type, const FVector2D& TouchLocation, float Force, uint64 Timestamp)
{
	if (FSnakeRun* Run = FindRun())
	{
		Pointer.Touch(*Run, TouchId, Type, ToCanvas(*Run, TouchLocation));
		return true;
	}
	return Super::InputTouch(TouchId, Type, TouchLocation, Force, Timestamp);
}

void ASnakePlayerController::PlayerTick(float DeltaSeconds)
{
	Super::PlayerTick(DeltaSeconds);
	if (Pointer.IsMouseDown())
	{
		FVector2D Position;
		if (FSnakeRun* Run = FindRun(); Run && GetMousePosition(Position.X, Position.Y))
		{
			Pointer.MoveMouse(*Run, ToCanvas(*Run, Position));
		}
	}
}

void ASnakePlayerController::FlushPressedKeys()
{
	Super::FlushPressedKeys();
	ResetPointerInput();
	if (FSnakeRun* Run = FindRun())
	{
		Run->LoseFocus();
	}
}

void ASnakePlayerController::ResetPointerInput()
{
	Pointer.Reset();
}

FSnakeRun* ASnakePlayerController::FindRun() const
{
	UWorld* World = GetWorld();
	ASnakeGameMode* Mode = World ? World->GetAuthGameMode<ASnakeGameMode>() : nullptr;
	return Mode ? &Mode->GetRun() : nullptr;
}

FVector2D ASnakePlayerController::ToCanvas(const FSnakeRun& Run, const FVector2D& Position)
{
	const FIntPoint Size = Run.GetViewportSize();
	const double Scale = FMath::Min(static_cast<double>(Size.X) / FSnakeRun::ReferenceViewportSize.X,
		static_cast<double>(Size.Y) / FSnakeRun::ReferenceViewportSize.Y);
	return Position / Scale;
}
