#pragma once

#include "CoreMinimal.h"
#include "VFXChainTargets.generated.h"

class AActor;
class ACharacterBase;

/** A que piezas cercanas al objetivo se propaga un VFX de cadena (hiedra, cadena de almas...). Solo visual. */
UENUM(BlueprintType)
enum class EVFXChainTargets : uint8
{
	// Piezas del mismo equipo que el objetivo (si el objetivo es un enemigo, se propaga por enemigos).
	SameTeamAsTarget UMETA(DisplayName = "Mismo equipo que el objetivo"),
	// Solo enemigos de quien juega la carta.
	EnemiesOfCaster UMETA(DisplayName = "Enemigos de quien juega la carta"),
	// Solo aliados de quien juega la carta.
	AlliesOfCaster UMETA(DisplayName = "Aliados de quien juega la carta"),
	// Cualquier pieza.
	AnyPiece UMETA(DisplayName = "Cualquier pieza"),
};

namespace VFXChain
{
	/**
	 * Anade a InOutChain (hasta Max piezas en total) las piezas que hay a Radius casillas del objetivo, siempre saltando
	 * a la mas cercana a la anterior, empezando por el objetivo. Excluye a Self y al propio objetivo. No hace nada si
	 * Self no tiene tablero o el objetivo esta fuera de el.
	 */
	void CollectNearbyPieces(ACharacterBase* Self, AActor* TargetActor, const FVector& TargetLocation,
		int32 Radius, int32 Max, EVFXChainTargets Filter, TArray<AActor*>& InOutChain);
}
