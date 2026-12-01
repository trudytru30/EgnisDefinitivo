#include "Progression/StartingLoadoutDataAsset.h"

#include "Cards/BaseCard.h"
#include "Characters/HeroDataAsset.h"
#include "CoreAndSystems/RunProgressionSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

void UStartingLoadoutDataAsset::StartNewRun(const UObject* WorldContextObject) const
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	URunProgressionSubsystem* Run = GameInstance ? GameInstance->GetSubsystem<URunProgressionSubsystem>() : nullptr;
	if (!Run)
	{
		return;
	}

	TArray<UHeroDataAsset*> Heroes;
	for (UHeroDataAsset* Hero : StartingHeroes)
	{
		if (Hero)
		{
			Heroes.Add(Hero);
		}
	}

	TArray<UBaseCard*> Deck;
	for (UBaseCard* Card : StartingDeck)
	{
		if (Card)
		{
			Deck.Add(Card);
		}
	}

	if (Heroes.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Run] %s no tiene personajes iniciales: la run empieza sin nadie."), *GetName());
	}
	Run->StartNewRun(Heroes, Deck);
}
