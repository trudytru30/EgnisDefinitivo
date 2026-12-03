#include "VFX/VFXChainTargets.h"

#include "Characters/CharacterBase.h"
#include "CoreAndSystems/Board.h"

void VFXChain::CollectNearbyPieces(ACharacterBase* Self, AActor* TargetActor, const FVector& TargetLocation,
	int32 Radius, int32 Max, EVFXChainTargets Filter, TArray<AActor*>& InOutChain)
{
	ABoard* Board = Self ? Self->Board.Get() : nullptr;
	FTileCoord TargetTile;
	if (!Board || !Board->WorldPointToTile(TargetLocation, TargetTile))
	{
		return; // sin tablero o objetivo fuera de el: no hay piezas que buscar
	}

	ACharacterBase* TargetCharacter = Cast<ACharacterBase>(TargetActor);

	const auto Accepts = [&](ACharacterBase* Piece)
	{
		switch (Filter)
		{
		case EVFXChainTargets::SameTeamAsTarget:
			// Si el objetivo no es una pieza (casilla), se toma el equipo contrario al de quien juega la carta.
			return TargetCharacter ? Piece->GetTeam() == TargetCharacter->GetTeam() : Piece->GetTeam() != Self->GetTeam();
		case EVFXChainTargets::EnemiesOfCaster:
			return Piece->GetTeam() != Self->GetTeam();
		case EVFXChainTargets::AlliesOfCaster:
			return Piece->GetTeam() == Self->GetTeam();
		default:
			return true;
		}
	};

	TArray<FTileCoord> Tiles;
	Board->GetTilesInRange(TargetTile, Radius, Tiles);

	TArray<ACharacterBase*> Candidates;
	for (const FTileCoord& Tile : Tiles)
	{
		ACharacterBase* Piece = Cast<ACharacterBase>(Board->GetTileOccupant(Tile));
		if (IsValid(Piece) && Piece != Self && Piece != TargetActor && Accepts(Piece))
		{
			Candidates.AddUnique(Piece);
		}
	}

	// Cadena del vecino mas cercano empezando en el objetivo.
	FVector Cursor = TargetLocation;
	while (Candidates.Num() > 0 && InOutChain.Num() < Max)
	{
		int32 BestIndex = 0;
		double BestDistance = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Candidates.Num(); ++Index)
		{
			const double Distance = FVector::DistSquared2D(Cursor, Candidates[Index]->GetActorLocation());
			if (Distance < BestDistance)
			{
				BestDistance = Distance;
				BestIndex = Index;
			}
		}
		InOutChain.Add(Candidates[BestIndex]);
		Cursor = Candidates[BestIndex]->GetActorLocation();
		Candidates.RemoveAtSwap(BestIndex);
	}
}
