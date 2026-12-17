#include "AssetPacks/NanosAssetPack.h"
#include "AssetPacks/NanosAssetPackInfo.h"
#include "AssetPacks/NanosAssetPackUtils.h"
#include "MapPackages/NanosMapPackage.h"
#include "Thumbnails/NanosThumbnails.h"
#include "AssetRegistry/ARFilter.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/TextRenderActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "PluginDescriptor.h"
#include "UObject/ObjectRedirector.h"
#include "UObject/Package.h"
#include "UObject/SoftObjectPath.h"
#include "UObject/UObjectGlobals.h"

#define LOCTEXT_NAMESPACE "NanosAssetPack"

DEFINE_LOG_CATEGORY_STATIC(LogNanosAssetPack, Log, All);

// Unreal folders the game refuses to mount an Asset Pack to, the ADK's and the editor's own folders, mount points of the engine, and the installed Asset Pack's generated thumbnails
static const TCHAR* ReservedFolders[] = { FNanosAssetPack::InfoFolder, NanosThumbnails::FolderName, TEXT("NanosWorld"), TEXT("NanosWorldMaps"), TEXT("NanosWorldAssets"), TEXT("Mytaverse"), TEXT("Developers"), TEXT("Collections"), TEXT("Game"), TEXT("Engine"), TEXT("Script"), TEXT("Temp"), TEXT("Memory"), TEXT("Config") };

// Plugin packs are content-only project plugins, so code plugins (like this one) never become packs
static bool IsPackPlugin(const TSharedPtr<IPlugin>& Plugin)
{
	return Plugin.IsValid() && Plugin->GetLoadedFrom() == EPluginLoadedFrom::Project && Plugin->CanContainContent() && Plugin->GetDescriptor().Modules.IsEmpty();
}

FString FNanosAssetPack::GetTopLevelRoot(const FString& Path)
{
	const FString GamePrefix = TEXT("/Game/");

	if (Path.StartsWith(GamePrefix))
	{
		const FString Folder = NanosAssetPackUtils::GetFirstSegment(Path, GamePrefix);
		return Folder.IsEmpty() || Folder == ReferenceFolder ? FString() : GamePrefix + Folder;
	}

	const FString Mount = NanosAssetPackUtils::GetFirstSegment(Path, TEXT("/"));
	return !Mount.IsEmpty() && IsPackPlugin(IPluginManager::Get().FindPlugin(Mount)) ? TEXT("/") + Mount : FString();
}

TArray<FNanosAssetPack> FNanosAssetPack::FindAll()
{
	FARFilter Filter;
	Filter.PackagePaths.Add(FName(FString::Printf(TEXT("/Game/%s"), InfoFolder)));
	Filter.ClassPaths.Add(UNanosAssetPackInfo::StaticClass()->GetClassPathName());

	TArray<FAssetData> Infos;
	NanosAssetPackUtils::GetAssetRegistry().GetAssets(Filter, Infos);

	TArray<FNanosAssetPack> Packs;

	for (const FAssetData& InfoAsset : Infos)
	{
		// The folders are read from the Asset Pack Info itself, a small editor-only asset
		const UNanosAssetPackInfo* Info = Cast<UNanosAssetPackInfo>(InfoAsset.GetAsset());

		if (!Info)
			continue;

		FNanosAssetPack Pack;
		Pack.InfoObjectPath = InfoAsset.GetObjectPathString();

		// The Asset Pack Info is named after its Asset Pack, so an empty name falls back to the asset's
		Pack.Name = Info->AssetPackName.IsEmpty() ? Info->GetName() : Info->AssetPackName;
		Pack.Title = Info->Title;
		Pack.Version = Info->Version;
		Pack.bIsPluginContent = !Info->UnrealFolders.IsEmpty() && !Info->UnrealFolders[0].StartsWith(TEXT("/Game/"));

		// Invalid entries are reported by ValidateFolders, each folder is listed once
		for (const FString& Root : Info->UnrealFolders)
		{
			const FString Folder = FPaths::GetCleanFilename(Root);

			if (!Folder.IsEmpty() && !Pack.UnrealFolders.ContainsByPredicate([&Folder](const FString& Other) { return Other.Equals(Folder, ESearchCase::IgnoreCase); }))
				Pack.UnrealFolders.Add(Folder);
		}

		if (Pack.Name.IsEmpty())
			Pack.Name = InfoAsset.AssetName.ToString();

		Packs.Add(MoveTemp(Pack));
	}

	Packs.Sort([](const FNanosAssetPack& A, const FNanosAssetPack& B) { return A.Name < B.Name; });
	return Packs;
}

