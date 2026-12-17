#pragma once

#include "AssetRegistry/AssetRegistryModule.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"

// Helpers shared by Asset Pack management and export
namespace NanosAssetPackUtils
{
	// Loads the project's asset registry
	inline IAssetRegistry& GetAssetRegistry()
	{
		return FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	}

	// First folder of a path after its mount: /Game/A/B -> A, /A/B -> A
	inline FString GetFirstSegment(const FString& Path, const FString& Prefix)
	{
		if (!Path.StartsWith(Prefix))
			return FString();

		FString Segment = Path.RightChop(Prefix.Len());
		int32 SlashIndex;

		if (Segment.FindChar(TEXT('/'), SlashIndex))
			Segment.LeftInline(SlashIndex);

		return Segment;
	}

	// Path of a plugin's folder relative to a base folder, e.g. Plugins/AssetPacks/MyPack
	inline FString GetRelativePluginDir(const TSharedRef<IPlugin>& Plugin, const FString& BaseDir)
	{
		FString Relative = FPaths::ConvertRelativePathToFull(Plugin->GetBaseDir());
		FPaths::MakePathRelativeTo(Relative, *(FPaths::ConvertRelativePathToFull(BaseDir) / TEXT("")));
		return Relative;
	}
}
