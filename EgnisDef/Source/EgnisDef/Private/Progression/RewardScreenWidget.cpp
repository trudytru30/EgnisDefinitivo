#include "Progression/RewardScreenWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Cards/BaseCard.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "CoreAndSystems/BattleSceneManager.h"
#include "CoreAndSystems/RunProgressionSubsystem.h"
#include "Engine/GameInstance.h"
#include "Progression/RewardManager.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "RewardScreen"

DEFINE_LOG_CATEGORY_STATIC(LogEgnisRewardScreen, Log, All);

namespace
{
	// Pasa la carta al widget de carta (Blueprint): con una variable de tipo BaseCard (como CardRef de WBP_Card2,
	// que la lee en Construct, así que hay que ponerla antes de añadirlo) o, si no tiene, con una función SetCard
	void SetCardOnWidget(UUserWidget* Widget, UBaseCard* Card)
	{
		if (!Widget || !Card)
		{
			return;
		}

		for (TFieldIterator<FObjectPropertyBase> It(Widget->GetClass()); It; ++It)
		{
			if (Card->IsA(It->PropertyClass) && It->PropertyClass->IsChildOf(UBaseCard::StaticClass()) && It->HasAnyPropertyFlags(CPF_BlueprintVisible))
			{
				It->SetObjectPropertyValue_InContainer(Widget, Card);
				return;
			}
		}

		UFunction* Function = Widget->FindFunction(TEXT("SetCard"));
		if (!Function || Function->ParmsSize <= 0)
		{
			UE_LOG(LogEgnisRewardScreen, Warning, TEXT("[RewardScreen] %s no tiene variable de carta ni funcion SetCard: la carta sale vacia."),
				*Widget->GetClass()->GetName());
			return;
		}

		uint8* Params = static_cast<uint8*>(FMemory_Alloca(Function->ParmsSize));
		FMemory::Memzero(Params, Function->ParmsSize);
		bool bCardSet = false;
		for (TFieldIterator<FProperty> It(Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
		{
			It->InitializeValue_InContainer(Params);
			const FObjectPropertyBase* ObjectProperty = CastField<FObjectPropertyBase>(*It);
			if (!bCardSet && ObjectProperty && Card->IsA(ObjectProperty->PropertyClass))
			{
				ObjectProperty->SetObjectPropertyValue_InContainer(Params, Card);
				bCardSet = true;
			}
		}

		Widget->ProcessEvent(Function, Params);

		for (TFieldIterator<FProperty> It(Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
		{
			It->DestroyValue_InContainer(Params);
		}
	}

	UTextBlock* MakeText(UWidgetTree* Tree, const FSlateFontInfo& Font, const FSlateColor& Color)
	{
		UTextBlock* Text = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Text->SetFont(Font);
		Text->SetColorAndOpacity(Color);
		Text->SetJustification(ETextJustify::Center);
		return Text;
	}
}

// Carta

void URewardCardSlot::Setup(URewardScreenWidget* InScreen, int32 InIndex, UBaseCard* InCard)
{
	Screen = InScreen;
	Index = InIndex;
	Card = InCard;
	SetVisibility(ESlateVisibility::Visible);
}

TSharedRef<SWidget> URewardCardSlot::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildTree();
	}
	return Super::RebuildWidget();
}

void URewardCardSlot::BuildTree()
{
	if (!Screen)
	{
		return;
	}

	USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("CardSize"));
	Size->SetWidthOverride(Screen->CardSize.X);
	Size->SetHeightOverride(Screen->CardSize.Y);
	WidgetTree->RootWidget = Size;

	Highlight = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Highlight"));
	Highlight->SetPadding(Screen->SelectedPadding);
	Size->AddChild(Highlight);

	UScaleBox* Scale = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("CardScale"));
	Scale->SetStretch(EStretch::ScaleToFit);
	Highlight->SetContent(Scale);

	if (Screen->CardWidgetClass)
	{
		UUserWidget* CardWidget = CreateWidget<UUserWidget>(this, Screen->CardWidgetClass);
		if (CardWidget)
		{
			// La carta no recibe el ratón: así el clic y el arrastre de la mano no se activan aquí
			CardWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
			SetCardOnWidget(CardWidget, Card);
			Scale->SetContent(CardWidget);
		}
	}
	else
	{
		UTextBlock* Name = MakeText(WidgetTree, Screen->TextFont, Screen->TextColor);
		Name->SetText(Card ? Card->GetCardName() : FText::GetEmpty());
		Scale->SetContent(Name);
	}

	SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	UpdateLook();
}

void URewardCardSlot::SetSelected(bool bInSelected)
{
	bSelected = bInSelected;
	UpdateLook();
}

