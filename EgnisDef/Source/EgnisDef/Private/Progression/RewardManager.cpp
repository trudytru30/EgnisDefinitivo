#include "Progression/RewardManager.h"

#include "AssetRegistry/IAssetRegistry.h"
#include "Cards/BaseCard.h"
#include "Cards/EgnisCardSettings.h"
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

UWorld* URewardManager::GetWorld() const
{
	if (HasAnyFlags(RF_ClassDefaultObject))
	{
		return nullptr;
	}
	return GetOuter() ? GetOuter()->GetWorld() : nullptr;
}

void URewardManager::StartRunIfNone(UGameInstance* GameInstance)
{
	const UEgnisRewardSettings* Settings = GetDefault<UEgnisRewardSettings>();
	URunProgressionSubsystem* Run = GameInstance ? GameInstance->GetSubsystem<URunProgressionSubsystem>() : nullptr;
	if (!Settings->bStartRunOnMap || !Run || Run->IsRunActive())
	{
		return;
	}

	TArray<UHeroDataAsset*> Heroes;
	for (const TSoftObjectPtr<UHeroDataAsset>& Hero : Settings->StartingHeroes)
	{
		if (UHeroDataAsset* Loaded = Hero.LoadSynchronous())
		{
			Heroes.Add(Loaded);
		}
	}
	if (Heroes.Num() == 0)
	{
		UE_LOG(LogEgnisReward, Warning, TEXT("[Reward] Start Run On Map esta activado pero Starting Heroes esta vacio: no se empieza la run."));
		return;
	}

	// El mazo se llena en el primer combate con el Initial Deck del BP_BattleSceneManager
	Run->StartNewRun(Heroes, TArray<UBaseCard*>());
	UE_LOG(LogEgnisReward, Log, TEXT("[Reward] No habia run: empieza una con %d heroes."), Heroes.Num());
}

void URewardManager::Initialize()
{
	const UWorld* World = GetWorld();
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	CombatTimer = GameInstance ? GameInstance->GetSubsystem<UCombatTimerSubsystem>() : nullptr;
	if (UCombatTimerSubsystem* Timer = CombatTimer.Get())
	{
		Timer->OnTimeRemainingChanged.AddUniqueDynamic(this, &URewardManager::HandleTimeRemaining);
	}
}

void URewardManager::BeginDestroy()
{
	// El temporizador es de la GameInstance y sobrevive al cambio de nivel: hay que dejar de escucharlo
	if (UCombatTimerSubsystem* Timer = CombatTimer.Get())
	{
		Timer->OnTimeRemainingChanged.RemoveDynamic(this, &URewardManager::HandleTimeRemaining);
	}
	CombatTimer.Reset();
	Super::BeginDestroy();
}

void URewardManager::HandleTimeRemaining(float TimeRemaining, float TotalTime)
{
	bTimerReported = true;
	LastTimeRemaining = FMath::Max(0.f, TimeRemaining);
}

URunProgressionSubsystem* URewardManager::GetRun() const
{
	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<URunProgressionSubsystem>() : nullptr;
}

// Huesos

FCombatReward URewardManager::CalculateReward(bool bVictory, int32 HeroesAlive, bool bHasTime, float TimeRemaining) const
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

void URewardManager::GrantCombatReward(bool bVictory, int32 HeroesAlive, const TArray<FName>& DeployedHeroIds)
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

	// Lo último: AddBones avisa a la UI y así ya lo encuentra todo preparado
	LastReward.bGranted = true;
	Run->AddBones(LastReward.TotalBones);
}

// Cartas

