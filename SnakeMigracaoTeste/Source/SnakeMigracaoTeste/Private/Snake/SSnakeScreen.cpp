#include "SSnakeScreen.h"

#include "SnakeDesktopController.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "Math/TransformCalculus2D.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Rendering/SlateResourceHandle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace SnakePresentation
{
const FColor Cream(255, 244, 214);
const FColor LawnLight(166, 219, 120);
const FColor LawnDark(147, 207, 102);
const FColor Hedge(79, 158, 69);
const FColor HedgeDark(59, 125, 51);
const FColor Outline(107, 58, 18);
const FColor Ink(74, 44, 15);
const FColor Pupil(43, 29, 20);
const FColor SnakeBody(255, 184, 48);
const FColor Belly(255, 217, 118);
const FColor Cheek(255, 143, 163, 166);
const FColor Tongue(255, 92, 122);
const FColor Leaf(93, 187, 74);
const FColor Stem(122, 74, 34);
const FColor Gold(255, 210, 63);
const FColor Accent(255, 107, 107);
const FColor Sweat(110, 198, 255);
const FColor FruitColors[] = {FColor(232, 57, 75), FColor(194, 24, 91), FColor(142, 91, 214)};

FColor WithOpacity(FColor Color, float Opacity)
{
	Color.A = static_cast<uint8>(FMath::RoundToInt(255.0f * FMath::Clamp(Opacity, 0.0f, 1.0f)));
	return Color;
}

FVector2f ToPoint(FIntPoint Point)
{
	return FVector2f(static_cast<float>(Point.X), static_cast<float>(Point.Y));
}

struct FBoardLayout
{
	FBoardLayout(FVector2f ViewportSize, FIntPoint GridSize, FVector2f Shake)
	{
		const float HudHeight = FMath::Min(80.0f, ViewportSize.Y * 0.2f);
		const FVector2f Area = ViewportSize - FVector2f(32.0f, HudHeight + 16.0f);
		Cell = FMath::Max(1.0f, FMath::FloorToFloat(FMath::Min(Area.X / (GridSize.X + 1.0f),
			Area.Y / (GridSize.Y + 1.0f))));
		Size = ToPoint(GridSize) * Cell;
		const FVector2f Offset = FVector2f(16.0f, HudHeight) + (Area - Size) * 0.5f;
		Origin = FVector2f(FMath::FloorToFloat(Offset.X), FMath::FloorToFloat(Offset.Y)) + Shake;
	}

	FVector2f Center(FVector2f CellPosition) const
	{
		return Origin + (CellPosition + FVector2f(0.5f, 0.5f)) * Cell;
	}

	FVector2f Center(FIntPoint CellPosition) const { return Center(ToPoint(CellPosition)); }
	FVector2f Origin;
	FVector2f Size;
	float Cell;
};

class FCanvas
{
public:
	explicit FCanvas(const FGeometry& Geometry) : Transform(Geometry.GetAccumulatedRenderTransform()) {}

	void Rect(FVector2f Position, FVector2f Size, FColor Color)
	{
		const FVector2f Points[] = {
			Position, Position + FVector2f(Size.X, 0.0f), Position + Size, Position + FVector2f(0.0f, Size.Y)
		};
		Polygon(Points, Color);
	}

	void Ellipse(FVector2f Center, FVector2f Radii, FColor Color)
	{
		constexpr int32 Segments = 24;
		FVector2f Rim[Segments];
		for (int32 Index = 0; Index < Segments; ++Index)
		{
			static const TArray<FVector2f> UnitCircle = []
			{
				TArray<FVector2f> Points;
				Points.Reserve(Segments);
				for (int32 Step = 0; Step < Segments; ++Step)
				{
					const float Angle = UE_TWO_PI * Step / Segments;
					Points.Emplace(FMath::Cos(Angle), FMath::Sin(Angle));
				}
				return Points;
			}();
			Rim[Index] = Center + UnitCircle[Index] * Radii;
		}
		Radial(Center, Rim, Color);
	}

	void Circle(FVector2f Center, float Radius, FColor Color)
	{
		Ellipse(Center, FVector2f(Radius, Radius), Color);
	}

	void Ring(FVector2f Center, float Radius, float OutlineWidth, FColor Fill)
	{
		Circle(Center, Radius + OutlineWidth, Outline);
		Circle(Center, Radius, Fill);
	}

	void Line(FVector2f Start, FVector2f End, float Width, FColor Color)
	{
		const FVector2f Delta = End - Start;
		const FVector2f Side = FVector2f(-Delta.Y, Delta.X).GetSafeNormal() * (Width * 0.5f);
		const FVector2f Points[] = {Start - Side, End - Side, End + Side, Start + Side};
		Polygon(Points, Color);
	}

	void Polygon(TArrayView<const FVector2f> Points, FColor Color)
	{
		const int32 First = Vertices.Num();
		AddVertices(Points, Color);
		for (int32 Index = 1; Index + 1 < Points.Num(); ++Index)
		{
			AddTriangle(First, First + Index, First + Index + 1);
		}
	}

	void Star(FVector2f Center, float Radius, FColor Color)
	{
		FVector2f Points[10];
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Points); ++Index)
		{
			const float Angle = UE_TWO_PI * Index / UE_ARRAY_COUNT(Points) - UE_HALF_PI;
			const float Length = Index % 2 == 0 ? Radius : Radius * 0.42f;
			Points[Index] = Center + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * Length;
		}
		Radial(Center, Points, Color);
	}

	void Draw(FSlateWindowElementList& Elements, int32 Layer) const
	{
		if (!Indices.IsEmpty())
		{
			FSlateDrawElement::MakeCustomVerts(Elements, Layer, FSlateResourceHandle(), Vertices, Indices, nullptr, 0, 0);
		}
	}

