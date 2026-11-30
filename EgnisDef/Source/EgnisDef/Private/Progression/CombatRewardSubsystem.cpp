#include "Progression/CombatRewardSubsystem.h"

#include "AssetRegistry/IAssetRegistry.h"
#include "Cards/BaseCard.h"
#include "Characters/HeroClassData.h"
#include "Characters/HeroDataAsset.h"
#include "CoreAndSystems/CombatTimerSubsystem.h"
#include "CoreAndSystems/RunProgressionSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameplayTagContainer.h"
#include "Map/MapProgressionSubsystem.h"
#include "Progression/EgnisRewardSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogEgnisReward, Log, All);

FString FCombatReward::Describe() const
{
	const FString TimeText = bHasTime ? FString::Printf(TEXT("%.0f s"), TimeRemaining) : FString(TEXT("sin temporizador"));
	return FString::Printf(TEXT("%s: base %d + fichas (%d vivas) %d + tiempo (%s) %d = %d huesos%s"),
		bVictory ? TEXT("VICTORIA") : TEXT("DERROTA"),
		BaseBones, HeroesAlive, HeroesBones, *TimeText, TimeBones, TotalBones,
		bLimited ? TEXT(" (recortado por el tope)") : TEXT(""));
}

bool UCombatRewardSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UCombatRewardSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	UGameInstance* GameInstance = InWorld.GetGameInstance();
	CombatTimer = GameInstance ? GameInstance->GetSubsystem<UCombatTimerSubsystem>() : nullptr;
	if (UCombatTimerSubsystem* Timer = CombatTimer.Get())
	{
		Timer->OnTimeRemainingChanged.AddUniqueDynamic(this, &UCombatRewardSubsystem::HandleTimeRemaining);
	}
}

void UCombatRewardSubsystem::Deinitialize()
{
	//El temporizador sobrevive al cambio de nivel: hay que dejar de escucharlo
	if (UCombatTimerSubsystem* Timer = CombatTimer.Get())
	{
		Timer->OnTimeRemainingChanged.RemoveDynamic(this, &UCombatRewardSubsystem::HandleTimeRemaining);
	}
	Super::Deinitialize();
}

void UCombatRewardSubsystem::HandleTimeRemaining(float TimeRemaining, float TotalTime)
{
	bTimerReported = true;
	LastTimeRemaining = FMath::Max(0.f, TimeRemaining);
}

URunProgressionSubsystem* UCombatRewardSubsystem::GetRun() const
{
	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<URunProgressionSubsystem>() : nullptr;
}

//Huesos

FCombatReward UCombatRewardSubsystem::CalculateReward(bool bVictory, int32 HeroesAlive, bool bHasTime, float TimeRemaining) const
{
	const UEgnisRewardSettings* Settings = GetDefault<UEgnisRewardSettings>();

	FCombatReward Reward;
	Reward.bIsValid = true;
	Reward.bVictory = bVictory;
	Reward.HeroesAlive = HeroesAlive;
	Reward.bHasTime = bHasTime;
	Reward.TimeRemaining = TimeRemaining;

	const int32 MinBones = bVictory ? Settings->VictoryBonesMin : Settings->DefeatBonesMin;
	const int32 MaxBones = bVictory ? Settings->VictoryBonesMax : Settings->DefeatBonesMax;
	Reward.BaseBones = FMath::RandRange(MinBones, FMath::Max(MinBones, MaxBones));

	if (bVictory || Settings->bExtrasOnDefeat)
	{
		if (HeroesAlive >= Settings->HeroesForHighBonus)
		{
			Reward.HeroesBones = Settings->HeroesHighBonus;
		}
		else if (HeroesAlive >= Settings->HeroesForLowBonus)
		{
			Reward.HeroesBones = Settings->HeroesLowBonus;
		}

		if (bHasTime && TimeRemaining > Settings->SecondsForHighBonus)
		{
			Reward.TimeBones = Settings->TimeHighBonus;
		}
		else if (bHasTime && TimeRemaining > Settings->SecondsForLowBonus)
		{
			Reward.TimeBones = Settings->TimeLowBonus;
		}
	}

	Reward.TotalBones = Reward.BaseBones + Reward.HeroesBones + Reward.TimeBones;

	const int32 Limit = bVictory ? Settings->VictoryTotalLimit : Settings->DefeatTotalLimit;
	if (Limit > 0 && Reward.TotalBones > Limit)
	{
		Reward.TotalBones = Limit;
		Reward.bLimited = true;
	}
	return Reward;
}