TArray<UBaseCard*> URewardManager::DrawCards(const TArray<FName>& DeployedHeroIds) const
{
	TArray<UBaseCard*> Choices;
	const UEgnisRewardSettings* Settings = GetDefault<UEgnisRewardSettings>();
	const URunProgressionSubsystem* Run = GetRun();
	const bool bOnePerColor = Settings->bOneCardPerColor;
	if (!Run || (!bOnePerColor && Settings->NumCardChoices <= 0)) return Choices;

	// Zona del nodo actual (si el combate no viene del mapa, no se mira la zona)
	FMapNodeData NodeData;
	const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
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

	// Cultos permitidos (las cartas sin culto son comunes y salen siempre). Con una carta de cada color no se filtra
	const bool bFilterCults = !bOnePerColor && Settings->CardPool != ERewardCardPool::AllCults;
	FGameplayTagContainer Cults;
	if (bFilterCults)
	{
		for (const FHeroRuntimeData& Hero : Run->GetUnlockedHeroes())
		{
			if (Settings->CardPool == ERewardCardPool::DeployedHeroes && !DeployedHeroIds.Contains(Hero.HeroId)) continue;
			if (!Hero.HeroDataAsset) continue;

			if (const FHeroClassData* Stats = Hero.HeroDataAsset->HeroStatsRow.GetRow<FHeroClassData>(TEXT("URewardManager::DrawCards")))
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

		if (bFilterCults && Card->GetCult().IsValid() && !Cults.HasTag(Card->GetCult())) continue;
		if (Settings->DuplicateRule == ERewardDuplicateRule::ExcludeOwned && OwnedCards.Contains(Card)) continue;

		Candidates.Add(Card);
	}

	if (bOnePerColor)
	{
		// Un color por culto de Project Settings > Egnis > Cartas (Cult Colors) y uno más para las comunes (sin culto)
		TArray<FGameplayTag> Colors;
		GetDefault<UEgnisCardSettings>()->CultColors.GenerateKeyArray(Colors);
		Colors.Add(FGameplayTag());

		TArray<FString> MissingColors;
		for (const FGameplayTag& Color : Colors)
		{
			TArray<UBaseCard*> OfColor = Candidates.FilterByPredicate([&Color](const UBaseCard* Card)
			{
				return Color.IsValid() ? Card->GetCult() == Color : !Card->GetCult().IsValid();
			});
			if (OfColor.Num() == 0)
			{
				MissingColors.Add(Color.IsValid() ? Color.ToString() : FString(TEXT("comun")));
				continue;
			}
			Choices.Add(OfColor[FMath::RandRange(0, OfColor.Num() - 1)]);
		}

		if (MissingColors.Num() > 0)
		{
			UE_LOG(LogEgnisReward, Warning, TEXT("[Reward] No hay cartas de %s en las carpetas de recompensa: salen %d cartas."),
				*FString::Join(MissingColors, TEXT(", ")), Choices.Num());
		}
		return Choices;
	}

	// Sorteo sin repetir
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

TArray<UBaseCard*> URewardManager::GetCardChoices() const
{
	TArray<UBaseCard*> Result;
	for (const TObjectPtr<UBaseCard>& Card : CardChoices)
	{
		Result.Add(Card.Get());
	}
	return Result;
}

bool URewardManager::CanSkipCard() const
{
	return IsCardChoicePending() && GetDefault<UEgnisRewardSettings>()->bCanSkipCard;
}

bool URewardManager::IsBlockingExit() const
{
	return IsCardChoicePending() && GetDefault<UEgnisRewardSettings>()->bRequireCardDecision;
}

bool URewardManager::WillUpgradeOwnedCard(UBaseCard* Card) const
{
	const URunProgressionSubsystem* Run = GetRun();
	return Run && Card
		&& GetDefault<UEgnisRewardSettings>()->DuplicateRule == ERewardDuplicateRule::UpgradeOwned
		&& Run->GetDeckCards().Contains(Card);
}

void URewardManager::ToggleCardSelection(int32 Index)
{
	if (!CardChoices.IsValidIndex(Index))
	{
		return;
	}
	SelectedIndex = SelectedIndex == Index ? INDEX_NONE : Index;
	OnSelectionChanged.Broadcast(SelectedIndex);
}

void URewardManager::ClearSelection()
{
	if (SelectedIndex != INDEX_NONE)
	{
		SelectedIndex = INDEX_NONE;
		OnSelectionChanged.Broadcast(SelectedIndex);
	}
}

UBaseCard* URewardManager::GetSelectedCard() const
{
	return CardChoices.IsValidIndex(SelectedIndex) ? CardChoices[SelectedIndex].Get() : nullptr;
}

UBaseCard* URewardManager::ConfirmSelection()
{
	if (!IsCardChoicePending())
	{
		return nullptr;
	}

	UBaseCard* Selected = GetSelectedCard();
	if (Selected && ChooseCard(SelectedIndex))
	{
		return Selected;
	}

	// Sin carta seleccionada no se lleva ninguna, aunque Can Skip Card esté desactivado: así lo pide la pantalla
	CardChoices.Empty();
	UE_LOG(LogEgnisReward, Log, TEXT("[Reward] Continuar sin carta seleccionada: no se elige ninguna."));
	ResolveChoice(nullptr);
	return nullptr;
}

bool URewardManager::ChooseCard(int32 Index)
{
	URunProgressionSubsystem* Run = GetRun();
	if (!Run || !Run->IsRunActive() || !CardChoices.IsValidIndex(Index))
	{
		UE_LOG(LogEgnisReward, Warning, TEXT("[Reward] No se puede elegir la carta %d (hay %d para elegir)."), Index, CardChoices.Num());
		return false;
	}

	UBaseCard* Card = CardChoices[Index];
	const bool bUpgrade = WillUpgradeOwnedCard(Card);

	// Se vacía antes de darla: así no se puede cobrar dos veces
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
	ResolveChoice(Card);
	return true;
}

bool URewardManager::SkipCard()
{
	if (!CanSkipCard())
	{
		UE_LOG(LogEgnisReward, Warning, TEXT("[Reward] No se puede saltar la carta."));
		return false;
	}

	CardChoices.Empty();
	UE_LOG(LogEgnisReward, Log, TEXT("[Reward] No se elige ninguna carta."));
	ResolveChoice(nullptr);
	return true;
}

void URewardManager::ResolveChoice(UBaseCard* Card)
{
	SelectedIndex = INDEX_NONE;
	OnSelectionChanged.Broadcast(SelectedIndex);
	OnCardResolved.Broadcast(Card);
}
