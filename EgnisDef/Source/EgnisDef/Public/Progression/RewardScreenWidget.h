#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateTypes.h"
#include "RewardScreenWidget.generated.h"

class UBaseCard;
class UBattleSceneManager;
class UBorder;
class UButton;
class UHorizontalBox;
class URewardManager;
class URewardScreenWidget;
class UTextBlock;

// Una carta de la pantalla de recompensas: enseña la carta con CardWidgetClass y avisa a la pantalla al hacer clic
UCLASS(NotBlueprintable)
class EGNISDEF_API URewardCardSlot : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(URewardScreenWidget* InScreen, int32 InIndex, UBaseCard* InCard);
	void SetSelected(bool bInSelected);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

private:
	void BuildTree();
	void UpdateLook();

	UPROPERTY(Transient)
	TObjectPtr<URewardScreenWidget> Screen;

	UPROPERTY(Transient)
	TObjectPtr<UBaseCard> Card;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> Highlight;

	int32 Index = INDEX_NONE;
	bool bSelected = false;
	bool bHovered = false;
};

// Pantalla de recompensas del combate. La abre el BattleSceneManager al terminar (Reward Screen Class en
// BP_BattleSceneManager) y le pasa su URewardManager. Enseña una carta de cada color: clic izquierdo para
// seleccionarla, otro clic en la misma para deseleccionarla. Continuar se queda la carta seleccionada (si hay)
// y vuelve al mapa. Se construye sola desde C++: en el WBP hijo solo se cambian los valores de abajo
UCLASS()
class EGNISDEF_API URewardScreenWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	URewardScreenWidget(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category = "Rewards")
	void Setup(UBattleSceneManager* InSceneManager);

	UFUNCTION(BlueprintCallable, Category = "Rewards")
	void Refresh();

	UFUNCTION(BlueprintCallable, Category = "Rewards")
	void Continue();

	void HandleCardClicked(int32 Index);
	void InspectCard(UBaseCard* Card);

	// Widget de carta (el mismo que el inspector). Tiene que tener una función SetCard(BaseCard)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Cards")
	TSubclassOf<UUserWidget> CardWidgetClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Cards")
	FVector2D CardSize = FVector2D(240.f, 340.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Cards", meta = (ClampMin = "0"))
	float CardSpacing = 28.f;

	// Cuánto crece la carta seleccionada y cuánto sube (en píxeles)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Cards", meta = (ClampMin = "1"))
	float SelectedScale = 1.1f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Cards")
	float SelectedLift = 24.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Cards", meta = (ClampMin = "1"))
	float HoverScale = 1.04f;

	// Marco de la carta seleccionada
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Cards")
	FSlateBrush SelectedBrush;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Cards")
	FMargin SelectedPadding = FMargin(6.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Look")
	FSlateBrush BackgroundBrush;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Look")
	FSlateFontInfo TitleFont;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Look")
	FSlateFontInfo TextFont;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Look")
	FSlateColor TextColor = FSlateColor(FLinearColor::White);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Look")
	FButtonStyle ContinueButtonStyle;

	// Botón de Continuar hecho en Blueprint (WBP_ReturnToMap): se pone a pantalla completa por encima y se le pasan sus
	// variables SceneManager y bPlayerWon. Al pulsarlo llama a ReturnToMap, que se queda la carta seleccionada.
	// Vacío = se usa el botón Continuar de esta pantalla
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Look")
	TSubclassOf<UUserWidget> ContinueButtonClass;

	// Separación del botón de Continuar en Blueprint con el borde de abajo de la pantalla
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Look", meta = (ClampMin = "0"))
	float ContinueBottomMargin = 60.f;

	// Inspector de cartas (WBP_CardInspector): clic derecho en una carta lo abre por encima con esa carta.
	// Tiene que tener un evento Inspect(BaseCard). Vacío = el clic derecho no hace nada
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Cards")
	TSubclassOf<UUserWidget> InspectorWidgetClass;

	// Orden del inspector en pantalla, por encima de la pantalla de recompensas
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Cards")
	int32 InspectorZOrder = 200;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Texts")
	FText VictoryTitle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Texts")
	FText DefeatTitle;

	// {0} = huesos conseguidos
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Texts")
	FText BonesFormat;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Texts")
	FText ChooseCardText;

	// {0} = llamas que quedan, {1} = máximo de llamas
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Texts")
	FText FlamesFormat;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Texts")
	FText RunOverText;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Texts")
	FText ContinueText;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards|Texts")
	FText CannotLeaveText;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	friend class URewardCardSlot;

	void BuildTree();
	void RebuildCards();

	UFUNCTION()
	void HandleSelectionChanged(int32 SelectedIndex);

	UFUNCTION()
	void HandleCardResolved(UBaseCard* Card);

	UFUNCTION()
	void HandleContinueClicked();

	UPROPERTY(Transient)
	TObjectPtr<UBattleSceneManager> SceneManager;

	UPROPERTY(Transient)
	TObjectPtr<URewardManager> RewardManager;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> InfoText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> HintText;

	UPROPERTY(Transient)
	TObjectPtr<UHorizontalBox> CardsRow;

	UPROPERTY(Transient)
	TObjectPtr<UButton> ContinueButton;

	UPROPERTY(Transient)
	TArray<TObjectPtr<URewardCardSlot>> CardSlots;
};
