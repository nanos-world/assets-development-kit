#include "Menus/NanosActorMenu.h"
#include "MapPackages/NanosMapActors.h"
#include "UI/NanosWorldADKStyle.h"
#include "Editor.h"
#include "Engine/Selection.h"
#include "Engine/StaticMeshActor.h"
#include "Subsystems/EditorActorSubsystem.h"
#include "ToolMenus.h"

#define LOCTEXT_NAMESPACE "NanosActorMenu"

// Selected Static Mesh Actors that aren't nanos world Props yet
static TArray<AActor*> GetConvertibleActors()
{
	TArray<AActor*> Actors;

	for (FSelectionIterator It(*GEditor->GetSelectedActors()); It; ++It)
	{
		if (AStaticMeshActor* Actor = Cast<AStaticMeshActor>(*It); Actor && !Actor->IsA<ANanosWorldProp>())
			Actors.Add(Actor);
	}

	return Actors;
}

void NanosActorMenu::Register()
{
	UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.ActorContextMenu"));

	Menu->AddDynamicSection(TEXT("NanosWorld"), FNewToolMenuDelegate::CreateLambda([](UToolMenu* InMenu)
	{
		const TArray<AActor*> Actors = GetConvertibleActors();

		if (Actors.IsEmpty())
			return;

		FToolMenuSection& Section = InMenu->AddSection(TEXT("NanosWorld"), LOCTEXT("NanosWorldSection", "nanos world"));
		Section.AddMenuEntry(TEXT("ConvertToProp"), LOCTEXT("ConvertToProp", "Convert to nanos world Prop"), LOCTEXT("ConvertToPropTooltip", "Replaces the selected Static Mesh Actors with nanos world Props, spawned by the Map Package's MapData.lua instead of being part of the Level"), FSlateIcon(FNanosWorldADKStyle::Get().GetStyleSetName(), FNanosWorldADKStyle::IconBrush), FUIAction(FExecuteAction::CreateLambda([]()
		{
			// The static mesh component keeps its name in the subclass, so its mesh, materials and transform are copied
			UEditorActorSubsystem::ConvertActors(GetConvertibleActors(), ANanosWorldProp::StaticClass(), { TEXT("StaticMeshComponent0") }, true);
		})));
	}));
}

#undef LOCTEXT_NAMESPACE
