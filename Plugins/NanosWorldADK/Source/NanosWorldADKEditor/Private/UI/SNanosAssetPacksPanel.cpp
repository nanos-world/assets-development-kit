#include "UI/SNanosAssetPacksPanel.h"
#include "AssetPacks/NanosAssetPackInfo.h"
#include "Play/NanosGameLocator.h"
#include "MapPackages/NanosMapPackage.h"
#include "Play/NanosInstaller.h"
#include "Play/NanosPlaySession.h"
#include "Thumbnails/NanosThumbnails.h"
#include "NanosWorldADKSettings.h"
#include "UI/SNanosNewAssetPackWizard.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "ContentBrowserModule.h"
#include "Editor.h"
#include "Framework/Notifications/NotificationManager.h"
#include "IContentBrowserSingleton.h"
#include "Misc/Paths.h"
#include "Styling/AppStyle.h"
#include "Styling/StyleColors.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SHeaderRow.h"

#define LOCTEXT_NAMESPACE "SNanosAssetPacksPanel"

const FName SNanosAssetPacksPanel::TabName = TEXT("NanosWorldAssetPacks");

namespace NanosAssetPacksColumns
{
	static const FName Name = TEXT("Name");
	static const FName Title = TEXT("Title");
	static const FName Version = TEXT("Version");
	static const FName Folder = TEXT("Folder");
	static const FName MapPackages = TEXT("MapPackages");
	static const FName Installed = TEXT("Installed");
	static const FName Actions = TEXT("Actions");
}

