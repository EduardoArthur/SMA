#pragma once

#include "CoreMinimal.h"
#include "SnakeModel.h"
#include "Widgets/SLeafWidget.h"

class ASnakePlayerController;
class FSnakeRunController;
enum class ESnakeRunState : uint8;

namespace SnakePresentation
{
	inline const FLinearColor Cream = FLinearColor::FromSRGBColor(FColor(255, 244, 214));
	inline const FLinearColor Outline = FLinearColor::FromSRGBColor(FColor(107, 58, 18));
	inline const FLinearColor TextBrown = FLinearColor::FromSRGBColor(FColor(74, 44, 15));
	inline const FLinearColor Gold = FLinearColor::FromSRGBColor(FColor(255, 210, 63));
	inline const FLinearColor Coral = FLinearColor::FromSRGBColor(FColor(255, 107, 107));

	inline float CanvasScale(FVector2D Size)
	{
		return FMath::Max(0.01, FMath::Min(Size.X / 1280.0, Size.Y / 720.0));
	}
}

class SSnakeBoardWidget : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSnakeBoardWidget) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ASnakePlayerController>, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual void Tick(const FGeometry& AllottedGeometry, double CurrentTime, float DeltaTime) override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
		FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
	struct FBurst
	{
		FVector2D Cell;
		FLinearColor Color;
		double Started;
		int32 Count;
		bool bScore;
	};

	void FruitEaten(FIntPoint Cell, int32 Type);
	void NearMiss(FIntPoint Cell);
	void SpeedChanged(float Rate);
	void Milestone(int32 Length);
	void Died(ESnakeDeathCause Cause);
	void BoardCleared();
	void StateChanged(ESnakeRunState State);
	void Shake(float Strength, float Duration);

	TWeakObjectPtr<ASnakePlayerController> Owner;
	TArray<FBurst> Bursts;
	FIntPoint LastFruit = FSnakeModel::NoFruit;
	FIntPoint NearMissCell = FIntPoint::ZeroValue;
	double Time = 0.0;
	double FruitAt = -10.0;
	double ChompAt = -10.0;
	double NearMissAt = -10.0;
	double SpeedAt = -10.0;
	double MilestoneAt = -10.0;
	double DeathAt = -10.0;
	double ShakeAt = -10.0;
	float ShakeStrength = 0.0f;
	float ShakeDuration = 1.0f;
};
