#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "EnemyStatsImporter.generated.h"

class UDataTable;

// Importa la pestaña de enemigos del Excel (bloque "DATA BASE") a DT_EnemyStats.
// URL, tabla y nombres en Project Settings > Egnis > Sheets Importer > Enemigos
UCLASS()
class EGNISEDITOR_API UEnemyStatsImporter : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Sheets Importer")
	static void SyncFromGoogleSheets();

	// Devuelve cuántas filas se han actualizado (-1 si el CSV no tiene el formato esperado)
	UFUNCTION(BlueprintCallable, Category = "Sheets Importer")
	static int32 ImportFromCSV(const FString& CSV, UDataTable* Table);
};
