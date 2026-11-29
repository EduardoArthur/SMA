#pragma once

#include "CoreMinimal.h"
#include "Input/Reply.h"
#include "Widgets/SCompoundWidget.h"

class ASnakePlayerController;
class FSnakeRunController;
class STextBlock;
enum class ESnakeRunState : uint8;

class SSnakeGameWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SSnakeGameWidget) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ASnakePlayerController>, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime) override;

private:
	FSnakeRunController* GetRun() const;
	EVisibility ShowState(ESnakeRunState State) const;
	bool IsModal() const;
	TSharedRef<SWidget> MakeScreens();
	TSharedRef<SWidget> MakeSettings();
	TSharedRef<SWidget> MakeSliderRow(const FText& Label, bool bIsMusic);
	FReply OpenSettings();
	FReply CloseSettings();
	FReply Pause();

	TWeakObjectPtr<ASnakePlayerController> Owner;
	TSharedPtr<STextBlock> TitleText;
	TSharedPtr<STextBlock> NewBestText;
};
