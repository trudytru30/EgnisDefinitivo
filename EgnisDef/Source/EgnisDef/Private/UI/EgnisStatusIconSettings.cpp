#include "UI/EgnisStatusIconSettings.h"

#include "Blueprint/UserWidget.h"

UEgnisStatusIconSettings::UEgnisStatusIconSettings()
{
	CategoryName = TEXT("Egnis");
	SectionName = TEXT("Iconos de estado");

	HeroSlotClass = TSoftClassPtr<UUserWidget>(FSoftObjectPath(TEXT("/Game/BPs/Gameplay/UI/WBP_UnitSlot.WBP_UnitSlot_C")));
}
