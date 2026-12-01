#include "Cards/BaseCard.h"
#include "CoreAndSystems/Board.h"
#include "CoreAndSystems/BattleSceneManager.h"
#include "CoreAndSystems/DeployManager.h"
#include "CoreAndSystems/GameManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Progression/EgnisRewardSettings.h"
#include "Progression/RewardManager.h"
#include "Progression/RewardScreenWidget.h"
#include "Progression/StartingLoadoutDataAsset.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"

FAutoConsoleCommandWithWorldAndArgs CmdTempDeployTest(
	TEXT("Egnis.TempDeployTest"),
	TEXT("temp"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* InWorld)
	{
		TWeakObjectPtr<UWorld> Weak = InWorld;
		FTimerHandle H;
		InWorld->GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([Weak]()
		{
			UWorld* World = Weak.Get();
			const AGameManager* GameManager = World ? Cast<AGameManager>(World->GetAuthGameMode()) : nullptr;
			UBattleSceneManager* Scene = GameManager ? GameManager->GetBattleSceneManager() : nullptr;
			UDeployManager* Deploy = Scene ? Scene->GetDeployManager() : nullptr;
			ABoard* Board = nullptr;
			for (TActorIterator<ABoard> It(World); It; ++It) { Board = *It; break; }
			const UStartingLoadoutDataAsset* Loadout = GetDefault<UEgnisRewardSettings>()->StartingLoadout.LoadSynchronous();
			if (!Deploy || !Board || !Loadout) { return; }
			TArray<FTileCoord> Tiles;
			Deploy->GetDeployableTiles(Tiles);
			int32 TileIndex = 0;
			for (UHeroDataAsset* Hero : Loadout->StartingHeroes)
			{
				Deploy->SelectedHero = Hero;
				while (TileIndex < Tiles.Num() && !Deploy->TryDeployHeroAtTile(Board, Tiles[TileIndex])) { TileIndex += 3; }
				TileIndex += 3;
			}
			Scene->StartCombatPhase();
			FTimerHandle H2;
			World->GetTimerManager().SetTimer(H2, FTimerDelegate::CreateLambda([Weak]()
			{
				if (!Weak.IsValid() || !GEngine) return;
				GEngine->Exec(Weak.Get(), TEXT("Egnis.Battle.End win"));
				FTimerHandle H3;
				Weak->GetTimerManager().SetTimer(H3, FTimerDelegate::CreateLambda([Weak]()
				{
					UWorld* W = Weak.Get();
					if (!W) return;
					const AGameManager* GM = Cast<AGameManager>(W->GetAuthGameMode());
					URewardManager* Rewards = GM && GM->GetBattleSceneManager() ? GM->GetBattleSceneManager()->GetRewardManager() : nullptr;
					TArray<UBaseCard*> Choices = Rewards ? Rewards->GetCardChoices() : TArray<UBaseCard*>();
					for (TObjectIterator<URewardScreenWidget> It; It; ++It)
					{
						if (It->GetWorld() == W && !It->IsTemplate() && Choices.Num() > 0)
						{
							UE_LOG(LogTemp, Log, TEXT("[TempInspect] inspecciono %s"), *GetNameSafe(Choices[0]));
							It->InspectCard(Choices[0]);
							break;
						}
					}
				}), 3.f, false);
			}), 3.f, false);
		}), 8.f, false);
	}));
