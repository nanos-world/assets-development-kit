# nanos world ADK (Assets Development Kit)

The official Unreal Engine project for creating nanos world Asset Packs. It has the same engine version and rendering settings as nanos world, and comes with the **nanos world ADK** plugin, which creates, cooks and installs your Asset Packs and plays them in nanos world straight from the editor.

> [!WARNING]
> This is an early preview. Things will change.

More information: https://docs.nanos-world.com/docs/next/assets-modding/creating-assets/adk-assets-development-kit


## Requirements

- Unreal Engine **5.7**, installed from the Epic Games Launcher
- nanos world installed through Steam (the game or the Playtest)


## Getting Started

1. Download the latest release from [Releases](https://github.com/nanos-world/assets-development-kit/releases) and extract it. The release has the plugin already built; this repository has only its source (see [Changing the Plugin](#changing-the-plugin)).
2. Open `NanosWorldADK.uproject`.
3. The editor opens the **Basic** map. Click the arrow next to the **nanos world** button in the toolbar and choose **Asset Packs**.
4. Create a new Asset Pack: give it a title, and choose the folders it ships (new or existing). Optionally it creates a starter map, a copy of the Basic map, in its first folder.
5. Create or import your assets inside the Asset Pack's folders.

You can also right-click a folder in the Content Browser and choose **Make Asset Pack** or **Add to Asset Pack**.


## Asset Packs

An Asset Pack is described by its **Asset Pack Info**, an asset in `Content/AssetPackInfo/` named after the Asset Pack (e.g. `my-map-assets`). It holds:

- the Asset Pack name, title, author and version
- the **Unreal Folders** it ships: top-level folders in `Content/` (`/Game/MyMapAssets`), or content-only plugins in `Plugins/AssetPacks/` (`/MyMapAssets`)
- the other Asset Packs it requires
- its **Map Packages**: every Level saved in the Asset Pack gets one, with its name, title, compatible game-modes and custom data

The Asset Pack Info itself is never shipped. When installed, the Asset Pack gets an `Assets.toml` listing every asset scripts can reference, and each Map Package gets its own `Package.toml` with the Level's spawn points.

### Props and Markers

Two actors (in **Place Actors**; Static Mesh Actors already in the Level become Props with right-click → **Convert to nanos world Prop**, in the viewport or the Outliner) put simple content in a Map Package without writing Lua:

- **nanos world Prop**: a static mesh from the Asset Pack, its requirements or nanos world's content, spawned as a `Prop` where it was placed (scale included)
- **nanos world Marker**: a name and tags, e.g. `shop` or `capture-point`, for game-modes to use as they like

Both are editor-only, so they never ship inside the Level. On install they're written to the Map Package's `Server/MapData.lua`, which spawns the Props and exports a `MapData` table:

```lua
for _, marker in ipairs(MapData.Markers["shop"] or {}) do
	SpawnShop(marker.location, marker.rotation, marker.tags)
end
```

`MapData.lua` is overwritten on every install. `Server/Index.lua` is created once with `Package.Require("MapData.lua")` and is yours to extend. For anything more complex (Weapons, Vehicles, Blueprints, per-object options), write your own Lua or use Forge.

### Thumbnails

On install, every mesh and actor Blueprint of the Asset Pack gets a thumbnail with a transparent background in `Server/Assets/<pack-name>/Thumbnails/<key>.png`, the folder spawn menus (like the Sandbox's) read. The folder is kept between installs, so only new or changed assets are rendered again; **Regenerate Thumbnails** in the Asset Packs tab renders them all again in the installed pack, without cooking. Turn it off in the settings (**Generate Thumbnails**).

`Content/NanosWorld/` holds nanos world's own content, with the same paths as in the game: use it freely, but it's read-only and never part of a pack, the game always uses its own copy. `/Engine/` is read-only for the same reason.


## Playing in nanos world

With a Level of your Asset Pack open, press the **nanos world** button in the toolbar. The plugin will:

1. Check the Asset Pack for content nanos world doesn't have, which would show up invisible or broken in game.
2. Cook the Asset Pack.
3. Copy it to the game's `Server/Assets/<pack-name>/`, with its `Assets.toml` and Map Packages.
4. Start a local server with your Level, and the game connected to it.

While the server is running, pressing Play again cooks and installs the changes and reloads them on the server. The game is found automatically through Steam. To choose between the game and the Playtest, or to change the port, the game-mode or the game folder, click the arrow next to the **nanos world** button and choose **Settings...** (or **Edit → Editor Preferences → Plugins → nanos world ADK**).


## Repository Structure

| Path | What it holds |
|---|---|
| `Config/` | Project settings matching nanos world (rendering, physics, collision) |
| `Content/NanosWorld/` | nanos world's own content and the Basic map, read-only |
| `Content/AssetPackInfo/` | The Asset Pack Info of each Asset Pack |
| `Content/<Folder>/` | Your Asset Packs' folders |
| `Plugins/AssetPacks/` | Asset Packs shipped as content-only plugins |
| `Plugins/NanosWorldADK/` | The nanos world ADK editor plugin |


## The nanos world ADK Plugin

A single editor module, `NanosWorldADKEditor`, in `Plugins/NanosWorldADK/Source/NanosWorldADKEditor/Private/`:

| Folder or file | What it does |
|---|---|
| `NanosWorldADKEditorModule.cpp` | Starts everything: menus, the Asset Packs tab, the read-only folders, new Levels getting a Map Package |
| `NanosWorldADKSettings`, `NanosToml` | The plugin's settings, and writing TOML values |
| `AssetPacks/` | Asset Packs: finding, creating and validating them (`NanosAssetPack`), what they ship and `Assets.toml` (`NanosAssetPackExport.cpp`), and the Asset Pack Info asset |
| `MapPackages/` | Map Packages (`Package.toml`, `MapData.lua`), and the nanos world Prop and Marker actors |
| `Play/` | The Play flow (`NanosPlaySession`), installing in the game (`NanosInstaller`), running the cook and the server (`NanosProcess`), and finding the game through Steam |
| `Thumbnails/` | Thumbnails rendered on install |
| `UI/` | The toolbar button, the Asset Packs tab, the new Asset Pack window and the plugin's style |
| `Menus/` | The Content Browser folder menu and the actor context menu |
| `Tests/` | The automation tests |

### Changing the Plugin

A clone of this repository has the plugin's source only, so it must be built: install Visual Studio 2022 with the **Game development with C++** workload, open `NanosWorldADK.uproject` and press **Yes** when asked to rebuild the missing modules. To change it:

1. Close the editor.
2. Edit the code, then build from Visual Studio (right-click `NanosWorldADK.uproject` → **Generate Visual Studio project files**, then build **Development Editor**), or from the command line:

   ```powershell
   & "<UE_5.7>\Engine\Build\BatchFiles\Build.bat" UnrealEditor Win64 Development -Project="<repo>\NanosWorldADK.uproject" -WaitMutex -NoHotReload
   ```

3. Open the editor again.

### Tests

The plugin's automation tests (`Private/Tests/`) cover the generated files (`Assets.toml`, `Package.toml`, `MapData.lua`), name validation, Level content, installing, the extension API and thumbnails. They run without opening the editor, and the results are in `Saved/Logs/NanosWorldADK.log`; with `-nullrhi` the thumbnail test is skipped, use `-RenderOffscreen` to run it (its PNG stays in `Saved/ADKTests/Thumbnails`):

```powershell
& "<UE_5.7>\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "<repo>\NanosWorldADK.uproject" "-ExecCmds=Automation RunTests NanosWorldADK; Quit" -unattended -nullrhi -nosplash
```

In the editor, they're also in **Tools → Session Frontend → Automation**, under NanosWorldADK.

Pull requests are welcome. Follow the existing style: tabs, Allman braces, one-line comments with no trailing period.


## Creating Plugins on Top of the ADK

Other editor plugins (your own tools, or community ones like Forge) can live in the same project and extend the ADK through its public C++ API, in `Plugins/NanosWorldADK/Source/NanosWorldADKEditor/Public/`. Put them in `Plugins/`, with an editor module loaded at `PostEngineInit`, and depend on the ADK:

```json
"Plugins": [ { "Name": "NanosWorldADK", "Enabled": true } ]
```

```csharp
PrivateDependencyModuleNames.Add("NanosWorldADKEditor");
```

### The API

`NanosWorldADK.h` is the entry point, `FNanosWorldADK`:

| Member | What it's for |
|---|---|
| `OnPrepareCook()` | Before a cook or Play saves and cooks the packs: generate or update their content here, so it's cooked too |
| `OnGenerateMapPackage()` | For each Map Package being generated: add `[custom_data]`, Lua run inside `MapData.lua`, or files of your own |
| `OnPackInstalled()` | Each pack installed in the game, with its `Server/Assets/<pack-name>` folder |
| `OnFinished()` | A cook, Cook & Install or Play ended, successful or not |
| `PlayLevel()`, `CookPack()`, `CanStart()` | Play a pack on a Level, or cook and install it |
| `OptionsMenuName` | The nanos world toolbar button's dropdown menu |

The other public headers give the data: `FNanosAssetPack` (finding packs with `FindAll`, `FindByName`, `FromPackageName`, their folders, shipped assets and requirements), the `UNanosAssetPackInfo` asset, `FNanosMapPackage` (Map Packages, the Level's content, and `GetAssetReferences`, the `pack::key` scripts use for each asset), and the `ANanosWorldProp` and `ANanosWorldMarker` actors.

### Adding to Map Packages

```cpp
FNanosWorldADK::OnGenerateMapPackage().AddLambda([](const FNanosMapPackageContext& Context, FNanosMapPackageExtension& Extension)
{
	Extension.AddCustomData(TEXT("shops"), TEXT("3"));
	Extension.AddMapDataLua(TEXT("Package.Require(\"Shops.lua\")"));
	Extension.AddFile(TEXT("Server/Shops.lua"), TEXT("-- spawned by My Tool"));
});
```

The context has the Asset Pack, the Map Package, the Level's content (PlayerStarts, Props, Markers) and the asset references. `AddCustomData` and `AddFile` return false instead of replacing what the Asset Pack Info or another plugin added, and the ADK's own files (`Package.toml`, `Server/MapData.lua`) and the creator's `Server/Index.lua` can't be replaced.

### Adding Entries to the nanos world Menu

```cpp
UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateLambda([this]()
{
	FToolMenuOwnerScoped OwnerScoped(this);

	UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(FNanosWorldADK::OptionsMenuName);
	FToolMenuSection& Section = Menu->FindOrAddSection(TEXT("MyTool"), INVTEXT("My Tool"));
	Section.AddMenuEntry(TEXT("DoSomething"), INVTEXT("Do Something"), INVTEXT("Does something useful"), FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([]() { /* ... */ })));
}));
```

Add `ToolMenus` to your module's dependencies, and call `UToolMenus::UnregisterOwner(this)` on shutdown. The same works for the Content Browser folder menu (`ContentBrowser.FolderContextMenu`) and the actor context menu (`LevelEditor.ActorContextMenu`), where the ADK uses the `NanosWorld` section.

Remove your delegates on shutdown too. If your plugin needs something the API doesn't have, open an issue describing it, so it can be added instead of copying the ADK's code.


## License

The code and configuration in this repository are released under the [MIT License](LICENSE). nanos world and all associated names, logos and designs are trademarks of Go Horse Studios.
