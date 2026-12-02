#pragma once

#include "TetrisMatch.h"
#include "Widgets/SCompoundWidget.h"

class SButton;
class STextBlock;
class STetrisMatchCanvas;
class UTexture2D;

class STetrisGameView : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STetrisGameView) : _HorizonTexture(nullptr) {}
		SLATE_ARGUMENT(UTexture2D*, HorizonTexture)
		SLATE_EVENT(FSimpleDelegate, OnPauseRequested)
		SLATE_EVENT(FSimpleDelegate, OnClearFlashFinished)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetSnapshot(const FTetrisMatchSnapshot& Snapshot);
	void StartClearFlash(TConstArrayView<int32> Rows);
	void AdvanceFlash(double DeltaSeconds);

private:
	FReply HandlePauseClicked();

	TSharedPtr<STetrisMatchCanvas> Canvas;
	TSharedPtr<SButton> PauseButton;
	TSharedPtr<STextBlock> PauseLabel;
	FSimpleDelegate OnPauseRequested;
	FSimpleDelegate OnClearFlashFinished;
	double FlashTimeRemaining = 0.0;
	bool bPaused = false;
};
