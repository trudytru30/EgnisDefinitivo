#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Fonts/SlateFontInfo.h"
#include "Subsystems/WorldSubsystem.h"
#include "CardCostHighlightSubsystem.generated.h"

class UTextBlock;
class UUserWidget;

// Color del coste de las cartas según si el aliado seleccionado tiene maná para jugarlas
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Coste de cartas"))
class EGNISDEF_API UEgnisCardCostSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UEgnisCardCostSettings();

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Coste")
	bool bEnabled = true;

	// Widget de carta y nombres de su variable de carta y de su texto de coste
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Coste")
	TSoftClassPtr<UUserWidget> CardWidgetClass;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Coste")
	FName CardVariable = TEXT("CardRef");

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Coste")
	FName CostTextName = TEXT("Cost_Txt");

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Coste")
	FLinearColor AffordableColor = FLinearColor(0.55f, 0.85f, 1.f, 1.f);

	// Contorno del número cuando hay maná (el brillo)
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Coste")
	FLinearColor GlowColor = FLinearColor(0.05f, 0.45f, 1.f, 1.f);

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Coste", meta = (ClampMin = "0"))
	int32 GlowSize = 3;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Coste")
	FLinearColor UnaffordableColor = FLinearColor::Black;

	// Enseñar el rango de la carta al pasar el ratón por encima (con las funciones MostrarRangoAtaque/OcultarRangoAtaque del tablero)
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Rango")
	bool bShowRangeOnHover = true;
};

// Pinta el coste de las cartas de azul brillante si el aliado seleccionado puede pagarlas y de negro si no.
// Además, al pasar el ratón por una carta de la mano enseña su rango desde el aliado seleccionado (como al hacer clic)
UCLASS()
class EGNISDEF_API UCardCostHighlightSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void Refresh();
	void ApplyLook(UTextBlock* CostText, bool bAffordable);
	void UpdateHoverRange(class UBaseCard* HoveredCard, class AAlly* Caster, const class ABoardPlayerController* Controller);

	TMap<TWeakObjectPtr<UTextBlock>, FSlateFontInfo> OriginalFonts;
	FTimerHandle RefreshTimer;
	TWeakObjectPtr<UBaseCard> HoverRangeCard;
	TWeakObjectPtr<AActor> HoverRangeBoard;
};
