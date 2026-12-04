#include "UI/CardCostHighlightSubsystem.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Cards/BaseCard.h"
#include "Characters/Ally.h"
#include "Characters/BoardPlayerController.h"
#include "Components/TextBlock.h"
#include "CoreAndSystems/Board.h"
#include "CoreAndSystems/CombatLibrary.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"

UEgnisCardCostSettings::UEgnisCardCostSettings()
{
	CategoryName = TEXT("Egnis");
	SectionName = TEXT("Coste de cartas");

	CardWidgetClass = TSoftClassPtr<UUserWidget>(FSoftObjectPath(TEXT("/Game/GameDesign/Bruno/Card/WBP_Card2.WBP_Card2_C")));
}

bool UCardCostHighlightSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UCardCostHighlightSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (GetDefault<UEgnisCardCostSettings>()->bEnabled)
	{
		InWorld.GetTimerManager().SetTimer(RefreshTimer, FTimerDelegate::CreateUObject(this, &UCardCostHighlightSubsystem::Refresh), 0.1f, true);
	}
}

void UCardCostHighlightSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RefreshTimer);
	}
	Super::Deinitialize();
}

void UCardCostHighlightSubsystem::Refresh()
{
	UWorld* World = GetWorld();
	const UEgnisCardCostSettings* Settings = GetDefault<UEgnisCardCostSettings>();
	UClass* CardClass = Settings->CardWidgetClass.LoadSynchronous();
	if (!World || !CardClass)
	{
		return;
	}

	const ABoardPlayerController* Controller = Cast<ABoardPlayerController>(World->GetFirstPlayerController());
	AAlly* Caster = Controller ? Cast<AAlly>(Controller->GetSelectedAlly()) : nullptr;
	UBaseCard* HoveredCard = nullptr;
	const FObjectPropertyBase* CardProperty = FindFProperty<FObjectPropertyBase>(CardClass, Settings->CardVariable);
	if (!CardProperty)
	{
		return;
	}

	for (TObjectIterator<UUserWidget> It; It; ++It)
	{
		UUserWidget* Widget = *It;
		if (!Widget->IsA(CardClass) || Widget->IsTemplate() || Widget->GetWorld() != World || !Widget->WidgetTree)
		{
			continue;
		}
		UTextBlock* CostText = Cast<UTextBlock>(Widget->WidgetTree->FindWidget(Settings->CostTextName));
		UBaseCard* Card = Cast<UBaseCard>(CardProperty->GetObjectPropertyValue_InContainer(Widget));
		if (!CostText || !Card)
		{
			continue;
		}
		if (!HoveredCard && Widget->IsHovered() && Widget->IsVisible())
		{
			HoveredCard = Card;
		}

		bool bAffordable = false;
		if (IsValid(Caster) && Card->CanBePlayedBy(Caster))
		{
			const int32 Cost = UEgnisCombatLibrary::GetEffectiveCost(Card, Caster);
			bAffordable = Cost == Card->GetCost() ? Caster->CanPayCardCost(Card) : Caster->GetCurrentEnergy() >= Cost;
		}
		ApplyLook(CostText, bAffordable);
	}

	if (Settings->bShowRangeOnHover)
	{
		UpdateHoverRange(HoveredCard, Caster, Controller);
	}
}

void UCardCostHighlightSubsystem::UpdateHoverRange(UBaseCard* HoveredCard, AAlly* Caster, const ABoardPlayerController* Controller)
{
	// Con una carta ya elegida (clic o arrastre) el rango lo enseña el controlador
	TArray<FTileCoord> PendingTiles;
	const bool bCardPending = Controller && Controller->GetPendingCardRangeTiles(PendingTiles);
	const bool bWantPreview = !bCardPending && HoveredCard && IsValid(Caster) && Caster->Board && HoveredCard->CanBePlayedBy(Caster);

	if (bWantPreview && HoverRangeCard.Get() == HoveredCard && HoverRangeBoard.Get() == Caster->Board)
	{
		return;
	}

	if (!bWantPreview)
	{
		if (HoverRangeCard.IsValid() && !bCardPending && HoverRangeBoard.IsValid())
		{
			if (UFunction* Hide = HoverRangeBoard->FindFunction(TEXT("OcultarRangoAtaque")))
			{
				HoverRangeBoard->ProcessEvent(Hide, nullptr);
			}
		}
		HoverRangeCard.Reset();
		HoverRangeBoard.Reset();
		return;
	}

	UFunction* Show = Caster->Board->FindFunction(TEXT("MostrarRangoAtaque"));
	if (!Show)
	{
		return;
	}
	struct FShowParams
	{
		TArray<FTileCoord> Casillas;
	} Params;
	Caster->Board->GetTilesInRange(Caster->CurrentTile, Caster->GetEffectiveRange(HoveredCard), Params.Casillas);
	Caster->Board->ProcessEvent(Show, &Params);
	HoverRangeCard = HoveredCard;
	HoverRangeBoard = Caster->Board;
}

void UCardCostHighlightSubsystem::ApplyLook(UTextBlock* CostText, bool bAffordable)
{
	const UEgnisCardCostSettings* Settings = GetDefault<UEgnisCardCostSettings>();
	if (!OriginalFonts.Contains(CostText))
	{
		OriginalFonts.Add(CostText, CostText->GetFont());
	}

	FSlateFontInfo Font = OriginalFonts[CostText];
	if (bAffordable)
	{
		Font.OutlineSettings.OutlineSize = Settings->GlowSize;
		Font.OutlineSettings.OutlineColor = Settings->GlowColor;
	}

	const FLinearColor Color = bAffordable ? Settings->AffordableColor : Settings->UnaffordableColor;
	if (!CostText->GetColorAndOpacity().GetSpecifiedColor().Equals(Color) || CostText->GetFont().OutlineSettings.OutlineSize != Font.OutlineSettings.OutlineSize)
	{
		CostText->SetColorAndOpacity(FSlateColor(Color));
		CostText->SetFont(Font);
	}
}
