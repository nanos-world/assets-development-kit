#pragma once

#include "CoreMinimal.h"

class UNanosAssetPackInfo;

// The Assets.toml categories, in the order they're written
namespace NanosAssetCategory
{
	inline constexpr const TCHAR* Maps = TEXT("maps");
	inline constexpr const TCHAR* StaticMeshes = TEXT("static_meshes");
	inline constexpr const TCHAR* SkeletalMeshes = TEXT("skeletal_meshes");
	inline constexpr const TCHAR* Sounds = TEXT("sounds");
	inline constexpr const TCHAR* Animations = TEXT("animations");
	inline constexpr const TCHAR* Particles = TEXT("particles");
	inline constexpr const TCHAR* Materials = TEXT("materials");
	inline constexpr const TCHAR* Blueprints = TEXT("blueprints");

	// Written empty, as the server warns about a missing category
	inline constexpr const TCHAR* Others = TEXT("others");

	inline constexpr const TCHAR* All[] = { Maps, StaticMeshes, SkeletalMeshes, Sounds, Animations, Particles, Materials, Blueprints, Others };
}

// An asset an Asset Pack ships, as listed in its Assets.toml
struct NANOSWORLDADKEDITOR_API FNanosPackAsset
{
	// e.g. /Game/MyMapAssets/Maps/MyMap
	FString PackageName;

	// Key in Assets.toml, unique in the Asset Pack, so the server loads it as <pack-name>::<key>
	FString Key;

	// Path in Assets.toml, from the asset's Unreal folder, e.g. MyMapAssets/Maps/MyMap
	FString Path;

	// One of NanosAssetCategory, e.g. maps
	const TCHAR* Category = nullptr;
};

// An Asset Pack is an Asset Pack Info listing the top-level folders it ships, all Content folders (/Game/<Folder>) or all content-only project plugins (/<Plugin>), cooked and copied into Server/Assets/<pack-name>/
struct NANOSWORLDADKEDITOR_API FNanosAssetPack
{
	// Content folder with nanos world's own content: the same paths as in the game, read-only in the ADK and never in an Asset Pack
	static constexpr const TCHAR* ReferenceFolder = TEXT("NanosWorld");

	// Where new plugin packs are created, inside the project's Plugins folder
	static constexpr const TCHAR* PluginPacksFolder = TEXT("AssetPacks");

	// Content folder holding every Asset Pack Info, named after the Asset Pack and never shipped
	static constexpr const TCHAR* InfoFolder = TEXT("AssetPackInfo");

	// The ADK's own Level (floor, sky, lights, a PlayerStart and welcome texts), opened at startup and copied without its texts as an Asset Pack's starter map
	static constexpr const TCHAR* BasicMap = TEXT("/Game/NanosWorld/Maps/Basic");

	// Folder names in Content, or plugin names, from the Asset Pack Info's Unreal Folders; the first one holds the starter map
	TArray<FString> UnrealFolders;

	// Ships plugins, mounted at /<Folder>/ instead of /Game/<Folder>/
	bool bIsPluginContent = false;

	// Name used by scripts, the server and the Store, e.g. my-map-assets
	FString Name;

	FString Title;
	FString Version;

	// Object path of the Asset Pack Info, e.g. /Game/AssetPackInfo/my-map-assets.my-map-assets
	FString InfoObjectPath;

	// Every pack in the project (the Asset Pack Infos in /Game/AssetPackInfo), sorted by name; it loads every Asset Pack Info, so an operation calls it once and looks up in the result
	static TArray<FNanosAssetPack> FindAll();

	// The pack with this name among Packs (a FindAll result), or nullptr
	static const FNanosAssetPack* FindByName(const TArray<FNanosAssetPack>& Packs, const FString& PackName);

	// The packs among Packs shipping a top-level folder (/Game/<Folder> or /<Plugin>), sorted by name
	static TArray<FNanosAssetPack> FindByFolder(const TArray<FNanosAssetPack>& Packs, const FString& Root);

	// The pack among Packs shipping the folder of the given package (e.g. /Game/MyMapAssets/Maps/MyMap), the first by name if several do, or nullptr
	static const FNanosAssetPack* FromPackageName(const TArray<FNanosAssetPack>& Packs, const FString& PackageName);