private:
	void AddVertices(TArrayView<const FVector2f> Points, FColor Color)
	{
		for (const FVector2f& Point : Points)
		{
			Vertices.Add(FSlateVertex::Make(Transform, Point, FVector2f::ZeroVector, Color));
		}
	}

	void AddTriangle(int32 A, int32 B, int32 C)
	{
		Indices.Add(static_cast<SlateIndex>(A));
		Indices.Add(static_cast<SlateIndex>(B));
		Indices.Add(static_cast<SlateIndex>(C));
	}

	void Radial(FVector2f Center, TArrayView<const FVector2f> Rim, FColor Color)
	{
		const int32 First = Vertices.Num();
		AddVertices(MakeArrayView(&Center, 1), Color);
		AddVertices(Rim, Color);
		for (int32 Index = 0; Index < Rim.Num(); ++Index)
		{
			AddTriangle(First, First + 1 + Index, First + 1 + (Index + 1) % Rim.Num());
		}
	}

	FSlateRenderTransform Transform;
	TArray<FSlateVertex> Vertices;
	TArray<SlateIndex> Indices;
};

void PaintBoard(FCanvas& Canvas, const FBoardLayout& Board, FIntPoint GridSize)
{
	const float Cell = Board.Cell;
	const float Margin = Cell * 0.5f;
	const float BumpRadius = Cell * 0.25f;
	const float Border = FMath::Max(2.0f, Cell * 0.08f);
	const FVector2f OuterOrigin = Board.Origin - FVector2f(Margin, Margin);
	const FVector2f OuterSize = Board.Size + FVector2f(Cell, Cell);
	const FVector2f Corners[] = {
		OuterOrigin, OuterOrigin + FVector2f(OuterSize.X, 0.0f), OuterOrigin + OuterSize,
		OuterOrigin + FVector2f(0.0f, OuterSize.Y)
	};
	TArray<FVector2f> Bumps;
	for (int32 Edge = 0; Edge < UE_ARRAY_COUNT(Corners); ++Edge)
	{
		const int32 Count = 2 * ((Edge % 2 == 0 ? GridSize.X : GridSize.Y) + 1);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Bumps.Add(FMath::Lerp(Corners[Edge], Corners[(Edge + 1) % UE_ARRAY_COUNT(Corners)],
				static_cast<float>(Index) / Count));
		}
	}
	for (FVector2f Bump : Bumps)
	{
		Canvas.Circle(Bump, BumpRadius + Border, Outline);
	}
	Canvas.Rect(OuterOrigin - FVector2f(Border, Border), OuterSize + FVector2f(2.0f * Border, 2.0f * Border), Outline);
	for (FVector2f Bump : Bumps)
	{
		Canvas.Circle(Bump, BumpRadius, HedgeDark);
	}
	Canvas.Rect(OuterOrigin, OuterSize, Hedge);
	for (int32 Y = 0; Y < GridSize.Y; ++Y)
	{
		for (int32 X = 0; X < GridSize.X; ++X)
		{
			Canvas.Rect(Board.Origin + FVector2f(X, Y) * Cell, FVector2f(Cell, Cell),
				(X + Y) % 2 == 0 ? LawnLight : LawnDark);
		}
	}
}

