#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Map/MapTypes.h"
#include "EgnisEventFlagsDataAsset.generated.h"

/** Valores de los flags de la columna Conditions del Excel que diseño controla. Se crea UNA sola vez. */
UCLASS(BlueprintType)
class EGNISDEF_API UEgnisEventFlagsDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UEgnisEventFlagsDataAsset()
	{
		// Confirmado: Gap es la primera zona. Las demas las rellena diseño cuando confirme los nombres
		ZoneFlags.Add(EMapSection::First, TEXT("isAtTheGap"));
	}

	// Heroes que pueden salir en eventos (flag unlockedX). Nombre como en el Excel: Tothum, Jhunn, Orgis...
	// Para ir desbloqueando mas al avanzar, basta con añadirlos aqui
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event Flags")
	TArray<FName> ObtainableHeroes;

	// Flag que vale true mientras el jugador esta en cada zona (isAtTheGap, isAtTheReserve...)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event Flags")
	TMap<EMapSection, FName> ZoneFlags;

	// Cualquier otro flag que quieras tener siempre a true (p. ej. kwonstiHasDog). Por defecto todo es false
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event Flags")
	TArray<FName> ExtraFlags;
};