void UCombatRewardSubsystem::GrantCombatReward(bool bVictory, int32 HeroesAlive, const TArray<FName>& DeployedHeroIds)
{
	if (LastReward.bIsValid)
	{
		UE_LOG(LogEgnisReward, Warning, TEXT("[Reward] Este combate ya ha dado su recompensa: se ignora."));
		return;
	}

	LastReward = CalculateReward(bVictory, HeroesAlive, bTimerReported, LastTimeRemaining);
	UE_LOG(LogEgnisReward, Log, TEXT("[Reward] %s."), *LastReward.Describe());

	URunProgressionSubsystem* Run = GetRun();
	if (!Run || !Run->IsRunActive())
	{
		UE_LOG(LogEgnisReward, Log, TEXT("[Reward] No hay run activa: no se guardan huesos ni se ofrecen cartas."));
		return;
	}

	if (bVictory || GetDefault<UEgnisRewardSettings>()->bCardsOnDefeat)
	{
		TArray<FString> Names;
		for (UBaseCard* Card : DrawCards(DeployedHeroIds))
		{
			Names.Add(FString::Printf(TEXT("%d=%s"), CardChoices.Num(), *Card->GetName()));
			CardChoices.Add(Card);
		}
		UE_LOG(LogEgnisReward, Log, TEXT("[Reward] Cartas a elegir (%d): %s"), CardChoices.Num(), *FString::Join(Names, TEXT(", ")));
	}

	//Lo ultimo: AddBones avisa a la UI y asi ya lo encuentra todo preparado
	LastReward.bGranted = true;
	Run->AddBones(LastReward.TotalBones);
}

//Cartas

TArray<UBaseCard*> UCombatRewardSubsystem::DrawCards(const TArray<FName>& DeployedHeroIds) const
{
	TArray<UBaseCard*> Choices;
	const UEgnisRewardSettings* Settings = GetDefault<UEgnisRewardSettings>();
	const URunProgressionSubsystem* Run = GetRun();
	if (!Run || Settings->NumCardChoices <= 0) return Choices;

	//Zona del nodo actual (si el combate no viene del mapa, no se mira la zona)
	FMapNodeData NodeData;
	const UGameInstance* GameInstance = GetWorld()->GetGameInstance();
	const UMapProgressionSubsystem* Map = GameInstance ? GameInstance->GetSubsystem<UMapProgressionSubsystem>() : nullptr;
	const bool bHasZone = Map && Map->GetNodeData(Map->GetCurrentNode(), NodeData);

	TArray<FString> Folders;
	for (const TPair<EMapSection, FString>& Pair : Settings->CardFolders)
	{
		if (Settings->bOnlyReachedZones && bHasZone
			&& static_cast<uint8>(Pair.Key) > static_cast<uint8>(NodeData.Section))
		{
			continue;
		}
		FString Folder = Pair.Value;
		Folder.RemoveFromEnd(TEXT("/"));
		if (!Folder.IsEmpty()) Folders.Add(Folder);
	}

	//Cultos permitidos (las cartas sin culto son comunes y salen siempre)
	FGameplayTagContainer Cults;
	if (Settings->CardPool != ERewardCardPool::AllCults)
	{
		for (const FHeroRuntimeData& Hero : Run->GetUnlockedHeroes())
		{
			if (Settings->CardPool == ERewardCardPool::DeployedHeroes && !DeployedHeroIds.Contains(Hero.HeroId)) continue;
			if (!Hero.HeroDataAsset) continue;

			if (const FHeroClassData* Stats = Hero.HeroDataAsset->HeroStatsRow.GetRow<FHeroClassData>(TEXT("UCombatRewardSubsystem::DrawCards")))
			{
				Cults.AppendTags(Stats->AllowedCults);
			}
		}
	}

	const TArray<UBaseCard*> OwnedCards = Run->GetDeckCards();
	TArray<FAssetData> Assets;
	IAssetRegistry::GetChecked().GetAssetsByClass(UBaseCard::StaticClass()->GetClassPathName(), Assets, true);

	TArray<UBaseCard*> Candidates;
	for (const FAssetData& Data : Assets)
	{
		const FString CardFolder = Data.PackagePath.ToString();
		const bool bInFolder = Folders.ContainsByPredicate([&CardFolder](const FString& Folder)
		{
			return CardFolder == Folder || CardFolder.StartsWith(Folder + TEXT("/"));
		});
		if (!bInFolder) continue;

		UBaseCard* Card = Cast<UBaseCard>(Data.GetAsset());
		if (!Card) continue;

		const FSoftObjectPath CardPath(Card);
		const bool bExcluded = Settings->ExcludedCards.ContainsByPredicate([&CardPath](const TSoftObjectPtr<UBaseCard>& Excluded)
		{
			return Excluded.ToSoftObjectPath() == CardPath;
		});
		if (bExcluded) continue;

		if (Settings->CardPool != ERewardCardPool::AllCults && Card->GetCult().IsValid() && !Cults.HasTag(Card->GetCult())) continue;
		if (Settings->DuplicateRule == ERewardDuplicateRule::ExcludeOwned && OwnedCards.Contains(Card)) continue;

		Candidates.Add(Card);
	}

	//Sorteo sin repetir
	while (Choices.Num() < Settings->NumCardChoices && Candidates.Num() > 0)
	{
		const int32 Index = FMath::RandRange(0, Candidates.Num() - 1);
		Choices.Add(Candidates[Index]);
		Candidates.RemoveAtSwap(Index);
	}

	if (Choices.Num() < Settings->NumCardChoices)
	{
		UE_LOG(LogEgnisReward, Warning, TEXT("[Reward] Solo hay %d de %d cartas para ofrecer. Revisar carpetas y filtros."),
			Choices.Num(), Settings->NumCardChoices);
	}
	return Choices;
}

