#include "SnakeBoardWidget.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Rendering/DrawElements.h"
#include "SnakePlayerController.h"
#include "SnakeSaveGame.h"
#include "Styling/CoreStyle.h"

namespace
{
	using namespace SnakePresentation;

	const FLinearColor LawnLight(FColor(166, 219, 120));
	const FLinearColor LawnDark(FColor(147, 207, 102));
	const FLinearColor Hedge(FColor(79, 158, 69));
	const FLinearColor HedgeDark(FColor(59, 125, 51));
	const FLinearColor BodyColor(FColor(255, 184, 48));
	const FLinearColor BellyColor(FColor(255, 217, 118));
	const FLinearColor Cheek(FColor(255, 143, 163));
	const FLinearColor Pupil(FColor(43, 29, 20));
	const FLinearColor Sweat(FColor(110, 198, 255));
	const FLinearColor Leaf(FColor(93, 187, 74));
	const FLinearColor Stem(FColor(122, 74, 34));
	const FLinearColor FruitColors[] = {FLinearColor(FColor(232, 57, 75)),
		FLinearColor(FColor(194, 24, 91)), FLinearColor(FColor(142, 91, 214))};
	const FSlateRoundedBoxBrush RoundBrush(FLinearColor::White);

	FLinearColor WithAlpha(FLinearColor Color, float Alpha)
	{
		Color.A = Alpha;
		return Color;
	}

	struct FBoardPaint
	{
		const FGeometry& Geometry;
		FSlateWindowElementList& Elements;
		int32 Layer;
		FVector2D Origin;
		double Cell;

		FVector2D Center(FVector2D GridCell) const { return Origin + (GridCell + FVector2D(0.5)) * Cell; }

