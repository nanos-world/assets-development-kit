#include "UI/NanosWorldADKStyle.h"
#include "Brushes/SlateImageBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Interfaces/IPluginManager.h"
#include "Styling/AppStyle.h"
#include "Styling/SlateStyleRegistry.h"

TSharedPtr<FSlateStyleSet> FNanosWorldADKStyle::StyleSet;

// Unreal's toolbar backplate grey (#383838) with a slight blue tint
static const FLinearColor ToolbarBackplateColor = FLinearColor(FColor(0x33, 0x3A, 0x46));

void FNanosWorldADKStyle::Initialize()
{
	if (StyleSet.IsValid())
		return;

	StyleSet = MakeShared<FSlateStyleSet>(TEXT("NanosWorldADKStyle"));
	StyleSet->SetContentRoot(IPluginManager::Get().FindPlugin(TEXT("NanosWorldADK"))->GetBaseDir() / TEXT("Resources"));

	// The image is twice this size, so it stays sharp on high DPI screens
	StyleSet->Set(LogoBrush, new FSlateImageBrush(StyleSet->RootToContentDir(TEXT("NanosWorldLogo.png")), FVector2D(91.5, 15.0)));
	StyleSet->Set(IconBrush, new FSlateImageBrush(StyleSet->RootToContentDir(TEXT("NanosWorldIcon.png")), FVector2D(16.0, 16.0)));
	StyleSet->Set(ToolbarBackplateBrush, new FSlateRoundedBoxBrush(ToolbarBackplateColor, 4.0f));

	// White, tinted by the widget with the Play state's color
	StyleSet->Set(StatusDotBrush, new FSlateRoundedBoxBrush(FLinearColor::White, 4.0f, FVector2D(8.0, 8.0)));

	// Unreal's SimpleButton without its grey hover and press backgrounds, only the icon brightens
	StyleSet->Set(ToolbarButtonStyle, FButtonStyle(FAppStyle::Get().GetWidgetStyle<FButtonStyle>(TEXT("SimpleButton"))).SetHovered(FSlateNoResource()).SetPressed(FSlateNoResource()));

	FSlateStyleRegistry::RegisterSlateStyle(*StyleSet);
}

void FNanosWorldADKStyle::Shutdown()
{
	if (!StyleSet.IsValid())
		return;

	FSlateStyleRegistry::UnRegisterSlateStyle(*StyleSet);
	StyleSet.Reset();
}

const ISlateStyle& FNanosWorldADKStyle::Get()
{
	return *StyleSet;
}
