#include "EnemyStatsImporter.h"
#include "EgnisEditor.h"
#include "EgnisSheetsSettings.h"
#include "Characters/EnemyStatsRow.h"
#include "Engine/DataTable.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/Csv/CsvParser.h"
#include "Widgets/Notifications/SNotificationList.h"

namespace
{
	void NotifyEnemies(const FString& Message, bool bSuccess)
	{
		FNotificationInfo Info(FText::FromString(Message));
		Info.ExpireDuration = 6.f;
		Info.bUseSuccessFailIcons = true;
		if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
		{
			Item->SetCompletionState(bSuccess ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
		}
	}

	bool ParseEnemyNumber(const FString& Cell, float& OutValue)
	{
		const FString Clean = Cell.TrimStartAndEnd().Replace(TEXT(","), TEXT("."));
		if (Clean.IsEmpty() || !FCString::IsNumeric(*Clean))
		{
			return false;
		}
		OutValue = FCString::Atof(*Clean);
		return true;
	}

	FString GetEnemyCell(const TArray<const TCHAR*>& Row, int32 Column)
	{
		return Row.IsValidIndex(Column) ? FString(Row[Column]).TrimStartAndEnd() : FString();
	}

	// "ZONE 1" -> Zone1 (como las filas que ya hay en DT_EnemyStats)
	bool FindZone(const TArray<const TCHAR*>& Row, int32 FirstColumn, FName& OutZone)
	{
		for (int32 Column = FirstColumn; Column < Row.Num(); ++Column)
		{
			const FString Cell = GetEnemyCell(Row, Column);
			if (Cell.StartsWith(TEXT("ZONE "), ESearchCase::IgnoreCase))
			{
				OutZone = FName(*(TEXT("Zone") + Cell.Mid(5).TrimStartAndEnd()));
				return true;
			}
		}
		return false;
	}

	FName FindEnemyRow(const UDataTable* Table, const FString& EnemyName, const TMap<FString, FName>& Overrides)
	{
		if (const FName* Override = Overrides.Find(EnemyName))
		{
			return *Override;
		}
		for (const FName& RowName : Table->GetRowNames())
		{
			if (RowName.ToString().Equals(EnemyName, ESearchCase::IgnoreCase))
			{
				return RowName;
			}
		}
		return NAME_None;
	}
}

void UEnemyStatsImporter::SyncFromGoogleSheets()
{
	const UEgnisSheetsSettings* Settings = GetDefault<UEgnisSheetsSettings>();
	UDataTable* Table = Settings->EnemyStatsTable.LoadSynchronous();
	if (Settings->EnemyStatsCSVUrl.IsEmpty() || !Table)
	{
		UE_LOG(HeadCrackEditor, Error, TEXT("[EnemyImporter]: Falta la URL o la tabla de enemigos en Project Settings > Egnis > Sheets Importer."));
		NotifyEnemies(TEXT("Enemigos: falta la URL o la tabla en Project Settings"), false);
		return;
	}

	TWeakObjectPtr<UDataTable> WeakTable(Table);
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->OnProcessRequestComplete().BindLambda([WeakTable](FHttpRequestPtr Req, FHttpResponsePtr Response, bool bSuccess)
	{
		if (!bSuccess || !Response.IsValid() || Response->GetResponseCode() != 200)
		{
			UE_LOG(HeadCrackEditor, Error, TEXT("[EnemyImporter]: No se pudo descargar el CSV de enemigos."));
			NotifyEnemies(TEXT("Enemigos: no se pudo descargar el CSV"), false);
			return;
		}

		UDataTable* LoadedTable = WeakTable.Get();
		if (!LoadedTable)
		{
			return;
		}

		const int32 Updated = ImportFromCSV(Response->GetContentAsString(), LoadedTable);
		if (Updated > 0)
		{
			NotifyEnemies(FString::Printf(TEXT("Enemigos: %d filas actualizadas en %s (falta guardar)"), Updated, *LoadedTable->GetName()), true);
		}
		else
		{
			NotifyEnemies(TEXT("Enemigos: no se ha actualizado ninguna fila, mira el Output Log"), false);
		}
	});

	Request->SetURL(Settings->EnemyStatsCSVUrl);
	Request->SetVerb(TEXT("GET"));
	Request->ProcessRequest();
}

int32 UEnemyStatsImporter::ImportFromCSV(const FString& CSV, UDataTable* Table)
{
	if (!Table || Table->GetRowStruct() != FEnemyStatsRow::StaticStruct())
	{
		UE_LOG(HeadCrackEditor, Error, TEXT("[EnemyImporter]: La tabla no es de tipo FEnemyStatsRow."));
		return -1;
	}

	const UEgnisSheetsSettings* Settings = GetDefault<UEgnisSheetsSettings>();
	const FCsvParser Parser(CSV);
	const FCsvParser::FRows& Rows = Parser.GetRows();

	// Busca el título del bloque y, debajo y desde su columna, la cabecera con la columna del nombre.
	// Se mira solo desde la columna del título porque a su izquierda está el bloque de modificadores, con las mismas cabeceras
	int32 HeaderRow = INDEX_NONE;
	int32 BlockColumn = INDEX_NONE;
	int32 NameColumn = INDEX_NONE;
	for (int32 RowIndex = 0; RowIndex < Rows.Num() && HeaderRow == INDEX_NONE; ++RowIndex)
	{
		for (int32 Column = FMath::Max(BlockColumn, 0); Column < Rows[RowIndex].Num(); ++Column)
		{
			const FString Cell = GetEnemyCell(Rows[RowIndex], Column);
			if (BlockColumn == INDEX_NONE && Cell.Equals(Settings->EnemyStatsBlockTitle, ESearchCase::IgnoreCase))
			{
				BlockColumn = Column;
				break;
			}
			if (BlockColumn != INDEX_NONE && Cell.Equals(Settings->EnemyNameHeader, ESearchCase::IgnoreCase))
			{
				HeaderRow = RowIndex;
				NameColumn = Column;
				break;
			}
		}
	}

	if (HeaderRow == INDEX_NONE)
	{
		UE_LOG(HeadCrackEditor, Error, TEXT("[EnemyImporter]: No se encuentra el bloque '%s' con su cabecera '%s'."), *Settings->EnemyStatsBlockTitle, *Settings->EnemyNameHeader);
		return -1;
	}

	const TArray<FString> StatHeaders = { TEXT("LIFE"), TEXT("POWER"), TEXT("SPEED"), TEXT("RANGE"), TEXT("DIFFICULTY") };
	TArray<int32> StatColumns;
	for (const FString& Header : StatHeaders)
	{
		int32 Found = INDEX_NONE;
		for (int32 Column = NameColumn; Column < Rows[HeaderRow].Num(); ++Column)
		{
			if (GetEnemyCell(Rows[HeaderRow], Column).Equals(Header, ESearchCase::IgnoreCase))
			{
				Found = Column;
				break;
			}
		}
		if (Found == INDEX_NONE)
		{
			UE_LOG(HeadCrackEditor, Error, TEXT("[EnemyImporter]: Falta la columna %s en el bloque '%s'."), *Header, *Settings->EnemyStatsBlockTitle);
			return -1;
		}
		StatColumns.Add(Found);
	}

	Table->Modify();

	int32 Updated = 0;
	for (int32 RowIndex = HeaderRow + 1; RowIndex < Rows.Num(); ++RowIndex)
	{
		const FString EnemyName = GetEnemyCell(Rows[RowIndex], NameColumn);
		if (EnemyName.IsEmpty())
		{
			break;
		}

		const FName RowName = FindEnemyRow(Table, EnemyName, Settings->EnemyRowNames);
		FEnemyStatsRow* Data = RowName.IsNone() ? nullptr : Table->FindRow<FEnemyStatsRow>(RowName, TEXT("EnemyImporter"), false);
		if (!Data)
		{
			UE_LOG(HeadCrackEditor, Warning, TEXT("[EnemyImporter]: %s no tiene fila en %s, se salta."), *EnemyName, *Table->GetName());
			continue;
		}

		float Values[5];
		bool bValid = true;
		for (int32 Stat = 0; Stat < StatColumns.Num(); ++Stat)
		{
			if (!ParseEnemyNumber(GetEnemyCell(Rows[RowIndex], StatColumns[Stat]), Values[Stat]))
			{
				UE_LOG(HeadCrackEditor, Warning, TEXT("[EnemyImporter]: %s tiene %s vacío o no numérico, se salta."), *EnemyName, *StatHeaders[Stat]);
				bValid = false;
				break;
			}
		}
		if (!bValid)
		{
			continue;
		}

		Data->Life = Values[0];
		Data->Power = Values[1];
		Data->Speed = Values[2];
		Data->Range = Values[3];
		Data->Difficulty = FMath::RoundToInt(Values[4]);
		FName Zone;
		if (FindZone(Rows[RowIndex], NameColumn, Zone))
		{
			Data->Zone = Zone;
		}
		++Updated;

		UE_LOG(HeadCrackEditor, Log, TEXT("[EnemyImporter]: %s -> %s: vida %.2f, poder %.2f, velocidad %.2f, rango %.2f, zona %s, dificultad %d"),
			*EnemyName, *RowName.ToString(), Data->Life, Data->Power, Data->Speed, Data->Range, *Data->Zone.ToString(), Data->Difficulty);
	}

	if (Updated > 0)
	{
		Table->HandleDataTableChanged();
		Table->MarkPackageDirty();
	}

	UE_LOG(HeadCrackEditor, Log, TEXT("[EnemyImporter]: %d filas actualizadas en %s."), Updated, *Table->GetName());
	return Updated;
}
