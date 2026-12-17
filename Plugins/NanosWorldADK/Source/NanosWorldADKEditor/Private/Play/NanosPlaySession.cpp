#include "Play/NanosPlaySession.h"
#include "NanosWorldADK.h"
#include "Play/NanosGameLocator.h"
#include "Play/NanosInstaller.h"
#include "MapPackages/NanosMapPackage.h"
#include "Play/NanosProcess.h"
#include "NanosWorldADKSettings.h"
#include "UI/SNanosNewAssetPackWizard.h"
#include "Editor.h"
#include "FileHelpers.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "SocketSubsystem.h"
#include "Sockets.h"
#include "Widgets/Notifications/SNotificationList.h"

DEFINE_LOG_CATEGORY_STATIC(LogNanosWorldADK, Log, All);

#define LOCTEXT_NAMESPACE "NanosPlaySession"

static FNanosPlaySession* Instance = nullptr;

static FString BuildCookArguments(const TArray<FNanosAssetPack>& Packs);

// The server's own console output, with its log levels
DEFINE_LOG_CATEGORY_STATIC(LogNanosWorldServer, Log, All);

// Logged by the server once it accepts players
static const TCHAR* ServerStartedLine = TEXT("Server started!");

FNanosPlaySession::FNanosPlaySession()
{
	Instance = this;
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FNanosPlaySession::Tick), 0.1f);
}

FNanosPlaySession::~FNanosPlaySession()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	Cook.Reset();
	StopServer();
	StopGame();
	Instance = nullptr;
}

ENanosPlayState FNanosPlaySession::GetState() const
{
	if (Cook.IsValid())
		return ENanosPlayState::Cooking;

	if (!Server.IsValid())
		return ENanosPlayState::Idle;

	return bServerStarted ? ENanosPlayState::Running : ENanosPlayState::Starting;
}

bool FNanosPlaySession::CanStart() const
{
	const ENanosPlayState State = GetState();
	return State == ENanosPlayState::Idle || State == ENanosPlayState::Running;
}

void FNanosPlaySession::Stop()
{
	// Killed here, so its completion never comes
	Cook.Reset();
	StopServer();
	StopGame();
	Finish(true, LOCTEXT("Stopped", "Stopped nanos world"));
}

FNanosPlaySession& FNanosPlaySession::Get()
{
	check(Instance);
	return *Instance;
}

void FNanosPlaySession::PlayOpenLevel()
{
	if (!CanStart())
		return;

	UWorld* World = GEditor->GetEditorWorldContext().World();
	const FString PackageName = World ? World->GetOutermost()->GetName() : FString();
	const TArray<FNanosAssetPack> ProjectPacks = FNanosAssetPack::FindAll();

	if (const FNanosAssetPack* Pack = FNanosAssetPack::FromPackageName(ProjectPacks, PackageName))
	{
		Start(*Pack, PackageName, true);
		return;
	}

	const FString Root = FNanosAssetPack::GetTopLevelRoot(PackageName);

	// A Level in a folder or plugin no pack ships yet: offer to make it one
	if (!Root.IsEmpty() && Root != PackageName && FNanosAssetPack::ValidateFolderName(FPaths::GetCleanFilename(Root), !Root.StartsWith(TEXT("/Game/"))).IsEmpty())
	{
		const FText Question = FText::Format(LOCTEXT("MakePack", "{0} is not an Asset Pack yet. Make it one now?"), FText::FromString(Root));

		if (FMessageDialog::Open(EAppMsgType::YesNo, Question) == EAppReturnType::Yes)
			SNanosNewAssetPackWizard::Open(Root);

		return;
	}

	Finish(false, LOCTEXT("NoPack", "Open a Level of an Asset Pack first, or play an Asset Pack from Asset Packs in the nanos world toolbar's options"));
}

