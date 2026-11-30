#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "CombatPoolSubsystem.generated.h"

class UCombatPoolDataAsset;
class ULevelDataAsset;
struct FCombatPoolRow;

/** Elige el nivel de cada nodo Combat a partir de la pool de su dificultad, bajando la probabilidad de los niveles que ya han salido. */
UCLASS()
class EGNISDEF_API UCombatPoolSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** Devuelve el nivel de este nodo (si ya se eligió, el mismo; si no, saca uno de la fila de su dificultad). */
	bool ResolveLevelForNode(FName NodeID, int32 Difficulty, ULevelDataAsset*& OutLevel);

	/** Olvida las veces que ha salido cada nivel y los ya asignados a nodos. */
	UFUNCTION(BlueprintCallable, Category = "Map|Combat")
	void ResetAll();

	void DumpToLog();

private:
	UFUNCTION()
	void HandleRunChanged();

	void LoadPool();
	const FCombatPoolRow* FindRow(int32 Difficulty) const;

	UPROPERTY(Transient)
	TObjectPtr<UCombatPoolDataAsset> Pool;

	// Niveles ya cargados por la pool (para que no los recoja el GC mientras dure la run)
	UPROPERTY(Transient)
	TArray<TObjectPtr<ULevelDataAsset>> KeepAlive;

	bool bPoolLoaded = false;

	// nodo -> nivel asignado
	TMap<FName, FSoftObjectPath> ResolvedByNode;

	// Veces que ha salido cada nivel en esta run
	TMap<FSoftObjectPath, int32> UseCount;
};