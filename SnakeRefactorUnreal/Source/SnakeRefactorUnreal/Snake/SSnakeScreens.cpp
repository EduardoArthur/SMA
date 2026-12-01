#include "SSnakeScreens.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "SSnakeBoard.h"
#include "SnakeGameMode.h"
#include "SnakeSaveGame.h"
#include "Styling/CoreStyle.h"
#include "Styling/StyleDefaults.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

using namespace SnakePalette;

namespace
{
FSlateFontInfo Font(float Size, bool bBold = false, int32 Stroke = 0)
{
	return FCoreStyle::GetDefaultFontStyle(bBold ? TEXT("Bold") : TEXT("Regular"), Size, FFontOutlineSettings(Stroke, Outline));
}

const FSlateRoundedBoxBrush& PanelBrush()
{
	static const FSlateRoundedBoxBrush Brush(Background, 24.0f, Outline, 4.0f);
	return Brush;
}

const FButtonStyle& ButtonStyle()
{
	static const FButtonStyle Style = []
	{
		FButtonStyle Result;
		Result.SetNormal(FSlateRoundedBoxBrush(Accent, 18.0f, Outline, 3.0f));
		Result.SetHovered(FSlateRoundedBoxBrush(FMath::Lerp(Accent, FLinearColor::White, 0.08f), 18.0f, Outline, 3.0f));
		Result.SetPressed(FSlateRoundedBoxBrush(FMath::Lerp(Accent, FLinearColor::Black, 0.08f), 18.0f, Outline, 3.0f));
		Result.SetNormalPadding(FMargin(0));
		Result.SetPressedPadding(FMargin(0));
		return Result;
	}();
	return Style;
}

TSharedRef<SWidget> MakeButton(const FText& Label, float Width, FOnClicked Clicked)
{
	return SNew(SBox).MinDesiredWidth(Width).MinDesiredHeight(52.0f)
	[
		SNew(SButton)
		.ButtonStyle(&ButtonStyle())
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.ContentPadding(FMargin(10))
		.IsFocusable(false)
		.OnClicked(MoveTemp(Clicked))
		[
			SNew(STextBlock).Text(Label).Font(Font(26.0f, true, 3)).ColorAndOpacity(FLinearColor::White)
			.Visibility(EVisibility::HitTestInvisible)
		]
	];
}
}

