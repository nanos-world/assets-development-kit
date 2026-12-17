#include "AssetPacks/NanosAssetPack.h"
#include "AssetPacks/NanosAssetPackInfo.h"
#include "MapPackages/NanosMapActors.h"
#include "MapPackages/NanosMapPackage.h"
#include "Play/NanosInstaller.h"
#include "Play/NanosPlaySession.h"
#include "Thumbnails/NanosThumbnails.h"
#include "NanosToml.h"
#include "NanosWorldADK.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "SocketSubsystem.h"
#include "Sockets.h"
#include "UObject/Package.h"
#include "Windows/AllowWindowsPlatformTypes.h"
#include <windows.h>
#include "Windows/HideWindowsPlatformTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

// Run from the command line: UnrealEditor-Cmd <uproject> -ExecCmds="Automation RunTests NanosWorldADK; Quit" -unattended -nullrhi -nosplash
static constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

// Assets created in memory by a test (Asset Pack Infos, Levels), registered so the Asset Registry finds them (not transient, which isn't an asset), never saved, and removed when it ends
class FNanosTestAssets
{
public:
	~FNanosTestAssets()
	{
		IAssetRegistry& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();

		for (UObject* Object : Objects)
		{
			AssetRegistry.AssetDeleted(Object);

			if (UWorld* World = Cast<UWorld>(Object))
				World->DestroyWorld(false);

			Object->ClearFlags(RF_Public | RF_Standalone);
			Object->MarkAsGarbage();
		}
	}

	UNanosAssetPackInfo* AddPackInfo(const FString& PackName, const FString& Folder)
	{
		UPackage* Package = CreatePackage(*FNanosAssetPack::GetInfoPackageName(PackName));
		UNanosAssetPackInfo* Info = NewObject<UNanosAssetPackInfo>(Package, *PackName, RF_Public | RF_Standalone);
		Info->AssetPackName = PackName;
		Info->UnrealFolders = { Folder };
		return Register(Info);
	}

	UWorld* AddLevel(const FString& PackageName)
	{
		UPackage* Package = CreatePackage(*PackageName);
		UWorld* World = UWorld::CreateWorld(EWorldType::Inactive, false, *FPaths::GetBaseFilename(PackageName), Package);
		World->SetFlags(RF_Public | RF_Standalone);
		return Register(World);
	}

	static void AddMapPackage(UNanosAssetPackInfo* Info, const UWorld* Level, const FString& PackageName)
	{
		FNanosMapPackageSettings Entry;
		Entry.Level = TSoftObjectPtr<UWorld>(FSoftObjectPath(Level));
		Entry.PackageName = PackageName;
		Info->MapPackages.Add(Entry);
	}

private:
	template<typename T>
	T* Register(T* Object)
	{
		FAssetRegistryModule::AssetCreated(Object);
		Objects.Add(Object);
		return Object;
	}

	TArray<UObject*> Objects;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanosTomlTest, "NanosWorldADK.Toml", TestFlags)
