#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "NanosWorldADKSettings.generated.h"

UENUM()
enum class ENanosWorldSteamApp : uint8
{
	Game,
	Playtest
};

// Per user settings, saved in Saved/Config so they are never committed
UCLASS(config = EditorPerProjectUserSettings, meta = (DisplayName = "nanos world ADK"))
class UNanosWorldADKSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UNanosWorldADKSettings();

	virtual FName GetContainerName() const override { return TEXT("Editor"); }
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	// Which nanos world to play with, it must match the one you run in Steam
	UPROPERTY(config, EditAnywhere, Category = "Game")
	ENanosWorldSteamApp SteamApp = ENanosWorldSteamApp::Playtest;

	// Leave empty to find the game through Steam
	UPROPERTY(config, EditAnywhere, Category = "Game")
	FDirectoryPath GameFolderOverride;

	UPROPERTY(config, EditAnywhere, Category = "Server", meta = (ClampMin = 1024, ClampMax = 65534))
	int32 ServerPort = 7777;

	// Game-mode Package the test server loads, e.g. sandbox. Leave empty to load only the map
	UPROPERTY(config, EditAnywhere, Category = "Server")
	FString GameMode = TEXT("sandbox");

	// Map Package the test server loads for Asset Packs without a Level of their own (props, characters...), the Asset Pack itself is loaded with --assets
	UPROPERTY(config, EditAnywhere, Category = "Server")
	FString MapForPacksWithoutLevel = TEXT("default-blank-map");

	// Starts the game connected to the test server once it has started
	UPROPERTY(config, EditAnywhere, Category = "Server")
	bool bLaunchGame = true;

	// Installs a thumbnail of each mesh and Blueprint in the Asset Pack's Thumbnails folder, read by spawn menus (e.g. the Sandbox's); new or changed assets are rendered on install
	UPROPERTY(config, EditAnywhere, Category = "Asset Packs")
	bool bGenerateThumbnails = true;

	// Author filled in new Asset Packs, remembered from the last one created
	UPROPERTY(config, EditAnywhere, Category = "Asset Packs")
	FString DefaultAuthor;
};
