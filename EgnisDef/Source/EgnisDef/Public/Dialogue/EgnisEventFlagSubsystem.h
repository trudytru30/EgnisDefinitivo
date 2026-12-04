#pragma once

#include "CoreMinimal.h"
#include "Map/MapTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "EgnisEventFlagSubsystem.generated.h"

class UEgnisDialogueComponent;
class UEgnisEventFlagsDataAsset;

/**
 * Da el valor de los flags de la columna Conditions (hasX, unlockedX, isAtTheX...) a partir de la run,
 * y dice a la pool si un evento se puede sortear. Carga el Excel por su cuenta al arrancar el juego,
 * porque la pool decide antes de que exista ningun dialogo.
 */
UCLASS()
class EGNISDEF_API UEgnisEventFlagSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "Event Flags")
	bool GetFlag(FName Flag);

	/** Evalua una cadena como "!hasLaksos & unlockedLaksos". */
	bool EvaluateConditions(const FString& Conditions);

	/** false si la fila inicial del evento (o todas las variantes de su Random) no cumple sus condiciones. Sin datos del Excel devuelve true. */
	bool IsEventAvailable(FName StartRowID);

	// Solo para pruebas (comando Egnis.Flag)
	void SetFlagOverride(FName Flag, bool bValue);
	void ClearOverrides();
	void DumpToLog();

private:
	const UEgnisEventFlagsDataAsset* GetFlagsAsset();
	bool GetCurrentSection(EMapSection& OutSection) const;
	bool IsHeroInTeam(const FString& NormalizedName) const;
	static FString NormalizeName(const FString& In);

	UPROPERTY(Transient)
	TObjectPtr<UEgnisDialogueComponent> SheetReader;

	UPROPERTY(Transient)
	TObjectPtr<UEgnisEventFlagsDataAsset> FlagsAsset;

	bool bAssetSearched = false;

	TMap<FName, bool> Overrides;
};