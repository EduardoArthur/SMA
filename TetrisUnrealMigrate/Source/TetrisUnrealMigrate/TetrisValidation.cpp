#include "TetrisValidation.h"

#if UE_BUILD_DEVELOPMENT && !WITH_EDITOR

#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "HAL/PlatformMisc.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "TetrisGameMode.h"
#include "TetrisGameView.h"
#include "TetrisMatch.h"
#include "TetrisPlayerController.h"
#include "UObject/Package.h"

struct FTetrisMatchFixture
{
	static constexpr int32 TestSeed = 2468;

	static FString GetSlot(const FTetrisMatch& Match) { return Match.SaveSlot; }
	static int32 GetUserIndex(const FTetrisMatch& Match) { return Match.LocalUserIndex; }
	static int32 DrawPiece(FTetrisMatch& Match) { return Match.DrawPieceId(); }
	static double GetElapsed(const FTetrisMatch& Match) { return Match.ElapsedSeconds; }
	static void SetElapsed(FTetrisMatch& Match, double Time) { Match.ElapsedSeconds = Time; }
	static int32 GetLockResets(const FTetrisMatch& Match) { return Match.LockResetsRemaining; }
	static void PlaceActiveOnFloor(FTetrisMatch& Match) { Match.Board.HardDrop(); }

	static bool AddFixedGroup(FTetrisBoardState& Board, int32 PieceId, TConstArrayView<FIntPoint> Cells)
	{
		if (!Board.SpawnPiece(PieceId, Cells))
		{
			return false;
		}
		Board.LockActivePiece();
		return true;
	}

	static bool PrepareClear(FTetrisMatch& Match, int32 LineCount)
	{
		Match.Board.Reset();
		const bool bHorizontal = LineCount == 1;
		TArray<FIntPoint> FixedCells;
		for (int32 Row = FTetrisBoardState::RowCount - LineCount; Row < FTetrisBoardState::RowCount; ++Row)
		{
			for (int32 Column = 0; Column < FTetrisBoardState::ColumnCount; ++Column)
			{
				const bool bGap = bHorizontal ? Column >= 3 && Column <= 6 : Column == 4;
				if (!bGap)
				{
					FixedCells.Emplace(Column, Row);
				}
			}
		}
		// Fill incomplete setup groups above the scenario, clear of the active piece and its descent.
		for (int32 Column = 0; FixedCells.Num() % FTetrisBoardState::ActiveCellCount != 0; ++Column)
		{
			FixedCells.Emplace(Column, 8);
		}
		for (int32 Index = 0; Index < FixedCells.Num(); Index += FTetrisBoardState::ActiveCellCount)
		{
			if (!AddFixedGroup(Match.Board, 2, MakeArrayView(FixedCells).Slice(Index, FTetrisBoardState::ActiveCellCount)))
			{
				return false;
			}
		}
		const FIntPoint Vertical[] = {{4, 2}, {4, 1}, {4, 3}, {4, 4}};
		const TConstArrayView<FIntPoint> Active = bHorizontal ? FTetrisMatch::GetSpawnCells(0) : MakeArrayView(Vertical);
		return SetActivePiece(Match, 0, Active);
	}

	static bool PrepareTopOut(FTetrisMatch& Match)
	{
		Match.Board.Reset();
		const FIntPoint Blocker[] = {{4, 1}, {3, 1}, {4, 0}, {3, 0}};
		const FIntPoint Incoming[] = {{4, 5}, {5, 5}, {4, 6}, {5, 6}};
		Match.NextPieceId = 0;
		Match.OnEvent.Broadcast(ETetrisMatchEvent::NextChanged);
		return AddFixedGroup(Match.Board, 5, Blocker) && SetActivePiece(Match, 1, Incoming);
	}

private:
	static bool SetActivePiece(FTetrisMatch& Match, int32 PieceId, TConstArrayView<FIntPoint> Cells)
	{
		if (!Match.Board.SpawnPiece(PieceId, Cells))
		{
			return false;
		}
		Match.ActivePieceId = PieceId;
		Match.GroundedTime = 0.0;
		Match.LockResetsRemaining = FTetrisMatch::GroundedLockResets;
		Match.OnEvent.Broadcast(ETetrisMatchEvent::BoardChanged);
		return true;
	}
};

namespace
{
	struct FTetrisSmokeResult
	{
		FString Text = TEXT("TETRIS_SMOKE_V1\n");
		bool bPassed = true;

