#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "PendingCombatSubsystem.generated.h"

class ULevelDataAsset;

/** Guarda el combate de mapa que toca (nivel, nodo y dificultad). Sobrevive al cambio de escena: el Board lo lee al empezar. */
UCLASS()
class EGNISDEF_API UPendingCombatSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UFUNCTION(BlueprintCallable, Category = "Map|Combat")
	void SetPending(ULevelDataAsset* InLevelData, FName InNodeID, int32 InDifficulty);

	/** Olvida el combate pendiente (al acabar el combate, al volver al mapa o al cerrarse la run). */
	UFUNCTION(BlueprintCallable, Category = "Map|Combat")
	void Clear();

	UFUNCTION(BlueprintPure, Category = "Map|Combat")
	bool HasPending() const;

	UFUNCTION(BlueprintPure, Category = "Map|Combat")
	ULevelDataAsset* GetLevelData() const;

	UFUNCTION(BlueprintPure, Category = "Map|Combat")
	FName GetNodeID() const { return NodeID; }

	UFUNCTION(BlueprintPure, Category = "Map|Combat")
	int32 GetDifficulty() const { return Difficulty; }

	void DumpToLog() const;

private:
	UFUNCTION()
	void HandleRunChanged();

	UPROPERTY(Transient)
	TObjectPtr<ULevelDataAsset> LevelData;

	FName NodeID;
	int32 Difficulty = 0;
};