#pragma once

#include "AssetDefinitionDefault.h"
#include "AssetPacks/NanosAssetPackInfo.h"
#include "AssetDefinition_NanosAssetPackInfo.generated.h"

// How the Asset Pack Info shows up in the Content Browser, double-click edits it in the Details panel
UCLASS()
class UAssetDefinition_NanosAssetPackInfo : public UAssetDefinitionDefault
{
	GENERATED_BODY()

public:
	virtual FText GetAssetDisplayName() const override { return NSLOCTEXT("NanosWorldADK", "AssetPackInfo", "nanos world Asset Pack Info"); }
	virtual FLinearColor GetAssetColor() const override { return FLinearColor(FColor(255, 196, 0)); }
	virtual TSoftClassPtr<UObject> GetAssetClass() const override { return UNanosAssetPackInfo::StaticClass(); }

	virtual TConstArrayView<FAssetCategoryPath> GetAssetCategories() const override
	{
		static const FAssetCategoryPath Categories[] = { EAssetCategoryPaths::Misc };
		return Categories;
	}
};
