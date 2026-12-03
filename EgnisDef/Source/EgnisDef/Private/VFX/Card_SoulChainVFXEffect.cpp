#include "VFX/Card_SoulChainVFXEffect.h"

#include "Characters/CharacterBase.h"
#include "Environment/ObstacleBase.h"
#include "VFX/SoulChainVFXActor.h"
#include "VFX/SoulChainVFXSettings.h"

UCard_SoulChainVFXEffect::UCard_SoulChainVFXEffect()
{
	// Como StatusEffect: por defecto sobre un enemigo; se cambia a Ally, Self o Tile segun la carta.
	Target = ECardTarget::Enemy;
}

ASoulChainVFXActor* UCard_SoulChainVFXEffect::PlayChainThroughPieces(ACharacterBase* WorldContext, USoulChainVFXSettings* InSettings, const TArray<AActor*>& Pieces)
{
	if (!IsValid(WorldContext) || !InSettings)
	{
		UE_LOG(LogTemp, Warning, TEXT("SoulChainVFX: falta el personaje de contexto o el DataAsset de Settings, no se lanza la cadena."));
		return nullptr;
	}
	return ASoulChainVFXActor::SpawnSoulChainThroughActors(WorldContext, InSettings, Pieces);
}

void UCard_SoulChainVFXEffect::Execute_Enemy(ACharacterBase* Self, ACharacterBase* Enemy)
{
	Super::Execute_Enemy(Self, Enemy);
	if (IsValid(Enemy))
	{
		Play(Self, Enemy, nullptr);
	}
}

void UCard_SoulChainVFXEffect::Execute_Ally(ACharacterBase* Self, ACharacterBase* Ally)
{
	Super::Execute_Ally(Self, Ally);
	if (IsValid(Ally))
	{
		Play(Self, Ally, nullptr);
	}
}

void UCard_SoulChainVFXEffect::Execute_Obstacle(ACharacterBase* Self, AObstacleBase* Obstacle)
{
	Super::Execute_Obstacle(Self, Obstacle);
	if (IsValid(Obstacle))
	{
		Play(Self, Obstacle, nullptr);
	}
}

void UCard_SoulChainVFXEffect::Execute_Self(ACharacterBase* Source)
{
	Super::Execute_Self(Source);
	Play(Source, Source, nullptr);
}

void UCard_SoulChainVFXEffect::Execute_Tile(ACharacterBase* Self, FVector Location)
{
	Super::Execute_Tile(Self, Location);
	Play(Self, nullptr, &Location);
}

void UCard_SoulChainVFXEffect::Play(ACharacterBase* Self, AActor* TargetActor, const FVector* TileLocation)
{
	// IsValid y no solo != nullptr: otro efecto de la misma carta pudo matar ya a alguien.
	if (!IsValid(Self))
	{
		UE_LOG(LogTemp, Warning, TEXT("SoulChainVFX: quien juega la carta no es valido, no se lanza la cadena."));
		return;
	}
	if (!Settings)
	{
		UE_LOG(LogTemp, Warning, TEXT("SoulChainVFX: el efecto de la carta no tiene DataAsset de Settings asignado."));
		return;
	}

	TArray<FSoulChainNode> Nodes;
	const FSoulChainNode CasterNode = ASoulChainVFXActor::MakeSoulChainNodeFromActor(Self, Settings);
	if (bStartFromCaster)
	{
		Nodes.Add(CasterNode);
	}

	FVector TargetLocation = Self->GetActorLocation();
	if (IsValid(TargetActor))
	{
		TargetLocation = TargetActor->GetActorLocation();
		// Si el objetivo es quien juega la carta ya esta en la lista (Execute_Self): un solo punto, espiritus sobre el.
		if (!(bStartFromCaster && TargetActor == Self))
		{
			Nodes.Add(ASoulChainVFXActor::MakeSoulChainNodeFromActor(TargetActor, Settings));
		}
	}
	else if (TileLocation)
	{
		TargetLocation = *TileLocation;
		// La casilla se toma a ras del suelo de quien juega la carta (el Location del clic puede traer otra altura).
		FSoulChainNode& TileNode = Nodes.AddDefaulted_GetRef();
		TileNode.Location = FVector(TileLocation->X, TileLocation->Y, CasterNode.Location.Z);
		TileNode.Height = 0.f;
	}

	if (Nodes.Num() == 0)
	{
		return;
	}
	// Sin lanzador en la lista, el primer punto es un objetivo y lleva sello (salvo que sea quien juega la carta).
	Nodes[0].bAlwaysSigil = !bStartFromCaster && TargetActor != Self;

	// Cadena visual por piezas cercanas al objetivo
	if (ChainRadius > 0)
	{
		TArray<AActor*> Chain;
		VFXChain::CollectNearbyPieces(Self, TargetActor, TargetLocation, ChainRadius, MaxChainedPieces, ChainTargets, Chain);
		for (AActor* Piece : Chain)
		{
			Nodes.Add(ASoulChainVFXActor::MakeSoulChainNodeFromActor(Piece, Settings));
		}
	}

	ASoulChainVFXActor::SpawnSoulChainThroughNodes(Self, Settings, Nodes);
}
