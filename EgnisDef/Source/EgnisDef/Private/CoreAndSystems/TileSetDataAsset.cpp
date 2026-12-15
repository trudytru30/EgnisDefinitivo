#include "CoreAndSystems/TileSetDataAsset.h"
#include "CoreAndSystems/LevelDataAsset.h"
#include "Environment/ObstacleBase.h"

const FAutoTilePiece& FAutoTileDefinition::GetPiece(EAutoTilePiece Piece) const
{
	switch (Piece)
	{
	case EAutoTilePiece::Edge:        return Edge;
	case EAutoTilePiece::Corner:      return Corner;
	case EAutoTilePiece::InnerCorner: return InnerCorner.Mesh ? InnerCorner : Center;
	default:                          return Center;
	}
}

FIntPoint FAutoTileDefinition::GetQuarterDirection(int32 Quarter)
{
	static const FIntPoint Directions[4] = { FIntPoint(-1, -1), FIntPoint(1, -1), FIntPoint(1, 1), FIntPoint(-1, 1) };
	return Directions[Quarter & 3];
}

void FAutoTileDefinition::ResolveQuarter(int32 Quarter, bool bSideX, bool bSideY, bool bDiagonal, EAutoTilePiece& OutPiece, float& OutYaw)
{
	const FIntPoint Direction = GetQuarterDirection(Quarter);
	const float CornerYaw = 90.f * (Quarter & 3);

	if (bSideX && bSideY)
	{
		OutPiece = bDiagonal ? EAutoTilePiece::Center : EAutoTilePiece::InnerCorner;
		OutYaw = bDiagonal ? 0.f : CornerYaw;
	}
	else if (bSideX)
	{
		OutPiece = EAutoTilePiece::Edge;
		OutYaw = Direction.Y < 0 ? 0.f : 180.f;
	}
	else if (bSideY)
	{
		OutPiece = EAutoTilePiece::Edge;
		OutYaw = Direction.X > 0 ? 90.f : 270.f;
	}
	else
	{
		OutPiece = EAutoTilePiece::Corner;
		OutYaw = CornerYaw;
	}
}

bool UTileSetDataAsset::FindAutoTileType(ETileType Type, ETileType& OutOwner) const
{
	if (Type == ETileType::Void)
	{
		return false;
	}

	const FTileTypeDefinition* OwnDefinition = TileTypes.Find(Type);
	if (OwnDefinition && OwnDefinition->AutoTile.IsUsable())
	{
		OutOwner = Type;
		return true;
	}
	if (OwnDefinition && OwnDefinition->FloorMesh)
	{
		return false;
	}

	for (const TPair<ETileType, FTileTypeDefinition>& Other : TileTypes)
	{
		if (Other.Value.AutoTile.IsUsable() && Other.Value.AutoTile.ConnectsWith.Contains(Type))
		{
			OutOwner = Other.Key;
			return true;
		}
	}
	return false;
}

bool UTileSetDataAsset::DoesAutoTileConnect(ETileType Owner, ETileType Neighbor) const
{
	if (Neighbor == Owner)
	{
		return true;
	}
	const FTileTypeDefinition* Definition = TileTypes.Find(Owner);
	return Definition && Definition->AutoTile.ConnectsWith.Contains(Neighbor);
}

TArray<FBigObstaclePlacement> UTileSetDataAsset::FindBigObstacles(const ULevelDataAsset& Level, int32& OutUnmatchedTiles) const
{
	TArray<FBigObstaclePlacement> Placements;

	TSet<FTileCoord> Tiles;
	for (int32 Y = 0; Y < Level.Height; ++Y)
	{
		for (int32 X = 0; X < Level.Width; ++X)
		{
			if (Level.GetTileType(FTileCoord(X, Y)) == ETileType::BigObstacle)
			{
				Tiles.Add(FTileCoord(X, Y));
			}
		}
	}
	OutUnmatchedTiles = Tiles.Num();
	if (Tiles.Num() == 0)
	{
		return Placements;
	}

	struct FShape
	{
		TSubclassOf<AObstacleBase> Obstacle;
		TArray<FTileCoord> Offsets;
		FIntPoint Size;
	};

	TArray<FShape> Shapes;
	for (const FBigObstacleShape& Info : BigObstacles)
	{
		FShape Shape{ Info.Obstacle, {}, Info.Size };
		for (int32 Y = 0; Y < Info.Size.Y; ++Y)
		{
			for (int32 X = 0; X < Info.Size.X; ++X)
			{
				if (!Info.EmptyTiles.Contains(FTileCoord(X, Y)))
				{
					Shape.Offsets.Add(FTileCoord(X, Y));
				}
			}
		}
		if (Shape.Obstacle && Shape.Offsets.Num() > 0)
		{
			Shapes.Add(MoveTemp(Shape));
		}
	}
	Shapes.StableSort([](const FShape& A, const FShape& B) { return A.Offsets.Num() > B.Offsets.Num(); });

	for (FShape& Shape : Shapes)
	{
		for (int32 Turns = 0; Turns < 4; ++Turns)
		{
			for (int32 Y = 0; Y < Level.Height; ++Y)
			{
				for (int32 X = 0; X < Level.Width; ++X)
				{
					TArray<FTileCoord> Covered;
					for (const FTileCoord& Offset : Shape.Offsets)
					{
						const FTileCoord Tile(X + Offset.X, Y + Offset.Y);
						if (!Tiles.Contains(Tile))
						{
							break;
						}
						Covered.Add(Tile);
					}
					if (Covered.Num() != Shape.Offsets.Num())
					{
						continue;
					}

					for (const FTileCoord& Tile : Covered)
					{
						Tiles.Remove(Tile);
					}
					Placements.Add({ Shape.Obstacle, MoveTemp(Covered), Turns });
				}
			}

			// Siguiente cuarto de vuelta, en el mismo sentido que el Yaw
			for (FTileCoord& Offset : Shape.Offsets)
			{
				Offset = FTileCoord(Shape.Size.Y - 1 - Offset.Y, Offset.X);
			}
			Swap(Shape.Size.X, Shape.Size.Y);
		}
	}
	OutUnmatchedTiles = Tiles.Num();
	return Placements;
}

void UTileSetDataAsset::AddMissingTileTypes()
{
	const UEnum* TileTypeEnum = StaticEnum<ETileType>();

	// NumEnums() - 1: el último valor es el ETileType_MAX que añade el motor
	for (int32 Index = 0; Index < TileTypeEnum->NumEnums() - 1; ++Index)
	{
		const ETileType Type = static_cast<ETileType>(TileTypeEnum->GetValueByIndex(Index));
		if (Type != ETileType::Void)
		{
			TileTypes.FindOrAdd(Type);
		}
	}
}

void UTileSetDataAsset::PostInitProperties()
{
	Super::PostInitProperties();

	// Assets recién creados empiezan con la tabla ya rellena
	if (!HasAnyFlags(RF_ClassDefaultObject))
	{
		AddMissingTileTypes();
	}
}

void UTileSetDataAsset::PostLoad()
{
	Super::PostLoad();
	AddMissingTileTypes();
}
