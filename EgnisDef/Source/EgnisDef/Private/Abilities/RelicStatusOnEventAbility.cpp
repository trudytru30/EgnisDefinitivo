#include "Abilities/RelicStatusOnEventAbility.h"
#include "AbilitySystemComponent.h"
#include "Characters/CharacterBase.h"
#include "Components/StatusEffectComponent.h"
#include "Relics/RelicDataAsset.h"

URelicStatusOnEventAbility::URelicStatusOnEventAbility()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
}

void URelicStatusOnEventAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	Definition = Cast<URelicDataAsset>(GetSourceObject(Handle, ActorInfo));
	UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	FString Error;
	if (!ASC || !Definition || !Definition->StatusOnEvent.Validate(Error))
	{
		UE_LOG(LogTemp, Warning, TEXT("[Relics] No se pudo activar el estado por evento: %s"), *Error);
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	ListeningASC = ASC;
	ListeningTag = Definition->StatusOnEvent.EventTag;
	EventHandle = ASC->GenericGameplayEventCallbacks.FindOrAdd(ListeningTag).AddUObject(this,
		&URelicStatusOnEventAbility::HandleStatusEvent);
}

void URelicStatusOnEventAbility::EndAbility(const FGameplayAbilitySpecHandle Handle,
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
	// Los estados ya aplicados terminan con sus turnos, aunque se retire la reliquia.
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void URelicStatusOnEventAbility::HandleStatusEvent(const FGameplayEventData* Payload)
{
	ACharacterBase* Owner = GetOwnerCharacter();
	if (bHandlingEvent || !IsActive() || !Definition || !Payload || !IsValid(Owner)
		|| !Owner->HasAuthority() || Owner->GetCurrentHealth() <= 0.f || Payload->Instigator != Owner)
	{
		return;
	}
	const FRelicStatusOnEventConfig Config = Definition->StatusOnEvent;
	if (Config.RequiredCult.IsValid() && !Payload->InstigatorTags.HasTagExact(Config.RequiredCult)) return;

	// GAS expone Target como const; esta accion necesita aplicar un estado al actor.
	ACharacterBase* Target = const_cast<ACharacterBase*>(Cast<ACharacterBase>(Payload->Target.Get()));
	if (!IsValid(Target) || Target->GetTeam() == Owner->GetTeam()
		|| Target->GetCurrentHealth() <= 0.f || !Target->StatusComp)
	{
		return;
	}
	TGuardValue<bool> EventGuard(bHandlingEvent, true);
	// Solo Target: no busca vecinos ni depende de que haya daño a la vida (el escudo no lo evita).
	Target->StatusComp->ApplyStatus(Config.Status, Config.Turns, Owner);
}