		void Check(const TCHAR* Id, bool bCondition)
		{
			Text += FString::Printf(TEXT("%s=%s\n"), Id, bCondition ? TEXT("PASS") : TEXT("FAIL"));
			bPassed &= bCondition;
		}
	};

	FIntPoint FirstActiveCell(const FTetrisMatchSnapshot& Snapshot)
	{
		return Snapshot.ActiveCells.IsEmpty() ? FIntPoint(-100, -100) : Snapshot.ActiveCells[0];
	}

	bool Nearly(double Actual, double Expected)
	{
		return FMath::IsNearlyEqual(Actual, Expected, 1.0e-8);
	}

	void CheckBoard(FTetrisSmokeResult& Result)
	{
		FTetrisBoardState Board;
		const auto HorizontalI = FTetrisMatch::GetSpawnCells(0);
		const bool bSpawned = Board.SpawnPiece(0, HorizontalI);
		const bool bValid = Board.CanMove(FIntPoint(0, 1));
		const bool bRejected = !Board.TryMove(FIntPoint(-4, 0));
		const int32 Ghost = Board.GetDropDistance();
		const int32 Dropped = Board.HardDrop();
		const TArray<int32> Filled = Board.LockActivePiece();
		const auto Grid = Board.GetGrid();
		Result.Check(TEXT("board-placement-drop"),
			bSpawned && bValid && bRejected && Grid.Num() == 20 && Grid[0].Num() == 10 &&
			Ghost == 18 && Dropped == Ghost && Filled.IsEmpty() &&
			Grid[19][3] == 0 && Grid[19][4] == 0 && Grid[19][5] == 0 && Grid[19][6] == 0);

		Board.Reset();
		const FIntPoint AtLeftWall[] = {{0, 3}, {0, 2}, {0, 4}, {0, 5}};
		const TArray<FIntPoint> ExpectedRotation = {{2, 3}, {3, 3}, {1, 3}, {0, 3}};
		const bool bRotation = Board.SpawnPiece(0, AtLeftWall) && Board.TryRotateClockwise() &&
			Board.GetActiveCells() == ExpectedRotation;

		Board.Reset();
		const FIntPoint Left[] = {{0, 19}, {1, 19}, {2, 19}, {3, 19}};
		const FIntPoint Middle[] = {{4, 19}, {5, 19}, {6, 19}, {7, 19}};
		const FIntPoint End[] = {{8, 19}, {9, 19}, {0, 18}, {1, 17}};
		const bool bFilled = FTetrisMatchFixture::AddFixedGroup(Board, 0, Left) &&
			FTetrisMatchFixture::AddFixedGroup(Board, 1, Middle) && Board.SpawnPiece(2, End);
		const TArray<int32> FullRows = Board.LockActivePiece();
		const bool bTopOut = !Board.SpawnPiece(0, Left) && Board.IsGameOver();
		Board.ClearRows(FullRows);
		const auto Compacted = Board.GetGrid();
		Result.Check(TEXT("board-rotation-compaction-topout"),
			bRotation && bFilled && FullRows.Num() == 1 && FullRows[0] == 19 && bTopOut &&
			Compacted[19][0] == 2 && Compacted[18][1] == 2 && Compacted[19][4] == FTetrisBoardState::EmptyCell);
	}

