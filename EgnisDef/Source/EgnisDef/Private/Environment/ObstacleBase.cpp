#include "Environment/ObstacleBase.h"
#include "Components/HealthComponent.h"
#include "Kismet/GameplayStatics.h"
#include "AbilitySystemComponent.h"
#include "CoreAndSystems/HealthAttributeSet.h"
#include "Abilities/EgnisAbilityLibrary.h"
#include "CoreAndSystems/EgnisGameplayTags.h"

AObstacleBase::AObstacleBase()
{
	PrimaryActorTick.bCanEverTick = false;
	HealthComp = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComp"));
	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	HealthAttributeSet = CreateDefaultSubobject<UHealthAttributeSet>(TEXT("HealthAttributeSet"));
}

void AObstacleBase::BeginPlay()
{
	Super::BeginPlay();
	
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitAbilityActorInfo(this, this);
	}

	if (HealthAttributeSet)
	{
		// InitialHealth a 0 = obstaculo antiguo: usa la vida que tenga puesta su HealthComp
		float StartHealth = InitialHealth;
		if (StartHealth <= 0.f && HealthComp)
		{
			StartHealth = HealthComp->GetMaxHealth();
		}
		StartHealth = FMath::Max(1.f, StartHealth);

		HealthAttributeSet->InitMaxHealth(StartHealth);
		HealthAttributeSet->InitHealth(StartHealth);
	}
	
	if (!Board)
	{
		Board = Cast<ABoard>(UGameplayStatics::GetActorOfClass(GetWorld(), ABoard::StaticClass()));
	}

	if (!Board)
	{
		UE_LOG(LogTemp, Warning, TEXT("[%s] Board not found in level."), *GetName());
		return;
	}

	const TArray<FTileCoord> Tiles = GetOccupiedTiles();
	for (const FTileCoord& Tile : Tiles)
	{
		if (!Board->RegisterOccupant(Tile, this))
		{
			UE_LOG(LogTemp, Warning, TEXT("[%s] Could not register occupant at Tile (%d,%d)."),
				*GetName(), Tile.X, Tile.Y);
			for (const FTileCoord& Registered : Tiles)
			{
				Board->UnregisterOccupant(Registered, this);
			}
			return;
		}
	}

	FTileCoord Min = Tiles[0];
	FTileCoord Max = Tiles[0];
	for (const FTileCoord& Tile : Tiles)
	{
		Min = FTileCoord(FMath::Min(Min.X, Tile.X), FMath::Min(Min.Y, Tile.Y));
		Max = FTileCoord(FMath::Max(Max.X, Tile.X), FMath::Max(Max.Y, Tile.Y));
	}

	FVector NewLocation = (Board->TileToWorldCenter(Min) + Board->TileToWorldCenter(Max)) * 0.5f;
	NewLocation.Z = GetActorLocation().Z;
	SetActorLocation(NewLocation);
}

void AObstacleBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);

	if (Board)
	{
		for (const FTileCoord& Tile : GetOccupiedTiles())
		{
			Board->UnregisterOccupant(Tile, this);
		}
	}
}

TArray<FTileCoord> AObstacleBase::GetOccupiedTiles() const
{
	return BigObstacleTiles.Num() > 0 ? BigObstacleTiles : TArray<FTileCoord>{ CurrentTile };
}

FTileCoord AObstacleBase::GetClosestTile(const FTileCoord& From) const
{
	const auto DistanceTo = [&From](const FTileCoord& Tile) { return FMath::Abs(Tile.X - From.X) + FMath::Abs(Tile.Y - From.Y); };

	FTileCoord Closest = CurrentTile;
	for (const FTileCoord& Tile : BigObstacleTiles)
	{
		if (DistanceTo(Tile) < DistanceTo(Closest))
		{
			Closest = Tile;
		}
	}
	return Closest;
}

void AObstacleBase::ApplyDamage(float Amount)
{
	if (!bDestructible || !AbilitySystemComponent || !HealthAttributeSet)
	{
		return;
	}

	// SetNumericAttributeBase no pasa por PostGameplayEffectExecute, asi que la destruccion se comprueba aqui
	const float NewHealth = FMath::Max(0.f, HealthAttributeSet->GetHealth() - Amount);
	AbilitySystemComponent->SetNumericAttributeBase(UHealthAttributeSet::GetHealthAttribute(), NewHealth);

	UE_LOG(LogTemp, Log, TEXT("Obstaculo %s: %.1f de daño, vida %.1f/%.1f"),
		*GetName(), Amount, NewHealth, HealthAttributeSet->GetMaxHealth());

	if (NewHealth <= 0.f)
	{
		HandleDestroyed();
	}
}

void AObstacleBase::HandleDestroyed()
{
	if (bDestroyHandled)
	{
		return;
	}
	bDestroyHandled = true;

	UEgnisAbilityLibrary::SendEvent(Creator.Get(), TAG_Event_Obstacle_Destroyed, Creator.Get(), this, 0.f, nullptr, FGameplayTagContainer());

	Destroy();
}

float AObstacleBase::GetCurrentHealth() const
{
	return HealthAttributeSet ? HealthAttributeSet->GetHealth() : 0.f;
}

float AObstacleBase::GetMaxHealth() const
{
	return HealthAttributeSet ? HealthAttributeSet->GetMaxHealth() : 0.f;
}