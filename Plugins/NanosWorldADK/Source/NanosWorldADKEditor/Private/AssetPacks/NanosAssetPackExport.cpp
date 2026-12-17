#include "AssetPacks/NanosAssetPack.h"
#include "AssetPacks/NanosAssetPackInfo.h"
#include "AssetPacks/NanosAssetPackUtils.h"
#include "NanosToml.h"
#include "Animation/AnimationAsset.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Engine/Blueprint.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Interfaces/IPluginManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AssetRegistryInterface.h"
#include "Misc/EngineVersion.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Sound/SoundBase.h"
#include "UObject/Class.h"

#define LOCTEXT_NAMESPACE "NanosAssetPack"

// Finds the Asset Pack's local requirements and their requirements
TArray<FNanosAssetPack> FNanosAssetPack::GetLocalRequirements() const
{
	const TArray<FNanosAssetPack> ProjectPacks = FindAll();
	TArray<FNanosAssetPack> Result;
	TArray<FString> Pending;
	TSet<FString> Visited = { Name };

	if (const UNanosAssetPackInfo* Info = LoadInfo())
		Pending = Info->AssetsRequirements;

	while (!Pending.IsEmpty())
	{
		const FString Requirement = Pending.Pop();

		if (Visited.Contains(Requirement))
			continue;

		Visited.Add(Requirement);

		// Requirements that aren't packs of this project come from the Vault
		const FNanosAssetPack* Pack = FindByName(ProjectPacks, Requirement);

		if (!Pack)
			continue;

		if (const UNanosAssetPackInfo* Info = Pack->LoadInfo())
			Pending.Append(Info->AssetsRequirements);

		Result.Add(*Pack);
	}

	return Result;
}

// The game ships its content as loose cooked files, so a dependency exists in game if its file does
static bool ExistsInGame(const FString& GameFolder, const FString& ContentFolder, const FString& RelativePath)
{
	const FString GamePath = FPaths::Combine(GameFolder, ContentFolder, RelativePath);
	return FPaths::FileExists(GamePath + TEXT(".uasset")) || FPaths::FileExists(GamePath + TEXT(".umap"));
}

// Why a package outside the Asset Pack won't be there in game, empty when it will (the game has it, or it's in a required pack)
static FString GetMissingProblem(const FString& DependencyName, const FString& GameFolder, const TArray<FNanosAssetPack>& ProjectPacks, const TArray<FString>& Requirements)
{
	const FString EnginePrefix = TEXT("/Engine/");
	const FString ReferencePrefix = FString::Printf(TEXT("/Game/%s/"), FNanosAssetPack::ReferenceFolder);

	if (DependencyName.StartsWith(EnginePrefix))
		return ExistsInGame(GameFolder, TEXT("Engine/Content"), DependencyName.RightChop(EnginePrefix.Len())) ? FString() : TEXT("Engine content the game doesn't have");

	if (DependencyName.StartsWith(ReferencePrefix))
		return ExistsInGame(GameFolder, FString::Printf(TEXT("NanosWorld/Content/%s"), FNanosAssetPack::ReferenceFolder), DependencyName.RightChop(ReferencePrefix.Len())) ? FString() : TEXT("nanos world content the game doesn't ship");

	if (const FNanosAssetPack* OtherPack = FNanosAssetPack::FromPackageName(ProjectPacks, DependencyName))
		return Requirements.Contains(OtherPack->Name) ? FString() : FString::Printf(TEXT("in the Asset Pack '%s', add it to this pack's requirements"), *OtherPack->Name);

	if (DependencyName.StartsWith(TEXT("/Game/")))
		return FString::Printf(TEXT("outside the Asset Pack's folders: add /Game/%s to its Unreal Folders, or ship it in another Asset Pack and add that pack to the requirements"), *NanosAssetPackUtils::GetFirstSegment(DependencyName, TEXT("/Game/")));

	// Content of an engine plugin (Water, Niagara...), shipped by the game in the same layout as the engine
	const FString Mount = NanosAssetPackUtils::GetFirstSegment(DependencyName, TEXT("/"));
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(Mount);

	if (!Plugin.IsValid() || Plugin->GetLoadedFrom() != EPluginLoadedFrom::Engine)
		return TEXT("in a plugin that isn't an Asset Pack");

	const FString PluginContent = FPaths::Combine(TEXT("Engine"), NanosAssetPackUtils::GetRelativePluginDir(Plugin.ToSharedRef(), FPaths::EngineDir()), TEXT("Content"));
	return ExistsInGame(GameFolder, PluginContent, DependencyName.RightChop(Mount.Len() + 2)) ? FString() : FString::Printf(TEXT("content of the %s plugin the game doesn't have"), *Mount);
}