void FNanosPlaySession::PlayPack(const FNanosAssetPack& Pack)
{
	if (!CanStart())
		return;

	UWorld* World = GEditor->GetEditorWorldContext().World();
	const FString OpenLevel = World ? World->GetOutermost()->GetName() : FString();

	// Levels with a Map Package first, any Level of the Asset Pack otherwise
	TArray<FString> Maps;

	for (const FNanosMapPackage& MapPackage : FNanosMapPackage::GetForPack(Pack))
		Maps.Add(MapPackage.LevelPackageName);

	if (Maps.IsEmpty())
		Maps = Pack.GetLevelPackageNames();

	Maps.Sort();

	if (Maps.Contains(OpenLevel))
		Start(Pack, OpenLevel, true);
	else
		Start(Pack, Maps.IsEmpty() ? FString() : Maps[0], true);
}

void FNanosPlaySession::PlayLevel(const FNanosAssetPack& Pack, const FString& InLevelPackageName)
{
	if (CanStart())
		Start(Pack, InLevelPackageName, true);
}

void FNanosPlaySession::CookPack(const FNanosAssetPack& Pack)
{
	if (CanStart())
		Start(Pack, FString(), false);
}

void FNanosPlaySession::Start(const FNanosAssetPack& Pack, const FString& InLevelPackageName, bool bInPlay)
{
	GameFolder = NanosGameLocator::FindGameFolder(GetDefault<UNanosWorldADKSettings>()->SteamApp);

	if (GameFolder.IsEmpty())
	{
		Finish(false, LOCTEXT("NoGame", "nanos world was not found. Install it through Steam or set Game Folder Override in Editor Preferences > Plugins > nanos world ADK"));
		return;
	}

	// The server plays a Level through its Map Package, so a Level played without one gets it listed in the Asset Pack Info
	if (bInPlay && !InLevelPackageName.IsEmpty() && FNanosMapPackage::AddEntry(Pack, InLevelPackageName, true))
		UE_LOG(LogNanosWorldADK, Display, TEXT("Added a Map Package for %s to %s's Asset Pack Info"), *InLevelPackageName, *Pack.Name);

	Packs = { Pack };
	Packs.Append(Pack.GetLocalRequirements());
	LevelPackageName = InLevelPackageName;
	bPlay = bInPlay;

	// Extensions generate or update the Asset Packs' content before it's saved and cooked
	FNanosWorldADK::OnPrepareCook().Broadcast(Packs);

	// The cook runs in another process, which only sees what is saved on disk
	if (!FEditorFileUtils::SaveDirtyPackages(true, true, true))
		return;

	if (!ConfirmPacks())
		return;

	const FString EditorCmd = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::EngineDir(), TEXT("Binaries/Win64/UnrealEditor-Cmd.exe")));
	const FString Arguments = BuildCookArguments(Packs);

	UE_LOG(LogNanosWorldADK, Display, TEXT("Cooking '%s': %s %s"), *Pack.Name, *EditorCmd, *Arguments);

	FNotificationInfo Info(FText::Format(LOCTEXT("Cooking", "Cooking {0}..."), FText::FromString(Pack.Name)));
	Info.bFireAndForget = false;
	Info.ExpireDuration = 5.0f;
	Notification = FSlateNotificationManager::Get().AddNotification(Info);

	if (Notification.IsValid())
		Notification->SetCompletionState(SNotificationItem::CS_Pending);

	Cook = MakeUnique<FNanosProcess>();

	if (!Cook->Launch(EditorCmd, Arguments, FPaths::GetPath(EditorCmd)))
	{
		Cook.Reset();
		Finish(false, LOCTEXT("CookLaunchFailed", "Could not start the cook"));
	}
}