TArray<FNanosAssetPack> FNanosAssetPack::FindByFolder(const TArray<FNanosAssetPack>& Packs, const FString& Root)
{
	return Packs.FilterByPredicate([&Root](const FNanosAssetPack& Pack)
	{
		return Pack.UnrealFolders.ContainsByPredicate([&Pack, &Root](const FString& Folder) { return Pack.GetFolderRoot(Folder).Equals(Root, ESearchCase::IgnoreCase); });
	});
}

const FNanosAssetPack* FNanosAssetPack::FindByName(const TArray<FNanosAssetPack>& Packs, const FString& PackName)
{
	return Packs.FindByPredicate([&PackName](const FNanosAssetPack& Pack) { return Pack.Name == PackName; });
}

const FNanosAssetPack* FNanosAssetPack::FromPackageName(const TArray<FNanosAssetPack>& Packs, const FString& PackageName)
{
	const FString Root = GetTopLevelRoot(PackageName);

	// Assets directly in Content have no pack
	if (Root.IsEmpty() || Root == PackageName)
		return nullptr;

	return Packs.FindByPredicate([&Root](const FNanosAssetPack& Pack)
	{
		return Pack.UnrealFolders.ContainsByPredicate([&Pack, &Root](const FString& Folder) { return Pack.GetFolderRoot(Folder).Equals(Root, ESearchCase::IgnoreCase); });
	});
}

FString FNanosAssetPack::GetInfoPackageName(const FString& PackName)
{
	return FString::Printf(TEXT("/Game/%s/%s"), InfoFolder, *PackName);
}

bool FNanosAssetPack::RenameInfo(UNanosAssetPackInfo* Info)
{
	if (!Info || !ValidatePackName(FindAll(), Info->AssetPackName, FSoftObjectPath(Info).ToString()).IsEmpty())
		return false;

	const FString OldPackageName = Info->GetPackage()->GetName();
	const FString OldObjectPath = FSoftObjectPath(Info).ToString();
	const FString PackageName = GetInfoPackageName(Info->AssetPackName);

	// A different case only, or another asset already there, stays as it is
	if (OldPackageName.Equals(PackageName, ESearchCase::IgnoreCase) || FPackageName::DoesPackageExist(PackageName))
		return false;

	TArray<FAssetRenameData> Renames = { FAssetRenameData(Info, FPackageName::GetLongPackagePath(PackageName), Info->AssetPackName) };

	if (!IAssetTools::Get().RenameAssets(Renames))
		return false;

	UEditorLoadingAndSavingUtils::SavePackages({ Info->GetPackage() }, false);

	// Nothing references an Asset Pack Info, so the redirector left behind is deleted with its file
	if (UObjectRedirector* Redirector = FindObject<UObjectRedirector>(nullptr, *OldObjectPath))
		IAssetTools::Get().FixupReferencers({ Redirector }, false);

	UE_LOG(LogNanosAssetPack, Display, TEXT("Renamed the Asset Pack Info %s to %s"), *OldPackageName, *PackageName);
	return true;
}

