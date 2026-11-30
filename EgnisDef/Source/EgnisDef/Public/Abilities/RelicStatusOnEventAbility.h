#pragma once

#include "CoreMinimal.h"
#include "Abilities/EgnisPassiveAbility.h"
#include "RelicStatusOnEventAbility.generated.h"

class URelicDataAsset;
class UAbilitySystemComponent;

// Pasiva compartida: aplica un estado al enemigo seleccionado del evento GAS.
// La duracion y las incompatibilidades siguen perteneciendo a StatusEffectComponent.
UCLASS(Blueprintable)
class EGNISDEF_API URelicStatusOnEventAbility : public UEgnisPassiveAbility
{
	GENERATED_BODY()

public:
	URelicStatusOnEventAbility();

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	void HandleStatusEvent(const FGameplayEventData* Payload);

	UPROPERTY(Transient)
	TObjectPtr<URelicDataAsset> Definition;

	TWeakObjectPtr<UAbilitySystemComponent> ListeningASC;
	FGameplayTag ListeningTag;
	FDelegateHandle EventHandle;
	bool bHandlingEvent = false;
};
