#pragma once

#include "CoreMinimal.h"
#include "Characters/HeroDataAsset.h"
#include "Characters/EnemyTurnDirector.h"
#include "BattleSceneManager.generated.h"

class UDeployManager;
class UBattleManager;
class UDeckManager;
class UBaseCard;
class URewardManager;
class URewardScreenWidget;

UENUM(BlueprintType)
enum class EScenePhase : uint8
{
	Deployment UMETA(DisplayName = "Fase de Despliegue"),
	Combat     UMETA(DisplayName = "Fase de Combate"),
	Rewards    UMETA(DisplayName = "Fase de Recompensas")
};

UCLASS(Blueprintable, BlueprintType)
class EGNISDEF_API UBattleSceneManager : public UObject
{
	GENERATED_BODY()
	
public:	
	UBattleSceneManager();

	virtual UWorld* GetWorld() const override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Scene Manager")
	TArray<UBaseCard*> InitialDeck;

	UPROPERTY(BlueprintReadOnly, Category = "Scene Manager")
	EScenePhase CurrentPhase;

	UFUNCTION(BlueprintPure, Category = "Managers")
	UBattleManager* GetBattleManager() const { return BattleManager; }

	UFUNCTION(BlueprintPure, Category = "Managers")
	UDeckManager* GetDeckManager() const { return DeckManager; }

	UFUNCTION(BlueprintPure, Category = "Managers")
	UDeployManager* GetDeployManager() const { return DeployManager; }

	UFUNCTION(BlueprintPure, Category = "Managers")
	URewardManager* GetRewardManager() const { return RewardManager; }

	void Initialize();

	// --- FLUJO DEL JUEGO ---
    
	UFUNCTION(BlueprintCallable, Category = "Scene Director|Flow")
	void StartDeploymentPhase();

	UFUNCTION(BlueprintCallable, Category = "Scene Director|Flow")
	void StartCombatPhase();

	//Condiciones para empezar el combate (de momento: estar en despliegue con al menos un héroe en el tablero)
	//La UI la usa para activar/desactivar el botón de Start Combat
	UFUNCTION(BlueprintPure, Category = "Scene Director|Flow")
	bool CanStartCombat() const;
	
	// Vuelve al mapa cuando el combate ha terminado: completa el nodo en curso y abre el mapa desde el que se entró.
	// El boton "Volver al mapa" del Blueprint llama a esto
	UFUNCTION(BlueprintCallable, Category = "Scene Director|Flow")
	bool ReturnToMap();

	// True si el combate ha terminado y se sabe a que mapa volver (para activar el boton)
	UFUNCTION(BlueprintPure, Category = "Scene Director|Flow")
	bool CanReturnToMap() const;

	//True si este combate ha terminado la run (para enseñar la pantalla de fin de run)
	UFUNCTION(BlueprintPure, Category = "Scene Director|Flow")
	bool IsRunOver() const { return bRunOver; }

	// Botón Continuar de la pantalla de recompensas: se queda la carta seleccionada (o ninguna) y vuelve al mapa
	UFUNCTION(BlueprintCallable, Category = "Scene Director|Flow")
	bool ContinueFromRewards();

	UFUNCTION()
	void OnCombatEnded(bool bPlayerWon);

	// --- EVENTOS DE INTERFAZ ---
    
	UFUNCTION(BlueprintImplementableEvent, Category = "Scene Director|UI")
	void ShowDeploymentUI();

	UFUNCTION(BlueprintImplementableEvent, Category = "Scene Director|UI")
	void HideDeploymentUI();

	UFUNCTION(BlueprintImplementableEvent, Category = "Scene Director|UI")
	void ShowHUD();

	UFUNCTION(BlueprintImplementableEvent, Category = "Scene Director|UI")
	void HideHUD();

	UFUNCTION(BlueprintImplementableEvent, Category = "Scene Director|UI")
	void ShowRewardsUI(bool bPlayerWon);

protected:
	// Esta es la variable que configuras en tu Blueprint del BattleSceneManager en el Editor:
	UPROPERTY(EditDefaultsOnly, Category = "Deployment")
	TSubclassOf<AAlly> BaseAllyClass;

	UPROPERTY(EditDefaultsOnly, Category = "Enemy Turn")
	FEnemyTurnSettings EnemyTurnSettings;
	

	//Máximo de héroes que se pueden tener a la vez en el tablero durante el despliegue
	UPROPERTY(EditDefaultsOnly, Category = "Deployment", meta = (ClampMin = "1"))
	int32 MaxDeployedHeroes = 4;

	UPROPERTY(BlueprintReadOnly, Category = "Scene Manager")
	UDeployManager* DeployManager;

	UPROPERTY(BlueprintReadOnly, Category = "Scene Manager")
	UBattleManager* BattleManager;

	UPROPERTY(BlueprintReadOnly, Category = "Scene Manager")
	UDeckManager* DeckManager;

	UPROPERTY(BlueprintReadOnly, Category = "Scene Manager")
	TObjectPtr<URewardManager> RewardManager;

	// Pantalla de recompensas que se abre sola al ganar el combate. Si se abre, el evento ShowRewardsUI no se llama.
	// Vacío = se llama a ShowRewardsUI como antes
	UPROPERTY(EditDefaultsOnly, Category = "Rewards")
	TSubclassOf<URewardScreenWidget> RewardScreenClass;

	// Si está activado, la pantalla de recompensas también sale al perder. Si no, al perder se llama a ShowRewardsUI
	// (el menú de muerte)
	UPROPERTY(EditDefaultsOnly, Category = "Rewards")
	bool bRewardScreenOnDefeat = false;

	UPROPERTY(EditDefaultsOnly, Category = "Rewards")
	int32 RewardScreenZOrder = 50;

	UPROPERTY(BlueprintReadOnly, Category = "Rewards")
	TObjectPtr<URewardScreenWidget> RewardScreen;

	bool ShowRewardScreen();

private:
	bool bLastCombatWon = false;
	bool bRunOver = false;

	//evita salir dos veces con un doble clic
	bool bLeavingCombat = false;
};
