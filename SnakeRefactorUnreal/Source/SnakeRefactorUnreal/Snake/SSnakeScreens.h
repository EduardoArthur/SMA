#pragma once

#include "SnakeRun.h"
#include "UObject/WeakObjectPtrTemplates.h"
#include "Widgets/SCompoundWidget.h"

class ASnakeGameMode;
class STextBlock;
enum class ESnakeSetting : uint8;

class SSnakeScreens : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SSnakeScreens) {}
		SLATE_ARGUMENT(ASnakeGameMode*, GameMode)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	void Tick(const FGeometry& Geometry, double CurrentTime, float DeltaSeconds) override;

private:
	const FSnakeRun* GetRun() const;
	TSharedRef<SWidget> BuildSettings();
	TSharedRef<SWidget> BuildVolumeRow(const FText& Label, ESnakeSetting Setting);
	FText GetScoreText() const;
	FText GetBestText() const;
	FText GetHeadline() const;
	FText GetDetails() const;
	ESnakeRunState GetRunState() const;
	bool HasCard() const;
	bool IsSettingsOpen() const;
	FReply TogglePause();
	FReply OpenSettings();
	FReply CloseSettings();

	TWeakObjectPtr<ASnakeGameMode> GameMode;
	TSharedPtr<STextBlock> Headline;
	TSharedPtr<STextBlock> NewBestLabel;
	double AnimationTime = 0.0;
};