void PaintFruit(FCanvas& Canvas, const FBoardLayout& Board, const FSnakeSimulationState& State,
	int32 PanicRange, double Clock, double AppearedAt)
{
	if (State.Fruit == FIntPoint::NoneValue || State.Body.IsEmpty())
	{
		return;
	}
	const FIntPoint Gap = State.Body[0] - State.Fruit;
	const bool bPanic = FMath::Abs(Gap.X) + FMath::Abs(Gap.Y) <= PanicRange;
	const float K = FMath::Clamp(static_cast<float>((Clock - AppearedAt) / 0.2), 0.0f, 1.0f);
	const float Pop = K < 0.7f ? FMath::Lerp(0.0f, 1.15f, K / 0.7f) : FMath::Lerp(1.15f, 1.0f, (K - 0.7f) / 0.3f);
	if (Pop <= 0.0f)
	{
		return;
	}
	const float Cell = Board.Cell;
	const FVector2f Center = Board.Center(State.Fruit) + FVector2f(
		bPanic ? FMath::Sin(Clock * UE_TWO_PI * 18.0) * Cell * 0.05f : 0.0f, 0.0f);
	const float Wave = (FMath::Sin(Clock * UE_TWO_PI / 1.2) + 1.0) * 0.5;
	const FVector2f Scale(1.0f - 0.03f * Wave, 1.0f + 0.06f * Wave);
	const float Size = Cell * Pop;
	const float Border = FMath::Max(1.0f, Cell * 0.08f) * Pop;
	const auto At = [&](FVector2f Offset) { return Center + Offset * Scale * Size; };
	const int32 Type = FMath::Clamp(State.FruitType, 0, static_cast<int32>(UE_ARRAY_COUNT(FruitColors)) - 1);
	const auto StemLine = [&](FVector2f From, FVector2f To, FColor Color)
	{
		Canvas.Line(At(From), At(To), Border * 2.2f, Outline);
		Canvas.Line(At(From), At(To), Border, Color);
	};
	const auto DrawLeaf = [&](FVector2f Position)
	{
		const FVector2f Points[] = {At(Position + FVector2f(-0.18f, 0.0f)), At(Position + FVector2f(0.0f, -0.09f)),
			At(Position + FVector2f(0.18f, 0.0f)), At(Position + FVector2f(0.0f, 0.09f))};
		Canvas.Polygon(Points, Leaf);
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Points); ++Index)
		{
			Canvas.Line(Points[Index], Points[(Index + 1) % UE_ARRAY_COUNT(Points)], Border * 0.65f, Outline);
		}
	};
	const auto DrawLobes = [&](TArrayView<const FVector2f> Centers, float Radius)
	{
		const FVector2f Radii = Scale * Size * Radius;
		for (FVector2f Lobe : Centers)
		{
			Canvas.Ellipse(At(Lobe), Radii + FVector2f(Border, Border), Outline);
		}
		for (FVector2f Lobe : Centers)
		{
			Canvas.Ellipse(At(Lobe), Radii, FruitColors[Type]);
			Canvas.Circle(At(Lobe + FVector2f(-0.34f, -0.34f) * Radius), Size * Radius * 0.25f,
				WithOpacity(FColor::White, 0.7f));
		}
	};

	FVector2f FaceOffset = FVector2f::ZeroVector;
	float FaceRadius = 0.38f;
	switch (Type)
	{
	case 1:
	{
		const FVector2f Cherries[] = {{-0.16f, 0.12f}, {0.17f, 0.16f}};
		for (FVector2f Cherry : Cherries)
		{
			StemLine(Cherry, {0.02f, -0.32f}, Leaf);
		}
		DrawLobes(Cherries, 0.2f);
		FaceOffset = Cherries[1];
		FaceRadius = 0.2f;
		break;
	}
	case 2:
	{
		const FVector2f Grapes[] = {{-0.24f, -0.14f}, {0.0f, -0.14f}, {0.24f, -0.14f},
			{-0.12f, 0.07f}, {0.12f, 0.07f}, {0.0f, 0.28f}};
		DrawLeaf({0.0f, -0.3f});
		DrawLobes(Grapes, 0.13f);
		FaceOffset = {0.0f, 0.07f};
		FaceRadius = 0.2f;
		break;
	}
	default:
	{
		const FVector2f Apple[] = {FVector2f::ZeroVector};
		StemLine({0.0f, -0.27f}, {0.03f, -0.475f}, Stem);
		DrawLeaf({0.16f, -0.4f});
		DrawLobes(Apple, 0.38f);
		break;
	}
	}

	const FVector2f Face = At(FaceOffset);
	const float R = Size * FaceRadius;
	for (float Side : {-1.0f, 1.0f})
	{
		const FVector2f Eye = Face + FVector2f(0.3f * Side, -0.08f) * R;
		if (bPanic)
		{
			Canvas.Circle(Eye, R * 0.24f, FColor::White);
			Canvas.Circle(Eye - ToPoint(Gap).GetSafeNormal() * R * 0.09f, R * 0.09f, Pupil);
		}
		else
		{
			Canvas.Circle(Eye, R * 0.12f, Pupil);
		}
	}
	const FVector2f Mouth = Face + FVector2f(0.0f, 0.28f) * R;
	Canvas.Line(Mouth + FVector2f(-0.19f, -0.06f) * R, Mouth + FVector2f(0.0f, 0.05f) * R, R * 0.1f, Pupil);
	Canvas.Line(Mouth + FVector2f(0.0f, 0.05f) * R, Mouth + FVector2f(0.19f, -0.06f) * R, R * 0.1f, Pupil);
	if (bPanic)
	{
		const FVector2f Drop = Face + FVector2f(0.75f, -0.58f) * R;
		Canvas.Circle(Drop, 0.14f * R, Sweat);
		const FVector2f Tip[] = {Drop + FVector2f(0.0f, -0.3f) * R,
			Drop + FVector2f(-0.12f, 0.0f) * R, Drop + FVector2f(0.12f, 0.0f) * R};
		Canvas.Polygon(Tip, Sweat);
	}
}

FSlateFontInfo Font(float Size, int32 Border = 0)
{
	return FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), Size, FFontOutlineSettings(Border, FLinearColor(Outline)));
}

const FSlateBrush* CardBrush()
{
	static const FSlateRoundedBoxBrush Brush(FLinearColor(Cream), 24.0f, FLinearColor(Outline), 4.0f);
	return &Brush;
}

const FButtonStyle* ButtonStyle()
{
	static const FButtonStyle Style = []
	{
		FButtonStyle Result;
		Result.SetNormal(FSlateRoundedBoxBrush(FLinearColor(Accent), 18.0f, FLinearColor(Outline), 3.0f));
		Result.SetHovered(FSlateRoundedBoxBrush(FLinearColor(FColor(255, 139, 139)), 18.0f, FLinearColor(Outline), 3.0f));
		Result.SetPressed(FSlateRoundedBoxBrush(FLinearColor(FColor(228, 86, 91)), 18.0f, FLinearColor(Outline), 3.0f));
		Result.SetNormalPadding(FMargin(0.0f));
		Result.SetPressedPadding(FMargin(0.0f, 2.0f, 0.0f, 0.0f));
		return Result;
	}();
	return &Style;
}

TSharedRef<STextBlock> Label(const TCHAR* Text, float Size, FColor Color, int32 Border = 0)
{
	return SNew(STextBlock).Text(FText::FromString(Text)).Font(Font(Size, Border))
		.ColorAndOpacity(FLinearColor(Color)).Justification(ETextJustify::Center);
}

TSharedRef<SButton> Button(const TCHAR* Text, FOnClicked OnClicked, float Width = 220.0f)
{
	return SNew(SButton).ButtonStyle(ButtonStyle()).IsFocusable(false).HAlign(HAlign_Center).VAlign(VAlign_Center)
		.OnClicked(OnClicked)
		[
			SNew(SBox).MinDesiredWidth(Width).MinDesiredHeight(52.0f).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				Label(Text, 22.0f, FColor::White, 2)
			]
		];
}

TSharedRef<SHorizontalBox> SliderRow(const TCHAR* Text, TAttribute<float> Value, FOnFloatValueChanged Changed)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).MinDesiredWidth(185.0f).HAlign(HAlign_Left)[Label(Text, 23.0f, Ink)]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(260.0f).HeightOverride(32.0f)
			[
				SNew(SSlider).IsFocusable(false).MouseUsesStep(true).StepSize(0.05f).Value(Value)
					.SliderBarColor(FLinearColor(Outline)).SliderHandleColor(FLinearColor(Accent))
					.OnValueChanged(Changed)
			]
		];
}
}

