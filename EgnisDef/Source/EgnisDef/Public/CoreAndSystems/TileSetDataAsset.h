#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Board.h"
#include "TileSetDataAsset.generated.h"

class UStaticMesh;
class UMaterialInterface;
class AObstacleBase;
class ULevelDataAsset;

// Una pieza de las que se ponen solas (centro, lado o esquina)
USTRUCT(BlueprintType)
struct FAutoTilePiece
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Auto Tile")
	TObjectPtr<UStaticMesh> Mesh;

	// Opcional: sustituye al material de la pieza
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Auto Tile")
	TObjectPtr<UMaterialInterface> Material;

	// Giro extra por si la pieza está modelada mirando a otro lado (0, 90, 180 o 270)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Auto Tile")
	float ExtraYaw = 0.f;
};

enum class EAutoTilePiece : uint8
{
	Center,
	Edge,
	Corner,
	InnerCorner
};

// Piezas que se eligen y se giran solas según las casillas de alrededor (agua, ríos, lagos...).
// Cada casilla se divide en 4 cuartos y cada cuarto mira a sus vecinos: así, con un centro, un lado y una esquina,
// sale cualquier forma, también los canales de una casilla de ancho.
// Pivote de las piezas: en el centro de la cara de arriba. Vistas sin girar: el lado tiene la orilla hacia -Y,
// y la esquina hacia -X y -Y. Si están hechas de otra forma, se corrige con Extra Yaw
USTRUCT(BlueprintType)
struct EGNISDEF_API FAutoTileDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Auto Tile")
	bool bEnabled = false;

	// Pieza entera, sin orilla
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Auto Tile", meta = (EditCondition = "bEnabled"))
	FAutoTilePiece Center;

	// Pieza con orilla en un lado
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Auto Tile", meta = (EditCondition = "bEnabled"))
	FAutoTilePiece Edge;

	// Pieza con orilla en dos lados seguidos
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Auto Tile", meta = (EditCondition = "bEnabled"))
	FAutoTilePiece Corner;

	// Opcional: recodo hacia dentro, solo con un pico de orilla en la esquina -X -Y. Vacío = se usa el centro
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Auto Tile", meta = (EditCondition = "bEnabled"))
	FAutoTilePiece InnerCorner;

	// Lado con el que están modeladas las piezas. Se escalan solas a lo ancho para ocupar un cuarto de casilla (la altura no cambia)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Auto Tile", meta = (EditCondition = "bEnabled", ClampMin = "1"))
	float PieceSize = 100.f;

	// Sube o baja todas las piezas
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Auto Tile", meta = (EditCondition = "bEnabled"))
	float HeightOffset = 0.f;

	// Otros tipos con los que se une sin poner orilla (p. ej. los nenúfares con el agua).
	// Si ese tipo no tiene cubo ni piezas propias, usa también estas piezas como suelo
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Auto Tile", meta = (EditCondition = "bEnabled"))
	TArray<ETileType> ConnectsWith;

	// El borde del tablero cuenta como si siguiera el agua: no se pone orilla (ríos que salen del tablero)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Auto Tile", meta = (EditCondition = "bEnabled"))
	bool bContinuesOutsideBoard = false;

	bool IsUsable() const { return bEnabled && Center.Mesh && Edge.Mesh && Corner.Mesh; }
	const FAutoTilePiece& GetPiece(EAutoTilePiece Piece) const;

	// Pieza y giro de un cuarto de casilla. Quarter: 0 = (-X,-Y), 1 = (+X,-Y), 2 = (+X,+Y), 3 = (-X,+Y).
	// Cada bool dice si el agua sigue hacia el lado X, el lado Y y la diagonal de ese cuarto
	static void ResolveQuarter(int32 Quarter, bool bSideX, bool bSideY, bool bDiagonal, EAutoTilePiece& OutPiece, float& OutYaw);
	static FIntPoint GetQuarterDirection(int32 Quarter);
};

// Cómo es un tipo de casilla: el cubo de suelo y, si lo tiene, lo que se coloca encima
USTRUCT(BlueprintType)
struct FTileTypeDefinition
{
	GENERATED_BODY()

	// Cubo de suelo de este tipo: TileSize de lado y pivote en el centro de la cara de arriba.
	// Si se deja vacío se usa el de Normal (con su altura)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tile")
	TObjectPtr<UStaticMesh> FloorMesh;

