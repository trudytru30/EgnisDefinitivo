#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "EgnisStatusIconSettings.generated.h"

class UUserWidget;

// Iconos de los estados alterados encima de los enemigos y debajo de los recuadros de héroe del HUD.
// Los iconos y si cada estado es bueno o malo salen de Project Settings > Egnis > Iconos de cartas
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Iconos de estado"))
class EGNISDEF_API UEgnisStatusIconSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UEgnisStatusIconSettings();

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Enemigos")
	bool bShowOnEnemies = true;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Enemigos", meta = (ClampMin = "8"))
	float EnemyIconSize = 30.f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Enemigos", meta = (ClampMin = "6"))
	int32 EnemyFontSize = 16;

	// Si el enemigo tiene un Widget Component con este nombre (la barra de vida), los iconos salen justo encima
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Enemigos")
	FName EnemyHealthBarComponent = TEXT("HealthBar");

	// Píxeles que suben los iconos sobre el borde de arriba del Widget Component de la barra de vida (negativo: bajan)
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Enemigos")
	float EnemyVerticalOffset = -18.f;

	// Sin barra de vida: altura sobre la cápsula
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Enemigos")
	float EnemyHeightAboveCapsule = 30.f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Enemigos", meta = (ClampMin = "40"))
	float EnemyMaxWidth = 200.f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Heroes")
	bool bShowOnHeroSlots = true;

	// Recuadro de héroe del HUD. Los iconos se añaden a su Canvas Panel HeroSlotPanel
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Heroes")
	TSoftClassPtr<UUserWidget> HeroSlotClass;

	// Canvas Panel del recuadro donde van los iconos. Si no existe, el primer Canvas Panel que encuentre
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Heroes")
	FName HeroSlotPanel = TEXT("CP_Slot");

	// Variable del recuadro con el personaje que muestra
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Heroes")
	FName HeroSlotUnitVariable = TEXT("UnitRef");

	// Esquina de arriba a la izquierda de los iconos, medida desde el centro del recuadro
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Heroes")
	FVector2D HeroSlotPosition = FVector2D(-135.f, 222.f);

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Heroes", meta = (ClampMin = "40"))
	float HeroMaxWidth = 330.f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Heroes", meta = (ClampMin = "8"))
	float HeroIconSize = 64.f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Heroes", meta = (ClampMin = "6"))
	int32 HeroFontSize = 38;

	// Fondo redondo detrás de cada icono
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Estilo")
	FLinearColor BackgroundColor = FLinearColor(0.f, 0.f, 0.f, 0.6f);

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Estilo")
	FLinearColor TurnsColor = FLinearColor::White;
};
