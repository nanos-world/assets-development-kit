#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMeshActor.h"
#include "NanosMapActors.generated.h"

class UArrowComponent;
class UBillboardComponent;

// A Prop placed in a Level, spawned by the Map Package's MapData.lua with its mesh and transform; editor-only, so it never ships in the Level itself
UCLASS(meta = (DisplayName = "nanos world Prop"))
class NANOSWORLDADKEDITOR_API ANanosWorldProp : public AStaticMeshActor
{
	GENERATED_BODY()

public:
	ANanosWorldProp();

	// Asset Registry tag holding the mesh's package name, read for World Partition actors without loading them
	static inline const FName StaticMeshTag = TEXT("NanosPropStaticMesh");

	// Asset Registry tag holding the overridden materials' package names, one line per slot, empty when not overridden
	static inline const FName MaterialsTag = TEXT("NanosPropMaterials");

	// Package name of the mesh, e.g. /Game/MyMapAssets/Meshes/SM_Chair, empty without one
	FString GetStaticMeshPackageName() const;

	// Package names of the materials overridden on the actor, by slot, empty for a slot that keeps the mesh's own
	TArray<FString> GetMaterialPackageNames() const;

	virtual void GetAssetRegistryTags(FAssetRegistryTagsContext Context) const override;
};

// A named point placed in a Level, listed in the Map Package's MapData.lua for game-modes to use (shops, objectives, capture points); editor-only, so it never ships in the Level itself
UCLASS(meta = (DisplayName = "nanos world Marker"))
class NANOSWORLDADKEDITOR_API ANanosWorldMarker : public AActor
{
	GENERATED_BODY()

public:
	ANanosWorldMarker();

	// Asset Registry tags holding the name and tags, read for World Partition actors without loading them
	static inline const FName MarkerNameTag = TEXT("NanosMarkerName");
	static inline const FName MarkerTagsTag = TEXT("NanosMarkerTags");

	// Markers sharing a name are listed together, e.g. shop
	UPROPERTY(EditAnywhere, Category = "nanos world Marker")
	FString MarkerName;

	// Free tags a game-mode can read, e.g. team-red
	UPROPERTY(EditAnywhere, Category = "nanos world Marker")
	TArray<FString> MarkerTags;

	virtual void GetAssetRegistryTags(FAssetRegistryTagsContext Context) const override;

private:
	UPROPERTY()
	TObjectPtr<UBillboardComponent> Sprite;

	UPROPERTY()
	TObjectPtr<UArrowComponent> Arrow;
};
