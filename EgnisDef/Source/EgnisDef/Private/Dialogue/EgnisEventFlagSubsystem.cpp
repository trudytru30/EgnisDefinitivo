#include "Dialogue/EgnisEventFlagSubsystem.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "CoreAndSystems/RunProgressionSubsystem.h"
#include "Dialogue/EgnisDialogueComponent.h"
#include "Dialogue/EgnisDialogueTypes.h"
#include "Dialogue/EgnisEventFlagsDataAsset.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Map/MapProgressionSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogEgnisEventFlags, Log, All);

namespace
{
	TCHAR StripAccent(TCHAR C)
	{
		switch (C)
		{
		case 0x00E1: case 0x00E0: case 0x00E4: case 0x00C1: case 0x00C0: case 0x00C4: return TEXT('a');
		case 0x00E9: case 0x00E8: case 0x00EB: case 0x00C9: case 0x00C8: case 0x00CB: return TEXT('e');
		case 0x00ED: case 0x00EC: case 0x00EF: case 0x00CD: case 0x00CC: case 0x00CF: return TEXT('i');
		case 0x00F3: case 0x00F2: case 0x00F6: case 0x00D3: case 0x00D2: case 0x00D6: return TEXT('o');
		case 0x00FA: case 0x00F9: case 0x00FC: case 0x00DA: case 0x00D9: case 0x00DC: return TEXT('u');
		case 0x00F1: case 0x00D1: return TEXT('n');
		default: return FChar::ToLower(C);
		}
	}
}

void UEgnisEventFlagSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// Lector propio del Excel: descarga y parsea igual que el componente de dialogo
	SheetReader = NewObject<UEgnisDialogueComponent>(this);
	SheetReader->ReloadData();
}

void UEgnisEventFlagSubsystem::Deinitialize()
{
	SheetReader = nullptr;
	FlagsAsset = nullptr;
	Super::Deinitialize();
}

FString UEgnisEventFlagSubsystem::NormalizeName(const FString& In)
{
	FString Source = In;
	if (Source.StartsWith(TEXT("DA_"), ESearchCase::IgnoreCase))
	{
		Source.RightChopInline(3);
	}
	FString Out;
	for (const TCHAR C : Source)
	{
		Out.AppendChar(StripAccent(C));
	}
	return Out;
}

const UEgnisEventFlagsDataAsset* UEgnisEventFlagSubsystem::GetFlagsAsset()
{
	if (!bAssetSearched)
	{
		bAssetSearched = true;
		FAssetRegistryModule& Module = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
		TArray<FAssetData> Assets;
		Module.Get().GetAssetsByClass(UEgnisEventFlagsDataAsset::StaticClass()->GetClassPathName(), Assets, true);
		if (Assets.Num() == 0)
		{
			UE_LOG(LogEgnisEventFlags, Warning, TEXT("[EventFlags] no hay ningun UEgnisEventFlagsDataAsset: unlockedX, zonas y flags extra valdran false."));
		}
		else
		{
			FlagsAsset = Cast<UEgnisEventFlagsDataAsset>(Assets[0].GetAsset());
			if (Assets.Num() > 1)
			{
				UE_LOG(LogEgnisEventFlags, Warning, TEXT("[EventFlags] hay %d assets de flags. Se usa %s."), Assets.Num(), *Assets[0].AssetName.ToString());
			}
		}
	}
	return FlagsAsset;
}

bool UEgnisEventFlagSubsystem::GetCurrentSection(EMapSection& OutSection) const
{
	const UGameInstance* GI = GetGameInstance();
	const UMapProgressionSubsystem* Map = GI ? GI->GetSubsystem<UMapProgressionSubsystem>() : nullptr;
	FMapNodeData Node;
	if (Map && Map->GetNodeData(Map->GetCurrentNode(), Node))
	{
		OutSection = Node.Section;
		return true;
	}
	return false;
}

bool UEgnisEventFlagSubsystem::IsHeroInTeam(const FString& NormalizedName) const
{
	const UGameInstance* GI = GetGameInstance();
	const URunProgressionSubsystem* Run = GI ? GI->GetSubsystem<URunProgressionSubsystem>() : nullptr;
	if (!Run)
	{
		return false;
	}
	for (const FHeroRuntimeData& Hero : Run->GetUnlockedHeroes())
	{
		if (NormalizeName(Hero.HeroId.ToString()) == NormalizedName)
		{
			return true;
		}
	}
	return false;
}

