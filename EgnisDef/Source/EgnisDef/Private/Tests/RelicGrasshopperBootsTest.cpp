#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "AbilitySystemComponent.h"
#include "Characters/Ally.h"
#include "Characters/HeroDataAsset.h"
#include "Components/RelicComponent.h"
#include "Components/StatusEffectComponent.h"
#include "CoreAndSystems/CharacterStatsAttributesSet.h"
#include "CoreAndSystems/EgnisGameplayTags.h"
#include "CoreAndSystems/HealthAttributeSet.h"
#include "CoreAndSystems/LevelDataAsset.h"
#include "CoreAndSystems/PlatformTileSubsystem.h"
#include "CoreAndSystems/RunProgressionSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Environment/ObstacleBase.h"
#include "Environment/ExplosiveObstacle.h"
#include "Relics/RelicDataAsset.h"
#include "UObject/Script.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRelicGrasshopperBootsTest, "Egnis.Relics.GrasshopperBoots",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRelicGrasshopperBootsTest::RunTest(const FString& Parameters)
{
	FEditorScriptExecutionGuard ScriptExecutionGuard;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	UGameInstance* GameInstance = NewObject<UGameInstance>(GEngine);
	World->SetGameInstance(GameInstance);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};
	URunProgressionSubsystem* Run = NewObject<URunProgressionSubsystem>(GameInstance);
	const FName RelicId(TEXT("Rel_GrasshopperBoots"));
	URelicDataAsset* Relic = Run->GetRelicData(RelicId);
	if (!TestNotNull(TEXT("Boots resolve from catalog"), Relic)) return false;
	FString Error;
	if (!TestTrue(TEXT("Valid boots definition"), Relic->ValidateDefinition(Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Price"), Relic->Price, 2000);
	TestFalse(TEXT("Not fragile"), Relic->bFragile);
	TestTrue(TEXT("Informative cult"), Relic->Cults.HasTagExact(TAG_Cult_Doru));
	TestTrue(TEXT("No ability needed"), Relic->GrantedAbilities.IsEmpty());
	if (!TestEqual(TEXT("One equipped effect"), Relic->EquippedEffects.Num(), 1)) return false;

	ABoard* Board = World->SpawnActor<ABoard>();
	if (!TestNotNull(TEXT("Board"), Board)) return false;
	ULevelDataAsset* Level = NewObject<ULevelDataAsset>(Board);
	Level->Width = Level->Height = 12;
	Level->GridRows.SetNum(12);
	for (FTileRow& Row : Level->GridRows) Row.Columns.Init(ETileType::Normal, 12);
	Level->GridRows[4].Columns[4] = ETileType::Water;
	Level->GridRows[3].Columns[4] = ETileType::Void;
	Level->GridRows[6].Columns[6] = ETileType::Ice;
	Board->CurrentLevelData = Level;
	Board->GenerateBoard();
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAlly* Ally = World->SpawnActor<AAlly>(AAlly::StaticClass(), FTransform::Identity, Spawn);
	if (!TestNotNull(TEXT("Ally"), Ally)) return false;
	UAbilitySystemComponent* ASC = Ally->GetAbilitySystemComponent();
	ASC->InitializeComponent();
	Ally->Board = Board;
	Ally->CurrentTile = FTileCoord(4, 4);
	Ally->SetActorLocation(Board->TileToWorldCenter(Ally->CurrentTile));
	Ally->MoveComp->BoardActor = Board;
	Ally->MoveComp->movePattern = EMovePattern::Straight_WBlock;
	Ally->DispatchBeginPlay();
	ASC->SetNumericAttributeBase(UCharacterStatsAttributeSet::GetSpeedAttribute(), 10.f);
	TestEqual(TEXT("River halves movement without boots"), Ally->MoveComp->moveRange, 5);

	AObstacleBase* Rock = World->SpawnActor<AObstacleBase>();
	AObstacleBase* Trunk = World->SpawnActor<AObstacleBase>();
	AExplosiveObstacle* Explosive = World->SpawnActor<AExplosiveObstacle>();
	AAlly* Other = World->SpawnActor<AAlly>(AAlly::StaticClass(), FTransform::Identity, Spawn);
	if (!Rock || !Trunk || !Explosive || !Other) return false;
	Trunk->bDestructible = true;
	Board->SetTileOccupant(FTileCoord(5, 4), Rock);
	Board->SetTileOccupant(FTileCoord(3, 4), Trunk);
	Board->SetTileOccupant(FTileCoord(4, 5), Other);
	Board->SetTileOccupant(FTileCoord(5, 3), Explosive);
	TestFalse(TEXT("Rock blocks normal movement"), Ally->MoveComp->canMoveToTile(FTileCoord(6, 4)));
	TestFalse(TEXT("Trunk blocks normal movement"), Ally->MoveComp->canMoveToTile(FTileCoord(2, 4)));

	UHeroDataAsset* Hero = NewObject<UHeroDataAsset>();
	const FName HeroId = URunProgressionSubsystem::GetHeroId(Hero);
	Run->AddHeroToRun(Hero);
	Run->AddRelic(RelicId);
	TestTrue(TEXT("Bind to run"), Ally->RelicComp->InitializeFromRun(Run, HeroId));
	TestTrue(TEXT("Equip boots"), Run->EquipRelic(HeroId, RelicId));
	TestEqual(TEXT("Equipping in river refreshes movement immediately"), Ally->MoveComp->moveRange, 10);
	TestEqual(TEXT("Speed stays unchanged"), Ally->GetCharacterSpeed(), 10);
	TestFalse(TEXT("Boots do not grant Elusive"), Ally->StatusComp->HasStatus(EStatusType::Status_Elusive));
	TestTrue(TEXT("Cross rock"), Ally->MoveComp->canMoveToTile(FTileCoord(6, 4)));
	TestTrue(TEXT("Cross trunk"), Ally->MoveComp->canMoveToTile(FTileCoord(2, 4)));
	TestFalse(TEXT("Cannot stop on rock"), Ally->MoveComp->canMoveToTile(FTileCoord(5, 4)));
	TestFalse(TEXT("Cannot cross unit"), Ally->MoveComp->canMoveToTile(FTileCoord(4, 6)));
	TestFalse(TEXT("Cannot cross void"), Ally->MoveComp->canMoveToTile(FTileCoord(4, 2)));
	TestFalse(TEXT("Cannot cross explosive obstacle"), Ally->MoveComp->canMoveToTile(FTileCoord(6, 2)));
	Board->SetTileBlocked(FTileCoord(5, 4), true);
	TestFalse(TEXT("Blocked terrain stays blocked even with rock"), Ally->MoveComp->canMoveToTile(FTileCoord(6, 4)));
	Board->SetTileBlocked(FTileCoord(5, 4), false);
	TestFalse(TEXT("Cannot move outside board"), Ally->MoveComp->canMoveToTile(FTileCoord(-1, 4)));

	// Los patrones conservan su forma y sus destinos libres; solo cambia el cruce de obstaculos.
	Ally->MoveComp->movePattern = EMovePattern::StraightLine_Cardinal;
	TestTrue(TEXT("Cardinal crosses rock"), Ally->MoveComp->canMoveToTile(FTileCoord(6, 4)));
	Board->SetTileOccupant(FTileCoord(5, 5), Rock);
	Ally->MoveComp->movePattern = EMovePattern::DiagonalPlusRing1;
	TestTrue(TEXT("Diagonal crosses rock"), Ally->MoveComp->canMoveToTile(FTileCoord(7, 7)));
	for (EMovePattern Pattern : { EMovePattern::L_CanStop, EMovePattern::L_MustEnd })
	{
		Ally->MoveComp->movePattern = Pattern;
		TestFalse(TEXT("L cannot stop on obstacle"), Ally->MoveComp->canMoveToTileLimited(FTileCoord(5, 5), 2));
		TestTrue(TEXT("L crosses rock to free destination"), Ally->MoveComp->canMoveToTileLimited(FTileCoord(6, 5), 3));
	}
	Board->SetTileOccupant(FTileCoord(5, 5), nullptr);
	Ally->MoveComp->movePattern = EMovePattern::Straight_WBlock;

	Run->AddBones(1);
	Ally->RelicComp->RefreshFromRun();
	TestEqual(TEXT("Notifications do not duplicate permission"), ASC->GetTagCount(TAG_Rule_Movement_IgnoreRiverPenalty), 1);
	TestTrue(TEXT("Slowed applied"), Ally->StatusComp->ApplyStatus(EStatusType::Status_Slowed, 1, Ally));
	TestEqual(TEXT("Boots do not prevent Slowed"), Ally->MoveComp->moveRange, 5);
	Ally->StatusComp->RemoveStatus(EStatusType::Status_Slowed);
	TestEqual(TEXT("Removing Slowed restores movement in river"), Ally->MoveComp->moveRange, 10);
	TestTrue(TEXT("Unequip boots"), Run->UnequipRelic(HeroId, RelicId));
	TestEqual(TEXT("Unequipping in river restores penalty"), Ally->MoveComp->moveRange, 5);
	TestFalse(TEXT("Unequipping restores obstacle blocking"), Ally->MoveComp->canMoveToTile(FTileCoord(6, 4)));

	TestTrue(TEXT("Apply Elusive independently"), Ally->StatusComp->ApplyStatus(EStatusType::Status_Elusive, 1, Ally));
	TestTrue(TEXT("Elusive still crosses rock"), Ally->MoveComp->canMoveToTile(FTileCoord(6, 4)));
	TestTrue(TEXT("Elusive still crosses units"), Ally->MoveComp->canMoveToTile(FTileCoord(4, 6)));
	TestEqual(TEXT("Elusive alone does not bypass river"), Ally->MoveComp->moveRange, 5);
	Ally->StatusComp->RemoveStatus(EStatusType::Status_Elusive);
	TestTrue(TEXT("Re-equip boots"), Run->EquipRelic(HeroId, RelicId));
	FGameplayEffectSpecHandle External = ASC->MakeOutgoingSpec(Relic->EquippedEffects[0].EffectClass, 1.f, ASC->MakeEffectContext());
	if (!TestTrue(TEXT("External effect spec"), External.IsValid())) return false;
	const FActiveGameplayEffectHandle ExternalHandle = ASC->ApplyGameplayEffectSpecToSelf(*External.Data.Get());
	TestTrue(TEXT("External permission applied"), ExternalHandle.IsValid());
	Ally->RelicComp->UninitializeFromRun();
	TestEqual(TEXT("External permission survives relic removal"), Ally->MoveComp->moveRange, 10);
	ASC->RemoveActiveGameplayEffect(ExternalHandle);
	TestEqual(TEXT("Last permission removal refreshes river penalty"), Ally->MoveComp->moveRange, 5);
	TestFalse(TEXT("All obstacle permissions removed"), ASC->HasMatchingGameplayTag(TAG_Rule_Movement_PassBasicObstacles));
	TestTrue(TEXT("Rebind equipped boots"), Ally->RelicComp->InitializeFromRun(Run, HeroId));
	TestEqual(TEXT("Rebind applies boots once"), ASC->GetTagCount(TAG_Rule_Movement_IgnoreRiverPenalty), 1);

	// Usa las rutas reales de entrada en fuego y hundimiento: las botas no evitan sus consecuencias.
	ASC->SetNumericAttributeBase(UHealthAttributeSet::GetMaxHealthAttribute(), 100.f);
	ASC->SetNumericAttributeBase(UHealthAttributeSet::GetHealthAttribute(), 100.f);
	Board->AddFireTile(FTileCoord(3, 3), 2, 7.f);
	TestTrue(TEXT("Enter burning tile"), Ally->SetCurrentTile(FTileCoord(3, 3)));
	TestEqual(TEXT("Fire still deals damage"), Ally->GetCurrentHealth(), 93.f);
	TestTrue(TEXT("Enter ice platform"), Ally->SetCurrentTile(FTileCoord(6, 6)));
	UPlatformTileSubsystem* Platforms = NewObject<UPlatformTileSubsystem>(World);
	Platforms->SinkNow(FTileCoord(6, 6));
	TestTrue(TEXT("Platform still sinks"), Board->IsTileBlocked(FTileCoord(6, 6)));
	TestTrue(TEXT("Sinking is still lethal with boots"), Ally->IsActorBeingDestroyed());
	return true;
}
#endif
