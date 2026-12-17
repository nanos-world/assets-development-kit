#include "Thumbnails/NanosThumbnails.h"
#include "AssetPacks/NanosAssetPack.h"
#include "Animation/SkeletalMeshActor.h"
#include "AssetCompilingManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ContentStreaming.h"
#include "Editor/UnrealEdEngine.h"
#include "Engine/Blueprint.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/TextureCube.h"
#include "Engine/TextureRenderTarget2D.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "PreviewScene.h"
#include "ShaderCompiler.h"
#include "TextureResource.h"
#include "ThumbnailRendering/ThumbnailManager.h"
#include "UnrealEdGlobals.h"

// The framing and lighting of nanos world's own Sandbox thumbnails

// Width and height of each thumbnail, in pixels
static constexpr int32 ThumbnailSize = 512;

// Rendered this many times larger and scaled down, as a single capture has no temporal anti-aliasing
static constexpr int32 Supersampling = 2;

static constexpr float CameraFOV = 55.0f;

// Looking 15 degrees down, from 35 degrees off the front (+Y)
static const FRotator CameraRotation(-15.0f, -90.0f + 35.0f, 0.0f);

// How much of the frame the asset's bounds fill
static constexpr float FrameFill = 0.8f;

// Key light, from above and the camera's left, so every asset is lit from the side it's seen
static constexpr float KeyIntensity = 20.0f;
static const FRotator KeyRotation(-45.0f, CameraRotation.Yaw - 40.0f, 0.0f);

// Fill light from the camera's right, without shadows, so nothing seen comes out black
static constexpr float FillIntensity = 4.0f;
static const FRotator FillRotation(-20.0f, CameraRotation.Yaw + 80.0f, 0.0f);

// Sky light from the editor's thumbnail cubemap, what metallic and glossy materials reflect (without it they come out black)
static constexpr float SkyIntensity = 1.0f;

// Captures before the real one, so Lumen's lighting and reflections build up
static constexpr int32 WarmUpCaptures = 16;

enum class ENanosThumbnailResult : uint8
{
	Rendered,

	// Not something a spawn menu shows, e.g. a Blueprint that isn't an actor
	Skipped,

	Failed
};

// Assets a spawn menu lists
static bool HasThumbnail(const FNanosPackAsset& Asset)
{
	return Asset.Category == NanosAssetCategory::StaticMeshes || Asset.Category == NanosAssetCategory::SkeletalMeshes || Asset.Category == NanosAssetCategory::Blueprints;
}

static AActor* SpawnPreviewActor(UWorld* World, UObject* Asset)
{
	if (UStaticMesh* StaticMesh = Cast<UStaticMesh>(Asset))
	{
		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>();
		Actor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Actor->GetStaticMeshComponent()->SetStaticMesh(StaticMesh);
		return Actor;
	}

	if (USkeletalMesh* SkeletalMesh = Cast<USkeletalMesh>(Asset))
	{
		ASkeletalMeshActor* Actor = World->SpawnActor<ASkeletalMeshActor>();
		Actor->GetSkeletalMeshComponent()->SetSkeletalMesh(SkeletalMesh);
		return Actor;
	}

	if (const UBlueprint* Blueprint = Cast<UBlueprint>(Asset); Blueprint && Blueprint->GeneratedClass && Blueprint->GeneratedClass->IsChildOf<AActor>())
		return World->SpawnActor<AActor>(Blueprint->GeneratedClass);

	return nullptr;
}

static TArray<FColor> Downsample(const TArray<FColor>& Colors, const TArray<FLinearColor>& Opacities);
static bool SavePng(const TArray<FColor>& Image, const FString& File);