// Creates a content-only plugin in Plugins/AssetPacks/<Name>/ and mounts it
static bool CreatePackPlugin(const FString& PluginName, const FString& Title, const FString& Author, FText& OutError)
{
	const FString PluginDir = FPaths::Combine(FPaths::ProjectPluginsDir(), FNanosAssetPack::PluginPacksFolder, PluginName);
	const FString PluginFile = FPaths::Combine(PluginDir, PluginName + FPluginDescriptor::GetFileExtension());

	FPluginDescriptor Descriptor;
	Descriptor.FriendlyName = Title;
	Descriptor.Description = TEXT("nanos world Asset Pack");
	Descriptor.CreatedBy = Author;
	Descriptor.VersionName = TEXT("1.0.0");
	Descriptor.Category = TEXT("nanos world Asset Packs");
	Descriptor.bCanContainContent = true;
	Descriptor.EnabledByDefault = EPluginEnabledByDefault::Enabled;

	if (!IFileManager::Get().MakeDirectory(*FPaths::Combine(PluginDir, TEXT("Content")), true) || !Descriptor.Save(PluginFile, &OutError))
	{
		if (OutError.IsEmpty())
			OutError = FText::Format(LOCTEXT("PluginFolderFailed", "Could not create the plugin in {0}"), FText::FromString(PluginDir));

		return false;
	}

	if (!IPluginManager::Get().AddToPluginsList(PluginFile, &OutError))
		return false;

	IPluginManager::Get().MountNewlyCreatedPlugin(PluginName);
	return true;
}

// Creates the Asset Pack's folders and plugins that don't exist yet, empty; existing ones are used as they are
static bool CreateMissingFolders(const FNanosAssetPack& Pack, const FString& Author, FText& OutError)
{
	for (const FString& Folder : Pack.UnrealFolders)
	{
		if (FNanosAssetPack::FolderExists(Folder, Pack.bIsPluginContent))
			continue;

		if (Pack.bIsPluginContent)
		{
			if (!CreatePackPlugin(Folder, Pack.Title, Author, OutError))
				return false;
		}
		else
		{
			IFileManager::Get().MakeDirectory(*Pack.GetContentFolder(Folder), true);
			NanosAssetPackUtils::GetAssetRegistry().AddPath(Pack.GetFolderRoot(Folder));
		}
	}

	return true;
}

// Saves a copy of the ADK's Basic map, without its welcome texts, as an Asset Pack's first Level; returns the error, empty when created
static FText CreateStarterMap(const FString& StarterMap)
{
	// An existing folder may already have a Level there, which saving would replace
	if (FPackageName::DoesPackageExist(StarterMap))
		return FText::Format(LOCTEXT("StarterMapExists", "The Asset Pack was created, but no starter map, as {0} already exists"), FText::FromString(StarterMap));

	UWorld* World = UEditorLoadingAndSavingUtils::NewMapFromTemplate(FNanosAssetPack::BasicMap, true);

	if (!World)
		return LOCTEXT("StarterMapFailed", "The Asset Pack was created, but its starter map could not be created");

	TArray<ATextRenderActor*> Texts;

	for (TActorIterator<ATextRenderActor> It(World); It; ++It)
		Texts.Add(*It);

	for (ATextRenderActor* Text : Texts)
		World->EditorDestroyActor(Text, false);

	return UEditorLoadingAndSavingUtils::SaveMap(World, StarterMap) ? FText::GetEmpty() : LOCTEXT("StarterMapFailed", "The Asset Pack was created, but its starter map could not be created");
}