void SSnakeScreen::Construct(const FArguments& InArgs)
{
	using namespace SnakePresentation;
	Controller = InArgs._Controller;
	if (!ensure(Controller.IsValid()))
	{
		return;
	}

	SetClipping(EWidgetClipping::ClipToBounds);
	ForceVolatile(true);
	Controller->OnStateChanged.AddSP(this, &SSnakeScreen::OnRunStateChanged);
	Controller->OnFruitEaten.AddSP(this, &SSnakeScreen::OnFruitEaten);
	Controller->OnNearMiss.AddSP(this, &SSnakeScreen::OnNearMiss);
	Controller->OnMilestoneReached.AddSP(this, &SSnakeScreen::OnMilestone);
	Controller->OnSpeedChanged.AddSP(this, &SSnakeScreen::OnSpeedChanged);
	Controller->OnDied.AddSP(this, &SSnakeScreen::OnDeath);
	Controller->OnBoardCleared.AddSP(this, &SSnakeScreen::OnPerfect);

	const TSharedPtr<FSnakeDesktopController> State = Controller;
	const auto StateVisibility = [State](ESnakeRunState Expected)
	{
		return [State, Expected]()
		{
			return !State->IsSettingsOpen() && State->GetRunState() == Expected
				? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
		};
	};
	const auto SettingsButton = [State]()
	{
		return Button(TEXT("Settings (O)"), FOnClicked::CreateLambda([State]()
		{
			State->OpenSettings();
			return FReply::Handled();
		}));
	};

	TitleLabel = Label(TEXT("SNAKE"), 104.0f, Gold, 7);
	NewBestLabel = Label(TEXT("NEW BEST!"), 37.0f, Gold, 3);
	TitleLabel->SetRenderTransformPivot(FVector2D(0.5, 0.5));
	NewBestLabel->SetRenderTransformPivot(FVector2D(0.5, 0.5));

	ChildSlot
	[
		SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot().VAlign(VAlign_Top).Padding(FMargin(24.0f, 14.0f))
		[
			SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)
			[
				SNew(STextBlock).Font(Font(30.0f, 3)).Visibility(EVisibility::HitTestInvisible)
				.Text_Lambda([State]()
				{
					return FText::FromString(FString::Printf(TEXT("Score: %d"), State->GetSimulationState().Score));
				})
			]
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top)
			[
				SNew(STextBlock).Font(Font(30.0f, 3)).Visibility(EVisibility::HitTestInvisible)
				.Text_Lambda([State]()
				{
					return FText::FromString(FString::Printf(TEXT("Best: %d"), State->GetSettings().BestScore));
				})
			]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top)
			[
				SNew(SBox).Visibility_Lambda(StateVisibility(ESnakeRunState::Playing))
				[
					Button(TEXT("II"), FOnClicked::CreateLambda([State]()
					{
						State->TogglePause();
						return FReply::Handled();
					}), 64.0f)
				]
			]
		]
		+ SOverlay::Slot().Padding(12.0f)
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
			.HAlign(HAlign_Center).VAlign(VAlign_Center).Visibility(EVisibility::SelfHitTestInvisible)
			[
				SNew(SVerticalBox).Visibility(EVisibility::SelfHitTestInvisible)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SVerticalBox).Visibility_Lambda(StateVisibility(ESnakeRunState::Title))
					+ SVerticalBox::Slot().AutoHeight()[TitleLabel.ToSharedRef()]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, 4.0f))
					[
						Label(TEXT("Press any key or click to play"), 28.0f, FColor::White, 3)
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						Label(TEXT("Arrows / WASD to move  ·  Esc / P to pause"), 23.0f, FColor::White, 3)
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.0f, 16.0f, 0.0f, 0.0f))
					[
						SettingsButton()
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SVerticalBox).Visibility_Lambda(StateVisibility(ESnakeRunState::Ready))
					+ SVerticalBox::Slot().AutoHeight()[Label(TEXT("Ready?"), 62.0f, FColor::White, 4)]
					+ SVerticalBox::Slot().AutoHeight()[Label(TEXT("Press a direction to go!"), 26.0f, FColor::White, 3)]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder).BorderImage(CardBrush()).Padding(36.0f)
					.Visibility_Lambda(StateVisibility(ESnakeRunState::Paused))
					[
						SNew(SVerticalBox).Visibility(EVisibility::SelfHitTestInvisible)
						+ SVerticalBox::Slot().AutoHeight()[Label(TEXT("Paused"), 60.0f, Ink)]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, 8.0f))
						[
							Label(TEXT("Press Esc / P or click to resume"), 26.0f, Ink)
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.0f, 12.0f, 0.0f, 0.0f))
						[
							SettingsButton()
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder).BorderImage(CardBrush()).Padding(36.0f)
					.Visibility_Lambda(StateVisibility(ESnakeRunState::GameOver))
					[
						SNew(SVerticalBox).Visibility(EVisibility::HitTestInvisible)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Font(Font(60.0f)).Justification(ETextJustify::Center)
							.Text_Lambda([State]()
							{
								return FText::FromString(State->WasLastRunPerfect() ? TEXT("PERFECT!") : TEXT("Game Over"));
							})
							.ColorAndOpacity_Lambda([State]()
							{
								return FSlateColor(FLinearColor(State->WasLastRunPerfect() ? Accent : Ink));
							})
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SBox).Visibility_Lambda([State]()
							{
								return State->WasLastRunNewBest() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
							})
							[
								NewBestLabel.ToSharedRef()
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, 12.0f))
						[
							SNew(STextBlock).Font(Font(26.0f)).ColorAndOpacity(FLinearColor(Ink))
							.Justification(ETextJustify::Center)
							.Text_Lambda([State]()
							{
								return FText::FromString(FString::Printf(TEXT("Score: %d   ·   Best: %d"),
									State->GetSimulationState().Score, State->GetSettings().BestScore));
							})
						]
						+ SVerticalBox::Slot().AutoHeight()[Label(TEXT("Press any key or click to retry"), 25.0f, Ink)]
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder).BorderImage(CardBrush()).Padding(36.0f)
					.Visibility_Lambda([State]()
					{
						return State->IsSettingsOpen() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
					})
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, 0.0f, 0.0f, 18.0f))
						[
							Label(TEXT("Settings"), 44.0f, Ink)
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, 7.0f))
						[
							SliderRow(TEXT("Music"), TAttribute<float>::CreateLambda([State]()
							{
								return State->GetSettings().MusicVolume;
							}), FOnFloatValueChanged::CreateLambda([State](float Volume) { State->SetMusicVolume(Volume); }))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, 7.0f))
						[
							SliderRow(TEXT("Sound effects"), TAttribute<float>::CreateLambda([State]()
							{
								return State->GetSettings().SfxVolume;
							}), FOnFloatValueChanged::CreateLambda([State](float Volume) { State->SetSfxVolume(Volume); }))
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(FMargin(0.0f, 10.0f))
						[
							SNew(SCheckBox).IsFocusable(false)
							.IsChecked_Lambda([State]()
							{
								return State->GetSettings().bScreenShake ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
							})
							.OnCheckStateChanged_Lambda([State](ECheckBoxState CheckState)
							{
								State->SetScreenShake(CheckState == ECheckBoxState::Checked);
							})
							[
								Label(TEXT("Screen shake"), 23.0f, Ink)
							]
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.0f, 12.0f, 0.0f, 0.0f))
						[
							Button(TEXT("Back"), FOnClicked::CreateLambda([State]()
							{
								State->CloseSettings();
								return FReply::Handled();
							}))
						]
					]
				]
			]
		]
	];
}

