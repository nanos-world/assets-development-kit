#include "Menus/NanosFolderMenu.h"
#include "AssetPacks/NanosAssetPack.h"
#include "UI/SNanosNewAssetPackWizard.h"
#include "ContentBrowserMenuContexts.h"
#include "Framework/Commands/UIAction.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "Styling/AppStyle.h"
#include "Textures/SlateIcon.h"
#include "ToolMenus.h"

#define LOCTEXT_NAMESPACE "NanosWorldADKEditor"

// Asset Pack actions in the Content Browser folder menu
namespace NanosFolderMenu
{
	// Registers the Asset Pack actions for a top-level Content folder or a content plugin's root
	void Register()
	{
		// Right-click a top-level Content folder or a content plugin's root: make an Asset Pack with it, or add it to an existing pack
		UToolMenu* FolderMenu = UToolMenus::Get()->ExtendMenu(TEXT("ContentBrowser.FolderContextMenu"));
		FolderMenu->AddDynamicSection(TEXT("NanosWorld"), FNewToolMenuDelegate::CreateLambda([](UToolMenu* Menu)
		{
			const UContentBrowserFolderContext* Context = Menu->FindContext<UContentBrowserFolderContext>();

			if (!Context || Context->GetSelectedPackagePaths().Num() != 1)
				return;

			const FString Path = Context->GetSelectedPackagePaths()[0];
			const bool bIsPlugin = !Path.StartsWith(TEXT("/Game/"));
			const FString Folder = FPaths::GetCleanFilename(Path);

			if (FNanosAssetPack::GetTopLevelRoot(Path) != Path || !FNanosAssetPack::ValidateFolderName(Folder, bIsPlugin).IsEmpty())
				return;

			// Packs of the same kind (Content folders or plugins), split by whether they ship this folder already
			TArray<FNanosAssetPack> Others;
			bool bShipped = false;

			for (FNanosAssetPack& Pack : FNanosAssetPack::FindAll())
			{
				const bool bShips = Pack.UnrealFolders.ContainsByPredicate([&Pack, &Path](const FString& Other) { return Pack.GetFolderRoot(Other).Equals(Path, ESearchCase::IgnoreCase); });
				bShipped |= bShips;

				if (!bShips && Pack.bIsPluginContent == bIsPlugin)
					Others.Add(MoveTemp(Pack));
			}

			FToolMenuSection& FolderSection = Menu->AddSection(TEXT("NanosWorld"), LOCTEXT("NanosWorldSection", "nanos world"));

			if (!bShipped)
				FolderSection.AddMenuEntry(TEXT("MakeAssetPack"), LOCTEXT("MakeAssetPack", "Make Asset Pack"), LOCTEXT("MakeAssetPackTooltip", "Creates an Asset Pack shipping this folder, so it can be played in nanos world and published"), FSlateIcon(FAppStyle::GetAppStyleSetName(), TEXT("Icons.Plus")), FUIAction(FExecuteAction::CreateLambda([Path]() { SNanosNewAssetPackWizard::Open(Path); })));

			if (Others.IsEmpty())
				return;

			FolderSection.AddSubMenu(TEXT("AddToAssetPack"), LOCTEXT("AddToAssetPack", "Add to Asset Pack"), LOCTEXT("AddToAssetPackTooltip", "Adds this folder to an existing Asset Pack's Unreal Folders, for content only that pack uses"), FNewToolMenuDelegate::CreateLambda([Others, Path](UToolMenu* SubMenu)
			{
				FToolMenuSection& PacksSection = SubMenu->AddSection(TEXT("Packs"));

				for (const FNanosAssetPack& Pack : Others)
				{
					PacksSection.AddMenuEntry(FName(Pack.Name), FText::FromString(Pack.Name), FText::FromString(Pack.Title), FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([Pack, Path]()
					{
						if (!Pack.AddFolder(Path))
							FMessageDialog::Open(EAppMsgType::Ok, FText::Format(LOCTEXT("AddFailed", "Could not add {0} to the Unreal Folders of {1}"), FText::FromString(Path), FText::FromString(Pack.Name)));
					})));
				}
			}), false, FSlateIcon(FAppStyle::GetAppStyleSetName(), TEXT("Icons.Import")));
		}));
	}
}

#undef LOCTEXT_NAMESPACE
