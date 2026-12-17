#pragma once

#include "Templates/SharedPointer.h"

class FName;
class FNanosPlaySession;
class SWidget;

// The nanos world group in the Level Editor toolbar
namespace NanosWorldToolbar
{
	// Creates the widget for the given play session and options menu
	TSharedRef<SWidget> MakeToolbarWidget(FNanosPlaySession& PlaySession, FName OptionsMenuName);
}
