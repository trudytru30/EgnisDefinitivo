#include "Map/PendingCombatSubsystem.h"

#include "CoreAndSystems/LevelDataAsset.h"
#include "CoreAndSystems/RunProgressionSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Map/CombatPoolSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogEgnisPendingCombat, Log, All);

void UPendingCombatSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (URunProgressionSubsystem* Run = Collection.InitializeDependency<URunProgressionSubsystem>())
	{
		Run->OnRunChanged.AddDynamic(this, &UPendingCombatSubsystem::HandleRunChanged);
	}
}

void UPendingCombatSubsystem::HandleRunChanged()
{
	// Si la run se cierra no puede quedar un combate pendiente de ella
	const UGameInstance* GI = GetGameInstance();
	const URunProgressionSubsystem* Run = GI ? GI->GetSubsystem<URunProgressionSubsystem>() : nullptr;
	if (Run && !Run->IsRunActive() && HasPending())
	{
		Clear();
	}
}

void UPendingCombatSubsystem::SetPending(ULevelDataAsset* InLevelData, FName InNodeID, int32 InDifficulty)
{
	if (!InLevelData)
	{
		UE_LOG(LogEgnisPendingCombat, Warning, TEXT("[PendingCombat] SetPending sin nivel (nodo %s): no se guarda nada."), *InNodeID.ToString());
		return;
	}

	LevelData = InLevelData;
	NodeID = InNodeID;
	Difficulty = InDifficulty;
	UE_LOG(LogEgnisPendingCombat, Log, TEXT("[PendingCombat] pendiente: %s (nodo %s, dificultad %d)"),
		*InLevelData->GetName(), *InNodeID.ToString(), InDifficulty);
}

void UPendingCombatSubsystem::Clear()
{
	if (LevelData)
	{
		UE_LOG(LogEgnisPendingCombat, Log, TEXT("[PendingCombat] limpiado (era %s, nodo %s)."), *LevelData->GetName(), *NodeID.ToString());
	}
	LevelData = nullptr;
	NodeID = NAME_None;
	Difficulty = 0;
}

bool UPendingCombatSubsystem::HasPending() const
{
	return LevelData != nullptr;
}

ULevelDataAsset* UPendingCombatSubsystem::GetLevelData() const
{
	return LevelData;
}

void UPendingCombatSubsystem::DumpToLog() const
{
	if (LevelData)
	{
		UE_LOG(LogEgnisPendingCombat, Log, TEXT("[PendingCombat] pendiente: %s (nodo %s, dificultad %d)"),
			*LevelData->GetName(), *NodeID.ToString(), Difficulty);
	}
	else
	{
		UE_LOG(LogEgnisPendingCombat, Log, TEXT("[PendingCombat] sin combate pendiente."));
	}
}

namespace
{
	UPendingCombatSubsystem* GetPendingCombatSubsystem(UWorld* World)
	{
		UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		return GI ? GI->GetSubsystem<UPendingCombatSubsystem>() : nullptr;
	}
}

static FAutoConsoleCommandWithWorldAndArgs GEgnisPendingDumpCmd(
	TEXT("Egnis.Combat.Pending"),
	TEXT("Muestra el combate de mapa pendiente"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (UPendingCombatSubsystem* Sub = GetPendingCombatSubsystem(World))
		{
			Sub->DumpToLog();
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GEgnisPendingClearCmd(
	TEXT("Egnis.Combat.ClearPending"),
	TEXT("Olvida el combate de mapa pendiente"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (UPendingCombatSubsystem* Sub = GetPendingCombatSubsystem(World))
		{
			Sub->Clear();
		}
	}));

// Para probar sin el mapa: Egnis.Combat.SetPending 2   (saca un nivel de la pool de esa dificultad y lo deja pendiente)
static FAutoConsoleCommandWithWorldAndArgs GEgnisPendingSetCmd(
	TEXT("Egnis.Combat.SetPending"),
	TEXT("Saca un nivel de la pool para una dificultad y lo deja como combate pendiente"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		static int32 DebugCounter = 0;
		UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		UPendingCombatSubsystem* Pending = GI ? GI->GetSubsystem<UPendingCombatSubsystem>() : nullptr;
		UCombatPoolSubsystem* Pool = GI ? GI->GetSubsystem<UCombatPoolSubsystem>() : nullptr;
		if (!Pending || !Pool)
		{
			return;
		}

		const int32 Difficulty = Args.IsValidIndex(0) ? FCString::Atoi(*Args[0]) : 1;
		const FName DebugNode(*FString::Printf(TEXT("DebugPending_%d"), ++DebugCounter));
		ULevelDataAsset* Level = nullptr;
		if (Pool->ResolveLevelForNode(DebugNode, Difficulty, Level))
		{
			Pending->SetPending(Level, DebugNode, Difficulty);
		}
	}));