bool FNanosPlaySession::ConfirmPacks() const
{
	// Unreal Folders that can't be shipped would break the cook or the install, and Map Packages sharing a name would overwrite each other
	TArray<FString> InfoErrors = FNanosMapPackage::ValidateNames(Packs);

	for (const FNanosAssetPack& Item : Packs)
	{
		for (const FString& Error : Item.ValidateFolders())
			InfoErrors.Add(FString::Printf(TEXT("%s: %s"), *Item.Name, *Error));
	}

	if (!InfoErrors.IsEmpty())
	{
		FMessageDialog::Open(EAppMsgType::Ok, FText::Format(LOCTEXT("InvalidInfo", "Fix the Asset Pack Info first:\n\n{0}"), FText::FromString(FString::Join(InfoErrors, TEXT("\n")))));
		return false;
	}

	// The game mounts each folder once, so the server refuses a second pack shipping the same folder
	TArray<FString> SharedFolders;
	TMap<FString, FString> FolderOwners;

	for (const FNanosAssetPack& Item : Packs)
	{
		for (const FString& Folder : Item.UnrealFolders)
		{
			const FString Root = Item.GetFolderRoot(Folder);

			if (const FString* Owner = FolderOwners.Find(Root))
				SharedFolders.Add(FString::Printf(TEXT("%s (in %s and %s)"), *Root, **Owner, *Item.Name));
			else
				FolderOwners.Add(Root, Item.Name);
		}
	}

	if (!SharedFolders.IsEmpty())
	{
		const FText Question = FText::Format(LOCTEXT("SharedFolders", "These folders are shipped by more than one of the Asset Packs being loaded, so the server will refuse to load them together:\n\n{0}\n\nKeep each folder in a single pack (or make it its own Asset Pack, as a requirement). Continue anyway?"),
			FText::FromString(FString::Join(SharedFolders, TEXT("\n"))));

		if (FMessageDialog::Open(EAppMsgType::YesNo, Question) != EAppReturnType::Yes)
			return false;
	}

	// Missing content shows up invisible or purple in game, so it's caught before the cook
	TArray<FString> MissingReferences;

	for (const FNanosAssetPack& Item : Packs)
		MissingReferences.Append(Item.FindMissingReferences(GameFolder));

	if (!MissingReferences.IsEmpty())
	{
		for (const FString& Missing : MissingReferences)
			UE_LOG(LogNanosWorldADK, Warning, TEXT("Missing in game: %s"), *Missing);

		const FText Question = FText::Format(LOCTEXT("MissingReferences", "{0} uses content that won't exist in nanos world, it will be invisible or broken in game:\n\n{1}\n\nReplace it with content inside the Asset Pack, or from the ADK. Continue anyway?"),
			FText::FromString(Packs[0].Name), FText::FromString(FString::Join(MissingReferences, TEXT("\n"))));

		if (FMessageDialog::Open(EAppMsgType::YesNo, Question) != EAppReturnType::Yes)
			return false;
	}

	return true;
}

int32 FNanosPlaySession::FindBusyPort(const TArray<int32>& Ports)
{
	ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);

	for (const int32 Port : Ports)
	{
		bool bFree = false;

		for (int32 Attempt = 0; Attempt < 10 && !bFree; Attempt++)
		{
			if (Attempt > 0)
				FPlatformProcess::Sleep(0.2f);

			FSocket* Socket = Sockets->CreateSocket(NAME_DGram, TEXT("nanos world ADK port check"), false);

			if (!Socket)
				return INDEX_NONE;

			const TSharedRef<FInternetAddr> Address = Sockets->CreateInternetAddr();
			Address->SetAnyAddress();
			Address->SetPort(Port);
			bFree = Socket->Bind(*Address);
			Sockets->DestroySocket(Socket);
		}

		if (!bFree)
			return Port;
	}

	return INDEX_NONE;
}

