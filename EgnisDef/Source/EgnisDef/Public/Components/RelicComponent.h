#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayAbilitySpecHandle.h"
#include "GameplayEffectTypes.h"
#include "RelicComponent.generated.h"

class UAbilitySystemComponent;
class URelicDataAsset;
class URunProgressionSubsystem;

// Refleja en GAS el equipo del heroe. La bolsa y EquippedRelics pertenecen a la run.
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class EGNISDEF_API URelicComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URelicComponent();

	// Llamar despues de inicializar el ASC y las estadisticas del personaje.
	bool InitializeFromRun(URunProgressionSubsystem* Run, FName HeroId);
	void UninitializeFromRun();

	UFUNCTION(BlueprintCallable, Category = "Relics")
	void RefreshFromRun();

	UFUNCTION(BlueprintPure, Category = "Relics")
	URelicDataAsset* GetAppliedRelic() const { return AppliedRelic; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void RefreshEquipment();
	bool ApplyRelic(URelicDataAsset* Relic);
	void RemoveAppliedRelic();

	UPROPERTY(Transient)
	TObjectPtr<URelicDataAsset> AppliedRelic;

	UPROPERTY(Transient)
	TWeakObjectPtr<URunProgressionSubsystem> RunSubsystem;

	UPROPERTY(Transient)
	TWeakObjectPtr<UAbilitySystemComponent> OwnerASC;

	FName BoundHeroId;
	TArray<FGameplayAbilitySpecHandle> GrantedAbilities;
	TArray<FActiveGameplayEffectHandle> AppliedEffects;
	bool bRefreshing = false;
	bool bRefreshPending = false;
};
