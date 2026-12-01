#include "SSnakeBoard.h"

#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "SnakeGameMode.h"
#include "SnakeSaveGame.h"
#include "Styling/CoreStyle.h"

using namespace SnakePalette;

class FSnakeBoardPaint
{
public:
	explicit FSnakeBoardPaint(const FGeometry& Geometry) : Transform(Geometry.GetAccumulatedRenderTransform()) {}

	void Polygon(TArrayView<const FVector2D> Points, const FLinearColor& Ink)
	{
		const SlateIndex First = static_cast<SlateIndex>(Vertices.Num());
		const FColor Color = Ink.ToFColor(true);
		for (const FVector2D& Point : Points)
		{
			Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(Point), FVector2f(0.5f, 0.5f), Color));
		}
		for (int32 Index = 1; Index + 1 < Points.Num(); ++Index)
		{
			Indices.Add(First);
			Indices.Add(static_cast<SlateIndex>(First + Index));
			Indices.Add(static_cast<SlateIndex>(First + Index + 1));
		}
	}

	void Rect(const FVector2D& A, const FVector2D& Size, const FLinearColor& Ink)
	{
		const FVector2D Corners[] = {A, A + FVector2D(Size.X, 0), A + Size, A + FVector2D(0, Size.Y)};
		Polygon(Corners, Ink);
	}

	void Line(const FVector2D& A, const FVector2D& B, double Width, const FLinearColor& Ink)
	{
		const FVector2D Forward = (B - A).GetSafeNormal();
		const FVector2D Side = FVector2D(-Forward.Y, Forward.X) * Width * 0.5;
		const FVector2D Corners[] = {A - Side, B - Side, B + Side, A + Side};
		Polygon(Corners, Ink);
	}

	void Circle(const FVector2D& At, double Radius, const FLinearColor& Ink, double ScaleX = 1.0, double ScaleY = 1.0, FVector2D Axis = FVector2D(1, 0))
	{
		constexpr int32 Segments = 20;
		FVector2D Points[Segments];
		const FVector2D Side(-Axis.Y, Axis.X);
		for (int32 Index = 0; Index < Segments; ++Index)
		{
			const double Angle = UE_DOUBLE_TWO_PI * Index / Segments;
			Points[Index] = At + (Axis * FMath::Cos(Angle) * ScaleX + Side * FMath::Sin(Angle) * ScaleY) * Radius;
		}
		Polygon(Points, Ink);
	}

	void Arc(const FVector2D& At, double Radius, double From, double To, double Width, const FLinearColor& Ink)
	{
		constexpr int32 Steps = 12;
		FVector2D Previous = At + FVector2D(FMath::Cos(From), FMath::Sin(From)) * Radius;
		for (int32 Index = 1; Index <= Steps; ++Index)
		{
			const double Angle = FMath::Lerp(From, To, static_cast<double>(Index) / Steps);
			const FVector2D Next = At + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius;
			Line(Previous, Next, Width, Ink);
			Previous = Next;
		}
	}

	void Star(const FVector2D& At, double Radius, const FLinearColor& Ink)
	{
		for (int32 Index = 0; Index < 8; ++Index)
		{
			const double A = -UE_DOUBLE_HALF_PI + Index * UE_DOUBLE_PI / 4.0;
			const double B = A + UE_DOUBLE_PI / 4.0;
			const double Inner = Radius * 0.45;
			const FVector2D Triangle[] = {At, At + FVector2D(FMath::Cos(A), FMath::Sin(A)) * (Index % 2 ? Inner : Radius),
				At + FVector2D(FMath::Cos(B), FMath::Sin(B)) * (Index % 2 ? Radius : Inner)};
			Polygon(Triangle, Ink);
		}
	}

	void Flush(FSlateWindowElementList& Elements, int32 Layer)
	{
		const FSlateBrush* White = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
		FSlateDrawElement::MakeCustomVerts(Elements, Layer, FSlateApplication::Get().GetRenderer()->GetResourceHandle(*White),
			Vertices, Indices, nullptr, 0, 0);
		Vertices.Reset();
		Indices.Reset();
	}

private:
	FSlateRenderTransform Transform;
	TArray<FSlateVertex> Vertices;
	TArray<SlateIndex> Indices;
};

namespace
{
constexpr double HudHeight = 80.0;
constexpr double Margin = 16.0;
constexpr double FruitSpawnDuration = 0.2;
constexpr double TongueDuration = 0.4;

FVector2D InterpolatedHead(const FSnakeModelState& Model, double Alpha)
{
	const FIntPoint Old = Model.PreviousBody.IsEmpty() ? Model.Body[0] : Model.PreviousBody[0];
	return FMath::Lerp(FVector2D(Old), FVector2D(Model.Body[0]), Alpha);
}
}