// The cook of every Asset Pack in one run, as each cook starts by deleting the previous output
static FString BuildCookArguments(const TArray<FNanosAssetPack>& Packs)
{
	const FString ProjectFile = FPaths::ConvertRelativePathToFull(FPaths::GetProjectFilePath());
	FString Arguments = FString::Printf(TEXT("\"%s\" -run=cook -targetplatform=Windows -unattended -nop4 -nosplash -utf8output"), *ProjectFile);

	// -cookdir only finds .uasset files, so Levels (.umap) are listed with -map
	TArray<FString> LevelPackageNames;

	for (const FNanosAssetPack& Item : Packs)
	{
		// A folder without assets yet has nothing to cook, it's installed empty
		for (const FString& Folder : Item.UnrealFolders)
		{
			if (FNanosAssetPack::FolderExists(Folder, Item.bIsPluginContent))
				Arguments += FString::Printf(TEXT(" -cookdir=\"%s\""), *Item.GetContentFolder(Folder));
		}

		LevelPackageNames.Append(Item.GetLevelPackageNames());
	}

	if (!LevelPackageNames.IsEmpty())
		Arguments += FString::Printf(TEXT(" -map=%s"), *FString::Join(LevelPackageNames, TEXT("+")));

	return Arguments;
}

void FNanosPlaySession::OnCookCompleted(int32 ReturnCode)
{
	if (ReturnCode != 0)
	{
		Finish(false, FText::Format(LOCTEXT("CookFailed", "Cooking {0} failed (code {1}), see the Output Log"), FText::FromString(Packs[0].Name), ReturnCode));
		return;
	}

	for (const FNanosAssetPack& Pack : Packs)
	{
		const TArray<FNanosPackAsset> Assets = Pack.GetShippedAssets();
		FString Error;

		if (!NanosInstaller::InstallPack(Pack, Assets, GameFolder, Error) || !NanosInstaller::InstallMapPackages(Pack, Assets, GameFolder, Error))
		{
			Finish(false, FText::FromString(Error));
			return;
		}

		FNanosWorldADK::OnPackInstalled().Broadcast(Pack, NanosInstaller::GetPackFolder(GameFolder, Pack.Name));
	}

	OnPacksInstalled.Broadcast();

	if (bPlay)
		LaunchServerAndGame();
	else
		Finish(true, FText::Format(LOCTEXT("Installed", "{0} is installed in nanos world"), FText::FromString(Packs[0].Name)));
}