		void Box(FVector2D At, FVector2D Size, FLinearColor Color, const FSlateBrush* Brush = nullptr) const
		{
			FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(At)),
				Brush ? Brush : FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, Color);
		}

		void Disk(FVector2D At, double Radius, FLinearColor Color) const
		{
			Box(At - FVector2D(Radius), FVector2D(Radius * 2.0), Color, &RoundBrush);
		}

		void Line(const TArray<FVector2D>& Points, float Width, FLinearColor Color) const
		{
			if (Points.Num() >= 2)
			{
				FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(), Points,
					ESlateDrawEffect::None, Color, true, Width);
			}
		}

		void Stroke(const TArray<FVector2D>& Points, double Width, FLinearColor Color) const
		{
			const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
			for (int32 Index = 1; Index < Points.Num(); ++Index)
			{
				const FVector2D Start = Points[Index - 1];
				const FVector2D End = Points[Index];
				const FVector2D Delta = End - Start;
				const FVector2D Size(Delta.Size(), Width);
				const FVector2D Corner = (Start + End - Size) * 0.5;
				FSlateDrawElement::MakeRotatedBox(Elements, Layer,
					Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Corner)), White, ESlateDrawEffect::NoPixelSnapping,
					FMath::Atan2(Delta.Y, Delta.X), TOptional<FVector2f>(), FSlateDrawElement::RelativeToElement, Color);
			}
		}
	};

	void DrawLawn(FBoardPaint& Paint, FIntPoint Grid, double Rim)
	{
		const double Cell = Paint.Cell;
		const FVector2D Outer = Paint.Origin - FVector2D(Cell * 0.5);
		const FVector2D OuterSize = FVector2D(Grid + FIntPoint(1)) * Cell;
		TArray<FVector2D> Bumps;
		for (int32 X = 0; X <= (Grid.X + 1) * 2; ++X)
		{
			Bumps.Add(Outer + FVector2D(X * Cell * 0.5, 0.0));
			Bumps.Add(Outer + FVector2D(X * Cell * 0.5, OuterSize.Y));
		}
		for (int32 Y = 1; Y < (Grid.Y + 1) * 2; ++Y)
		{
			Bumps.Add(Outer + FVector2D(0.0, Y * Cell * 0.5));
			Bumps.Add(Outer + FVector2D(OuterSize.X, Y * Cell * 0.5));
		}
		++Paint.Layer;
		for (const FVector2D Bump : Bumps)
		{
			Paint.Disk(Bump, Cell * 0.25 + Rim, Outline);
		}
		Paint.Box(Outer - FVector2D(Rim), OuterSize + FVector2D(Rim * 2), Outline);
		++Paint.Layer;
		for (const FVector2D Bump : Bumps)
		{
			Paint.Disk(Bump, Cell * 0.25, HedgeDark);
		}
		++Paint.Layer;
		Paint.Box(Outer, OuterSize, Hedge);
		++Paint.Layer;
		for (int32 Y = 0; Y < Grid.Y; ++Y)
		{
			for (int32 X = 0; X < Grid.X; ++X)
			{
				Paint.Box(Paint.Origin + FVector2D(X, Y) * Cell, FVector2D(Cell), (X + Y) % 2 ? LawnDark : LawnLight);
			}
		}
	}

	void DrawFruit(FBoardPaint& Paint, const FSnakeModel& Model, double Age, double Time, double Rim)
	{
		const FIntPoint Fruit = Model.GetFruitCell();
		if (Fruit == FSnakeModel::NoFruit)
		{
			return;
		}
		const FIntPoint Gap = Model.GetBody()[0] - Fruit;
		const bool bPanic = FMath::Abs(Gap.X) + FMath::Abs(Gap.Y) <= 3;
		const FVector2D Look = FVector2D(Gap).GetSafeNormal();
		FVector2D Center = Paint.Center(FVector2D(Fruit));
		if (bPanic)
		{
			Center.X += FMath::Sin(Time * 2.0 * UE_PI * 18.0) * Paint.Cell * 0.05;
		}
		const double Pop = Age < 0.14 ? FMath::Lerp(0.0, 1.15, Age / 0.14)
			: FMath::Lerp(1.15, 1.0, FMath::Clamp((Age - 0.14) / 0.06, 0.0, 1.0));
		const double C = Paint.Cell * Pop;
		if (C < 1.0)
		{
			return;
		}
		Center.Y += FMath::Sin(Time * (2.0 * UE_PI / 1.2)) * C * 0.025;
		Rim *= Pop;
		const int32 Type = Model.GetFruitType();
		TArray<FVector2D> Lobes{Center};
		FVector2D Face = Center;
		double Radius = C * 0.38;
		++Paint.Layer;
		if (Type == 1)
		{
			Lobes = {Center + FVector2D(-0.16, 0.12) * C, Center + FVector2D(0.17, 0.16) * C};
			const TArray<FVector2D> Stems{Lobes[0], Center + FVector2D(0.02, -0.32) * C, Lobes[1]};
			Paint.Line(Stems, Rim * 2.0, Outline);
			Paint.Line(Stems, Rim, Leaf);
			Face = Lobes[1];
			Radius = C * 0.20;
		}
		else
		{
			const TArray<FVector2D> FruitStem{Center + FVector2D(0.0, -0.25) * C, Center + FVector2D(0.03, -0.47) * C};
			Paint.Line(FruitStem, Rim * 2.0, Outline);
			Paint.Line(FruitStem, Rim, Stem);
			Paint.Line({Center + FVector2D(0.03, -0.39) * C, Center + FVector2D(0.25, -0.47) * C}, C * 0.10, Leaf);
			if (Type == 2)
			{
				Lobes.Reset();
				for (const FVector2D Offset : {FVector2D(-0.24, -0.14), FVector2D(0.0, -0.14), FVector2D(0.24, -0.14),
					FVector2D(-0.12, 0.07), FVector2D(0.12, 0.07), FVector2D(0.0, 0.28)})
				{
					Lobes.Add(Center + Offset * C);
				}
				Face.Y += C * 0.05;
				Radius = C * 0.135;
			}
		}
		++Paint.Layer;
		for (const FVector2D Lobe : Lobes)
		{
			Paint.Disk(Lobe, Radius + Rim, Outline);
		}
		++Paint.Layer;
		for (const FVector2D Lobe : Lobes)
		{
			Paint.Disk(Lobe, Radius, FruitColors[Type]);
			Paint.Disk(Lobe - FVector2D(Radius * 0.35), Radius * 0.22, WithAlpha(FLinearColor::White, 0.72f));
		}
		++Paint.Layer;
		const double FaceScale = Type == 2 ? C * 0.20 : Radius;
		for (const double Side : {-1.0, 1.0})
		{
			const FVector2D Eye = Face + FVector2D(Side * 0.31, 0.025) * FaceScale;
			if (bPanic)
			{
				Paint.Disk(Eye, FaceScale * 0.22, Pupil);
				Paint.Disk(Eye, FaceScale * 0.17, FLinearColor::White);
				Paint.Disk(Eye + Look * FaceScale * 0.07, FaceScale * 0.08, Pupil);
			}
			else
			{
				Paint.Disk(Eye, FaceScale * 0.105, Pupil);
			}
		}
		const double Smile = bPanic ? -0.10 : 0.14;
		Paint.Line({Face + FVector2D(-0.22, 0.32) * FaceScale, Face + FVector2D(0.0, 0.32 + Smile) * FaceScale,
			Face + FVector2D(0.22, 0.32) * FaceScale}, FMath::Max(0.8, Rim * 0.5), Pupil);
		if (bPanic)
		{
			Paint.Disk(Face + FVector2D(0.65, -0.48) * FaceScale, FaceScale * 0.13, Sweat);
		}
	}

	void DrawSnake(FBoardPaint& Paint, const FSnakeRunController& Run, double Time, double DeathAge,
		double ChompAge, double NearMissAge, double MilestoneAge, double Rim)
	{
		const FSnakeModel& Model = Run.GetModel();
		const TArray<FIntPoint>& Body = Model.GetBody();
		const TArray<FIntPoint>& Prev = Model.GetPreviousBody();
		const FVector2D Direction(Model.GetDirection());
		const FVector2D Across(-Direction.Y, Direction.X);
		const double Cell = Paint.Cell;
		const double Alpha = Run.GetTickAlpha();
		TArray<FVector2D> Path;
		Path.Reserve(Body.Num() + 1);
		Path.Add(Paint.Center(FMath::Lerp(FVector2D(Prev[0]), FVector2D(Body[0]), Alpha)));
		for (int32 Index = 1; Index < Body.Num(); ++Index)
		{
			Path.Add(Paint.Center(FVector2D(Body[Index])));
		}
		if (Prev.Num() == Body.Num())
		{
			Path.Add(Paint.Center(FMath::Lerp(FVector2D(Prev.Last()), FVector2D(Body.Last()), Alpha)));
		}
	for (int32 Index = Path.Num() - 1; Index > 0; --Index)
	{
		if (Path[Index].Equals(Path[Index - 1], 0.01))
		{
			Path.RemoveAt(Index, 1, EAllowShrinking::No);
		}
	}
		if (DeathAge < FSnakeRunController::DeathSequenceSeconds)
		{
			Path[0] += Direction * Cell * 0.2 * FMath::Sin(UE_PI * FMath::Clamp(DeathAge / 0.2, 0.0, 1.0));
			const double Gap = FMath::Min(0.03, 0.6 / Path.Num());
			for (int32 Index = 0; Index < Path.Num(); ++Index)
			{
				const double Wave = (DeathAge - 0.30 - Gap * Index) / 0.2;
				if (Wave > 0.0 && Wave < 1.0)
				{
					Path[Index].Y -= Cell * 0.15 * FMath::Sin(UE_PI * Wave);
				}
			}
		}
		++Paint.Layer;
	Paint.Stroke(Path, Cell * 0.8 + Rim * 2, Outline);
		for (const FVector2D Point : Path)
		{
			Paint.Disk(Point, Cell * 0.4 + Rim, Outline);
		}
		++Paint.Layer;
	Paint.Stroke(Path, Cell * 0.8, BodyColor);
		for (const FVector2D Point : Path)
		{
			Paint.Disk(Point, Cell * 0.4, BodyColor);
		}
		++Paint.Layer;
		TArray<FVector2D> Belly = Path;
		for (FVector2D& Point : Belly)
		{
			Point -= FVector2D(Cell * 0.06);
		}
	Paint.Stroke(Belly, Cell * 0.25, BellyColor);
		if (MilestoneAge < 0.60)
		{
			const double Wave = MilestoneAge / 0.6 * (Path.Num() + 6) - 3.0;
			++Paint.Layer;
			for (int32 Index = 0; Index < Path.Num(); ++Index)
			{
				const float Opacity = FMath::Clamp(1.0 - FMath::Abs(Index - Wave) / 3.0, 0.0, 1.0);
				if (Opacity > 0.0f)
				{
					const uint8 Hue = FMath::Fmod(Index * 23.0 + Time * 255.0, 255.0);
					Paint.Disk(Path[Index], Cell * 0.39, WithAlpha(FLinearColor::MakeFromHSV8(Hue, 166, 255), Opacity));
				}
			}
		}
		++Paint.Layer;
		const FVector2D Head = Path[0];
		const double Radius = Cell * (0.50 + 0.035 * FMath::Max(0.0, 1.0 - ChompAge / 0.4));
		Paint.Disk(Head, Radius + Rim, Outline);
		Paint.Disk(Head, Radius, BodyColor);
		++Paint.Layer;
		const bool bFaint = Run.GetState() == ESnakeRunState::Dying
			|| (Run.GetState() == ESnakeRunState::GameOver && !Run.WasPerfect());
		for (const double Side : {-1.0, 1.0})
		{
			const FVector2D Eye = Head + (Direction * 0.24 + Across * Side * 0.36) * Radius;
			Paint.Disk(Head + (-Direction * 0.25 + Across * Side * 0.62) * Radius, Radius * 0.16, Cheek);
			if (bFaint)
			{
				const FVector2D A = (Direction + Across) * Radius * 0.14;
				const FVector2D B = (Direction - Across) * Radius * 0.14;
				Paint.Line({Eye - A, Eye + A}, Rim * 0.7, Pupil);
				Paint.Line({Eye - B, Eye + B}, Rim * 0.7, Pupil);
			}
			else
			{
				Paint.Disk(Eye, Radius * 0.27 + Rim * 0.45, Outline);
				Paint.Disk(Eye, Radius * 0.27, FLinearColor::White);
				Paint.Disk(Eye + Direction * Radius * 0.08, Radius * 0.14, Pupil);
			}
		}
		const FVector2D Mouth = Head + Direction * Radius * 0.68;
		if (NearMissAge < 0.6 || ChompAge < 0.23)
		{
			Paint.Disk(Mouth, Radius * 0.12, Pupil);
		}
		else
		{
			Paint.Line({Mouth - Across * Radius * 0.15, Mouth + Direction * Radius * 0.06,
				Mouth + Across * Radius * 0.15}, FMath::Max(0.8, Rim * 0.55), Pupil);
		}
	}
}