void SSnakeBoard::Construct(const FArguments& Args)
{
	GameMode = Args._GameMode;
	FSnakeRunEvents& Events = Args._GameMode->GetRun().GetEvents();
	Events.FruitEaten.AddSP(this, &SSnakeBoard::OnFruitEaten);
	Events.NearMiss.AddSP(this, &SSnakeBoard::OnNearMiss);
	Events.MilestoneReached.AddSP(this, &SSnakeBoard::OnMilestone);
	Events.SpeedChanged.AddSP(this, &SSnakeBoard::OnSpeedChanged);
	Events.Died.AddSP(this, &SSnakeBoard::OnDied);
	Events.BoardCleared.AddSP(this, &SSnakeBoard::OnCleared);
	Events.StateChanged.AddSP(this, &SSnakeBoard::OnStateChanged);
	OnStateChanged(Args._GameMode->GetRun().GetState());
}

FSnakeBoardLayout SSnakeBoard::Measure(FVector2D Size, FIntPoint Grid)
{
	const FIntPoint Reference = FSnakeRun::ReferenceViewportSize;
	const double Scale = FMath::Min(Size.X / Reference.X, Size.Y / Reference.Y);
	if (Scale <= 0.0 || Grid.X <= 0 || Grid.Y <= 0)
	{
		return {};
	}
	const FVector2D Area = Size / Scale - FVector2D(Margin * 2, HudHeight + Margin);
	const double Cell = FMath::Max(4.0, FMath::FloorToDouble(FMath::Min(Area.X / (Grid.X + 1), Area.Y / (Grid.Y + 1))));
	const FVector2D Centered = FVector2D(Margin, HudHeight) + (Area - FVector2D(Grid) * Cell) * 0.5;
	const FVector2D Origin(FMath::FloorToDouble(Centered.X), FMath::FloorToDouble(Centered.Y));
	return {Origin * Scale, Cell * Scale, Scale, HudHeight * Scale};
}

void SSnakeBoard::Tick(const FGeometry& Geometry, double CurrentTime, float DeltaSeconds)
{
	const ASnakeGameMode* Mode = GameMode.Get();
	if (!Mode)
	{
		return;
	}
	Time += DeltaSeconds;
	if (ExpressionUntil > 0.0 && Time >= ExpressionUntil)
	{
		SetExpression(EExpression::Neutral);
	}
	if (Expression == EExpression::Neutral)
	{
		BlinkRemaining -= DeltaSeconds;
		TongueRemaining -= DeltaSeconds;
		if (BlinkRemaining <= 0.0)
		{
			BlinkUntil = Time + 0.1;
			BlinkRemaining = FMath::FRandRange(2.0, 4.0);
		}
		if (TongueRemaining <= 0.0)
		{
			TongueUntil = Time + TongueDuration;
			TongueRemaining = FMath::FRandRange(1.5, 3.0);
		}
	}
	const FIntPoint FruitCell = Mode->GetRun().GetModel().GetState().Fruit;
	if (FruitCell != ObservedFruit)
	{
		ObservedFruit = FruitCell;
		FruitAt = Time;
	}
	Particles.RemoveAll([this](const FParticle& Particle) { return Time - Particle.Started >= Particle.Lifetime; });
	Popups.RemoveAll([this](const FPopup& Popup) { return Time - Popup.Started >= 0.6; });
	if (BumpAt >= 0.0 && !bDeathShakeStarted && Time - BumpAt >= FSnakeRules::DeathFreeze)
	{
		bDeathShakeStarted = true;
		StartShake(8.0, 0.4);
	}
	ShakeOffset = FVector2D::ZeroVector;
	if (Mode->GetSaveData().bScreenShake && ShakeDuration > 0.0 && Time - ShakeStart < ShakeDuration)
	{
		const double Strength = ShakeStrength * (1.0 - (Time - ShakeStart) / ShakeDuration);
		ShakeOffset = FVector2D(FMath::FRandRange(-1.0, 1.0), FMath::FRandRange(-1.0, 1.0)) * Strength;
	}
	Invalidate(EInvalidateWidgetReason::Paint);
}

