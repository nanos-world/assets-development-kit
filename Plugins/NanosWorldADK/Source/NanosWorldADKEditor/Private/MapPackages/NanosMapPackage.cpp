#include "MapPackages/NanosMapPackage.h"
#include "AssetPacks/NanosAssetPack.h"
#include "AssetPacks/NanosAssetPackInfo.h"
#include "MapPackages/NanosMapActors.h"
#include "NanosWorldADK.h"
#include "NanosToml.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "FileHelpers.h"
#include "GameFramework/PlayerStart.h"
#include "Misc/PackageName.h"
#include "WorldPartition/WorldPartitionActorDesc.h"
#include "WorldPartition/WorldPartitionActorDescUtils.h"

// Default Map Package name of a Level: its name in dash-case, never the Asset Pack's own name, as both are Store Resources
static FString GetDefaultName(const FNanosAssetPack& Pack, const FString& LevelPackageName)
{
	const FString Name = FNanosAssetPack::ToPackName(FPackageName::GetShortName(LevelPackageName));
	return Name == Pack.Name ? Name + TEXT("-map") : Name;
}

TArray<FNanosMapPackage> FNanosMapPackage::GetForPack(const FNanosAssetPack& Pack)
{
	TArray<FNanosMapPackage> MapPackages;
	const UNanosAssetPackInfo* Info = Pack.LoadInfo();

	if (!Info)
		return MapPackages;

	const TArray<FString> Levels = Pack.GetLevelPackageNames();

	for (const FNanosMapPackageSettings& Settings : Info->MapPackages)
	{
		// Entries pointing to a Level that was deleted or isn't in this pack generate nothing
		const FString Level = Settings.Level.ToSoftObjectPath().GetLongPackageName();

		if (!Levels.Contains(Level))
			continue;

		FNanosMapPackage MapPackage;
		MapPackage.LevelPackageName = Level;
		MapPackage.Name = Settings.PackageName.IsEmpty() ? GetDefaultName(Pack, Level) : FNanosAssetPack::SanitizePackName(Settings.PackageName);
		MapPackage.Title = Settings.Title.IsEmpty() ? FPackageName::GetShortName(Level) : Settings.Title;
		MapPackage.CompatibleGameModes = Settings.CompatibleGameModes;
		MapPackage.bEnableWaterBuoyancy = Settings.bEnableWaterBuoyancy;
		MapPackage.CustomData = Settings.CustomData;
		MapPackages.Add(MoveTemp(MapPackage));
	}

	return MapPackages;
}

TArray<FString> FNanosMapPackage::ValidateNames(const TArray<FNanosAssetPack>& Packs)
{
	TArray<FString> Errors;

	// Map Packages of the whole project, as another Asset Pack's installed Map Package would be overwritten too
	TMap<FString, TPair<FString, FString>> OwnersByName;

	for (const FNanosAssetPack& Pack : FNanosAssetPack::FindAll())
	{
		const bool bIsChecked = Packs.ContainsByPredicate([&Pack](const FNanosAssetPack& Item) { return Item.Name == Pack.Name; });

		for (const FNanosMapPackage& MapPackage : GetForPack(Pack))
		{
			const TPair<FString, FString>* Other = OwnersByName.Find(MapPackage.Name);

			if (MapPackage.Name.IsEmpty())
			{
				if (bIsChecked)
					Errors.Add(FString::Printf(TEXT("%s: the Map Package of %s has no valid name"), *Pack.Name, *MapPackage.LevelPackageName));
			}
			else if (Other && (bIsChecked || Packs.ContainsByPredicate([Other](const FNanosAssetPack& Item) { return Item.Name == Other->Key; })))
			{
				Errors.Add(FString::Printf(TEXT("%s (%s) and %s (%s) both have the Map Package name '%s'"), *Other->Value, *Other->Key, *MapPackage.LevelPackageName, *Pack.Name, *MapPackage.Name));
			}
			else if (!Other)
			{
				OwnersByName.Add(MapPackage.Name, { Pack.Name, MapPackage.LevelPackageName });
			}
		}
	}

	return Errors;
}