void URewardCardSlot::UpdateLook()
{
	if (!Screen)
	{
		return;
	}

	if (Highlight)
	{
		// El contorno no se apaga con el color del pincel: sin seleccionar se pone un pincel vacío
		FSlateBrush NoBrush;
		NoBrush.DrawAs = ESlateBrushDrawType::NoDrawType;
		Highlight->SetBrush(bSelected ? Screen->SelectedBrush : NoBrush);
	}

	FWidgetTransform Transform;
	const float Scale = bSelected ? Screen->SelectedScale : (bHovered ? Screen->HoverScale : 1.f);
	Transform.Scale = FVector2D(Scale, Scale);
	Transform.Translation = FVector2D(0.f, bSelected ? -Screen->SelectedLift : 0.f);
	SetRenderTransform(Transform);
}

FReply URewardCardSlot::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && Screen)
	{
		Screen->HandleCardClicked(Index);
		return FReply::Handled();
	}
	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton && Screen)
	{
		Screen->InspectCard(Card);
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

void URewardCardSlot::NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseEnter(InGeometry, InMouseEvent);
	bHovered = true;
	UpdateLook();
}

void URewardCardSlot::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseLeave(InMouseEvent);
	bHovered = false;
	UpdateLook();
}

// Pantalla

URewardScreenWidget::URewardScreenWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	BackgroundBrush.TintColor = FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.78f));

	SelectedBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	SelectedBrush.TintColor = FSlateColor(FLinearColor(1.f, 1.f, 1.f, 0.f));
	SelectedBrush.OutlineSettings = FSlateBrushOutlineSettings(FVector4(14.f, 14.f, 14.f, 14.f), FSlateColor(FLinearColor(1.f, 0.78f, 0.25f, 1.f)), 4.f);

	TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 48);
	TextFont = FCoreStyle::GetDefaultFontStyle("Regular", 20);

	ContinueButtonStyle = FButtonStyle()
		.SetNormal(FSlateRoundedBoxBrush(FLinearColor(0.12f, 0.10f, 0.08f, 0.95f), 8.f, FLinearColor(1.f, 0.78f, 0.25f, 0.8f), 2.f))
		.SetHovered(FSlateRoundedBoxBrush(FLinearColor(0.25f, 0.19f, 0.10f, 1.f), 8.f, FLinearColor(1.f, 0.78f, 0.25f, 1.f), 2.f))
		.SetPressed(FSlateRoundedBoxBrush(FLinearColor(0.08f, 0.06f, 0.04f, 1.f), 8.f, FLinearColor(1.f, 0.78f, 0.25f, 1.f), 2.f))
		.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(0.1f, 0.1f, 0.1f, 0.6f), 8.f))
		.SetNormalPadding(FMargin(40.f, 12.f))
		.SetPressedPadding(FMargin(40.f, 13.f, 40.f, 11.f));

	VictoryTitle = LOCTEXT("Victory", "Victory");
	DefeatTitle = LOCTEXT("Defeat", "Defeat");
	BonesFormat = LOCTEXT("Bones", "+{0} bones");
	ChooseCardText = LOCTEXT("ChooseCard", "Choose a card for your deck (or none)");
	FlamesFormat = LOCTEXT("Flames", "Flames: {0} / {1}");
	RunOverText = LOCTEXT("RunOver", "The last flame has gone out: the run is over");
	ContinueText = LOCTEXT("Continue", "Continue");
	CannotLeaveText = LOCTEXT("CannotLeave", "Can't return to the map: this combat wasn't started from the map");
}

TSharedRef<SWidget> URewardScreenWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildTree();
		Refresh();
	}
	return Super::RebuildWidget();
}