// Reports references that will be missing from the installed game
TArray<FString> FNanosAssetPack::FindMissingReferences(const FString& GameFolder) const
{
	IAssetRegistry& AssetRegistry = NanosAssetPackUtils::GetAssetRegistry();
	const TArray<FString> Folders = UnrealFolders;
	TArray<FAssetData> Assets;

	for (const FString& Folder : Folders)
	{
		AssetRegistry.GetAssetsByPath(FName(GetFolderRoot(Folder)), Assets, true);

		// World Partition Levels in Content keep their actors (landscape included) in separate packages outside the Asset Pack folder, cooked into the Level's cells (a plugin keeps them inside its own mount)
		if (!bIsPluginContent)
		{
			AssetRegistry.GetAssetsByPath(FName(TEXT("/Game/__ExternalActors__/") + Folder), Assets, true);
			AssetRegistry.GetAssetsByPath(FName(TEXT("/Game/__ExternalObjects__/") + Folder), Assets, true);
		}
	}

	auto IsInPack = [this, &Folders](const FString& PackageName)
	{
		return Folders.ContainsByPredicate([this, &PackageName](const FString& Folder) { return PackageName.StartsWith(GetFolderRoot(Folder) + TEXT("/")); });
	};

	TSet<FName> PackPackages;

	for (const FAssetData& Asset : Assets)
		PackPackages.Add(Asset.PackageName);

	const TArray<FNanosAssetPack> ProjectPacks = FindAll();
	const UNanosAssetPackInfo* Info = LoadInfo();
	const TArray<FString> Requirements = Info ? Info->AssetsRequirements : TArray<FString>();

	TArray<FString> Missing;
	TSet<FName> Reported;

	for (const FName& PackPackage : PackPackages)
	{
		TArray<FName> Dependencies;

		// Editor-only references (icons, previews) are not cooked
		AssetRegistry.GetDependencies(PackPackage, Dependencies, UE::AssetRegistry::EDependencyCategory::Package, UE::AssetRegistry::EDependencyQuery::Game);

		for (const FName& Dependency : Dependencies)
		{
			const FString DependencyName = Dependency.ToString();

			if (Reported.Contains(Dependency) || PackPackages.Contains(Dependency) || IsInPack(DependencyName) || DependencyName.StartsWith(TEXT("/Script/")))
				continue;

			const FString Problem = GetMissingProblem(DependencyName, GameFolder, ProjectPacks, Requirements);

			if (Problem.IsEmpty())
				continue;

			Missing.Add(FString::Printf(TEXT("%s (%s, used by %s)"), *DependencyName, *Problem, *PackPackage.ToString()));
			Reported.Add(Dependency);
		}
	}

	return Missing;
}

// Assets.toml category of an asset class, or nullptr if scripts don't reference it
static const TCHAR* GetCategory(const FAssetData& Asset)
{
	const UClass* Class = Asset.GetClass();

	if (!Class)
		return nullptr;

	if (Class->IsChildOf<UWorld>())
		return NanosAssetCategory::Maps;

	if (Class->IsChildOf<UStaticMesh>())
		return NanosAssetCategory::StaticMeshes;

	if (Class->IsChildOf<USkeletalMesh>())
		return NanosAssetCategory::SkeletalMeshes;

	if (Class->IsChildOf<USoundBase>())
		return NanosAssetCategory::Sounds;

	if (Class->IsChildOf<UAnimationAsset>())
		return NanosAssetCategory::Animations;

	if (Class->IsChildOf<UMaterialInterface>())
		return NanosAssetCategory::Materials;

	if (Class->IsChildOf<UBlueprint>())
		return NanosAssetCategory::Blueprints;

	// Niagara and Cascade, matched by name to avoid depending on their modules
	const FString ClassName = Class->GetName();

	if (ClassName == TEXT("NiagaraSystem") || ClassName == TEXT("ParticleSystem"))
		return NanosAssetCategory::Particles;

	return nullptr;
}

