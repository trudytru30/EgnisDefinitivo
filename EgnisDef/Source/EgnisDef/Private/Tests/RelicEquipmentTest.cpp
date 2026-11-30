#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Tests/RelicTestTypes.h"
#include "AbilitySystemComponent.h"
#include "Characters/Ally.h"
#include "Characters/HeroDataAsset.h"
#include "Components/RelicComponent.h"
#include "CoreAndSystems/CharacterStatsAttributesSet.h"
#include "CoreAndSystems/EgnisGameplayTags.h"
#include "CoreAndSystems/RunProgressionSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Relics/EgnisRelicSettings.h"
#include "Relics/RelicDataAsset.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRelicEquipmentTest, "Egnis.Relics.EquipmentLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRelicEquipmentTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	UGameInstance* GameInstance = NewObject<UGameInstance>(GEngine);
	World->SetGameInstance(GameInstance);
	URunProgressionSubsystem* Run = NewObject<URunProgressionSubsystem>(GameInstance);
	UEgnisRelicSettings* Settings = GetMutableDefault<UEgnisRelicSettings>();
	const auto SavedCatalog = Settings->Relics;
	ON_SCOPE_EXIT
	{
		Settings->Relics = SavedCatalog;
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};

	auto MakeRelic = [](const TCHAR* Id, float Bonus)
	{
		URelicDataAsset* Relic = NewObject<URelicDataAsset>();
		Relic->RelicId = FName(Id);
		Relic->GrantedAbilities.Add(UEgnisRelicTestAbility::StaticClass());
		FRelicEquippedEffect& Effect = Relic->EquippedEffects.AddDefaulted_GetRef();
		Effect.EffectClass = UEgnisRelicTestEffect::StaticClass();
		Effect.SetByCallerMagnitudes.Add(TAG_Data_Damage, Bonus);
		return Relic;
	};
	URelicDataAsset* RelicA = MakeRelic(TEXT("Rel_TestA"), 2.f);
	URelicDataAsset* RelicB = MakeRelic(TEXT("Rel_TestB"), 4.f);
	Settings->Relics = { RelicA, RelicB };
	UHeroDataAsset* Hero = NewObject<UHeroDataAsset>();
	const FName HeroId = URunProgressionSubsystem::GetHeroId(Hero);
	Run->AddHeroToRun(Hero);
	Run->AddRelic(RelicA->RelicId);
	Run->AddRelic(RelicB->RelicId);
	TestTrue(TEXT("Equip before deployment"), Run->EquipRelic(HeroId, RelicA->RelicId));
	TestFalse(TEXT("Respect one relic per hero"), Run->EquipRelic(HeroId, RelicB->RelicId));

	AAlly* Ally = World->SpawnActor<AAlly>();
	if (!TestNotNull(TEXT("Ally"), Ally)) return false;
	URelicComponent* Component = Ally->RelicComp;
	if (!TestNotNull(TEXT("Ally relic component created"), Component)) return false;
	UAbilitySystemComponent* ASC = Ally->GetAbilitySystemComponent();
	TestFalse(TEXT("Wait for initialized actor info"), Component->InitializeFromRun(Run, HeroId));
	// El mundo de prueba no arranca el ciclo de juego: inicializamos GAS para registrar los AttributeSets.
	ASC->InitializeComponent();
	if (!TestNotNull(TEXT("Ally stats registered in GAS"), ASC->GetSet<UCharacterStatsAttributeSet>())) return false;
	ASC->SetNumericAttributeBase(UCharacterStatsAttributeSet::GetSpeedAttribute(), 10.f);

	// Otro sistema usa las mismas clases: desequipar no debe quitar sus efectos ni habilidades.
	FGameplayEffectSpecHandle ExternalSpec = ASC->MakeOutgoingSpec(UEgnisRelicTestEffect::StaticClass(), 1.f, ASC->MakeEffectContext());
	ExternalSpec.Data->SetSetByCallerMagnitude(TAG_Data_Damage, 3.f);
	const FActiveGameplayEffectHandle ExternalEffect = ASC->ApplyGameplayEffectSpecToSelf(*ExternalSpec.Data.Get());
	const FGameplayAbilitySpecHandle ExternalAbility = ASC->GiveAbility(FGameplayAbilitySpec(UEgnisRelicTestAbility::StaticClass(), 1, INDEX_NONE, Hero));
	TestTrue(TEXT("Initialize equipped relic"), Component->InitializeFromRun(Run, HeroId));
	TestEqual(TEXT("Base + external + relic A"), Ally->GetCharacterSpeed(), 15);
	TestTrue(TEXT("Resolve catalog asset"), Component->GetAppliedRelic() == RelicA);

	auto CheckAbilities = [&](URelicDataAsset* ExpectedRelic)
	{
		int32 RelicCount = 0;
		for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
		{
			if (Spec.SourceObject.Get() == ExpectedRelic)
			{
				++RelicCount;
				TestTrue(TEXT("Passive activated after actor info was initialized"), Spec.IsActive());
			}
		}
		TestEqual(TEXT("One ability with the relic as SourceObject"), RelicCount, 1);
		TestEqual(TEXT("Hero ability and relic ability coexist"), ASC->GetActivatableAbilities().Num(), 2);
	};
	CheckAbilities(RelicA);
	Run->AddBones(10);
	Component->InitializeFromRun(Run, HeroId);
	Component->RefreshFromRun();
	TestEqual(TEXT("Repeated notifications never stack relic bonuses"), Ally->GetCharacterSpeed(), 15);
	CheckAbilities(RelicA);

	TestTrue(TEXT("Unequip returns relic to bag"), Run->UnequipRelic(HeroId, RelicA->RelicId));
	TestTrue(TEXT("Relic in bag"), Run->GetOwnedRelics().Contains(RelicA->RelicId));
	TestNull(TEXT("No applied relic after unequip"), Component->GetAppliedRelic());
	TestEqual(TEXT("External bonus survives unequip"), Ally->GetCharacterSpeed(), 13);
	TestNotNull(TEXT("External GE survives"), ASC->GetActiveGameplayEffect(ExternalEffect));
	TestNotNull(TEXT("External ability survives"), ASC->FindAbilitySpecFromHandle(ExternalAbility));
	TestEqual(TEXT("Only external ability remains"), ASC->GetActivatableAbilities().Num(), 1);

	TestTrue(TEXT("Equip another asset with the same ability and GE classes"), Run->EquipRelic(HeroId, RelicB->RelicId));
	TestEqual(TEXT("Relic B supplies different data"), Ally->GetCharacterSpeed(), 17);
	CheckAbilities(RelicB);
	Component->UninitializeFromRun();
	Run->AddBones(1);
	TestEqual(TEXT("Unbound component stays clean"), Ally->GetCharacterSpeed(), 13);
	FHeroRuntimeData HeroState;
	Run->GetHeroState(HeroId, HeroState);
	TestTrue(TEXT("Removing the actor binding preserves run equipment"), HeroState.EquippedRelics.Contains(RelicB->RelicId));

	AAlly* Redeployed = World->SpawnActor<AAlly>();
	if (!TestNotNull(TEXT("Redeployed hero"), Redeployed)) return false;
	if (!TestNotNull(TEXT("Redeployed relic component created"), Redeployed->RelicComp.Get())) return false;
	UAbilitySystemComponent* RedeployedASC = Redeployed->GetAbilitySystemComponent();
	RedeployedASC->InitializeComponent();
	if (!TestNotNull(TEXT("Redeployed stats registered in GAS"), RedeployedASC->GetSet<UCharacterStatsAttributeSet>())) return false;
	RedeployedASC->SetNumericAttributeBase(UCharacterStatsAttributeSet::GetSpeedAttribute(), 10.f);
	Redeployed->RelicComp->InitializeFromRun(Run, HeroId);
	TestEqual(TEXT("Redeploy restores equipped relic once"), Redeployed->GetCharacterSpeed(), 14);
	Run->InitializeRunRoster({ Hero });
	TestEqual(TEXT("Reset roster removes equipment from deployed actor"), Redeployed->GetCharacterSpeed(), 10);
	TestNull(TEXT("Reset clears applied definition"), Redeployed->RelicComp->GetAppliedRelic());
	Redeployed->RelicComp->UninitializeFromRun();

	// Los efectos instantaneos no se pueden deshacer retirando un handle.
	URelicDataAsset* Invalid = MakeRelic(TEXT("Rel_Invalid"), 1.f);
	Invalid->EquippedEffects[0].EffectClass = UGameplayEffect::StaticClass();
	FString Error;
	TestFalse(TEXT("Reject instant equip effects"), Invalid->ValidateDefinition(Error));
	Invalid->EquippedEffects.Reset();
	Invalid->GrantedAbilities.Add(UEgnisRelicTestAbility::StaticClass());
	TestFalse(TEXT("Reject duplicate ability grants in one relic"), Invalid->ValidateDefinition(Error));
	return true;
}
#endif