TArray<UBaseCard*> UCombatRewardSubsystem::GetCardChoices() const
{
	TArray<UBaseCard*> Result;
	for (const TObjectPtr<UBaseCard>& Card : CardChoices)
	{
		Result.Add(Card.Get());
	}
	return Result;
}

bool UCombatRewardSubsystem::CanSkipCard() const
{
	return IsCardChoicePending() && GetDefault<UEgnisRewardSettings>()->bCanSkipCard;
}

bool UCombatRewardSubsystem::IsBlockingExit() const
{
	return IsCardChoicePending() && GetDefault<UEgnisRewardSettings>()->bRequireCardDecision;
}

bool UCombatRewardSubsystem::WillUpgradeOwnedCard(UBaseCard* Card) const
{
	const URunProgressionSubsystem* Run = GetRun();
	return Run && Card
		&& GetDefault<UEgnisRewardSettings>()->DuplicateRule == ERewardDuplicateRule::UpgradeOwned
		&& Run->GetDeckCards().Contains(Card);
}

bool UCombatRewardSubsystem::ChooseCard(int32 Index)
{
	URunProgressionSubsystem* Run = GetRun();
	if (!Run || !Run->IsRunActive() || !CardChoices.IsValidIndex(Index))
	{
		UE_LOG(LogEgnisReward, Warning, TEXT("[Reward] No se puede elegir la carta %d (hay %d para elegir)."), Index, CardChoices.Num());
		return false;
	}

	UBaseCard* Card = CardChoices[Index];
	const bool bUpgrade = WillUpgradeOwnedCard(Card);

	//Se vacia antes de darla: asi no se puede cobrar dos veces
	CardChoices.Empty();

	if (bUpgrade)
	{
		const int32 DeckIndex = Run->GetDeck().IndexOfByPredicate([Card](const FDeckEntry& Entry) { return Entry.Card == Card; });
		Run->UpgradeCard(DeckIndex);
	}
	else
	{
		Run->AddCardToDeck(Card);
	}

	UE_LOG(LogEgnisReward, Log, TEXT("[Reward] Carta elegida: %s (%s)."), *Card->GetName(), bUpgrade ? TEXT("mejorada") : TEXT("anadida"));
	OnCardResolved.Broadcast(Card);
	return true;
}

bool UCombatRewardSubsystem::SkipCard()
{
	if (!CanSkipCard())
	{
		UE_LOG(LogEgnisReward, Warning, TEXT("[Reward] No se puede saltar la carta."));
		return false;
	}

	CardChoices.Empty();
	UE_LOG(LogEgnisReward, Log, TEXT("[Reward] No se elige ninguna carta."));
	OnCardResolved.Broadcast(nullptr);
	return true;
}
