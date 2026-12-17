#include "UI/NanosWorldToolbar.h"
#include "Play/NanosPlaySession.h"
#include "UI/NanosWorldADKStyle.h"
#include "UI/SNanosNewAssetPackWizard.h"
#include "Input/Reply.h"
#include "Styling/AppStyle.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "Styling/StyleColors.h"
#include "Styling/ToolBarStyle.h"
#include "ToolMenus.h"
#include "UObject/NameTypes.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Images/SThrobber.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"

#define LOCTEXT_NAMESPACE "NanosWorldADKEditor"

// The nanos world group in the Level Editor toolbar
namespace NanosWorldToolbar
{
	// Yellow while cooking or starting, green when running, red when the server logged errors
	static FSlateColor GetStatusColor(const FNanosPlaySession& PlaySession)
	{
		switch (PlaySession.GetState())
		{
		case ENanosPlayState::Running:
			return PlaySession.GetServerErrorCount() > 0 ? FStyleColors::Error : FStyleColors::Success;

		case ENanosPlayState::Idle:
			return FStyleColors::Foreground;

		default:
			return FStyleColors::Warning;
		}
	}

	// Describes the current play state and reports server errors
	static FText GetStatusText(const FNanosPlaySession& PlaySession)
	{
		const int32 ErrorCount = PlaySession.GetServerErrorCount();

		switch (PlaySession.GetState())
		{
		case ENanosPlayState::Cooking:
			return LOCTEXT("StatusCooking", "Cooking");

		case ENanosPlayState::Starting:
			return LOCTEXT("StatusStarting", "Starting the server");

		case ENanosPlayState::Running:
			return ErrorCount > 0
				? FText::Format(LOCTEXT("StatusErrors", "Running, the server logged {0} {0}|plural(one=error,other=errors) (see the Output Log)"), ErrorCount)
				: LOCTEXT("StatusRunning", "Running");

		default:
			return FText::GetEmpty();
		}
	}

	// What Play does now: start, or reload the running server
	static FText GetPlayTooltip(const FNanosPlaySession& PlaySession)
	{
		switch (PlaySession.GetState())
		{
		case ENanosPlayState::Cooking:
			return LOCTEXT("PlayCookingTooltip", "Cooking the Asset Pack...");

		case ENanosPlayState::Starting:
			return LOCTEXT("PlayStartingTooltip", "Starting the nanos world server...");

		case ENanosPlayState::Running:
			return LOCTEXT("PlayReloadTooltip", "Reload: cooks the open Level's Asset Pack again and reloads the running server, the game reconnects");

		default:
			return LOCTEXT("PlayTooltip", "Play in nanos world: cooks the open Level's Asset Pack, then starts a local server and the game");
		}
	}

	// What Stop stops now
	static FText GetStopTooltip(const FNanosPlaySession& PlaySession)
	{
		return PlaySession.GetState() == ENanosPlayState::Cooking
			? LOCTEXT("StopCookingTooltip", "Cancel cooking")
			: LOCTEXT("StopServerTooltip", "Stop the server and the game");
	}

	// Half the space between toolbar items (separators, icons, ellipsis) and around the backplate's edges, each side of a gap giving half
	static constexpr float ToolbarHalfGap = 3.0f;

	// Full-height line between the logo, the buttons and the dropdown, in the color Unreal's toolbars use for theirs
	static TSharedRef<SWidget> MakeToolbarSeparator()
	{
		return SNew(SBox)
			.Padding(FMargin(ToolbarHalfGap, 0.0f))
			[
				SNew(SSeparator)
				.Orientation(Orient_Vertical)
				.Thickness(1.0f)
				.SeparatorImage(FAppStyle::Get().GetBrush(TEXT("Brushes.Recessed")))
			];
	}

