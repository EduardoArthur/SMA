#include "TetrisGameView.h"

#include "Brushes/SlateColorBrush.h"
#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const FVector2f ReferenceSize(1280, 720);
	const FVector2f BoardOrigin(500, 80);
	constexpr float CellSize = 28.0f;
	constexpr float PreviewCellSize = 18.0f;
	constexpr double ClearFlashSeconds = 0.22;
	const FVector2f BoardSize(FTetrisBoardState::ColumnCount * CellSize, FTetrisBoardState::RowCount * CellSize);

	FLinearColor Color(const TCHAR* Hex)
	{
		return FLinearColor(FColor::FromHex(Hex));
	}

	const FLinearColor Palette[] = {
		Color(TEXT("41e7ff")), Color(TEXT("ffe66d")), Color(TEXT("c77dff")), Color(TEXT("6cff8f")),
		Color(TEXT("ff5c8a")), Color(TEXT("4f8cff")), Color(TEXT("ff9f43"))
	};
	const FLinearColor Cyan = Color(TEXT("4ae8ff"));
	const FLinearColor Pink = Color(TEXT("ff59a6"));

	bool IsPieceId(int32 PieceId)
	{
		return PieceId >= 0 && PieceId < FTetrisMatch::PieceCount;
	}

	class FTetrisCanvasPainter
	{
	public:
		FTetrisCanvasPainter(const FGeometry& InGeometry, FSlateWindowElementList& InElements, int32 InLayer)
			: Geometry(InGeometry), Elements(InElements), Layer(InLayer)
		{
		}

		void NextLayer() { ++Layer; }
		int32 GetLayer() const { return Layer; }

		void Image(FVector2f Position, FVector2f Size, const FSlateBrush& Brush, FLinearColor Tint = FLinearColor::White) const
		{
			FSlateDrawElement::MakeBox(Elements, Layer, PaintGeometry(Position, Size), &Brush, ESlateDrawEffect::None, Tint);
		}

		void Box(FVector2f Position, FVector2f Size, FLinearColor Tint) const
		{
			static const FSlateColorBrush Solid(FLinearColor::White);
			Image(Position, Size, Solid, Tint);
		}

		void Outline(FVector2f Position, FVector2f Size, float Thickness, FLinearColor Tint) const
		{
			Box(Position, FVector2f(Size.X, Thickness), Tint);
			Box(Position + FVector2f(0, Size.Y - Thickness), FVector2f(Size.X, Thickness), Tint);
			Box(Position + FVector2f(0, Thickness), FVector2f(Thickness, Size.Y - 2 * Thickness), Tint);
			Box(Position + FVector2f(Size.X - Thickness, Thickness), FVector2f(Thickness, Size.Y - 2 * Thickness), Tint);
		}

		void Text(FVector2f Position, const FString& Text, float Size, FLinearColor Tint, bool bCentered = false) const
		{
			const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), Size);
			const FVector2f TextSize = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(FStringView(Text), Font);
			if (bCentered)
			{
				Position.X -= TextSize.X * 0.5f;
			}
			FSlateDrawElement::MakeText(Elements, Layer, PaintGeometry(Position, TextSize), Text, Font, ESlateDrawEffect::None, Tint);
		}

	private:
		FPaintGeometry PaintGeometry(FVector2f Position, FVector2f Size) const
		{
			return Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Position));
		}

		const FGeometry& Geometry;
		FSlateWindowElementList& Elements;
		int32 Layer;
	};

	FVector2f CellOffset(FIntPoint Cell, float Size)
	{
		return FVector2f(Cell.X * Size, Cell.Y * Size);
	}

	void DrawBlock(const FTetrisCanvasPainter& Painter, FVector2f Position, float Size, const FLinearColor& Tint)
	{
		const FVector2f BlockOrigin = Position + FVector2f(2, 2);
		const float Side = Size - 4;
		Painter.Box(BlockOrigin, FVector2f(Side, Side), Tint * FLinearColor(0.55f, 0.55f, 0.55f, 1));
		Painter.Box(BlockOrigin + FVector2f(3, 3), FVector2f(Side - 6, Side - 6), Tint);
		Painter.Box(BlockOrigin, FVector2f(Side, 2), FMath::Lerp(Tint, FLinearColor::White, 0.6f));
		Painter.Box(BlockOrigin, FVector2f(2, Side), FMath::Lerp(Tint, FLinearColor::White, 0.35f));
	}

	void DrawBoard(FTetrisCanvasPainter& Painter, const FTetrisMatchSnapshot& Snapshot, const TArray<int32>& FlashRows)
	{
		Painter.Box(BoardOrigin - FVector2f(15, 15), BoardSize + FVector2f(30, 30), FLinearColor(0.1f, 0.9f, 1, 0.1f));
		Painter.Box(BoardOrigin - FVector2f(8, 8), BoardSize + FVector2f(16, 16), Color(TEXT("080d23")));
		Painter.Outline(BoardOrigin - FVector2f(8, 8), BoardSize + FVector2f(16, 16), 3, Color(TEXT("18e6ff")));
		Painter.Box(BoardOrigin, BoardSize, Color(TEXT("091225")));

		Painter.NextLayer();
		const FLinearColor GridTint = Color(TEXT("162946"));
		for (int32 Column = 0; Column <= FTetrisBoardState::ColumnCount; ++Column)
		{
			Painter.Box(BoardOrigin + FVector2f(Column * CellSize, 0), FVector2f(1, BoardSize.Y), GridTint);
		}
		for (int32 Row = 0; Row <= FTetrisBoardState::RowCount; ++Row)
		{
			Painter.Box(BoardOrigin + FVector2f(0, Row * CellSize), FVector2f(BoardSize.X, 1), GridTint);
		}
		for (int32 Row = 0; Row < FTetrisBoardState::RowCount; ++Row)
		{
			for (int32 Column = 0; Column < FTetrisBoardState::ColumnCount; ++Column)
			{
				const int32 PieceId = Snapshot.Grid[Row][Column];
				if (IsPieceId(PieceId))
				{
					DrawBlock(Painter, BoardOrigin + CellOffset(FIntPoint(Column, Row), CellSize), CellSize, Palette[PieceId]);
				}
			}
		}

		Painter.NextLayer();
		if (IsPieceId(Snapshot.ActivePieceId))
		{
			const FLinearColor Tint = Palette[Snapshot.ActivePieceId];
			for (const FIntPoint Cell : Snapshot.ActiveCells)
			{
				const FIntPoint Landing = Cell + FIntPoint(0, Snapshot.DropDistance);
				if (Snapshot.DropDistance > 0 && !Snapshot.ActiveCells.Contains(Landing))
				{
					const FVector2f GhostOrigin = BoardOrigin + CellOffset(Landing, CellSize) + FVector2f(3, 3);
					const FVector2f GhostSize(CellSize - 6, CellSize - 6);
					Painter.Box(GhostOrigin, GhostSize, Tint.CopyWithNewOpacity(0.12f));
					Painter.Outline(GhostOrigin, GhostSize, 2, Tint.CopyWithNewOpacity(0.6f));
				}
			}
			for (const FIntPoint Cell : Snapshot.ActiveCells)
			{
				DrawBlock(Painter, BoardOrigin + CellOffset(Cell, CellSize), CellSize, Tint);
			}
		}

		Painter.NextLayer();
		for (const int32 Row : FlashRows)
		{
			Painter.Box(BoardOrigin + FVector2f(0, Row * CellSize), FVector2f(BoardSize.X, CellSize), FLinearColor(1, 1, 1, 0.7f));
		}
	}

	void DrawPreview(const FTetrisCanvasPainter& Painter, FVector2f Center, int32 PieceId, bool bDimmed)
	{
		const FVector2f Origin = Center - FVector2f(78, 26);
		const FVector2f Size(156, 52);
		const FLinearColor Border = Color(TEXT("614171"));
		Painter.Box(Origin, Size, Color(TEXT("11132c")));
		Painter.Outline(Origin, Size, 1, Border);

		const TConstArrayView<FIntPoint> Cells = FTetrisMatch::GetSpawnCells(PieceId);
		if (Cells.IsEmpty())
		{
			Painter.Box(Center - FVector2f(9, 0), FVector2f(18, 2), Border);
			return;
		}

		FIntPoint Min = Cells[0];
		FIntPoint Max = Cells[0];
		for (const FIntPoint Cell : Cells)
		{
			Min.X = FMath::Min(Min.X, Cell.X);
			Min.Y = FMath::Min(Min.Y, Cell.Y);
			Max.X = FMath::Max(Max.X, Cell.X);
			Max.Y = FMath::Max(Max.Y, Cell.Y);
		}
		const FVector2f CellOrigin = Center - CellOffset(Min + Max + FIntPoint(1, 1), PreviewCellSize * 0.5f);
		const float Brightness = bDimmed ? 0.65f : 1.0f;
		const FLinearColor Tint = Palette[PieceId] * FLinearColor(Brightness, Brightness, Brightness, 1);
		for (const FIntPoint Cell : Cells)
		{
			DrawBlock(Painter, CellOrigin + CellOffset(Cell, PreviewCellSize), PreviewCellSize, Tint);
		}
	}

	void DrawHud(const FTetrisCanvasPainter& Painter, const FTetrisMatchSnapshot& Snapshot)
	{
		Painter.Text(FVector2f(890, 150), TEXT("PONTOS"), 26, Cyan);
		Painter.Text(FVector2f(890, 181), FString::Printf(TEXT("%06lld"), Snapshot.Score), 26, Cyan);
		Painter.Text(FVector2f(890, 216), TEXT("RECORDE"), 19, Color(TEXT("ff87d6")));
		Painter.Text(FVector2f(890, 240), FString::Printf(TEXT("%06lld"), Snapshot.HighScore), 19, Color(TEXT("ff87d6")));
		Painter.Text(FVector2f(890, 275), TEXT("RESERVA"), 26, Color(TEXT("ffe666")));
		DrawPreview(Painter, FVector2f(968, 335), Snapshot.HeldPieceId, Snapshot.bHoldLocked);
		Painter.Text(FVector2f(890, 360), Snapshot.bHoldLocked ? TEXT("BLOQUEADA") : TEXT("C para trocar"), 18,
			Snapshot.bHoldLocked ? Color(TEXT("ff5c8a")) : Color(TEXT("75f7ff")));
		Painter.Text(FVector2f(890, 404), TEXT("PRÓXIMA"), 24, Cyan);
		DrawPreview(Painter, FVector2f(968, 465), Snapshot.NextPieceId, false);
	}

	void DrawLabels(const FTetrisCanvasPainter& Painter)
	{
		Painter.Text(FVector2f(53, 41), TEXT("TETRIS"), 42, Color(TEXT("e61aa6")));
		Painter.Text(FVector2f(50, 38), TEXT("TETRIS"), 42, Cyan);
		Painter.Text(FVector2f(54, 94), TEXT("HORIZONTE SYNTHWAVE"), 16, Pink);
		const TCHAR* Controls[] = {TEXT("← →  mover"), TEXT("↑  girar"), TEXT("↓  acelerar"), TEXT("ESPAÇO  queda"), TEXT("C  reserva")};
		for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(Controls)); ++Index)
		{
			Painter.Text(FVector2f(65, 500 + Index * 22.0f), Controls[Index], 17, Color(TEXT("b3c4f2")));
		}
	}

	const FButtonStyle& GetPauseButtonStyle()
	{
		static const FButtonStyle Style = FButtonStyle()
			.SetNormal(FSlateColorBrush(Color(TEXT("20243c"))))
			.SetHovered(FSlateColorBrush(Color(TEXT("353958"))))
			.SetPressed(FSlateColorBrush(Color(TEXT("151931"))));
		return Style;
	}
}

