#include "CoreAndSystems/BattleSceneManager.h"
#include "Cards/DeckManager.h"
#include "CoreAndSystems/BattleManager.h"
#include "Characters/Ally.h"
#include "CoreAndSystems/DeployManager.h"
#include "CoreAndSystems/GameManager.h"
#include "Kismet/GameplayStatics.h"
#include "CoreAndSystems/RunProgressionSubsystem.h"
#include "Engine/GameInstance.h"                 
#include "Progression/RunModifierSubsystem.h"
#include "Map/EventCombatSubsystem.h"
#include "CoreAndSystems/CombatEnvironmentSubsystem.h"
#include "Map/MapProgressionSubsystem.h"
#include "Progression/RewardManager.h"
#include "Progression/RewardScreenWidget.h"
#include "Blueprint/UserWidget.h"
#include "Progression/EgnisRewardSettings.h"
#include "AbilitySystemComponent.h"
#include "CoreAndSystems/HealthAttributeSet.h"

UBattleSceneManager::UBattleSceneManager()
{
	CurrentPhase = EScenePhase::Deployment;
}

void UBattleSceneManager::Initialize()
{
	// 1. Creamos el Gestor de Despliegue
	DeployManager = NewObject<UDeployManager>(this);
	check(DeployManager);

	// 2. Creamos el Gestor de Cartas
	DeckManager = NewObject<UDeckManager>(this);
	check(DeckManager);

	// 3. Creamos el Gestor de Batalla y le pasamos el mazo
	BattleManager = NewObject<UBattleManager>(this);
	check(BattleManager);
	BattleManager->SetDeckManager(DeckManager);
	BattleManager->SetEnemyTurnSettings(EnemyTurnSettings);

	RewardManager = NewObject<URewardManager>(this);
	RewardManager->Initialize();

	// Nos suscribimos al final del combate
	BattleManager->OnBattleEndedEvent.AddDynamic(this, &UBattleSceneManager::OnCombatEnded);

	// Empezamos la escena
	StartDeploymentPhase();
}

UWorld* UBattleSceneManager::GetWorld() const
{
	// Si es el objeto por defecto de la clase (CDO), no tiene mundo
	if (HasAllFlags(RF_ClassDefaultObject))
	{
		return nullptr;
	}

	// Devuelve el mundo del 'Outer' (que es el GameManager/GameMode que lo creó con NewObject)
	return GetOuter() ? GetOuter()->GetWorld() : nullptr;
}

void UBattleSceneManager::StartDeploymentPhase()
{
	CurrentPhase = EScenePhase::Deployment;
	UE_LOG(LogTemp, Log, TEXT("[BattleSceneManager]: --- FASE DE DESPLIEGUE ---"));
	DeployManager->Initialize(BaseAllyClass, MaxDeployedHeroes);
	
	if (UWorld* World = GetWorld())
	{
		if (UCombatEnvironmentSubsystem* Env = World->GetSubsystem<UCombatEnvironmentSubsystem>())
		{
			Env->BeginDeployment();
		}
	}
	
	ShowDeploymentUI();
}

bool UBattleSceneManager::CanStartCombat() const
{
	return CurrentPhase == EScenePhase::Deployment && DeployManager && DeployManager->HasDeployedHeroes();
}

