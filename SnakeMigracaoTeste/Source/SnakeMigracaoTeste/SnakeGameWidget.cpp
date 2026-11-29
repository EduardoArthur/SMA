#include "SnakeGameWidget.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Input/Events.h"
#include "SnakeBoardWidget.h"
#include "SnakePlayerController.h"
#include "SnakeSaveGame.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	using namespace SnakePresentation;

	FSlateFontInfo Font(int32 Size, int32 OutlineSize = 0, bool bBold = true)
	{
		FSlateFontInfo Result = FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", FMath::RoundToInt(Size * 0.75f));
		Result.OutlineSettings.OutlineSize = OutlineSize;
		Result.OutlineSettings.OutlineColor = Outline;
		return Result;
	}

	const FSlateRoundedBoxBrush* PanelBrush()
	{
		static const FSlateRoundedBoxBrush Brush(Cream, 24.0f, Outline, 4.0f);
		return &Brush;
	}

	const FButtonStyle* ButtonStyle()
	{
		static const FButtonStyle Style = []
		{
			const FLinearColor Hover(FColor(255, 129, 124));
			const FLinearColor Pressed(FColor(233, 89, 88));
			FButtonStyle Result;
			Result.SetNormal(FSlateRoundedBoxBrush(Coral, 18.0f, Outline, 3.0f));
			Result.SetHovered(FSlateRoundedBoxBrush(Hover, 18.0f, Outline, 3.0f));
			Result.SetPressed(FSlateRoundedBoxBrush(Pressed, 18.0f, Outline, 3.0f));
			return Result;
		}();
		return &Style;
	}

	TSharedRef<SWidget> Button(const FText& Label, const FOnClicked& OnClicked, float Width = 220.0f)
	{
		return SNew(SBox).MinDesiredWidth(Width).MinDesiredHeight(52.0f)
		[
			SNew(SButton).ButtonStyle(ButtonStyle()).IsFocusable(false).ContentPadding(FMargin(14, 8))
			.HAlign(HAlign_Center).VAlign(VAlign_Center).OnClicked(OnClicked)
			[
				SNew(STextBlock).Text(Label).Font(Font(26, 3)).ColorAndOpacity(FLinearColor::White)
			]
		];
	}
}

void SSnakeGameWidget::Construct(const FArguments& Args)
{
	using namespace SnakePresentation;
	Owner = Args._Owner;
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SSnakeBoardWidget).Owner(Owner)
		]
		+ SOverlay::Slot()
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.45f)).Padding(0)
			.Visibility_Lambda([this]
			{
				const FSnakeRunController* Run = GetRun();
				const bool bDim = Run && (Run->IsSettingsOpen() || Run->GetState() == ESnakeRunState::Title
					|| Run->GetState() == ESnakeRunState::Paused || Run->GetState() == ESnakeRunState::GameOver);
				return bDim ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
		]
		+ SOverlay::Slot()
		[
			SNew(SDPIScaler).Visibility(EVisibility::SelfHitTestInvisible)
			.DPIScale_Lambda([this]
			{
				const FVector2D Size = GetCachedGeometry().GetLocalSize();
				return Size.X > 0.0 && Size.Y > 0.0 ? CanvasScale(Size) : 1.0f;
			})
			[
				SNew(SOverlay)
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(24, 14, 0, 0)
				[
					SNew(STextBlock).Visibility(EVisibility::HitTestInvisible).Font(Font(36, 4)).ColorAndOpacity(FLinearColor::White)
					.Text_Lambda([this]
					{
						const FSnakeRunController* Run = GetRun();
						return FText::FromString(FString::Printf(TEXT("Score: %d"), Run ? Run->GetModel().GetScore() : 0));
					})
				]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0, 14, 24, 0)
				[
					SNew(STextBlock).Visibility(EVisibility::HitTestInvisible).Font(Font(36, 4)).ColorAndOpacity(FLinearColor::White)
					.Text_Lambda([this]
					{
						const FSnakeRunController* Run = GetRun();
						return FText::FromString(FString::Printf(TEXT("Best: %d"), Run ? Run->GetBestScore() : 0));
					})
				]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 12, 0, 0)
				[
					SNew(SBox).Visibility_Lambda([this] { return ShowState(ESnakeRunState::Playing); })
					[
						Button(FText::FromString(TEXT("II")), FOnClicked::CreateSP(this, &SSnakeGameWidget::Pause), 64.0f)
					]
				]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					MakeScreens()
				]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					MakeSettings()
				]
			]
		]
	];
}

