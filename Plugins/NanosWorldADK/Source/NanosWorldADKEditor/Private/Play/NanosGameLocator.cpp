#include "Play/NanosGameLocator.h"
#include "NanosWorldADKSettings.h"
#include "Internationalization/Regex.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

namespace NanosGameLocator
{
	static uint32 GetSteamAppId(ENanosWorldSteamApp SteamApp)
	{
		return SteamApp == ENanosWorldSteamApp::Playtest ? 2189700 : 1841660;
	}

	const TCHAR* GetSteamAppName(ENanosWorldSteamApp SteamApp)
	{
		return SteamApp == ENanosWorldSteamApp::Playtest ? TEXT("playtest") : TEXT("game");
	}

	static FString GetSteamFolder()
	{
		FString SteamPath;

#if PLATFORM_WINDOWS
		FWindowsPlatformMisc::QueryRegKey(HKEY_CURRENT_USER, TEXT("Software\\Valve\\Steam"), TEXT("SteamPath"), SteamPath);
#endif

		return SteamPath;
	}

	// Values in Steam's .vdf and .acf files escape backslashes
	static TArray<FString> FindQuotedValues(const FString& Text, const FString& Key)
	{
		TArray<FString> Values;
		FRegexMatcher Matcher(FRegexPattern(FString::Printf(TEXT("\"%s\"\\s+\"([^\"]+)\""), *Key)), Text);

		while (Matcher.FindNext())
			Values.Add(Matcher.GetCaptureGroup(1).Replace(TEXT("\\\\"), TEXT("\\")));

		return Values;
	}

	FString FindGameFolder(ENanosWorldSteamApp SteamApp)
	{
		const UNanosWorldADKSettings* Settings = GetDefault<UNanosWorldADKSettings>();

		if (!Settings->GameFolderOverride.Path.IsEmpty())
			return Settings->GameFolderOverride.Path;

		const FString SteamFolder = GetSteamFolder();

		if (SteamFolder.IsEmpty())
			return FString();

		FString LibraryFoldersText;
		FFileHelper::LoadFileToString(LibraryFoldersText, *FPaths::Combine(SteamFolder, TEXT("steamapps/libraryfolders.vdf")));

		TArray<FString> Libraries = FindQuotedValues(LibraryFoldersText, TEXT("path"));
		Libraries.AddUnique(SteamFolder);

		const FString ManifestName = FString::Printf(TEXT("steamapps/appmanifest_%u.acf"), GetSteamAppId(SteamApp));

		for (const FString& Library : Libraries)
		{
			FString ManifestText;

			if (!FFileHelper::LoadFileToString(ManifestText, *FPaths::Combine(Library, ManifestName)))
				continue;

			const TArray<FString> InstallDirs = FindQuotedValues(ManifestText, TEXT("installdir"));

			if (InstallDirs.IsEmpty())
				continue;

			const FString GameFolder = FPaths::Combine(Library, TEXT("steamapps/common"), InstallDirs[0]);

			if (FPaths::FileExists(FPaths::Combine(GameFolder, TEXT("Server/NanosWorldServer.exe"))))
				return GameFolder;
		}

		return FString();
	}
}
