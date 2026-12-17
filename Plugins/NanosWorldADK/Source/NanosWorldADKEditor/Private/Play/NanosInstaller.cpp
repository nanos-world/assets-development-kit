#include "Play/NanosInstaller.h"
#include "AssetPacks/NanosAssetPack.h"
#include "MapPackages/NanosMapPackage.h"
#include "Thumbnails/NanosThumbnails.h"
#include "NanosToml.h"
#include "NanosWorldADKSettings.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogNanosInstaller, Log, All);

FString NanosInstaller::GetPackFolder(const FString& GameFolder, const FString& PackName)
{
	return FPaths::Combine(GameFolder, TEXT("Server/Assets"), PackName);
}

FString NanosInstaller::GetMapPackageFolder(const FString& GameFolder, const FString& MapPackageName)
{
	return FPaths::Combine(GameFolder, TEXT("Server/Packages"), MapPackageName);
}

FString NanosInstaller::FindInstalledPack(const FString& GameFolder, const FString& PackName)
{
	const FString Folder = GetPackFolder(GameFolder, PackName);
	return !GameFolder.IsEmpty() && FPaths::FileExists(FPaths::Combine(Folder, TEXT("Assets.toml"))) ? Folder : FString();
}

// Replaces the installed folder's content with the staged one, deleting what the new install doesn't have
static bool ReplaceInPlace(const FString& StagingFolder, const FString& PackFolder, FString& OutError)
{
	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();

	TArray<FString> Installed;
	PlatformFile.FindFilesRecursively(Installed, *PackFolder, nullptr);

	for (const FString& File : Installed)
	{
		FString RelativePath = File;
		FPaths::MakePathRelativeTo(RelativePath, *(PackFolder + TEXT("/")));

		if (!PlatformFile.FileExists(*FPaths::Combine(StagingFolder, RelativePath)))
			PlatformFile.DeleteFile(*File);
	}

	if (!PlatformFile.CopyDirectoryTree(*PackFolder, *StagingFolder, true))
	{
		OutError = FString::Printf(TEXT("Could not copy the new install into '%s', close anything using its files and try again"), *PackFolder);
		return false;
	}

	PlatformFile.DeleteDirectoryRecursively(*StagingFolder);
	return true;
}

bool NanosInstaller::InstallPack(const FNanosAssetPack& Pack, const TArray<FNanosPackAsset>& Assets, const FString& GameFolder, FString& OutError)
{
	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();

	const FString PackFolder = GetPackFolder(GameFolder, Pack.Name);

	// The pack is built from scratch in a folder the server never loads, then swapped in, so a failed install keeps the previous one and files of deleted assets don't stay behind
	const FString StagingFolder = FPaths::Combine(GameFolder, TEXT("Server/.nanos-adk-staging"), Pack.Name);
	PlatformFile.DeleteDirectoryRecursively(*StagingFolder);

	if (!PlatformFile.CreateDirectoryTree(*StagingFolder))
	{
		OutError = FString::Printf(TEXT("Could not create '%s'"), *StagingFolder);
		return false;
	}

	for (const FString& Folder : Pack.UnrealFolders)
	{
		const FString CookedFolder = Pack.GetCookedFolder(Folder);
		const FString TargetFolder = FPaths::Combine(StagingFolder, Pack.GetInstallSubfolder(Folder));

		// A folder without assets yet (e.g. just created by the wizard) cooks to nothing, it's installed empty so the game can still mount it
		if (!PlatformFile.DirectoryExists(*CookedFolder))
		{
			UE_LOG(LogNanosInstaller, Display, TEXT("%s has nothing to cook yet, installed empty"), *Pack.GetFolderRoot(Folder));

			if (!PlatformFile.CreateDirectoryTree(*TargetFolder))
			{
				OutError = FString::Printf(TEXT("Could not create '%s'"), *TargetFolder);
				return false;
			}

			continue;
		}

		if (!PlatformFile.CreateDirectoryTree(*TargetFolder) || !PlatformFile.CopyDirectoryTree(*TargetFolder, *CookedFolder, true))
		{
			OutError = FString::Printf(TEXT("Could not copy the cooked folder %s to '%s'"), *Folder, *TargetFolder);
			return false;
		}
	}

	if (GetDefault<UNanosWorldADKSettings>()->bGenerateThumbnails)
	{
		// The installed thumbnails are carried over, as only new or changed assets are rendered again
		const FString InstalledThumbnails = FPaths::Combine(PackFolder, NanosThumbnails::FolderName);
		const FString StagedThumbnails = FPaths::Combine(StagingFolder, NanosThumbnails::FolderName);

		if (PlatformFile.DirectoryExists(*InstalledThumbnails) && (!PlatformFile.CreateDirectoryTree(*StagedThumbnails) || !PlatformFile.CopyDirectoryTree(*StagedThumbnails, *InstalledThumbnails, true)))
			UE_LOG(LogNanosInstaller, Warning, TEXT("Could not keep the installed thumbnails of '%s', they are rendered again"), *Pack.Name);

		for (const FString& Failed : NanosThumbnails::Install(Assets, StagingFolder, false))
			UE_LOG(LogNanosInstaller, Warning, TEXT("Could not render the thumbnail of %s"), *Failed);
	}

	if (!NanosToml::Save(Pack.BuildAssetsToml(Assets), FPaths::Combine(StagingFolder, TEXT("Assets.toml"))))
	{
		OutError = FString::Printf(TEXT("Could not write the Assets.toml in '%s'"), *StagingFolder);
		return false;
	}

	// The previous install is moved aside whole (a folder in use fails to move without losing anything), and only deleted once the new one is in place
	const FString PreviousFolder = FPaths::Combine(GameFolder, TEXT("Server/.nanos-adk-previous"), Pack.Name);
	PlatformFile.DeleteDirectoryRecursively(*PreviousFolder);
	PlatformFile.CreateDirectoryTree(*FPaths::GetPath(PreviousFolder));
	PlatformFile.CreateDirectoryTree(*FPaths::GetPath(PackFolder));

	// A running server (a Play reloading it) keeps the Asset Pack's files open, so the folder can't move; its files are replaced in place instead, as they can still be deleted and written
	if (PlatformFile.DirectoryExists(*PackFolder) && !PlatformFile.MoveFile(*PreviousFolder, *PackFolder))
	{
		UE_LOG(LogNanosInstaller, Display, TEXT("'%s' is in use, its files are replaced in place"), *PackFolder);
		return ReplaceInPlace(StagingFolder, PackFolder, OutError);
	}

	if (!PlatformFile.MoveFile(*PackFolder, *StagingFolder))
	{
		PlatformFile.MoveFile(*PackFolder, *PreviousFolder);
		OutError = FString::Printf(TEXT("Could not move the new install from '%s' to '%s'"), *StagingFolder, *PackFolder);
		return false;
	}

	PlatformFile.DeleteDirectoryRecursively(*PreviousFolder);

	UE_LOG(LogNanosInstaller, Display, TEXT("Installed '%s' in '%s'"), *Pack.Name, *PackFolder);
	return true;
}