// Renders the asset alone in a preview scene and saves it as a PNG with a transparent background
static ENanosThumbnailResult Render(const FNanosPackAsset& Asset, const FString& File)
{
	UObject* Object = LoadObject<UObject>(nullptr, *(Asset.PackageName + TEXT(".") + FPackageName::GetShortName(Asset.PackageName)));

	if (!Object)
		return ENanosThumbnailResult::Failed;

	FPreviewScene Scene(FPreviewScene::ConstructionValues().SetLightRotation(KeyRotation).SetLightBrightness(KeyIntensity).SetSkyBrightness(SkyIntensity).SetForceMipsResident(true));
	Scene.SetSkyCubemap(GUnrealEd->GetThumbnailManager()->AmbientCubemap);

	UDirectionalLightComponent* Fill = NewObject<UDirectionalLightComponent>();
	Fill->Intensity = FillIntensity;
	Fill->CastShadows = false;
	Fill->ForwardShadingPriority = 1;
	Scene.AddComponent(Fill, FTransform(FillRotation));

	AActor* Actor = SpawnPreviewActor(Scene.GetWorld(), Object);

	if (!Actor)
		return ENanosThumbnailResult::Skipped;

	const FBox Bounds = Actor->GetComponentsBoundingBox(true);

	if (!Bounds.IsValid)
		return ENanosThumbnailResult::Failed;

	const double Distance = Bounds.GetExtent().Size() / FMath::Tan(FMath::DegreesToRadians(CameraFOV * 0.5f)) / FrameFill;
	const FVector CameraLocation = Bounds.GetCenter() - CameraRotation.Vector() * Distance;
	const int32 RenderSize = ThumbnailSize * Supersampling;

	// Final color for the picture, and scene color only for its alpha (the inverse opacity), as the final color has none
	UTextureRenderTarget2D* ColorTarget = NewObject<UTextureRenderTarget2D>();
	ColorTarget->RenderTargetFormat = RTF_RGBA8;
	ColorTarget->InitAutoFormat(RenderSize, RenderSize);
	ColorTarget->UpdateResourceImmediate(true);

	UTextureRenderTarget2D* AlphaTarget = NewObject<UTextureRenderTarget2D>();
	AlphaTarget->RenderTargetFormat = RTF_RGBA16f;
	AlphaTarget->InitAutoFormat(RenderSize, RenderSize);
	AlphaTarget->UpdateResourceImmediate(true);

	USceneCaptureComponent2D* Capture = NewObject<USceneCaptureComponent2D>();
	Capture->FOVAngle = CameraFOV;
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Capture->ShowOnlyActors.Add(Actor);

	// Set through ShowFlagSettings, as registering the capture resets ShowFlags to its defaults
	TArray<FEngineShowFlagsSetting> ShowFlagSettings;
	for (const TCHAR* Flag : { TEXT("TemporalAA"), TEXT("MotionBlur") })
	{
		FEngineShowFlagsSetting Setting;
		Setting.ShowFlagName = Flag;
		Setting.Enabled = false;
		ShowFlagSettings.Add(Setting);
	}

	Capture->SetShowFlagSettings(ShowFlagSettings);

	// Lumen (the project's GI and reflections, which also bring the sky light) builds up over frames, so the capture keeps its state between captures and is warmed up below
	Capture->bAlwaysPersistRenderingState = true;

	// Manual exposure, as a single capture has no converged eye adaptation
	Capture->PostProcessSettings.bOverride_AutoExposureMethod = true;
	Capture->PostProcessSettings.AutoExposureMethod = AEM_Manual;
	Capture->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Capture->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
	Scene.AddComponent(Capture, FTransform(CameraRotation, CameraLocation));

	// Shaders, meshes and textures must be ready, else the capture shows default materials or blurry mips
	FAssetCompilingManager::Get().FinishAllCompilation();
	IStreamingManager::Get().StreamAllResources(0.0f);
	Scene.UpdateCaptureContents();
	Scene.GetWorld()->SendAllEndOfFrameUpdates();

	// A material's shaders are only compiled once it's first drawn, so a first capture starts their compile and the real ones wait for it
	Capture->TextureTarget = ColorTarget;
	Capture->CaptureSource = SCS_FinalColorLDR;
	Capture->CaptureScene();
	FlushRenderingCommands();

	if (GShaderCompilingManager)
		GShaderCompilingManager->FinishAllCompilation();

	FAssetCompilingManager::Get().FinishAllCompilation();

	// The sky light captures its cubemap once it's compiled too
	Scene.UpdateCaptureContents();
	Scene.GetWorld()->SendAllEndOfFrameUpdates();
	FlushRenderingCommands();

	for (int32 Index = 0; Index < WarmUpCaptures; Index++)
		Capture->CaptureScene();

	Capture->TextureTarget = AlphaTarget;
	Capture->CaptureSource = SCS_SceneColorHDR;
	Capture->CaptureScene();
	FlushRenderingCommands();

	TArray<FColor> Colors;
	TArray<FLinearColor> Opacities;
	const int32 RenderPixels = RenderSize * RenderSize;

	if (!ColorTarget->GameThread_GetRenderTargetResource()->ReadPixels(Colors) || !AlphaTarget->GameThread_GetRenderTargetResource()->ReadLinearColorPixels(Opacities) || Colors.Num() != RenderPixels || Opacities.Num() != RenderPixels)
		return ENanosThumbnailResult::Failed;

	return SavePng(Downsample(Colors, Opacities), File) ? ENanosThumbnailResult::Rendered : ENanosThumbnailResult::Failed;
}

