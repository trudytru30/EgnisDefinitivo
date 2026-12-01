#pragma once

#include "CoreMinimal.h"
#include "Characters/CharacterBase.h"
#include "Components/GridMovementComponent.h"
#include "GameFramework/Character.h"
#include "CoreAndSystems/EnergyAttributeSet.h"
#include "Characters/HeroClassData.h"
#include "GameplayAbilitySpecHandle.h"
#include "Ally.generated.h"

class UAudioManager;
class UBaseCard;
class UStaticMeshComponent;
class UHeroDataAsset;
class URelicComponent;

UCLASS()
class EGNISDEF_API AAlly : public ACharacterBase
{
	GENERATED_BODY()

public:
	AAlly();
	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;
	void LossPoints(int32 Cost);
	void GainPoints(int32 Bonus);
	// Como GainPoints pero sin tope de MaxEnergy. La energia extra se pierde al reponerse al empezar el turno.
	void GainPointsIgnoringMax(int32 Bonus);
	void ResetEnergyForTurn();

	UFUNCTION(BlueprintCallable, Category = "Setup")
	virtual void InitializeFromData(UHeroDataAsset* HeroData);

	virtual UFMODEvent* GetAttackSoundEvent() const override;
	virtual float GetAudioPitch() const override;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Setup")
	TObjectPtr<UHeroDataAsset> HeroAsset = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Abilities")
	class UEnergyAttributeSet* EnergyAttributeSet;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Abilities")
	class UCharacterStatsAttributeSet* StatsAttributeSet;

	// Componente de movimiento en grid: va aqui, en Ally, y no en CharacterBase — AEnemy no lo usa
	// (tiene su propia logica de movimiento, ver Enemy::MoveTowardClosesPlayer), y BattleManager::
	// RequestMove ya lo busca dinamicamente con FindComponentByClass, asi que solo hace falta que
	// exista en las unidades que realmente lo necesitan.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	UGridMovementComponent* MoveComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<URelicComponent> RelicComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	UStaticMeshComponent* ModelMesh;

	// Invocaciones (espiritus): un aliado mas, pero no cuenta para ganar o perder ni para la salud del equipo.
	// Lo pone Card_SummonEffect al crearlo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Summon")
	bool bIsSummon = false;

	UPROPERTY(BlueprintReadOnly, Category = "Summon")
	TWeakObjectPtr<ACharacterBase> SummonOwner;

	// Vida con la que nace una invocacion (0 = usa la Vitality de la tabla).
	float HealthOverride = 0.f;

	bool CountsForVictory() const { return !bIsSummon; }

	// "Mareo de invocacion": true = no puede jugar cartas ni moverse. BattleManager lo quita
	// al empezar el siguiente turno del jugador.
	UFUNCTION(BlueprintPure, Category = "Summon")
	bool IsSummoningSick() const { return bSummoningSick; }

	void SetSummoningSick(bool bSick) { bSummoningSick = bSick; }
	
	// Aarquetipo/color de este aliado
	// Reutiliza EColorType (ya
	// definido para las cartas: Grey=comun, Turquoise=area, Indigo=utilidad, DarkMagenta=ataque
	// fuerte, Vermillion=ataque ligero)
	// Lo usa DeckManager::IsCardArchetypeAvailable para
	// saber si hay que pintar en gris una carta cuyo arquetipo no tiene dueño en el equipo.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Cults")
	//EColorType ArchetypeColor = EColorType::Grey;
	FGameplayTagContainer Cults;

	UFUNCTION(BlueprintPure, Category="Cults")
	bool HasCult(FGameplayTag Cult) const { return Cults.HasTag(Cult); }

	UFUNCTION(BlueprintPure, Category="Card Archetype", meta=(DeprecatedFunction, DeprecationMessage="Usa CanBePlayedBy de la carta o HasCult"))
	//EColorType GetArchetypeColor() const { return ArchetypeColor; }
	bool HasArchetypeColor(EColorType Color) const;

	// Rango actual del personaje. Punto unico de lectura: las heridas, pasivas y reliquias
	// se aplican aqui dentro.
	UFUNCTION(BlueprintPure, Category="Stats|Range")
	int32 GetCharacterRange() const;

	// Rango con el que puede jugar una carta: rango de la carta + rango del personaje.
	UFUNCTION(BlueprintPure, Category="Stats|Range")
	int32 GetEffectiveRange(const UBaseCard* Card) const;

	// Piedad actual. Punto unico de lectura: heridas (Perforacion), pasivas y reliquias
	// se aplicaran aqui dentro, igual que con el rango.
	UFUNCTION(BlueprintPure, Category="Stats|Piety")
	float GetCharacterPiety() const;
	
	UFUNCTION(BlueprintPure, Category="Energy")
	int32 GetCurrentEnergy() const;

	UFUNCTION(BlueprintPure, Category="Energy")
	int32 GetMaxEnergy() const;

	UFUNCTION(BlueprintPure, Category="Energy")
	int32 GetSecondWindEnergy() const;

	UFUNCTION(BlueprintCallable, Category="Energy")
	void AddSecondWindEnergy(int32 Amount, int32 MaxAmount);

	UFUNCTION(BlueprintPure, Category="Energy")
	bool CanPayCardCost(const UBaseCard* Card) const;

	void PayCardCost(const UBaseCard* Card);
	
	// Power y velocidad actuales
	UFUNCTION(BlueprintPure, Category="Stats|Power")
	float GetCharacterPower() const;

	UFUNCTION(BlueprintPure, Category="Stats|Speed")
	int32 GetCharacterSpeed() const;
	
	// Respuesta de Riposte: juega la carta RiposteCard contra Target si esta dentro de su alcance.
	// No gasta energia, no toca la mano y no comprueba CanAct (un aturdido tambien responde).
	// Devuelve true si golpeo.
	bool CounterAttack(ACharacterBase* Target);

	// Mantiene GridMovementComponent::moveRange igual que el atributo Speed
	void RefreshMoveRange();//movido a public cuando el characterbase entra o sale del rio
	
protected:
	virtual void BeginPlay() override;
	
	
	void OnSpeedChanged(const struct FOnAttributeChangeData& Data);
	void OnRiverMovementRuleChanged(FGameplayTag Tag, int32 NewCount);
	
	UFUNCTION()
	void OnStatusesChanged();

	void GrantHeroAbilities(const UHeroDataAsset* HeroData);

private:
	bool bSummoningSick = false;

	TArray<FGameplayAbilitySpecHandle> GrantedHeroAbilities;
};
