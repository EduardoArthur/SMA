#pragma once

#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Math/Vector2D.h"
#include "Misc/Optional.h"
#include "SnakePlayerController.generated.h"

class FSnakeRun;
class UInputAction;
class UInputMappingContext;

class FSnakePointerInput
{
public:
	void PressMouse(FSnakeRun& Run, const FVector2D& Position, bool bEmulatedFromTouch = false);
	void MoveMouse(FSnakeRun& Run, const FVector2D& Position);
	void ReleaseMouse();
	void Touch(FSnakeRun& Run, FTouchId Finger, ETouchType::Type Type, const FVector2D& Position);
	void Reset();
	bool IsMouseDown() const { return bMouseDown; }

private:
	void Move(FSnakeRun& Run, const FVector2D& Position);

	FVector2D Anchor = FVector2D::ZeroVector;
	TOptional<FTouchId> ActiveFinger;
	bool bMouseDown = false;
};

UCLASS()
class ASnakePlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	bool InputKey(const FInputKeyEventArgs& Params) override;
	bool InputTouch(FTouchId TouchId, ETouchType::Type Type, const FVector2D& TouchLocation, float Force, uint64 Timestamp) override;
	void FlushPressedKeys() override;
	void ResetPointerInput();

protected:
	void BeginPlay() override;
	void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	void SetupInputComponent() override;
	void PlayerTick(float DeltaSeconds) override;

private:
	enum class ESnakeAction : uint8
	{
		Up,
		Down,
		Left,
		Right,
		Pause,
		Settings,
	};

	void MapAction(FName Name, ESnakeAction Action, const FKey& FirstKey, const FKey& SecondKey = FKey());
	void RouteKeyboardPress(FSnakeRun& Run, const FKey& Key) const;
	void RouteAction(FSnakeRun& Run, ESnakeAction Action) const;
	FSnakeRun* FindRun() const;
	static FVector2D ToCanvas(const FSnakeRun& Run, const FVector2D& Position);

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> KeyMappings;

	TMap<const UInputAction*, ESnakeAction> Actions;
	FSnakePointerInput Pointer;
};
