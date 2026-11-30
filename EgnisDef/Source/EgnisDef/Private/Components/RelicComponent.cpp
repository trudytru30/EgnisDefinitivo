#include "Components/RelicComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbility.h"
#include "CoreAndSystems/RunProgressionSubsystem.h"
#include "GameplayEffect.h"
#include "Relics/RelicDataAsset.h"

URelicComponent::URelicComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool URelicComponent::InitializeFromRun(URunProgressionSubsystem* Run, FName HeroId)
{
	AActor* Owner = GetOwner();
	UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Owner);
	if (!IsValid(Owner) || !Owner->HasAuthority() || !Run || HeroId.IsNone()
		|| !ASC || ASC->GetAvatarActor() != Owner)
	{
		return false;
	}

	if (RunSubsystem.Get() != Run || BoundHeroId != HeroId || OwnerASC.Get() != ASC)
	{
		UninitializeFromRun();
		RunSubsystem = Run;
		OwnerASC = ASC;
		BoundHeroId = HeroId;
	}
	Run->OnRunChanged.AddUniqueDynamic(this, &URelicComponent::RefreshFromRun);
	RefreshFromRun();
	return true;
}

void URelicComponent::UninitializeFromRun()
{
	if (URunProgressionSubsystem* Run = RunSubsystem.Get())
	{
		Run->OnRunChanged.RemoveDynamic(this, &URelicComponent::RefreshFromRun);
	}
	RunSubsystem.Reset();
	BoundHeroId = NAME_None;
	RemoveAppliedRelic();
	OwnerASC.Reset();
}

void URelicComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UninitializeFromRun();
	Super::EndPlay(EndPlayReason);
}

void URelicComponent::RefreshFromRun()
{
	// Una pasiva puede modificar la run al concederse o cancelarse.
	// Resolver ese aviso despues evita duplicar habilidades durante la misma aplicacion.
	if (bRefreshing)
	{
		bRefreshPending = true;
		return;
	}
	TGuardValue<bool> RefreshGuard(bRefreshing, true);
	do
	{
		bRefreshPending = false;
		RefreshEquipment();
	}
	while (bRefreshPending && RunSubsystem.IsValid());
}

void URelicComponent::RefreshEquipment()
{
	URunProgressionSubsystem* Run = RunSubsystem.Get();
	if (!Run || !OwnerASC.IsValid()) return;

	FHeroRuntimeData Hero;
	const bool bHasHero = Run->GetHeroState(BoundHeroId, Hero);
	const FName RelicId = bHasHero && Hero.EquippedRelics.Num() == 1 ? Hero.EquippedRelics[0] : NAME_None;
	if (AppliedRelic && AppliedRelic->RelicId == RelicId) return;
	if (!AppliedRelic && RelicId.IsNone()) return;

	RemoveAppliedRelic();
	if (RelicId.IsNone()) return;

	URelicDataAsset* Relic = Run->GetRelicData(RelicId);
	if (!Relic)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Relics] %s: no se pudo resolver %s en Project Settings > Egnis > Reliquias."),
			*BoundHeroId.ToString(), *RelicId.ToString());
		return;
	}
	ApplyRelic(Relic);
}

bool URelicComponent::ApplyRelic(URelicDataAsset* Relic)
{
	UAbilitySystemComponent* ASC = OwnerASC.Get();
	FString Error;
	if (!ASC || !Relic) return false;
	if (!Relic->ValidateDefinition(Error))
	{
		UE_LOG(LogTemp, Warning, TEXT("[Relics] %s: %s"), *Relic->GetName(), *Error);
		return false;
	}

	AppliedRelic = Relic;
	// Primero los efectos: la pasiva ya vera las bonificaciones al autoactivarse.
	for (const FRelicEquippedEffect& Entry : Relic->EquippedEffects)
	{
		FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
		Context.AddSourceObject(Relic);
		FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(Entry.EffectClass, Entry.Level, Context);
		if (!Spec.IsValid())
		{
			RemoveAppliedRelic();
			return false;
		}
		for (const auto& Magnitude : Entry.SetByCallerMagnitudes)
		{
			Spec.Data->SetSetByCallerMagnitude(Magnitude.Key, Magnitude.Value);
		}
		const FActiveGameplayEffectHandle Handle = ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
		if (!Handle.IsValid())
		{
			UE_LOG(LogTemp, Warning, TEXT("[Relics] No se pudo aplicar %s de %s."), *Entry.EffectClass->GetName(), *Relic->GetName());
			RemoveAppliedRelic();
			return false;
		}
		AppliedEffects.Add(Handle);
	}
	for (const TSubclassOf<UGameplayAbility>& AbilityClass : Relic->GrantedAbilities)
	{
		const FGameplayAbilitySpecHandle Handle = ASC->GiveAbility(FGameplayAbilitySpec(AbilityClass, 1, INDEX_NONE, Relic));
		if (!Handle.IsValid())
		{
			RemoveAppliedRelic();
			return false;
		}
		GrantedAbilities.Add(Handle);
	}
	return true;
}

void URelicComponent::RemoveAppliedRelic()
{
	// Retirar solo nuestros handles, incluso si otra habilidad usa la misma clase de GE.
	TArray<FGameplayAbilitySpecHandle> AbilitiesToRemove = MoveTemp(GrantedAbilities);
	TArray<FActiveGameplayEffectHandle> EffectsToRemove = MoveTemp(AppliedEffects);
	AppliedRelic = nullptr;
	if (UAbilitySystemComponent* ASC = OwnerASC.Get())
	{
		for (const FGameplayAbilitySpecHandle& Handle : AbilitiesToRemove)
		{
			ASC->CancelAbilityHandle(Handle);
			ASC->ClearAbility(Handle);
		}
		for (const FActiveGameplayEffectHandle& Handle : EffectsToRemove)
		{
			ASC->RemoveActiveGameplayEffect(Handle);
		}
	}
}