void SSnakeBoardWidget::Construct(const FArguments& Args)
{
	Owner = Args._Owner;
	SetVisibility(EVisibility::HitTestInvisible);
	if (ASnakePlayerController* Player = Owner.Get())
	{
		FSnakeRunController& Run = Player->GetRunController();
		Run.OnFruitEaten.AddSP(this, &SSnakeBoardWidget::FruitEaten);
		Run.OnNearMiss.AddSP(this, &SSnakeBoardWidget::NearMiss);
		Run.OnSpeedChanged.AddSP(this, &SSnakeBoardWidget::SpeedChanged);
		Run.OnMilestoneReached.AddSP(this, &SSnakeBoardWidget::Milestone);
		Run.OnDied.AddSP(this, &SSnakeBoardWidget::Died);
		Run.OnBoardCleared.AddSP(this, &SSnakeBoardWidget::BoardCleared);
		Run.OnStateChanged.AddSP(this, &SSnakeBoardWidget::StateChanged);
	}
}

FVector2D SSnakeBoardWidget::ComputeDesiredSize(float LayoutScaleMultiplier) const
{
	return FVector2D::ZeroVector;
}

void SSnakeBoardWidget::Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime)
{
	Time += DeltaTime;
	Bursts.RemoveAll([this](const FBurst& Burst) { return Time - Burst.Started >= (Burst.bScore ? 0.6 : 0.95); });
	if (const ASnakePlayerController* Player = Owner.Get())
	{
		const FIntPoint Fruit = Player->GetRunController().GetModel().GetFruitCell();
		if (Fruit != LastFruit)
		{
			LastFruit = Fruit;
			FruitAt = Time;
		}
	}
	Invalidate(EInvalidateWidgetReason::Paint);
}

