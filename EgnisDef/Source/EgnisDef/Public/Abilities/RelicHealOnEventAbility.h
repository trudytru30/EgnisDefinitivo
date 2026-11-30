#pragma once

#include "CoreMinimal.h"
#include "Abilities/EgnisPassiveAbility.h"
#include "RelicHealOnEventAbility.generated.h"

class URelicDataAsset;
class UAbilitySystemComponent;

// Una instancia por portador. Los parametros vienen del DataAsset que concede la pasiva.
UCLASS(Blueprintable)
class EGNISDEF_API URelicHealOnEventAbility : public UEgnisPassiveAbility
{
	GENERATED_BODY()

public:
	URelicHealOnEventAbility();

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	void HandleHealEvent(const FGameplayEventData* Payload);

	UPROPERTY(Transient)
	TObjectPtr<URelicDataAsset> Definition;

	TWeakObjectPtr<UAbilitySystemComponent> ListeningASC;
	FGameplayTag ListeningTag;
	FDelegateHandle EventHandle;
	bool bHandlingEvent = false;
};
