#include "Map/CombatPoolSubsystem.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "CoreAndSystems/LevelDataAsset.h"
#include "CoreAndSystems/RunProgressionSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Map/CombatPoolDataAsset.h"

DEFINE_LOG_CATEGORY_STATIC(LogEgnisCombatPool, Log, All);

void UCombatPoolSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (URunProgressionSubsystem* Run = Collection.InitializeDependency<URunProgressionSubsystem>())
	{
		Run->OnRunChanged.AddDynamic(this, &UCombatPoolSubsystem::HandleRunChanged);
	}
}

void UCombatPoolSubsystem::HandleRunChanged()
{
	// Al cerrarse la run, la siguiente empieza con todos los niveles disponibles otra vez
	const UGameInstance* GI = GetGameInstance();
	const URunProgressionSubsystem* Run = GI ? GI->GetSubsystem<URunProgressionSubsystem>() : nullptr;
	if (Run && !Run->IsRunActive() && (UseCount.Num() > 0 || ResolvedByNode.Num() > 0))
	{
		ResetAll();
	}
}

void UCombatPoolSubsystem::ResetAll()
{
	UseCount.Reset();
	ResolvedByNode.Reset();
	KeepAlive.Reset();
	UE_LOG(LogEgnisCombatPool, Log, TEXT("[CombatPool] reiniciada."));
}

void UCombatPoolSubsystem::LoadPool()
{
	bPoolLoaded = true;
	Pool = nullptr;

	FAssetRegistryModule& Module = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	TArray<FAssetData> Assets;
	Module.Get().GetAssetsByClass(UCombatPoolDataAsset::StaticClass()->GetClassPathName(), Assets, true);
	for (const FAssetData& Data : Assets)
	{
		UCombatPoolDataAsset* Found = Cast<UCombatPoolDataAsset>(Data.GetAsset());
		if (!Found)
		{
			continue;
		}
		if (Pool)
		{
			UE_LOG(LogEgnisCombatPool, Warning, TEXT("[CombatPool] hay mas de una CombatPoolDataAsset (%s y %s). Se usa la primera."),
				*Pool->GetName(), *Found->GetName());
			break;
		}
		Pool = Found;
	}

	if (Pool)
	{
		UE_LOG(LogEgnisCombatPool, Log, TEXT("[CombatPool] pool cargada: %s (%d filas)."), *Pool->GetName(), Pool->Rows.Num());
	}
	else
	{
		UE_LOG(LogEgnisCombatPool, Warning, TEXT("[CombatPool] no hay ninguna CombatPoolDataAsset en el proyecto."));
	}
}

const FCombatPoolRow* UCombatPoolSubsystem::FindRow(int32 Difficulty) const
{
	if (!Pool)
	{
		return nullptr;
	}

	const FCombatPoolRow* Found = nullptr;
	for (const FCombatPoolRow& Row : Pool->Rows)
	{
		if (Row.Difficulty == Difficulty)
		{
			if (Found)
			{
				UE_LOG(LogEgnisCombatPool, Warning, TEXT("[CombatPool] hay mas de una fila para la dificultad %d. Se usa la primera."), Difficulty);
				break;
			}
			Found = &Row;
		}
	}
	return Found;
}

bool UCombatPoolSubsystem::ResolveLevelForNode(FName NodeID, int32 Difficulty, ULevelDataAsset*& OutLevel)
{
	OutLevel = nullptr;

	if (const FSoftObjectPath* Already = ResolvedByNode.Find(NodeID))
	{
		OutLevel = Cast<ULevelDataAsset>(Already->TryLoad());
		if (OutLevel)
		{
			return true;
		}
		// Si el asset ya no carga, se vuelve a sacar uno
		ResolvedByNode.Remove(NodeID);
	}

	if (!bPoolLoaded)
	{
		LoadPool();
	}

	const FCombatPoolRow* Row = FindRow(Difficulty);
	if (!Row)
	{
		UE_LOG(LogEgnisCombatPool, Warning, TEXT("[CombatPool] no hay fila para la dificultad %d (nodo %s)."), Difficulty, *NodeID.ToString());
		return false;
	}

	// Peso efectivo = peso base x multiplicador^veces que ya ha salido en esta run
	TArray<const FCombatPoolEntry*> Candidates;
	TArray<float> EffectiveWeights;
	float TotalWeight = 0.f;
	auto CollectCandidates = [&]()
	{
		Candidates.Reset();
		EffectiveWeights.Reset();
		TotalWeight = 0.f;
		for (const FCombatPoolEntry& Entry : Row->Levels)
		{
			if (Entry.Level.IsNull() || Entry.Weight <= 0.f)
			{
				continue;
			}
			const int32 Uses = UseCount.FindRef(Entry.Level.ToSoftObjectPath());
			const float Effective = Entry.Weight * FMath::Pow(Pool->RepeatWeightMultiplier, static_cast<float>(Uses));
			if (Effective <= 0.f)
			{
				continue;
			}
			Candidates.Add(&Entry);
			EffectiveWeights.Add(Effective);
			TotalWeight += Effective;
		}
	};

	CollectCandidates();
	if (Candidates.Num() == 0)
	{
		// Solo es "agotada" si hay algun nivel valido que ya se ha usado; si no, la fila esta vacia o mal rellenada
		bool bHasValidEntry = false;
		for (const FCombatPoolEntry& Entry : Row->Levels)
		{
			if (!Entry.Level.IsNull() && Entry.Weight > 0.f)
			{
				bHasValidEntry = true;
				break;
			}
		}

		if (bHasValidEntry)
		{
			// Con multiplicador 0 y todos ya usados: vuelven a estar disponibles
			for (const FCombatPoolEntry& Entry : Row->Levels)
			{
				UseCount.Remove(Entry.Level.ToSoftObjectPath());
			}
			UE_LOG(LogEgnisCombatPool, Warning, TEXT("[CombatPool] fila de dificultad %d agotada: se reinician las veces usadas."), Difficulty);
			CollectCandidates();
		}
	}
	if (Candidates.Num() == 0)
	{
		UE_LOG(LogEgnisCombatPool, Warning, TEXT("[CombatPool] la fila de dificultad %d no tiene niveles validos."), Difficulty);
		return false;
	}

	float Roll = FMath::FRandRange(0.f, TotalWeight);
	int32 ChosenIndex = Candidates.Num() - 1;
	for (int32 Index = 0; Index < Candidates.Num(); ++Index)
	{
		Roll -= EffectiveWeights[Index];
		if (Roll <= 0.f)
		{
			ChosenIndex = Index;
			break;
		}
	}

	const FCombatPoolEntry* Chosen = Candidates[ChosenIndex];
	ULevelDataAsset* Loaded = Chosen->Level.LoadSynchronous();
	if (!Loaded)
	{
		UE_LOG(LogEgnisCombatPool, Warning, TEXT("[CombatPool] no se ha podido cargar el nivel %s (nodo %s)."),
			*Chosen->Level.ToString(), *NodeID.ToString());
		return false;
	}

	const FSoftObjectPath Path = Chosen->Level.ToSoftObjectPath();
	UE_LOG(LogEgnisCombatPool, Log, TEXT("[CombatPool] nodo %s (dificultad %d) -> %s  (probabilidad %.0f%%, ya salio %d veces)"),
		*NodeID.ToString(), Difficulty, *Chosen->Level.GetAssetName(),
		100.f * EffectiveWeights[ChosenIndex] / TotalWeight, UseCount.FindRef(Path));

	UseCount.FindOrAdd(Path) += 1;
	ResolvedByNode.Add(NodeID, Path);
	KeepAlive.AddUnique(Loaded);
	OutLevel = Loaded;
	return true;
}