TSharedRef<SWidget> SSnakeGameWidget::MakeScreens()
{
	using namespace SnakePresentation;
	return SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SVerticalBox).Visibility_Lambda([this] { return ShowState(ESnakeRunState::Title); })
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 12)
			[
				SAssignNew(TitleText, STextBlock).Font(Font(112, 8)).ColorAndOpacity(Gold)
				.Text(FText::FromString(TEXT("SNAKE"))).RenderTransformPivot(FVector2D(0.5, 0.5))
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 17)
			[
				SNew(STextBlock).Justification(ETextJustify::Center).Font(Font(28, 4, false)).ColorAndOpacity(FLinearColor::White)
				.Text(FText::FromString(TEXT("Press any key or click to play\nArrows / WASD to move  ·  Esc / P to pause")))
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				Button(FText::FromString(TEXT("Settings (O)")), FOnClicked::CreateSP(this, &SSnakeGameWidget::OpenSettings))
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SVerticalBox).Visibility_Lambda([this] { return ShowState(ESnakeRunState::Ready); })
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 12)
			[
				SNew(STextBlock).Font(Font(64, 6)).ColorAndOpacity(FLinearColor::White).Text(FText::FromString(TEXT("Ready?")))
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(STextBlock).Font(Font(28, 4, false)).ColorAndOpacity(FLinearColor::White)
				.Text(FText::FromString(TEXT("Press a direction to go!")))
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBorder).BorderImage(PanelBrush()).Padding(36)
			.Visibility_Lambda([this] { return ShowState(ESnakeRunState::Paused); })
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 12)
				[
					SNew(STextBlock).Font(Font(64)).ColorAndOpacity(TextBrown).Text(FText::FromString(TEXT("Paused")))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 18)
				[
					SNew(STextBlock).Font(Font(28, 0, false)).ColorAndOpacity(TextBrown)
					.Text(FText::FromString(TEXT("Press Esc / P or click to resume")))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					Button(FText::FromString(TEXT("Settings (O)")), FOnClicked::CreateSP(this, &SSnakeGameWidget::OpenSettings))
				]
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBorder).BorderImage(PanelBrush()).Padding(36)
			.Visibility_Lambda([this] { return ShowState(ESnakeRunState::GameOver); })
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 12)
				[
					SNew(STextBlock).Font(Font(64)).ColorAndOpacity_Lambda([this]
					{
						return FSlateColor(GetRun() && GetRun()->WasPerfect() ? Coral : TextBrown);
					})
					.Text_Lambda([this] { return FText::FromString(GetRun() && GetRun()->WasPerfect() ? TEXT("PERFECT!") : TEXT("Game Over")); })
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 12)
				[
					SAssignNew(NewBestText, STextBlock).Font(Font(40, 4)).ColorAndOpacity(Gold)
					.Text(FText::FromString(TEXT("NEW BEST!"))).RenderTransformPivot(FVector2D(0.5, 0.5))
					.Visibility_Lambda([this] { return GetRun() && GetRun()->WasNewBest() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(STextBlock).Font(Font(28, 0, false)).ColorAndOpacity(TextBrown).Justification(ETextJustify::Center)
					.Text_Lambda([this]
					{
						const FSnakeRunController* Run = GetRun();
						return FText::FromString(FString::Printf(TEXT("Score: %d   ·   Best: %d\n\nPress any key or click to retry"),
							Run ? Run->GetModel().GetScore() : 0, Run ? Run->GetBestScore() : 0));
					})
				]
			]
		];
}

TSharedRef<SWidget> SSnakeGameWidget::MakeSettings()
{
	using namespace SnakePresentation;
	return SNew(SBorder).Padding(36).BorderImage(PanelBrush())
		.Visibility_Lambda([this] { return IsModal() ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 18)
			[
				SNew(STextBlock).Font(Font(44)).ColorAndOpacity(TextBrown).Text(FText::FromString(TEXT("Settings")))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 18)
			[
				MakeSliderRow(FText::FromString(TEXT("Music")), true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 18)
			[
				MakeSliderRow(FText::FromString(TEXT("Sound effects")), false)
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 0, 0, 18)
			[
				SNew(SCheckBox).IsFocusable(false).Padding(FMargin(8, 0))
				.IsChecked_Lambda([this]
				{
					const ASnakePlayerController* Player = Owner.Get();
					return Player && Player->GetSaveData()->IsScreenShakeEnabled() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
				})
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State)
				{
					if (ASnakePlayerController* Player = Owner.Get())
					{
						Player->GetSaveData()->SetScreenShakeEnabled(State == ECheckBoxState::Checked);
					}
				})
				[
					SNew(STextBlock).Font(Font(26, 0, false)).ColorAndOpacity(TextBrown).Text(FText::FromString(TEXT("Screen shake")))
				]
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				Button(FText::FromString(TEXT("Back")), FOnClicked::CreateSP(this, &SSnakeGameWidget::CloseSettings))
			]
		];
}

