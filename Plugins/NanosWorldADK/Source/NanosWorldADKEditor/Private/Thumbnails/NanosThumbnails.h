#pragma once

#include "CoreMinimal.h"

struct FNanosAssetPack;
struct FNanosPackAsset;

// Thumbnails of an Asset Pack's meshes and actor Blueprints, installed as Thumbnails/<key>.png with a transparent background, the folder spawn menus read (e.g. nanos world's Sandbox)
namespace NanosThumbnails
{
	// Folder inside Server/Assets/<pack-name>/, kept between installs so only new or changed assets are rendered
	inline constexpr const TCHAR* FolderName = TEXT("Thumbnails");

	// Renders into the installed Asset Pack folder the thumbnails missing or older than their asset (all of them with bRenderAll), and deletes those of assets the Asset Pack no longer has; returns the assets that could not be rendered
	TArray<FString> Install(const TArray<FNanosPackAsset>& Assets, const FString& PackFolder, bool bRenderAll);
}
