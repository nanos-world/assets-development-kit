#pragma once

#include "CoreMinimal.h"

enum class ENanosWorldSteamApp : uint8;

// Finds the installed nanos world through Steam
namespace NanosGameLocator
{
	// The app as the server's --steam_app and the game's -steam_app expect it: game or playtest
	const TCHAR* GetSteamAppName(ENanosWorldSteamApp SteamApp);

	// Returns the game folder (the one with NanosWorld.exe and Server/), or an empty string if not found
	FString FindGameFolder(ENanosWorldSteamApp SteamApp);
}
