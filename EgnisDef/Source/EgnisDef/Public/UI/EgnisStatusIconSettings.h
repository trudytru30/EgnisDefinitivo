#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "EgnisStatusIconSettings.generated.h"

class UTexture2D;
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

	// Escudito con el número delante de los iconos de los enemigos (como el de los recuadros de héroe)
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Escudo")
	bool bShowEnemyShield = true;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Escudo", meta = (ClampMin = "8"))
	float EnemyShieldSize = 40.f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Escudo", meta = (ClampMin = "6"))
	int32 EnemyShieldFontSize = 16;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Escudo")
	TSoftObjectPtr<UTexture2D> ShieldBackground;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Escudo")
	FLinearColor ShieldBackgroundColor = FLinearColor(0.3125f, 0.597859f, 1.f, 0.73913f);

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Escudo")
	TSoftObjectPtr<UTexture2D> ShieldFrame;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Escudo")
	FLinearColor ShieldFrameColor = FLinearColor(0.701258f, 0.909472f, 1.f, 1.f);

	// Parte de las texturas del escudo que se dibuja (0-1): el dibujo solo ocupa el centro de la imagen
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Escudo")
	FVector2D ShieldCropMin = FVector2D(0.36f, 0.29f);

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Escudo")
	FVector2D ShieldCropMax = FVector2D(0.655f, 0.59f);

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Escudo")
	TSoftObjectPtr<UObject> ShieldFont;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Escudo")
	FLinearColor ShieldTextColor = FLinearColor::Black;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Escudo")
	FLinearColor ShieldTextOutlineColor = FLinearColor(0.596048f, 1.f, 0.988792f, 1.f);
};
