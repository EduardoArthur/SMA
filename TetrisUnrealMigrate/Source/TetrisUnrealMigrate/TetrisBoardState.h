#pragma once

#include "Containers/Array.h"
#include "Containers/ArrayView.h"
#include "Containers/StaticArray.h"
#include "Math/IntPoint.h"

// Cell coordinates start at the top left and increase to the right and down.
class FTetrisBoardState
{
public:
	static constexpr int32 ColumnCount = 10;
	static constexpr int32 RowCount = 20;
	static constexpr int32 EmptyCell = -1;
	static constexpr int32 ActiveCellCount = 4;
	static constexpr int32 NoPieceId = -1;

	using FRow = TStaticArray<int32, ColumnCount>;
	using FGrid = TStaticArray<FRow, RowCount>;

	FTetrisBoardState();

	void Reset();
	bool SpawnPiece(int32 PieceId, TConstArrayView<FIntPoint> Cells);

	FGrid GetGrid() const;
	TArray<FIntPoint> GetActiveCells() const;
	bool IsGameOver() const;

	bool CanMove(FIntPoint Offset) const;
	bool TryMove(FIntPoint Offset);
	bool TryRotateClockwise();
	int32 HardDrop();
	int32 GetDropDistance() const;
	TArray<int32> LockActivePiece();
	void ClearRows(TConstArrayView<int32> Rows);

private:
	static FRow MakeEmptyRow();
	static bool IsInsideBoard(FIntPoint Cell);
	static TArray<FIntPoint> OffsetCells(TConstArrayView<FIntPoint> Cells, FIntPoint Offset);

	bool HasActivePiece() const;
	bool CanPlace(TConstArrayView<FIntPoint> Cells) const;
	bool IsRowFull(int32 RowIndex) const;

	FGrid Grid;
	TArray<FIntPoint> ActiveCells;
	int32 ActivePieceId = NoPieceId;
	bool bGameOver = false;
};
