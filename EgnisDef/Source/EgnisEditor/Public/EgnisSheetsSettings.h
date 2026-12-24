#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Engine/DeveloperSettings.h"
#include "EgnisSheetsSettings.generated.h"

UCLASS(Config = Editor, DefaultConfig, meta = (DisplayName = "Sheets Importer"))
class EGNISEDITOR_API UEgnisSheetsSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UEgnisSheetsSettings();

	UPROPERTY(Config, EditAnywhere, Category = "Clases")
	FString HeroClassesCSVUrl;

	UPROPERTY(Config, EditAnywhere, Category = "Clases")
	TSoftObjectPtr<UDataTable> HeroClassesTable;

	UPROPERTY(Config, EditAnywhere, Category = "Clases")
	FString ClassStatsBlockTitle = TEXT("CLASS Stats");

	UPROPERTY(Config, EditAnywhere, Category = "Clases")
	TMap<FString, FName> HeroClassRowNames;

	// Pestaña de enemigos publicada como CSV
	UPROPERTY(Config, EditAnywhere, Category = "Enemigos")
	FString EnemyStatsCSVUrl;

	UPROPERTY(Config, EditAnywhere, Category = "Enemigos")
	TSoftObjectPtr<UDataTable> EnemyStatsTable;

	// Título del bloque con los datos finales de cada enemigo
	UPROPERTY(Config, EditAnywhere, Category = "Enemigos")
	FString EnemyStatsBlockTitle = TEXT("DATA BASE");

	// Cabecera de la columna con el nombre del enemigo dentro de ese bloque
	UPROPERTY(Config, EditAnywhere, Category = "Enemigos")
	FString EnemyNameHeader = TEXT("MULTIPLIER");

	// Solo para los que no se llamen igual que su fila de la tabla (sin contar mayúsculas)
	UPROPERTY(Config, EditAnywhere, Category = "Enemigos")
	TMap<FString, FName> EnemyRowNames;

	UPROPERTY(Config, EditAnywhere, Category = "Cartas", meta = (ToolTip = "Pestaña de las cartas publicada como CSV: columnas NAME, ACTION, COST y VALUE, y el bloque POWER VALUES con los niveles"))
	FString CardValuesCSVUrl;

	UPROPERTY(Config, EditAnywhere, Category = "Cartas", meta = (ToolTip = "Carpeta de los data assets de carta que se actualizan"))
	FString CardValuesFolder = TEXT("/Game/DataAssets/Cards/Area_1");

	UPROPERTY(Config, EditAnywhere, Category = "Cartas", meta = (ToolTip = "Título del bloque con los niveles de daño (nombre y multiplicador)"))
	FString PowerValuesTitle = TEXT("POWER VALUES");

	UPROPERTY(Config, EditAnywhere, Category = "Cartas", meta = (ToolTip = "Si también se copia el coste del Excel a las cartas"))
	bool bImportCardCost = true;

	UPROPERTY(Config, EditAnywhere, Category = "Cartas", meta = (ToolTip = "Solo para las cartas cuyo nombre en el Excel no se parece al del data asset: nombre del Excel -> nombre del asset (DA_...)"))
	TMap<FString, FString> CardNameAliases;
};
