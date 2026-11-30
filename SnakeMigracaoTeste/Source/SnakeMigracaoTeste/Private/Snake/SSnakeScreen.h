#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class FSnakeDesktopController;
class STextBlock;
enum class ESnakeDeathCause : uint8;
enum class ESnakeRunState : uint8;

namespace SnakePresentation
{
class FCanvas;
struct FBoardLayout;
}

class SSnakeScreen : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SSnakeScreen) {}
		SLATE_ARGUMENT(TSharedPtr<FSnakeDesktopController>, Controller)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	~SSnakeScreen() override;

	bool SupportsKeyboardFocus() const override { return true; }
	FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	void Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime) override;
	int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
		FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
	struct FFruitBurst
	{
		FIntPoint Cell;
		int32 Type;
		double StartedAt;
	};

	void OnRunStateChanged(ESnakeRunState State);
	void OnFruitEaten(FIntPoint Cell, int32 Type);
	void OnNearMiss(FIntPoint Cell);
	void OnMilestone(int32 Length);
	void OnSpeedChanged(float MovesPerSecond);
	void OnDeath(ESnakeDeathCause Cause);
	void OnPerfect();
	void Shake(float Strength, float Duration);
	void PaintEffects(SnakePresentation::FCanvas& Canvas, const SnakePresentation::FBoardLayout& Board) const;
	void PaintSnake(SnakePresentation::FCanvas& Canvas, const SnakePresentation::FBoardLayout& Board) const;

	TSharedPtr<FSnakeDesktopController> Controller;
	TSharedPtr<STextBlock> TitleLabel;
	TSharedPtr<STextBlock> NewBestLabel;
	TArray<FFruitBurst> FruitBursts;
	FIntPoint LastFruit = FIntPoint::NoneValue;
	FIntPoint MilestoneCell = FIntPoint::ZeroValue;
	FVector2f BoardShake = FVector2f::ZeroVector;
	double Clock = 0.0;
	double FruitAppearedAt = 0.0;
	double FruitEatenAt = -100.0;
	double NearMissAt = -100.0;
	double MilestoneAt = -100.0;
	double SpeedAt = -100.0;
	double DeathAt = -100.0;
	double PerfectAt = -100.0;
	double PendingDeathShakeAt = -1.0;
	double ShakeUntil = 0.0;
	float ShakeStrength = 0.0f;
	float ShakeDuration = 1.0f;
};