bool FNanosMapPackage::AddEntry(const FNanosAssetPack& Pack, const FString& LevelPackageName, bool bSave)
{
	UNanosAssetPackInfo* Info = Pack.LoadInfo();

	if (!Info || Info->MapPackages.ContainsByPredicate([&LevelPackageName](const FNanosMapPackageSettings& Entry) { return Entry.Level.ToSoftObjectPath().GetLongPackageName() == LevelPackageName; }))
		return false;

	FNanosMapPackageSettings Entry;
	Entry.Level = TSoftObjectPtr<UWorld>(FSoftObjectPath(LevelPackageName + TEXT(".") + FPackageName::GetShortName(LevelPackageName)));
	Entry.PackageName = GetDefaultName(Pack, LevelPackageName);
	Entry.Title = FPackageName::GetShortName(LevelPackageName);

	Info->Modify();
	Info->MapPackages.Add(MoveTemp(Entry));
	Info->MarkPackageDirty();

	return !bSave || UEditorLoadingAndSavingUtils::SavePackages({ Info->GetPackage() }, true);
}

// Lua string literal, escaped
static FString LuaString(const FString& Value)
{
	return TEXT("\"") + Value.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")).Replace(TEXT("\n"), TEXT("\\n")).Replace(TEXT("\r"), TEXT("\\r")) + TEXT("\"");
}

static FString LuaVector(const FVector& Vector)
{
	return FString::Printf(TEXT("Vector(%.2f, %.2f, %.2f)"), Vector.X, Vector.Y, Vector.Z);
}

static FString LuaRotator(const FRotator& Rotator)
{
	return FString::Printf(TEXT("Rotator(%.2f, %.2f, %.2f)"), Rotator.Pitch, Rotator.Yaw, Rotator.Roll);
}

FNanosLevelContent FNanosMapPackage::FindLevelContent() const
{
	FNanosLevelContent Content;
	const FString ObjectPath = LevelPackageName + TEXT(".") + FPackageName::GetShortName(LevelPackageName);

	// Loading a World Partition Level doesn't load its cells, only its persistent level
	if (const UWorld* World = LoadObject<UWorld>(nullptr, *ObjectPath); World && World->PersistentLevel)
	{
		for (const AActor* Actor : World->PersistentLevel->Actors)
		{
			// Actors in their own packages (World Partition) are read below, loaded or not
			if (!Actor || Actor->IsPackageExternal())
				continue;

			if (Actor->IsA<APlayerStart>())
				Content.SpawnPoints.Add(Actor->GetActorTransform());
			else if (const ANanosWorldProp* Prop = Cast<ANanosWorldProp>(Actor))
				Content.Props.Add({ Prop->GetActorTransform(), Prop->GetStaticMeshPackageName(), Prop->GetMaterialPackageNames() });
			else if (const ANanosWorldMarker* Marker = Cast<ANanosWorldMarker>(Actor))
				Content.Markers.Add({ Marker->GetActorTransform(), Marker->MarkerName, Marker->MarkerTags });
		}
	}

	IAssetRegistry& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();

	FARFilter Filter;
	Filter.PackagePaths.Add(FName(ULevel::GetExternalActorsPath(LevelPackageName)));
	Filter.bRecursivePaths = true;
	Filter.ClassPaths.Add(APlayerStart::StaticClass()->GetClassPathName());
	Filter.ClassPaths.Add(ANanosWorldProp::StaticClass()->GetClassPathName());
	Filter.ClassPaths.Add(ANanosWorldMarker::StaticClass()->GetClassPathName());
	Filter.bRecursiveClasses = true;

	TArray<FAssetData> ExternalActors;
	AssetRegistry.GetAssets(Filter, ExternalActors);

	for (const FAssetData& ExternalActor : ExternalActors)
	{
		const TUniquePtr<FWorldPartitionActorDesc> ActorDesc = FWorldPartitionActorDescUtils::GetActorDescriptorFromAssetData(ExternalActor);
		const UClass* Class = ExternalActor.GetClass();

		if (!ActorDesc || !Class)
			continue;

		if (Class->IsChildOf<APlayerStart>())
		{
			Content.SpawnPoints.Add(ActorDesc->GetActorTransform());
		}
		else if (Class->IsChildOf<ANanosWorldProp>())
		{
			// Slots keep their place, so empty lines (materials not overridden) are kept
			TArray<FString> Materials;
			ExternalActor.GetTagValueRef<FString>(ANanosWorldProp::MaterialsTag).ParseIntoArray(Materials, TEXT("\n"), false);
			Content.Props.Add({ ActorDesc->GetActorTransform(), ExternalActor.GetTagValueRef<FString>(ANanosWorldProp::StaticMeshTag), MoveTemp(Materials) });
		}
		else if (Class->IsChildOf<ANanosWorldMarker>())
		{
			TArray<FString> Tags;
			ExternalActor.GetTagValueRef<FString>(ANanosWorldMarker::MarkerTagsTag).ParseIntoArray(Tags, TEXT("\n"));
			Content.Markers.Add({ ActorDesc->GetActorTransform(), ExternalActor.GetTagValueRef<FString>(ANanosWorldMarker::MarkerNameTag), MoveTemp(Tags) });
		}
	}

	return Content;
}

