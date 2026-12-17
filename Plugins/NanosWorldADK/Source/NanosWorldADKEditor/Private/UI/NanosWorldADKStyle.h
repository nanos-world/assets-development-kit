#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateStyle.h"

// The plugin's own brushes (logo, toolbar backplate), loaded from its Resources folder
class FNanosWorldADKStyle
{
public:
	static void Initialize();
	static void Shutdown();
	static const ISlateStyle& Get();

	static constexpr const TCHAR* LogoBrush = TEXT("NanosWorld.Logo");
	static constexpr const TCHAR* IconBrush = TEXT("NanosWorld.Icon");
	static constexpr const TCHAR* ToolbarBackplateBrush = TEXT("NanosWorld.ToolbarBackplate");
	static constexpr const TCHAR* ToolbarButtonStyle = TEXT("NanosWorld.ToolbarButton");
	static constexpr const TCHAR* StatusDotBrush = TEXT("NanosWorld.StatusDot");

private:
	static TSharedPtr<FSlateStyleSet> StyleSet;
};