void URewardScreenWidget::BuildTree()
{
	UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	UBorder* Background = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Background"));
	Background->SetBrush(BackgroundBrush);
	UOverlaySlot* BackgroundSlot = Root->AddChildToOverlay(Background);
	BackgroundSlot->SetHorizontalAlignment(HAlign_Fill);
	BackgroundSlot->SetVerticalAlignment(VAlign_Fill);

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Column"));
	UOverlaySlot* ColumnSlot = Root->AddChildToOverlay(Column);
	ColumnSlot->SetHorizontalAlignment(HAlign_Center);
	ColumnSlot->SetVerticalAlignment(VAlign_Center);

	const auto AddRow = [Column](UWidget* Widget, float Bottom)
	{
		UVerticalBoxSlot* Row = Column->AddChildToVerticalBox(Widget);
		Row->SetHorizontalAlignment(HAlign_Center);
		Row->SetPadding(FMargin(0.f, 0.f, 0.f, Bottom));
	};

	TitleText = MakeText(WidgetTree, TitleFont, TextColor);
	AddRow(TitleText, 8.f);

	InfoText = MakeText(WidgetTree, TextFont, TextColor);
	AddRow(InfoText, 24.f);

	HintText = MakeText(WidgetTree, TextFont, TextColor);
	AddRow(HintText, 44.f);

	CardsRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Cards"));
	AddRow(CardsRow, 48.f);

	if (UUserWidget* CustomContinue = ContinueButtonClass ? CreateWidget<UUserWidget>(this, ContinueButtonClass) : nullptr)
	{
		// Sus variables se ponen antes de añadirlo: las lee en Construct
		const FCombatReward Reward = RewardManager ? RewardManager->GetLastReward() : FCombatReward();
		for (TFieldIterator<FProperty> It(CustomContinue->GetClass()); It; ++It)
		{
			if (const FObjectPropertyBase* ObjectProperty = CastField<FObjectPropertyBase>(*It))
			{
				if (SceneManager && ObjectProperty->GetFName() == TEXT("SceneManager") && SceneManager->IsA(ObjectProperty->PropertyClass))
				{
					ObjectProperty->SetObjectPropertyValue_InContainer(CustomContinue, SceneManager);
				}
			}
			else if (const FBoolProperty* BoolProperty = CastField<FBoolProperty>(*It))
			{
				if (BoolProperty->GetFName() == TEXT("bPlayerWon"))
				{
					BoolProperty->SetPropertyValue_InContainer(CustomContinue, !Reward.bIsValid || Reward.bVictory);
				}
			}
		}

		// Ocupa toda la pantalla, pero solo el botón recibe el ratón: así no tapa las cartas
		CustomContinue->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		if (CustomContinue->WidgetTree && CustomContinue->WidgetTree->RootWidget)
		{
			CustomContinue->WidgetTree->RootWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}

		UOverlaySlot* ContinueSlot = Root->AddChildToOverlay(CustomContinue);
		ContinueSlot->SetHorizontalAlignment(HAlign_Fill);
		ContinueSlot->SetVerticalAlignment(VAlign_Fill);
		ContinueSlot->SetPadding(FMargin(0.f, 0.f, 0.f, ContinueBottomMargin));
		return;
	}

	ContinueButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ContinueButton"));
	ContinueButton->SetStyle(ContinueButtonStyle);
	ContinueButton->OnClicked.AddUniqueDynamic(this, &URewardScreenWidget::HandleContinueClicked);
	UTextBlock* ContinueLabel = MakeText(WidgetTree, TextFont, TextColor);
	ContinueLabel->SetText(ContinueText);
	ContinueButton->SetContent(ContinueLabel);
	AddRow(ContinueButton, 0.f);
}

void URewardScreenWidget::Setup(UBattleSceneManager* InSceneManager)
{
	if (RewardManager)
	{
		RewardManager->OnSelectionChanged.RemoveDynamic(this, &URewardScreenWidget::HandleSelectionChanged);
		RewardManager->OnCardResolved.RemoveDynamic(this, &URewardScreenWidget::HandleCardResolved);
	}

	SceneManager = InSceneManager;
	RewardManager = SceneManager ? SceneManager->GetRewardManager() : nullptr;
	if (RewardManager)
	{
		RewardManager->OnSelectionChanged.AddUniqueDynamic(this, &URewardScreenWidget::HandleSelectionChanged);
		RewardManager->OnCardResolved.AddUniqueDynamic(this, &URewardScreenWidget::HandleCardResolved);
	}
	Refresh();
}

void URewardScreenWidget::NativeDestruct()
{
	if (RewardManager)
	{
		RewardManager->OnSelectionChanged.RemoveDynamic(this, &URewardScreenWidget::HandleSelectionChanged);
		RewardManager->OnCardResolved.RemoveDynamic(this, &URewardScreenWidget::HandleCardResolved);
	}
	Super::NativeDestruct();
}

void URewardScreenWidget::Refresh()
{
	if (!TitleText)
	{
		return;
	}

	const FCombatReward Reward = RewardManager ? RewardManager->GetLastReward() : FCombatReward();
	const bool bVictory = !Reward.bIsValid || Reward.bVictory;
	TitleText->SetText(bVictory ? VictoryTitle : DefeatTitle);

	TArray<FText> InfoLines;
	if (Reward.bIsValid && Reward.bGranted)
	{
		InfoLines.Add(FText::Format(BonesFormat, FText::AsNumber(Reward.TotalBones, &FNumberFormattingOptions::DefaultNoGrouping())));
	}

	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	const URunProgressionSubsystem* Run = GameInstance ? GameInstance->GetSubsystem<URunProgressionSubsystem>() : nullptr;
	if (SceneManager && SceneManager->IsRunOver())
	{
		InfoLines.Add(RunOverText);
	}
	else if (!bVictory && Run && Run->IsRunActive())
	{
		InfoLines.Add(FText::Format(FlamesFormat, FText::AsNumber(Run->GetCampfire()), FText::AsNumber(URunProgressionSubsystem::GetMaxCampfire())));
	}
	InfoText->SetText(FText::Join(FText::FromString(TEXT("\n")), InfoLines));
	InfoText->SetVisibility(InfoLines.Num() > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);

	RebuildCards();
}

