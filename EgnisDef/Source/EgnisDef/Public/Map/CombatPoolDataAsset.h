#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "CombatPoolDataAsset.generated.h"

class ULevelDataAsset;

USTRUCT(BlueprintType)
struct EGNISDEF_API FCombatPoolEntry
{
	GENERATED_BODY()

	// Nivel (LevelDataAsset) que puede salir en esta dificultad
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat Pool")
	TSoftObjectPtr<ULevelDataAsset> Level;

	// Probabilidad de salir
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat Pool", meta = (ClampMin = "0.0"))
	float Weight = 1.f;
};

USTRUCT(BlueprintType)
struct EGNISDEF_API FCombatPoolRow
{
	GENERATED_BODY()

	// Dificultad del nodo del mapa.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat Pool", meta = (ClampMin = "1"))
	int32 Difficulty = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat Pool")
	TArray<FCombatPoolEntry> Levels;
};

/** Pool de niveles de combate: una fila por dificultad. Los nodos Combat sin Level fijo sacan su nivel de aquí. */
UCLASS(BlueprintType)
class EGNISDEF_API UCombatPoolDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// Cada vez que sale un nivel, su peso se multiplica por este valor para las siguientes veces
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat Pool", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RepeatWeightMultiplier = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat Pool", meta = (TitleProperty = "Difficulty"))
	TArray<FCombatPoolRow> Rows;
};