#include "Map/LevelMapManager.h"
#include "Map/MapGraphDataAsset.h"
#include "Map/MapNode.h"
#include "Map/MapProgressionSubsystem.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "CoreAndSystems/LevelDataAsset.h"
#include "Map/CombatPoolSubsystem.h"
#include "Map/PendingCombatSubsystem.h"
#include "Progression/RewardManager.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "CoreAndSystems/AudioManager.h"
#include "CoreAndSystems/AudioDataAsset.h"
#include "CoreAndSystems/AudioDataAsset.h"

void ALevelMapManager::BeginPlay()
{
    Super::BeginPlay();
    
    if (UPendingCombatSubsystem* Pending = GetGameInstance()->GetSubsystem<UPendingCombatSubsystem>())
    {
        Pending->Clear();
    }
    
    URewardManager::StartRunIfNone(GetGameInstance());
    
    Progression = GetGameInstance()->GetSubsystem<UMapProgressionSubsystem>();
    FString Error;
    if (!GraphDefinition)
        Error = TEXT("Assign a MapGraphDataAsset to GraphDefinition.");
    else if (!Progression)
        Error = TEXT("Map progression subsystem is unavailable.");
    else if (GraphDefinition->ValidateDefinition(Error) && BuildNodes(Error))
    {
        TArray<FMapNodeData> Definitions;
        GraphDefinition->GetNodeData(Definitions);
        MapID = GraphDefinition->MapID;
        RootNodeID = GraphDefinition->RootNodeID;
        bInitialized = Progression->InitializeMap(MapID, Definitions, RootNodeID, Error);
    }
    if (!bInitialized)
    {
        ClearNodes();
        UE_LOG(LogTemp, Error, TEXT("Level map initialization failed: %s"), *Error);
        OnMapInitializationFailed(Error);
        return;
    }
    Progression->OnProgressChanged.AddDynamic(this, &ALevelMapManager::RefreshNodes);
    RefreshNodes();
    
    if (UAudioManager* AM = GetGameInstance()->GetSubsystem<UAudioManager>())
    {
        // Si el juego empieza en el mapa no hay GameManager: se cargan aqui los datos de audio
        if (!AM->GetAudioData() && AudioData)
        {
            AM->SetAudioData(AudioData);
        }
        AM->StartFMODMusic(); // si ya suena no hace nada
        AM->PlayTrigger(EEgnisAudioTrigger::MapEntered);
    }
    
    if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
    {
        PC->bShowMouseCursor = true;
        PC->bEnableClickEvents = true;
        FInputModeGameAndUI InputMode;
        InputMode.SetHideCursorDuringCapture(false);
        PC->SetInputMode(InputMode);
    }
}

bool ALevelMapManager::BuildNodes(FString& Error)
{
    for (const FMapNodeDefinition& Definition : GraphDefinition->Nodes)
    {
        const FTransform WorldTransform = Definition.LocalTransform * GetActorTransform();
        const TSubclassOf<AMapNode> Class = Definition.NodeClass ? Definition.NodeClass : GraphDefinition->DefaultNodeClass;
        AMapNode* Node = GetWorld()->SpawnActorDeferred<AMapNode>(Class, WorldTransform, this, nullptr,
            ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if (!Node)
        {
            Error = FString::Printf(TEXT("Cannot spawn map node %s."), *Definition.Data.NodeID.ToString());
            return false;
        }
        Nodes.Add(Node);
        Node->Data = Definition.Data;
        Node->SetManager(this);
        Node->FinishSpawning(WorldTransform);
        if (!IsValid(Node))
        {
            Error = FString::Printf(TEXT("Node %s was destroyed during construction."), *Definition.Data.NodeID.ToString());
            return false;
        }
    }
    return true;
}

void ALevelMapManager::ClearNodes()
{
    for (AMapNode* Node : Nodes)
    {
        if (IsValid(Node))
        {
            Node->SetManager(nullptr);
            Node->Destroy();
        }
    }
    Nodes.Empty();
}

void ALevelMapManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    bInitialized = false;
    if (Progression) Progression->OnProgressChanged.RemoveDynamic(this, &ALevelMapManager::RefreshNodes);
    ClearNodes();
    Super::EndPlay(EndPlayReason);
}