SSnakeScreen::~SSnakeScreen()
{
	if (Controller)
	{
		Controller->OnStateChanged.RemoveAll(this);
		Controller->OnFruitEaten.RemoveAll(this);
		Controller->OnNearMiss.RemoveAll(this);
		Controller->OnMilestoneReached.RemoveAll(this);
		Controller->OnSpeedChanged.RemoveAll(this);
		Controller->OnDied.RemoveAll(this);
		Controller->OnBoardCleared.RemoveAll(this);
	}
}

FReply SSnakeScreen::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Controller && Controller->HandleKeyDown(Event.GetKey(), Event.IsRepeat()))
	{
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SSnakeScreen::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Controller && Controller->HandleKeyDown(Event.GetEffectingButton()))
	{
		return FReply::Handled().SetUserFocus(SharedThis(this), EFocusCause::Mouse);
	}
	return FReply::Unhandled();
}

void SSnakeScreen::Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime)
{
	SCompoundWidget::Tick(Geometry, CurrentTime, DeltaTime);
	if (!Controller)
	{
		return;
	}
	Clock += DeltaTime;
	const ESnakeRunState RunState = Controller->GetRunState();
	if (RunState == ESnakeRunState::Title)
	{
		const float Scale = 1.0f + 0.03f * static_cast<float>(FMath::Sin(Clock * 2.6));
		const float Angle = 0.035f * static_cast<float>(FMath::Sin(Clock * 2.0));
		const FSlateRenderTransform Motion(Concatenate(FScale2D(Scale), FQuat2D(Angle)));
		TitleLabel->SetRenderTransform(TOptional<FSlateRenderTransform>(Motion));
	}
	else if (RunState == ESnakeRunState::GameOver && Controller->WasLastRunNewBest())
	{
		const float Scale = 1.0f + 0.04f * static_cast<float>(FMath::Sin(Clock * 6.0) + 1.0);
		NewBestLabel->SetRenderTransform(TOptional<FSlateRenderTransform>(FSlateRenderTransform(Scale)));
	}

	const FVector2f Size = UE::Slate::CastToVector2f(Geometry.GetLocalSize());
	Controller->SetViewportSize({FMath::RoundToInt(Size.X), FMath::RoundToInt(Size.Y)});
	const FIntPoint Fruit = Controller->GetSimulationState().Fruit;
	if (Fruit != LastFruit)
	{
		LastFruit = Fruit;
		FruitAppearedAt = Clock;
	}
	FruitBursts.RemoveAll([this](const FFruitBurst& Burst) { return Clock - Burst.StartedAt >= 0.6; });

	if (PendingDeathShakeAt >= 0.0 && Clock >= PendingDeathShakeAt)
	{
		PendingDeathShakeAt = -1.0;
		Shake(8.0f, 0.4f);
	}
	BoardShake = FVector2f::ZeroVector;
	if (Clock < ShakeUntil && Controller->GetSettings().bScreenShake)
	{
		const float Strength = ShakeStrength * static_cast<float>((ShakeUntil - Clock) / ShakeDuration);
		BoardShake = FVector2f(FMath::Sin(Clock * 151.0), FMath::Sin(Clock * 211.0 + 1.0)) * Strength;
	}
}

void SSnakeScreen::OnRunStateChanged(ESnakeRunState State)
{
	if (State == ESnakeRunState::Ready)
	{
		FruitBursts.Reset();
		FruitEatenAt = NearMissAt = MilestoneAt = SpeedAt = DeathAt = PerfectAt = -100.0;
		PendingDeathShakeAt = -1.0;
		ShakeUntil = Clock;
	}
	else if (State == ESnakeRunState::Playing)
	{
		FruitEatenAt = NearMissAt = MilestoneAt = -100.0;
	}
}

void SSnakeScreen::OnFruitEaten(FIntPoint Cell, int32 Type)
{
	FruitBursts.Add({Cell, Type, Clock});
	FruitEatenAt = Clock;
	FruitAppearedAt = Clock;
	Shake(2.0f, 0.1f);
}

void SSnakeScreen::OnNearMiss(FIntPoint Cell)
{
	NearMissAt = Clock;
}

void SSnakeScreen::OnMilestone(int32 Length)
{
	MilestoneAt = Clock;
	MilestoneCell = Controller->GetSimulationState().Body[0];
}