bool UEgnisEventFlagSubsystem::GetFlag(FName Flag)
{
	if (const bool* Forced = Overrides.Find(Flag))
	{
		return *Forced;
	}

	const FString Name = Flag.ToString();
	const UEgnisEventFlagsDataAsset* Asset = GetFlagsAsset();

	// hasX: el heroe esta en el equipo de la run
	if (Name.Len() > 3 && Name.StartsWith(TEXT("has"), ESearchCase::IgnoreCase))
	{
		return IsHeroInTeam(NormalizeName(Name.RightChop(3)));
	}

	// unlockedX: el heroe esta en la lista de heroes que pueden tocar (DataAsset)
	if (Name.Len() > 8 && Name.StartsWith(TEXT("unlocked"), ESearchCase::IgnoreCase))
	{
		const FString Wanted = NormalizeName(Name.RightChop(8));
		if (Asset)
		{
			for (const FName& Hero : Asset->ObtainableHeroes)
			{
				if (NormalizeName(Hero.ToString()) == Wanted)
				{
					return true;
				}
			}
		}
		return false;
	}

	if (Asset)
	{
		if (Asset->ExtraFlags.Contains(Flag))
		{
			return true;
		}
		EMapSection Current;
		if (GetCurrentSection(Current))
		{
			const FName* ZoneFlag = Asset->ZoneFlags.Find(Current);
			if (ZoneFlag && *ZoneFlag == Flag)
			{
				return true;
			}
		}
	}
	return false;
}

bool UEgnisEventFlagSubsystem::EvaluateConditions(const FString& Conditions)
{
	TArray<FString> Parts;
	Conditions.ParseIntoArray(Parts, TEXT("&"), true);
	for (FString Part : Parts)
	{
		Part.TrimStartAndEndInline();
		if (Part.IsEmpty())
		{
			continue;
		}
		bool bNegate = false;
		while (Part.StartsWith(TEXT("!")))
		{
			bNegate = !bNegate;
			Part.RightChopInline(1);
			Part.TrimStartInline();
		}
		if (GetFlag(FName(*Part)) == bNegate)
		{
			return false;
		}
	}
	return true;
}

bool UEgnisEventFlagSubsystem::IsEventAvailable(FName StartRowID)
{
	if (!SheetReader || !SheetReader->IsDataLoaded())
	{
		return true; // sin datos del Excel no se puede filtrar
	}

	FEgnisDialogueRow Row;
	if (!SheetReader->FindRow(StartRowID, Row) && !SheetReader->FindRow(FName(*(StartRowID.ToString() + TEXT("_01"))), Row))
	{
		return true; // fila desconocida: ya avisara el dialogo al arrancar
	}

	if (Row.IsType(TEXT("Random")))
	{
		if (!EvaluateConditions(Row.Conditions))
		{
			return false;
		}
		TArray<FEgnisDialogueRow> Children;
		SheetReader->GetChildRows(Row.RowID, Children);
		bool bHasVariants = false;
		for (const FEgnisDialogueRow& Child : Children)
		{
			if (!Child.IsType(TEXT("Variant")))
			{
				continue;
			}
			bHasVariants = true;
			if (EvaluateConditions(Child.Conditions))
			{
				return true;
			}
		}
		return !bHasVariants;
	}

	return EvaluateConditions(Row.Conditions);
}

void UEgnisEventFlagSubsystem::SetFlagOverride(FName Flag, bool bValue)
{
	Overrides.Add(Flag, bValue);
}

void UEgnisEventFlagSubsystem::ClearOverrides()
{
	Overrides.Reset();
}

