#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "CardValuesImporter.generated.h"

// Importa la pestaña de cartas del Excel a los data assets de carta: el VALUE pasa a ser el multiplicador de daño
// de sus efectos de ataque y de área, y COST el coste. Si una carta de daño no tiene VALUE, se busca su nivel
// (WEAK, MID-LOW...) en la columna ACTION con el bloque POWER VALUES.
// URL, carpeta y alias en Project Settings > Egnis > Sheets Importer > Cartas
UCLASS()
class EGNISEDITOR_API UCardValuesImporter : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Sheets Importer")
	static void SyncFromGoogleSheets();

	// Devuelve cuántas cartas han cambiado (-1 si el CSV no tiene el formato esperado). No guarda los assets
	UFUNCTION(BlueprintCallable, Category = "Sheets Importer")
	static int32 ImportFromCSV(const FString& CSV, TArray<FString>& OutReport);
};