// Lists the shipped assets that scripts can reference
TArray<FNanosPackAsset> FNanosAssetPack::GetShippedAssets() const
{
	TArray<FNanosPackAsset> Assets;

	for (const FString& Folder : UnrealFolders)
	{
		TArray<FAssetData> FolderAssets;
		NanosAssetPackUtils::GetAssetRegistry().GetAssetsByPath(FName(GetFolderRoot(Folder)), FolderAssets, true);

		for (const FAssetData& Asset : FolderAssets)
		{
			const TCHAR* Category = GetCategory(Asset);

			if (!Category)
				continue;

			FNanosPackAsset& Item = Assets.AddDefaulted_GetRef();
			Item.PackageName = Asset.PackageName.ToString();
			Item.Category = Category;

			// With unreal_folders, paths start at the asset's Unreal folder (for plugins the game adds the Content folder itself)
			Item.Path = Folder + Item.PackageName.RightChop(GetFolderRoot(Folder).Len());
		}
	}

	Assets.Sort([](const FNanosPackAsset& A, const FNanosPackAsset& B) { return A.PackageName < B.PackageName; });

	// Keys must be unique in the whole pack, a repeated name gets a numbered suffix
	TSet<FString> UsedKeys;

	for (FNanosPackAsset& Asset : Assets)
	{
		const FString BaseKey = FPackageName::GetShortName(Asset.PackageName);
		Asset.Key = BaseKey;

		for (int32 Suffix = 2; UsedKeys.Contains(Asset.Key); Suffix++)
			Asset.Key = FString::Printf(TEXT("%s_%d"), *BaseKey, Suffix);

		UsedKeys.Add(Asset.Key);
	}

	return Assets;
}

// Writes the Asset Pack's metadata and shipped assets to Assets.toml
FString FNanosAssetPack::BuildAssetsToml(const TArray<FNanosPackAsset>& Assets) const
{
	const UNanosAssetPackInfo* Info = LoadInfo();

	FString Toml = NanosToml::Meta(Info && !Info->Title.IsEmpty() ? Info->Title : Name, Info ? Info->Author : FString(), Info ? Info->Version : FString());
	Toml += TEXT("# asset pack configurations\n[asset_pack]\n");
	Toml += TEXT("    assets_requirements = ") + NanosToml::StringArray(Info ? Info->AssetsRequirements : TArray<FString>(), TEXT("        ")) + TEXT("\n\n");
	Toml += TEXT("# unreal engine configurations\n[unreal]\n");
	Toml += TEXT("    unreal_folders = ") + NanosToml::StringArray(UnrealFolders, TEXT("        ")) + TEXT("\n");
	Toml += TEXT("    unreal_version =        ") + NanosToml::String(FEngineVersion::Current().ToString(EVersionComponent::Patch)) + TEXT("\n");
	Toml += FString::Printf(TEXT("    is_plugin_content =     %s\n\n"), bIsPluginContent ? TEXT("true") : TEXT("false"));
	Toml += TEXT("# assets files\n[assets]\n");

	for (const TCHAR* Category : NanosAssetCategory::All)
	{
		// Every category is written, even empty, as the server adds the missing ones with a warning
		Toml += FString::Printf(TEXT("    [assets.%s]\n"), Category);

		for (const FNanosPackAsset& Asset : Assets)
		{
			if (FCString::Strcmp(Asset.Category, Category) == 0)
				Toml += TEXT("        ") + NanosToml::Key(Asset.Key) + TEXT(" = ") + NanosToml::String(Asset.Path) + TEXT("\n");
		}
	}

	return Toml;
}

#undef LOCTEXT_NAMESPACE