int32 SSnakeBoard::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
	FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	FSnakeBoardPaint Paint(Geometry);
	const FVector2D Size(Geometry.GetLocalSize());
	Paint.Rect(FVector2D::ZeroVector, Size, Background);
	const ASnakeGameMode* Mode = GameMode.Get();
	if (!Mode)
	{
		Paint.Flush(Elements, Layer);
		return Layer;
	}
	const FSnakeRun& Run = Mode->GetRun();
	const FSnakeModelState& Model = Run.GetModel().GetState();
	FSnakeBoardLayout Layout = Measure(Size, Model.GridSize);
	if (Layout.Cell <= 0.0)
	{
		Paint.Flush(Elements, Layer);
		return Layer;
	}
	Layout.Origin += ShakeOffset * Layout.Scale;
	PaintField(Paint, Layout, Model.GridSize);
	PaintEffects(Paint, Layout, Run);
	Paint.Flush(Elements, Layer);
	for (const FPopup& Popup : Popups)
	{
		const double Alpha = (Time - Popup.Started) / 0.6;
		const double Rise = 1.0 - FMath::Pow(1.0 - Alpha, 3.0);
		const FVector2D Pos = Layout.CellCenter(FVector2D(Popup.Cell)) - FVector2D(Layout.Cell * 0.52, (0.5 + Rise) * Layout.Cell);
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), static_cast<float>(Layout.Cell * 0.6),
			FFontOutlineSettings(FMath::Max(2, FMath::RoundToInt32(Layout.Cell * 0.12)), Outline));
		FSlateDrawElement::MakeText(Elements, Layer + 1, Geometry.ToPaintGeometry(FVector2f(Layout.Cell * 2.0, Layout.Cell), FSlateLayoutTransform(FVector2f(Pos))),
			FString::Printf(TEXT("+%d"), FSnakeRules::PointsPerFruit), Font, ESlateDrawEffect::None, FLinearColor(1, 1, 1, static_cast<float>(1.0 - Alpha * Alpha)));
	}
	PaintFruit(Paint, Layout, Model);
	PaintSnake(Paint, Layout, Run);
	if (!Model.Body.IsEmpty())
	{
		Paint.Flush(Elements, Layer + 2);
	}
	return Layer + 2;
}

void SSnakeBoard::PaintField(FSnakeBoardPaint& Paint, const FSnakeBoardLayout& Layout, FIntPoint Grid) const
{
	const double C = Layout.Cell;
	const double O = FMath::Max(2.0 * Layout.Scale, 0.08 * C);
	const FVector2D Start = Layout.Origin - FVector2D(C * 0.5, C * 0.5);
	const FVector2D Size = (FVector2D(Grid) + FVector2D(1, 1)) * C;
	const FVector2D Corners[] = {Start, Start + FVector2D(Size.X, 0), Start + Size, Start + FVector2D(0, Size.Y)};
	const auto PaintBumps = [&](double Radius, const FLinearColor& Ink)
	{
		for (int32 Edge = 0; Edge < 4; ++Edge)
		{
			const FVector2D A = Corners[Edge];
			const FVector2D B = Corners[(Edge + 1) % 4];
			const int32 Count = FMath::Max(1, FMath::RoundToInt32((B - A).Size() / (C * 0.5)));
			for (int32 Index = 0; Index < Count; ++Index)
			{
				Paint.Circle(FMath::Lerp(A, B, static_cast<double>(Index) / Count), Radius, Ink);
			}
		}
	};
	PaintBumps(C * 0.25 + O, Outline);
	Paint.Rect(Start - FVector2D(O, O), Size + FVector2D(O * 2.0, O * 2.0), Outline);
	PaintBumps(C * 0.25, HedgeDark);
	Paint.Rect(Start, Size, Hedge);
	for (int32 Y = 0; Y < Grid.Y; ++Y)
	{
		for (int32 X = 0; X < Grid.X; ++X)
		{
			Paint.Rect(Layout.Origin + FVector2D(X, Y) * C, FVector2D(C, C), (X + Y) % 2 ? LawnDark : LawnLight);
		}
	}
}