void UEgnisEventFlagSubsystem::DumpToLog()
{
	const UEgnisEventFlagsDataAsset* Asset = GetFlagsAsset();
	UE_LOG(LogEgnisEventFlags, Log, TEXT("[EventFlags] Excel: %s (%d filas). Asset: %s"),
		(SheetReader && SheetReader->IsDataLoaded()) ? TEXT("cargado") : TEXT("SIN CARGAR"),
		SheetReader ? SheetReader->GetNumRows() : 0, Asset ? *Asset->GetName() : TEXT("NINGUNO"));

	EMapSection Section;
	UE_LOG(LogEgnisEventFlags, Log, TEXT("[EventFlags] Zona actual: %s"), GetCurrentSection(Section) ? *FString::FromInt(static_cast<int32>(Section)) : TEXT("(sin nodo)"));

	const UGameInstance* GI = GetGameInstance();
	const URunProgressionSubsystem* Run = GI ? GI->GetSubsystem<URunProgressionSubsystem>() : nullptr;
	if (Run)
	{
		for (const FHeroRuntimeData& Hero : Run->GetUnlockedHeroes())
		{
			UE_LOG(LogEgnisEventFlags, Log, TEXT("  en el equipo: %s  (-> has%s)"), *Hero.HeroId.ToString(), *NormalizeName(Hero.HeroId.ToString()));
		}
	}
	if (Asset)
	{
		for (const FName& Hero : Asset->ObtainableHeroes)
		{
			UE_LOG(LogEgnisEventFlags, Log, TEXT("  obtenible: %s"), *Hero.ToString());
		}
		for (const FName& Extra : Asset->ExtraFlags)
		{
			UE_LOG(LogEgnisEventFlags, Log, TEXT("  flag extra activo: %s"), *Extra.ToString());
		}
	}
	for (const TPair<FName, bool>& Pair : Overrides)
	{
		UE_LOG(LogEgnisEventFlags, Log, TEXT("  FORZADO: %s = %s"), *Pair.Key.ToString(), Pair.Value ? TEXT("true") : TEXT("false"));
	}
}

namespace
{
	UEgnisEventFlagSubsystem* GetFlagSubsystem(UWorld* World)
	{
		UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		return GI ? GI->GetSubsystem<UEgnisEventFlagSubsystem>() : nullptr;
	}
}

// Egnis.Flag <flag> true|false   fuerza un flag;  Egnis.Flag clear  quita todos los forzados
static FAutoConsoleCommandWithWorldAndArgs GEgnisFlagCmd(
	TEXT("Egnis.Flag"),
	TEXT("Fuerza un flag de eventos para probar. Uso: Egnis.Flag <flag> true|false   |   Egnis.Flag clear"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UEgnisEventFlagSubsystem* Sub = GetFlagSubsystem(World);
		if (!Sub || Args.Num() == 0)
		{
			return;
		}
		if (Args[0].Equals(TEXT("clear"), ESearchCase::IgnoreCase))
		{
			Sub->ClearOverrides();
			return;
		}
		if (Args.Num() < 2)
		{
			UE_LOG(LogEgnisEventFlags, Warning, TEXT("Uso: Egnis.Flag <flag> true|false"));
			return;
		}
		Sub->SetFlagOverride(FName(*Args[0]), Args[1].ToBool());
		UE_LOG(LogEgnisEventFlags, Log, TEXT("Egnis.Flag: %s = %s"), *Args[0], Args[1].ToBool() ? TEXT("true") : TEXT("false"));
	}));

static FAutoConsoleCommandWithWorldAndArgs GEgnisFlagDumpCmd(
	TEXT("Egnis.Flag.Dump"),
	TEXT("Muestra el estado de los flags de eventos"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (UEgnisEventFlagSubsystem* Sub = GetFlagSubsystem(World))
		{
			Sub->DumpToLog();
		}
	}));

// Egnis.Event.Available General_LaksosEncounter_01
static FAutoConsoleCommandWithWorldAndArgs GEgnisEventAvailableCmd(
	TEXT("Egnis.Event.Available"),
	TEXT("Dice si un evento se puede sortear ahora. Uso: Egnis.Event.Available <Row_ID de inicio>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UEgnisEventFlagSubsystem* Sub = GetFlagSubsystem(World);
		if (!Sub || Args.Num() == 0)
		{
			return;
		}
		UE_LOG(LogEgnisEventFlags, Log, TEXT("Egnis.Event.Available %s -> %s"), *Args[0], Sub->IsEventAvailable(FName(*Args[0])) ? TEXT("SI") : TEXT("NO"));
	}));