class STetrisMatchCanvas : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(STetrisMatchCanvas) : _HorizonTexture(nullptr) {}
		SLATE_ARGUMENT(UTexture2D*, HorizonTexture)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		HorizonBrush.SetResourceObject(InArgs._HorizonTexture);
		HorizonBrush.DrawAs = ESlateBrushDrawType::Image;
	}

	void SetSnapshot(const FTetrisMatchSnapshot& InSnapshot)
	{
		Snapshot = InSnapshot;
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	void SetFlashRows(TConstArrayView<int32> Rows)
	{
		FlashRows.Reset();
		FlashRows.Append(Rows.GetData(), Rows.Num());
		Invalidate(EInvalidateWidgetReason::Paint);
	}

private:
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override
	{
		return FVector2D(ReferenceSize);
	}

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& CullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
	{
		FTetrisCanvasPainter Painter(AllottedGeometry, OutDrawElements, LayerId);
		if (HorizonBrush.GetResourceObject())
		{
			Painter.Image(FVector2f::ZeroVector, ReferenceSize, HorizonBrush);
		}
		else
		{
			Painter.Box(FVector2f::ZeroVector, ReferenceSize, Color(TEXT("080b21")));
		}
		Painter.NextLayer();
		DrawLabels(Painter);

		if (Snapshot)
		{
			DrawBoard(Painter, Snapshot.GetValue(), FlashRows);
			DrawHud(Painter, Snapshot.GetValue());
			if (Snapshot->bFinished)
			{
				Painter.NextLayer();
				Painter.Box(FVector2f::ZeroVector, ReferenceSize, FLinearColor(0.015f, 0.02f, 0.08f, 0.84f));
				Painter.NextLayer();
				Painter.Text(FVector2f(640, 300), TEXT("GAME OVER"), 54, Pink, true);
				Painter.Text(FVector2f(640, 351), TEXT("Recarregue a cena para jogar novamente"), 20, Cyan, true);
			}
			else if (Snapshot->bPaused)
			{
				Painter.NextLayer();
				Painter.Box(FVector2f::ZeroVector, ReferenceSize, FLinearColor(0.025f, 0.015f, 0.1f, 0.73f));
				Painter.NextLayer();
				Painter.Text(FVector2f(640, 330), TEXT("PAUSADO"), 54, Cyan, true);
			}
		}
		return Painter.GetLayer();
	}

	FSlateBrush HorizonBrush;
	TOptional<FTetrisMatchSnapshot> Snapshot;
	TArray<int32> FlashRows;
};

