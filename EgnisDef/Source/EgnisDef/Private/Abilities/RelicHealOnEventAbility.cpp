#include "Abilities/RelicHealOnEventAbility.h"
#include "Abilities/EgnisAbilityLibrary.h"
#include "AbilitySystemComponent.h"
#include "Characters/CharacterBase.h"
#include "CoreAndSystems/EgnisGameplayTags.h"
#include "Relics/RelicDataAsset.h"

URelicHealOnEventAbility::URelicHealOnEventAbility()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
}

void URelicHealOnEventAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	Definition = Cast<URelicDataAsset>(GetSourceObject(Handle, ActorInfo));
	UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	FString Error;
	if (!ASC || !Definition || !Definition->HealOnEvent.Validate(Error))
	{
		UE_LOG(LogTemp, Warning, TEXT("[Relics] No se pudo activar la curacion por evento: %s"), *Error);
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	ListeningASC = ASC;
	ListeningTag = Definition->HealOnEvent.EventTag;
	EventHandle = ASC->GenericGameplayEventCallbacks.FindOrAdd(ListeningTag).AddUObject(this,
		&URelicHealOnEventAbility::HandleHealEvent);
}

void URelicHealOnEventAbility::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	if (UAbilitySystemComponent* ASC = ListeningASC.Get())
	{
		if (FGameplayEventMulticastDelegate* Event = ASC->GenericGameplayEventCallbacks.Find(ListeningTag))
		{
			Event->Remove(EventHandle);
		}
	}
	EventHandle.Reset();
	ListeningASC.Reset();
	ListeningTag = FGameplayTag();
	Definition = nullptr;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void URelicHealOnEventAbility::HandleHealEvent(const FGameplayEventData* Payload)
{
	ACharacterBase* Owner = GetOwnerCharacter();
	if (bHandlingEvent || !IsActive() || !Definition || !Payload || !IsValid(Owner)
		|| !Owner->HasAuthority() || Owner->GetCurrentHealth() <= 0.f || Payload->Instigator != Owner)
	{
		return;
	}
	const FRelicHealOnEventConfig Config = Definition->HealOnEvent;
	if (Config.RequiredCult.IsValid() && !Payload->InstigatorTags.HasTagExact(Config.RequiredCult)) return;
	TGuardValue<bool> EventGuard(bHandlingEvent, true);

	TArray<ACharacterBase*> Targets;
	if (Config.Target == ERelicHealTarget::Self)
	{
		Targets.Add(Owner);
	}
	else
	{
		Targets = UEgnisAbilityLibrary::GetCharactersAround(Owner->Board, Owner->CurrentTile, Config.Radius);
		Targets.Remove(Owner);
	}
	for (ACharacterBase* Target : Targets)
	{
		if (!IsActive() || !IsValid(Owner) || Owner->GetCurrentHealth() <= 0.f) break;
		if (!IsValid(Target) || Target->GetTeam() != Owner->GetTeam() || Target->GetCurrentHealth() <= 0.f) continue;
		UAbilitySystemComponent* TargetASC = Target->GetAbilitySystemComponent();
		const float Amount = FMath::Min(Config.Amount, Target->GetMaxHealth() - Target->GetCurrentHealth());
		if (!TargetASC || Amount <= 0.f) continue;
		FGameplayEffectContextHandle Context = TargetASC->MakeEffectContext();
		Context.AddInstigator(Owner, Owner);
		Context.AddSourceObject(Definition);
		FGameplayEffectSpecHandle Spec = TargetASC->MakeOutgoingSpec(Config.HealEffect, 1.f, Context);
		if (Spec.IsValid())
		{
			Spec.Data->SetSetByCallerMagnitude(TAG_Data_Damage, Amount);
			TargetASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
		}
	}
}
