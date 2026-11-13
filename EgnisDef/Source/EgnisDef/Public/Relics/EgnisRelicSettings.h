#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "EgnisRelicSettings.generated.h"

class URelicDataAsset;

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Reliquias"))
class EGNISDEF_API UEgnisRelicSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UEgnisRelicSettings();

	// Catalogo explicito: no depende de buscar assets por carpetas en tiempo de juego.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Catalogo")
	TArray<TSoftObjectPtr<URelicDataAsset>> Relics;

	URelicDataAsset* FindRelicData(FName RelicId) const;
};
