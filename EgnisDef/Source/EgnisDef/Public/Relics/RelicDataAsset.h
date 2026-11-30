#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "RelicDataAsset.generated.h"

class UGameplayAbility;
class UGameplayEffect;
class UTexture2D;

UENUM(BlueprintType)
enum class ERelicHealTarget : uint8
{
	Self,
	NearbyAllies
};

// Configuracion compartida por las reliquias que curan al recibir un evento GAS.
USTRUCT(BlueprintType)
struct EGNISDEF_API FRelicHealOnEventConfig
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Healing", meta = (Categories = "Event"))
	FGameplayTag EventTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Healing")
	TSubclassOf<UGameplayEffect> HealEffect;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Healing", meta = (ClampMin = "0.0"))
	float Amount = 5.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Healing")
	ERelicHealTarget Target = ERelicHealTarget::NearbyAllies;

	// Distancia Manhattan; NearbyAllies excluye al portador e incluye invocaciones.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Healing", meta = (ClampMin = "0", EditCondition = "Target == ERelicHealTarget::NearbyAllies"))
	int32 Radius = 5;

	// Opcional: filtra el culto del evento (InstigatorTags), no el del portador.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Healing", meta = (Categories = "Cult"))
	FGameplayTag RequiredCult;

	bool Validate(FString& OutError) const;
};

// Efecto que permanece mientras la reliquia esta equipada. Las acciones puntuales
// (curar, hacer daño...) pertenecen a sus habilidades, no a esta lista.
USTRUCT(BlueprintType)
struct EGNISDEF_API FRelicEquippedEffect
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Relic")
	TSubclassOf<UGameplayEffect> EffectClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Relic", meta = (ClampMin = "1"))
	float Level = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Relic")
	TMap<FGameplayTag, float> SetByCallerMagnitudes;
};

// Definicion compartida. El estado de la run y los contadores de las pasivas no se guardan aqui.
UCLASS(BlueprintType)
class EGNISDEF_API URelicDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	// Identificador estable usado por RunProgressionSubsystem (ej. Rel_DeerCloak).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Relic")
	FName RelicId;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UI")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UI", meta = (MultiLine = "true"))
	FText Description;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UI")
	TObjectPtr<UTexture2D> Icon;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Relic", meta = (ClampMin = "0"))
	int32 Price = 0;

	// Informativo: cualquier heroe puede equiparla, independientemente de su culto.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Relic", meta = (Categories = "Cult"))
	FGameplayTagContainer Cults;

	// Dato de diseño. La perdida al morir y los cadaveres se integraran en otro paso.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Relic")
	bool bFragile = false;

	// Las pasivas pueden derivar de UEgnisPassiveAbility para activarse al concederlas.
	// Su SourceObject sera este DataAsset, permitiendo compartir una clase entre reliquias.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Abilities")
	TArray<TSubclassOf<UGameplayAbility>> GrantedAbilities;

	// Solo GE infinitos, sin periodo ni stacking, para poder retirar exactamente este equipo.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Abilities")
	TArray<FRelicEquippedEffect> EquippedEffects;

	// Se usa cuando GrantedAbilities contiene RelicHealOnEventAbility o una clase hija.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Abilities|Healing")
	FRelicHealOnEventConfig HealOnEvent;

	bool ValidateDefinition(FString& OutError) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
