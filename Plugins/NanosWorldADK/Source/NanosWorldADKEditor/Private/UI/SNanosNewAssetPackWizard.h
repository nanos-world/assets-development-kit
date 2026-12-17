#pragma once

#include "CoreMinimal.h"
#include "AssetPacks/NanosAssetPack.h"
#include "Widgets/SCompoundWidget.h"

class SVerticalBox;

// Creates a new Asset Pack: its name, and the folders it ships, new or existing
class SNanosNewAssetPackWizard : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SNanosNewAssetPackWizard) {}
		SLATE_ARGUMENT(FString, ExistingRoot)
	SLATE_END_ARGS()

	// Opens the wizard in its own window, starting with an existing folder or plugin when its root is given (/Game/MyPack or /MyPack)
	static void Open(const FString& ExistingRoot = FString());

	void Construct(const FArguments& InArgs);

private:
	void OnTitleChanged(const FText& Text);
	void RebuildFolderRows();
	TSharedRef<SWidget> MakeExistingFoldersMenu();
	FText GetFolderStatus(int32 Index) const;
	FText GetError() const;
	FReply OnCreate();
	void CloseWindow();

	FString Title;
	FString PackName;
	FString Author;
	bool bIsPluginContent = false;
	bool bStarterMap = true;

	// Folder or plugin names, new or existing; the first one holds the starter map
	TArray<FString> Folders;

	// Started from a folder, so the kind and the first folder are fixed
	bool bFromExistingFolder = false;

	// Pack name and first folder follow the title until edited by hand
	bool bPackNameEdited = false;
	bool bFirstFolderEdited = false;

	// The project's packs when the wizard opened, as the Slate bindings below validate every frame
	TArray<FNanosAssetPack> ProjectPacks;

	TSharedPtr<SVerticalBox> FolderRows;
	FText CreateError;
};
