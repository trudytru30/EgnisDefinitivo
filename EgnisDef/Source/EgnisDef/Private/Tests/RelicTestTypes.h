#pragma once

#include "Abilities/EgnisPassiveAbility.h"
#include "GameplayEffect.h"
#include "RelicTestTypes.generated.h"

// Fixtures nativos sin assets: solo los usa la prueba de ciclo de equipamiento.
UCLASS(Transient, NotBlueprintable)
class UEgnisRelicTestEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UEgnisRelicTestEffect();
};

UCLASS(Transient, NotBlueprintable)
class UEgnisRelicTestAbility : public UEgnisPassiveAbility
{
	GENERATED_BODY()
public:
	UEgnisRelicTestAbility();
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
};