void SSnakeBoard::PaintEffects(FSnakeBoardPaint& Paint, const FSnakeBoardLayout& Layout, const FSnakeRun& Run) const
{
	const double C = Layout.Cell;
	for (const FParticle& Particle : Particles)
	{
		const double Age = Time - Particle.Started;
		const double Alpha = Age / Particle.Lifetime;
		if (Particle.bConfetti)
		{
			const FVector2D Pos = Layout.CellCenter(Particle.Cell + Particle.Velocity * Age + FVector2D(0, 9.0 * Age * Age));
			const double Angle = Particle.Angle + Particle.Spin * Age;
			const FVector2D A = FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * C * Particle.Size;
			const FVector2D B(-A.Y * 0.55, A.X * 0.55);
			const FVector2D Corners[] = {Pos - A - B, Pos + A - B, Pos + A + B, Pos - A + B};
			Paint.Polygon(Corners, Particle.Color);
		}
		else
		{
			const double Travel = FMath::Min(Age, 0.35) * (1.0 - 0.5 * Alpha);
			Paint.Circle(Layout.CellCenter(Particle.Cell + Particle.Velocity * Travel), C * Particle.Size * (1.0 - Alpha), Particle.Color);
		}
	}
	const FSnakeModelState& Model = Run.GetModel().GetState();
	if (SpeedAt < 0.0 || Time - SpeedAt >= 0.25 || Model.Body.IsEmpty())
	{
		return;
	}
	const FVector2D Head = Layout.CellCenter(InterpolatedHead(Model, Run.GetTickAlpha()));
	const FVector2D Back = -FVector2D(Model.Direction);
	const FVector2D Side(Back.Y, -Back.X);
	const FLinearColor Ink(1, 1, 1, static_cast<float>(0.6 * (1.0 - (Time - SpeedAt) / 0.25)));
	for (double Offset : {-0.85, -0.6, 0.6, 0.85})
	{
		const FVector2D Start = Head + (Back * 0.4 + Side * Offset) * C;
		Paint.Line(Start, Start + Back * C * (0.7 - FMath::Abs(Offset) * 0.3), C * 0.07, Ink);
	}
}