	// Opcional: sustituye al material del cubo (p. ej. el mismo cubo en azul para el agua)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tile")
	TObjectPtr<UMaterialInterface> FloorMaterial;

	// Sube o baja el cubo para que su cara de arriba quede a la altura de la casilla.
	// El Cube del motor tiene el pivote en el centro: necesita -50
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tile")
	float HeightOffset = 0.f;

	// Opcional: en vez del cubo, piezas de centro, lado y esquina que se colocan solas según los vecinos
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tile")
	FAutoTileDefinition AutoTile;

	// Opcional: lo que se coloca encima de cada casilla de este tipo. Si es un obstáculo (hijo de AObstacleBase)
	// ocupa la casilla y no se puede pasar; si es otra cosa (p. ej. partículas de niebla), es solo decorado
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tile")
	TSubclassOf<AActor> ActorOnTop;

	// Opcional: modelos entre los que se elige uno al azar en cada casilla, para que no salga siempre el mismo.
	// Sustituye al modelo del primer Static Mesh del Actor On Top (se queda con su escala y su posición).
	// Vacío = el modelo que tenga el Blueprint
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tile")
	TArray<TObjectPtr<UStaticMesh>> ActorOnTopMeshes;

	// Gira lo de encima al azar (0, 90, 180 o 270 grados) en cada casilla
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tile")
	bool bRandomRotation = false;
};

// Un obstáculo hecho para una forma concreta de casillas BigObstacle juntas (2x2, 3x1, una L...)
USTRUCT(BlueprintType)
struct FBigObstacleShape
{
	GENERATED_BODY()

	// Casillas de ancho (X) y de alto (Y). Vale también para esa misma forma girada: el obstáculo se gira solo
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Big Obstacle", meta = (ClampMin = "1"))
	FIntPoint Size = FIntPoint(2, 2);

	// Opcional, para formas que no son un rectángulo: casillas de Size que no ocupa, contando desde (0, 0).
	// Una L sería Size 2x2 con la (1, 0) vacía
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Big Obstacle")
	TArray<FTileCoord> EmptyTiles;

	// El obstáculo entero, con el modelo ya a su tamaño y el pivote en el centro de Size
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Big Obstacle")
	TSubclassOf<AObstacleBase> Obstacle;
};

// Dónde va cada obstáculo grande de un nivel
struct FBigObstaclePlacement
{
	TSubclassOf<AObstacleBase> Obstacle;
	TArray<FTileCoord> Tiles;
	int32 QuarterTurns = 0;
};

// Catálogo de casillas: qué cubo y qué actor lleva cada tipo. El Level Data Asset dice qué tipo hay en cada
// casilla y el tablero (ABoard::TileSet) busca aquí cómo es ese tipo al cargar el nivel
UCLASS()
class EGNISDEF_API UTileSetDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	// Viene con todos los tipos ya puestos (menos Void, que es un hueco y nunca lleva nada)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tile Set")
	TMap<ETileType, FTileTypeDefinition> TileTypes;

	// Obstáculos para las casillas BigObstacle. Al juntar varias se busca aquí su forma y se pone el obstáculo entero.
	// En las que no encajan en ninguna se pone el Actor On Top de BigObstacle, si tiene
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tile Set")
	TArray<FBigObstacleShape> BigObstacles;

	// Reparte las casillas BigObstacle del nivel entre las formas de la lista, empezando por las más grandes.
	// OutUnmatchedTiles: cuántas no encajan en ninguna
	TArray<FBigObstaclePlacement> FindBigObstacles(const ULevelDataAsset& Level, int32& OutUnmatchedTiles) const;

	const FTileTypeDefinition* FindDefinition(ETileType Type) const { return TileTypes.Find(Type); }

	// Tipo cuyas piezas automáticas usa esta casilla: el suyo o el de uno que la incluya en Connects With. False = cubo normal
	bool FindAutoTileType(ETileType Type, ETileType& OutOwner) const;

	// Si una casilla de tipo Neighbor se une sin orilla con las piezas de Owner
	bool DoesAutoTileConnect(ETileType Owner, ETileType Neighbor) const;

	virtual void PostInitProperties() override;
	virtual void PostLoad() override;

private:
	// Añade los tipos que falten (assets nuevos, o si se añade un tipo nuevo a ETileType)
	void AddMissingTileTypes();
};
