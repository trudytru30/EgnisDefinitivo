#include "Relics/EgnisRelicSettings.h"
#include "Relics/RelicDataAsset.h"

UEgnisRelicSettings::UEgnisRelicSettings()
{
	CategoryName = TEXT("Egnis");
	SectionName = TEXT("Reliquias");
}

URelicDataAsset* UEgnisRelicSettings::FindRelicData(FName RelicId) const
{
	if (RelicId.IsNone()) return nullptr;

	URelicDataAsset* Result = nullptr;
	for (const TSoftObjectPtr<URelicDataAsset>& Asset : Relics)
	{
		URelicDataAsset* Relic = Asset.LoadSynchronous();
		if (Relic && Relic->RelicId == RelicId)
		{
			if (Result)
			{
				UE_LOG(LogTemp, Warning, TEXT("[Relics] RelicId duplicado en el catalogo: %s"), *RelicId.ToString());
				return nullptr;
			}
			Result = Relic;
		}
	}
	return Result;
}
