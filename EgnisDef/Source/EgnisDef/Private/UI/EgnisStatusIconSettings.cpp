#include "UI/EgnisStatusIconSettings.h"

#include "Blueprint/UserWidget.h"
#include "Engine/Texture2D.h"

UEgnisStatusIconSettings::UEgnisStatusIconSettings()
{
	CategoryName = TEXT("Egnis");
	SectionName = TEXT("Iconos de estado");

	HeroSlotClass = TSoftClassPtr<UUserWidget>(FSoftObjectPath(TEXT("/Game/BPs/Gameplay/UI/WBP_UnitSlot.WBP_UnitSlot_C")));
	ShieldBackground = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/Media/Visual/Prototype/Materials/ico_escudo_fondo_v1.ico_escudo_fondo_v1")));
	ShieldFrame = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/Media/Visual/Prototype/Materials/ico_escudo_marco_v1.ico_escudo_marco_v1")));
	ShieldFont = TSoftObjectPtr<UObject>(FSoftObjectPath(TEXT("/Game/GameDesign/Bruno/Fonts/EstablishedTypewriterRegular-lxBWV_Font.EstablishedTypewriterRegular-lxBWV_Font")));
}