void SSnakeScreen::OnSpeedChanged(float MovesPerSecond)
{
	SpeedAt = Clock;
}

void SSnakeScreen::OnDeath(ESnakeDeathCause Cause)
{
	DeathAt = Clock;
	PendingDeathShakeAt = Clock + Controller->GetConfig().DeathFreeze;
}

void SSnakeScreen::OnPerfect()
{
	PerfectAt = Clock;
	Shake(5.0f, 0.3f);
}

void SSnakeScreen::Shake(float Strength, float Duration)
{
	if (Controller->GetSettings().bScreenShake
		&& (Clock >= ShakeUntil || Strength >= ShakeStrength * ((ShakeUntil - Clock) / ShakeDuration)))
	{
		ShakeStrength = Strength;
		ShakeDuration = Duration;
		ShakeUntil = Clock + Duration;
	}
}

void SSnakeScreen::PaintEffects(SnakePresentation::FCanvas& Canvas, const SnakePresentation::FBoardLayout& Board) const
{
	using namespace SnakePresentation;
	for (const FFruitBurst& Burst : FruitBursts)
	{
		const float Age = static_cast<float>((Clock - Burst.StartedAt) / 0.35);
		if (Age < 1.0f)
		{
			const int32 Type = FMath::Clamp(Burst.Type, 0, static_cast<int32>(UE_ARRAY_COUNT(FruitColors)) - 1);
			for (int32 Index = 0; Index < 13; ++Index)
			{
				const float Angle = UE_TWO_PI * Index / 13.0f;
				const float Distance = Board.Cell * (0.38f + 0.7f * Age) * (1.0f + 0.14f * (Index % 3));
				const FVector2f Position = Board.Center(Burst.Cell) + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * Distance;
				Canvas.Circle(Position, Board.Cell * 0.08f * (1.0f - Age), Index < 10 ? FruitColors[Type] : FColor::White);
			}
		}
	}

	const auto Confetti = [&](double StartedAt, FVector2f Origin, int32 Count)
	{
		const float Age = static_cast<float>(Clock - StartedAt);
		if (Age >= 1.2f)
		{
			return;
		}
		const FColor Colors[] = {Gold, Accent, FruitColors[2], Sweat, Leaf};
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const float Angle = (static_cast<float>((Index * 23) % Count) / Count - 0.5f) * 2.4f;
			const float Speed = 5.0f + (Index % 7) * 0.7f;
			const FVector2f Position = Origin + FVector2f(FMath::Sin(Angle) * Speed * Age,
				-FMath::Cos(Angle) * Speed * Age + 9.0f * Age * Age) * Board.Cell;
			const float Width = (1.0f + FMath::Sin(Index + Age * 8.0f) * 0.55f) * Board.Cell * 0.13f;
			Canvas.Rect(Position, FVector2f(Width, Board.Cell * 0.16f),
				WithOpacity(Colors[Index % UE_ARRAY_COUNT(Colors)], FMath::Min(1.0f, (1.2f - Age) * 3.0f)));
		}
	};
	Confetti(MilestoneAt, Board.Center(MilestoneCell), 30);
	Confetti(PerfectAt, Board.Origin + Board.Size * 0.5f, 60);

	const FSnakeSimulationState& State = Controller->GetSimulationState();
	const float SpeedAge = static_cast<float>(Clock - SpeedAt);
	if (SpeedAge < 0.25f && !State.Body.IsEmpty())
	{
		const FVector2f Previous = State.PreviousBody.IsEmpty() ? ToPoint(State.Body[0]) : ToPoint(State.PreviousBody[0]);
		const FVector2f Head = Board.Center(FMath::Lerp(Previous, ToPoint(State.Body[0]), Controller->GetTickAlpha()));
		const FVector2f Back = -ToPoint(State.Direction);
		const FVector2f Side(Back.Y, -Back.X);
		for (float Offset : {-0.85f, -0.6f, 0.6f, 0.85f})
		{
			const FVector2f Start = Head + (Back * 0.4f + Side * Offset) * Board.Cell;
			Canvas.Line(Start, Start + Back * Board.Cell * (0.7f - FMath::Abs(Offset) * 0.3f),
				FMath::Max(2.0f, 0.07f * Board.Cell), WithOpacity(FColor::White, 0.6f * (1.0f - 4.0f * SpeedAge)));
		}
	}
}