void UCombatPoolSubsystem::DumpToLog()
{
	if (!bPoolLoaded)
	{
		LoadPool();
	}
	if (!Pool)
	{
		return;
	}

	UE_LOG(LogEgnisCombatPool, Log, TEXT("[CombatPool] pool '%s', multiplicador de repeticion %.2f, %d niveles distintos usados, %d nodos asignados."),
		*Pool->GetName(), Pool->RepeatWeightMultiplier, UseCount.Num(), ResolvedByNode.Num());
	for (const FCombatPoolRow& Row : Pool->Rows)
	{
		UE_LOG(LogEgnisCombatPool, Log, TEXT("  Dificultad %d (%d niveles):"), Row.Difficulty, Row.Levels.Num());
		for (const FCombatPoolEntry& Entry : Row.Levels)
		{
			const int32 Uses = UseCount.FindRef(Entry.Level.ToSoftObjectPath());
			UE_LOG(LogEgnisCombatPool, Log, TEXT("    %s  peso base %.1f, peso actual %.2f, salio %d veces"),
				Entry.Level.IsNull() ? TEXT("(vacio)") : *Entry.Level.GetAssetName(), Entry.Weight,
				Entry.Weight * FMath::Pow(Pool->RepeatWeightMultiplier, static_cast<float>(Uses)), Uses);
		}
	}
	for (const TPair<FName, FSoftObjectPath>& Pair : ResolvedByNode)
	{
		UE_LOG(LogEgnisCombatPool, Log, TEXT("  nodo %s -> %s"), *Pair.Key.ToString(), *Pair.Value.GetAssetName());
	}
}

namespace
{
	UCombatPoolSubsystem* GetCombatPoolSubsystem(UWorld* World)
	{
		UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		return GI ? GI->GetSubsystem<UCombatPoolSubsystem>() : nullptr;
	}
}

static FAutoConsoleCommandWithWorldAndArgs GEgnisCombatsDumpCmd(
	TEXT("Egnis.Combats.Dump"),
	TEXT("Muestra la pool de combates y cuales se han usado"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (UCombatPoolSubsystem* Sub = GetCombatPoolSubsystem(World))
		{
			Sub->DumpToLog();
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GEgnisCombatsResetCmd(
	TEXT("Egnis.Combats.Reset"),
	TEXT("Reinicia los niveles usados de la pool de combates"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (UCombatPoolSubsystem* Sub = GetCombatPoolSubsystem(World))
		{
			Sub->ResetAll();
		}
	}));

// Para probar sin el mapa: Egnis.Combats.Draw 3   (3 = dificultad 3)
static FAutoConsoleCommandWithWorldAndArgs GEgnisCombatsDrawCmd(
	TEXT("Egnis.Combats.Draw"),
	TEXT("Saca un nivel de la pool para una dificultad. Cada llamada usa un nodo de prueba nuevo."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		static int32 DebugCounter = 0;
		UCombatPoolSubsystem* Sub = GetCombatPoolSubsystem(World);
		if (!Sub)
		{
			return;
		}
		const int32 Difficulty = Args.IsValidIndex(0) ? FCString::Atoi(*Args[0]) : 1;
		ULevelDataAsset* Level = nullptr;
		const FName DebugNode(*FString::Printf(TEXT("DebugCombat_%d"), ++DebugCounter));
		if (Sub->ResolveLevelForNode(DebugNode, Difficulty, Level))
		{
			UE_LOG(LogEgnisCombatPool, Log, TEXT("Egnis.Combats.Draw: %s"), *GetNameSafe(Level));
		}
	}));