TOptional<FNanosAssetPack> FNanosAssetPack::Create(const TArray<FString>& UnrealFolders, bool bIsPluginContent, const FString& PackName, const FString& Title, const FString& Author, bool bStarterMap, FText& OutError)
{
	OutError = UnrealFolders.IsEmpty() ? LOCTEXT("NoFolders", "An Asset Pack needs at least one Unreal folder") : ValidatePackName(FindAll(), PackName);

	for (const FString& Folder : UnrealFolders)
	{
		if (OutError.IsEmpty())
			OutError = ValidateFolderName(Folder, bIsPluginContent);
	}

	if (!OutError.IsEmpty())
		return {};

	FNanosAssetPack Pack;
	Pack.UnrealFolders = UnrealFolders;
	Pack.bIsPluginContent = bIsPluginContent;
	Pack.Name = PackName;
	Pack.Title = Title;

	const FString PackagePath = GetInfoPackageName(PackName);

	if (FPackageName::DoesPackageExist(PackagePath))
	{
		OutError = FText::Format(LOCTEXT("InfoExists", "{0} already exists, choose another Asset Pack name"), FText::FromString(PackagePath));
		return {};
	}

	if (!CreateMissingFolders(Pack, Author, OutError))
		return {};

	UPackage* Package = CreatePackage(*PackagePath);
	UNanosAssetPackInfo* Info = NewObject<UNanosAssetPackInfo>(Package, FName(*PackName), RF_Public | RF_Standalone | RF_Transactional);
	Info->AssetPackName = PackName;
	Info->Title = Title;
	Info->Author = Author;

	for (const FString& Folder : UnrealFolders)
		Info->UnrealFolders.Add(Pack.GetFolderRoot(Folder));

	Pack.Version = Info->Version;
	Pack.InfoObjectPath = FSoftObjectPath(Info).ToString();

	FAssetRegistryModule::AssetCreated(Info);

	// Levels already in the Asset Pack's folders get their Map Packages listed
	for (const FString& Level : Pack.GetLevelPackageNames())
		FNanosMapPackage::AddEntry(Pack, Level, false);

	Package->MarkPackageDirty();

	if (!UEditorLoadingAndSavingUtils::SavePackages({ Package }, false))
	{
		OutError = FText::Format(LOCTEXT("SaveFailed", "Could not save {0}"), FText::FromString(PackagePath));
		return {};
	}

	if (bStarterMap)
		OutError = CreateStarterMap(Pack.GetRoot() / TEXT("Maps") / UnrealFolders[0]);

	return Pack;
}

FString FNanosAssetPack::ToPackName(const FString& UnrealFolder)
{
	FString Result;

	for (int32 Index = 0; Index < UnrealFolder.Len(); Index++)
	{
		const TCHAR Char = UnrealFolder[Index];

		if (Char == TEXT('_') || Char == TEXT(' ') || Char == TEXT('-'))
		{
			if (!Result.IsEmpty() && !Result.EndsWith(TEXT("-")))
				Result.AppendChar(TEXT('-'));

			continue;
		}

		// A new word starts at an uppercase letter after a lowercase letter or digit, or at the last capital of an acronym (BRStarterKit -> br-starter-kit)
		const bool bAfterLower = Index > 0 && (FChar::IsLower(UnrealFolder[Index - 1]) || FChar::IsDigit(UnrealFolder[Index - 1]));
		const bool bEndsAcronym = Index > 0 && FChar::IsUpper(UnrealFolder[Index - 1]) && Index + 1 < UnrealFolder.Len() && FChar::IsLower(UnrealFolder[Index + 1]);
		const bool bStartsWord = FChar::IsUpper(Char) && (bAfterLower || bEndsAcronym);

		if (bStartsWord && !Result.EndsWith(TEXT("-")))
			Result.AppendChar(TEXT('-'));

		Result.AppendChar(FChar::ToLower(Char));
	}

	return Result;
}

FString FNanosAssetPack::ToUnrealFolder(const FString& Title)
{
	FString Result;
	bool bNewWord = true;

	for (const TCHAR Char : Title)
	{
		if (Char > 127 || !FChar::IsAlnum(Char))
		{
			bNewWord = true;
			continue;
		}

		Result.AppendChar(bNewWord ? FChar::ToUpper(Char) : Char);
		bNewWord = false;
	}

	// Unreal folders can't start with a digit
	if (!Result.IsEmpty() && FChar::IsDigit(Result[0]))
		Result.InsertAt(0, TEXT("Pack"));

	return Result;
}