bool NanosInstaller::InstallMapPackages(const FNanosAssetPack& Pack, const TArray<FNanosPackAsset>& Assets, const FString& GameFolder, FString& OutError)
{
	const TArray<FNanosMapPackage> MapPackages = FNanosMapPackage::GetForPack(Pack);
	const TMap<FString, FString> AssetReferences = MapPackages.IsEmpty() ? TMap<FString, FString>() : FNanosMapPackage::GetAssetReferences(Pack, Assets);

	// Every Map Package is generated before anything is written, so a Level that fails leaves the installed ones as they were
	TArray<TPair<FString, FNanosMapPackageFiles>> Generated;

	for (const FNanosMapPackage& MapPackage : MapPackages)
	{
		const FNanosPackAsset* Level = Assets.FindByPredicate([&MapPackage](const FNanosPackAsset& Asset) { return Asset.PackageName == MapPackage.LevelPackageName; });

		if (!Level)
		{
			OutError = FString::Printf(TEXT("The Level %s of the Map Package '%s' is not in %s's Assets.toml"), *MapPackage.LevelPackageName, *MapPackage.Name, *Pack.Name);
			return false;
		}

		Generated.Emplace(GetMapPackageFolder(GameFolder, MapPackage.Name), MapPackage.Generate(Pack, Level->Key, AssetReferences));
	}

	for (const TPair<FString, FNanosMapPackageFiles>& Entry : Generated)
	{
		const FString& PackageFolder = Entry.Key;

		for (const FString& Warning : Entry.Value.Warnings)
			UE_LOG(LogNanosInstaller, Warning, TEXT("%s"), *Warning);

		// Only the generated files are written, anything else in the folder (the creator's scripts) is kept
		for (const TPair<FString, FString>& File : Entry.Value.Files)
		{
			const FString Path = FPaths::Combine(PackageFolder, File.Key);

			if (!FFileHelper::SaveStringToFile(File.Value, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
			{
				OutError = FString::Printf(TEXT("Could not write '%s'"), *Path);
				return false;
			}
		}

		// The creator's own entry script, created once so MapData.lua runs, and never overwritten
		const FString IndexFile = FPaths::Combine(PackageFolder, TEXT("Server/Index.lua"));

		if (!FPaths::FileExists(IndexFile) && !FFileHelper::SaveStringToFile(TEXT("-- Spawns the Props and exports the Markers placed in the Level, generated by the nanos world ADK\nPackage.Require(\"MapData.lua\")\n"), *IndexFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			OutError = FString::Printf(TEXT("Could not write '%s'"), *IndexFile);
			return false;
		}

		UE_LOG(LogNanosInstaller, Display, TEXT("Installed the Map Package '%s'"), *PackageFolder);
	}

	return true;
}
