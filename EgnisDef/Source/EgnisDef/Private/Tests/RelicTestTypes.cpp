#include "Tests/RelicTestTypes.h"
#include "CoreAndSystems/CharacterStatsAttributesSet.h"
#include "CoreAndSystems/EgnisGameplayTags.h"

UEgnisRelicTestEffect::UEgnisRelicTestEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FSetByCallerFloat Magnitude;
	Magnitude.DataTag = TAG_Data_Damage;
	FGameplayModifierInfo Modifier;
	Modifier.Attribute = UCharacterStatsAttributeSet::GetSpeedAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Magnitude);
	Modifiers.Add(Modifier);
}

UEgnisRelicTestAbility::UEgnisRelicTestAbility()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
}

void UEgnisRelicTestAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	// Permanece activa hasta que se retira la reliquia; no ejecuta ninguna regla de diseño.
}