int32 SSnakeBoardWidget::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
	FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const
{
	const FVector2D Size = Geometry.GetLocalSize();
	FBoardPaint Paint{Geometry, Elements, LayerId, FVector2D::ZeroVector, 0.0};
	Paint.Box(FVector2D::ZeroVector, Size, SnakePresentation::Cream);
	const ASnakePlayerController* Player = Owner.Get();
	if (!Player || Player->GetRunController().GetModel().GetBody().IsEmpty())
	{
		return LayerId;
	}
	const FSnakeRunController& Run = Player->GetRunController();
	const FSnakeModel& Model = Run.GetModel();
	const FIntPoint Grid = Model.GetGridSize();
	const double Scale = SnakePresentation::CanvasScale(Size);
	const FVector2D Canvas = Size / Scale;
	const FVector2D Area = Canvas - FVector2D(32.0, 96.0);
	const double BoardFit = FMath::Min(Area.X / (Grid.X + 1), Area.Y / (Grid.Y + 1));
	// Each side of the hedge extends by half a cell, a scallop and the outline.
	const double HedgeFit = FMath::Min((Canvas.X - 16.0) / (Grid.X + 1.66), (Canvas.Y - 68.0) / (Grid.Y + 1.66));
	const double CellLogical = FMath::Max(4.0, FMath::FloorToDouble(FMath::Min(BoardFit, HedgeFit)));
	Paint.Cell = CellLogical * Scale;
	const FVector2D LogicalOrigin = FVector2D(16.0, 80.0) + (Area - FVector2D(Grid) * CellLogical) * 0.5;
	Paint.Origin = FVector2D(FMath::FloorToDouble(LogicalOrigin.X), FMath::FloorToDouble(LogicalOrigin.Y)) * Scale;
	const double ShakeAge = Time - ShakeAt;
	if (ShakeAge >= 0.0 && ShakeAge < ShakeDuration && Player->GetSaveData()->IsScreenShakeEnabled())
	{
		const double Strength = ShakeStrength * Scale * (1.0 - ShakeAge / ShakeDuration);
		Paint.Origin += FVector2D(FMath::Sin(ShakeAge * 146.0), FMath::Cos(ShakeAge * 183.0)) * Strength;
	}
	const double Rim = FMath::Max(2.0 * Scale, Paint.Cell * 0.08);
	DrawLawn(Paint, Grid, Rim);
	++Paint.Layer;
	const double SpeedAge = Time - SpeedAt;
	if (SpeedAge < 0.25)
	{
		const FVector2D Forward(Model.GetDirection());
		const FVector2D Across(-Forward.Y, Forward.X);
		const FVector2D Head = Paint.Center(FVector2D(Model.GetBody()[0]));
		for (const double Side : {-1.0, 1.0})
		{
			for (int32 Index = 0; Index < 3; ++Index)
			{
				const FVector2D Start = Head + (Across * Side * (0.55 + Index * 0.18) - Forward * (Index * 0.23 + 0.2)) * Paint.Cell;
				Paint.Line({Start, Start - Forward * Paint.Cell * 0.58}, Rim, WithAlpha(FLinearColor::White, 1.0 - SpeedAge / 0.25));
			}
		}
	}
	const double NearMissAge = Time - NearMissAt;
	if (NearMissAge < 0.6)
	{
		const FVector2D Center = Paint.Center(FVector2D(NearMissCell));
		Paint.Disk(Center, Paint.Cell * (0.15 + 0.55 * NearMissAge), WithAlpha(Sweat, 0.8 * (1.0 - NearMissAge / 0.6)));
	}
	for (const FBurst& Burst : Bursts)
	{
		const double Age = Time - Burst.Started;
		const double Life = Burst.bScore ? 0.6 : 0.95;
		const double Fade = FMath::Clamp(1.0 - Age / Life, 0.0, 1.0);
		const FVector2D Center = Paint.Center(Burst.Cell);
		for (int32 Index = 0; Index < Burst.Count; ++Index)
		{
			const double Angle = Index * 2.399963;
			const FVector2D Ray(FMath::Cos(Angle), FMath::Sin(Angle));
			const FVector2D Offset = Ray * Age * (1.6 + (Index % 5) * 0.35) + FVector2D(0.0, Age * Age * 1.8);
			const FLinearColor Color = Burst.bScore ? (Index % 4 ? Burst.Color : FLinearColor::White)
				: FLinearColor::MakeFromHSV8((Index * 37) % 255, 160, 255);
			Paint.Disk(Center + Offset * Paint.Cell, Paint.Cell * (0.035 + Fade * 0.065), WithAlpha(Color, Fade));
		}
		if (Burst.bScore)
		{
			FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", FMath::RoundToInt(19.5 * Scale));
			Font.OutlineSettings.OutlineSize = FMath::RoundToInt(3.0 * Scale);
			Font.OutlineSettings.OutlineColor = WithAlpha(Outline, Fade);
			const FVector2D Position = Center - FVector2D(16.0 * Scale, Paint.Cell * (0.6 + Age * 1.6));
			FSlateDrawElement::MakeText(Elements, Paint.Layer, Geometry.ToPaintGeometry(FVector2D(Paint.Cell),
				FSlateLayoutTransform(Position)), FString(TEXT("+10")), Font, ESlateDrawEffect::None,
				WithAlpha(FLinearColor::White, Fade));
		}
	}
	DrawFruit(Paint, Model, Time - FruitAt, Time, Rim);
	DrawSnake(Paint, Run, Time, Time - DeathAt, Time - ChompAt, NearMissAge, Time - MilestoneAt, Rim);
	return Paint.Layer;
}