class SNanosAssetPackRow : public SMultiColumnTableRow<TSharedPtr<FNanosAssetPack>>
{
public:
	SLATE_BEGIN_ARGS(SNanosAssetPackRow) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, const TSharedRef<STableViewBase>& OwnerTable, TSharedPtr<FNanosAssetPack> InPack, TSharedPtr<SNanosAssetPacksPanel> InPanel)
	{
		Pack = InPack;
		Panel = InPanel;
		SMultiColumnTableRow::Construct(FSuperRowType::FArguments().Padding(FMargin(0.0f, 2.0f)), OwnerTable);
	}

	virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& Column) override
	{
		using namespace NanosAssetPacksColumns;

		if (Column == Name)
			return Text(FText::FromString(Pack->Name));

		if (Column == Title)
			return Text(FText::FromString(Pack->Title));

		if (Column == Version)
			return Text(FText::FromString(Pack->Version));

		if (Column == Folder)
		{
			const FString Folders = FString::Join(Pack->UnrealFolders, TEXT(", "));
			const TArray<FString> Warnings = Panel.IsValid() ? Panel.Pin()->GetFolderWarnings(*Pack) : TArray<FString>();

			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.0f, 0.0f, 0.0f, 0.0f)
				[
					SNew(SImage)
					.Image(FAppStyle::Get().GetBrush(TEXT("Icons.Warning")))
					.ColorAndOpacity(FStyleColors::Warning)
					.ToolTipText(FText::FromString(FString::Join(Warnings, TEXT("\n"))))
					.Visibility(Warnings.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible)
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f)
				[
					Text(Pack->bIsPluginContent ? FText::Format(LOCTEXT("PluginFolders", "{0} (plugin)"), FText::FromString(Folders)) : FText::FromString(Folders))
				];
		}

		if (Column == MapPackages)
		{
			TArray<FString> Names;

			for (const FNanosMapPackage& MapPackage : FNanosMapPackage::GetForPack(*Pack))
				Names.Add(MapPackage.Name);

			return Text(Names.IsEmpty() ? LOCTEXT("None", "-") : FText::FromString(FString::Join(Names, TEXT(", "))));
		}

		if (Column == Installed)
		{
			const FString InstalledFolder = Panel.IsValid() ? Panel.Pin()->GetInstalledFolder(*Pack) : FString();
			return Text(InstalledFolder.IsEmpty() ? LOCTEXT("None", "-") : LOCTEXT("Yes", "Yes"));
		}

		const FString InstalledFolder = Panel.IsValid() ? Panel.Pin()->GetInstalledFolder(*Pack) : FString();

		const auto CanStart = []() { return FNanosPlaySession::Get().CanStart(); };

		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f, 0.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("Play", "Play"))
				.ToolTipText(LOCTEXT("PlayTooltip", "Cooks the Asset Pack and plays it in nanos world: on the open Level when it's one of the Asset Pack's, else on its first Level, else on the fallback map with the Asset Pack loaded"))
				.IsEnabled_Lambda(CanStart)
				.OnClicked_Lambda([this]() { FNanosPlaySession::Get().PlayPack(*Pack); return FReply::Handled(); })
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f, 0.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("Cook", "Cook & Install"))
				.ToolTipText(LOCTEXT("CookTooltip", "Cooks the Asset Pack (and its local requirements) and installs it in the game's Server/Assets, without starting anything"))
				.IsEnabled_Lambda(CanStart)
				.OnClicked_Lambda([this]() { FNanosPlaySession::Get().CookPack(*Pack); return FReply::Handled(); })
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f, 0.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("Thumbnails", "Regenerate Thumbnails"))
				.ToolTipText(LOCTEXT("ThumbnailsTooltip", "Renders every thumbnail of the installed Asset Pack again, without cooking (new or changed assets are already rendered on each install)"))
				.IsEnabled_Lambda([CanStart, bInstalled = !InstalledFolder.IsEmpty()]() { return bInstalled && CanStart() && GetDefault<UNanosWorldADKSettings>()->bGenerateThumbnails; })
				.OnClicked_Lambda([this, InstalledFolder]()
				{
					const TArray<FString> Failed = NanosThumbnails::Install(Pack->GetShippedAssets(), InstalledFolder, true);

					FNotificationInfo Info(Failed.IsEmpty()
						? FText::Format(LOCTEXT("ThumbnailsDone", "{0}'s thumbnails are rendered again"), FText::FromString(Pack->Name))
						: FText::Format(LOCTEXT("ThumbnailsFailed", "Could not render the thumbnails of: {0}"), FText::FromString(FString::Join(Failed, TEXT(", ")))));

					Info.ExpireDuration = Failed.IsEmpty() ? 4.0f : 10.0f;
					FSlateNotificationManager::Get().AddNotification(Info);
					return FReply::Handled();
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f, 0.0f)
			[
				Button(LOCTEXT("Browse", "Browse"), LOCTEXT("BrowseTooltip", "Selects the Asset Pack's folders in the Content Browser"), [this]()
				{
					TArray<FString> Roots;

					for (const FString& UnrealFolder : Pack->UnrealFolders)
						Roots.Add(Pack->GetFolderRoot(UnrealFolder));

					FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser")).Get().SyncBrowserToFolders(Roots);
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f, 0.0f)
			[
				Button(LOCTEXT("Edit", "Edit"), LOCTEXT("EditTooltip", "Edits the Asset Pack's title, author, version, requirements, Unreal Folders and Map Packages"), [this]()
				{
					if (UNanosAssetPackInfo* Info = Pack->LoadInfo())
						GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(Info);
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f, 0.0f)
			[
				Button(LOCTEXT("ShowInstalled", "Show installed"), LOCTEXT("ShowInstalledTooltip", "Opens the cooked Asset Pack in the game's Server/Assets"), [InstalledFolder]()
				{
					FPlatformProcess::ExploreFolder(*InstalledFolder);
				}, !InstalledFolder.IsEmpty())
			];
	}

private:
	static TSharedRef<SWidget> Text(const FText& Value)
	{
		return SNew(SBox).VAlign(VAlign_Center).Padding(4.0f, 0.0f)
			[
				SNew(STextBlock).Text(Value)
			];
	}

	static TSharedRef<SWidget> Button(const FText& Label, const FText& Tooltip, TFunction<void()> OnClicked, bool bEnabled = true)
	{
		return SNew(SButton)
			.Text(Label)
			.ToolTipText(Tooltip)
			.IsEnabled(bEnabled)
			.OnClicked_Lambda([OnClicked]() { OnClicked(); return FReply::Handled(); });
	}

	TSharedPtr<FNanosAssetPack> Pack;
	TWeakPtr<SNanosAssetPacksPanel> Panel;
};

void SNanosAssetPacksPanel::Construct(const FArguments& InArgs)
{
	using namespace NanosAssetPacksColumns;

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(8.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton)
				.ButtonStyle(FAppStyle::Get(), TEXT("PrimaryButton"))
				.Text(LOCTEXT("New", "New Asset Pack"))
				.OnClicked_Lambda([]() { SNanosNewAssetPackWizard::Open(); return FReply::Handled(); })
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(8.0f, 0.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("Refresh", "Refresh"))
				.ToolTipText(LOCTEXT("RefreshTooltip", "Finds the game again and refreshes what is installed"))
				.OnClicked_Lambda([this]() { Refresh(); return FReply::Handled(); })
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.0f)
		[
			SAssignNew(ListView, SListView<TSharedPtr<FNanosAssetPack>>)
			.ListItemsSource(&Packs)
			.OnGenerateRow(this, &SNanosAssetPacksPanel::OnGenerateRow)
			.SelectionMode(ESelectionMode::None)
			.HeaderRow
			(
				SNew(SHeaderRow)
				+ SHeaderRow::Column(Name).DefaultLabel(LOCTEXT("NameColumn", "Asset Pack")).FillWidth(0.14f)
				+ SHeaderRow::Column(Title).DefaultLabel(LOCTEXT("TitleColumn", "Title")).FillWidth(0.12f)
				+ SHeaderRow::Column(Version).DefaultLabel(LOCTEXT("VersionColumn", "Version")).FillWidth(0.06f)
				+ SHeaderRow::Column(Folder).DefaultLabel(LOCTEXT("FolderColumn", "Unreal folders")).FillWidth(0.12f)
				+ SHeaderRow::Column(MapPackages).DefaultLabel(LOCTEXT("MapPackagesColumn", "Map Packages")).FillWidth(0.14f)
				+ SHeaderRow::Column(Installed).DefaultLabel(LOCTEXT("InstalledColumn", "Installed")).FillWidth(0.06f)
				+ SHeaderRow::Column(Actions).DefaultLabel(FText::GetEmpty()).FillWidth(0.36f)
			)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8.0f)
		[
			SNew(STextBlock)
			.Visibility_Lambda([this]() { return Packs.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; })
			.Text(LOCTEXT("Empty", "No Asset Packs yet. Create one, or right-click a folder in Content and choose Make Asset Pack"))
		]
	];

	IAssetRegistry& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	AssetRegistry.OnAssetAdded().AddSP(this, &SNanosAssetPacksPanel::OnAssetChanged);
	AssetRegistry.OnAssetRemoved().AddSP(this, &SNanosAssetPacksPanel::OnAssetChanged);
	AssetRegistry.OnAssetUpdated().AddSP(this, &SNanosAssetPacksPanel::OnAssetChanged);
	AssetRegistry.OnAssetRenamed().AddSP(this, &SNanosAssetPacksPanel::OnAssetRenamed);

	// The Installed column and Show installed change once an Asset Pack is installed; bound weakly, so the session never calls a closed panel
	FNanosPlaySession::Get().OnPacksInstalled.AddSP(this, &SNanosAssetPacksPanel::Refresh);

	Refresh();
}

SNanosAssetPacksPanel::~SNanosAssetPacksPanel()
{

	if (FAssetRegistryModule* AssetRegistryModule = FModuleManager::GetModulePtr<FAssetRegistryModule>(TEXT("AssetRegistry")))
	{
		IAssetRegistry& AssetRegistry = AssetRegistryModule->Get();
		AssetRegistry.OnAssetAdded().RemoveAll(this);
		AssetRegistry.OnAssetRemoved().RemoveAll(this);
		AssetRegistry.OnAssetUpdated().RemoveAll(this);
		AssetRegistry.OnAssetRenamed().RemoveAll(this);
	}
}

FString SNanosAssetPacksPanel::GetInstalledFolder(const FNanosAssetPack& Pack) const
{
	return NanosInstaller::FindInstalledPack(GameFolder, Pack.Name);
}

TArray<FString> SNanosAssetPacksPanel::GetFolderWarnings(const FNanosAssetPack& Pack) const
{
	TArray<FString> Warnings = Pack.ValidateFolders();

	for (const FString& Folder : Pack.UnrealFolders)
	{
		if (!Pack.bIsPluginContent && !FNanosAssetPack::FolderExists(Folder, false))
			Warnings.Add(FText::Format(LOCTEXT("EmptyFolder", "{0} has no assets yet (Unreal doesn't keep empty folders), it's shipped empty"), FText::FromString(Pack.GetFolderRoot(Folder))).ToString());

		if (const TArray<FString>* Owners = SharedFolders.Find(Folder))
		{
			const FString OtherOwners = FString::Join(Owners->FilterByPredicate([&Pack](const FString& Name) { return Name != Pack.Name; }), TEXT(", "));
			Warnings.Add(FText::Format(LOCTEXT("SharedFolder", "{0} is also shipped by {1}: these Asset Packs can't run on the same server. Keep it in one Asset Pack, or make it its own Asset Pack and add it to the requirements"), FText::FromString(Folder), FText::FromString(OtherOwners)).ToString());
		}
	}

	return Warnings;
}

void SNanosAssetPacksPanel::Refresh()
{
	GameFolder = NanosGameLocator::FindGameFolder(GetDefault<UNanosWorldADKSettings>()->SteamApp);
	SharedFolders = FNanosAssetPack::FindSharedFolders();
	Packs.Reset();

	for (FNanosAssetPack& Pack : FNanosAssetPack::FindAll())
		Packs.Add(MakeShared<FNanosAssetPack>(MoveTemp(Pack)));

	if (ListView.IsValid())
		ListView->RequestListRefresh();
}

void SNanosAssetPacksPanel::OnAssetChanged(const FAssetData& Asset)
{
	if (Asset.AssetClassPath == UNanosAssetPackInfo::StaticClass()->GetClassPathName())
		Refresh();
}

void SNanosAssetPacksPanel::OnAssetRenamed(const FAssetData& Asset, const FString& OldObjectPath)
{
	OnAssetChanged(Asset);
}

TSharedRef<ITableRow> SNanosAssetPacksPanel::OnGenerateRow(TSharedPtr<FNanosAssetPack> Pack, const TSharedRef<STableViewBase>& OwnerTable)
{
	return SNew(SNanosAssetPackRow, OwnerTable, Pack, SharedThis(this));
}

#undef LOCTEXT_NAMESPACE