FString FNanosAssetPack::SanitizePackName(const FString& PackName)
{
	FString Result;

	for (const TCHAR Char : PackName.ToLower())
	{
		if (Char <= 127 && FChar::IsAlnum(Char))
			Result.AppendChar(Char);
		else if (!Result.IsEmpty() && !Result.EndsWith(TEXT("-")))
			Result.AppendChar(TEXT('-'));
	}

	Result.RemoveFromEnd(TEXT("-"));
	return Result;
}

FText FNanosAssetPack::ValidatePackName(const TArray<FNanosAssetPack>& Packs, const FString& PackName, const FString& OwnInfoObjectPath)
{
	if (PackName.IsEmpty())
		return LOCTEXT("PackNameEmpty", "The Asset Pack name can't be empty");

	// FString's != ignores case, which would let uppercase letters through
	if (!PackName.Equals(SanitizePackName(PackName), ESearchCase::CaseSensitive))
		return LOCTEXT("PackNameInvalid", "The Asset Pack name must be lowercase letters, numbers and single dashes (e.g. my-map-assets)");

	const FNanosAssetPack* Other = FindByName(Packs, PackName);

	if (Other && Other->InfoObjectPath != OwnInfoObjectPath)
		return FText::Format(LOCTEXT("PackNameTaken", "'{0}' is already the name of the Asset Pack in {1}"), FText::FromString(PackName), FText::FromString(Other->InfoObjectPath));

	return FText::GetEmpty();
}

FText FNanosAssetPack::ValidateFolderName(const FString& Folder, bool bIsPluginContent)
{
	if (Folder.IsEmpty())
		return LOCTEXT("FolderEmpty", "The Unreal folder can't be empty");

	bool bValid = Folder[0] <= 127 && FChar::IsAlpha(Folder[0]);

	for (const TCHAR Char : Folder)
		bValid &= Char <= 127 && (FChar::IsAlnum(Char) || Char == TEXT('_'));

	if (!bValid)
		return FText::Format(LOCTEXT("FolderInvalid", "'{0}' must start with a letter and have only letters, numbers and underscores (e.g. MyMapAssets)"), FText::FromString(Folder));

	for (const TCHAR* Reserved : ReservedFolders)
	{
		if (Folder.Equals(Reserved, ESearchCase::IgnoreCase))
			return FText::Format(LOCTEXT("FolderReserved", "'{0}' is reserved, choose another name"), FText::FromString(Folder));
	}

	// A plugin pack ships content-only plugins of the project, never one with code or from the engine
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(Folder);

	if (bIsPluginContent && Plugin.IsValid() && !IsPackPlugin(Plugin))
		return FText::Format(LOCTEXT("PluginTaken", "'{0}' is a plugin with code or from the engine, choose another name"), FText::FromString(Folder));

	return FText::GetEmpty();
}

bool FNanosAssetPack::FolderExists(const FString& Folder, bool bIsPluginContent)
{
	if (bIsPluginContent)
		return IsPackPlugin(IPluginManager::Get().FindPlugin(Folder));

	return IFileManager::Get().DirectoryExists(*FPaths::Combine(FPaths::ProjectContentDir(), Folder));
}

FString FNanosAssetPack::GetRoot() const
{
	return UnrealFolders.IsEmpty() ? FString() : GetFolderRoot(UnrealFolders[0]);
}

FString FNanosAssetPack::GetFolderRoot(const FString& Folder) const
{
	return bIsPluginContent ? TEXT("/") + Folder : TEXT("/Game/") + Folder;
}