	void CheckBagAndHold(FTetrisSmokeResult& Result, FTetrisMatch& Match)
	{
		// StartMatch draws Active and Next. Include them at the beginning of the two observed bags.
		Match.StartMatch(FTetrisMatchFixture::TestSeed);
		const FTetrisMatchSnapshot Initial = Match.GetSnapshot();
		TArray<int32> Draws = {Initial.ActivePieceId, Initial.NextPieceId};
		while (Draws.Num() < 2 * FTetrisMatch::PieceCount)
		{
			Draws.Add(FTetrisMatchFixture::DrawPiece(Match));
		}
		bool bBags = true;
		FString BagsText;
		for (int32 Index = 0; Index < Draws.Num(); Index += FTetrisMatch::PieceCount)
		{
			int32 Mask = 0;
			for (int32 Pick = 0; Pick < FTetrisMatch::PieceCount; ++Pick)
			{
				const int32 Id = Draws[Index + Pick];
				if (Id >= 0 && Id < FTetrisMatch::PieceCount)
				{
					Mask |= 1 << Id;
				}
				BagsText += FString::Printf(TEXT("%d%s"), Id, Pick == FTetrisMatch::PieceCount - 1 ? TEXT(" ") : TEXT(","));
			}
			bBags &= Mask == (1 << FTetrisMatch::PieceCount) - 1;
		}
		Result.Check(TEXT("two-complete-bags"), bBags);
		Result.Text += FString::Printf(TEXT("bag-sequence=%s\n"), *BagsText.TrimEnd());

		Match.StartMatch(FTetrisMatchFixture::TestSeed);
		Match.HoldPiece();
		const FTetrisMatchSnapshot FirstHold = Match.GetSnapshot();
		const bool bFirstHold = FirstHold.ActivePieceId == Initial.NextPieceId &&
			FirstHold.HeldPieceId == Initial.ActivePieceId && FirstHold.NextPieceId == Draws[2] && FirstHold.bHoldLocked;
		Match.HoldPiece();
		const FTetrisMatchSnapshot BlockedHold = Match.GetSnapshot();
		const bool bBlocked = BlockedHold.ActivePieceId == FirstHold.ActivePieceId &&
			BlockedHold.HeldPieceId == FirstHold.HeldPieceId && BlockedHold.NextPieceId == FirstHold.NextPieceId;
		Match.HardDrop();
		const FTetrisMatchSnapshot AfterLock = Match.GetSnapshot();
		Match.HoldPiece();
		const FTetrisMatchSnapshot Swapped = Match.GetSnapshot();
		Result.Check(TEXT("hold-and-next"), bFirstHold && bBlocked && !AfterLock.bHoldLocked &&
			Swapped.ActivePieceId == Initial.ActivePieceId && Swapped.HeldPieceId == AfterLock.ActivePieceId &&
			Swapped.NextPieceId == AfterLock.NextPieceId && Swapped.bHoldLocked);
	}