void SSnakeBoardWidget::FruitEaten(FIntPoint Cell, int32 Type)
{
	ChompAt = Time;
	FruitAt = Time;
	Bursts.Add({FVector2D(Cell), FruitColors[Type], Time, 13, true});
	Shake(2.0f, 0.10f);
}

void SSnakeBoardWidget::NearMiss(FIntPoint Cell)
{
	NearMissAt = Time;
	NearMissCell = Cell;
}

void SSnakeBoardWidget::SpeedChanged(float Rate)
{
	SpeedAt = Time;
}

void SSnakeBoardWidget::Milestone(int32 Length)
{
	MilestoneAt = Time;
	if (const ASnakePlayerController* Player = Owner.Get())
	{
		Bursts.Add({FVector2D(Player->GetRunController().GetModel().GetBody()[0]), Gold, Time, 30, false});
	}
}

void SSnakeBoardWidget::Died(ESnakeDeathCause Cause)
{
	DeathAt = Time;
	Shake(8.0f, 0.40f);
	ShakeAt += 0.30;
}

void SSnakeBoardWidget::BoardCleared()
{
	if (const ASnakePlayerController* Player = Owner.Get())
	{
		const FVector2D Grid(Player->GetRunController().GetModel().GetGridSize());
		Bursts.Add({(Grid - FVector2D(1.0)) * 0.5, Gold, Time, 60, false});
	}
	Shake(5.0f, 0.30f);
}

void SSnakeBoardWidget::StateChanged(ESnakeRunState State)
{
	if (State == ESnakeRunState::Ready)
	{
		Bursts.Reset();
		FruitAt = Time;
		ChompAt = NearMissAt = SpeedAt = MilestoneAt = DeathAt = ShakeAt = -10.0;
	}
}

void SSnakeBoardWidget::Shake(float Strength, float Duration)
{
	ShakeAt = Time;
	ShakeStrength = Strength;
	ShakeDuration = Duration;
}
