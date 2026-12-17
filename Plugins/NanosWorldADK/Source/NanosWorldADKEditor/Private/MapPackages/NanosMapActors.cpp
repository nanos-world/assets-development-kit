#include "MapPackages/NanosMapActors.h"
#include "Components/ArrowComponent.h"
#include "Components/BillboardComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Engine/Texture2D.h"
#include "UObject/AssetRegistryTagsContext.h"
#include "UObject/ConstructorHelpers.h"

ANanosWorldProp::ANanosWorldProp()
{
	bIsEditorOnlyActor = true;
}

FString ANanosWorldProp::GetStaticMeshPackageName() const
{
	const UStaticMesh* Mesh = GetStaticMeshComponent() ? GetStaticMeshComponent()->GetStaticMesh() : nullptr;
	return Mesh ? Mesh->GetPackage()->GetName() : FString();
}

TArray<FString> ANanosWorldProp::GetMaterialPackageNames() const
{
	TArray<FString> Materials;

	if (const UStaticMeshComponent* Component = GetStaticMeshComponent())
	{
		for (const UMaterialInterface* Material : Component->OverrideMaterials)
			Materials.Add(Material ? Material->GetPackage()->GetName() : FString());
	}

	return Materials;
}

void ANanosWorldProp::GetAssetRegistryTags(FAssetRegistryTagsContext Context) const
{
	Super::GetAssetRegistryTags(Context);
	Context.AddTag(FAssetRegistryTag(StaticMeshTag, GetStaticMeshPackageName(), FAssetRegistryTag::TT_Hidden));
	Context.AddTag(FAssetRegistryTag(MaterialsTag, FString::Join(GetMaterialPackageNames(), TEXT("\n")), FAssetRegistryTag::TT_Hidden));
}

ANanosWorldMarker::ANanosWorldMarker()
{
	bIsEditorOnlyActor = true;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Sprite = CreateDefaultSubobject<UBillboardComponent>(TEXT("Sprite"));
	Sprite->SetupAttachment(RootComponent);
	Sprite->bIsScreenSizeScaled = true;

	static ConstructorHelpers::FObjectFinderOptional<UTexture2D> SpriteTexture(TEXT("/Engine/EditorResources/S_TargetPoint"));
	Sprite->SetSprite(SpriteTexture.Get());

	Arrow = CreateDefaultSubobject<UArrowComponent>(TEXT("Arrow"));
	Arrow->SetupAttachment(RootComponent);
	Arrow->ArrowColor = FColor(240, 140, 30);
	Arrow->bIsScreenSizeScaled = true;
}

void ANanosWorldMarker::GetAssetRegistryTags(FAssetRegistryTagsContext Context) const
{
	Super::GetAssetRegistryTags(Context);
	Context.AddTag(FAssetRegistryTag(MarkerNameTag, MarkerName, FAssetRegistryTag::TT_Hidden));
	Context.AddTag(FAssetRegistryTag(MarkerTagsTag, FString::Join(MarkerTags, TEXT("\n")), FAssetRegistryTag::TT_Hidden));
}