TMap<FString, FString> FNanosMapPackage::GetAssetReferences(const FNanosAssetPack& Pack, const TArray<FNanosPackAsset>& Assets)
{
	TMap<FString, FString> References;

	for (const FNanosPackAsset& Asset : Assets)
		References.Add(Asset.PackageName, Pack.Name + TEXT("::") + Asset.Key);

	for (const FNanosAssetPack& Requirement : Pack.GetLocalRequirements())
	{
		for (const FNanosPackAsset& Asset : Requirement.GetShippedAssets())
			References.Add(Asset.PackageName, Requirement.Name + TEXT("::") + Asset.Key);
	}

	// nanos world's own content has the same paths as in the game, where its key is the asset name
	const FString ReferenceRoot = FString::Printf(TEXT("/Game/%s/"), FNanosAssetPack::ReferenceFolder);
	IAssetRegistry& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();

	TArray<FAssetData> ReferenceAssets;
	AssetRegistry.GetAssetsByPath(FName(ReferenceRoot.LeftChop(1)), ReferenceAssets, true);

	for (const FAssetData& Asset : ReferenceAssets)
		References.Add(Asset.PackageName.ToString(), TEXT("nanos-world::") + Asset.AssetName.ToString());

	return References;
}

FString FNanosMapPackage::BuildMapDataLua(const FNanosLevelContent& Content, const TMap<FString, FString>& AssetReferences, const TArray<FString>& ExtensionLua, TArray<FString>& OutWarnings) const
{
	FString Lua = TEXT("-- Generated by the nanos world ADK from the Level ") + LevelPackageName + TEXT(", changes are overwritten on every install\n");
	Lua += TEXT("-- Place nanos world Props and nanos world Markers in the Level to change it\n\n");

	// Markers sharing a name are listed together, sorted so the file only changes when the Level does
	TMap<FString, TArray<const FNanosLevelContent::FMarker*>> MarkersByName;

	for (const FNanosLevelContent::FMarker& Marker : Content.Markers)
	{
		if (Marker.Name.IsEmpty())
			OutWarnings.Add(FString::Printf(TEXT("A nanos world Marker of %s has no name, so it's skipped"), *LevelPackageName));
		else
			MarkersByName.FindOrAdd(Marker.Name).Add(&Marker);
	}

	MarkersByName.KeySort(TLess<FString>());

	Lua += TEXT("MapData = {\n");
	Lua += TEXT("\t-- Markers by name, e.g. MapData.Markers[\"shop\"][1].location\n");
	Lua += TEXT("\tMarkers = {\n");

	for (const TPair<FString, TArray<const FNanosLevelContent::FMarker*>>& Entry : MarkersByName)
	{
		Lua += TEXT("\t\t[") + LuaString(Entry.Key) + TEXT("] = {\n");

		for (const FNanosLevelContent::FMarker* Marker : Entry.Value)
		{
			TArray<FString> Tags;

			for (const FString& Tag : Marker->Tags)
				Tags.Add(LuaString(Tag));

			Lua += FString::Printf(TEXT("\t\t\t{ location = %s, rotation = %s, tags = { %s } },\n"), *LuaVector(Marker->Transform.GetLocation()), *LuaRotator(Marker->Transform.Rotator()), *FString::Join(Tags, TEXT(", ")));
		}

		Lua += TEXT("\t\t},\n");
	}

	Lua += TEXT("\t},\n\n");
	Lua += TEXT("\t-- Props spawned by the map\n");
	Lua += TEXT("\tProps = {},\n");
	Lua += TEXT("}\n\n");

	Lua += TEXT("-- Spawns a Prop, scaled and with the materials overridden in the Level (by slot, from 0)\n");
	Lua += TEXT("local function SpawnProp(location, rotation, asset, scale, materials)\n");
	Lua += TEXT("\tlocal prop = Prop(location, rotation, asset)\n\n");
	Lua += TEXT("\tif scale then\n");
	Lua += TEXT("\t\tprop:SetScale(scale)\n");
	Lua += TEXT("\tend\n\n");
	Lua += TEXT("\tfor slot, material in pairs(materials or {}) do\n");
	Lua += TEXT("\t\tprop:SetMaterial(material, slot)\n");
	Lua += TEXT("\tend\n\n");
	Lua += TEXT("\ttable.insert(MapData.Props, prop)\n");
	Lua += TEXT("end\n\n");

	for (const FNanosLevelContent::FProp& Prop : Content.Props)
	{
		const FString* Reference = AssetReferences.Find(Prop.StaticMeshPackageName);

		if (!Reference)
		{
			OutWarnings.Add(Prop.StaticMeshPackageName.IsEmpty()
				? FString::Printf(TEXT("A nanos world Prop of %s has no mesh, so it's skipped"), *LevelPackageName)
				: FString::Printf(TEXT("A nanos world Prop of %s uses %s, which isn't in the Asset Pack, its requirements or nanos world's content, so it's skipped"), *LevelPackageName, *Prop.StaticMeshPackageName));

			continue;
		}

		TArray<FString> Materials;

		for (int32 Slot = 0; Slot < Prop.MaterialPackageNames.Num(); Slot++)
		{
			const FString& Material = Prop.MaterialPackageNames[Slot];

			if (Material.IsEmpty())
				continue;

			if (const FString* MaterialReference = AssetReferences.Find(Material))
				Materials.Add(FString::Printf(TEXT("[%d] = %s"), Slot, *LuaString(*MaterialReference)));
			else
				OutWarnings.Add(FString::Printf(TEXT("A nanos world Prop of %s uses the material %s, which isn't in the Asset Pack, its requirements or nanos world's content, so it keeps the mesh's own"), *LevelPackageName, *Material));
		}

		const FVector Scale = Prop.Transform.GetScale3D();
		FString OptionalArguments;

		if (!Scale.Equals(FVector::OneVector) || !Materials.IsEmpty())
			OptionalArguments += TEXT(", ") + (Scale.Equals(FVector::OneVector) ? FString(TEXT("nil")) : LuaVector(Scale));

		if (!Materials.IsEmpty())
			OptionalArguments += TEXT(", { ") + FString::Join(Materials, TEXT(", ")) + TEXT(" }");

		Lua += FString::Printf(TEXT("SpawnProp(%s, %s, %s%s)\n"), *LuaVector(Prop.Transform.GetLocation()), *LuaRotator(Prop.Transform.Rotator()), *LuaString(*Reference), *OptionalArguments);
	}

	// Extensions' Lua (e.g. Forge's), after the Props exist and before MapData is exported
	for (const FString& Chunk : ExtensionLua)
		Lua += TEXT("\n") + Chunk + (Chunk.EndsWith(TEXT("\n")) ? TEXT("") : TEXT("\n"));

	Lua += TEXT("\n-- Lets game-modes and other packages read the Markers and Props\n");
	Lua += TEXT("Package.Export(\"MapData\", MapData)\n");

	return Lua;
}