void ALevelMapManager::RefreshNodes()
{
    for (AMapNode* Node : Nodes)
    {
        if (IsValid(Node)) Node->UpdateState(Progression->GetNodeState(Node->Data.NodeID));
    }
}

namespace
{
    // Ruta del mapa actual sin el prefijo de PIE, para poder volver a el desde otro nivel
    TSoftObjectPtr<UWorld> MakeReturnMapPtr(const UWorld* World)
    {
        if (!World) return TSoftObjectPtr<UWorld>();
        FString PackageName = World->GetOutermost()->GetName();
        if (!World->StreamingLevelsPrefix.IsEmpty())
        {
            PackageName.ReplaceInline(*World->StreamingLevelsPrefix, TEXT(""));
        }
        const FString ShortName = FPackageName::GetShortName(PackageName);
        return TSoftObjectPtr<UWorld>(FSoftObjectPath(FString::Printf(TEXT("%s.%s"), *PackageName, *ShortName)));
    }
}

bool ALevelMapManager::TryEnterNode(FName NodeID)
{
    if (!bInitialized || !Progression) return false;
    AMapNode* Selected = nullptr;
    for (AMapNode* Node : Nodes)
    {
        if (IsValid(Node) && Node->Data.NodeID == NodeID) { Selected = Node; break; }
    }
    if (!Selected) return false;
    // TODO: antes era const; ahora puede rellenarse con la escena de combate por defecto de la zona
    TSoftObjectPtr<UWorld> TargetLevel = Selected->Data.Level;

    // Combate sin Level propio: escena por defecto de la zona + nivel sacado de la pool de su dificultad
    ULevelDataAsset* PoolLevel = nullptr;
    if (bOpenLevelOnSelection && TargetLevel.IsNull() && Selected->Data.NodeType == EMapNodeType::Combat)
    {
        // Un nodo bloqueado no debe gastar la pool
        if (!Progression->IsNodeAccessible(NodeID)) return false;
        
        // Musica: tipo, zona y dificultad del nodo elegido quedan como parametros globales para el nivel que se abre
        if (UAudioManager* AM = GetGameInstance()->GetSubsystem<UAudioManager>())
        {
            AM->SetMapState(Selected->Data.Section, Selected->Data.NodeType, Selected->Data.DifficultyLevel);
            AM->PlayNodeTypeSound(Selected->Data.NodeType);
        }

        UCombatPoolSubsystem* CombatPool = GetGameInstance()->GetSubsystem<UCombatPoolSubsystem>();
        if (!GraphDefinition || !GraphDefinition->GetDefaultCombatScene(Selected->Data.Section, TargetLevel))
        {
            UE_LOG(LogTemp, Error, TEXT("[Mapa] nodo %s: no hay escena de combate por defecto para la zona %d (DefaultCombatScenes del grafo)."),
                *NodeID.ToString(), static_cast<int32>(Selected->Data.Section));
            return false;
        }
        if (!CombatPool || !CombatPool->ResolveLevelForNode(NodeID, Selected->Data.DifficultyLevel, PoolLevel))
        {
            UE_LOG(LogTemp, Error, TEXT("[Mapa] nodo %s: la pool de combates no ha dado ningun nivel para la dificultad %d."),
                *NodeID.ToString(), Selected->Data.DifficultyLevel);
            return false;
        }
    }

    if (bOpenLevelOnSelection && TargetLevel.IsNull()) return false;
    if (!Progression->TryEnterNode(NodeID)) return false;
    
    if (bOpenLevelOnSelection)
    {
        const TSoftObjectPtr<UWorld> ReturnMap = MakeReturnMapPtr(GetWorld());
        Progression->SetReturnMap(ReturnMap);
        UE_LOG(LogTemp, Log, TEXT("[Mapa] mapa de vuelta: %s"), *ReturnMap.ToString());
    }

    // El combate pendiente es siempre el del nodo que se acaba de abrir (sin pool, no queda ninguno)
    if (UPendingCombatSubsystem* Pending = GetGameInstance()->GetSubsystem<UPendingCombatSubsystem>())
    {
        Pending->Clear();
        if (PoolLevel)
        {
            Pending->SetPending(PoolLevel, NodeID, Selected->Data.DifficultyLevel);
        }
    }

    OnNodeSelected(Selected);
    if (bOpenLevelOnSelection) UGameplayStatics::OpenLevelBySoftObjectPtr(this, TargetLevel);
    return true;
}