void FNanosPlaySession::LaunchServerAndGame()
{
	const UNanosWorldADKSettings* Settings = GetDefault<UNanosWorldADKSettings>();
	const FString ServerFolder = FPaths::Combine(GameFolder, TEXT("Server"));
	const FNanosAssetPack& Pack = Packs[0];

	// The Level plays through its generated Map Package; an Asset Pack played without one is loaded on the fallback map through --assets; packages the server lacks (game-mode, map) come from the Vault
	const TArray<FNanosMapPackage> MapPackages = FNanosMapPackage::GetForPack(Pack);
	const FNanosMapPackage* MapPackage = LevelPackageName.IsEmpty() ? nullptr : MapPackages.FindByPredicate([this](const FNanosMapPackage& Item) { return Item.LevelPackageName == LevelPackageName; });
	const FString Map = MapPackage ? MapPackage->Name : Settings->MapForPacksWithoutLevel;

	FString ArgumentsWithoutMap = FString::Printf(TEXT("--port %d --query_port %d --announce false --name \"ADK Test\" --steam_app %s --vault_download missing"), Settings->ServerPort, Settings->ServerPort + 1, NanosGameLocator::GetSteamAppName(Settings->SteamApp));

	if (!MapPackage)
		ArgumentsWithoutMap += FString::Printf(TEXT(" --assets \"%s\""), *Pack.Name);

	if (!Settings->GameMode.IsEmpty())
		ArgumentsWithoutMap += FString::Printf(TEXT(" --game_mode \"%s\""), *Settings->GameMode);

	ServerErrorCount = 0;

	// The running server reloads the installed packs when its map changes, and reconnects the players, so it's reused
	if (Server.IsValid() && bServerStarted && ArgumentsWithoutMap == ServerArgumentsWithoutMap && ServerFolder == ServerFolderInUse && Server->SendCommand(TEXT("map ") + Map))
	{
		UE_LOG(LogNanosWorldADK, Display, TEXT("Reloading the running server on the map %s"), *Map);

		if (Settings->bLaunchGame && !FPlatformProcess::IsProcRunning(GameProcess) && !LaunchGame())
			Finish(false, LOCTEXT("ReloadedNoGame", "The server is reloaded, but the game could not be started, see the Output Log"));
		else
			Finish(true, FText::Format(LOCTEXT("Reloaded", "{0} is reloaded, the game reconnects"), FText::FromString(Pack.Name)));

		return;
	}

	// Only one test server at a time, so the port is free, and the game connected to it reconnects to the new one
	StopServer();
	StopGame();

	// A server the ADK didn't start (another editor, one left open) would keep the new one from opening the port, and the game would join it instead
	const int32 BusyPort = FindBusyPort({ Settings->ServerPort, Settings->ServerPort + 1 });

	if (BusyPort != INDEX_NONE)
	{
		Finish(false, FText::Format(LOCTEXT("PortInUse", "Port {0} is already used, probably by another nanos world server: close it, or change the Server Port in the nanos world ADK settings"), BusyPort));
		return;
	}

	const FString ServerExe = FPaths::Combine(ServerFolder, TEXT("NanosWorldServer.exe"));
	const FString ServerArguments = FString::Printf(TEXT("--map \"%s\" %s"), *Map, *ArgumentsWithoutMap);
	UE_LOG(LogNanosWorldADK, Display, TEXT("Starting the server: %s %s"), *ServerExe, *ServerArguments);

	Server = MakeUnique<FNanosProcess>();

	if (!Server->Launch(ServerExe, ServerArguments, ServerFolder))
	{
		Server.Reset();
		Finish(false, LOCTEXT("ServerFailed", "Could not start the nanos world server"));
		return;
	}

	ServerArgumentsWithoutMap = ArgumentsWithoutMap;
	ServerFolderInUse = ServerFolder;
	bServerStarted = false;

	// The game is launched, and the notification finished, once the server logs that it started
	if (Notification.IsValid())
		Notification->SetText(LOCTEXT("StartingServer", "Starting the nanos world server..."));
}

bool FNanosPlaySession::LaunchGame()
{
	const UNanosWorldADKSettings* Settings = GetDefault<UNanosWorldADKSettings>();
	const FString GameExe = FPaths::Combine(GameFolder, TEXT("NanosWorld.exe"));
	const FString GameArguments = FString::Printf(TEXT("+connect 127.0.0.1:%d -steam_app=%s"), Settings->ServerPort, NanosGameLocator::GetSteamAppName(Settings->SteamApp));
	UE_LOG(LogNanosWorldADK, Display, TEXT("Starting the game: %s %s"), *GameExe, *GameArguments);

	StopGame();
	GameProcess = FPlatformProcess::CreateProc(*GameExe, *GameArguments, true, false, false, nullptr, 0, *GameFolder, nullptr);

	if (!GameProcess.IsValid())
		UE_LOG(LogNanosWorldADK, Error, TEXT("Could not start %s"), *GameExe);

	return GameProcess.IsValid();
}

void FNanosPlaySession::StopServer()
{
	Server.Reset();
	bServerStarted = false;
}

void FNanosPlaySession::StopGame()
{
	if (!GameProcess.IsValid())
		return;

	if (FPlatformProcess::IsProcRunning(GameProcess))
		FPlatformProcess::TerminateProc(GameProcess, true);

	FPlatformProcess::CloseProc(GameProcess);
}