	// Top-level folder of a package or folder path: /Game/<Folder>, or /<Plugin> for a content-only project plugin, empty for anything else (nanos world's reference content included)
	static FString GetTopLevelRoot(const FString& Path);

	// Creates the folders (and plugins) that don't exist yet and the Asset Pack Info in /Game/AssetPackInfo, optionally with a starter map from Unreal's Basic template in the first folder
	static TOptional<FNanosAssetPack> Create(const TArray<FString>& UnrealFolders, bool bIsPluginContent, const FString& PackName, const FString& Title, const FString& Author, bool bStarterMap, FText& OutError);

	// Package name of an Asset Pack Info, /Game/AssetPackInfo/<pack-name>
	static FString GetInfoPackageName(const FString& PackName);

	// Renames an Asset Pack Info after its edited Asset Pack name and saves it, false when the name is unchanged, invalid or taken
	static bool RenameInfo(UNanosAssetPackInfo* Info);

	// MyMapAssets -> my-map-assets
	static FString ToPackName(const FString& UnrealFolder);

	// "My Map Assets" -> MyMapAssets
	static FString ToUnrealFolder(const FString& Title);

	// Lowercases and turns anything but letters and numbers into single dashes
	static FString SanitizePackName(const FString& PackName);

	// Error for an invalid Asset Pack name, or one another Asset Pack among Packs (a FindAll result) already uses, empty when valid
	static FText ValidatePackName(const TArray<FNanosAssetPack>& Packs, const FString& PackName, const FString& OwnInfoObjectPath = FString());

	// Error for a folder or plugin name an Asset Pack can't ship (invalid, reserved, a plugin that isn't content-only), empty when valid
	static FText ValidateFolderName(const FString& Folder, bool bIsPluginContent);

	// Whether a Content folder, or a content-only project plugin, already exists with this name
	static bool FolderExists(const FString& Folder, bool bIsPluginContent);

	// Mount path of the Asset Pack's first folder, /Game/MyMapAssets or /MyMapAssets
	FString GetRoot() const;

	// Mount path of one of the Asset Pack's folders, /Game/<Folder> or /<Folder>
	FString GetFolderRoot(const FString& Folder) const;

	// Errors for Unreal Folders that can't be shipped (none listed, not top-level, mixed kinds, reserved, a missing plugin), empty when all are valid; a missing Content folder only has no assets yet, as Unreal doesn't keep empty folders
	TArray<FString> ValidateFolders() const;

	// Folders shipped by more than one Asset Pack of the project, with those Asset Packs' names: such packs can't run on the same server
	static TMap<FString, TArray<FString>> FindSharedFolders();

	// Adds a top-level folder (/Game/<Folder> or /<Plugin>) to the Asset Pack's Unreal Folders and saves the Asset Pack Info
	bool AddFolder(const FString& Root) const;

	UNanosAssetPackInfo* LoadInfo() const;

	// Full path on disk of one of the Asset Pack's folders
	FString GetContentFolder(const FString& Folder) const;

	// Where the cook writes one of the Asset Pack's folders, inside Saved/Cooked
	FString GetCookedFolder(const FString& Folder) const;

	// Folder inside Server/Assets/<pack-name>/ that receives one of the Asset Pack's cooked folders
	FString GetInstallSubfolder(const FString& Folder) const;

	// Package names of every Level in the Asset Pack's folders, e.g. /Game/MyMapAssets/Maps/MyMap
	TArray<FString> GetLevelPackageNames() const;

	// The pack's requirements that are packs of this project, and theirs, without duplicates
	TArray<FNanosAssetPack> GetLocalRequirements() const;

	// Content the Asset Pack uses but the game won't have: Engine assets missing from the installed game, assets in other folders, or other Asset Packs missing from the requirements
	TArray<FString> FindMissingReferences(const FString& GameFolder) const;

	// Every asset of the Asset Pack's folders that scripts can reference, sorted by package name
	TArray<FNanosPackAsset> GetShippedAssets() const;

	// Builds the Assets.toml listing the shipped assets, by type
	FString BuildAssetsToml(const TArray<FNanosPackAsset>& Assets) const;
};
