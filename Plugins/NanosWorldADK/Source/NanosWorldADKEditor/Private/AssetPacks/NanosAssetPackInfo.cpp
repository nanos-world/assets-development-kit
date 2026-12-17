#include "AssetPacks/NanosAssetPackInfo.h"
#include "AssetPacks/NanosAssetPack.h"
#include "Containers/Ticker.h"

void UNanosAssetPackInfo::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);

	if (Event.GetMemberPropertyName() == GET_MEMBER_NAME_CHECKED(UNanosAssetPackInfo, AssetPackName))
	{
		AssetPackName = FNanosAssetPack::SanitizePackName(AssetPackName);

		// Renamed on the next tick, as the details panel is still editing it
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis = TWeakObjectPtr<UNanosAssetPackInfo>(this)](float)
		{
			UNanosAssetPackInfo* Info = WeakThis.Get();

			// The pack is found by its AssetPackName, so a name that can't be applied (invalid or taken) goes back to the asset's, else two Asset Packs could install to the same folder
			if (Info && !FNanosAssetPack::RenameInfo(Info) && Info->AssetPackName != Info->GetName())
			{
				UE_LOG(LogTemp, Warning, TEXT("'%s' is invalid or already used by another Asset Pack, the Asset Pack name stays '%s'"), *Info->AssetPackName, *Info->GetName());
				Info->AssetPackName = Info->GetName();
				Info->MarkPackageDirty();
			}

			return false;
		}));
	}

	// A plain name (Megascans) is a Content folder, a pasted path loses its trailing slash
	if (Event.GetMemberPropertyName() == GET_MEMBER_NAME_CHECKED(UNanosAssetPackInfo, UnrealFolders))
	{
		for (FString& Folder : UnrealFolders)
		{
			Folder.TrimStartAndEndInline();
			Folder.RemoveFromEnd(TEXT("/"));

			if (!Folder.IsEmpty() && !Folder.StartsWith(TEXT("/")))
				Folder = TEXT("/Game/") + Folder;
		}
	}
}
