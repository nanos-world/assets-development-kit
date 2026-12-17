#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Engine/World.h"
#include "NanosAssetPackInfo.generated.h"

// Settings of the Map Package generated for one Level of the Asset Pack
USTRUCT()
struct NANOSWORLDADKEDITOR_API FNanosMapPackageSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Map Package")
	TSoftObjectPtr<UWorld> Level;

	/** Package name used by the server and the Store, e.g. medieval-village */
	UPROPERTY(EditAnywhere, Category = "Map Package")
	FString PackageName;

	/** Display name in the Vault and the Store. Empty uses the Level's name */
	UPROPERTY(EditAnywhere, Category = "Map Package")
	FString Title;

	/** Game-modes this map is made for, e.g. sandbox */
	UPROPERTY(EditAnywhere, Category = "Map Package")
	TArray<FString> CompatibleGameModes;

	/** Enables buoyancy on Actors, only for maps using the Water plugin */
	UPROPERTY(EditAnywhere, Category = "Map Package")
	bool bEnableWaterBuoyancy = false;

	/** Values scripts read through Server.GetMapConfig(), written as strings */
	UPROPERTY(EditAnywhere, Category = "Map Package")
	TMap<FString, FString> CustomData;
};

// An Asset Pack: the folders it ships and what goes into its Assets.toml and Map Packages
UCLASS(meta = (DisplayName = "nanos world Asset Pack Info"))
class NANOSWORLDADKEDITOR_API UNanosAssetPackInfo : public UObject
{
	GENERATED_BODY()

public:
	/** Name used by scripts, the server and the Store (lowercase letters, numbers and dashes), e.g. my-map-assets. The Asset Pack Info is renamed after it, in /Game/AssetPackInfo */
	UPROPERTY(EditAnywhere, AssetRegistrySearchable, Category = "Asset Pack")
	FString AssetPackName;

	/** Display name in the Vault and the Store */
	UPROPERTY(EditAnywhere, AssetRegistrySearchable, Category = "Asset Pack")
	FString Title;

	UPROPERTY(EditAnywhere, AssetRegistrySearchable, Category = "Asset Pack")
	FString Author;

	/** Semantic Versioning (e.g. 1.2.0), bump it before uploading a new version to the Store */
	UPROPERTY(EditAnywhere, AssetRegistrySearchable, Category = "Asset Pack")
	FString Version = TEXT("1.0.0");

	/** Other Asset Packs this one uses (their Asset Pack names), loaded before it */
	UPROPERTY(EditAnywhere, Category = "Asset Pack")
	TArray<FString> AssetsRequirements;

	/** Top-level folders the Asset Pack ships, all Content folders (/Game/MyMapAssets) or all content plugins (/MyPlugin). Content shared by several Asset Packs is better as its own Asset Pack in the requirements: two Asset Packs shipping the same folder can't run on the same server */
	UPROPERTY(EditAnywhere, Category = "Asset Pack")
	TArray<FString> UnrealFolders;

	/** One Map Package is generated per entry. New Levels of the Asset Pack, and Levels played, are added automatically; remove an entry for a Level that shouldn't be a map */
	UPROPERTY(EditAnywhere, Category = "Map Packages")
	TArray<FNanosMapPackageSettings> MapPackages;

	// Only the editor uses it, it's never cooked into the Asset Pack
	virtual bool IsEditorOnly() const override { return true; }

	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
};
