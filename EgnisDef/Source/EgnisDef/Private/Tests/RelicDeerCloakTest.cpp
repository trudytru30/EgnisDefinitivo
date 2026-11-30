#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "AbilitySystemComponent.h"
#include "Characters/Ally.h"
#include "Characters/HeroDataAsset.h"
#include "Components/GridMovementComponent.h"
#include "Components/RelicComponent.h"
#include "Components/StatusEffectComponent.h"
#include "CoreAndSystems/Board.h"
#include "CoreAndSystems/CharacterStatsAttributesSet.h"
#include "CoreAndSystems/EgnisGameplayTags.h"
#include "CoreAndSystems/RunProgressionSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Relics/RelicDataAsset.h"
#include "UObject/Script.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRelicDeerCloakTest, "Egnis.Relics.DeerCloak",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRelicDeerCloakTest::RunTest(const FString& Parameters)
{
	// El mundo aislado no inicia una partida completa. Permite ProcessEvent de los
	// delegados dinamicos del actor (OnStatusChanged) durante esta prueba de editor.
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

	// Usa el catalogo y los assets guardados, sin sustituirlos por definiciones de prueba.
	const FName RelicId(TEXT("Rel_DeerCloak"));
	URelicDataAsset* Relic = Run->GetRelicData(RelicId);
	if (!TestNotNull(TEXT("Deer Cloak resolves from project catalog"), Relic)) return false;
	FString Error;
	if (!TestTrue(TEXT("Deer Cloak definition is valid"), Relic->ValidateDefinition(Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Price"), Relic->Price, 2000);
	TestFalse(TEXT("Not fragile"), Relic->bFragile);
	TestTrue(TEXT("Informative cult"), Relic->Cults.HasTagExact(TAG_Cult_Egnis));
	TestTrue(TEXT("No ability required"), Relic->GrantedAbilities.IsEmpty());
	if (!TestEqual(TEXT("One equipped effect"), Relic->EquippedEffects.Num(), 1)) return false;

	ABoard* Board = World->SpawnActor<ABoard>();
	AAlly* Ally = World->SpawnActor<AAlly>();
	if (!TestNotNull(TEXT("Board"), Board) || !TestNotNull(TEXT("Ally"), Ally)) return false;
	if (!TestNotNull(TEXT("Relic component"), Ally->RelicComp.Get())) return false;
	UAbilitySystemComponent* ASC = Ally->GetAbilitySystemComponent();
	ASC->InitializeComponent();
	if (!TestNotNull(TEXT("Stats registered"), ASC->GetSet<UCharacterStatsAttributeSet>())) return false;
	Ally->Board = Board;
	Ally->CurrentTile = FTileCoord(0, 0);
	// Activa los observadores reales de Speed y estados. La run aislada se enlaza debajo.
	Ally->DispatchBeginPlay();
	ASC->SetNumericAttributeBase(UCharacterStatsAttributeSet::GetSpeedAttribute(), 10.f);
	TestEqual(TEXT("Base movement"), Ally->MoveComp->moveRange, 10);

	UHeroDataAsset* Hero = NewObject<UHeroDataAsset>();
	const FName HeroId = URunProgressionSubsystem::GetHeroId(Hero);
	Run->AddHeroToRun(Hero);
	Run->AddRelic(RelicId);
	TestTrue(TEXT("Bind to run"), Ally->RelicComp->InitializeFromRun(Run, HeroId));
	TestTrue(TEXT("Equip cloak"), Run->EquipRelic(HeroId, RelicId));
	TestEqual(TEXT("Cloak adds five to Speed"), Ally->GetCharacterSpeed(), 15);
	TestEqual(TEXT("Cloak updates movement"), Ally->MoveComp->moveRange, 15);
	TestEqual(TEXT("Base Speed is unchanged"), ASC->GetNumericAttributeBase(UCharacterStatsAttributeSet::GetSpeedAttribute()), 10.f);

	// La misma clase funciona con otra magnitud y su handle debe sobrevivir al desequipar.
	FGameplayEffectSpecHandle External = ASC->MakeOutgoingSpec(Relic->EquippedEffects[0].EffectClass, 1.f, ASC->MakeEffectContext());
	if (!TestTrue(TEXT("Reusable movement spec"), External.IsValid())) return false;
	External.Data->SetSetByCallerMagnitude(TAG_Data_MovementBonus, 2.f);
	const FActiveGameplayEffectHandle ExternalHandle = ASC->ApplyGameplayEffectSpecToSelf(*External.Data.Get());
	TestTrue(TEXT("External bonus applied"), ExternalHandle.IsValid());
	TestEqual(TEXT("Same effect with different data"), Ally->MoveComp->moveRange, 17);
	Run->AddBones(1);
	Ally->RelicComp->RefreshFromRun();
	TestEqual(TEXT("Notifications do not duplicate bonus"), Ally->MoveComp->moveRange, 17);

	TestTrue(TEXT("Apply Slowed"), Ally->StatusComp->ApplyStatus(EStatusType::Status_Slowed, 1, Ally));
	TestEqual(TEXT("Slowed affects total movement"), Ally->MoveComp->moveRange, 9);
	TestTrue(TEXT("Unequip cloak"), Run->UnequipRelic(HeroId, RelicId));
	TestEqual(TEXT("Only cloak bonus removed"), Ally->GetCharacterSpeed(), 12);
	TestEqual(TEXT("Slowed remains after unequip"), Ally->MoveComp->moveRange, 6);
	TestNotNull(TEXT("External effect survives"), ASC->GetActiveGameplayEffect(ExternalHandle));
	Ally->StatusComp->RemoveStatus(EStatusType::Status_Slowed);
	TestEqual(TEXT("Movement restored after Slowed"), Ally->MoveComp->moveRange, 12);
	ASC->RemoveActiveGameplayEffect(ExternalHandle);
	TestEqual(TEXT("Base movement restored"), Ally->MoveComp->moveRange, 10);
	TestTrue(TEXT("Re-equip cloak"), Run->EquipRelic(HeroId, RelicId));
	TestEqual(TEXT("Re-equip applies once"), Ally->MoveComp->moveRange, 15);
	Ally->RelicComp->UninitializeFromRun();
	TestEqual(TEXT("Unbind removes cloak bonus"), Ally->MoveComp->moveRange, 10);
	return true;
}
#endif