void URewardScreenWidget::RebuildCards()
{
	CardsRow->ClearChildren();
	CardSlots.Reset();

	const TArray<UBaseCard*> Choices = RewardManager ? RewardManager->GetCardChoices() : TArray<UBaseCard*>();
	HintText->SetText(ChooseCardText);
	HintText->SetVisibility(Choices.Num() > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	CardsRow->SetVisibility(Choices.Num() > 0 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);

	for (int32 Index = 0; Index < Choices.Num(); ++Index)
	{
		URewardCardSlot* CardSlot = CreateWidget<URewardCardSlot>(this, URewardCardSlot::StaticClass());
		if (!CardSlot)
		{
			continue;
		}
		CardSlot->Setup(this, Index, Choices[Index]);
		UHorizontalBoxSlot* RowSlot = CardsRow->AddChildToHorizontalBox(CardSlot);
		RowSlot->SetPadding(FMargin(Index > 0 ? CardSpacing : 0.f, 0.f, 0.f, 0.f));
		RowSlot->SetVerticalAlignment(VAlign_Center);
		CardSlots.Add(CardSlot);
	}

	HandleSelectionChanged(RewardManager ? RewardManager->GetSelectedIndex() : INDEX_NONE);
}

void URewardScreenWidget::HandleCardClicked(int32 Index)
{
	if (RewardManager)
	{
		RewardManager->ToggleCardSelection(Index);
	}
}

void URewardScreenWidget::InspectCard(UBaseCard* Card)
{
	if (!Card || !InspectorWidgetClass)
	{
		return;
	}

	UFunction* Inspect = InspectorWidgetClass->FindFunctionByName(TEXT("Inspect"));
	const FObjectPropertyBase* CardParam = nullptr;
	if (Inspect)
	{
		for (TFieldIterator<FProperty> It(Inspect); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
		{
			const FObjectPropertyBase* ObjectParam = CastField<FObjectPropertyBase>(*It);
			if (ObjectParam && Card->IsA(ObjectParam->PropertyClass))
			{
				CardParam = ObjectParam;
				break;
			}
		}
	}
	if (!CardParam)
	{
		UE_LOG(LogEgnisRewardScreen, Warning, TEXT("[RewardScreen] %s no tiene un evento Inspect(BaseCard): no se puede inspeccionar la carta."),
			*InspectorWidgetClass->GetName());
		return;
	}

	UUserWidget* Inspector = CreateWidget<UUserWidget>(GetOwningPlayer(), InspectorWidgetClass);
	if (!Inspector)
	{
		return;
	}
	Inspector->AddToViewport(InspectorZOrder);

	uint8* Params = static_cast<uint8*>(FMemory_Alloca(Inspect->ParmsSize));
	FMemory::Memzero(Params, Inspect->ParmsSize);
	for (TFieldIterator<FProperty> It(Inspect); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
	{
		It->InitializeValue_InContainer(Params);
	}
	CardParam->SetObjectPropertyValue_InContainer(Params, Card);
	Inspector->ProcessEvent(Inspect, Params);
	for (TFieldIterator<FProperty> It(Inspect); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
	{
		It->DestroyValue_InContainer(Params);
	}
}

void URewardScreenWidget::HandleSelectionChanged(int32 SelectedIndex)
{
	for (int32 Index = 0; Index < CardSlots.Num(); ++Index)
	{
		if (CardSlots[Index])
		{
			CardSlots[Index]->SetSelected(Index == SelectedIndex);
		}
	}
}

void URewardScreenWidget::HandleCardResolved(UBaseCard* Card)
{
	// La carta ya se ha dado (o ninguna): las cartas desaparecen
	if (CardsRow)
	{
		RebuildCards();
	}
}

void URewardScreenWidget::HandleContinueClicked()
{
	Continue();
}

void URewardScreenWidget::Continue()
{
	if (!SceneManager)
	{
		return;
	}

	if (SceneManager->ContinueFromRewards())
	{
		if (ContinueButton)
		{
			ContinueButton->SetIsEnabled(false);
		}
		return;
	}

	// La carta ya se ha dado (o descartado): las cartas desaparecen y se avisa de por qué no se sale
	RebuildCards();
	HintText->SetText(CannotLeaveText);
	HintText->SetVisibility(ESlateVisibility::HitTestInvisible);
	UE_LOG(LogEgnisRewardScreen, Warning, TEXT("[RewardScreen] No se ha podido volver al mapa."));
}

FReply URewardScreenWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	// La pantalla tapa el tablero: los clics fuera de las cartas no llegan al juego
	Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
