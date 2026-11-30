#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "AbilitySystemComponent.h"
#include "Abilities/EgnisAbilityLibrary.h"
#include "Characters/Ally.h"
#include "Characters/Enemy.h"
#include "Characters/HeroDataAsset.h"
#include "Components/RelicComponent.h"
#include "CoreAndSystems/Board.h"
#include "CoreAndSystems/EgnisGameplayTags.h"
#include "CoreAndSystems/RunProgressionSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Relics/EgnisRelicSettings.h"
#include "Relics/RelicDataAsset.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRelicCopperIncensoryTest, "Egnis.Relics.CopperIncensory",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRelicCopperIncensoryTest::RunTest(const FString& Parameters)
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
	const FName RelicId(TEXT("Rel_CopperIncensory"));
	URelicDataAsset* Relic = Run->GetRelicData(RelicId);
	if (!TestNotNull(TEXT("Incensory resolves from project catalog"), Relic)) return false;
	FString Error;
	if (!TestTrue(TEXT("Incensory definition valid"), Relic->ValidateDefinition(Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Price"), Relic->Price, 2000);
	TestFalse(TEXT("Not fragile"), Relic->bFragile);
	TestTrue(TEXT("Informative cult"), Relic->Cults.HasTagExact(TAG_Cult_Mern));
	TestTrue(TEXT("Healing is not an equipped GE"), Relic->EquippedEffects.IsEmpty());
	if (!TestEqual(TEXT("One passive"), Relic->GrantedAbilities.Num(), 1)) return false;

	ABoard* Board = World->SpawnActor<ABoard>();
	if (!TestNotNull(TEXT("Board"), Board)) return false;
	Board->BoardSizeX = Board->BoardSizeY = 20;
	auto Spawn = [&](FTileCoord Tile, float Health, bool bEnemy = false) -> ACharacterBase*
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ACharacterBase* Character = World->SpawnActor<ACharacterBase>(
			bEnemy ? AEnemy::StaticClass() : AAlly::StaticClass(), FTransform::Identity, SpawnParams);
		if (!TestNotNull(TEXT("Test character"), Character)) return nullptr;
		Character->Board = Board;
		Character->CurrentTile = Tile;
		UAbilitySystemComponent* ASC = Character->GetAbilitySystemComponent();
		ASC->InitializeComponent();
		ASC->SetNumericAttributeBase(UHealthAttributeSet::GetHealthAttribute(), Health);
		TestTrue(TEXT("Register test character"), Board->RegisterOccupant(Tile, Character));
		return Character;
	};
	AAlly* Owner = Cast<AAlly>(Spawn(FTileCoord(4, 4), 50.f));
	ACharacterBase* Near = Spawn(FTileCoord(4, 5), 50.f);
	ACharacterBase* Edge = Spawn(FTileCoord(9, 4), 98.f);
	ACharacterBase* Far = Spawn(FTileCoord(10, 4), 50.f);
	ACharacterBase* Diagonal = Spawn(FTileCoord(7, 7), 50.f);
	AAlly* Summon = Cast<AAlly>(Spawn(FTileCoord(4, 6), 50.f));
	ACharacterBase* Enemy = Spawn(FTileCoord(5, 4), 50.f, true);
	ACharacterBase* Dead = Spawn(FTileCoord(4, 3), 0.f);
	if (!Owner || !Near || !Edge || !Far || !Diagonal || !Summon || !Enemy || !Dead) return false;
	Summon->bIsSummon = true;
	if (!TestNotNull(TEXT("Relic component"), Owner->RelicComp.Get())) return false;
	UAbilitySystemComponent* OwnerASC = Owner->GetAbilitySystemComponent();
	UHeroDataAsset* Hero = NewObject<UHeroDataAsset>();
	const FName HeroId = URunProgressionSubsystem::GetHeroId(Hero);
	Run->AddHeroToRun(Hero);
	Run->AddRelic(RelicId);
	TestTrue(TEXT("Bind owner"), Owner->RelicComp->InitializeFromRun(Run, HeroId));
	TestTrue(TEXT("Equip incensory"), Run->EquipRelic(HeroId, RelicId));
	TestEqual(TEXT("Equip does not heal"), Near->GetCurrentHealth(), 50.f);

	auto Send = [&](AActor* Receiver, FGameplayTag Event, FGameplayTag Cult = FGameplayTag())
	{
		FGameplayTagContainer Tags;
		if (Cult.IsValid()) Tags.AddTag(Cult);
		UEgnisAbilityLibrary::SendEvent(Receiver, Event, Receiver, nullptr, 0.f, nullptr, Tags);
	};
	Send(Owner, TAG_Event_Turn_End);
	Send(Near, TAG_Event_Turn_Start);
	TestEqual(TEXT("Only owner turn start triggers healing"), Near->GetCurrentHealth(), 50.f);
	Send(Owner, TAG_Event_Turn_Start);
	TestEqual(TEXT("Nearby ally healed five"), Near->GetCurrentHealth(), 55.f);
	TestEqual(TEXT("Boundary included, health capped"), Edge->GetCurrentHealth(), 100.f);
	TestEqual(TEXT("No overheal in base health"), Edge->GetAbilitySystemComponent()->GetNumericAttributeBase(UHealthAttributeSet::GetHealthAttribute()), 100.f);
	TestEqual(TEXT("Summon included"), Summon->GetCurrentHealth(), 55.f);
	TestEqual(TEXT("Owner excluded"), Owner->GetCurrentHealth(), 50.f);
	TestEqual(TEXT("Enemy excluded"), Enemy->GetCurrentHealth(), 50.f);
	TestEqual(TEXT("Dead ally excluded"), Dead->GetCurrentHealth(), 0.f);
	TestEqual(TEXT("Outside radius excluded"), Far->GetCurrentHealth(), 50.f);
	TestEqual(TEXT("Manhattan radius, not square"), Diagonal->GetCurrentHealth(), 50.f);
	Run->AddBones(1);
	Owner->RelicComp->InitializeFromRun(Run, HeroId);
	Owner->RelicComp->RefreshFromRun();
	Send(Owner, TAG_Event_Turn_Start);
	TestEqual(TEXT("No duplicate subscriptions"), Near->GetCurrentHealth(), 60.f);
	TestTrue(TEXT("Unequip"), Run->UnequipRelic(HeroId, RelicId));
	Send(Owner, TAG_Event_Turn_Start);
	TestEqual(TEXT("Unequip keeps previous healing and stops future healing"), Near->GetCurrentHealth(), 60.f);
	TestTrue(TEXT("Re-equip"), Run->EquipRelic(HeroId, RelicId));
	TestEqual(TEXT("Re-equip does not heal"), Near->GetCurrentHealth(), 60.f);
	Send(Owner, TAG_Event_Turn_Start);
	TestEqual(TEXT("Re-equip heals only once"), Near->GetCurrentHealth(), 65.f);
	OwnerASC->SetNumericAttributeBase(UHealthAttributeSet::GetHealthAttribute(), 0.f);
	Send(Owner, TAG_Event_Turn_Start);
	TestEqual(TEXT("Dead owner cannot heal"), Near->GetCurrentHealth(), 65.f);
	OwnerASC->SetNumericAttributeBase(UHealthAttributeSet::GetHealthAttribute(), 50.f);
	Owner->RelicComp->UninitializeFromRun();
	Send(Owner, TAG_Event_Turn_Start);
	TestEqual(TEXT("Unbind removes event listener"), Near->GetCurrentHealth(), 65.f);
	Run->UnequipRelic(HeroId, RelicId);

	// La misma GA con datos distintos: comprueba la reutilizacion sin crear otra reliquia de produccion.
	URelicDataAsset* Variant = DuplicateObject<URelicDataAsset>(Relic, GetTransientPackage());
	Variant->RelicId = TEXT("Rel_TestSelfHeal");
	Variant->HealOnEvent.EventTag = TAG_Event_Card_Played;
	Variant->HealOnEvent.Target = ERelicHealTarget::Self;
	Variant->HealOnEvent.Amount = 3.f;
	Variant->HealOnEvent.RequiredCult = TAG_Cult_Mern;
	Settings->Relics.Add(Variant);
	Run->AddRelic(Variant->RelicId);
	Owner->RelicComp->InitializeFromRun(Run, HeroId);
	Run->EquipRelic(HeroId, Variant->RelicId);
	Send(Owner, TAG_Event_Turn_Start);
	Send(Owner, TAG_Event_Card_Played, TAG_Cult_Wers);
	Send(Owner, TAG_Event_Card_Played);
	TestEqual(TEXT("Configured event and cult filter"), Owner->GetCurrentHealth(), 50.f);
	Send(Owner, TAG_Event_Card_Played, TAG_Cult_Mern);
	TestEqual(TEXT("Shared GA heals self with configured amount"), Owner->GetCurrentHealth(), 53.f);
	TestEqual(TEXT("Self configuration leaves allies unchanged"), Near->GetCurrentHealth(), 65.f);
	Owner->RelicComp->UninitializeFromRun();
	Send(Owner, TAG_Event_Card_Played, TAG_Cult_Mern);
	TestEqual(TEXT("Self-heal listener also cleaned up"), Owner->GetCurrentHealth(), 53.f);
	Variant->HealOnEvent.Amount = 0.f;
	TestFalse(TEXT("Reject invalid healing amount"), Variant->ValidateDefinition(Error));
	TestEqual(TEXT("Shared production data remains unchanged"), Relic->HealOnEvent.Amount, 5.f);
	return true;
}
#endif
