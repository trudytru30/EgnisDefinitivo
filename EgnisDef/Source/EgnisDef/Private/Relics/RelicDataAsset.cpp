#include "Relics/RelicDataAsset.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayEffect.h"
#include "Misc/DataValidation.h"
#include "Abilities/RelicHealOnEventAbility.h"
#include "Abilities/RelicStatusOnEventAbility.h"
#include "CoreAndSystems/EgnisGameplayTags.h"

bool FRelicHealOnEventConfig::Validate(FString& OutError) const
{
	OutError.Reset();
	if (!EventTag.IsValid() || !HealEffect || HealEffect->HasAnyClassFlags(CLASS_Abstract)
		|| !FMath::IsFinite(Amount) || Amount <= 0.f)
	{
		OutError = TEXT("HealOnEvent necesita un evento, un GE concreto y una cantidad positiva finita.");
		return false;
	}
	if (HealEffect.GetDefaultObject()->DurationPolicy != EGameplayEffectDurationType::Instant)
	{
		OutError = TEXT("HealOnEvent necesita un GE Instant: la curacion no se retira al desequipar.");
		return false;
	}
	if ((Target != ERelicHealTarget::Self && Target != ERelicHealTarget::NearbyAllies)
		|| (Target == ERelicHealTarget::NearbyAllies && Radius <= 0)
		|| (RequiredCult.IsValid() && !RequiredCult.MatchesTag(TAG_Cult)))
	{
		OutError = TEXT("HealOnEvent necesita un destinatario valido, radio positivo para aliados y un filtro de culto valido.");
		return false;
	}
	return true;
}

bool FRelicStatusOnEventConfig::Validate(FString& OutError) const
{
	OutError.Reset();
	if (!EventTag.IsValid() || !EventTag.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("Event")))
		|| (RequiredCult.IsValid() && !RequiredCult.MatchesTag(TAG_Cult)))
	{
		OutError = TEXT("StatusOnEvent necesita un evento bajo Event y un filtro de culto valido.");
		return false;
	}
	const UEnum* StatusEnum = StaticEnum<EStatusType>();
	if (Turns <= 0 || !StatusEnum->IsValidEnumValue(static_cast<int64>(Status))
		|| static_cast<int64>(Status) == StatusEnum->GetMaxEnumValue()
		|| Status == EStatusType::Status_Ashes || Status == EStatusType::Status_FieryCurse
		|| Status == EStatusType::Status_Madness)
	{
		OutError = TEXT("StatusOnEvent necesita un estado por turnos y una duracion positiva; los estados permanentes o por cargas no estan soportados.");
		return false;
	}
	return true;
}

bool URelicDataAsset::ValidateDefinition(FString& OutError) const
{
	OutError.Reset();
	if (RelicId.IsNone() || Price < 0)
	{
		OutError = TEXT("La reliquia necesita un RelicId y un precio no negativo.");
		return false;
	}

	TSet<UClass*> SeenAbilities;
	for (const TSubclassOf<UGameplayAbility>& AbilityClass : GrantedAbilities)
	{
		if (!AbilityClass || AbilityClass->HasAnyClassFlags(CLASS_Abstract) || SeenAbilities.Contains(AbilityClass.Get()))
		{
			OutError = TEXT("GrantedAbilities contiene una clase nula, abstracta o repetida.");
			return false;
		}
		SeenAbilities.Add(AbilityClass.Get());
		if (AbilityClass->IsChildOf(URelicHealOnEventAbility::StaticClass()) && !HealOnEvent.Validate(OutError))
		{
			return false;
		}
		if (AbilityClass->IsChildOf(URelicStatusOnEventAbility::StaticClass()) && !StatusOnEvent.Validate(OutError))
		{
			return false;
		}
	}

	for (const FRelicEquippedEffect& Entry : EquippedEffects)
	{
		if (!Entry.EffectClass || Entry.EffectClass->HasAnyClassFlags(CLASS_Abstract)
			|| !FMath::IsFinite(Entry.Level) || Entry.Level < 1.f)
		{
			OutError = TEXT("EquippedEffects necesita una clase concreta y un nivel valido >= 1.");
			return false;
		}
		const UGameplayEffect* Effect = Entry.EffectClass.GetDefaultObject();
		// UE 5.7 declara GetStackingType sin exportarlo desde GameplayAbilities.
		// Acceso compatible con la distribucion binaria hasta que el getter sea exportado.
		PRAGMA_DISABLE_DEPRECATION_WARNINGS
		const EGameplayEffectStackingType StackingType = Effect->StackingType;
		PRAGMA_ENABLE_DEPRECATION_WARNINGS
		if (Effect->DurationPolicy != EGameplayEffectDurationType::Infinite
			|| Effect->Period.GetValueAtLevel(Entry.Level) != 0.f
			|| StackingType != EGameplayEffectStackingType::None)
		{
			OutError = TEXT("Los efectos de equipo deben ser Infinite, sin periodo y con Stacking Type None.");
			return false;
		}
		for (const auto& Magnitude : Entry.SetByCallerMagnitudes)
		{
			if (!Magnitude.Key.IsValid() || !FMath::IsFinite(Magnitude.Value))
			{
				OutError = TEXT("SetByCallerMagnitudes contiene un tag o valor invalido.");
				return false;
			}
		}
	}
	return true;
}

#if WITH_EDITOR
EDataValidationResult URelicDataAsset::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult ParentResult = Super::IsDataValid(Context);
	FString Error;
	if (!ValidateDefinition(Error))
	{
		Context.AddError(FText::FromString(Error));
		return EDataValidationResult::Invalid;
	}
	return ParentResult == EDataValidationResult::Invalid ? ParentResult : EDataValidationResult::Valid;
}
#endif
