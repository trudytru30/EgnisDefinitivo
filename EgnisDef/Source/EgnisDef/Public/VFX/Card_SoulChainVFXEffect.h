#pragma once

#include "CoreMinimal.h"
#include "Cards/CardEffect.h"
#include "VFX/VFXChainTargets.h"
#include "Card_SoulChainVFXEffect.generated.h"

class USoulChainVFXSettings;
class ASoulChainVFXActor;

/**
 * Efecto de carta que lanza el VFX de cadena de almas (energia espiritual azul violacea que recorre varias entidades una a una).
 * SOLO ES VISUAL: no hace dano ni aplica estados.
 *
 * Como usarlo: en la carta, en el array Effects, anade un elemento "Card_SoulChainVFXEffect", elige un DataAsset de
 * SoulChainVFXSettings (por ejemplo DA_SoulChainVFX_Default) y pon su Target igual que el del efecto real de la carta:
 *   - Enemy / Ally : el rayo va de quien juega la carta a la pieza objetivo.
 *   - Self         : destello, onda y espiritus sobre quien juega la carta (sin rayo ni sello).
 *   - Tile         : el rayo va de quien juega la carta a la casilla elegida.
 * Con "Chain Radius" mayor que 0 ademas salta, una a una, por las piezas cercanas al objetivo (siempre a la mas cercana).
 *
 * Si el efecto real recorre una lista de piezas propia, no uses el radio: llama desde ese efecto a
 * UCard_SoulChainVFXEffect::PlayChainThroughPieces con esa misma lista y engancha OnNodeReached del actor devuelto
 * para aplicar el dano en el momento en que el rayo llega a cada pieza.
 */
UCLASS(EditInlineNew, meta = (DisplayName = "Card_SoulChainVFXEffect"))
class EGNISDEF_API UCard_SoulChainVFXEffect : public UCardEffect
{
	GENERATED_BODY()

public:
	UCard_SoulChainVFXEffect();

	// DataAsset con todos los parametros del VFX (ritmo, colores, ramas, sello...). Obligatorio.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "SoulChainVFX")
	TObjectPtr<USoulChainVFXSettings> Settings;

	// Si esta activo, el rayo sale de quien juega la carta. Si no, empieza directamente en el objetivo.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "SoulChainVFX")
	bool bStartFromCaster = true;

	// Casillas (distancia Manhattan, como el resto del tablero) alrededor del objetivo donde se buscan mas piezas por
	// las que seguir la cadena. 0 = el rayo solo va de quien juega la carta al objetivo.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "SoulChainVFX|Cadena", meta = (ClampMin = "0", ClampMax = "8"))
	int32 ChainRadius = 0;

	// Maximo de piezas extra por las que sigue el rayo despues del objetivo.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "SoulChainVFX|Cadena",
		meta = (ClampMin = "1", ClampMax = "12", EditCondition = "ChainRadius > 0"))
	int32 MaxChainedPieces = 3;

	// Que piezas cuentan para la cadena.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "SoulChainVFX|Cadena", meta = (EditCondition = "ChainRadius > 0"))
	EVFXChainTargets ChainTargets = EVFXChainTargets::SameTeamAsTarget;

	/**
	 * Lanza el rayo por una lista de piezas, en orden (la primera es el origen). Util para efectos propios que ya
	 * calculan a quien encadenan. Devuelve el actor del VFX (se destruye solo) para enganchar eventos, o null.
	 */
	UFUNCTION(BlueprintCallable, Category = "Soul Chain VFX")
	static ASoulChainVFXActor* PlayChainThroughPieces(ACharacterBase* WorldContext, USoulChainVFXSettings* InSettings, const TArray<AActor*>& Pieces);

	virtual void Execute_Enemy(ACharacterBase* Self, ACharacterBase* Enemy) override;
	virtual void Execute_Ally(ACharacterBase* Self, ACharacterBase* Ally) override;
	virtual void Execute_Obstacle(ACharacterBase* Self, class AObstacleBase* Obstacle) override;
	virtual void Execute_Self(ACharacterBase* Source) override;
	virtual void Execute_Tile(ACharacterBase* Self, FVector Location) override;

private:
	void Play(ACharacterBase* Self, AActor* TargetActor, const FVector* TileLocation);
};
