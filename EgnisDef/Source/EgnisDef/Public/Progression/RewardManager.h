#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "RewardManager.generated.h"

class UBaseCard;
class UCombatTimerSubsystem;
class URunProgressionSubsystem;
class UGameInstance;

// Se lanza al elegir o saltar la carta. Card = la carta elegida, o vacía si no se ha elegido ninguna
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRewardCardResolved, UBaseCard*, Card);

// Se lanza al seleccionar o deseleccionar una carta en la pantalla. INDEX_NONE (-1) = ninguna seleccionada
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRewardSelectionChanged, int32, SelectedIndex);

// Desglose de los huesos para la pantalla de recompensas
USTRUCT(BlueprintType)
struct EGNISDEF_API FCombatReward
{
	GENERATED_BODY()

	// false = el combate todavía no ha terminado
	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	bool bIsValid = false;

	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	bool bVictory = false;

	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	int32 HeroesAlive = 0;

	// false = el temporizador no ha avisado nunca: no hay extra por tiempo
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

	// true = el total se ha recortado por el tope
	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	bool bLimited = false;

	// true = los huesos ya están en la mochila. false = no había run activa (o la run ha terminado en este combate)
	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	bool bGranted = false;

	FString Describe() const;
};

// Recompensas del combate: huesos y elegir carta. Lo crea y lo guarda UBattleSceneManager (GetRewardManager),
// así que empieza de cero en cada combate. El BattleSceneManager llama a GrantCombatReward al acabar el combate,
// antes de abrir la pantalla. La pantalla (URewardScreenWidget) enseña GetCardChoices, selecciona con SelectCard
// y al pulsar Continuar llama a BattleSceneManager->ContinueFromRewards, que se queda la carta seleccionada
// (ConfirmSelection) y vuelve al mapa.
// Opciones en Project Settings > Egnis > Recompensas.
UCLASS(BlueprintType)
class EGNISDEF_API URewardManager : public UObject
{
	GENERATED_BODY()

public:
	virtual UWorld* GetWorld() const override;
	virtual void BeginDestroy() override;

	// Si no hay ninguna run empezada, empieza una con Starting Loadout (Project Settings > Egnis > Recompensas > Run).
	// La llama el mapa al abrirse, así al jugar desde el mapa la carta elegida se queda en el mazo de la run
	static void StartRunIfNone(UGameInstance* GameInstance);

	// La llama URunStartWorldSubsystem al cargar el menú principal: la siguiente vez que se entre en el mapa
	// empieza una run nueva aunque haya una a medias
	static void RequestNewRun() { bNewRunRequested = true; }

	// Lo llama el BattleSceneManager al crearlo: empieza a escuchar el temporizador para el extra por tiempo
	void Initialize();

	// Solo calculan o sortean, no dan nada
	FCombatReward CalculateReward(bool bVictory, int32 HeroesAlive, bool bHasTime, float TimeRemaining) const;
	TArray<UBaseCard*> DrawCards(const TArray<FName>& DeployedHeroIds) const;

	// Da los huesos y prepara las cartas (solo con run activa y una vez por combate)
	void GrantCombatReward(bool bVictory, int32 HeroesAlive, const TArray<FName>& DeployedHeroIds);

	UFUNCTION(BlueprintPure, Category = "Combat|Reward")
	FCombatReward GetLastReward() const { return LastReward; }

	// Cartas a elegir. Se vacía al elegir o saltar
	UFUNCTION(BlueprintPure, Category = "Combat|Reward")
	TArray<UBaseCard*> GetCardChoices() const;

	UFUNCTION(BlueprintPure, Category = "Combat|Reward")
	bool IsCardChoicePending() const { return CardChoices.Num() > 0; }

	UFUNCTION(BlueprintPure, Category = "Combat|Reward")
	bool CanSkipCard() const;

	// true = al elegirla se mejora la que ya se tiene en vez de añadir otra copia
	UFUNCTION(BlueprintPure, Category = "Combat|Reward")
	bool WillUpgradeOwnedCard(UBaseCard* Card) const;

	// Selección de la pantalla: un clic selecciona la carta y otro clic en la misma la deselecciona.
	// Seleccionar no da nada: la carta se da en ConfirmSelection (botón Continuar)
	UFUNCTION(BlueprintCallable, Category = "Combat|Reward")
	void ToggleCardSelection(int32 Index);

	UFUNCTION(BlueprintCallable, Category = "Combat|Reward")
	void ClearSelection();

	// INDEX_NONE (-1) = ninguna
	UFUNCTION(BlueprintPure, Category = "Combat|Reward")
	int32 GetSelectedIndex() const { return SelectedIndex; }

	UFUNCTION(BlueprintPure, Category = "Combat|Reward")
	UBaseCard* GetSelectedCard() const;

	// Se queda la carta seleccionada; si no hay ninguna, no se lleva nada. Devuelve la carta dada (o nada)
	UFUNCTION(BlueprintCallable, Category = "Combat|Reward")
	UBaseCard* ConfirmSelection();

	// Index = posición en GetCardChoices (empieza en 0)
	UFUNCTION(BlueprintCallable, Category = "Combat|Reward")
	bool ChooseCard(int32 Index);

	UFUNCTION(BlueprintCallable, Category = "Combat|Reward")
	bool SkipCard();

	UPROPERTY(BlueprintAssignable, Category = "Combat|Reward")
	FOnRewardCardResolved OnCardResolved;

	UPROPERTY(BlueprintAssignable, Category = "Combat|Reward")
	FOnRewardSelectionChanged OnSelectionChanged;

	// true = hay que decidir la carta antes de salir del combate (Require Card Decision)
	bool IsBlockingExit() const;

private:
	UFUNCTION()
	void HandleTimeRemaining(float TimeRemaining, float TotalTime);

	URunProgressionSubsystem* GetRun() const;
	void ResolveChoice(UBaseCard* Card);

	TWeakObjectPtr<UCombatTimerSubsystem> CombatTimer;

	UPROPERTY()
	FCombatReward LastReward;

	UPROPERTY()
	TArray<TObjectPtr<UBaseCard>> CardChoices;

	static bool bNewRunRequested;

	int32 SelectedIndex = INDEX_NONE;
	bool bTimerReported = false;
	float LastTimeRemaining = 0.f;
};