void UBattleSceneManager::StartCombatPhase()
{
	if (CurrentPhase != EScenePhase::Deployment) return;

	if (!CanStartCombat())
	{
		UE_LOG(LogTemp, Warning, TEXT("[BattleSceneManager]: No se puede empezar el combate: no hay ningún héroe desplegado"));
		return;
	}

	HideDeploymentUI();

	//Si hay una run activa, el mazo sale de la mochila de la run (RunProgressionSubsystem)
	//Si no (como al abrir este mapa directamente para probar)se usa InitialDeck como antes
	TArray<UBaseCard*> DeckToUse;
	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	URunProgressionSubsystem* Run = GameInstance ? GameInstance->GetSubsystem<URunProgressionSubsystem>() : nullptr;

	if (Run && Run->IsRunActive() && Run->GetDeck().Num() == 0 && InitialDeck.Num() > 0)
	{
		for (UBaseCard* Card : InitialDeck)
		{
			if (Card)
			{
				Run->AddCardToDeck(Card);
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[BattleSceneManager]: La run no tenia mazo: empieza con InitialDeck (%d cartas)"), Run->GetDeck().Num());
	}

	if (Run && Run->IsRunActive() && Run->GetDeck().Num() > 0)
	{
		DeckToUse = Run->GetDeckCards();
		UE_LOG(LogTemp, Log, TEXT("[BattleSceneManager]: Mazo de la run (%d cartas)"), DeckToUse.Num());
	}
	else
	{
		if (InitialDeck.Num() == 0)
		{
			UE_LOG(LogTemp, Error, TEXT("[BattleSceneManager]: ¡InitialDeck está vacío! Asígnale cartas en el BP_BattleSceneManager"));
		}

		//Provisional de debug hasta que haya un sistema en run subsystems donde se guardan las cartas obtenidas
		//se mantiene como backup cuando no hay run activa
		DeckToUse = InitialDeck;
		UE_LOG(LogTemp, Log, TEXT("[BattleSceneManager]: Sin run activa: se usa InitialDeck (%d cartas)"), DeckToUse.Num());
	}

	DeckManager->SetDeck(DeckToUse);

	// Cartas de colores sin ningun personaje desplegado: pasan a Grey solo en este combate
	TArray<AActor*> AllyActors;
	UGameplayStatics::GetAllActorsOfClass(GetWorld(), AAlly::StaticClass(), AllyActors);
	TArray<ACharacterBase*> CharactersInPlay;
	for (AActor* Actor : AllyActors)
	{
		if (ACharacterBase* Character = Cast<ACharacterBase>(Actor))
		{
			CharactersInPlay.Add(Character);
		}
	}
	DeckManager->ConvertUnownedCardsToGrey(CharactersInPlay);
	DeckManager->InitializeDeck();
	
	ShowHUD();
	
	// Vida de la run: cada héroe empieza con la vida con la que acabó su último combate
	if (URunModifierSubsystem* Mods = GameInstance ? GameInstance->GetSubsystem<URunModifierSubsystem>() : nullptr)
	{
		for (const TPair<TWeakObjectPtr<AAlly>, FName>& Deployed : DeployManager->GetDeployedHeroes())
		{
			Mods->ApplyToAlly(Deployed.Key.Get(), Deployed.Value);
		}
	}
	if (URunProgressionSubsystem* RunHealth = GameInstance ? GameInstance->GetSubsystem<URunProgressionSubsystem>() : nullptr)
	{
		const UEgnisRewardSettings* HealthSettings = GetDefault<UEgnisRewardSettings>();
		if (RunHealth->IsRunActive() && HealthSettings->bPersistHealthBetweenCombats && DeployManager)
		{
			for (const TPair<TWeakObjectPtr<AAlly>, FName>& Deployed : DeployManager->GetDeployedHeroes())
			{
				AAlly* Ally = Deployed.Key.Get();
				UAbilitySystemComponent* HealthASC = Ally ? Ally->GetAbilitySystemComponent() : nullptr;
				if (!HealthASC) continue;

				float Fraction = RunHealth->GetHeroHealthFraction(Deployed.Value);
				if (Fraction <= 0.f)
				{
					Fraction = HealthSettings->FallenHeroHealthPercent; // cayó en el combate anterior
				}
				const float MaxHealth = Ally->GetMaxHealth();
				const float StartHealth = FMath::Clamp(FMath::RoundToFloat(MaxHealth * Fraction), 1.f, FMath::Max(1.f, MaxHealth));
				HealthASC->SetNumericAttributeBase(UHealthAttributeSet::GetHealthAttribute(), StartHealth);
				UE_LOG(LogTemp, Log, TEXT("[Vida] %s empieza con %.0f/%.0f"), *Deployed.Value.ToString(), StartHealth, MaxHealth);
			}
		}
	}

	CurrentPhase = EScenePhase::Combat;
	UE_LOG(LogTemp, Log, TEXT("[BattleSceneManager]: --- FASE DE COMBATE ---"));

	if (UWorld* World = GetWorld())
	{
		if (UCombatEnvironmentSubsystem* Env = World->GetSubsystem<UCombatEnvironmentSubsystem>())
		{
			Env->BeginCombat();
		}
	}
	
	if (BattleManager)
	{
		BattleManager->StartBattle(); 
	}
}

void UBattleSceneManager::OnCombatEnded(bool bPlayerWon)
{
	//para proteger: si el final del combate llega dos veces, la segunda se ignora
	//(evita heridas dobles o restar la fogata dos veces)
	if (CurrentPhase == EScenePhase::Rewards) return;

	CurrentPhase = EScenePhase::Rewards;
	UE_LOG(LogTemp, Log, TEXT("[BattleSceneManager]: --- FASE DE RECOMPENSAS ---"));

	//guarda en la mochila de la run lo que ha pasado en el combate (solo si hay run activa)
	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	URunProgressionSubsystem* Run = GameInstance ? GameInstance->GetSubsystem<URunProgressionSubsystem>() : nullptr;

	const UEgnisRewardSettings* Settings = GetDefault<UEgnisRewardSettings>();
	const bool bRunWasActive = Run && Run->IsRunActive();
	bLastCombatWon = bPlayerWon;

	//héroes desplegados y cuántos siguen vivos (para las heridas y las recompensas)
	int32 HeroesAlive = 0;
	TArray<FName> DeployedHeroIds;
	TArray<FName> HeroesToWound;
	if (DeployManager)
	{
		for (const TPair<TWeakObjectPtr<AAlly>, FName>& Deployed : DeployManager->GetDeployedHeroes())
		{
			DeployedHeroIds.Add(Deployed.Value);

			//Héroes muertos: si su personaje ya no existe o no le queda vida, recibe una herida
			const AAlly* Ally = Deployed.Key.Get();
			if (!Ally || Ally->GetCurrentHealth() <= 0.f)
			{
				UE_LOG(LogTemp, Log, TEXT("[BattleSceneManager]: %s ha caido en combate."), *Deployed.Value.ToString());
				HeroesToWound.Add(Deployed.Value);
			}
			else
			{
				++HeroesAlive;
			}
		}
	}

	if (bRunWasActive)
	{
		if (Settings->bPersistHealthBetweenCombats && DeployManager && (bPlayerWon || !Settings->bRestoreHealthOnDefeat))
		{
			for (const TPair<TWeakObjectPtr<AAlly>, FName>& Deployed : DeployManager->GetDeployedHeroes())
			{
				const AAlly* Ally = Deployed.Key.Get();
				const bool bFallen = !Ally || Ally->GetCurrentHealth() <= 0.f;
				const float MaxHealth = Ally ? Ally->GetMaxHealth() : 0.f;
				float Current = bFallen ? 0.f : Ally->GetCurrentHealth();
				if (!bFallen && bPlayerWon)
				{
					Current = FMath::Min(MaxHealth, Current + MaxHealth * Settings->HealOnVictoryPercent);
				}
				Run->SaveHeroHealth(Deployed.Value, Current, MaxHealth);
			}
		}
		//opción de diseño: al perder, heridas a héroes desplegados al azar
		if (!bPlayerWon && Settings->DefeatWoundRule == EDefeatWoundRule::RandomHeroes)
		{
			HeroesToWound = DeployedHeroIds;
			for (int32 Index = HeroesToWound.Num() - 1; Index > 0; --Index)
			{
				HeroesToWound.Swap(Index, FMath::RandRange(0, Index));
			}
			const int32 NumWounds = FMath::RandRange(Settings->RandomWoundsMin,
				FMath::Max(Settings->RandomWoundsMin, Settings->RandomWoundsMax));
			HeroesToWound.SetNum(FMath::Clamp(NumWounds, 0, HeroesToWound.Num()));
		}

		for (const FName& HeroId : HeroesToWound)
		{
			Run->AddRandomWound(HeroId);
		}

		//combate perdido: la fogata pierde llamas (si llega a 0, la run termina sola)
		if (!bPlayerWon)
		{
			for (int32 Index = 0; Index < Settings->FlamesLostOnDefeat; ++Index)
			{
				if (Run->LoseCampfire()) break;
			}
		}
	}
	
	if (URunModifierSubsystem* Mods = GameInstance ? GameInstance->GetSubsystem<URunModifierSubsystem>() : nullptr)
	{
		Mods->ConsumeCombat();
	}
	
	if (UWorld* World = GetWorld())
	{
		if (UCombatEnvironmentSubsystem* Env = World->GetSubsystem<UCombatEnvironmentSubsystem>())
		{
			Env->EndCombat();
		}
	}
	
	if (UEventCombatSubsystem* EventCombat = GameInstance ? GameInstance->GetSubsystem<UEventCombatSubsystem>() : nullptr)
	{
		EventCombat->OnCombatFinished(this, bPlayerWon);
	}

	//después de las acciones del evento, porque también pueden apagar la llama
	bRunOver = bRunWasActive && !Run->IsRunActive();

	//huesos y cartas. Antes de ShowRewardsUI para que la pantalla ya tenga los datos
	if (RewardManager)
	{
		RewardManager->GrantCombatReward(bPlayerWon, HeroesAlive, DeployedHeroIds);
	}

	HideHUD();
	if (!(bPlayerWon || bRewardScreenOnDefeat) || !ShowRewardScreen())
	{
		ShowRewardsUI(bPlayerWon);
	}
}

bool UBattleSceneManager::CanReturnToMap() const
{
	if (CurrentPhase != EScenePhase::Rewards || bLeavingCombat) return false;

	const UWorld* World = GetWorld();

	//falta elegir carta
	if (RewardManager && RewardManager->IsBlockingExit()) return false;

	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	const UMapProgressionSubsystem* MapSub = GI ? GI->GetSubsystem<UMapProgressionSubsystem>() : nullptr;

	//si la run ha terminado, basta con tener un nivel al que ir
	if (bRunOver)
	{
		return !GetDefault<UEgnisRewardSettings>()->LevelAfterRunEnds.IsNull()
			|| (MapSub && !MapSub->GetReturnMap().IsNull());
	}

	return MapSub && !MapSub->GetReturnMap().IsNull() && !MapSub->GetCurrentNode().IsNone();
}

bool UBattleSceneManager::ReturnToMap()
{
	if (CurrentPhase != EScenePhase::Rewards)
	{
		UE_LOG(LogTemp, Warning, TEXT("[BattleSceneManager]: ReturnToMap solo se puede usar cuando el combate ha terminado."));
		return false;
	}

	if (bLeavingCombat) return false;

	// Con la pantalla de recompensas abierta, el botón de salir (Continue) se queda la carta seleccionada, o ninguna
	if (RewardScreen && RewardManager)
	{
		RewardManager->ConfirmSelection();
	}

	UWorld* World = GetWorld();

	//falta elegir carta
	if (RewardManager && RewardManager->IsBlockingExit())
	{
		UE_LOG(LogTemp, Warning, TEXT("[BattleSceneManager]: antes de salir hay que decidir la carta."));
		return false;
	}

	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	UMapProgressionSubsystem* MapSub = GI ? GI->GetSubsystem<UMapProgressionSubsystem>() : nullptr;
	const UEgnisRewardSettings* Settings = GetDefault<UEgnisRewardSettings>();

	//run terminada: se reinicia el mapa y se abre el nivel de fin de run (o el mapa, si no hay ninguno puesto)
	if (bRunOver)
	{
		TSoftObjectPtr<UWorld> NextLevel = Settings->LevelAfterRunEnds;
		if (NextLevel.IsNull() && MapSub)
		{
			NextLevel = MapSub->GetReturnMap();
		}
		if (NextLevel.IsNull())
		{
			UE_LOG(LogTemp, Warning, TEXT("[BattleSceneManager]: la run ha terminado, pero no hay ningun nivel al que ir."));
			return false;
		}

		if (MapSub) MapSub->ResetProgress();
		bLeavingCombat = true;
		UE_LOG(LogTemp, Log, TEXT("[BattleSceneManager]: run terminada, se abre %s."), *NextLevel.ToString());
		UGameplayStatics::OpenLevelBySoftObjectPtr(this, NextLevel);
		return true;
	}

	if (!MapSub || MapSub->GetReturnMap().IsNull())
	{
		UE_LOG(LogTemp, Warning, TEXT("[BattleSceneManager]: no se sabe a que mapa volver (el combate no se abrio desde el mapa)."));
		return false;
	}

	//al ganar se completa el nodo. Al perder, lo que digan las opciones
	FMapNodeData NodeData;
	MapSub->GetNodeData(MapSub->GetCurrentNode(), NodeData);
	const bool bIsEvent = NodeData.NodeType == EMapNodeType::Event || NodeData.NodeType == EMapNodeType::Quest;
	const bool bCompleteNode = bLastCombatWon
		|| Settings->DefeatNodeRule == EDefeatNodeRule::CompleteNode
		|| (bIsEvent && !Settings->bApplyNodeRuleToEvents);

	const bool bNodeUpdated = bCompleteNode
		? MapSub->CompleteCurrentNode()
		: MapSub->FailCurrentNode(Settings->DefeatNodeRule == EDefeatNodeRule::ChooseAnyNode);

	if (!bNodeUpdated)
	{
		UE_LOG(LogTemp, Warning, TEXT("[BattleSceneManager]: no hay ningun nodo en curso."));
		return false;
	}

	bLeavingCombat = true;
	UE_LOG(LogTemp, Log, TEXT("[BattleSceneManager]: volviendo al mapa (nodo %s)."),
		bCompleteNode ? TEXT("superado") : TEXT("NO superado"));
	UGameplayStatics::OpenLevelBySoftObjectPtr(this, MapSub->GetReturnMap());
	return true;
}

bool UBattleSceneManager::ContinueFromRewards()
{
	if (CurrentPhase != EScenePhase::Rewards || bLeavingCombat)
	{
		return false;
	}

	if (RewardManager)
	{
		RewardManager->ConfirmSelection();
	}
	return ReturnToMap();
}

bool UBattleSceneManager::ShowRewardScreen()
{
	if (RewardScreen)
	{
		return true;
	}
	if (!RewardScreenClass)
	{
		return false;
	}

	APlayerController* PlayerController = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	RewardScreen = PlayerController ? CreateWidget<URewardScreenWidget>(PlayerController, RewardScreenClass) : nullptr;
	if (!RewardScreen)
	{
		return false;
	}

	RewardScreen->Setup(this);
	RewardScreen->AddToViewport(RewardScreenZOrder);
	return true;
}
