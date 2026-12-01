#pragma once

#include "Math/Color.h"
#include "SnakeRun.h"
#include "UObject/WeakObjectPtrTemplates.h"
#include "Widgets/SLeafWidget.h"

class ASnakeGameMode;
class FSnakeBoardPaint;

namespace SnakePalette
{
	inline const FLinearColor LawnLight(FColor::FromHex(TEXT("A6DB78")));
	inline const FLinearColor LawnDark(FColor::FromHex(TEXT("93CF66")));
	inline const FLinearColor Hedge(FColor::FromHex(TEXT("4F9E45")));
	inline const FLinearColor HedgeDark(FColor::FromHex(TEXT("3B7D33")));
	inline const FLinearColor Background(FColor::FromHex(TEXT("FFF4D6")));
	inline const FLinearColor Body(FColor::FromHex(TEXT("FFB830")));
	inline const FLinearColor Belly(FColor::FromHex(TEXT("FFD976")));
	inline const FLinearColor Cheek(FColor::FromHex(TEXT("FF8FA3")));
	inline const FLinearColor Tongue(FColor::FromHex(TEXT("FF5C7A")));
	inline const FLinearColor Fruit[] = {FLinearColor(FColor::FromHex(TEXT("E8394B"))), FLinearColor(FColor::FromHex(TEXT("C2185B"))), FLinearColor(FColor::FromHex(TEXT("8E5BD6")))};
	inline const FLinearColor Leaf(FColor::FromHex(TEXT("5DBB4A")));
	inline const FLinearColor Stem(FColor::FromHex(TEXT("7A4A22")));
	inline const FLinearColor Outline(FColor::FromHex(TEXT("6B3A12")));
	inline const FLinearColor Pupil(FColor::FromHex(TEXT("2B1D14")));
	inline const FLinearColor Sweat(FColor::FromHex(TEXT("6EC6FF")));
	inline const FLinearColor Gold(FColor::FromHex(TEXT("FFD23F")));
	inline const FLinearColor Text(FColor::FromHex(TEXT("4A2C0F")));
	inline const FLinearColor Accent(FColor::FromHex(TEXT("FF6B6B")));
	inline const FLinearColor Dim(0.0f, 0.0f, 0.0f, 0.45f);
}

struct FSnakeBoardLayout
{
	FVector2D Origin = FVector2D::ZeroVector;
	double Cell = 0.0;
	double Scale = 1.0;
	double HudHeight = 0.0;
	FVector2D CellCenter(FVector2D GridCell) const { return Origin + (GridCell + FVector2D(0.5, 0.5)) * Cell; }
};

class SSnakeBoard : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSnakeBoard) {}
		SLATE_ARGUMENT(ASnakeGameMode*, GameMode)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	static FSnakeBoardLayout Measure(FVector2D Size, FIntPoint Grid);
	FVector2D GetShakeOffset() const { return ShakeOffset; }
	void Tick(const FGeometry& Geometry, double CurrentTime, float DeltaSeconds) override;
	int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
		FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
	FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override { return FVector2D::ZeroVector; }

private:
	enum class EExpression : uint8 { Neutral, Happy, Proud, Gasp, Cool, Faint, Sleepy };
	struct FParticle
	{
		FVector2D Cell;
		FVector2D Velocity;
		FLinearColor Color;
		double Started;
		double Lifetime;
		double Size;
		double Angle;
		double Spin;
		bool bConfetti;
	};
	struct FPopup { FIntPoint Cell; double Started; };

	void OnFruitEaten(FIntPoint Cell, int32 Type);
	void OnNearMiss(FIntPoint Cell);
	void OnMilestone(int32 Length);
	void OnSpeedChanged(double Speed);
	void OnDied(ESnakeDeathCause Cause);
	void OnCleared();
	void OnStateChanged(ESnakeRunState State);
	void SetExpression(EExpression NewExpression, double Duration = 0.0);
	void TryExpression(EExpression NewExpression, double Duration);
	void StartShake(double Strength, double Duration);
	void EmitParticles(FVector2D Cell, int32 Count, FLinearColor Color, double Speed, bool bConfetti);
	void PaintField(FSnakeBoardPaint& Paint, const FSnakeBoardLayout& Layout, FIntPoint Grid) const;
	void PaintEffects(FSnakeBoardPaint& Paint, const FSnakeBoardLayout& Layout, const FSnakeRun& Run) const;
	void PaintSnake(FSnakeBoardPaint& Paint, const FSnakeBoardLayout& Layout, const FSnakeRun& Run) const;
	void PaintFruit(FSnakeBoardPaint& Paint, const FSnakeBoardLayout& Layout, const FSnakeModelState& Model) const;

	TWeakObjectPtr<ASnakeGameMode> GameMode;
	TArray<FParticle> Particles;
	TArray<FPopup> Popups;
	FVector2D ShakeOffset = FVector2D::ZeroVector;
	FIntPoint ObservedFruit{-2, -2};
	double Time = 0.0;
	double ExpressionUntil = 0.0;
	double BlinkRemaining = 3.0;
	double BlinkUntil = 0.0;
	double TongueRemaining = 1.0;
	double TongueUntil = 0.0;
	double FruitAt = 0.0;
	double BumpAt = -1.0;
	double SquashAt = -1.0;
	double RainbowAt = -1.0;
	double SpeedAt = -1.0;
	double ShakeStrength = 0.0;
	double ShakeStart = 0.0;
	double ShakeDuration = 0.0;
	bool bDeathShakeStarted = false;
	EExpression Expression = EExpression::Sleepy;
};
