#include "UI/SNanosNewAssetPackWizard.h"
#include "AssetPacks/NanosAssetPack.h"
#include "NanosWorldADKSettings.h"
#include "ContentBrowserModule.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/FileManager.h"
#include "IContentBrowserSingleton.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Styling/AppStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SNanosNewAssetPackWizard"

void SNanosNewAssetPackWizard::Open(const FString& ExistingRoot)
{
	const FText WindowTitle = ExistingRoot.IsEmpty() ? LOCTEXT("NewTitle", "New Asset Pack") : FText::Format(LOCTEXT("MakeTitle", "New Asset Pack with {0}"), FText::FromString(ExistingRoot));

	TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(WindowTitle)
		.SizingRule(ESizingRule::Autosized)
		.SupportsMinimize(false)
		.SupportsMaximize(false)
		[
			SNew(SBox)
			.WidthOverride(640.0f)
			[
				SNew(SNanosNewAssetPackWizard).ExistingRoot(ExistingRoot)
			]
		];

	FSlateApplication::Get().AddWindow(Window);
}

void SNanosNewAssetPackWizard::Construct(const FArguments& InArgs)
{
	Author = GetDefault<UNanosWorldADKSettings>()->DefaultAuthor;
	Folders = { FString() };
	ProjectPacks = FNanosAssetPack::FindAll();

	// An existing folder or plugin fixes the kind and the first folder, the title and Asset Pack name start from it
	if (!InArgs._ExistingRoot.IsEmpty())
	{
		const FString Folder = FPaths::GetCleanFilename(InArgs._ExistingRoot);
		bIsPluginContent = !InArgs._ExistingRoot.StartsWith(TEXT("/Game/"));
		bFromExistingFolder = true;
		bFirstFolderEdited = true;
		bStarterMap = false;
		Folders = { Folder };
		Title = Folder;
		PackName = FNanosAssetPack::ToPackName(Folder);
	}

	auto KindOption = [this](bool bPlugin, const FText& Text, const FText& Tooltip)
	{
		return SNew(SCheckBox)
			.Style(FAppStyle::Get(), TEXT("RadioButton"))
			.ToolTipText(Tooltip)
			.IsEnabled(!bFromExistingFolder)
			.IsChecked_Lambda([this, bPlugin]() { return bIsPluginContent == bPlugin ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([this, bPlugin](ECheckBoxState) { bIsPluginContent = bPlugin; CreateError = FText::GetEmpty(); })
			[
				SNew(STextBlock).Text(Text)
			];
	};

	auto Label = [](const FText& Text)
	{
		return SNew(STextBlock).Text(Text);
	};

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(16.0f)
		[
			SNew(SGridPanel).FillColumn(1, 1.0f)
			+ SGridPanel::Slot(0, 0).VAlign(VAlign_Center).Padding(0.0f, 4.0f, 12.0f, 4.0f)
			[
				Label(LOCTEXT("TitleLabel", "Title"))
			]
			+ SGridPanel::Slot(1, 0).Padding(0.0f, 4.0f)
			[
				SNew(SEditableTextBox)
				.Text_Lambda([this]() { return FText::FromString(Title); })
				.HintText(LOCTEXT("TitleHint", "My Map Assets"))
				.ToolTipText(LOCTEXT("TitleTooltip", "Display name in the Vault and the Store"))
				.OnTextChanged(this, &SNanosNewAssetPackWizard::OnTitleChanged)
			]
			+ SGridPanel::Slot(0, 1).VAlign(VAlign_Center).Padding(0.0f, 4.0f, 12.0f, 4.0f)
			[
				Label(LOCTEXT("PackNameLabel", "Asset Pack name"))
			]
			+ SGridPanel::Slot(1, 1).Padding(0.0f, 4.0f)
			[
				SNew(SEditableTextBox)
				.Text_Lambda([this]() { return FText::FromString(PackName); })
				.HintText(LOCTEXT("PackNameHint", "my-map-assets"))
				.ToolTipText(LOCTEXT("PackNameTooltip", "Name used by scripts, the server and the Store: lowercase letters, numbers and dashes"))
				.OnTextChanged_Lambda([this](const FText& Text) { PackName = Text.ToString(); bPackNameEdited = true; CreateError = FText::GetEmpty(); })
			]
			+ SGridPanel::Slot(0, 2).VAlign(VAlign_Center).Padding(0.0f, 4.0f, 12.0f, 4.0f)
			[
				Label(LOCTEXT("AuthorLabel", "Author"))
			]
			+ SGridPanel::Slot(1, 2).Padding(0.0f, 4.0f)
			[
				SNew(SEditableTextBox)
				.Text_Lambda([this]() { return FText::FromString(Author); })
				.OnTextChanged_Lambda([this](const FText& Text) { Author = Text.ToString(); })
			]
			+ SGridPanel::Slot(0, 3).VAlign(VAlign_Center).Padding(0.0f, 4.0f, 12.0f, 4.0f)
			[
				Label(LOCTEXT("KindLabel", "Kind"))
			]
			+ SGridPanel::Slot(1, 3).Padding(0.0f, 4.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 16.0f, 0.0f)
				[
					KindOption(false, LOCTEXT("KindContent", "Content folders"), LOCTEXT("KindContentTooltip", "Folders in Content (/Game/<Folder>), the simplest choice"))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					KindOption(true, LOCTEXT("KindPlugin", "Plugins"), LOCTEXT("KindPluginTooltip", "Content plugins (/<Plugin>), new ones created in Plugins/AssetPacks, for Fab plugins or an Asset Pack kept in its own repository. Enable Show Plugin Content in the Content Browser to see them"))
				]
			]
			+ SGridPanel::Slot(0, 4).VAlign(VAlign_Top).Padding(0.0f, 8.0f, 12.0f, 4.0f)
			[
				Label(LOCTEXT("FoldersLabel", "Unreal folders"))
			]
			+ SGridPanel::Slot(1, 4).Padding(0.0f, 4.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SAssignNew(FolderRows, SVerticalBox)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 8.0f, 0.0f)
					[
						SNew(SButton)
						.Text(LOCTEXT("AddNewFolder", "+ New folder"))
						.ToolTipText(LOCTEXT("AddNewFolderTooltip", "Adds a folder that is created with the Asset Pack"))
						.OnClicked_Lambda([this]() { Folders.Add(FString()); RebuildFolderRows(); return FReply::Handled(); })
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SComboButton)
						.ToolTipText(LOCTEXT("AddExistingTooltip", "Adds a folder (or plugin) that already exists in the project"))
						.OnGetMenuContent(this, &SNanosNewAssetPackWizard::MakeExistingFoldersMenu)
						.ButtonContent()
						[
							SNew(STextBlock).Text(LOCTEXT("AddExisting", "Add existing"))
						]
					]
				]
			]
			+ SGridPanel::Slot(1, 5).Padding(0.0f, 8.0f)
			[
				SNew(SCheckBox)
				.IsChecked_Lambda([this]() { return bStarterMap ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bStarterMap = State == ECheckBoxState::Checked; })
				[
					SNew(STextBlock)
					.Text(LOCTEXT("StarterMap", "Create a starter map"))
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(16.0f, 0.0f)
		[
			SNew(STextBlock)
			.Text(this, &SNanosNewAssetPackWizard::GetError)
			.ColorAndOpacity(FAppStyle::GetSlateColor(TEXT("Colors.Error")))
			.AutoWrapText(true)
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(16.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 8.0f, 0.0f)
			[
				SNew(SButton)
				.ButtonStyle(FAppStyle::Get(), TEXT("PrimaryButton"))
				.Text(LOCTEXT("Create", "Create"))
				.IsEnabled_Lambda([this]() { return GetError().IsEmpty(); })
				.OnClicked(this, &SNanosNewAssetPackWizard::OnCreate)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton)
				.Text(LOCTEXT("Cancel", "Cancel"))
				.OnClicked_Lambda([this]() { CloseWindow(); return FReply::Handled(); })
			]
		]
	];

	RebuildFolderRows();
}