void SSnakeScreen::PaintSnake(SnakePresentation::FCanvas& Canvas, const SnakePresentation::FBoardLayout& Board) const
{
	using namespace SnakePresentation;
	const FSnakeSimulationState& State = Controller->GetSimulationState();
	if (State.Body.IsEmpty())
	{
		return;
	}

	const int32 Segments = State.Body.Num();
	const float Alpha = FMath::Clamp(Controller->GetTickAlpha(), 0.0f, 1.0f);
	TArray<FVector2f, TInlineAllocator<64>> Path;
	const FVector2f PreviousHead = State.PreviousBody.IsEmpty() ? ToPoint(State.Body[0]) : ToPoint(State.PreviousBody[0]);
	Path.Add(Board.Center(FMath::Lerp(PreviousHead, ToPoint(State.Body[0]), Alpha)));
	for (int32 Index = 1; Index < Segments; ++Index)
	{
		Path.Add(Board.Center(State.Body[Index]));
	}
	if (State.PreviousBody.Num() >= Segments)
	{
		const FVector2f Tail = Board.Center(FMath::Lerp(ToPoint(State.PreviousBody[Segments - 1]),
			ToPoint(State.Body[Segments - 1]), Alpha));
		if (FVector2f::DistSquared(Tail, Path.Last()) > 0.01f)
		{
			Path.Add(Tail);
		}
	}

	const float Cell = Board.Cell;
	const float Border = FMath::Max(2.0f, Cell * 0.08f);
	const FVector2f Forward = ToPoint(State.Direction);
	const float DeathAge = static_cast<float>(Clock - DeathAt);
	const float Freeze = Controller->GetConfig().DeathFreeze;
	if (DeathAge < 1.1f)
	{
		Path[0] += Forward * Cell * 0.2f * FMath::Sin(UE_PI * FMath::Clamp(DeathAge / 0.2f, 0.0f, 1.0f));
		const float Gap = FMath::Min(0.03f, 0.6f / Path.Num());
		for (int32 Index = 0; Index < Path.Num(); ++Index)
		{
			const float Bounce = FMath::Clamp((DeathAge - Freeze - Index * Gap) / 0.2f, 0.0f, 1.0f);
			Path[Index].Y -= 0.15f * Cell * FMath::Sin(UE_PI * Bounce);
		}
	}
	const auto Stroke = [&](float Radius, FColor Color)
	{
		for (int32 Index = 1; Index < Path.Num(); ++Index)
		{
			Canvas.Line(Path[Index - 1], Path[Index], Radius * 2.0f, Color);
		}
		for (FVector2f Point : Path)
		{
			Canvas.Circle(Point, Radius, Color);
		}
	};
	Stroke(Cell * 0.4f + Border, Outline);
	Stroke(Cell * 0.4f, SnakeBody);
	const FVector2f Light(-Cell * 0.06f, -Cell * 0.06f);
	for (int32 Index = 1; Index < Path.Num(); ++Index)
	{
		Canvas.Line(Path[Index - 1] + Light, Path[Index] + Light, Cell * 0.25f, Belly);
	}
	const float MilestoneAge = static_cast<float>(Clock - MilestoneAt);
	if (MilestoneAge < 0.8f)
	{
		for (int32 Index = 0; Index < Path.Num(); ++Index)
		{
			const float Wave = MilestoneAge / 0.6f * (Path.Num() + 6) - 3.0f;
			const float Opacity = FMath::Clamp(1.0f - FMath::Abs(Index - Wave) / 3.0f, 0.0f, 1.0f);
			const uint8 Hue = static_cast<uint8>(FMath::Fmod(Index * 23.0 + Clock * 150.0, 255.0));
			Canvas.Circle(Path[Index], Cell * 0.4f, WithOpacity(FLinearColor::MakeFromHSV8(Hue, 166, 255).ToFColorSRGB(), Opacity));
		}
	}

	const FVector2f Head = Path[0];
	const float Radius = Cell * 0.5f;
	const float EatAge = static_cast<float>(Clock - FruitEatenAt);
	const float Squash = EatAge < 0.4f ? FMath::Exp(-EatAge * 14.0f) * FMath::Cos(EatAge * 28.0f) : 0.0f;
	const FVector2f Side = State.Direction.X == 0 ? FVector2f(-Forward.Y, 0.0f) : FVector2f(0.0f, 1.0f);
	const auto HeadPoint = [&](float X, float Y)
	{
		return Head + (Forward * X * (1.0f - 0.25f * Squash) + Side * Y * (1.0f + 0.25f * Squash)) * Radius;
	};
	const ESnakeRunState RunState = Controller->GetRunState();
	const bool bSleepy = RunState == ESnakeRunState::Title || RunState == ESnakeRunState::Paused;
	const bool bCool = RunState == ESnakeRunState::GameOver && (Controller->WasLastRunNewBest() || Controller->WasLastRunPerfect());
	const bool bFaint = !bCool && (RunState == ESnakeRunState::Dying || RunState == ESnakeRunState::GameOver);
	const bool bGasp = !bSleepy && !bCool && !bFaint && Clock - NearMissAt < 0.6;
	const bool bProud = !bSleepy && !bCool && !bFaint && !bGasp && MilestoneAge < 1.0f;
	const bool bHappy = !bSleepy && !bCool && !bFaint && !bGasp && !bProud && EatAge < 0.4f;
	const bool bNeutral = !bSleepy && !bCool && !bFaint && !bGasp && !bProud && !bHappy;
	const float TongueAge = static_cast<float>(FMath::Fmod(Clock + 1.0, 2.4));
	if (bNeutral && TongueAge < 0.4f)
	{
		const float Reach = FMath::Sin(UE_PI * TongueAge / 0.4f);
		const FVector2f Tip = HeadPoint(0.9f + 0.6f * Reach, 0.0f);
		Canvas.Line(HeadPoint(0.5f, 0.0f), Tip, Radius * 0.12f, Tongue);
		for (float Sign : {-1.0f, 1.0f})
		{
			Canvas.Line(Tip, HeadPoint(0.9f + 0.8f * Reach, Sign * Reach * 0.14f), Radius * 0.12f, Tongue);
		}
	}
	const float Horizontal = Radius * (1.0f - 0.25f * Squash);
	const float Vertical = Radius * (1.0f + 0.25f * Squash);
	const FVector2f Radii = State.Direction.X == 0 ? FVector2f(Vertical, Horizontal) : FVector2f(Horizontal, Vertical);
	Canvas.Ellipse(Head, Radii + FVector2f(Border, Border), Outline);
	Canvas.Ellipse(Head, Radii, SnakeBody);
	const float FaceLine = Radius * 0.1f;
	for (float Sign : {-1.0f, 1.0f})
	{
		const float EyeY = 0.44f * Sign;
		const FVector2f Eye = HeadPoint(0.15f, EyeY);
		if (!bCool)
		{
			Canvas.Circle(HeadPoint(-0.4f, Sign * 0.58f), Radius * 0.15f, Cheek);
		}
		if (bCool)
		{
			Canvas.Circle(Eye, Radius * 0.32f, Pupil);
			Canvas.Line(HeadPoint(0.04f, EyeY - 0.13f), HeadPoint(0.04f, EyeY + 0.06f), FaceLine, FColor::White);
		}
		else if (bFaint)
		{
			Canvas.Line(HeadPoint(0.0f, EyeY - 0.15f), HeadPoint(0.3f, EyeY + 0.15f), FaceLine, Pupil);
			Canvas.Line(HeadPoint(0.0f, EyeY + 0.15f), HeadPoint(0.3f, EyeY - 0.15f), FaceLine, Pupil);
		}
		else if (bSleepy || (bNeutral && FMath::Fmod(Clock, 3.0) < 0.1))
		{
			Canvas.Line(HeadPoint(0.15f, EyeY - 0.19f), HeadPoint(0.15f, EyeY + 0.19f), FaceLine, Pupil);
		}
		else if (bHappy)
		{
			Canvas.Line(HeadPoint(0.03f, EyeY - 0.19f), HeadPoint(0.28f, EyeY), FaceLine, Pupil);
			Canvas.Line(HeadPoint(0.28f, EyeY), HeadPoint(0.03f, EyeY + 0.19f), FaceLine, Pupil);
		}
		else if (bProud)
		{
			Canvas.Star(Eye, Radius * 0.35f + Border * 0.5f, Outline);
			Canvas.Star(Eye, Radius * 0.35f, Gold);
		}
		else
		{
			Canvas.Ring(Eye, Radius * (bGasp ? 0.39f : 0.36f), Border * 0.6f, FColor::White);
			Canvas.Circle(bGasp ? Eye : HeadPoint(0.27f, EyeY), Radius * (bGasp ? 0.08f : 0.19f), Pupil);
			if (!bGasp)
			{
				Canvas.Circle(HeadPoint(0.33f, EyeY - 0.06f), Radius * 0.06f, FColor::White);
			}
		}
	}
	if (bGasp || bSleepy)
	{
		Canvas.Circle(HeadPoint(0.66f, 0.0f), Radius * (bGasp ? 0.13f : 0.07f), Pupil);
	}
	if (bGasp)
	{
		Canvas.Circle(HeadPoint(-0.35f, -0.8f), Radius * 0.12f, Sweat);
	}
	if (bHappy)
	{
		Canvas.Circle(HeadPoint(0.61f, 0.0f), Radius * 0.19f, Pupil);
		Canvas.Circle(HeadPoint(0.64f, 0.07f), Radius * 0.08f, Tongue);
	}
	if (bFaint)
	{
		for (int32 Index = 0; Index < 3; ++Index)
		{
			const double Angle = Clock * 4.0 + UE_TWO_PI * Index / 3.0;
			Canvas.Star(Head + FVector2f(FMath::Cos(Angle) * 0.65, -1.22 + FMath::Sin(Angle) * 0.17) * Radius,
				Radius * 0.23f, Gold);
		}
	}
	if (bCool)
	{
		const FVector2f Crown = Head - FVector2f(0.0f, Radius * 0.9f);
		for (float Offset : {-0.3f, 0.0f, 0.3f})
		{
			const FVector2f Spike = Crown + FVector2f(Offset, Offset == 0.0f ? -0.34f : -0.22f) * Radius;
			const FVector2f Points[] = {Spike, Spike + FVector2f(0.18f, 0.38f) * Radius, Spike + FVector2f(-0.18f, 0.38f) * Radius};
			Canvas.Polygon(Points, Gold);
		}
		Canvas.Rect(Crown - FVector2f(0.47f, 0.025f) * Radius, FVector2f(0.94f, 0.16f) * Radius, Gold);
	}
}