void SSnakeBoard::PaintSnake(FSnakeBoardPaint& Paint, const FSnakeBoardLayout& Layout, const FSnakeRun& Run) const
{
	const FSnakeModelState& Model = Run.GetModel().GetState();
	const int32 Length = Model.Body.Num();
	if (Length == 0)
	{
		return;
	}
	const double C = Layout.Cell;
	const double O = FMath::Max(2.0 * Layout.Scale, 0.08 * C);
	const FVector2D Forward(Model.Direction);
	TArray<FVector2D, TInlineAllocator<32>> Points;
	const auto AppendPoint = [&](FVector2D Cell)
	{
		const FVector2D Point = Layout.CellCenter(Cell);
		if (Points.IsEmpty() || (Points.Last() - Point).SizeSquared() > 0.01 * Layout.Scale * Layout.Scale)
		{
			Points.Add(Point);
		}
	};
	AppendPoint(InterpolatedHead(Model, Run.GetTickAlpha()));
	for (int32 Index = 1; Index < Length; ++Index)
	{
		AppendPoint(FVector2D(Model.Body[Index]));
	}
	if (Model.PreviousBody.Num() >= Length)
	{
		AppendPoint(FMath::Lerp(FVector2D(Model.PreviousBody[Length - 1]), FVector2D(Model.Body.Last()), Run.GetTickAlpha()));
	}
	if (BumpAt >= 0.0)
	{
		const double Age = Time - BumpAt;
		Points[0] += Forward * C * 0.2 * FMath::Sin(UE_DOUBLE_PI * FMath::Clamp(Age / 0.2, 0.0, 1.0));
		const double Gap = FMath::Min(0.03, 0.6 / Points.Num());
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			const double Hop = (Age - FSnakeRules::DeathFreeze - Index * Gap) / 0.2;
			if (Hop > 0.0 && Hop < 1.0)
			{
				Points[Index].Y -= C * 0.15 * FMath::Sin(UE_DOUBLE_PI * Hop);
			}
		}
	}
	const auto StrokeBody = [&](double Radius, FVector2D Offset, const FLinearColor& Ink)
	{
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			Paint.Line(Points[Index - 1] + Offset, Points[Index] + Offset, Radius * 2.0, Ink);
		}
		for (const FVector2D& Point : Points)
		{
			Paint.Circle(Point + Offset, Radius, Ink);
		}
	};
	StrokeBody(C * 0.4 + O, FVector2D::ZeroVector, Outline);
	StrokeBody(C * 0.4, FVector2D::ZeroVector, Body);
	StrokeBody(C * 0.125, FVector2D(-0.06, -0.06) * C, Belly);
	if (RainbowAt >= 0.0 && Time - RainbowAt < 0.8)
	{
		const double Wave = (Time - RainbowAt) / 0.6 * (Points.Num() + 6) - 3;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			const double Strength = FMath::Clamp(1.0 - FMath::Abs(Index - Wave) / 3.0, 0.0, 1.0);
			if (Strength > 0.0)
			{
				const FLinearColor Rainbow = FLinearColor::MakeFromHSV8(static_cast<uint8>(FMath::Fmod(Index * 0.09 + Time, 1.0) * 255.0), 166, 255);
				Paint.Circle(Points[Index], C * 0.4, Rainbow.CopyWithNewOpacity(static_cast<float>(Strength)));
			}
		}
	}
	const FVector2D Head = Points[0];
	const FVector2D Side = Model.Direction.X < 0 ? FVector2D(0, 1) : FVector2D(-Forward.Y, Forward.X);
	const double Age = Time - SquashAt;
	const double Squash = SquashAt >= 0.0 && Age < 0.4 ? FMath::Exp(-Age * 14.0) * FMath::Cos(Age * 28.0) * 0.25 : 0.0;
	const double Radius = C * 0.5;
	const double LineWidth = FMath::Max(Layout.Scale * 1.4, Radius * 0.09);
	const auto Face = [&](double X, double Y) { return Head + (Forward * X * (1.0 - Squash) + Side * Y * (1.0 + Squash)) * Radius; };
	if (Expression == EExpression::Neutral && TongueUntil > Time)
	{
		const double Reach = FMath::Sin(UE_DOUBLE_PI * (TongueUntil - Time) / TongueDuration);
		const double Tip = 0.9 + 0.6 * Reach;
		Paint.Line(Face(0.5, 0), Face(Tip, 0), LineWidth, Tongue);
		Paint.Line(Face(Tip, 0), Face(Tip + 0.2 * Reach, -0.14 * Reach), LineWidth, Tongue);
		Paint.Line(Face(Tip, 0), Face(Tip + 0.2 * Reach, 0.14 * Reach), LineWidth, Tongue);
	}
	Paint.Circle(Head, Radius + O, Outline, 1.0 - Squash, 1.0 + Squash, Forward);
	Paint.Circle(Head, Radius, Body, 1.0 - Squash, 1.0 + Squash, Forward);
	for (double Sign : {-1.0, 1.0})
	{
		const double Y = 0.44 * Sign;
		const FVector2D Eye = Face(0.15, Y);
		if (Expression != EExpression::Cool)
		{
			Paint.Circle(Face(-0.4, 0.58 * Sign), Radius * 0.15, Cheek.CopyWithNewOpacity(0.65f));
		}
		switch (Expression)
		{
		case EExpression::Faint:
			Paint.Line(Face(0.0, Y - 0.15), Face(0.30, Y + 0.15), LineWidth, Pupil);
			Paint.Line(Face(0.0, Y + 0.15), Face(0.30, Y - 0.15), LineWidth, Pupil);
			break;
		case EExpression::Proud:
			Paint.Star(Eye, Radius * 0.34 + O * 0.6, Outline);
			Paint.Star(Eye, Radius * 0.34, Gold);
			break;
		case EExpression::Cool:
			Paint.Line(Face(0.18, -0.5), Face(0.18, 0.5), LineWidth, Pupil);
			Paint.Circle(Eye, Radius * 0.33, Pupil, 0.75, 1.0, Forward);
			Paint.Line(Face(0.26, Y - 0.19), Face(0.32, Y + 0.08), LineWidth * 0.75, FLinearColor::White);
			break;
		case EExpression::Happy:
			Paint.Line(Face(0.03, Y - 0.20), Face(0.25, Y), LineWidth, Pupil);
			Paint.Line(Face(0.25, Y), Face(0.03, Y + 0.20), LineWidth, Pupil);
			break;
		default:
			if (Expression == EExpression::Sleepy || (Expression == EExpression::Neutral && BlinkUntil > Time))
			{
				Paint.Line(Face(0.15, Y - 0.27), Face(0.15, Y + 0.27), LineWidth, Pupil);
			}
			else
			{
				Paint.Circle(Eye, Radius * 0.36 + O * 0.6, Outline);
				Paint.Circle(Eye, Radius * 0.36, FLinearColor::White);
				Paint.Circle(Face(0.25, Y), Radius * (Expression == EExpression::Gasp ? 0.08 : 0.18), Pupil);
			}
			break;
		}
	}
	if (Expression == EExpression::Gasp)
	{
		Paint.Arc(Face(0.68, 0), Radius * 0.12, 0, UE_DOUBLE_TWO_PI, LineWidth, Pupil);
		Paint.Circle(Face(-0.35, -0.8), Radius * 0.12, Sweat, 1.35, 0.8, Forward);
	}
	else if (Expression == EExpression::Happy)
	{
		Paint.Circle(Face(0.6, 0), Radius * 0.20, Pupil, 0.87, 1.0, Forward);
		Paint.Circle(Face(0.68, 0.04), Radius * 0.09, Tongue);
	}
	else if (Expression == EExpression::Cool)
	{
		const FVector2D At = Head + FVector2D(0, -Radius * 0.96);
		const FVector2D R[] = {At + FVector2D(-0.50, 0) * Radius, At + FVector2D(-0.52, -0.46) * Radius,
			At + FVector2D(-0.23, -0.23) * Radius, At + FVector2D(0, -0.60) * Radius,
			At + FVector2D(0.23, -0.23) * Radius, At + FVector2D(0.52, -0.46) * Radius, At + FVector2D(0.50, 0) * Radius};
		const FVector2D Center = At + FVector2D(0, -0.1) * Radius;
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(R); ++Index)
		{
			const FVector2D Triangle[] = {Center, R[Index], R[(Index + 1) % UE_ARRAY_COUNT(R)]};
			Paint.Polygon(Triangle, Gold);
		}
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(R); ++Index)
		{
			Paint.Line(R[Index], R[(Index + 1) % UE_ARRAY_COUNT(R)], O, Outline);
		}
	}
	else if (Expression == EExpression::Faint)
	{
		for (int32 Index = 0; Index < 3; ++Index)
		{
			const double Angle = Time * 4.0 + Index * UE_DOUBLE_TWO_PI / 3.0;
			const FVector2D At = Head + FVector2D(FMath::Cos(Angle) * 0.6, -1.15 + FMath::Sin(Angle) * 0.18) * Radius;
			Paint.Star(At, Radius * 0.2 + O * 0.6, Outline);
			Paint.Star(At, Radius * 0.2, Gold);
		}
	}
	else if (Expression == EExpression::Sleepy)
	{
		const double Alpha = FMath::Fmod(Time, 1.5) / 1.5;
		const FVector2D At = Head + FVector2D(0.5, -1.1 - Alpha * 0.5) * Radius;
		const FVector2D A = At + FVector2D(-0.22, -0.22) * Radius;
		const FVector2D B = At + FVector2D(0.22, -0.22) * Radius;
		const FVector2D Cc = At + FVector2D(-0.22, 0.22) * Radius;
		const FVector2D D = At + FVector2D(0.22, 0.22) * Radius;
		const FLinearColor Ink = Text.CopyWithNewOpacity(static_cast<float>(1.0 - Alpha));
		Paint.Line(A, B, LineWidth, Ink);
		Paint.Line(B, Cc, LineWidth, Ink);
		Paint.Line(Cc, D, LineWidth, Ink);
	}
	else if (Expression == EExpression::Proud)
	{
		Paint.Line(Face(0.53, -0.15), Face(0.66, 0), LineWidth, Pupil);
		Paint.Line(Face(0.66, 0), Face(0.53, 0.15), LineWidth, Pupil);
	}
}