	// The "nanos world" logo, Play, New Asset Pack and the options dropdown on a slightly blue backplate
	TSharedRef<SWidget> MakeToolbarWidget(FNanosPlaySession& PlaySession, FName OptionsMenuName)
	{
		const ISlateStyle& AppStyle = FAppStyle::Get();
		const FButtonStyle* ButtonStyle = &FNanosWorldADKStyle::Get().GetWidgetStyle<FButtonStyle>(FNanosWorldADKStyle::ToolbarButtonStyle);

		// Same vertical ellipsis as Unreal's Play options
		const FSlateBrush* EllipsisBrush = &AppStyle.GetWidgetStyle<FToolBarStyle>(TEXT("Toolbar.BackplateRightCombo")).ComboButtonStyle.DownArrowImage;

		// Unreal's Play toolbar: 20px icons, 8px apart (its buttons pad 2px left and 6px right)
		const FVector2D IconSize(20.0f, 20.0f);

		const FMargin ButtonPadding(ToolbarHalfGap, 2.0f);

		// Space after Unreal's Play group, like the gap between Unreal's own toolbar groups
		return SNew(SBox)
			.Padding(FMargin(8.0f, 0.0f, 0.0f, 0.0f))
			[
			SNew(SBorder)
			.BorderImage(FNanosWorldADKStyle::Get().GetBrush(FNanosWorldADKStyle::ToolbarBackplateBrush))
			.Padding(FMargin(ToolbarHalfGap, 0.0f))
			.VAlign(VAlign_Fill)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(7.0f, 0.0f)
				[
					SNew(SImage).Image(FNanosWorldADKStyle::Get().GetBrush(FNanosWorldADKStyle::LogoBrush))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 7.0f, 0.0f)
				[
					SNew(SImage)
					.Image(FNanosWorldADKStyle::Get().GetBrush(FNanosWorldADKStyle::StatusDotBrush))
					.Visibility_Lambda([&PlaySession]() { return PlaySession.GetState() == ENanosPlayState::Idle ? EVisibility::Collapsed : EVisibility::Visible; })
					.ColorAndOpacity_Lambda([&PlaySession]() { return GetStatusColor(PlaySession); })
					.ToolTipText_Lambda([&PlaySession]() { return GetStatusText(PlaySession); })
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill)
				[
					MakeToolbarSeparator()
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SButton)
					.ButtonStyle(ButtonStyle)
					.ContentPadding(ButtonPadding)
					.ToolTipText_Lambda([&PlaySession]() { return GetPlayTooltip(PlaySession); })
					.IsEnabled_Lambda([&PlaySession]() { return PlaySession.CanStart(); })
					.OnClicked_Lambda([&PlaySession]() { PlaySession.PlayOpenLevel(); return FReply::Handled(); })
					[
						// Play, Reload while the server runs, and a small spinning throbber while cooking or starting
						SNew(SWidgetSwitcher)
						.WidgetIndex_Lambda([&PlaySession]() { return !PlaySession.CanStart() ? 2 : PlaySession.GetState() == ENanosPlayState::Running ? 1 : 0; })
						+ SWidgetSwitcher::Slot()
						[
							SNew(SImage).Image(AppStyle.GetBrush(TEXT("PlayWorld.PlayInViewport"))).DesiredSizeOverride(IconSize).ColorAndOpacity(FSlateColor::UseForeground())
							]
							+ SWidgetSwitcher::Slot()
							[
								// The refresh icon fills its whole box, unlike Play and Stop, so it is drawn smaller to match them
								SNew(SBox)
								.WidthOverride(IconSize.X)
								.HeightOverride(IconSize.Y)
								.HAlign(HAlign_Center)
								.VAlign(VAlign_Center)
								[
									SNew(SImage).Image(AppStyle.GetBrush(TEXT("Icons.Refresh"))).DesiredSizeOverride(FVector2D(15.0f, 15.0f)).ColorAndOpacity(FSlateColor::UseForeground())
								]
						]
						+ SWidgetSwitcher::Slot()
						[
							SNew(SBox)
							.WidthOverride(IconSize.X)
							.HeightOverride(IconSize.Y)
							.HAlign(HAlign_Center)
							.VAlign(VAlign_Center)
							[
								SNew(SCircularThrobber).PieceImage(AppStyle.GetBrush(TEXT("Throbber.CircleChunk.Small"))).Radius(7.0f).NumPieces(8).Period(0.8f)
							]
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SButton)
					.ButtonStyle(ButtonStyle)
					.ContentPadding(ButtonPadding)
					.ToolTipText_Lambda([&PlaySession]() { return GetStopTooltip(PlaySession); })
					.Visibility_Lambda([&PlaySession]() { return PlaySession.GetState() == ENanosPlayState::Idle ? EVisibility::Collapsed : EVisibility::Visible; })
					.OnClicked_Lambda([&PlaySession]() { PlaySession.Stop(); return FReply::Handled(); })
					[
						SNew(SImage).Image(AppStyle.GetBrush(TEXT("PlayWorld.StopPlaySession"))).DesiredSizeOverride(IconSize).ColorAndOpacity(FSlateColor::UseForeground())
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SButton)
					.ButtonStyle(ButtonStyle)
					.ContentPadding(ButtonPadding)
					.ToolTipText(LOCTEXT("NewAssetPackTooltip", "Creates a new nanos world Asset Pack"))
					.OnClicked_Lambda([]() { SNanosNewAssetPackWizard::Open(); return FReply::Handled(); })
					[
						SNew(SImage).Image(AppStyle.GetBrush(TEXT("Icons.Plus"))).DesiredSizeOverride(IconSize).ColorAndOpacity(FSlateColor::UseForeground())
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill)
				[
					MakeToolbarSeparator()
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SComboButton)
					.ButtonStyle(ButtonStyle)
					.HasDownArrow(false)
					.ContentPadding(ButtonPadding)
					.ToolTipText(LOCTEXT("OptionsTooltip", "nanos world Asset Packs and settings"))
					.OnGetMenuContent_Lambda([OptionsMenuName]() { return UToolMenus::Get()->GenerateWidget(OptionsMenuName, FToolMenuContext()); })
					.ButtonContent()
					[
						SNew(SImage).Image(EllipsisBrush).ColorAndOpacity(FSlateColor::UseForeground())
					]
				]
			]
			];
	}
}

#undef LOCTEXT_NAMESPACE