void SSnakeScreens::Construct(const FArguments& Args)
{
	GameMode = Args._GameMode;
	ChildSlot
	[
		SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()
		[
			SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(Dim)
			.Visibility_Lambda([this]
			{
				return IsSettingsOpen() || GetRunState() == ESnakeRunState::Title || HasCard()
					? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(24, 14, 24, 0)
		[
			SNew(STextBlock).Font(Font(36.0f, true, 4)).ColorAndOpacity(FLinearColor::White)
			.Text(this, &SSnakeScreens::GetScoreText).Visibility(EVisibility::HitTestInvisible)
		]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(24, 14, 24, 0)
		[
			SNew(STextBlock).Font(Font(36.0f, true, 4)).ColorAndOpacity(FLinearColor::White)
			.Text(this, &SSnakeScreens::GetBestText).Visibility(EVisibility::HitTestInvisible)
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 12, 0, 0)
		[
			SNew(SBox).Visibility_Lambda([this] { return GetRunState() == ESnakeRunState::Playing ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
			[
				MakeButton(FText::FromString(TEXT("II")), 64.0f, FOnClicked::CreateSP(this, &SSnakeScreens::TogglePause))
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBorder)
			.BorderImage_Lambda([this] { return HasCard() ? static_cast<const FSlateBrush*>(&PanelBrush()) : FStyleDefaults::GetNoBrush(); })
			.Padding(FMargin(36.0f))
			.Visibility_Lambda([this]
			{
				const ESnakeRunState State = GetRunState();
				return IsSettingsOpen() || State == ESnakeRunState::Playing || State == ESnakeRunState::Dying
					? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible;
			})
			[
				SNew(SVerticalBox).Visibility(EVisibility::SelfHitTestInvisible)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 12)
				[
					SAssignNew(Headline, STextBlock)
					.Text(this, &SSnakeScreens::GetHeadline)
					.Font_Lambda([this] { return GetRunState() == ESnakeRunState::Title ? Font(112.0f, true, 7) : Font(64.0f, true, HasCard() ? 0 : 5); })
					.ColorAndOpacity_Lambda([this]() -> FSlateColor
					{
						const FSnakeRun* Run = GetRun();
						if (GetRunState() == ESnakeRunState::Title) { return Gold; }
						if (GetRunState() == ESnakeRunState::GameOver && Run && Run->WasLastRunPerfect()) { return Accent; }
						return HasCard() ? Text : FLinearColor::White;
					})
					.Justification(ETextJustify::Center)
					.Visibility(EVisibility::HitTestInvisible)
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 12)
				[
					SAssignNew(NewBestLabel, STextBlock).Text(FText::FromString(TEXT("NEW BEST!")))
					.Font(Font(40.0f, true, 4)).ColorAndOpacity(Gold).Justification(ETextJustify::Center)
					.Visibility_Lambda([this]
					{
						const FSnakeRun* Run = GetRun();
						return Run && GetRunState() == ESnakeRunState::GameOver && Run->WasLastRunNewBest()
							? EVisibility::HitTestInvisible : EVisibility::Collapsed;
					})
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 12)
				[
					SNew(STextBlock).Text(this, &SSnakeScreens::GetDetails)
					.Font_Lambda([this] { return Font(28.0f, false, HasCard() ? 0 : 3); })
					.ColorAndOpacity_Lambda([this]() -> FSlateColor { return HasCard() ? Text : FLinearColor::White; })
					.Justification(ETextJustify::Center).Visibility(EVisibility::HitTestInvisible)
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(SBox).Visibility_Lambda([this]
					{
						const FSnakeRun* Run = GetRun();
						return Run && Run->CanOpenSettings() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
					})
					[
						MakeButton(FText::FromString(TEXT("Settings (O)")), 220.0f, FOnClicked::CreateSP(this, &SSnakeScreens::OpenSettings))
					]
				]
			]
		]
		+ SOverlay::Slot()
		[
			SNew(SBorder).Padding(0).BorderImage(FStyleDefaults::GetNoBrush())
			.Visibility_Lambda([this] { return IsSettingsOpen() ? EVisibility::Visible : EVisibility::Collapsed; })
			.OnMouseButtonDown_Lambda([](const FGeometry&, const FPointerEvent&) { return FReply::Handled(); })
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			BuildSettings()
		]
	];
	Headline->SetRenderTransformPivot(FVector2D(0.5, 0.5));
	NewBestLabel->SetRenderTransformPivot(FVector2D(0.5, 0.5));
}

TSharedRef<SWidget> SSnakeScreens::BuildSettings()
{
	return SNew(SBorder).BorderImage(&PanelBrush()).Padding(FMargin(36))
		.Visibility_Lambda([this] { return IsSettingsOpen() ? EVisibility::Visible : EVisibility::Collapsed; })
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 18)
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("Settings"))).Font(Font(44.0f, true)).ColorAndOpacity(Text)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 18)
		[
			BuildVolumeRow(FText::FromString(TEXT("Music")), ESnakeSetting::MusicVolume)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 18)
		[
			BuildVolumeRow(FText::FromString(TEXT("Sound effects")), ESnakeSetting::SfxVolume)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 18)
		[
			SNew(SCheckBox).IsFocusable(false)
			.IsChecked_Lambda([this]
			{
				const ASnakeGameMode* Mode = GameMode.Get();
				return Mode && Mode->GetSaveData().bScreenShake ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
			})
			.OnCheckStateChanged_Lambda([this](ECheckBoxState State)
			{
				if (ASnakeGameMode* Mode = GameMode.Get()) { Mode->SetScreenShake(State == ECheckBoxState::Checked); }
			})
			[
				SNew(STextBlock).Text(FText::FromString(TEXT("Screen shake"))).Font(Font(26.0f)).ColorAndOpacity(Text)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[
			MakeButton(FText::FromString(TEXT("Back")), 220.0f, FOnClicked::CreateSP(this, &SSnakeScreens::CloseSettings))
		]
	];
}

TSharedRef<SWidget> SSnakeScreens::BuildVolumeRow(const FText& Label, ESnakeSetting Setting)
{
	const bool bMusic = Setting == ESnakeSetting::MusicVolume;
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 16, 0)
		[
			SNew(SBox).MinDesiredWidth(190.0f)
			[
				SNew(STextBlock).Text(Label).Font(Font(26.0f)).ColorAndOpacity(Text)
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).MinDesiredWidth(280.0f).MinDesiredHeight(32.0f)
			[
				SNew(SSlider).StepSize(USnakeSaveGame::VolumeStep).MouseUsesStep(true).IsFocusable(false)
				.SliderBarColor(Outline).SliderHandleColor(Accent)
				.Value_Lambda([this, bMusic]
				{
					const ASnakeGameMode* Mode = GameMode.Get();
					return Mode ? (bMusic ? Mode->GetSaveData().MusicVolume : Mode->GetSaveData().SfxVolume) : 0.8f;
				})
				.OnValueChanged_Lambda([this, bMusic](float Value)
				{
					if (ASnakeGameMode* Mode = GameMode.Get())
					{
						if (bMusic) { Mode->SetMusicVolume(Value); }
						else { Mode->SetSfxVolume(Value); }
					}
				})
			]
		];
}