void STetrisGameView::Construct(const FArguments& InArgs)
{
	OnPauseRequested = InArgs._OnPauseRequested;
	OnClearFlashFinished = InArgs._OnClearFlashFinished;

	ChildSlot
	[
		SNew(SScaleBox)
		.Stretch(EStretch::ScaleToFit)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(ReferenceSize.X)
			.HeightOverride(ReferenceSize.Y)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SAssignNew(Canvas, STetrisMatchCanvas)
					.Visibility(EVisibility::HitTestInvisible)
					.HorizonTexture(InArgs._HorizonTexture)
				]
				+ SOverlay::Slot()
				[
					SNew(SConstraintCanvas)
					.Visibility(EVisibility::SelfHitTestInvisible)
					+ SConstraintCanvas::Slot()
					.Offset(FMargin(1060, 38, 170, 49))
					[
						SAssignNew(PauseButton, SButton)
						.ButtonStyle(&GetPauseButtonStyle())
						.IsFocusable(false)
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						.OnClicked(this, &STetrisGameView::HandlePauseClicked)
						[
							SAssignNew(PauseLabel, STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 19))
							.ColorAndOpacity(FLinearColor::White)
							.Text(FText::FromString(TEXT("Pausar  [Esc]")))
						]
					]
				]
			]
		]
	];
}

