#pragma once

#include "CoreMinimal.h"

struct FNanosAssetPack;
struct FNanosPackAsset;

// What a Level places for its Map Package
struct NANOSWORLDADKEDITOR_API FNanosLevelContent
{
	struct FProp
	{
		FTransform Transform;

		// e.g. /Game/MyMapAssets/Meshes/SM_Chair
		FString StaticMeshPackageName;

		// Overridden materials' package names by slot, empty for a slot that keeps the mesh's own
		TArray<FString> MaterialPackageNames;
	};

	struct FMarker
	{
		FTransform Transform;
		FString Name;
		TArray<FString> Tags;
	};

	// From the Level's PlayerStarts
	TArray<FTransform> SpawnPoints;

	// From its nanos world Props
	TArray<FProp> Props;

	// From its nanos world Markers
	TArray<FMarker> Markers;
};

// The files generated for a Map Package, written into its folder on install
struct NANOSWORLDADKEDITOR_API FNanosMapPackageFiles
{
	// Contents by path relative to the Map Package's folder, e.g. Server/MapData.lua
	TMap<FString, FString> Files;

	// Problems found while generating (no spawn points, Props skipped), logged on install
	TArray<FString> Warnings;
};

// A map Package generated for a Level of an Asset Pack: points the server to the Level (map_asset) with its spawn points and custom data
struct NANOSWORLDADKEDITOR_API FNanosMapPackage
{
	// Package name of the Level, e.g. /Game/MyMapAssets/Maps/MedievalVillage
	FString LevelPackageName;

	// Package name used by the server and the Store, e.g. medieval-village
	FString Name;

	FString Title;
	TArray<FString> CompatibleGameModes;
	bool bEnableWaterBuoyancy = false;
	TMap<FString, FString> CustomData;

	// The Map Packages listed in the Asset Pack Info, one per entry whose Level is in the Asset Pack
	static TArray<FNanosMapPackage> GetForPack(const FNanosAssetPack& Pack);

	// The given packs' Map Package names that are empty, or would overwrite another Map Package of the project in Server/Packages/<name>, one error each
	static TArray<FString> ValidateNames(const TArray<FNanosAssetPack>& Packs);

	// Adds a Level to the Asset Pack Info's Map Packages with its default name and title, unless it's already there; false when already there or the save failed
	static bool AddEntry(const FNanosAssetPack& Pack, const FString& LevelPackageName, bool bSave);

	// The Level's PlayerStarts, nanos world Props and Markers, from its persistent level and, for World Partition, from the saved actor descriptors (no cell is loaded)
	FNanosLevelContent FindLevelContent() const;

	// Package.toml of the Map Package, LevelKey being the Level's key in the Asset Pack's Assets.toml, with the Asset Pack Info's custom data and the extensions'
	FString BuildPackageToml(const FNanosAssetPack& Pack, const FString& LevelKey, const TArray<FTransform>& SpawnPoints, const TMap<FString, FString>& AllCustomData) const;

	// Asset references scripts can spawn, by package name: the Asset Pack's own assets, its local requirements' and nanos world's, e.g. /Game/MyMapAssets/Meshes/SM_Chair -> my-map-assets::SM_Chair
	static TMap<FString, FString> GetAssetReferences(const FNanosAssetPack& Pack, const TArray<FNanosPackAsset>& Assets);

	// Server/MapData.lua, spawning the Level's Props, running the extensions' Lua and exporting its Markers; Props whose mesh the game won't have are skipped and reported in OutWarnings
	FString BuildMapDataLua(const FNanosLevelContent& Content, const TMap<FString, FString>& AssetReferences, const TArray<FString>& ExtensionLua, TArray<FString>& OutWarnings) const;

	// Reads the Level and generates every file of the Map Package (with what extensions add through FNanosWorldADK::OnGenerateMapPackage), without writing anything
	FNanosMapPackageFiles Generate(const FNanosAssetPack& Pack, const FString& LevelKey, const TMap<FString, FString>& AssetReferences) const;
};