void SNanosNewAssetPackWizard::RebuildFolderRows()
{
	FolderRows->ClearChildren();

	for (int32 Index = 0; Index < Folders.Num(); Index++)
	{
		FolderRows->AddSlot().AutoHeight().Padding(0.0f, 2.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			[
				SNew(SEditableTextBox)
				.Text_Lambda([this, Index]() { return FText::FromString(Folders.IsValidIndex(Index) ? Folders[Index] : FString()); })
				.HintText(LOCTEXT("FolderHint", "MyMapAssets"))
				.ToolTipText(LOCTEXT("FolderTooltip", "Folder name in Content (or plugin name). Asset paths depend on it, so it can't change later"))
				.IsReadOnly(Index == 0 && bFromExistingFolder)
				.OnTextChanged_Lambda([this, Index](const FText& Text)
				{
					if (Folders.IsValidIndex(Index))
						Folders[Index] = Text.ToString();

					bFirstFolderEdited |= Index == 0;
					CreateError = FText::GetEmpty();
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.0f, 0.0f)
			[
				SNew(SBox)
				.WidthOverride(150.0f)
				[
					SNew(STextBlock)
					.Text_Lambda([this, Index]() { return GetFolderStatus(Index); })
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				]
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton)
				.ButtonStyle(FAppStyle::Get(), TEXT("SimpleButton"))
				.ToolTipText(LOCTEXT("RemoveFolder", "Removes the folder from the Asset Pack (nothing is deleted)"))
				.IsEnabled(Folders.Num() > 1 && !(Index == 0 && bFromExistingFolder))
				.OnClicked_Lambda([this, Index]()
				{
					if (Folders.IsValidIndex(Index))
						Folders.RemoveAt(Index);

					RebuildFolderRows();
					return FReply::Handled();
				})
				[
					SNew(SImage).Image(FAppStyle::Get().GetBrush(TEXT("Icons.Delete"))).ColorAndOpacity(FSlateColor::UseForeground())
				]
			]
		];
	}
}

TSharedRef<SWidget> SNanosNewAssetPackWizard::MakeExistingFoldersMenu()
{
	TArray<FString> Existing;

	if (bIsPluginContent)
	{
		for (const TSharedRef<IPlugin>& Plugin : IPluginManager::Get().GetDiscoveredPlugins())
		{
			if (FNanosAssetPack::FolderExists(Plugin->GetName(), true))
				Existing.Add(Plugin->GetName());
		}
	}
	else
	{
		IFileManager::Get().FindFiles(Existing, *FPaths::Combine(FPaths::ProjectContentDir(), TEXT("*")), false, true);
	}

	Existing.Sort();
	FMenuBuilder Menu(true, nullptr);

	for (const FString& Folder : Existing)
	{
		// Reserved and editor folders, and the ones already listed, can't be added
		if (!FNanosAssetPack::ValidateFolderName(Folder, bIsPluginContent).IsEmpty() || Folders.Contains(Folder))
			continue;

		const TArray<FNanosAssetPack> Owners = FNanosAssetPack::FindByFolder(ProjectPacks, bIsPluginContent ? TEXT("/") + Folder : TEXT("/Game/") + Folder);
		const FText Tooltip = Owners.IsEmpty() ? FText::GetEmpty() : FText::Format(LOCTEXT("ExistingShared", "Already shipped by {0}: both Asset Packs can't run on the same server"), FText::FromString(Owners[0].Name));

		Menu.AddMenuEntry(FText::FromString(Owners.IsEmpty() ? Folder : FString::Printf(TEXT("%s (in %s)"), *Folder, *Owners[0].Name)), Tooltip, FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([this, Folder]()
		{
			// An empty first row (nothing typed yet) is replaced instead of left behind
			if (Folders.Num() == 1 && Folders[0].IsEmpty())
				Folders[0] = Folder;
			else
				Folders.Add(Folder);

			bFirstFolderEdited = true;
			CreateError = FText::GetEmpty();
			RebuildFolderRows();
		})));
	}

	if (Existing.IsEmpty())
		Menu.AddMenuEntry(LOCTEXT("NoExisting", "No folders yet"), FText::GetEmpty(), FSlateIcon(), FUIAction(FExecuteAction(), FCanExecuteAction::CreateLambda([]() { return false; })));

	return Menu.MakeWidget();
}