int32 SSnakeScreen::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
	FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	using namespace SnakePresentation;
	const FVector2f Size = UE::Slate::CastToVector2f(Geometry.GetLocalSize());
	SnakePresentation::FCanvas Garden(Geometry);
	Garden.Rect(FVector2f::ZeroVector, Size, Cream);
	if (!Controller)
	{
		Garden.Draw(Elements, Layer);
		return Layer;
	}

	const FIntPoint GridSize = Controller->GetSimulationState().GridSize;
	if (GridSize.X > 0 && GridSize.Y > 0)
	{
		const FBoardLayout Board(Size, GridSize, BoardShake);
		PaintBoard(Garden, Board, GridSize);
		PaintEffects(Garden, Board);
		Garden.Draw(Elements, Layer);
		const auto FontMeasure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		for (const FFruitBurst& Burst : FruitBursts)
		{
			const float Age = FMath::Clamp(static_cast<float>((Clock - Burst.StartedAt) / 0.6), 0.0f, 1.0f);
			const FString Text = FString::Printf(TEXT("+%d"), Controller->GetConfig().PointsPerFruit);
			const FSlateFontInfo PopupFont = Font(FMath::Max(11.0f, Board.Cell * 0.6f), 2);
			const FVector2f TextSize = UE::Slate::CastToVector2f(FontMeasure->Measure(Text, PopupFont));
			const FVector2f Position = Board.Center(Burst.Cell) - TextSize * 0.5f - FVector2f(0.0f, Board.Cell * Age);
			FSlateDrawElement::MakeText(Elements, Layer + 1, Geometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(Position)),
				Text, PopupFont, ESlateDrawEffect::None, FLinearColor(1.0f, 1.0f, 1.0f, 1.0f - Age * Age));
		}
		SnakePresentation::FCanvas Sprites(Geometry);
		PaintFruit(Sprites, Board, Controller->GetSimulationState(), Controller->GetConfig().FruitPanicRange, Clock, FruitAppearedAt);
		PaintSnake(Sprites, Board);
		Sprites.Draw(Elements, Layer + 2);
	}
	else
	{
		Garden.Draw(Elements, Layer);
	}
	const ESnakeRunState State = Controller->GetRunState();
	if (Controller->IsSettingsOpen() || State == ESnakeRunState::Title || State == ESnakeRunState::Paused || State == ESnakeRunState::GameOver)
	{
		SnakePresentation::FCanvas Dim(Geometry);
		Dim.Rect(FVector2f::ZeroVector, Size, FColor(0, 0, 0, 115));
		Dim.Draw(Elements, Layer + 3);
	}
	return SCompoundWidget::OnPaint(Args, Geometry, CullingRect, Elements, Layer + 4, Style, bParentEnabled);
}
