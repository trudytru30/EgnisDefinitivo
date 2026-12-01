#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "AbilitySystemComponent.h"
#include "Abilities/EgnisAbilityLibrary.h"
#include "Characters/Ally.h"
#include "Characters/Enemy.h"
#include "Characters/HeroDataAsset.h"
#include "Components/RelicComponent.h"
#include "Components/StatusEffectComponent.h"
#include "CoreAndSystems/Board.h"
#include "CoreAndSystems/EgnisGameplayTags.h"
#include "CoreAndSystems/RunProgressionSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Environment/ObstacleBase.h"
#include "Relics/EgnisRelicSettings.h"
#include "Relics/RelicDataAsset.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRelicMouflonHelmetTest, "Egnis.Relics.MouflonHelmet",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRelicMouflonHelmetTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	UGameInstance* GameInstance = NewObject<UGameInstance>(GEngine);
	World->SetGameInstance(GameInstance);
	UEgnisRelicSettings* Settings = GetMutableDefault<UEgnisRelicSettings>();
	const auto SavedCatalog = Settings->Relics;
	ON_SCOPE_EXIT
	{
		Settings->Relics = SavedCatalog;
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};
	URunProgressionSubsystem* Run = NewObject<URunProgressionSubsystem>(GameInstance);
	const FName RelicId(TEXT("Rel_MouflonHelmet"));
	URelicDataAsset* Relic = Run->GetRelicData(RelicId);
	if (!TestNotNull(TEXT("Helmet resolves from catalog"), Relic)) return false;
	FString Error;
	if (!TestTrue(TEXT("Valid helmet definition"), Relic->ValidateDefinition(Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Price"), Relic->Price, 2500);
	TestFalse(TEXT("Not fragile"), Relic->bFragile);
	TestTrue(TEXT("Informative cult"), Relic->Cults.HasTagExact(TAG_Cult_Wers));
	TestTrue(TEXT("No equipped GE needed"), Relic->EquippedEffects.IsEmpty());
	if (!TestEqual(TEXT("One passive"), Relic->GrantedAbilities.Num(), 1)) return false;

	ABoard* Board = World->SpawnActor<ABoard>();
	if (!TestNotNull(TEXT("Board"), Board)) return false;
	auto Spawn = [&](FTileCoord Tile, bool bEnemy) -> ACharacterBase*
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ACharacterBase* Character = World->SpawnActor<ACharacterBase>(
			bEnemy ? AEnemy::StaticClass() : AAlly::StaticClass(), FTransform::Identity, Params);
		if (!TestNotNull(TEXT("Test character"), Character)) return nullptr;
		Character->Board = Board;
		Character->CurrentTile = Tile;
		UAbilitySystemComponent* ASC = Character->GetAbilitySystemComponent();
		ASC->InitializeComponent();
		ASC->SetNumericAttributeBase(UHealthAttributeSet::GetHealthAttribute(), 100.f);
		TestTrue(TEXT("Register character"), Board->RegisterOccupant(Tile, Character));
		return Character;
	};
	AAlly* Owner = Cast<AAlly>(Spawn(FTileCoord(2, 2), false));
	ACharacterBase* Ally = Spawn(FTileCoord(2, 3), false);
	AEnemy* Enemy = Cast<AEnemy>(Spawn(FTileCoord(3, 2), true));
	ACharacterBase* NearbyEnemy = Spawn(FTileCoord(3, 3), true);
	AObstacleBase* Obstacle = World->SpawnActor<AObstacleBase>();
	if (!Owner || !Ally || !Enemy || !NearbyEnemy || !Obstacle) return false;
	UHeroDataAsset* Hero = NewObject<UHeroDataAsset>();
	const FName HeroId = URunProgressionSubsystem::GetHeroId(Hero);
	Run->AddHeroToRun(Hero);
	Run->AddRelic(RelicId);
	TestTrue(TEXT("Bind owner"), Owner->RelicComp->InitializeFromRun(Run, HeroId));
	TestTrue(TEXT("Equip helmet"), Run->EquipRelic(HeroId, RelicId));
	TestFalse(TEXT("Equip does not apply status"), Enemy->StatusComp->HasStatus(EStatusType::Status_Slowed));
	auto Send = [&](AActor* Target, FGameplayTag Cult = TAG_Cult_Wers,
		FGameplayTag Event = TAG_Event_Card_Played, AActor* Instigator = nullptr)
	{
		FGameplayTagContainer Tags;
		if (Cult.IsValid()) Tags.AddTag(Cult);
		UEgnisAbilityLibrary::SendEvent(Owner, Event, Instigator ? Instigator : Owner, Target, 0.f, nullptr, Tags);
	};
	auto TurnsLeft = [](ACharacterBase* Character, EStatusType Type)
	{
		for (const FActiveStatus& Status : Character->StatusComp->GetActiveStatuses())
		{
			if (Status.Type == Type) return Status.TurnsLeft;
		}
		return 0;
	};
	Send(Enemy, TAG_Cult_Egnis);
	Send(Enemy, FGameplayTag());
	Send(Enemy, TAG_Cult_Wers, TAG_Event_Turn_Start);
	Send(Enemy, TAG_Cult_Wers, TAG_Event_Card_Played, Ally);
	TestFalse(TEXT("Wrong cult, event or caster ignored"), Enemy->StatusComp->HasStatus(EStatusType::Status_Slowed));
	Send(nullptr);
	Send(Owner);
	Send(Ally);
	Send(Obstacle);
	TestFalse(TEXT("Owner excluded"), Owner->StatusComp->HasStatus(EStatusType::Status_Slowed));
	TestFalse(TEXT("Ally excluded"), Ally->StatusComp->HasStatus(EStatusType::Status_Slowed));
	TestFalse(TEXT("No fallback target for tile or obstacle"), Enemy->StatusComp->HasStatus(EStatusType::Status_Slowed));

	// Un escudo normal no bloquea estados; no es necesario un evento de daño a la vida.
	Enemy->GetAbilitySystemComponent()->SetNumericAttributeBase(UHealthAttributeSet::GetShieldAttribute(), 50.f);
	const int32 BaseMove = Enemy->GetMoveRange();
	Send(Enemy);
	TestEqual(TEXT("Selected enemy slowed one turn"), TurnsLeft(Enemy, EStatusType::Status_Slowed), 1);
	TestTrue(TEXT("Status tag granted through existing component"), Enemy->GetAbilitySystemComponent()->HasMatchingGameplayTag(TAG_Status_Slowed));
	TestEqual(TEXT("Enemy movement reduced"), Enemy->GetMoveRange(), FMath::Max(1, FMath::CeilToInt(BaseMove * 0.5f)));
	TestEqual(TEXT("Shield unchanged"), Enemy->GetAbilitySystemComponent()->GetNumericAttribute(UHealthAttributeSet::GetShieldAttribute()), 50.f);
	TestFalse(TEXT("Nearby enemy excluded"), NearbyEnemy->StatusComp->HasStatus(EStatusType::Status_Slowed));
	Send(Enemy);
	TestEqual(TEXT("Repeated cards do not add turns"), TurnsLeft(Enemy, EStatusType::Status_Slowed), 1);
	Enemy->StatusComp->ApplyStatus(EStatusType::Status_Slowed, 3, Ally);
	Send(Enemy);
	TestEqual(TEXT("Longer existing duration preserved"), TurnsLeft(Enemy, EStatusType::Status_Slowed), 3);
	Enemy->StatusComp->RemoveStatus(EStatusType::Status_Slowed);

	// Cenizas permite detectar suscripciones duplicadas aunque Ralentizado no se apile.
	Run->AddBones(1);
	Owner->RelicComp->InitializeFromRun(Run, HeroId);
	Owner->RelicComp->RefreshFromRun();
	Enemy->StatusComp->ApplyAshes(1, Enemy);
	Send(Enemy);
	TestFalse(TEXT("One Ashes charge blocks the single application"), Enemy->StatusComp->HasStatus(EStatusType::Status_Slowed));
	TestFalse(TEXT("Ashes charge consumed"), Enemy->StatusComp->HasStatus(EStatusType::Status_Ashes));
	Send(Enemy);
	TestTrue(TEXT("Next card applies after Ashes"), Enemy->StatusComp->HasStatus(EStatusType::Status_Slowed));
	TestTrue(TEXT("Unequip helmet"), Run->UnequipRelic(HeroId, RelicId));
	TestEqual(TEXT("Unequip keeps applied status"), TurnsLeft(Enemy, EStatusType::Status_Slowed), 1);
	Enemy->StatusComp->OnOwnerTurnStart();
	TestTrue(TEXT("Slowed lasts during enemy turn"), Enemy->StatusComp->HasStatus(EStatusType::Status_Slowed));
	Enemy->StatusComp->OnOwnerTurnEnd();
	TestFalse(TEXT("Expires at enemy turn end"), Enemy->StatusComp->HasStatus(EStatusType::Status_Slowed));
	TestEqual(TEXT("Enemy movement restored"), Enemy->GetMoveRange(), BaseMove);
	Send(Enemy);
	TestFalse(TEXT("Unequipped listener removed"), Enemy->StatusComp->HasStatus(EStatusType::Status_Slowed));
	TestTrue(TEXT("Re-equip helmet"), Run->EquipRelic(HeroId, RelicId));
	Enemy->GetAbilitySystemComponent()->SetNumericAttributeBase(UHealthAttributeSet::GetHealthAttribute(), 0.f);
	Send(Enemy);
	TestFalse(TEXT("Dead target ignored"), Enemy->StatusComp->HasStatus(EStatusType::Status_Slowed));
	Enemy->GetAbilitySystemComponent()->SetNumericAttributeBase(UHealthAttributeSet::GetHealthAttribute(), 100.f);
	Owner->GetAbilitySystemComponent()->SetNumericAttributeBase(UHealthAttributeSet::GetHealthAttribute(), 0.f);
	Send(Enemy);
	TestFalse(TEXT("Dead owner ignored"), Enemy->StatusComp->HasStatus(EStatusType::Status_Slowed));
	Owner->GetAbilitySystemComponent()->SetNumericAttributeBase(UHealthAttributeSet::GetHealthAttribute(), 100.f);
	Send(Enemy);
	TestTrue(TEXT("Re-equipped passive works"), Enemy->StatusComp->HasStatus(EStatusType::Status_Slowed));
	Owner->RelicComp->UninitializeFromRun();
	Enemy->StatusComp->RemoveStatus(EStatusType::Status_Slowed);
	Send(Enemy);
	TestFalse(TEXT("Unbind removes listener"), Enemy->StatusComp->HasStatus(EStatusType::Status_Slowed));
	Run->UnequipRelic(HeroId, RelicId);

	// Misma GA, datos distintos. No crea otra reliquia de produccion.
	URelicDataAsset* Variant = DuplicateObject<URelicDataAsset>(Relic, GetTransientPackage());
	Variant->RelicId = TEXT("Rel_TestStatusOnEvent");
	Variant->StatusOnEvent.EventTag = TAG_Event_Damage_Dealt;
	Variant->StatusOnEvent.RequiredCult = TAG_Cult_Egnis;
	Variant->StatusOnEvent.Status = EStatusType::Status_Exposed;
	Variant->StatusOnEvent.Turns = 2;
	Settings->Relics.Add(Variant);
	Run->AddRelic(Variant->RelicId);
	Owner->RelicComp->InitializeFromRun(Run, HeroId);
	TestTrue(TEXT("Equip variant"), Run->EquipRelic(HeroId, Variant->RelicId));
	Send(Enemy);
	TestFalse(TEXT("Variant ignores original trigger"), Enemy->StatusComp->HasStatus(EStatusType::Status_Exposed));
	Send(Enemy, TAG_Cult_Wers, TAG_Event_Damage_Dealt);
	TestFalse(TEXT("Variant uses configured cult"), Enemy->StatusComp->HasStatus(EStatusType::Status_Exposed));
	Send(Enemy, TAG_Cult_Egnis, TAG_Event_Damage_Dealt);
	TestEqual(TEXT("Shared GA applies configured state and duration"), TurnsLeft(Enemy, EStatusType::Status_Exposed), 2);
	Owner->RelicComp->UninitializeFromRun();
	Enemy->StatusComp->RemoveStatus(EStatusType::Status_Exposed);
	Send(Enemy, TAG_Cult_Egnis, TAG_Event_Damage_Dealt);
	TestFalse(TEXT("Variant listener removed"), Enemy->StatusComp->HasStatus(EStatusType::Status_Exposed));
	const FRelicStatusOnEventConfig ValidConfig = Variant->StatusOnEvent;
	Variant->StatusOnEvent.Turns = 0;
	TestFalse(TEXT("Reject zero turns"), Variant->ValidateDefinition(Error));
	Variant->StatusOnEvent = ValidConfig;
	Variant->StatusOnEvent.Status = static_cast<EStatusType>(255);
	TestFalse(TEXT("Reject invalid state"), Variant->ValidateDefinition(Error));
	Variant->StatusOnEvent = ValidConfig;
	Variant->StatusOnEvent.EventTag = TAG_Cult_Wers;
	TestFalse(TEXT("Reject non-event tag"), Variant->ValidateDefinition(Error));
	Variant->StatusOnEvent = ValidConfig;
	Variant->StatusOnEvent.RequiredCult = TAG_Status_Slowed;
	TestFalse(TEXT("Reject non-cult filter"), Variant->ValidateDefinition(Error));
	Variant->StatusOnEvent = ValidConfig;
	Variant->StatusOnEvent.Status = EStatusType::Status_Ashes;
	TestFalse(TEXT("Reject charges in turn configuration"), Variant->ValidateDefinition(Error));
	TestEqual(TEXT("Production duration unchanged"), Relic->StatusOnEvent.Turns, 1);
	return true;
}
#endif
