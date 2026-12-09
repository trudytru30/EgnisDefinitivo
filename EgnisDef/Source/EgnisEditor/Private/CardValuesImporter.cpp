#include "CardValuesImporter.h"
#include "EgnisEditor.h"
#include "EgnisSheetsSettings.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Cards/BaseCard.h"
#include "Cards/Card_AreaDamageEffect.h"
#include "Cards/Card_AttackEffect.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/Csv/CsvParser.h"
#include "Widgets/Notifications/SNotificationList.h"

namespace
{
	void NotifyCards(const FString& Message, bool bSuccess)
	{
		FNotificationInfo Info(FText::FromString(Message));
		Info.ExpireDuration = 6.f;
		Info.bUseSuccessFailIcons = true;
		if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
		{
			Item->SetCompletionState(bSuccess ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
		}
	}

	FString CardCell(const TArray<const TCHAR*>& Row, int32 Column)
	{
		return Row.IsValidIndex(Column) ? FString(Row[Column]).TrimStartAndEnd() : FString();
	}

	bool ParseCardNumber(const FString& Cell, float& OutValue)
	{
		const FString Clean = Cell.TrimStartAndEnd().Replace(TEXT(","), TEXT("."));
		if (Clean.IsEmpty() || !FCString::IsNumeric(*Clean))
		{
			return false;
		}
		OutValue = FCString::Atof(*Clean);
		return true;
	}

	// Solo letras y números en mayúscula: "Flame's Damnation" -> FLAMESDAMNATION
	FString NormalizeName(const FString& Name)
	{
		FString Out;
		for (const TCHAR Char : Name.ToUpper())
		{
			if (FChar::IsAlnum(Char))
			{
				Out.AppendChar(Char);
			}
		}
		return Out;
	}

	int32 EditDistance(const FString& A, const FString& B)
	{
		TArray<int32> Prev, Cur;
		Prev.SetNum(B.Len() + 1);
		Cur.SetNum(B.Len() + 1);
		for (int32 j = 0; j <= B.Len(); ++j)
		{
			Prev[j] = j;
		}
		for (int32 i = 1; i <= A.Len(); ++i)
		{
			Cur[0] = i;
			for (int32 j = 1; j <= B.Len(); ++j)
			{
				const int32 Cost = A[i - 1] == B[j - 1] ? 0 : 1;
				Cur[j] = FMath::Min3(Prev[j] + 1, Cur[j - 1] + 1, Prev[j - 1] + Cost);
			}
			Swap(Prev, Cur);
		}
		return Prev[B.Len()];
	}

	int32 FindColumn(const TArray<const TCHAR*>& Row, const FString& Header, int32 From = 0)
	{
		for (int32 Column = From; Column < Row.Num(); ++Column)
		{
			if (CardCell(Row, Column).Equals(Header, ESearchCase::IgnoreCase))
			{
				return Column;
			}
		}
		return INDEX_NONE;
	}
}

void UCardValuesImporter::SyncFromGoogleSheets()
{
	const UEgnisSheetsSettings* Settings = GetDefault<UEgnisSheetsSettings>();
	if (Settings->CardValuesCSVUrl.IsEmpty())
	{
		NotifyCards(TEXT("Cartas: falta la URL en Project Settings > Egnis > Sheets Importer"), false);
		return;
	}

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->OnProcessRequestComplete().BindLambda([](FHttpRequestPtr Req, FHttpResponsePtr Response, bool bSuccess)
	{
		if (!bSuccess || !Response.IsValid() || Response->GetResponseCode() != 200)
		{
			UE_LOG(HeadCrackEditor, Error, TEXT("[CardImporter]: No se pudo descargar el CSV de cartas."));
			NotifyCards(TEXT("Cartas: no se pudo descargar el CSV"), false);
			return;
		}

		TArray<FString> Report;
		const int32 Changed = ImportFromCSV(Response->GetContentAsString(), Report);
		for (const FString& Line : Report)
		{
			UE_LOG(HeadCrackEditor, Log, TEXT("[CardImporter]: %s"), *Line);
		}
		if (Changed >= 0)
		{
			NotifyCards(FString::Printf(TEXT("Cartas: %d cartas actualizadas (falta guardar). Detalle en el Output Log"), Changed), true);
		}
		else
		{
			NotifyCards(TEXT("Cartas: el CSV no tiene el formato esperado, mira el Output Log"), false);
		}
	});

	Request->SetURL(Settings->CardValuesCSVUrl);
	Request->SetVerb(TEXT("GET"));
	Request->ProcessRequest();
}

int32 UCardValuesImporter::ImportFromCSV(const FString& CSV, TArray<FString>& OutReport)
{
	OutReport.Reset();
	const UEgnisSheetsSettings* Settings = GetDefault<UEgnisSheetsSettings>();
	const FCsvParser Parser(CSV);
	const FCsvParser::FRows& Rows = Parser.GetRows();

	// Cabecera de la tabla de cartas
	int32 HeaderRow = INDEX_NONE, NameColumn = INDEX_NONE, ActionColumn = INDEX_NONE, CostColumn = INDEX_NONE, ValueColumn = INDEX_NONE;
	for (int32 RowIndex = 0; RowIndex < Rows.Num() && HeaderRow == INDEX_NONE; ++RowIndex)
	{
		NameColumn = FindColumn(Rows[RowIndex], TEXT("NAME"));
		if (NameColumn != INDEX_NONE)
		{
			HeaderRow = RowIndex;
			ActionColumn = FindColumn(Rows[RowIndex], TEXT("ACTION"), NameColumn);
			CostColumn = FindColumn(Rows[RowIndex], TEXT("COST"), NameColumn);
			ValueColumn = FindColumn(Rows[RowIndex], TEXT("VALUE"), NameColumn);
		}
	}
	if (HeaderRow == INDEX_NONE || ValueColumn == INDEX_NONE)
	{
		OutReport.Add(TEXT("No se encuentra la cabecera con NAME y VALUE."));
		return -1;
	}

	// Niveles: bloque POWER VALUES (nombre y multiplicador), debajo de su cabecera
	TArray<TPair<FString, float>> Tiers;
	for (int32 RowIndex = 0; RowIndex < Rows.Num(); ++RowIndex)
	{
		const int32 TitleColumn = FindColumn(Rows[RowIndex], Settings->PowerValuesTitle);
		if (TitleColumn == INDEX_NONE)
		{
			continue;
		}
		for (int32 TierRow = RowIndex + 2; TierRow < Rows.Num(); ++TierRow)
		{
			const FString TierName = CardCell(Rows[TierRow], TitleColumn);
			float TierValue = 0.f;
			if (TierName.IsEmpty() || !ParseCardNumber(CardCell(Rows[TierRow], TitleColumn + 1), TierValue))
			{
				break;
			}
			Tiers.Add(TPair<FString, float>(TierName.ToUpper(), TierValue));
		}
		break;
	}
	// Los nombres más largos primero, para que MID-LOW no se lea como MID
	Tiers.Sort([](const TPair<FString, float>& A, const TPair<FString, float>& B) { return A.Key.Len() > B.Key.Len(); });
	FString TierText;
	for (const TPair<FString, float>& Tier : Tiers)
	{
		TierText += FString::Printf(TEXT("%s=%g "), *Tier.Key, Tier.Value);
	}
	OutReport.Add(FString::Printf(TEXT("Niveles: %s"), TierText.IsEmpty() ? TEXT("(ninguno)") : *TierText));

	// Cartas de la carpeta
	TArray<FAssetData> Assets;
	FAssetRegistryModule::GetRegistry().GetAssetsByPath(FName(*Settings->CardValuesFolder), Assets, true);
	TMap<FString, UBaseCard*> CardsByName;
	for (const FAssetData& Data : Assets)
	{
		if (UBaseCard* Card = Cast<UBaseCard>(Data.GetAsset()))
		{
			FString AssetName = Card->GetName();
			AssetName.RemoveFromStart(TEXT("DA_"));
			CardsByName.Add(NormalizeName(AssetName), Card);
			if (!Card->GetCardName().IsEmpty())
			{
				CardsByName.Add(NormalizeName(Card->GetCardName().ToString()), Card);
			}
		}
	}

	int32 Changed = 0;
	for (int32 RowIndex = HeaderRow + 1; RowIndex < Rows.Num(); ++RowIndex)
	{
		const FString SheetName = CardCell(Rows[RowIndex], NameColumn);
		if (SheetName.IsEmpty())
		{
			continue;
		}

		// Alias, nombre igual o el más parecido (con 2 letras de diferencia como mucho)
		UBaseCard* Card = nullptr;
		if (const FString* Alias = Settings->CardNameAliases.Find(SheetName.ToUpper()))
		{
			FString AliasName = *Alias;
			AliasName.RemoveFromStart(TEXT("DA_"));
			Card = CardsByName.FindRef(NormalizeName(AliasName));
		}
		const FString Key = NormalizeName(SheetName);
		if (!Card)
		{
			Card = CardsByName.FindRef(Key);
		}
		if (!Card)
		{
			int32 Best = 3;
			for (const TPair<FString, UBaseCard*>& Pair : CardsByName)
			{
				const int32 Distance = EditDistance(Key, Pair.Key);
				if (Distance < Best)
				{
					Best = Distance;
					Card = Pair.Value;
				}
			}
		}
		if (!Card)
		{
			OutReport.Add(FString::Printf(TEXT("%s: no hay data asset con ese nombre, se salta."), *SheetName));
			continue;
		}

		TArray<float*> Multipliers;
		for (UCardEffect* Effect : Card->GetEffects())
		{
			if (UCard_AttackEffect* Attack = Cast<UCard_AttackEffect>(Effect))
			{
				Multipliers.Add(&Attack->DamageMultiplier);
			}
			else if (UCard_AreaDamageEffect* Area = Cast<UCard_AreaDamageEffect>(Effect))
			{
				Multipliers.Add(&Area->DamageMultiplier);
			}
		}

		// Multiplicador: VALUE o, si está vacío, el nivel que nombre ACTION
		float Value = 0.f;
		bool bHasValue = ParseCardNumber(CardCell(Rows[RowIndex], ValueColumn), Value);
		FString ValueSource = TEXT("VALUE");
		if (!bHasValue && Multipliers.Num() > 0 && ActionColumn != INDEX_NONE)
		{
			const FString Action = CardCell(Rows[RowIndex], ActionColumn).ToUpper();
			for (const TPair<FString, float>& Tier : Tiers)
			{
				if (Action.Contains(Tier.Key.TrimStartAndEnd()))
				{
					Value = Tier.Value;
					bHasValue = true;
					ValueSource = Tier.Key.TrimStartAndEnd();
					break;
				}
			}
		}

		TArray<FString> Changes;
		if (bHasValue && Multipliers.Num() > 0)
		{
			for (float* Multiplier : Multipliers)
			{
				if (!FMath::IsNearlyEqual(*Multiplier, Value))
				{
					Changes.Add(FString::Printf(TEXT("daño x%g -> x%g (%s)"), *Multiplier, Value, *ValueSource));
					Card->Modify();
					*Multiplier = Value;
				}
			}
		}
		else if (bHasValue)
		{
			OutReport.Add(FString::Printf(TEXT("%s: tiene VALUE pero la carta no tiene efecto de ataque ni de área."), *Card->GetName()));
		}
		else if (Multipliers.Num() > 0)
		{
			OutReport.Add(FString::Printf(TEXT("%s: carta de daño sin VALUE ni nivel en ACTION, se deja como está."), *Card->GetName()));
		}

		float CostValue = 0.f;
		if (Settings->bImportCardCost && CostColumn != INDEX_NONE && ParseCardNumber(CardCell(Rows[RowIndex], CostColumn), CostValue))
		{
			if (FIntProperty* CostProperty = FindFProperty<FIntProperty>(UBaseCard::StaticClass(), TEXT("Cost")))
			{
				const int32 OldCost = CostProperty->GetPropertyValue_InContainer(Card);
				const int32 NewCost = FMath::RoundToInt(CostValue);
				if (OldCost != NewCost)
				{
					Card->Modify();
					CostProperty->SetPropertyValue_InContainer(Card, NewCost);
					Changes.Add(FString::Printf(TEXT("coste %d -> %d"), OldCost, NewCost));
				}
			}
		}

		if (Changes.Num() > 0)
		{
			Card->MarkPackageDirty();
			++Changed;
			OutReport.Add(FString::Printf(TEXT("%s (%s): %s"), *Card->GetName(), *SheetName, *FString::Join(Changes, TEXT(", "))));
		}
	}
	return Changed;
}