	void CheckMatchClock(FTetrisSmokeResult& Result, FTetrisMatch& Match)
	{
		Match.StartMatch(FTetrisMatchFixture::TestSeed);
		const FIntPoint Origin = FirstActiveCell(Match.GetSnapshot());
		Match.SetHorizontalInput(-1, true);
		const FIntPoint First = FirstActiveCell(Match.GetSnapshot());
		Match.AdvanceTime(0.179);
		const bool bBeforeFirst = FirstActiveCell(Match.GetSnapshot()) == First;
		Match.AdvanceTime(0.0011);
		const FIntPoint Second = FirstActiveCell(Match.GetSnapshot());
		Match.AdvanceTime(0.0798);
		const bool bBeforeSecond = FirstActiveCell(Match.GetSnapshot()) == Second;
		Match.AdvanceTime(0.0002);
		Result.Check(TEXT("repeat-cadence"), First == Origin + FIntPoint(-1, 0) && bBeforeFirst &&
			Second == First + FIntPoint(-1, 0) && bBeforeSecond && FirstActiveCell(Match.GetSnapshot()) == Second + FIntPoint(-1, 0));

		Match.StartMatch(FTetrisMatchFixture::TestSeed);
		const FIntPoint GravityStart = FirstActiveCell(Match.GetSnapshot());
		const bool bInitialInterval = Nearly(Match.GetSnapshot().FallInterval, 1.0);
		Match.AdvanceTime(0.999);
		const bool bBeforeGravity = FirstActiveCell(Match.GetSnapshot()) == GravityStart;
		Match.AdvanceTime(0.0011);
		const FIntPoint AfterGravity = FirstActiveCell(Match.GetSnapshot());
		Match.SetSoftDropInput(true);
		const bool bSoftInterval = Nearly(Match.GetSnapshot().FallInterval, 0.05);
		Match.AdvanceTime(0.049);
		const bool bBeforeSoft = FirstActiveCell(Match.GetSnapshot()) == AfterGravity;
		Match.AdvanceTime(0.0011);
		const FIntPoint AfterSoft = FirstActiveCell(Match.GetSnapshot());
		Match.SetSoftDropInput(false);
		Result.Check(TEXT("gravity-soft-drop"), bInitialInterval && bBeforeGravity && AfterGravity == GravityStart + FIntPoint(0, 1) &&
			bSoftInterval && bBeforeSoft && AfterSoft == AfterGravity + FIntPoint(0, 1) && Nearly(Match.GetSnapshot().FallInterval, 1.0));

		Match.StartMatch(FTetrisMatchFixture::TestSeed);
		bool bSpeedSteps = true;
		for (int32 Step = 1; Step <= 9; ++Step)
		{
			FTetrisMatchFixture::SetElapsed(Match, 30.0 * Step - 0.001);
			Match.AdvanceTime(0.0009);
			bSpeedSteps &= Nearly(Match.GetSnapshot().FallInterval, FMath::Max(0.2, 1.0 - 0.1 * (Step - 1)));
			Match.AdvanceTime(0.0002);
			bSpeedSteps &= Nearly(Match.GetSnapshot().FallInterval, FMath::Max(0.2, 1.0 - 0.1 * Step));
		}
		Result.Check(TEXT("gravity-speed-steps"), bSpeedSteps);

		Match.StartMatch(FTetrisMatchFixture::TestSeed);
		Match.SetHorizontalInput(-1, true);
		Match.SetSoftDropInput(true);
		const double BeforePause = FTetrisMatchFixture::GetElapsed(Match);
		const auto PausedCells = Match.GetSnapshot().ActiveCells;
		Match.SetPaused(true);
		Match.SetHorizontalInput(-1, false);
		Match.SetSoftDropInput(false);
		Match.AdvanceTime(3.0);
		const bool bFrozen = Match.GetSnapshot().bPaused && FTetrisMatchFixture::GetElapsed(Match) == BeforePause &&
			Match.GetSnapshot().ActiveCells == PausedCells;
		Match.SetPaused(false);
		Match.AdvanceTime(0.2);
		Result.Check(TEXT("pause-time-and-release"), bFrozen && Match.GetSnapshot().ActiveCells == PausedCells &&
			Nearly(Match.GetSnapshot().FallInterval, 1.0));

		Match.StartMatch(FTetrisMatchFixture::TestSeed);
		FTetrisMatchFixture::PlaceActiveOnFloor(Match);
		bool bResets = FTetrisMatchFixture::GetLockResets(Match) == 5;
		for (int32 Attempt = 0; Attempt < 6; ++Attempt)
		{
			const int32 Direction = Attempt % 2 == 0 ? -1 : 1;
			Match.AdvanceTime(0.449);
			const FIntPoint BeforeAdjust = FirstActiveCell(Match.GetSnapshot());
			Match.SetHorizontalInput(Direction, true);
			Match.SetHorizontalInput(Direction, false);
			bResets &= FirstActiveCell(Match.GetSnapshot()) == BeforeAdjust + FIntPoint(Direction, 0) &&
				FTetrisMatchFixture::GetLockResets(Match) == FMath::Max(0, 4 - Attempt);
		}
		Match.AdvanceTime(0.0011);
		const auto AfterLock = Match.GetSnapshot();
		bool bFixedCell = false;
		for (const int32 Value : AfterLock.Grid[FTetrisBoardState::RowCount - 1])
		{
			bFixedCell |= Value != FTetrisBoardState::EmptyCell;
		}
		Result.Check(TEXT("grounded-lock-resets"), bResets && bFixedCell &&
			FTetrisMatchFixture::GetLockResets(Match) == 5 && FirstActiveCell(AfterLock).Y <= 1);
	}

	void CheckScoresAndSave(FTetrisSmokeResult& Result, FTetrisMatch& Match, const FString& SaveSlot)
	{
		constexpr int64 Scores[] = {100, 300, 500, 800};
		const bool bFresh = !UGameplayStatics::DoesSaveGameExist(SaveSlot, 0);
		bool bAllScores = true;
		for (int32 Count = 1; Count <= static_cast<int32>(UE_ARRAY_COUNT(Scores)); ++Count)
		{
			Match.StartMatch(FTetrisMatchFixture::TestSeed);
			bAllScores &= FTetrisMatchFixture::PrepareClear(Match, Count);
			Match.HardDrop();
			const FTetrisMatchSnapshot Pending = Match.GetSnapshot();
			bAllScores &= Pending.bWaitingForClear && Pending.PendingRows.Num() == Count && Pending.Score == 0;
			Match.ConfirmClearAnimation();
			const FTetrisMatchSnapshot Cleared = Match.GetSnapshot();
			bAllScores &= !Cleared.bWaitingForClear && Cleared.Score == Scores[Count - 1] && Cleared.HighScore == Cleared.Score;
		}
		Result.Check(TEXT("score-all-clear-sizes"), bAllScores);

		FTetrisMatch Reloaded(SaveSlot);
		Reloaded.StartMatch(FTetrisMatchFixture::TestSeed);
		const FTetrisMatchSnapshot Snapshot = Reloaded.GetSnapshot();
		Result.Check(TEXT("isolated-save-reload"), bFresh && UGameplayStatics::DoesSaveGameExist(SaveSlot, 0) &&
			Snapshot.Score == 0 && Snapshot.HighScore == Scores[3]);
		UGameplayStatics::DeleteGameInSlot(SaveSlot, 0);
	}
}

