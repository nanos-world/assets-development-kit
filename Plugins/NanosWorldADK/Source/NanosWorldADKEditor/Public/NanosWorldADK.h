#pragma once

#include "CoreMinimal.h"
#include "AssetPacks/NanosAssetPack.h"
#include "MapPackages/NanosMapPackage.h"

// What extensions add to a Map Package while it's generated, checked so they can't replace each other's or the ADK's own content
struct NANOSWORLDADKEDITOR_API FNanosMapPackageExtension
{
	// Adds a [custom_data] entry to Package.toml (read by scripts through Server.GetMapConfig()), false when the key is empty or already used by the Asset Pack Info or another extension
	bool AddCustomData(const FString& Key, const FString& Value);

	// Adds Lua to Server/MapData.lua, run after the Props are spawned and before MapData is exported
	void AddMapDataLua(const FString& Lua);

	// Adds a file by path relative to the Map Package's folder (e.g. Server/Shops.lua), false when the path leaves the folder, is already used, or is one of the ADK's own (Package.toml, Server/MapData.lua, Server/Index.lua)
	bool AddFile(const FString& RelativePath, const FString& Content);

	// Logged when the Map Package is installed
	void AddWarning(const FString& Warning);

	TMap<FString, FString> CustomData;
	TArray<FString> MapDataLua;
	TMap<FString, FString> Files;
	TArray<FString> Warnings;
};

// What a Map Package is generated from
struct FNanosMapPackageContext
{
	const FNanosAssetPack& Pack;
	const FNanosMapPackage& MapPackage;

	// The Level's PlayerStarts, nanos world Props and Markers
	const FNanosLevelContent& Content;

	// What scripts can spawn, by package name: the Asset Pack's assets, its local requirements' and nanos world's, e.g. /Game/MyMapAssets/Meshes/SM_Chair -> my-map-assets::SM_Chair
	const TMap<FString, FString>& AssetReferences;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnNanosPrepareCook, const TArray<FNanosAssetPack>& /* Packs */);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnNanosGenerateMapPackage, const FNanosMapPackageContext& /* Context */, FNanosMapPackageExtension& /* Extension */);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnNanosPackInstalled, const FNanosAssetPack& /* Pack */, const FString& /* InstalledFolder */);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnNanosFinished, bool /* bSuccess */, const FText& /* Message */);

// The nanos world ADK's API for other editor plugins (e.g. Forge): add NanosWorldADK to the .uplugin's Plugins and NanosWorldADKEditor to the module's dependencies
class NANOSWORLDADKEDITOR_API FNanosWorldADK
{
public:
	// Tool menu of the nanos world toolbar button's dropdown, other plugins add their own section to it
	static inline const FName OptionsMenuName = TEXT("NanosWorld.Toolbar.Options");

	// Fired before a cook or Play saves and cooks the Asset Packs (the Asset Pack and its local requirements), so a plugin can generate or update their content first and it's cooked too
	static FOnNanosPrepareCook& OnPrepareCook();

	// Fired for each Map Package being generated, after its Level is read and before anything is written
	static FOnNanosGenerateMapPackage& OnGenerateMapPackage();

	// Fired for each Asset Pack installed in the game, with its Server/Assets/<pack-name> folder
	static FOnNanosPackInstalled& OnPackInstalled();

	// Fired when a cook, Cook & Install or Play ends, successful or not
	static FOnNanosFinished& OnFinished();

	// Whether a cook or Play can start now (none is cooking or starting the server)
	static bool CanStart();

	// Cooks the Asset Pack, installs it and plays the Level (a Level of the Asset Pack, or empty for the fallback map with the Asset Pack loaded)
	static void PlayLevel(const FNanosAssetPack& Pack, const FString& LevelPackageName);

	// Cooks the Asset Pack and installs it, without starting anything
	static void CookPack(const FNanosAssetPack& Pack);
};