bool FNanosPlaySession::Tick(float DeltaTime)
{
	if (Cook.IsValid())
	{
		if (const TOptional<int32> ReturnCode = Cook->Poll([](const FString& Line) { UE_LOG(LogNanosWorldADK, Log, TEXT("[Cook] %s"), *Line); }))
		{
			Cook.Reset();
			OnCookCompleted(ReturnCode.GetValue());
		}
	}

	if (Server.IsValid())
	{
		if (const TOptional<int32> ReturnCode = Server->Poll([this](const FString& Line) { OnServerLine(Line); }))
			OnServerExited(ReturnCode.GetValue());
	}

	// The game closed by the player
	if (GameProcess.IsValid() && !FPlatformProcess::IsProcRunning(GameProcess))
		FPlatformProcess::CloseProc(GameProcess);

	return true;
}

void FNanosPlaySession::OnServerLine(const FString& Line)
{
	// Lines are "<date> <time>   LEVEL  message", a multi-line message continues on lines starting with a tab
	TArray<FString> Words;
	Line.ParseIntoArrayWS(Words);
	const FString Level = Words.Num() > 2 && Line.Len() > 0 && FChar::IsDigit(Line[0]) ? Words[2] : FString();

	if (Level == TEXT("ERROR"))
	{
		ServerErrorCount++;
		UE_LOG(LogNanosWorldServer, Error, TEXT("%s"), *Line);
	}
	else if (Level == TEXT("WARNING"))
	{
		UE_LOG(LogNanosWorldServer, Warning, TEXT("%s"), *Line);
	}
	else
	{
		UE_LOG(LogNanosWorldServer, Log, TEXT("%s"), *Line);
	}

	if (bServerStarted || !Line.Contains(ServerStartedLine))
		return;

	bServerStarted = true;

	const FText PackName = FText::FromString(Packs.IsEmpty() ? FString() : Packs[0].Name);

	if (GetDefault<UNanosWorldADKSettings>()->bLaunchGame && !LaunchGame())
		Finish(false, FText::Format(LOCTEXT("PlayingNoGame", "{0} is running on the server, but the game could not be started, see the Output Log"), PackName));
	else if (ServerErrorCount == 0)
		Finish(true, FText::Format(LOCTEXT("Playing", "{0} is running in nanos world"), PackName));
	else
		Finish(false, FText::Format(LOCTEXT("PlayingWithErrors", "{0} is running in nanos world, but the server logged {1} {1}|plural(one=error,other=errors), see the Output Log"), PackName, ServerErrorCount));
}

void FNanosPlaySession::OnServerExited(int32 ReturnCode)
{
	const bool bWasStarted = bServerStarted;
	Server.Reset();
	bServerStarted = false;

	// The notification belongs to the cook running meanwhile, which starts a new server when it's done
	if (Cook.IsValid())
	{
		UE_LOG(LogNanosWorldADK, Warning, TEXT("The nanos world server stopped (code %d) while cooking"), ReturnCode);
		return;
	}

	Finish(false, bWasStarted
		? FText::Format(LOCTEXT("ServerExited", "The nanos world server stopped (code {0}), see the Output Log"), ReturnCode)
		: FText::Format(LOCTEXT("ServerStartFailed", "The nanos world server closed while starting (code {0}), see the Output Log"), ReturnCode));
}

void FNanosPlaySession::Finish(bool bSuccess, const FText& Message)
{
	UE_LOG(LogNanosWorldADK, Display, TEXT("%s"), *Message.ToString());

	if (!Notification.IsValid())
	{
		FNotificationInfo Info(Message);
		Info.ExpireDuration = 8.0f;
		Notification = FSlateNotificationManager::Get().AddNotification(Info);
	}

	if (Notification.IsValid())
	{
		Notification->SetText(Message);
		Notification->SetCompletionState(bSuccess ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
		Notification->ExpireAndFadeout();
	}

	Notification.Reset();
	FNanosWorldADK::OnFinished().Broadcast(bSuccess, Message);
}

#undef LOCTEXT_NAMESPACE