FText SNanosNewAssetPackWizard::GetFolderStatus(int32 Index) const
{
	if (!Folders.IsValidIndex(Index) || Folders[Index].IsEmpty())
		return FText::GetEmpty();

	const FString& Folder = Folders[Index];

	if (!FNanosAssetPack::FolderExists(Folder, bIsPluginContent))
		return bIsPluginContent ? LOCTEXT("NewPlugin", "new plugin") : LOCTEXT("NewFolder", "new folder");

	const TArray<FNanosAssetPack> Owners = FNanosAssetPack::FindByFolder(ProjectPacks, bIsPluginContent ? TEXT("/") + Folder : TEXT("/Game/") + Folder);
	return Owners.IsEmpty() ? LOCTEXT("Existing", "existing") : FText::Format(LOCTEXT("ExistingInPack", "existing, also in {0}"), FText::FromString(Owners[0].Name));
}

void SNanosNewAssetPackWizard::OnTitleChanged(const FText& Text)
{
	Title = Text.ToString();
	CreateError = FText::GetEmpty();

	if (!bFirstFolderEdited)
		Folders[0] = FNanosAssetPack::ToUnrealFolder(Title);

	if (!bPackNameEdited)
		PackName = FNanosAssetPack::ToPackName(Folders[0].IsEmpty() ? FNanosAssetPack::ToUnrealFolder(Title) : Folders[0]);
}