void SSnakeScreens::Tick(const FGeometry& Geometry, double CurrentTime, float DeltaSeconds)
{
	AnimationTime += DeltaSeconds;
	const bool bTitle = GetRunState() == ESnakeRunState::Title;
	const float Angle = bTitle ? static_cast<float>(FMath::Sin(AnimationTime * 2.0) * 0.035) : 0.0f;
	const float TitleScale = bTitle ? static_cast<float>(1.0 + 0.03 * FMath::Sin(AnimationTime * 2.6)) : 1.0f;
	const float BestScale = static_cast<float>(1.0 + 0.04 * (FMath::Sin(AnimationTime * 6.0) + 1.0));
	Headline->SetRenderTransform(TOptional<FSlateRenderTransform>(FSlateRenderTransform(Concatenate(FScale2D(TitleScale), FQuat2D(Angle)))));
	NewBestLabel->SetRenderTransform(TOptional<FSlateRenderTransform>(FSlateRenderTransform(FScale2D(BestScale))));
}

const FSnakeRun* SSnakeScreens::GetRun() const
{
	const ASnakeGameMode* Mode = GameMode.Get();
	return Mode ? &Mode->GetRun() : nullptr;
}

ESnakeRunState SSnakeScreens::GetRunState() const
{
	const FSnakeRun* Run = GetRun();
	return Run ? Run->GetState() : ESnakeRunState::Title;
}

bool SSnakeScreens::HasCard() const
{
	const ESnakeRunState State = GetRunState();
	return State == ESnakeRunState::Paused || State == ESnakeRunState::GameOver;
}

bool SSnakeScreens::IsSettingsOpen() const
{
	const FSnakeRun* Run = GetRun();
	return Run && Run->IsSettingsOpen();
}

FText SSnakeScreens::GetScoreText() const
{
	const FSnakeRun* Run = GetRun();
	return FText::FromString(FString::Printf(TEXT("Score: %d"), Run ? Run->GetModel().GetState().Score : 0));
}

FText SSnakeScreens::GetBestText() const
{
	const FSnakeRun* Run = GetRun();
	return FText::FromString(FString::Printf(TEXT("Best: %d"), Run ? Run->GetBestScore() : 0));
}

FText SSnakeScreens::GetHeadline() const
{
	const FSnakeRun* Run = GetRun();
	switch (GetRunState())
	{
	case ESnakeRunState::Title: return FText::FromString(TEXT("SNAKE"));
	case ESnakeRunState::Ready: return FText::FromString(TEXT("Ready?"));
	case ESnakeRunState::Paused: return FText::FromString(TEXT("Paused"));
	case ESnakeRunState::GameOver: return FText::FromString(Run && Run->WasLastRunPerfect() ? TEXT("PERFECT!") : TEXT("Game Over"));
	default: return FText::GetEmpty();
	}
}

FText SSnakeScreens::GetDetails() const
{
	const FSnakeRun* Run = GetRun();
	switch (GetRunState())
	{
	case ESnakeRunState::Title: return FText::FromString(TEXT("Press any key or tap to play\nArrows / WASD or swipe to move  \u00b7  Esc / P to pause"));
	case ESnakeRunState::Ready: return FText::FromString(TEXT("Press a direction or swipe to go!"));
	case ESnakeRunState::Paused: return FText::FromString(TEXT("Press Esc / P or tap to resume"));
	case ESnakeRunState::GameOver:
		return FText::FromString(FString::Printf(TEXT("Score: %d   \u00b7   Best: %d\n\nPress any key or tap to retry"),
			Run ? Run->GetModel().GetState().Score : 0, Run ? Run->GetBestScore() : 0));
	default: return FText::GetEmpty();
	}
}

FReply SSnakeScreens::TogglePause()
{
	if (ASnakeGameMode* Mode = GameMode.Get()) { Mode->GetRun().TogglePause(); }
	return FReply::Handled();
}

FReply SSnakeScreens::OpenSettings()
{
	if (ASnakeGameMode* Mode = GameMode.Get()) { Mode->GetRun().OpenSettings(); }
	return FReply::Handled();
}

FReply SSnakeScreens::CloseSettings()
{
	if (ASnakeGameMode* Mode = GameMode.Get()) { Mode->GetRun().CloseSettings(); }
	return FReply::Handled();
}