void STetrisGameView::SetSnapshot(const FTetrisMatchSnapshot& Snapshot)
{
	Canvas->SetSnapshot(Snapshot);
	PauseButton->SetVisibility(Snapshot.bFinished ? EVisibility::Collapsed : EVisibility::Visible);
	if (bPaused != Snapshot.bPaused)
	{
		bPaused = Snapshot.bPaused;
		PauseLabel->SetText(FText::FromString(bPaused ? TEXT("Continuar  [Esc]") : TEXT("Pausar  [Esc]")));
	}
}

void STetrisGameView::StartClearFlash(TConstArrayView<int32> Rows)
{
	Canvas->SetFlashRows(Rows);
	FlashTimeRemaining = ClearFlashSeconds;
}

void STetrisGameView::AdvanceFlash(double DeltaSeconds)
{
	if (bPaused || FlashTimeRemaining <= 0.0)
	{
		return;
	}

	FlashTimeRemaining -= DeltaSeconds;
	if (FlashTimeRemaining <= 0.0)
	{
		Canvas->SetFlashRows({});
		OnClearFlashFinished.ExecuteIfBound();
	}
}

FReply STetrisGameView::HandlePauseClicked()
{
	OnPauseRequested.ExecuteIfBound();
	return FReply::Handled();
}