FText SNanosNewAssetPackWizard::GetError() const
{
	if (!CreateError.IsEmpty())
		return CreateError;

	// Nothing typed yet is not an error, the Create button just stays disabled
	if (Title.IsEmpty() && !bFromExistingFolder)
		return LOCTEXT("TypeTitle", " ");

	FText Error = FNanosAssetPack::ValidatePackName(ProjectPacks, PackName);

	for (int32 Index = 0; Index < Folders.Num() && Error.IsEmpty(); Index++)
	{
		Error = FNanosAssetPack::ValidateFolderName(Folders[Index], bIsPluginContent);

		if (Error.IsEmpty() && Folders.IndexOfByPredicate([&](const FString& Other) { return Other.Equals(Folders[Index], ESearchCase::IgnoreCase); }) != Index)
			Error = FText::Format(LOCTEXT("FolderTwice", "{0} is listed twice"), FText::FromString(Folders[Index]));
	}

	return Error;
}

FReply SNanosNewAssetPackWizard::OnCreate()
{
	FText Error;
	const TOptional<FNanosAssetPack> Pack = FNanosAssetPack::Create(Folders, bIsPluginContent, PackName, Title, Author, bStarterMap, Error);

	if (!Pack.IsSet())
	{
		CreateError = Error;
		return FReply::Handled();
	}

	UNanosWorldADKSettings* Settings = GetMutableDefault<UNanosWorldADKSettings>();

	if (Settings->DefaultAuthor != Author)
	{
		Settings->DefaultAuthor = Author;
		Settings->SaveConfig();
	}

	FContentBrowserModule& ContentBrowser = FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser"));
	ContentBrowser.Get().SyncBrowserToFolders({ Pack->GetRoot() });

	// The pack exists even when only its starter map failed
	FNotificationInfo Info(Error.IsEmpty() ? FText::Format(LOCTEXT("Created", "Asset Pack {0} created with {1}"), FText::FromString(Pack->Name), FText::FromString(FString::Join(Folders, TEXT(", ")))) : Error);
	Info.ExpireDuration = 6.0f;
	FSlateNotificationManager::Get().AddNotification(Info)->SetCompletionState(Error.IsEmpty() ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);

	CloseWindow();
	return FReply::Handled();
}

void SNanosNewAssetPackWizard::CloseWindow()
{
	if (TSharedPtr<SWindow> Window = FSlateApplication::Get().FindWidgetWindow(AsShared()))
		Window->RequestDestroyWindow();
}

#undef LOCTEXT_NAMESPACE