ETetrisFixtureMode FTetrisValidation::GetMode()
{
	static const ETetrisFixtureMode Mode = []()
	{
		FString Name;
		if (FParse::Value(FCommandLine::Get(), TEXT("TetrisFixture="), Name))
		{
			if (Name == TEXT("Smoke")) { return ETetrisFixtureMode::Smoke; }
			if (Name == TEXT("Clear")) { return ETetrisFixtureMode::Clear; }
			if (Name == TEXT("TopOut")) { return ETetrisFixtureMode::TopOut; }
		}
		return ETetrisFixtureMode::None;
	}();
	return Mode;
}

FString FTetrisValidation::SelectSaveSlot()
{
	if (GetMode() == ETetrisFixtureMode::None)
	{
		return TEXT("TetrisHighScore");
	}
	return TEXT("TetrisFixture_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
}

void FTetrisValidation::ConfigureVisibleFixture(FTetrisMatch& Match, ETetrisFixtureMode Mode)
{
	const bool bPrepared = Mode == ETetrisFixtureMode::Clear
		? FTetrisMatchFixture::PrepareClear(Match, 1)
		: FTetrisMatchFixture::PrepareTopOut(Match);
	if (!bPrepared)
	{
		FPlatformMisc::RequestExitWithStatus(false, 1, TEXT("Tetris visible fixture setup failed"));
	}
}

void FTetrisValidation::DiscardFixtureSave(const FTetrisMatch& Match)
{
	const FString Slot = FTetrisMatchFixture::GetSlot(Match);
	if (Slot.StartsWith(TEXT("TetrisFixture_")))
	{
		UGameplayStatics::DeleteGameInSlot(Slot, FTetrisMatchFixture::GetUserIndex(Match));
	}
}

void FTetrisValidation::RunPackagedSmoke(ATetrisPlayerController& Controller)
{
	FTetrisSmokeResult Result;
	UWorld* World = Controller.GetWorld();
	Result.Check(TEXT("boot-map-mode-view"), World && World->GetAuthGameMode<ATetrisGameMode>() &&
		World->GetOutermost()->GetName() == TEXT("/Game/Tetris/Maps/TetrisGame") && Controller.GameView.IsValid());

	FVector2D ViewportSize = FVector2D::ZeroVector;
	if (const UGameViewportClient* Viewport = Controller.GameplayViewport.Get())
	{
		Viewport->GetViewportSize(ViewportSize);
	}
	Result.Check(TEXT("boot-resolution"), ViewportSize == FVector2D(1280, 720));

	const FKey ExpectedKeys[] = {EKeys::Left, EKeys::Right, EKeys::Down, EKeys::Up, EKeys::SpaceBar, EKeys::C, EKeys::Escape};
	bool bMappings = false;
	if (const UEnhancedInputLocalPlayerSubsystem* Subsystem = Controller.BoundInputSubsystem.Get();
		Subsystem && Controller.InputContext && Subsystem->HasMappingContext(Controller.InputContext))
	{
		const auto& Mappings = Controller.InputContext->GetMappings();
		bMappings = Mappings.Num() == static_cast<int32>(UE_ARRAY_COUNT(ExpectedKeys));
		for (const FKey& Key : ExpectedKeys)
		{
			bMappings &= Mappings.ContainsByPredicate([&Key](const FEnhancedActionKeyMapping& Mapping)
			{
				return Mapping.Action && Mapping.Key == Key;
			});
		}
	}
	Result.Check(TEXT("enhanced-input-bindings"), bMappings);

	FTetrisMatch& Live = Controller.Match;
	const FTetrisMatchSnapshot Initial = Live.GetSnapshot();
	bool bEmptyBoard = true;
	for (const FTetrisBoardState::FRow& Row : Initial.Grid)
	{
		for (const int32 Cell : Row)
		{
			bEmptyBoard &= Cell == FTetrisBoardState::EmptyCell;
		}
	}
	Result.Check(TEXT("initial-presentation"), Controller.HorizonTexture && Controller.HorizonTexture->GetPathName() ==
		TEXT("/Game/Tetris/Media/T_Horizon.T_Horizon") && Initial.Score == 0 && Initial.HighScore == 0 &&
		bEmptyBoard && Initial.HeldPieceId == FTetrisMatch::NoPieceId && Initial.NextPieceId >= 0 &&
		Initial.ActiveCells.Num() == FTetrisBoardState::ActiveCellCount && Initial.DropDistance > 0 && !Initial.bFinished);

	CheckBoard(Result);
	const FString ModelSlot = FTetrisMatchFixture::GetSlot(Live) + TEXT("_Model");
	FTetrisMatch Model(ModelSlot);
	CheckBagAndHold(Result, Model);
	CheckMatchClock(Result, Model);

	TArray<ETetrisMatchEvent> ClearEvents;
	const FDelegateHandle ClearListener = Live.OnEvent.AddLambda([&ClearEvents](ETetrisMatchEvent Event)
	{
		ClearEvents.Add(Event);
	});
	const bool bClearPrepared = FTetrisMatchFixture::PrepareClear(Live, 1);
	Controller.HandleHardDrop();
	const auto PendingClear = Live.GetSnapshot();
	Controller.ToggleMatchPause();
	Controller.GameView->AdvanceFlash(1.0);
	const auto PausedClear = Live.GetSnapshot();
	Controller.ToggleMatchPause();
	Controller.GameView->AdvanceFlash(0.219);
	const auto BeforeClear = Live.GetSnapshot();
	Controller.GameView->AdvanceFlash(0.0011);
	const auto AfterClear = Live.GetSnapshot();
	Live.OnEvent.Remove(ClearListener);
	const int32 PendingEvent = ClearEvents.IndexOfByKey(ETetrisMatchEvent::RowsPendingClear);
	const int32 ClearedEvent = ClearEvents.IndexOfByKey(ETetrisMatchEvent::RowsCleared);
	const int32 ScoreEvent = ClearEvents.IndexOfByKey(ETetrisMatchEvent::ScoreChanged);
	const int32 HighScoreEvent = ClearEvents.IndexOfByKey(ETetrisMatchEvent::HighScoreChanged);
	const int32 NextEvent = ClearEvents.IndexOfByKey(ETetrisMatchEvent::NextChanged);
	Result.Check(TEXT("scene-clear-flash-and-order"), bClearPrepared && PendingClear.bWaitingForClear &&
		PausedClear.bPaused && PausedClear.bWaitingForClear && PausedClear.Score == 0 &&
		BeforeClear.bWaitingForClear && BeforeClear.Score == 0 && !AfterClear.bWaitingForClear &&
		AfterClear.Score == 100 && AfterClear.ActivePieceId == PendingClear.NextPieceId &&
		PendingEvent >= 0 && ClearedEvent > PendingEvent && ScoreEvent > ClearedEvent && HighScoreEvent > ScoreEvent && NextEvent > HighScoreEvent);

	CheckScoresAndSave(Result, Model, ModelSlot);
	const bool bTopOutPrepared = FTetrisMatchFixture::PrepareTopOut(Live);
	Controller.HandleHardDrop();
	const auto TopOut = Live.GetSnapshot();
	Controller.HandleHardDrop();
	Controller.ToggleMatchPause();
	const auto AfterTopOutInput = Live.GetSnapshot();
	Result.Check(TEXT("scene-top-out"), bTopOutPrepared && TopOut.bFinished &&
		AfterTopOutInput.bFinished && !AfterTopOutInput.bPaused && TopOut.Score == AfterTopOutInput.Score &&
		TopOut.NextPieceId == AfterTopOutInput.NextPieceId);

	Result.Text += Result.bPassed ? TEXT("overall=PASS\n") : TEXT("overall=FAIL\n");
	FString ResultPath;
	const bool bWritten = FParse::Value(FCommandLine::Get(), TEXT("TetrisResult="), ResultPath) &&
		FFileHelper::SaveStringToFile(Result.Text, *ResultPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FPlatformMisc::RequestExitWithStatus(false, Result.bPassed && bWritten ? 0 : 1, TEXT("Tetris packaged smoke"));
}

#endif
