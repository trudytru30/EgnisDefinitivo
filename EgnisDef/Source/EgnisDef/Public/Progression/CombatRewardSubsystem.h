#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "CombatRewardSubsystem.generated.h"

class UBaseCard;
class UCombatTimerSubsystem;
class URunProgressionSubsystem;

//Se lanza al elegir o saltar. Card = carta elegida, o vacia si se ha saltado
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRewardCardResolved, UBaseCard*, Card);

//Desglose de los huesos (para la pantalla de recompensas)
USTRUCT(BlueprintType)
struct EGNISDEF_API FCombatReward
{
	GENERATED_BODY()

	//false = todavia no ha terminado el combate
	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	bool bIsValid = false;

	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	bool bVictory = false;

	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	int32 HeroesAlive = 0;

	//false = el temporizador no ha avisado nunca: no hay extra por tiempo
	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	bool bHasTime = false;

	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	float TimeRemaining = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	int32 BaseBones = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	int32 HeroesBones = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	int32 TimeBones = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	int32 TotalBones = 0;

	//true = el total se ha recortado por el tope
	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	bool bLimited = false;

	//true = los huesos ya estan en la mochila. false = no habia run activa
	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	bool bGranted = false;

	FString Describe() const;
};

//Recompensas de combate: huesos y elegir carta. Empieza de cero en cada nivel
//BattleSceneManager llama a GrantCombatReward al acabar, antes de ShowRewardsUI
//La pantalla lee GetLastReward y GetCardChoices, y llama a ChooseCard o SkipCard
UCLASS()
class EGNISDEF_API UCombatRewardSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	//Solo calcula o sortea, no da nada
	FCombatReward CalculateReward(bool bVictory, int32 HeroesAlive, bool bHasTime, float TimeRemaining) const;
	TArray<UBaseCard*> DrawCards(const TArray<FName>& DeployedHeroIds) const;

	//Da los huesos y prepara las cartas (solo con run activa y una vez por combate)
	void GrantCombatReward(bool bVictory, int32 HeroesAlive, const TArray<FName>& DeployedHeroIds);

	//Para la pantalla de recompensas

	UFUNCTION(BlueprintPure, Category = "Combat|Reward")
	FCombatReward GetLastReward() const { return LastReward; }

	//Cartas a elegir. Se vacia al elegir o saltar
	UFUNCTION(BlueprintPure, Category = "Combat|Reward")
	TArray<UBaseCard*> GetCardChoices() const;

	UFUNCTION(BlueprintPure, Category = "Combat|Reward")
	bool IsCardChoicePending() const { return CardChoices.Num() > 0; }

	UFUNCTION(BlueprintPure, Category = "Combat|Reward")
	bool CanSkipCard() const;

	//true = al elegirla se mejora la que ya se tiene en vez de anadir otra
	UFUNCTION(BlueprintPure, Category = "Combat|Reward")
	bool WillUpgradeOwnedCard(UBaseCard* Card) const;

	//Index = posicion en GetCardChoices (empieza en 0)
	UFUNCTION(BlueprintCallable, Category = "Combat|Reward")
	bool ChooseCard(int32 Index);

	UFUNCTION(BlueprintCallable, Category = "Combat|Reward")
	bool SkipCard();

	UPROPERTY(BlueprintAssignable, Category = "Combat|Reward")
	FOnRewardCardResolved OnCardResolved;

	//true = hay que decidir la carta antes de salir del combate
	bool IsBlockingExit() const;

private:
	UFUNCTION()
	void HandleTimeRemaining(float TimeRemaining, float TotalTime);

	URunProgressionSubsystem* GetRun() const;

	TWeakObjectPtr<UCombatTimerSubsystem> CombatTimer;

	UPROPERTY()
	FCombatReward LastReward;

	UPROPERTY()
	TArray<TObjectPtr<UBaseCard>> CardChoices;

	bool bTimerReported = false;
	float LastTimeRemaining = 0.f;
};
