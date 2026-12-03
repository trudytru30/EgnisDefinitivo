#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Cards/BaseCard.h"
#include "Components/CapsuleComponent.h"
#include "CoreAndSystems/Board.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "UObject/UnrealType.h"
#include "UObject/Script.h"
#include "VFX/Card_SoulChainVFXEffect.h"
#include "VFX/SoulChainVFXActor.h"
#include "VFX/SoulChainVFXSettings.h"

// Ejecuta cartas reales (UBaseCard::Execute) con el efecto de cadena de almas sobre un tablero y piezas de verdad.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSoulChainCardTest, "Egnis.VFX.SoulChainCardEffect",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSoulChainCardTest::RunTest(const FString& Parameters)
{
    USoulChainVFXSettings* Settings = LoadObject<USoulChainVFXSettings>(nullptr,
        TEXT("/Game/Media/Visual/FX/CultRelated/MERN/SoulChain/DA_SoulChainVFX_Default.DA_SoulChainVFX_Default"));
    if (!TestNotNull(TEXT("DA_SoulChainVFX_Default existe"), Settings)) return false;
    TestTrue(TEXT("El DataAsset trae los dos materiales"), Settings->RibbonMaterial && Settings->SpriteMaterial);

    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->SetGameInstance(NewObject<UGameInstance>(GEngine));
    ON_SCOPE_EXIT
    {
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
    };
    FEditorScriptExecutionGuard ScriptGuard;

    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ABoard* Board = World->SpawnActor<ABoard>(ABoard::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
    if (!TestNotNull(TEXT("Tablero"), Board)) return false;

    auto Place = [&](int32 Team, int32 X, int32 Y)
    {
        ACharacterBase* Piece = World->SpawnActor<ACharacterBase>(ACharacterBase::StaticClass(),
            Board->TileToWorldCenter(FTileCoord(X, Y)), FRotator::ZeroRotator, Spawn);
        // Team es protected: se asigna por reflexion, igual que lo haria el editor
        FindFProperty<FIntProperty>(ACharacterBase::StaticClass(), TEXT("Team"))->SetPropertyValue_InContainer(Piece, Team);
        Piece->Board = Board;
        Piece->CurrentTile = FTileCoord(X, Y);
        Board->SetTileOccupant(FTileCoord(X, Y), Piece);
        return Piece;
    };

    ACharacterBase* Caster = Place(0, 1, 1);
    ACharacterBase* Enemy = Place(1, 4, 4);
    ACharacterBase* EnemyNear = Place(1, 4, 5);        // a 1 casilla del objetivo
    ACharacterBase* EnemyTwo = Place(1, 6, 4);         // a 2 casillas del objetivo
    ACharacterBase* AllyNearTarget = Place(0, 3, 4);   // a 1 casilla pero de otro equipo
    Place(1, 7, 7);                                    // fuera de radio 2

    // Carta nueva con un unico efecto de cadena de ese Target
    UCard_SoulChainVFXEffect* Effect = nullptr;
    auto MakeCard = [&](ECardTarget Target)
    {
        UBaseCard* Card = NewObject<UBaseCard>(GetTransientPackage());
        Effect = NewObject<UCard_SoulChainVFXEffect>(Card);
        Effect->Settings = Settings;
        Effect->Target = Target;
        FArrayProperty* EffectsProperty = FindFProperty<FArrayProperty>(UBaseCard::StaticClass(), TEXT("Effects"));
        FScriptArrayHelper Helper(EffectsProperty, EffectsProperty->ContainerPtrToValuePtr<void>(Card));
        *reinterpret_cast<UCardEffect**>(Helper.GetRawPtr(Helper.AddValue())) = Effect;
        return Card;
    };

    auto Chains = [&]()
    {
        TArray<ASoulChainVFXActor*> Result;
        for (TActorIterator<ASoulChainVFXActor> It(World); It; ++It) Result.Add(*It);
        return Result;
    };
    auto Clear = [&]() { for (ASoulChainVFXActor* Chain : Chains()) Chain->Destroy(); };
    auto Near2D = [](const FVector& A, const FVector& B) { return FVector::Dist2D(A, B) < 1.0; };

    // Comprueba que hay exactamente UN efecto con ese numero de puntos y lo devuelve (o null)
    auto ExpectChain = [&](const FString& Label, int32 NodeCount) -> ASoulChainVFXActor*
    {
        TArray<ASoulChainVFXActor*> Found = Chains();
        if (!TestEqual(Label + TEXT(": un efecto"), Found.Num(), 1)) return nullptr;
        TestEqual(Label + FString::Printf(TEXT(": %d puntos"), NodeCount), Found[0]->GetNodeCount(), NodeCount);
        return Found[0]->GetNodeCount() == NodeCount ? Found[0] : nullptr;
    };
    auto Run = [&](UBaseCard* Card, ACharacterBase* Aim, const FVector& Location)
    {
        Card->Execute(nullptr, Caster, Aim, Location);
    };

    // 1) Objetivo enemigo, sin cadena: origen -> objetivo
    {
        UBaseCard* Card = MakeCard(ECardTarget::Enemy);
        TestTrue(TEXT("La carta pide objetivo enemigo"), Card->GetTarget() == ECardTarget::Enemy);
        Run(Card, Enemy, Enemy->GetActorLocation());
        if (ASoulChainVFXActor* Chain = ExpectChain(TEXT("Enemy"), 2))
        {
            TestTrue(TEXT("Enemy: salta"), Chain->GetPhase() == ESoulChainPhase::Growing);
            TestTrue(TEXT("Enemy: parte del lanzador"), Near2D(Chain->GetNodeLocation(0), Caster->GetActorLocation()));
            TestTrue(TEXT("Enemy: acaba en el objetivo"), Near2D(Chain->GetNodeLocation(1), Enemy->GetActorLocation()));
            const double Floor = Enemy->GetActorLocation().Z - Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
            TestTrue(TEXT("Enemy: el punto es la base de la pieza"), FMath::Abs(Chain->GetNodeLocation(1).Z - Floor) < 1.0);
            TestTrue(TEXT("Enemy: llega despues de salir"), Chain->GetNodeArrivalTime(1) > Chain->GetNodeArrivalTime(0));
            TestFalse(TEXT("Enemy: sin sello en quien lanza"), Chain->HasSigil(0));
            TestTrue(TEXT("Enemy: sello en el objetivo"), Chain->HasSigil(1));
        }
        Clear();
    }

    // 2) Carta Enemy sobre un aliado: BaseCard lo filtra y no se lanza nada
    Run(MakeCard(ECardTarget::Enemy), AllyNearTarget, AllyNearTarget->GetActorLocation());
    TestEqual(TEXT("Objetivo del equipo equivocado: sin efecto"), Chains().Num(), 0);

    // 3) Self: un solo punto, espiritus sobre el lanzador y sin sello
    Run(MakeCard(ECardTarget::Self), nullptr, FVector::ZeroVector);
    if (ASoulChainVFXActor* Chain = ExpectChain(TEXT("Self"), 1))
    {
        TestFalse(TEXT("Self: sin sello en quien lanza"), Chain->HasSigil(0));
    }
    Clear();

    // 4) Casilla
    {
        const FVector TileCenter = Board->TileToWorldCenter(FTileCoord(5, 1));
        Run(MakeCard(ECardTarget::Tile), nullptr, TileCenter + FVector(0, 0, 500));
        if (ASoulChainVFXActor* Chain = ExpectChain(TEXT("Tile"), 2))
        {
            TestTrue(TEXT("Tile: la altura del clic no cuenta"), FMath::Abs(Chain->GetNodeLocation(1).Z - Chain->GetNodeLocation(0).Z) < 1.0);
            TestTrue(TEXT("Tile: en la casilla"), Near2D(Chain->GetNodeLocation(1), TileCenter));
        }
        Clear();
    }

    // 5) Cadena radio 2, mismo equipo que el objetivo: salta a EnemyNear y luego a EnemyTwo; ignora aliados y lejanos
    {
        UBaseCard* Card = MakeCard(ECardTarget::Enemy);
        Effect->ChainRadius = 2;
        Effect->MaxChainedPieces = 5;
        Run(Card, Enemy, Enemy->GetActorLocation());
        if (ASoulChainVFXActor* Chain = ExpectChain(TEXT("Cadena"), 4))
        {
            TestTrue(TEXT("Cadena: primero la pieza mas cercana"), Near2D(Chain->GetNodeLocation(2), EnemyNear->GetActorLocation()));
            TestTrue(TEXT("Cadena: luego la siguiente"), Near2D(Chain->GetNodeLocation(3), EnemyTwo->GetActorLocation()));
            TestTrue(TEXT("Cadena: una a una, en orden"), Chain->GetNodeArrivalTime(1) < Chain->GetNodeArrivalTime(2)
                && Chain->GetNodeArrivalTime(2) < Chain->GetNodeArrivalTime(3));
        }
        Clear();
    }

    // 6) Limite de piezas, y filtro "Aliados del lanzador"
    {
        UBaseCard* Card = MakeCard(ECardTarget::Enemy);
        Effect->ChainRadius = 2;
        Effect->MaxChainedPieces = 1;
        Run(Card, Enemy, Enemy->GetActorLocation());
        ExpectChain(TEXT("Limite"), 3);
        Clear();

        Effect->MaxChainedPieces = 5;
        Effect->ChainRadius = 1;
        Effect->ChainTargets = EVFXChainTargets::AlliesOfCaster;
        Run(Card, Enemy, Enemy->GetActorLocation());
        if (ASoulChainVFXActor* Chain = ExpectChain(TEXT("Aliados"), 3))
        {
            TestTrue(TEXT("Aliados: es el aliado cercano"), Near2D(Chain->GetNodeLocation(2), AllyNearTarget->GetActorLocation()));
        }
        Clear();
    }

    // 7) Sin lanzador: el rayo empieza en el objetivo
    {
        UBaseCard* Card = MakeCard(ECardTarget::Enemy);
        Effect->bStartFromCaster = false;
        Run(Card, Enemy, Enemy->GetActorLocation());
        if (ASoulChainVFXActor* Chain = ExpectChain(TEXT("Sin lanzador"), 1))
        {
            TestTrue(TEXT("Sin lanzador: el objetivo conserva el sello"), Chain->HasSigil(0));
        }
        Clear();
    }

    // 8) Sin DataAsset: no hace nada ni rompe
    {
        UBaseCard* Card = MakeCard(ECardTarget::Enemy);
        Effect->Settings = nullptr;
        AddExpectedError(TEXT("no tiene DataAsset de Settings"), EAutomationExpectedErrorFlags::Contains, 1);
        Run(Card, Enemy, Enemy->GetActorLocation());
        TestEqual(TEXT("Sin settings: sin efecto"), Chains().Num(), 0);
    }

    // 9) El efecto termina solo y se destruye
    Run(MakeCard(ECardTarget::Enemy), Enemy, Enemy->GetActorLocation());
    if (ASoulChainVFXActor* Chain = ExpectChain(TEXT("Ciclo"), 2))
    {
        for (int32 Frame = 0; Frame < 60 * 20 && IsValid(Chain); ++Frame) Chain->AdvanceEffect(1.f / 60.f);
        TestFalse(TEXT("Ciclo: el actor se autodestruye al acabar"), IsValid(Chain));
    }
    return true;
}
#endif
