//Play -> caja Cmd del editor (o tecla º) -> comando -> Enter. Filtrar el Output Log por "[Reward"
//
//Egnis.Reward.Preview <win|lose> <FichasVivas> [Segundos] -> calcula los huesos sin darlos
//Egnis.Reward.Cards -> sortea cartas sin ofrecerlas
//Egnis.Reward.Dump -> recompensa y cartas de este combate
//Egnis.Reward.Choose <N> -> elige la carta N (empieza en 0)
//Egnis.Reward.Skip -> no elige ninguna
//Egnis.Reward.Select <N> -> selecciona o deselecciona la carta N, como el clic en la pantalla
//Egnis.Reward.Continue -> como el boton Continuar: se queda la seleccionada y vuelve al mapa
//Terminar el combate: Egnis.Battle.End win / lose. Salir: Egnis.Battle.Return

#include "Cards/BaseCard.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "CoreAndSystems/BattleSceneManager.h"
#include "CoreAndSystems/GameManager.h"
#include "Progression/RewardManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogEgnisRewardCmd, Log, All);

namespace
{
	UBattleSceneManager* RewardDbg_GetSceneManager(UWorld* World)
	{
		const AGameManager* GameManager = World ? Cast<AGameManager>(World->GetAuthGameMode()) : nullptr;
		return GameManager ? GameManager->GetBattleSceneManager() : nullptr;
	}

	URewardManager* RewardDbg_GetSubsystem(UWorld* World)
	{
		const UBattleSceneManager* SceneManager = RewardDbg_GetSceneManager(World);
		URewardManager* Rewards = SceneManager ? SceneManager->GetRewardManager() : nullptr;
		if (!Rewards)
		{
			UE_LOG(LogEgnisRewardCmd, Warning, TEXT("[RewardDebug] El juego tiene que estar en Play en un nivel de combate."));
		}
		return Rewards;
	}

	void RewardDbg_LogCards(const TCHAR* Title, const TArray<UBaseCard*>& Cards)
	{
		UE_LOG(LogEgnisRewardCmd, Log, TEXT("[RewardDebug] %s: %d"), Title, Cards.Num());
		for (int32 Index = 0; Index < Cards.Num(); ++Index)
		{
			if (const UBaseCard* Card = Cards[Index])
			{
				const FString CultText = Card->GetCult().IsValid() ? Card->GetCult().ToString() : FString(TEXT("comun"));
				UE_LOG(LogEgnisRewardCmd, Log, TEXT("[RewardDebug]   %d = %s (%s)"), Index, *Card->GetName(), *CultText);
			}
		}
	}

	FAutoConsoleCommandWithWorldAndArgs CmdRewardDbgPreview(
		TEXT("Egnis.Reward.Preview"), TEXT("Calcula los huesos sin darlos. Uso: Egnis.Reward.Preview win 4 90"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const URewardManager* Rewards = RewardDbg_GetSubsystem(World);
			if (!Rewards) return;

			const bool bWin = Args.Num() > 0 && Args[0].Equals(TEXT("win"), ESearchCase::IgnoreCase);
			const bool bLose = Args.Num() > 0 && Args[0].Equals(TEXT("lose"), ESearchCase::IgnoreCase);
			if (Args.Num() < 2 || (!bWin && !bLose))
			{
				UE_LOG(LogEgnisRewardCmd, Warning, TEXT("[RewardDebug] Uso: Egnis.Reward.Preview <win|lose> <FichasVivas> [Segundos]"));
				return;
			}

			const bool bHasTime = Args.Num() >= 3;
			const float Seconds = bHasTime ? FCString::Atof(*Args[2]) : 0.f;
			const FCombatReward Reward = Rewards->CalculateReward(bWin, FCString::Atoi(*Args[1]), bHasTime, Seconds);
			UE_LOG(LogEgnisRewardCmd, Log, TEXT("[RewardDebug] (prueba, no se da) %s"), *Reward.Describe());
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdRewardDbgCards(
		TEXT("Egnis.Reward.Cards"), TEXT("Sortea cartas sin ofrecerlas (hace falta una run)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (const URewardManager* Rewards = RewardDbg_GetSubsystem(World))
			{
				RewardDbg_LogCards(TEXT("Cartas sorteadas (prueba)"), Rewards->DrawCards(TArray<FName>()));
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdRewardDbgDump(
		TEXT("Egnis.Reward.Dump"), TEXT("Muestra la recompensa y las cartas de este combate."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			const URewardManager* Rewards = RewardDbg_GetSubsystem(World);
			if (!Rewards) return;

			const FCombatReward Reward = Rewards->GetLastReward();
			if (!Reward.bIsValid)
			{
				UE_LOG(LogEgnisRewardCmd, Log, TEXT("[RewardDebug] Este combate todavia no ha dado recompensa."));
				return;
			}
			UE_LOG(LogEgnisRewardCmd, Log, TEXT("[RewardDebug] %s (en la mochila: %s)"),
				*Reward.Describe(), Reward.bGranted ? TEXT("si") : TEXT("no"));
			RewardDbg_LogCards(TEXT("Cartas por elegir"), Rewards->GetCardChoices());
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdRewardDbgChoose(
		TEXT("Egnis.Reward.Choose"), TEXT("Elige una carta. Uso: Egnis.Reward.Choose 0"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			URewardManager* Rewards = RewardDbg_GetSubsystem(World);
			if (!Rewards) return;
			if (Args.Num() < 1 || !Args[0].IsNumeric())
			{
				UE_LOG(LogEgnisRewardCmd, Warning, TEXT("[RewardDebug] Uso: Egnis.Reward.Choose <N> (empieza en 0)"));
				return;
			}
			Rewards->ChooseCard(FCString::Atoi(*Args[0]));
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdRewardDbgSelect(
		TEXT("Egnis.Reward.Select"), TEXT("Selecciona o deselecciona una carta, como el clic. Uso: Egnis.Reward.Select 0"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			URewardManager* Rewards = RewardDbg_GetSubsystem(World);
			if (!Rewards) return;
			if (Args.Num() < 1 || !Args[0].IsNumeric())
			{
				UE_LOG(LogEgnisRewardCmd, Warning, TEXT("[RewardDebug] Uso: Egnis.Reward.Select <N> (empieza en 0)"));
				return;
			}
			Rewards->ToggleCardSelection(FCString::Atoi(*Args[0]));
			UE_LOG(LogEgnisRewardCmd, Log, TEXT("[RewardDebug] Seleccionada: %d"), Rewards->GetSelectedIndex());
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdRewardDbgContinue(
		TEXT("Egnis.Reward.Continue"), TEXT("Como el boton Continuar: se queda la carta seleccionada y vuelve al mapa."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (UBattleSceneManager* SceneManager = RewardDbg_GetSceneManager(World))
			{
				SceneManager->ContinueFromRewards();
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdRewardDbgSkip(
		TEXT("Egnis.Reward.Skip"), TEXT("No elige ninguna carta."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (URewardManager* Rewards = RewardDbg_GetSubsystem(World))
			{
				Rewards->SkipCard();
			}
		}));
}
