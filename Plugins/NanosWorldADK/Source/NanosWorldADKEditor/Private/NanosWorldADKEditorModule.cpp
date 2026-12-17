#include "Menus/NanosActorMenu.h"
#include "AssetPacks/NanosAssetPack.h"
#include "NanosWorldADK.h"
#include "Menus/NanosFolderMenu.h"
#include "MapPackages/NanosMapPackage.h"
#include "Play/NanosPlaySession.h"
#include "UI/NanosWorldADKStyle.h"
#include "UI/NanosWorldToolbar.h"
#include "UI/SNanosAssetPacksPanel.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Commands/UIAction.h"
#include "Framework/Docking/TabManager.h"
#include "IAssetTools.h"
#include "ISettingsModule.h"
#include "Misc/NamePermissionList.h"
#include "Modules/ModuleInterface.h"
#include "Modules/ModuleManager.h"
#include "Styling/AppStyle.h"
#include "Textures/SlateIcon.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"

#define LOCTEXT_NAMESPACE "NanosWorldADKEditor"

class FNanosWorldADKEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		PlaySession = MakeUnique<FNanosPlaySession>();
		FNanosWorldADKStyle::Initialize();
		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FNanosWorldADKEditorModule::RegisterMenus));

		// Mods only reference nanos world's and the engine's content, the game always uses its own copy, so an edit there would only exist in the editor (this also keeps the Basic map unchanged)
		IAssetTools::Get().GetWritableFolderPermissionList()->AddDenyListItem(PermissionOwner, FString::Printf(TEXT("/Game/%s/"), FNanosAssetPack::ReferenceFolder));
		IAssetTools::Get().GetWritableFolderPermissionList()->AddDenyListItem(PermissionOwner, TEXT("/Engine/"));

		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(SNanosAssetPacksPanel::TabName, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&)
		{
			return SNew(SDockTab).TabRole(ETabRole::NomadTab)[SNew(SNanosAssetPacksPanel)];
		}))
		.SetDisplayName(LOCTEXT("AssetPacksTab", "nanos world Asset Packs"))
		.SetIcon(FSlateIcon(FNanosWorldADKStyle::Get().GetStyleSetName(), FNanosWorldADKStyle::IconBrush))
		.SetMenuType(ETabSpawnerMenuType::Hidden);

		FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().OnAssetAdded().AddRaw(this, &FNanosWorldADKEditorModule::OnAssetAdded);
	}

	virtual void ShutdownModule() override
	{
		if (FAssetRegistryModule* AssetRegistryModule = FModuleManager::GetModulePtr<FAssetRegistryModule>(TEXT("AssetRegistry")))
			AssetRegistryModule->Get().OnAssetAdded().RemoveAll(this);

		if (FSlateApplication::IsInitialized())
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(SNanosAssetPacksPanel::TabName);

		if (FModuleManager::Get().IsModuleLoaded(TEXT("AssetTools")))
			IAssetTools::Get().GetWritableFolderPermissionList()->UnregisterOwner(PermissionOwner);

		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
		FNanosWorldADKStyle::Shutdown();
		PlaySession.Reset();
	}

private:
	static inline const FName PermissionOwner = TEXT("NanosWorldADK");

	// A Level created (or duplicated) in an Asset Pack gets its Map Package listed in the Asset Pack Info
	void OnAssetAdded(const FAssetData& Asset)
	{
		// The startup scan reports every existing asset as added
		if (FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().IsLoadingAssets() || Asset.AssetClassPath != UWorld::StaticClass()->GetClassPathName())
			return;

		const FString LevelPackageName = Asset.PackageName.ToString();

		// Saving another package while the Level is being saved isn't safe, so it waits for the next tick
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([LevelPackageName](float)
		{
			const TArray<FNanosAssetPack> ProjectPacks = FNanosAssetPack::FindAll();

			if (const FNanosAssetPack* Pack = FNanosAssetPack::FromPackageName(ProjectPacks, LevelPackageName))
				FNanosMapPackage::AddEntry(*Pack, LevelPackageName, true);

			return false;
		}));
	}

	void RegisterMenus()
	{
		FToolMenuOwnerScoped OwnerScoped(this);

		const FUIAction SettingsAction(FExecuteAction::CreateLambda([]()
		{
			FModuleManager::LoadModuleChecked<ISettingsModule>(TEXT("Settings")).ShowViewer(TEXT("Editor"), TEXT("Plugins"), TEXT("NanosWorldADK"));
		}));

		// Options dropdown of the toolbar group, other nanos world plugins (e.g. Forge) can add their own sections to it
		UToolMenu* OptionsMenu = UToolMenus::Get()->RegisterMenu(FNanosWorldADK::OptionsMenuName);
		FToolMenuSection& OptionsSection = OptionsMenu->FindOrAddSection(TEXT("ADK"), LOCTEXT("ADKSection", "nanos world ADK"));
		OptionsSection.AddMenuEntry(TEXT("AssetPacks"), LOCTEXT("AssetPacks", "Asset Packs"), LOCTEXT("AssetPacksTooltip", "Lists the project's Asset Packs"), FSlateIcon(FAppStyle::GetAppStyleSetName(), TEXT("ContentBrowser.TabIcon")), FUIAction(FExecuteAction::CreateLambda([]() { FGlobalTabmanager::Get()->TryInvokeTab(SNanosAssetPacksPanel::TabName); })));
		OptionsSection.AddMenuEntry(TEXT("Settings"), LOCTEXT("Settings", "Settings..."), LOCTEXT("SettingsTooltip", "Game folder, Steam app, server port and game-mode"), FSlateIcon(FAppStyle::GetAppStyleSetName(), TEXT("Icons.Settings")), SettingsAction);

		// One widget, so the logo and the buttons share a backplate of our own color
		UToolMenu* Toolbar = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.LevelEditorToolBar.PlayToolBar"));
		Toolbar->FindOrAddSection(TEXT("NanosWorld")).AddEntry(FToolMenuEntry::InitWidget(TEXT("NanosWorldToolbar"), NanosWorldToolbar::MakeToolbarWidget(*PlaySession, FNanosWorldADK::OptionsMenuName), FText::GetEmpty(), true, false));

		NanosFolderMenu::Register();
		NanosActorMenu::Register();
	}

	TUniquePtr<FNanosPlaySession> PlaySession;
};

IMPLEMENT_MODULE(FNanosWorldADKEditorModule, NanosWorldADKEditor)

#undef LOCTEXT_NAMESPACE