void SSnakeBoard::PaintFruit(FSnakeBoardPaint& Paint, const FSnakeBoardLayout& Layout, const FSnakeModelState& Model) const
{
	if (Model.Fruit == FSnakeModelState::NoFruit || Model.Body.IsEmpty())
	{
		return;
	}
	const int32 Type = FMath::Clamp(Model.FruitType, 0, FSnakeRules::FruitTypeCount - 1);
	const FIntPoint Gap = Model.Body[0] - Model.Fruit;
	const bool bPanic = FMath::Abs(Gap.X) + FMath::Abs(Gap.Y) <= FSnakeRules::FruitPanicRange;
	const FVector2D Look = FVector2D(Gap).GetSafeNormal();
	const double K = FMath::Clamp((Time - FruitAt) / FruitSpawnDuration, 0.0, 1.0);
	const double Pop = K < 0.7 ? 1.15 * K / 0.7 : FMath::Lerp(1.15, 1.0, (K - 0.7) / 0.3);
	if (Pop <= 0.0)
	{
		return;
	}
	const double Wave = (FMath::Sin(Time * UE_DOUBLE_TWO_PI / 1.2) + 1.0) * 0.5;
	const double C = Layout.Cell * Pop;
	const double O = FMath::Max(2.0 * Layout.Scale, Layout.Cell * 0.08) * Pop;
	FVector2D Center = Layout.CellCenter(FVector2D(Model.Fruit));
	Center.Y -= Wave * C * 0.055;
	if (bPanic)
	{
		Center.X += FMath::Sin(Time * UE_DOUBLE_TWO_PI * 18.0) * Layout.Cell * 0.05;
	}
	const auto At = [&](double X, double Y) { return Center + FVector2D(X * (1.0 - 0.03 * Wave), Y * (1.0 + 0.06 * Wave)) * C; };
	const auto LeafAt = [&](FVector2D Position)
	{
		const FVector2D LeafPoints[] = {Position + FVector2D(-0.18, 0) * C, Position + FVector2D(0, -0.09) * C,
			Position + FVector2D(0.18, 0) * C, Position + FVector2D(0, 0.09) * C};
		Paint.Polygon(LeafPoints, Leaf);
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Paint.Line(LeafPoints[Index], LeafPoints[(Index + 1) % 4], O * 0.7, Outline);
		}
	};
	TArray<FVector2D, TInlineAllocator<6>> Pieces;
	FVector2D FaceCenter = Center;
	double FaceRadius = 0.38 * C;
	double PieceRadius = FaceRadius;
	if (Type == 1)
	{
		Pieces.Add(At(-0.16, 0.12));
		Pieces.Add(At(0.17, 0.16));
		FaceCenter = Pieces.Last();
		FaceRadius = PieceRadius = 0.2 * C;
		for (const FVector2D& Piece : Pieces)
		{
			Paint.Line(Piece, At(0.02, -0.32), O * 2.2, Outline);
			Paint.Line(Piece, At(0.02, -0.32), O, Leaf);
		}
	}
	else if (Type == 2)
	{
		for (const FVector2D& Offset : {FVector2D(-0.24, -0.14), FVector2D(0, -0.14), FVector2D(0.24, -0.14),
			FVector2D(-0.12, 0.07), FVector2D(0.12, 0.07), FVector2D(0, 0.28)})
		{
			Pieces.Add(At(Offset.X, Offset.Y));
		}
		FaceCenter = At(0, 0.07);
		FaceRadius = 0.2 * C;
		PieceRadius = 0.13 * C;
		LeafAt(At(0, -0.30));
	}
	else
	{
		Pieces.Add(Center);
		Paint.Line(At(0, -0.27), At(0.03, -0.48), O * 2.2, Outline);
		Paint.Line(At(0, -0.27), At(0.03, -0.48), O, Stem);
		LeafAt(At(0.16, -0.40));
	}
	for (const FVector2D& Piece : Pieces)
	{
		Paint.Circle(Piece, PieceRadius + O, Outline);
	}
	for (const FVector2D& Piece : Pieces)
	{
		Paint.Circle(Piece, PieceRadius, Fruit[Type], 1.0 - 0.03 * Wave, 1.0 + 0.06 * Wave);
		Paint.Circle(Piece + FVector2D(-0.35, -0.35) * PieceRadius, PieceRadius * 0.25, FLinearColor(1, 1, 1, 0.7f));
	}
	for (double Side : {-1.0, 1.0})
	{
		const FVector2D Eye = FaceCenter + FVector2D(0.3 * Side, -0.08) * FaceRadius;
		if (bPanic)
		{
			Paint.Circle(Eye, FaceRadius * 0.24, Outline);
			Paint.Circle(Eye, FaceRadius * 0.19, FLinearColor::White);
			Paint.Circle(Eye + Look * FaceRadius * 0.09, FaceRadius * 0.07, Pupil);
		}
		else
		{
			Paint.Circle(Eye, FaceRadius * 0.12, Pupil);
		}
	}
	const double MouthWidth = FMath::Max(0.8 * Layout.Scale, FaceRadius * 0.08);
	if (bPanic)
	{
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const double Y = Index % 2 == 0 ? 0.37 : 0.27;
			Paint.Line(FaceCenter + FVector2D(-0.2 + Index * 0.1, Y) * FaceRadius,
				FaceCenter + FVector2D(-0.1 + Index * 0.1, 0.64 - Y) * FaceRadius, MouthWidth, Pupil);
		}
		Paint.Circle(FaceCenter + FVector2D(0.75, -0.6) * FaceRadius, FaceRadius * 0.11, Sweat, 0.9, 1.5);
	}
	else
	{
		Paint.Arc(FaceCenter + FVector2D(0, 0.05) * FaceRadius, FaceRadius * 0.25, UE_DOUBLE_PI * 0.2, UE_DOUBLE_PI * 0.8, MouthWidth, Pupil);
	}
}