TArray<FString> FNanosAssetPack::ValidateFolders() const
{
	const UNanosAssetPackInfo* Info = LoadInfo();

	if (!Info || Info->UnrealFolders.IsEmpty())
		return { TEXT("lists no Unreal Folders, add the folders it ships to its Asset Pack Info") };

	TArray<FString> Errors;

	for (const FString& Root : Info->UnrealFolders)
	{
		const FString Folder = FPaths::GetCleanFilename(Root);
		const FText NameError = ValidateFolderName(Folder, bIsPluginContent);

		if (Root.StartsWith(TEXT("/Game/")) == bIsPluginContent)
			Errors.Add(FString::Printf(TEXT("%s: an Asset Pack ships only Content folders (/Game/<Folder>) or only plugins (/<Plugin>), not both"), *Root));
		else if (GetFolderRoot(Folder) != Root)
			Errors.Add(FString::Printf(TEXT("%s is not a top-level folder (/Game/<Folder>) or plugin (/<Plugin>)"), *Root));
		else if (!NameError.IsEmpty())
			Errors.Add(NameError.ToString());
		else if (bIsPluginContent && !FolderExists(Folder, true))
			Errors.Add(Root + TEXT(" is not a content plugin of the project"));
	}

	return Errors;
}

TMap<FString, TArray<FString>> FNanosAssetPack::FindSharedFolders()
{
	TMap<FString, TArray<FString>> PacksByRoot;

	for (const FNanosAssetPack& Pack : FindAll())
	{
		for (const FString& Folder : Pack.UnrealFolders)
			PacksByRoot.FindOrAdd(Pack.GetFolderRoot(Folder)).Add(Pack.Name);
	}

	TMap<FString, TArray<FString>> Shared;

	for (TPair<FString, TArray<FString>>& Entry : PacksByRoot)
	{
		if (Entry.Value.Num() > 1)
			Shared.Add(FPaths::GetCleanFilename(Entry.Key), MoveTemp(Entry.Value));
	}

	return Shared;
}

bool FNanosAssetPack::AddFolder(const FString& Root) const
{
	UNanosAssetPackInfo* Info = LoadInfo();

	if (!Info)
		return false;

	if (!Info->UnrealFolders.Contains(Root))
	{
		Info->Modify();
		Info->UnrealFolders.Add(Root);
	}

	return UEditorLoadingAndSavingUtils::SavePackages({ Info->GetPackage() }, false);
}

UNanosAssetPackInfo* FNanosAssetPack::LoadInfo() const
{
	return LoadObject<UNanosAssetPackInfo>(nullptr, *InfoObjectPath);
}

FString FNanosAssetPack::GetContentFolder(const FString& Folder) const
{
	if (bIsPluginContent)
	{
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(Folder);
		return Plugin.IsValid() ? FPaths::ConvertRelativePathToFull(Plugin->GetContentDir()) : FString();
	}

	return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectContentDir(), Folder));
}

FString FNanosAssetPack::GetCookedFolder(const FString& Folder) const
{
	// The cook mirrors the project's layout: Content/<Folder>, or Plugins/.../<Plugin>/Content
	const FString CookedProject = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Cooked/Windows"), FApp::GetProjectName());

	if (bIsPluginContent)
	{
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(Folder);
		return Plugin.IsValid() ? FPaths::Combine(CookedProject, NanosAssetPackUtils::GetRelativePluginDir(Plugin.ToSharedRef(), FPaths::ProjectDir()), TEXT("Content")) : FString();
	}

	return FPaths::Combine(CookedProject, TEXT("Content"), Folder);
}

FString FNanosAssetPack::GetInstallSubfolder(const FString& Folder) const
{
	return bIsPluginContent ? Folder / TEXT("Content") : Folder;
}

TArray<FString> FNanosAssetPack::GetLevelPackageNames() const
{
	FARFilter Filter;
	Filter.bRecursivePaths = true;

	for (const FString& Folder : UnrealFolders)
		Filter.PackagePaths.Add(FName(GetFolderRoot(Folder)));

	Filter.ClassPaths.Add(UWorld::StaticClass()->GetClassPathName());

	TArray<FAssetData> Maps;
	NanosAssetPackUtils::GetAssetRegistry().GetAssets(Filter, Maps);

	TArray<FString> PackageNames;

	for (const FAssetData& Map : Maps)
		PackageNames.Add(Map.PackageName.ToString());

	return PackageNames;
}

#undef LOCTEXT_NAMESPACE