FString FNanosMapPackage::BuildPackageToml(const FNanosAssetPack& Pack, const FString& LevelKey, const TArray<FTransform>& SpawnPoints, const TMap<FString, FString>& AllCustomData) const
{
	const UNanosAssetPackInfo* Info = Pack.LoadInfo();
	const FString ItemIndent = TEXT("                            ");

	FString Toml = TEXT("# Generated by the nanos world ADK from the Level ") + LevelPackageName + TEXT(", edit its settings in the Asset Pack Info\n\n");
	Toml += NanosToml::Meta(Title, Info ? Info->Author : FString(), Info ? Info->Version : FString());
	Toml += TEXT("# map configurations\n[map]\n");
	Toml += TEXT("    auto_cleanup =          true\n");
	Toml += TEXT("    load_level_entities =   false\n");
	Toml += TEXT("    packages_requirements = ") + NanosToml::StringArray({}, ItemIndent) + TEXT("\n");
	Toml += TEXT("    assets_requirements = ") + NanosToml::StringArray({ Pack.Name }, ItemIndent) + TEXT("\n");
	Toml += TEXT("    compatible_game_modes = ") + NanosToml::StringArray(CompatibleGameModes, ItemIndent) + TEXT("\n");
	Toml += TEXT("    map_asset =             ") + NanosToml::String(Pack.Name + TEXT("::") + LevelKey) + TEXT("\n");
	Toml += TEXT("    spawn_points = [\n");

	for (const FTransform& SpawnPoint : SpawnPoints)
	{
		const FVector Location = SpawnPoint.GetLocation();
		const FRotator Rotation = SpawnPoint.Rotator();
		Toml += FString::Printf(TEXT("                            { location = \"Vector(%.2f, %.2f, %.2f)\", rotation = \"Rotator(%.2f, %.2f, %.2f)\" },\n"), Location.X, Location.Y, Location.Z, Rotation.Pitch, Rotation.Yaw, Rotation.Roll);
	}

	Toml += TEXT("    ]\n");
	Toml += FString::Printf(TEXT("    enable_water_buoyancy = %s\n\n"), bEnableWaterBuoyancy ? TEXT("true") : TEXT("false"));
	Toml += TEXT("# map custom data, read by scripts through Server.GetMapConfig()\n[custom_data]\n");

	for (const TPair<FString, FString>& Entry : AllCustomData)
		Toml += TEXT("    ") + NanosToml::Key(Entry.Key) + TEXT(" = ") + NanosToml::String(Entry.Value) + TEXT("\n");

	return Toml;
}

FNanosMapPackageFiles FNanosMapPackage::Generate(const FNanosAssetPack& Pack, const FString& LevelKey, const TMap<FString, FString>& AssetReferences) const
{
	FNanosMapPackageFiles Output;
	const FNanosLevelContent Content = FindLevelContent();

	if (Content.SpawnPoints.IsEmpty())
		Output.Warnings.Add(FString::Printf(TEXT("%s has no PlayerStart, so the Map Package '%s' has no spawn points and the game-mode decides where players spawn"), *LevelPackageName, *Name));

	// The Asset Pack Info's custom data comes first, so extensions can't replace it
	FNanosMapPackageExtension Extension;
	Extension.CustomData = CustomData;
	FNanosWorldADK::OnGenerateMapPackage().Broadcast({ Pack, *this, Content, AssetReferences }, Extension);

	Output.Files = Extension.Files;
	Output.Warnings.Append(Extension.Warnings);
	Output.Files.Add(TEXT("Package.toml"), BuildPackageToml(Pack, LevelKey, Content.SpawnPoints, Extension.CustomData));
	Output.Files.Add(TEXT("Server/MapData.lua"), BuildMapDataLua(Content, AssetReferences, Extension.MapDataLua, Output.Warnings));
	return Output;
}
