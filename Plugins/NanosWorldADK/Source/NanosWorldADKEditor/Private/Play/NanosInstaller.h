#pragma once

#include "CoreMinimal.h"

struct FNanosAssetPack;
struct FNanosPackAsset;

// Installs cooked packs and their Map Packages in a game folder, the one owner of the installed layout
namespace NanosInstaller
{
	// GameFolder/Server/Assets/<pack-name>, where an Asset Pack is installed
	FString GetPackFolder(const FString& GameFolder, const FString& PackName);

	// GameFolder/Server/Packages/<name>, where a Map Package is installed
	FString GetMapPackageFolder(const FString& GameFolder, const FString& MapPackageName);

	// The pack's install folder when it's installed (it has an Assets.toml), empty otherwise
	FString FindInstalledPack(const FString& GameFolder, const FString& PackName);

	// Copies the cooked Asset Pack, its thumbnails and Assets.toml, replacing the previous install only once the new one is complete
	bool InstallPack(const FNanosAssetPack& Pack, const TArray<FNanosPackAsset>& Assets, const FString& GameFolder, FString& OutError);

	// Writes a Map Package for each Level of the Asset Pack, keeping the creator's own files in it
	bool InstallMapPackages(const FNanosAssetPack& Pack, const TArray<FNanosPackAsset>& Assets, const FString& GameFolder, FString& OutError);
}