TSharedRef<SWidget> SSnakeGameWidget::MakeSliderRow(const FText& Label, bool bIsMusic)
{
	using namespace SnakePresentation;
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 16, 0)
		[
			SNew(SBox).MinDesiredWidth(190)
			[
				SNew(STextBlock).Font(Font(26, 0, false)).ColorAndOpacity(TextBrown).Text(Label)
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(280).HeightOverride(32)
			[
				SNew(SSlider).StepSize(0.05f).MouseUsesStep(true).IsFocusable(false)
				.SliderBarColor(Outline).SliderHandleColor(Coral)
				.Value_Lambda([this, bIsMusic]
				{
					if (const ASnakePlayerController* Player = Owner.Get())
					{
						const USnakeSaveGame* Save = Player->GetSaveData();
						return bIsMusic ? Save->GetMusicVolume() : Save->GetSfxVolume();
					}
					return 0.8f;
				})
				.OnValueChanged_Lambda([this, bIsMusic](float Volume)
				{
					if (ASnakePlayerController* Player = Owner.Get())
					{
						if (bIsMusic)
						{
							Player->SetMusicVolume(Volume);
						}
						else
						{
							Player->SetSfxVolume(Volume);
						}
					}
				})
			]
		];
}

FSnakeRunController* SSnakeGameWidget::GetRun() const
{
	ASnakePlayerController* Player = Owner.Get();
	return Player ? &Player->GetRunController() : nullptr;
}

EVisibility SSnakeGameWidget::ShowState(ESnakeRunState State) const
{
	const FSnakeRunController* Run = GetRun();
	return Run && !Run->IsSettingsOpen() && Run->GetState() == State ? EVisibility::Visible : EVisibility::Collapsed;
}

bool SSnakeGameWidget::IsModal() const
{
	const FSnakeRunController* Run = GetRun();
	return Run && Run->IsSettingsOpen();
}

FReply SSnakeGameWidget::OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (FSnakeRunController* Run = GetRun())
	{
		if (!Event.IsRepeat() && Run->HandleKeyPressed(Event.GetKey()))
		{
			return FReply::Handled();
		}
	}
	return IsModal() ? FReply::Handled() : FReply::Unhandled();
}

FReply SSnakeGameWidget::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (IsModal())
	{
		return FReply::Handled();
	}
	if (FSnakeRunController* Run = GetRun(); Run && Event.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		Run->Tap();
		return FReply::Handled().SetUserFocus(AsShared());
	}
	return FReply::Unhandled();
}

FReply SSnakeGameWidget::OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
	return IsModal() ? FReply::Handled() : FReply::Unhandled();
}

FReply SSnakeGameWidget::OnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event)
{
	return IsModal() ? FReply::Handled() : FReply::Unhandled();
}

void SSnakeGameWidget::Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime)
{
	if (ShowState(ESnakeRunState::Title) == EVisibility::Visible)
	{
		TitleText->SetRenderTransform(FSlateRenderTransform(FVector2f(0.0f, 3.0f * FMath::Sin(CurrentTime * 2.4))));
	}
	if (const FSnakeRunController* Run = GetRun(); Run && Run->WasNewBest() && Run->GetState() == ESnakeRunState::GameOver)
	{
		NewBestText->SetRenderTransform(FSlateRenderTransform(FScale2D(1.0f + 0.04f * (1.0f + FMath::Sin(CurrentTime * 6.0)))));
	}
}

FReply SSnakeGameWidget::OpenSettings()
{
	if (FSnakeRunController* Run = GetRun())
	{
		Run->OpenSettings();
	}
	return FReply::Handled().SetUserFocus(AsShared());
}

FReply SSnakeGameWidget::CloseSettings()
{
	if (FSnakeRunController* Run = GetRun())
	{
		Run->CloseSettings();
	}
	return FReply::Handled().SetUserFocus(AsShared());
}

FReply SSnakeGameWidget::Pause()
{
	if (FSnakeRunController* Run = GetRun())
	{
		Run->TogglePause();
	}
	return FReply::Handled().SetUserFocus(AsShared());
}
