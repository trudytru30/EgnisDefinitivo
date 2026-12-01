#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "StartingLoadoutDataAsset.generated.h"

class UBaseCard;
class UHeroDataAsset;

// Equipo inicial de una run nueva: los personajes y las cartas con los que se empieza.
// El que se usa está en Project Settings > Egnis > Recompensas > Run > Starting Loadout. Desde Blueprint (por ejemplo, el
// botón Jugar del menú) se puede empezar una run con StartNewRun
UCLASS(BlueprintType)
class EGNISDEF_API UStartingLoadoutDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loadout")
	TArray<TObjectPtr<UHeroDataAsset>> StartingHeroes;

	// Mazo inicial. Una carta puede estar varias veces
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loadout")
	TArray<TObjectPtr<UBaseCard>> StartingDeck;

	// Empieza una run nueva con este equipo. Vacía la mochila y reinicia el mapa: solo para empezar partida
	UFUNCTION(BlueprintCallable, Category = "Run", meta = (WorldContext = "WorldContextObject"))
	void StartNewRun(const UObject* WorldContextObject) const;
};