// Scales the supersampled capture down to the thumbnail's size, with the alpha taken from the scene color's inverse opacity
static TArray<FColor> Downsample(const TArray<FColor>& Colors, const TArray<FLinearColor>& Opacities)
{
	const int32 RenderSize = ThumbnailSize * Supersampling;
	TArray<FColor> Image;
	Image.SetNumUninitialized(ThumbnailSize * ThumbnailSize);

	for (int32 Y = 0; Y < ThumbnailSize; Y++)
	{
		for (int32 X = 0; X < ThumbnailSize; X++)
		{
			// Averages the supersampled pixels in linear space, still blended with the black background
			FLinearColor Color = FLinearColor::Transparent;

			for (int32 SubY = 0; SubY < Supersampling; SubY++)
			{
				for (int32 SubX = 0; SubX < Supersampling; SubX++)
				{
					const int32 Index = (Y * Supersampling + SubY) * RenderSize + X * Supersampling + SubX;
					FLinearColor Sample = FLinearColor::FromSRGBColor(Colors[Index]);
					Sample.A = 1.0f - FMath::Clamp(Opacities[Index].A, 0.0f, 1.0f);
					Color += Sample;
				}
			}

			Color /= Supersampling * Supersampling;

			// Edges are divided back by their coverage, so they don't keep a dark outline
			const float Alpha = Color.A;
			Color = Alpha > 0.0f ? Color / Alpha : FLinearColor::Black;
			Color.A = Alpha;
			Image[Y * ThumbnailSize + X] = Color.ToFColorSRGB();
		}
	}

	return Image;
}

static bool SavePng(const TArray<FColor>& Image, const FString& File)
{
	const TSharedPtr<IImageWrapper> Png = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper")).CreateImageWrapper(EImageFormat::PNG);

	return Png.IsValid() && Png->SetRaw(Image.GetData(), Image.Num() * sizeof(FColor), ThumbnailSize, ThumbnailSize, ERGBFormat::BGRA, 8) && FFileHelper::SaveArrayToFile(Png->GetCompressed(), *File);
}

TArray<FString> NanosThumbnails::Install(const TArray<FNanosPackAsset>& Assets, const FString& PackFolder, bool bRenderAll)
{
	TArray<FString> Failed;
	TSet<FString> Files;
	IFileManager& FileManager = IFileManager::Get();
	const FString ThumbnailsFolder = FPaths::Combine(PackFolder, FolderName);
	FileManager.MakeDirectory(*ThumbnailsFolder, true);

	for (const FNanosPackAsset& Asset : Assets)
	{
		if (!HasThumbnail(Asset))
			continue;

		const FString File = FPaths::Combine(ThumbnailsFolder, Asset.Key + TEXT(".png"));
		Files.Add(FPaths::GetCleanFilename(File));

		FString PackageFile;
		FPackageName::DoesPackageExist(Asset.PackageName, &PackageFile);

		// Only new or changed assets are rendered again, as loading every asset of a big pack is slow
		if (!bRenderAll && FileManager.FileExists(*File) && FileManager.GetTimeStamp(*PackageFile) <= FileManager.GetTimeStamp(*File))
			continue;

		if (Render(Asset, File) == ENanosThumbnailResult::Failed)
			Failed.Add(Asset.PackageName);
	}

	// Thumbnails of deleted or renamed assets
	TArray<FString> Existing;
	FileManager.FindFiles(Existing, *FPaths::Combine(ThumbnailsFolder, TEXT("*")), true, false);

	for (const FString& Name : Existing)
	{
		if (!Files.Contains(Name))
			FileManager.Delete(*FPaths::Combine(ThumbnailsFolder, Name));
	}

	return Failed;
}