void SSnakeBoard::OnFruitEaten(FIntPoint Cell, int32 Type)
{
	TryExpression(EExpression::Happy, 0.4);
	SquashAt = Time;
	EmitParticles(FVector2D(Cell), 10, Fruit[FMath::Clamp(Type, 0, FSnakeRules::FruitTypeCount - 1)], 4.0, false);
	EmitParticles(FVector2D(Cell), 3, FLinearColor::White, 3.0, false);
	Popups.Add({Cell, Time});
	StartShake(2.0, 0.1);
}

void SSnakeBoard::OnNearMiss(FIntPoint Cell)
{
	TryExpression(EExpression::Gasp, 0.6);
}

void SSnakeBoard::OnMilestone(int32 Length)
{
	TryExpression(EExpression::Proud, 1.0);
	RainbowAt = Time;
	if (const ASnakeGameMode* Mode = GameMode.Get())
	{
		EmitParticles(FVector2D(Mode->GetRun().GetModel().GetState().Body[0]), 30, Gold, 11.0, true);
	}
}

void SSnakeBoard::OnSpeedChanged(double Speed)
{
	SpeedAt = Time;
}

void SSnakeBoard::OnDied(ESnakeDeathCause Cause)
{
	SetExpression(EExpression::Faint);
	BumpAt = Time;
	bDeathShakeStarted = false;
}

