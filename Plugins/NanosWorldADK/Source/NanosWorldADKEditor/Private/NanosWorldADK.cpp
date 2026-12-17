#include "NanosWorldADK.h"
#include "Play/NanosPlaySession.h"

// Files the ADK writes or keeps for the creator, which extensions can't add
static const TCHAR* ReservedFiles[] = { TEXT("Package.toml"), TEXT("Server/MapData.lua"), TEXT("Server/Index.lua") };

bool FNanosMapPackageExtension::AddCustomData(const FString& Key, const FString& Value)
{
	if (Key.IsEmpty() || CustomData.Contains(Key))
		return false;

	CustomData.Add(Key, Value);
	return true;
}

void FNanosMapPackageExtension::AddMapDataLua(const FString& Lua)
{
	MapDataLua.Add(Lua);
}

bool FNanosMapPackageExtension::AddFile(const FString& RelativePath, const FString& Content)
{
	FString Path = RelativePath;
	FPaths::NormalizeFilename(Path);

	if (Path.IsEmpty() || !FPaths::IsRelative(Path) || Path.StartsWith(TEXT("/")) || Path.Contains(TEXT("..")) || Path.Contains(TEXT(":")) || Files.Contains(Path))
		return false;

	for (const TCHAR* Reserved : ReservedFiles)
	{
		if (Path.Equals(Reserved, ESearchCase::IgnoreCase))
			return false;
	}

	Files.Add(Path, Content);
	return true;
}

void FNanosMapPackageExtension::AddWarning(const FString& Warning)
{
	Warnings.Add(Warning);
}

FOnNanosPrepareCook& FNanosWorldADK::OnPrepareCook()
{
	static FOnNanosPrepareCook Delegate;
	return Delegate;
}

FOnNanosGenerateMapPackage& FNanosWorldADK::OnGenerateMapPackage()
{
	static FOnNanosGenerateMapPackage Delegate;
	return Delegate;
}

FOnNanosPackInstalled& FNanosWorldADK::OnPackInstalled()
{
	static FOnNanosPackInstalled Delegate;
	return Delegate;
}

FOnNanosFinished& FNanosWorldADK::OnFinished()
{
	static FOnNanosFinished Delegate;
	return Delegate;
}

bool FNanosWorldADK::CanStart()
{
	return FNanosPlaySession::Get().CanStart();
}

void FNanosWorldADK::PlayLevel(const FNanosAssetPack& Pack, const FString& LevelPackageName)
{
	FNanosPlaySession::Get().PlayLevel(Pack, LevelPackageName);
}

void FNanosWorldADK::CookPack(const FNanosAssetPack& Pack)
{
	FNanosPlaySession::Get().CookPack(Pack);
}
