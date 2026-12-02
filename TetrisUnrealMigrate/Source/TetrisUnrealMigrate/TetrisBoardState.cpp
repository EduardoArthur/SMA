#include "TetrisBoardState.h"

namespace
{
	const FIntPoint RotationOffsets[] = {
		{0, 0}, {-1, 0}, {1, 0}, {-2, 0}, {2, 0},
		{0, -1}, {-1, -1}, {1, -1}, {0, -2}, {0, 1}
	};
}

FTetrisBoardState::FTetrisBoardState()
{
	Reset();
}

void FTetrisBoardState::Reset()
{
	const FRow EmptyRow = MakeEmptyRow();
	for (FRow& Row : Grid)
	{
		Row = EmptyRow;
	}
	ActiveCells.Reset();
	ActivePieceId = NoPieceId;
	bGameOver = false;
}

bool FTetrisBoardState::SpawnPiece(int32 PieceId, TConstArrayView<FIntPoint> Cells)
{
	if (!CanPlace(Cells))
	{
		bGameOver = true;
		return false;
	}

	ActivePieceId = PieceId;
	ActiveCells.Reset(ActiveCellCount);
	ActiveCells.Append(Cells.GetData(), Cells.Num());
	bGameOver = false;
	return true;
}

FTetrisBoardState::FGrid FTetrisBoardState::GetGrid() const
{
	return Grid;
}

TArray<FIntPoint> FTetrisBoardState::GetActiveCells() const
{
	return ActiveCells;
}

bool FTetrisBoardState::IsGameOver() const
{
	return bGameOver;
}

bool FTetrisBoardState::CanMove(FIntPoint Offset) const
{
	return HasActivePiece() && CanPlace(OffsetCells(ActiveCells, Offset));
}

bool FTetrisBoardState::TryMove(FIntPoint Offset)
{
	if (!HasActivePiece())
	{
		return false;
	}

	TArray<FIntPoint> Candidate = OffsetCells(ActiveCells, Offset);
	if (!CanPlace(Candidate))
	{
		return false;
	}

	ActiveCells = MoveTemp(Candidate);
	return true;
}

bool FTetrisBoardState::TryRotateClockwise()
{
	if (!HasActivePiece())
	{
		return false;
	}

	const FIntPoint Pivot = ActiveCells[0];
	TArray<FIntPoint> RotatedCells;
	RotatedCells.Reserve(ActiveCellCount);
	for (const FIntPoint Cell : ActiveCells)
	{
		const FIntPoint RelativeCell = Cell - Pivot;
		RotatedCells.Add(Pivot + FIntPoint(-RelativeCell.Y, RelativeCell.X));
	}

	for (const FIntPoint Offset : RotationOffsets)
	{
		TArray<FIntPoint> Candidate = OffsetCells(RotatedCells, Offset);
		if (CanPlace(Candidate))
		{
			ActiveCells = MoveTemp(Candidate);
			return true;
		}
	}
	return false;
}

int32 FTetrisBoardState::HardDrop()
{
	const int32 Distance = GetDropDistance();
	if (Distance > 0)
	{
		ActiveCells = OffsetCells(ActiveCells, FIntPoint(0, Distance));
	}
	return Distance;
}

int32 FTetrisBoardState::GetDropDistance() const
{
	int32 Distance = 0;
	while (CanMove(FIntPoint(0, Distance + 1)))
	{
		++Distance;
	}
	return Distance;
}

TArray<int32> FTetrisBoardState::LockActivePiece()
{
	TArray<int32> CompletedRows;
	if (!HasActivePiece())
	{
		return CompletedRows;
	}

	for (const FIntPoint Cell : ActiveCells)
	{
		Grid[Cell.Y][Cell.X] = ActivePieceId;
	}
	ActiveCells.Reset();
	ActivePieceId = NoPieceId;

	for (int32 RowIndex = 0; RowIndex < RowCount; ++RowIndex)
	{
		if (IsRowFull(RowIndex))
		{
			CompletedRows.Add(RowIndex);
		}
	}
	return CompletedRows;
}

void FTetrisBoardState::ClearRows(TConstArrayView<int32> Rows)
{
	if (Rows.IsEmpty())
	{
		return;
	}

	int32 WriteRow = RowCount - 1;
	for (int32 ReadRow = RowCount - 1; ReadRow >= 0; --ReadRow)
	{
		if (Rows.Contains(ReadRow))
		{
			continue;
		}
		Grid[WriteRow] = Grid[ReadRow];
		--WriteRow;
	}

	const FRow EmptyRow = MakeEmptyRow();
	while (WriteRow >= 0)
	{
		Grid[WriteRow] = EmptyRow;
		--WriteRow;
	}
}

FTetrisBoardState::FRow FTetrisBoardState::MakeEmptyRow()
{
	FRow Row;
	for (int32& Cell : Row)
	{
		Cell = EmptyCell;
	}
	return Row;
}

bool FTetrisBoardState::IsInsideBoard(FIntPoint Cell)
{
	return Cell.X >= 0 && Cell.X < ColumnCount && Cell.Y >= 0 && Cell.Y < RowCount;
}

TArray<FIntPoint> FTetrisBoardState::OffsetCells(TConstArrayView<FIntPoint> Cells, FIntPoint Offset)
{
	TArray<FIntPoint> Result;
	Result.Reserve(Cells.Num());
	for (const FIntPoint Cell : Cells)
	{
		Result.Add(Cell + Offset);
	}
	return Result;
}

bool FTetrisBoardState::HasActivePiece() const
{
	return ActivePieceId != NoPieceId && ActiveCells.Num() == ActiveCellCount;
}

bool FTetrisBoardState::CanPlace(TConstArrayView<FIntPoint> Cells) const
{
	if (Cells.Num() != ActiveCellCount)
	{
		return false;
	}

	for (const FIntPoint Cell : Cells)
	{
		if (!IsInsideBoard(Cell) || Grid[Cell.Y][Cell.X] != EmptyCell)
		{
			return false;
		}
	}
	return true;
}

bool FTetrisBoardState::IsRowFull(int32 RowIndex) const
{
	for (const int32 Cell : Grid[RowIndex])
	{
		if (Cell == EmptyCell)
		{
			return false;
		}
	}
	return true;
}