void SSnakeBoard::OnCleared()
{
	SetExpression(EExpression::Cool);
	if (const ASnakeGameMode* Mode = GameMode.Get())
	{
		const FVector2D Grid(Mode->GetRun().GetModel().GetState().GridSize);
		EmitParticles(Grid * 0.5 - FVector2D(0.5, 0.5), 60, Gold, 11.0, true);
	}
	StartShake(5.0, 0.3);
}

void SSnakeBoard::OnStateChanged(ESnakeRunState State)
{
	switch (State)
	{
	case ESnakeRunState::Title:
	case ESnakeRunState::Paused:
		SetExpression(EExpression::Sleepy);
		break;
	case ESnakeRunState::Ready:
		SetExpression(EExpression::Neutral);
		BumpAt = SquashAt = RainbowAt = SpeedAt = -1.0;
		Particles.Reset();
		Popups.Reset();
		break;
	case ESnakeRunState::Playing:
		if (Expression == EExpression::Sleepy)
		{
			SetExpression(EExpression::Neutral);
		}
		break;
	case ESnakeRunState::GameOver:
		if (const ASnakeGameMode* Mode = GameMode.Get(); Mode && (Mode->GetRun().WasLastRunNewBest() || Mode->GetRun().WasLastRunPerfect()))
		{
			SetExpression(EExpression::Cool);
		}
		break;
	default:
		break;
	}
}

void SSnakeBoard::SetExpression(EExpression NewExpression, double Duration)
{
	Expression = NewExpression;
	ExpressionUntil = Duration > 0.0 ? Time + Duration : 0.0;
}

void SSnakeBoard::TryExpression(EExpression NewExpression, double Duration)
{
	if (Expression < EExpression::Cool && (ExpressionUntil <= Time || NewExpression >= Expression))
	{
		SetExpression(NewExpression, Duration);
	}
}

void SSnakeBoard::StartShake(double Strength, double Duration)
{
	const ASnakeGameMode* Mode = GameMode.Get();
	const double Current = ShakeDuration > 0.0 ? ShakeStrength * FMath::Max(1.0 - (Time - ShakeStart) / ShakeDuration, 0.0) : 0.0;
	if (Mode && Mode->GetSaveData().bScreenShake && Strength >= Current)
	{
		ShakeStart = Time;
		ShakeStrength = Strength;
		ShakeDuration = Duration;
	}
}

void SSnakeBoard::EmitParticles(FVector2D Cell, int32 Count, FLinearColor Color, double Speed, bool bConfetti)
{
	const FLinearColor PaperColors[] = {Gold, Accent, Fruit[2], Sweat, Leaf};
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const double Angle = bConfetti ? -UE_DOUBLE_HALF_PI + FMath::DegreesToRadians(FMath::FRandRange(-70.0, 70.0))
			: FMath::FRandRange(0.0, UE_DOUBLE_TWO_PI);
		const double Velocity = FMath::FRandRange(bConfetti ? 6.0 : Speed * 0.5, Speed);
		Particles.Add({Cell, FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Velocity,
			bConfetti ? PaperColors[FMath::RandHelper(UE_ARRAY_COUNT(PaperColors))] : Color, Time, bConfetti ? 1.2 : 0.35,
			bConfetti ? FMath::FRandRange(0.05, 0.08) : 0.08, FMath::FRandRange(-UE_DOUBLE_PI, UE_DOUBLE_PI),
			FMath::FRandRange(-UE_DOUBLE_TWO_PI, UE_DOUBLE_TWO_PI), bConfetti});
	}
}
