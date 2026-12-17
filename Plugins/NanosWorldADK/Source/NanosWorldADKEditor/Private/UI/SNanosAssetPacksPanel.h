#pragma once

#include "CoreMinimal.h"
#include "AssetPacks/NanosAssetPack.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"

struct FAssetData;

// Lists the project's Asset Packs, with shortcuts to browse, edit and find them installed in the game
class SNanosAssetPacksPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SNanosAssetPacksPanel) {}
	SLATE_END_ARGS()

	static const FName TabName;

	void Construct(const FArguments& InArgs);
	virtual ~SNanosAssetPacksPanel() override;

	// Installed folder of an Asset Pack in the game, empty when it was never played or the game wasn't found
	FString GetInstalledFolder(const FNanosAssetPack& Pack) const;

	// Problems with an Asset Pack's folders: Unreal Folders that can't be shipped, and folders other Asset Packs ship too
	TArray<FString> GetFolderWarnings(const FNanosAssetPack& Pack) const;

private:
	void Refresh();
	void OnAssetChanged(const FAssetData& Asset);
	void OnAssetRenamed(const FAssetData& Asset, const FString& OldObjectPath);
	TSharedRef<ITableRow> OnGenerateRow(TSharedPtr<FNanosAssetPack> Pack, const TSharedRef<STableViewBase>& OwnerTable);

	TArray<TSharedPtr<FNanosAssetPack>> Packs;
	TSharedPtr<SListView<TSharedPtr<FNanosAssetPack>>> ListView;
	FString GameFolder;

	// Folders shipped by more than one Asset Pack, with those Asset Packs' names
	TMap<FString, TArray<FString>> SharedFolders;
};
