#include "Progression/EgnisRewardSettings.h"
#include "Cards/BaseCard.h"

UEgnisRewardSettings::UEgnisRewardSettings()
{
	CategoryName = TEXT("Egnis");
	SectionName = TEXT("Recompensas");

	CardFolders.Add(EMapSection::First, TEXT("/Game/DataAssets/Cards/Area_1"));
	MainMenuLevel = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Maps/Menus/L_MainMenuCave.L_MainMenuCave")));
}