bool FNanosTomlTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Escaped string"), NanosToml::String(TEXT("a\"b\\c\nd")), FString(TEXT("\"a\\\"b\\\\c\\nd\"")));
	TestEqual(TEXT("Bare key"), NanosToml::Key(TEXT("my-key_1")), FString(TEXT("my-key_1")));
	TestEqual(TEXT("Quoted key"), NanosToml::Key(TEXT("my key")), FString(TEXT("\"my key\"")));
	TestTrue(TEXT("Default version"), NanosToml::Meta(TEXT("Title"), TEXT(""), TEXT("")).Contains(TEXT("\"1.0.0\"")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanosPackNamesTest, "NanosWorldADK.PackNames", TestFlags)
bool FNanosPackNamesTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Sanitized"), FNanosAssetPack::SanitizePackName(TEXT("My Map  Assets!")), FString(TEXT("my-map-assets")));
	TestEqual(TEXT("From a folder"), FNanosAssetPack::ToPackName(TEXT("MyMapAssets")), FString(TEXT("my-map-assets")));
	TestTrue(TEXT("Valid folder"), FNanosAssetPack::ValidateFolderName(TEXT("MyMapAssets"), false).IsEmpty());
	TestFalse(TEXT("Starts with a digit"), FNanosAssetPack::ValidateFolderName(TEXT("1Assets"), false).IsEmpty());
	TestFalse(TEXT("Has a dash"), FNanosAssetPack::ValidateFolderName(TEXT("My-Assets"), false).IsEmpty());
	TestFalse(TEXT("Thumbnails is reserved"), FNanosAssetPack::ValidateFolderName(TEXT("Thumbnails"), false).IsEmpty());
	TestFalse(TEXT("Reserved in any case"), FNanosAssetPack::ValidateFolderName(TEXT("thumbnails"), false).IsEmpty());
	TestFalse(TEXT("NanosWorld is reserved"), FNanosAssetPack::ValidateFolderName(TEXT("NanosWorld"), false).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanosMapDataLuaTest, "NanosWorldADK.MapDataLua", TestFlags)
bool FNanosMapDataLuaTest::RunTest(const FString& Parameters)
{
	FNanosMapPackage MapPackage;
	MapPackage.LevelPackageName = TEXT("/Game/Test/Maps/Level");

	const TMap<FString, FString> References = {
		{ TEXT("/Game/Test/SM_Chair"), TEXT("test::SM_Chair") },
		{ TEXT("/Game/Test/M_Red"), TEXT("test::M_Red") },
	};

	FNanosLevelContent Content;
	Content.Props.Add({ FTransform(FVector(1, 2, 3)), TEXT("/Game/Test/SM_Chair"), {} });
	Content.Props.Add({ FTransform(FRotator::ZeroRotator, FVector::ZeroVector, FVector(2)), TEXT("/Game/Test/SM_Chair"), { FString(), TEXT("/Game/Test/M_Red") } });
	Content.Props.Add({ FTransform::Identity, TEXT("/Game/Test/SM_Chair"), { TEXT("/Game/Test/M_Red"), TEXT("/Game/Other/M_Missing") } });
	Content.Props.Add({ FTransform::Identity, TEXT("/Game/Other/SM_Missing"), {} });
	Content.Props.Add({ FTransform::Identity, FString(), {} });
	Content.Markers.Add({ FTransform(FVector(10, 0, 0)), TEXT("shop"), { TEXT("team-red"), TEXT("a\"b") } });
	Content.Markers.Add({ FTransform(FVector(20, 0, 0)), TEXT("shop"), {} });
	Content.Markers.Add({ FTransform::Identity, FString(), {} });

	TArray<FString> Warnings;
	const FString Lua = MapPackage.BuildMapDataLua(Content, References, {}, Warnings);

	TestTrue(TEXT("Plain Prop"), Lua.Contains(TEXT("SpawnProp(Vector(1.00, 2.00, 3.00), ")) && Lua.Contains(TEXT("\"test::SM_Chair\")\n")));
	TestTrue(TEXT("Scale and a material on slot 1"), Lua.Contains(TEXT("\"test::SM_Chair\", Vector(2.00, 2.00, 2.00), { [1] = \"test::M_Red\" })")));
	TestTrue(TEXT("Material without scale passes nil"), Lua.Contains(TEXT("\"test::SM_Chair\", nil, { [0] = \"test::M_Red\" })")));
	TestFalse(TEXT("Missing material skipped"), Lua.Contains(TEXT("M_Missing")));
	TestFalse(TEXT("Missing mesh skipped"), Lua.Contains(TEXT("SM_Missing")));
	const FString Call = TEXT("\nSpawnProp(");
	TestEqual(TEXT("Spawned Props"), (Lua.Len() - Lua.Replace(*Call, TEXT("")).Len()) / Call.Len(), 3);
	TestTrue(TEXT("Markers grouped by name"), Lua.Contains(TEXT("[\"shop\"] = {")));
	TestTrue(TEXT("Marker tags escaped"), Lua.Contains(TEXT("tags = { \"team-red\", \"a\\\"b\" }")));
	TestTrue(TEXT("Exported"), Lua.EndsWith(TEXT("Package.Export(\"MapData\", MapData)\n")));
	TestEqual(TEXT("Warnings: missing material, missing mesh, no mesh, unnamed Marker"), Warnings.Num(), 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanosLevelContentTest, "NanosWorldADK.LevelContent", TestFlags)
bool FNanosLevelContentTest::RunTest(const FString& Parameters)
{
	FNanosTestAssets Assets;
	UWorld* Level = Assets.AddLevel(TEXT("/Game/ADKTestContent/Maps/ContentLevel"));

	Level->SpawnActor<APlayerStart>(FVector(0, 0, 100), FRotator::ZeroRotator);

	ANanosWorldProp* Prop = Level->SpawnActor<ANanosWorldProp>(FVector(100, 0, 0), FRotator::ZeroRotator);
	Prop->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Prop->GetStaticMeshComponent()->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")));

	ANanosWorldMarker* Marker = Level->SpawnActor<ANanosWorldMarker>(FVector(200, 0, 0), FRotator::ZeroRotator);
	Marker->MarkerName = TEXT("shop");
	Marker->MarkerTags = { TEXT("team-red") };

	FNanosMapPackage MapPackage;
	MapPackage.LevelPackageName = TEXT("/Game/ADKTestContent/Maps/ContentLevel");
	const FNanosLevelContent Content = MapPackage.FindLevelContent();

	TestEqual(TEXT("Spawn points"), Content.SpawnPoints.Num(), 1);

	if (TestEqual(TEXT("Props"), Content.Props.Num(), 1))
	{
		TestEqual(TEXT("Prop mesh"), Content.Props[0].StaticMeshPackageName, FString(TEXT("/Engine/BasicShapes/Cube")));
		TestTrue(TEXT("Prop material"), Content.Props[0].MaterialPackageNames.Num() >= 1 && Content.Props[0].MaterialPackageNames[0] == TEXT("/Engine/BasicShapes/BasicShapeMaterial"));
		TestTrue(TEXT("Prop location"), Content.Props[0].Transform.GetLocation().Equals(FVector(100, 0, 0)));
	}

	if (TestEqual(TEXT("Markers"), Content.Markers.Num(), 1))
	{
		TestEqual(TEXT("Marker name"), Content.Markers[0].Name, FString(TEXT("shop")));
		TestEqual(TEXT("Marker tags"), Content.Markers[0].Tags, TArray<FString>({ TEXT("team-red") }));
	}

	TestTrue(TEXT("Props and Markers are editor-only"), Prop->IsEditorOnly() && Marker->IsEditorOnly());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanosMapPackageNamesTest, "NanosWorldADK.MapPackageNames", TestFlags)
bool FNanosMapPackageNamesTest::RunTest(const FString& Parameters)
{
	FNanosTestAssets Assets;
	UNanosAssetPackInfo* InfoA = Assets.AddPackInfo(TEXT("adk-test-names-a"), TEXT("/Game/ADKTestNamesA"));
	UNanosAssetPackInfo* InfoB = Assets.AddPackInfo(TEXT("adk-test-names-b"), TEXT("/Game/ADKTestNamesB"));

	FNanosTestAssets::AddMapPackage(InfoA, Assets.AddLevel(TEXT("/Game/ADKTestNamesA/Maps/One")), TEXT("adk-test-same"));
	FNanosTestAssets::AddMapPackage(InfoA, Assets.AddLevel(TEXT("/Game/ADKTestNamesA/Maps/Two")), TEXT("!!!"));
	FNanosTestAssets::AddMapPackage(InfoB, Assets.AddLevel(TEXT("/Game/ADKTestNamesB/Maps/Three")), TEXT("adk-test-same"));

	const TArray<FNanosAssetPack> ProjectPacks = FNanosAssetPack::FindAll();
	const FNanosAssetPack* PackA = FNanosAssetPack::FindByName(ProjectPacks, TEXT("adk-test-names-a"));

	if (!TestTrue(TEXT("Pack found"), PackA != nullptr))
		return false;

	TestEqual(TEXT("Map Packages of the Asset Pack"), FNanosMapPackage::GetForPack(*PackA).Num(), 2);

	const TArray<FString> Errors = FNanosMapPackage::ValidateNames({ *PackA });
	TestEqual(TEXT("Errors: empty name, shared name"), Errors.Num(), 2);
	TestTrue(TEXT("Shared name reported"), Errors.ContainsByPredicate([](const FString& Error) { return Error.Contains(TEXT("'adk-test-same'")); }));
	TestTrue(TEXT("Empty name reported"), Errors.ContainsByPredicate([](const FString& Error) { return Error.Contains(TEXT("no valid name")); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanosInstallTest, "NanosWorldADK.Install", TestFlags)
bool FNanosInstallTest::RunTest(const FString& Parameters)
{
	FNanosTestAssets Assets;
	Assets.AddPackInfo(TEXT("adk-test-install"), TEXT("/Game/ADKTestInstall"));

	const TArray<FNanosAssetPack> ProjectPacks = FNanosAssetPack::FindAll();
	const FNanosAssetPack* Pack = FNanosAssetPack::FindByName(ProjectPacks, TEXT("adk-test-install"));

	if (!TestTrue(TEXT("Pack found"), Pack != nullptr))
		return false;

	// A fake cook output and game folder, both inside Saved
	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	const FString CookedFolder = Pack->GetCookedFolder(TEXT("ADKTestInstall"));
	const FString GameFolder = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("ADKTests/Game")));
	const FString InstalledFolder = FPaths::Combine(GameFolder, TEXT("Server/Assets/adk-test-install/ADKTestInstall"));

	PlatformFile.DeleteDirectoryRecursively(*CookedFolder);
	PlatformFile.DeleteDirectoryRecursively(*GameFolder);
	FFileHelper::SaveStringToFile(TEXT("a"), *FPaths::Combine(CookedFolder, TEXT("A.uasset")));

	FString Error;
	if (!TestTrue(TEXT("First install"), NanosInstaller::InstallPack(*Pack, {}, GameFolder, Error)))
		AddInfo(Error);

	TestTrue(TEXT("Cooked file installed"), FPaths::FileExists(FPaths::Combine(InstalledFolder, TEXT("A.uasset"))));
	TestTrue(TEXT("Assets.toml written"), FPaths::FileExists(FPaths::Combine(GameFolder, TEXT("Server/Assets/adk-test-install/Assets.toml"))));

	// A deleted asset doesn't stay behind
	PlatformFile.DeleteFile(*FPaths::Combine(CookedFolder, TEXT("A.uasset")));
	FFileHelper::SaveStringToFile(TEXT("b"), *FPaths::Combine(CookedFolder, TEXT("B.uasset")));

	TestTrue(TEXT("Second install"), NanosInstaller::InstallPack(*Pack, {}, GameFolder, Error));
	TestFalse(TEXT("Deleted asset removed"), FPaths::FileExists(FPaths::Combine(InstalledFolder, TEXT("A.uasset"))));
	TestTrue(TEXT("New asset installed"), FPaths::FileExists(FPaths::Combine(InstalledFolder, TEXT("B.uasset"))));
	TestFalse(TEXT("No staging left"), PlatformFile.DirectoryExists(*FPaths::Combine(GameFolder, TEXT("Server/.nanos-adk-staging/adk-test-install"))));
	TestFalse(TEXT("No previous install left"), PlatformFile.DirectoryExists(*FPaths::Combine(GameFolder, TEXT("Server/.nanos-adk-previous/adk-test-install"))));

	// A folder kept open (Explorer, a running server) can't move, so the files are replaced in place
	FFileHelper::SaveStringToFile(TEXT("c"), *FPaths::Combine(CookedFolder, TEXT("C.uasset")));
	FFileHelper::SaveStringToFile(TEXT("b2"), *FPaths::Combine(CookedFolder, TEXT("B.uasset")));

	{
		const HANDLE OpenFolder = CreateFileW(*InstalledFolder, FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
		TestTrue(TEXT("Folder opened"), OpenFolder != INVALID_HANDLE_VALUE);

		if (!TestTrue(TEXT("Install while the folder is open"), NanosInstaller::InstallPack(*Pack, {}, GameFolder, Error)))
			AddInfo(Error);

		CloseHandle(OpenFolder);
	}

	FString Installed;
	FFileHelper::LoadFileToString(Installed, *FPaths::Combine(InstalledFolder, TEXT("B.uasset")));
	TestEqual(TEXT("File in use replaced"), Installed, FString(TEXT("b2")));
	TestTrue(TEXT("New file installed in place"), FPaths::FileExists(FPaths::Combine(InstalledFolder, TEXT("C.uasset"))));
	TestFalse(TEXT("No staging left after replacing in place"), PlatformFile.DirectoryExists(*FPaths::Combine(GameFolder, TEXT("Server/.nanos-adk-staging/adk-test-install"))));

	// A file locked for writing can't be replaced at all, the install fails and the file stays
	{
		TUniquePtr<IFileHandle> Locked(PlatformFile.OpenWrite(*FPaths::Combine(InstalledFolder, TEXT("C.uasset")), true));
		TestFalse(TEXT("Install while a file is locked fails"), NanosInstaller::InstallPack(*Pack, {}, GameFolder, Error));
	}

	TestTrue(TEXT("Locked file kept"), FPaths::FileExists(FPaths::Combine(InstalledFolder, TEXT("C.uasset"))));

	PlatformFile.DeleteDirectoryRecursively(*CookedFolder);
	PlatformFile.DeleteDirectoryRecursively(*FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("ADKTests")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanosExtensionTest, "NanosWorldADK.Extension", TestFlags)
bool FNanosExtensionTest::RunTest(const FString& Parameters)
{
	FNanosMapPackageExtension Checks;
	TestTrue(TEXT("Custom data added"), Checks.AddCustomData(TEXT("shops"), TEXT("2")));
	TestFalse(TEXT("Custom data key taken"), Checks.AddCustomData(TEXT("shops"), TEXT("3")));
	TestFalse(TEXT("Empty key"), Checks.AddCustomData(FString(), TEXT("1")));
	TestTrue(TEXT("File added"), Checks.AddFile(TEXT("Server/Shops.lua"), TEXT("-- shops")));
	TestFalse(TEXT("File path taken"), Checks.AddFile(TEXT("Server/Shops.lua"), TEXT("")));
	TestFalse(TEXT("ADK file"), Checks.AddFile(TEXT("server/mapdata.lua"), TEXT("")));
	TestFalse(TEXT("Creator's Index.lua"), Checks.AddFile(TEXT("Server/Index.lua"), TEXT("")));
	TestFalse(TEXT("Outside the folder"), Checks.AddFile(TEXT("../Other/Package.toml"), TEXT("")));
	TestFalse(TEXT("Absolute path"), Checks.AddFile(TEXT("C:/Temp/a.lua"), TEXT("")));

	FNanosTestAssets Assets;
	UNanosAssetPackInfo* Info = Assets.AddPackInfo(TEXT("adk-test-extension"), TEXT("/Game/ADKTestExtension"));
	FNanosTestAssets::AddMapPackage(Info, Assets.AddLevel(TEXT("/Game/ADKTestExtension/Maps/Arena")), TEXT("adk-test-arena"));
	Info->MapPackages[0].CustomData.Add(TEXT("theme"), TEXT("desert"));

	const TArray<FNanosAssetPack> ProjectPacks = FNanosAssetPack::FindAll();
	const FNanosAssetPack* Pack = FNanosAssetPack::FindByName(ProjectPacks, TEXT("adk-test-extension"));

	if (!TestTrue(TEXT("Pack found"), Pack != nullptr))
		return false;

	const TArray<FNanosMapPackage> MapPackages = FNanosMapPackage::GetForPack(*Pack);

	if (!TestEqual(TEXT("Map Packages"), MapPackages.Num(), 1))
		return false;

	bool bPackInfoKeyRefused = false;

	const FDelegateHandle Handle = FNanosWorldADK::OnGenerateMapPackage().AddLambda([&bPackInfoKeyRefused](const FNanosMapPackageContext& Context, FNanosMapPackageExtension& Extension)
	{
		bPackInfoKeyRefused = !Extension.AddCustomData(TEXT("theme"), TEXT("forest"));
		Extension.AddCustomData(TEXT("shops"), TEXT("2"));
		Extension.AddMapDataLua(TEXT("print(\"from an extension\")"));
		Extension.AddFile(TEXT("Server/Shops.lua"), TEXT("-- shops of ") + Context.MapPackage.Name);
		Extension.AddWarning(TEXT("extension warning"));
	});

	const FNanosMapPackageFiles Output = MapPackages[0].Generate(*Pack, TEXT("Arena"), {});
	FNanosWorldADK::OnGenerateMapPackage().Remove(Handle);

	const FString* Toml = Output.Files.Find(TEXT("Package.toml"));
	const FString* Lua = Output.Files.Find(TEXT("Server/MapData.lua"));
	const FString* Shops = Output.Files.Find(TEXT("Server/Shops.lua"));

	if (!TestTrue(TEXT("Generated files"), Toml && Lua && Shops))
		return false;

	TestTrue(TEXT("Asset Pack Info's key kept"), bPackInfoKeyRefused && Toml->Contains(TEXT("theme = \"desert\"")) && !Toml->Contains(TEXT("forest")));
	TestTrue(TEXT("Extension's custom data"), Toml->Contains(TEXT("shops = \"2\"")));
	TestTrue(TEXT("Map asset"), Toml->Contains(TEXT("\"adk-test-extension::Arena\"")));
	TestTrue(TEXT("Extension's Lua before the export"), Lua->Find(TEXT("print(\"from an extension\")")) != INDEX_NONE && Lua->Find(TEXT("print(\"from an extension\")")) < Lua->Find(TEXT("Package.Export")));
	TestEqual(TEXT("Extension's file"), *Shops, FString(TEXT("-- shops of adk-test-arena")));
	TestTrue(TEXT("Extension's warning"), Output.Warnings.Contains(TEXT("extension warning")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanosThumbnailTest, "NanosWorldADK.Thumbnail", TestFlags)
bool FNanosThumbnailTest::RunTest(const FString& Parameters)
{
	// Rendering needs a GPU, so it's skipped with -nullrhi; the PNG stays in Saved/ADKTests/Thumbnails to look at
	if (!FApp::CanEverRender())
	{
		AddInfo(TEXT("Skipped without rendering (-nullrhi)"));
		return true;
	}

	FNanosPackAsset Asset;
	Asset.PackageName = TEXT("/Engine/EditorMeshes/ColorCalibrator/SM_ColorCalibrator");
	Asset.Key = TEXT("SM_ColorCalibrator");
	Asset.Category = NanosAssetCategory::StaticMeshes;

	const FString PackFolder = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("ADKTests")));
	const FString File = FPaths::Combine(PackFolder, TEXT("Thumbnails/SM_ColorCalibrator.png"));
	IFileManager::Get().Delete(*File);

	TestTrue(TEXT("Rendered"), NanosThumbnails::Install({ Asset }, PackFolder, true).IsEmpty());

	TArray<uint8> Png;

	if (!TestTrue(TEXT("PNG written"), FFileHelper::LoadFileToArray(Png, *File)))
		return false;

	IImageWrapperModule& ImageWrapper = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	const TSharedPtr<IImageWrapper> Image = ImageWrapper.CreateImageWrapper(EImageFormat::PNG);
	TArray<uint8> Pixels;

	if (!TestTrue(TEXT("PNG readable"), Image->SetCompressed(Png.GetData(), Png.Num()) && Image->GetRaw(ERGBFormat::BGRA, 8, Pixels)))
		return false;

	// The corner is background, and the asset (a chrome, a grey and a skin ball) isn't dark
	TestEqual(TEXT("Transparent corner"), Pixels[3], uint8(0));

	double Brightness = 0.0;
	int32 Opaque = 0;

	for (int32 Index = 0; Index + 3 < Pixels.Num(); Index += 4)
	{
		if (Pixels[Index + 3] < 250)
			continue;

		Brightness += (Pixels[Index] + Pixels[Index + 1] + Pixels[Index + 2]) / 3.0;
		Opaque++;
	}

	Brightness = Opaque > 0 ? Brightness / Opaque : 0.0;
	AddInfo(FString::Printf(TEXT("Opaque pixels: %d, average brightness: %.1f"), Opaque, Brightness));
	TestTrue(TEXT("Asset visible"), Opaque > 10000);
	TestTrue(TEXT("Not dark"), Brightness > 60.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNanosBusyPortTest, "NanosWorldADK.BusyPort", TestFlags)
bool FNanosBusyPortTest::RunTest(const FString& Parameters)
{
	// Another process's server, here a socket of the test on a port nothing else uses
	constexpr int32 Port = 47123;
	ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	FSocket* Server = Sockets->CreateSocket(NAME_DGram, TEXT("nanos world ADK test server"), false);
	const TSharedRef<FInternetAddr> Address = Sockets->CreateInternetAddr();
	Address->SetAnyAddress();
	Address->SetPort(Port);

	if (!TestTrue(TEXT("Test socket bound"), Server && Server->Bind(*Address)))
		return false;

	TestEqual(TEXT("Port in use found"), FNanosPlaySession::FindBusyPort({ Port + 1, Port }), Port);
	Sockets->DestroySocket(Server);
	TestEqual(TEXT("Port free once closed"), FNanosPlaySession::FindBusyPort({ Port, Port + 1 }), static_cast<int32>(INDEX_NONE));
	return true;
}

#endif
