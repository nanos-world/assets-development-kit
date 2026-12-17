#pragma once

#include "CoreMinimal.h"
#include "AssetPacks/NanosAssetPack.h"
#include "Containers/Ticker.h"

class FNanosProcess;
class SNotificationItem;

enum class ENanosPlayState : uint8
{
	Idle,
	Cooking,

	// The server is launched but hasn't logged "Server started!" yet
	Starting,
	Running,
};

// Cooks Asset Packs (with their local requirements), copies them to the game's server, and optionally starts the server and the game, keeping both under control
class FNanosPlaySession
{
public:
	FNanosPlaySession();
	~FNanosPlaySession();

	// The session owned by the editor module
	static FNanosPlaySession& Get();

	// Plays the open Level's pack, on that Level
	void PlayOpenLevel();

	// Plays an Asset Pack on the open Level when it's one of the Asset Pack's, else on the Asset Pack's first Level, else on the fallback map with the Asset Pack loaded through --assets
	void PlayPack(const FNanosAssetPack& Pack);

	// Plays an Asset Pack on one of its Levels, or on the fallback map with the Asset Pack loaded when LevelPackageName is empty
	void PlayLevel(const FNanosAssetPack& Pack, const FString& LevelPackageName);

	// Cooks and installs an Asset Pack and its local requirements, without starting anything
	void CookPack(const FNanosAssetPack& Pack);

	ENanosPlayState GetState() const;

	// Whether Play and Cook can start now: not while cooking or while the server starts
	bool CanStart() const;

	// ERROR lines the server logged since the last Play
	int32 GetServerErrorCount() const { return ServerErrorCount; }

	// Cancels the cook, and stops the server and the game
	void Stop();

	// Fired once packs are installed in the game, by a Play or a Cook & Install
	FSimpleMulticastDelegate OnPacksInstalled;

	// The first of the UDP ports (the server's and its query port) another process already uses, INDEX_NONE when all are free; a server just stopped gets a moment to release them
	static int32 FindBusyPort(const TArray<int32>& Ports);

private:
	void Start(const FNanosAssetPack& Pack, const FString& InLevelPackageName, bool bInPlay);
	void OnCookCompleted(int32 ReturnCode);

	// Checks the Asset Packs being cooked (Asset Pack Info errors, shared folders, content missing in game), asking whether to continue anyway; false to stop
	bool ConfirmPacks() const;
	void LaunchServerAndGame();

	// Starts the game connected to the test server, false if it couldn't be started
	bool LaunchGame();
	void StopServer();
	void StopGame();

	// Reads the cook's and the server's output and notices when they or the game exit
	bool Tick(float DeltaTime);
	void OnServerLine(const FString& Line);
	void OnServerExited(int32 ReturnCode);
	void Finish(bool bSuccess, const FText& Message);

	// The pack asked for first, then its local requirements
	TArray<FNanosAssetPack> Packs;

	// Level to play (e.g. /Game/MyMapAssets/Maps/MyMap), empty to use the fallback map
	FString LevelPackageName;

	bool bPlay = false;
	FString GameFolder;

	TUniquePtr<FNanosProcess> Cook;
	TSharedPtr<SNotificationItem> Notification;

	TUniquePtr<FNanosProcess> Server;

	// The running server's arguments but its map: a Play with the same ones only changes the map, which reloads the Asset Packs and reconnects the players
	FString ServerArgumentsWithoutMap;

	// The running server's folder, as a Play installing into another game folder (a changed override) needs a new server
	FString ServerFolderInUse;

	bool bServerStarted = false;
	int32 ServerErrorCount = 0;

	FProcHandle GameProcess;
	FTSTicker::FDelegateHandle TickHandle;
};
