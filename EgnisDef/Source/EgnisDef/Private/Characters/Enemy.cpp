#include "Characters/Enemy.h"
#include "CoreAndSystems/AudioManager.h"
#include "Cards/ActionDataAsset.h"
#include "Characters/EnemyArcheTypeDataAsset.h"
#include "Kismet/GameplayStatics.h"
#include "AbilitySystemComponent.h"
#include "CoreAndSystems/EgnisGameplayTags.h"
#include "CoreAndSystems/CombatLibrary.h"
#include "Characters/EnemyStatsRow.h"
#include "Characters/EnemyAIController.h"
#include "Characters/EnemyCombatLibrary.h"
#include "Components/StatusEffectComponent.h"
#include "FMODEvent.h"
#include "Engine/GameInstance.h"
#include "CoreAndSystems/CombatEnvironmentSubsystem.h"

AEnemy::AEnemy()
{
	PrimaryActorTick.bCanEverTick = true;
	Team = 1;

	AIControllerClass = AEnemyAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
}

void AEnemy::BeginPlay()
{
	ApplyStatsFromTable();
	Super::BeginPlay();
	
	if (!ArchetypeData)
	{
		UE_LOG(LogTemp, Warning, TEXT("[%s] Enemy has no ArchetypeData assigned (DA_Enemy_Warrior / DA_Enemy_Healer)."),
			*GetName());
		return;
	}
	for (const UActionDataAsset* Action : ArchetypeData->Actions)
	{
		if (!Action) continue;

		const FString ActionIdStr =
			(Action->ActionId == EActionId::Attack) ? TEXT("Attack") : TEXT("Heal");
	}

	if (bDebugMovementOnBeginPlay)
	{
		FTimerHandle TimerHandle;
		GetWorldTimerManager().SetTimer(TimerHandle,this,&AEnemy::MoveTowardClosesPlayer,0.5f,false);
	}
}

void AEnemy::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (IsMovingOnBoard()) TickBoardMove(DeltaTime);
}

// Sonido "Mover - Pieza enemiga": suena cuando la pieza llega a su casilla final
static void PlayEnemyArrivalSound(AEnemy* Enemy)
{
	if (!Enemy) return;
	if (UGameInstance* GI = Enemy->GetGameInstance())
	{
		if (UAudioManager* AM = GI->GetSubsystem<UAudioManager>())
		{
			AM->PlayTrigger(EEgnisAudioTrigger::EnemyMove, nullptr, Enemy);
		}
	}
}

void AEnemy::MoveAlongTiles(const TArray<FTileCoord>& Tiles)
{
	MovePoints.Reset();
	MoveDurations.Reset();
	MoveSegment = 0;
	MoveElapsed = 0.f;

	if (SecondsPerTile <= 0.f || Tiles.Num() < 2 || !Board)
	{
		SnapToCurrentTile();
		if (Tiles.Num() >= 2) PlayEnemyArrivalSound(this); // salto instantaneo: no hay animacion, suena igual
		return;
	}

	MovePoints.Add(GetActorLocation()); //sale de donde se ve ahora
	for (int32 i = 1; i < Tiles.Num(); ++i)
	{
		MovePoints.Add(GetStandLocationForTile(Tiles[i]));
		//un paso en diagonal tarda lo mismo que uno recto
		const int32 Dist = FMath::Max(FMath::Abs(Tiles[i].X - Tiles[i - 1].X), FMath::Abs(Tiles[i].Y - Tiles[i - 1].Y));
		MoveDurations.Add(SecondsPerTile * FMath::Max(1, Dist));
	}
	UE_LOG(LogTemp, Log, TEXT("[EnemyMove] %s anda %d tramos (%.2f s)."), *GetName(), MoveDurations.Num(), GetMoveSecondsLeft());
}

float AEnemy::GetMoveSecondsLeft() const
{
	float Left = -MoveElapsed;
	for (int32 i = MoveSegment; i < MoveDurations.Num(); ++i)
	{
		Left += MoveDurations[i];
	}
	return FMath::Max(0.f, Left);
}

void AEnemy::TickBoardMove(float DeltaTime)
{
	MoveElapsed += DeltaTime;
	while (MoveDurations.IsValidIndex(MoveSegment) && MoveElapsed >= MoveDurations[MoveSegment])
	{
		MoveElapsed -= MoveDurations[MoveSegment];
		++MoveSegment;
	}

	if (!MoveDurations.IsValidIndex(MoveSegment))
	{
		MovePoints.Reset();
		MoveDurations.Reset();
		SnapToCurrentTile();
		PlayEnemyArrivalSound(this);
		OnEnemyArrived();
		return;
	}

	const float Alpha = MoveElapsed / MoveDurations[MoveSegment];
	FVector Pos = FMath::Lerp(MovePoints[MoveSegment], MovePoints[MoveSegment + 1], Alpha);
	Pos.Z += HopHeight * FMath::Sin(Alpha * PI);
	SetActorLocation(Pos);
}

int32 AEnemy::GetMoveRange() const
{
	return UEgnisCombatLibrary::GetSlowedRange(this, MoveRange + EnvMoveRangeBonus);
}

int32 AEnemy::GetAttackRange() const
{
	return UCombatEnvironmentSubsystem::ApplyRangePenalty(this, AttackRange);
}

void AEnemy::MoveTowardClosesPlayer()
{
	if (!Board)
	{
		return;
	}

	if (!UEgnisCombatLibrary::CanMove(this))
	{
		UE_LOG(LogTemp, Log, TEXT("[%s] Paralizado: no se mueve."), *GetName());
		return;
	}
	
	ACharacterBase* Target = FindClosestPlayer();
	if (!Target)
	{
		UE_LOG(LogTemp, Warning, TEXT("[%s] MoveTowardClosestPlayer_2Tiles: No player found"), *GetName());
		return;
	}

	const FTileCoord Start = CurrentTile;
	const FTileCoord Goal = Target->CurrentTile;

	// Candidatas: 4 direcciones rectas + 4 diagonales (si bCanMoveDiagonally)
	const FIntPoint AllDirs[8] = {
		FIntPoint( 1,  0), // derecha
		FIntPoint(-1,  0), // izquierda
		FIntPoint( 0,  1), // arriba
		FIntPoint( 0, -1), // abajo
		FIntPoint( 1,  1), // diagonales
		FIntPoint( 1, -1),
		FIntPoint(-1,  1),
		FIntPoint(-1, -1)
	};
	const TArrayView<const FIntPoint> Dirs(AllDirs, bCanMoveDiagonally ? 8 : 4);

	bool bFoundDir = false;
	FIntPoint BestDir (0,0);
	int32 BestDist = ManhattanDistance(Start,Goal);

	// 1) Elegir dirección óptima (según la casilla final tras 2 pasos)
	
	// Ralentizado: con la mitad del movimiento (minimo 1) solo da un paso
	const bool bTwoSteps = UEgnisCombatLibrary::GetSlowedRange(this, 2) >= 2;
	for (const FIntPoint& Dir : Dirs)
	{
		const FTileCoord Step1(Start.X + Dir.X, Start.Y + Dir.Y);
		const FTileCoord Step2(Start.X + 2 * Dir.X, Start.Y + 2 * Dir.Y);

		//Debe poder dar 2 pasos
		if (!Board->IsInside(Step1) || (bTwoSteps && !Board->IsInside(Step2)))
		{
			continue;
		}

		//Deben de estar libres los 2 pasos
		if (Board->IsTileOccupied(Step1) || (bTwoSteps && Board->IsTileOccupied(Step2)))
		{
			continue;
		}

		const int32 DistToGoal = ManhattanDistance(bTwoSteps ? Step2 : Step1, Goal);
		if (DistToGoal < BestDist)
		{
			BestDist = DistToGoal;
			BestDir = Dir;
			bFoundDir = true;
		}
	}
	if (!bFoundDir)
	{
		UE_LOG(LogTemp, Log, TEXT("[%s] No tenemos camino valido  o no nos acercar al enemigo."), *GetName());
		return;
	}

	//Ejecutar Paso 1
	const FTileCoord FirstStep(Start.X + BestDir.X, Start.Y + BestDir.Y);

	if (!SetCurrentTile(FirstStep))
	{
		UE_LOG(LogTemp, Log, TEXT("[%s] Failed to move to Step1."), *GetName());
		return;
	}
	
	if (!IsValid(this)) return; // murio al pisar fuego

	MoveAlongTiles({ Start, CurrentTile });

	if (!bTwoSteps)
	{
		UE_LOG(LogTemp, Log, TEXT("[Ralentizado] %s: se mueve 1 casilla a (%d,%d)."),
			*GetName(), CurrentTile.X, CurrentTile.Y);
		if (UAudioManager* AM = GetGameInstance()->GetSubsystem<UAudioManager>())
			AM->PlayTrigger(EEgnisAudioTrigger::EnemyMove, nullptr, this);
		return;
	}
	
	//Re-comprobar y ejecutar paso 2 (MISMA dirección del origen)
	const FTileCoord SecondStep(Start.X + 2 * BestDir.X, Start.Y + 2 * BestDir.Y);


	// SecondStep está definido respecto al Start (origen), por la regla de “misma dirección originaria”
	if (!Board->IsInside(SecondStep) || Board->IsTileOccupied(SecondStep))
	{
		UE_LOG(LogTemp, Log, TEXT("[%s] Step2 blocked after Step1. Stops at (%d,%d)."),
			*GetName(), CurrentTile.X, CurrentTile.Y);

		MoveAlongTiles({ Start, CurrentTile });
		if (UAudioManager* AM = GetGameInstance()->GetSubsystem<UAudioManager>()) 
			AM->PlayTrigger(EEgnisAudioTrigger::EnemyMove, nullptr, this);
		return;
	}
	if (!SetCurrentTile(SecondStep))
	{
		UE_LOG(LogTemp, Log, TEXT("[%s] Failed to move to Step2. Stops at (%d,%d)."),
			*GetName(), CurrentTile.X, CurrentTile.Y);

		MoveAlongTiles({ Start, CurrentTile });
		if (UAudioManager* AM = GetGameInstance()->GetSubsystem<UAudioManager>()) 
			AM->PlayTrigger(EEgnisAudioTrigger::EnemyMove, nullptr, this);
		return;
	}

	if (!IsValid(this)) return; // murio al pisar fuego
	
	MoveAlongTiles({ Start, CurrentTile });

	UE_LOG(LogTemp, Log, TEXT("[%s] Moved 2 tiles straight to (%d,%d) towards player (%d,%d)."),
		*GetName(), CurrentTile.X, CurrentTile.Y, Goal.X, Goal.Y);
	if (UAudioManager* AM = GetGameInstance()->GetSubsystem<UAudioManager>()) 
		AM->PlayTrigger(EEgnisAudioTrigger::EnemyMove, nullptr, this);
}

void AEnemy::MakeAction()
{
	if (!ArchetypeData)
	{
		UE_LOG(LogTemp, Warning, TEXT("[%s] MakeAction: ArchetypeData is null."), *GetName());
		return;
	}

	// Aturdido: no puede hacer acciones
	if (!UEgnisCombatLibrary::CanAct(this))
	{
		UE_LOG(LogTemp, Log, TEXT("[%s] Aturdido, no actua."), *GetName());
		return;
	}
	
	ACharacterBase* Target = nullptr;
	int32 Range = 0;
	//Intentar curar si tiene Heal
	if (const UActionDataAsset* HealAction = GetActionById(EActionId::Heal))
	{
		Target = FindBestTarget(HealAction->Range, 1, 1);
		Range = HealAction->Range;
	}

	if (Target)
	{
		UE_LOG(LogTemp, Log, TEXT("[%s] Heal -> %s (Range=%d) Amount=%.1f"),
		*GetName(), *Target->GetName(), Range, HealAmount);

		if (UAbilitySystemComponent* TargetASC = Target->GetAbilitySystemComponent())
		{
			if (HealEffect)
			{
				FGameplayEffectContextHandle Context = TargetASC->MakeEffectContext();
				FGameplayEffectSpecHandle Spec = TargetASC->MakeOutgoingSpec(HealEffect, 1.f, Context);
				if (Spec.IsValid())
				{
					Spec.Data->SetSetByCallerMagnitude(TAG_Data_Damage, HealAmount);
					TargetASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
				}
			}
		}
		return;
	}

	// Si no cura, ataca
	const UActionDataAsset* AttackAction = GetActionById(EActionId::Attack);
	if (!AttackAction)
	{
		UE_LOG(LogTemp, Warning, TEXT("[%s] MakeAction: No Attack action available."), *GetName());
		return;
	}

	Target = FindBestTarget(AttackAction->Range, 2, 0);
	Range = AttackAction->Range;

	if (Target)
	{
		UE_LOG(LogTemp, Log, TEXT("[%s] Attack -> %s (Range=%d) Damage=%.1f"),
		*GetName(), *Target->GetName(), Range, AttackDamage);

		if (UAbilitySystemComponent* TargetASC = Target->GetAbilitySystemComponent())
		{
			if (AttackEffect)
			{
				FGameplayEffectContextHandle Context = TargetASC->MakeEffectContext();
				Context.AddInstigator(this, this);
				FGameplayEffectSpecHandle Spec = TargetASC->MakeOutgoingSpec(AttackEffect, 1.f, Context);
				if (Spec.IsValid())
				{
					Spec.Data->SetSetByCallerMagnitude(TAG_Data_Damage, 
						-UEgnisCombatLibrary::CalculateDamage(this, Target, AttackDamage));
					TargetASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
				}
			}
		}
		if (UAudioManager* AM = GetGameInstance()->GetSubsystem<UAudioManager>()) 
			AM->PlayTrigger(EEgnisAudioTrigger::EnemyAttack, nullptr, this);
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[%s] MakeAction: No valid heal/attack targets in range."), *GetName());
}


ACharacterBase* AEnemy::FindClosestPlayer() const
{
	if (ACharacterBase* Attracted = UEnemyCombatLibrary::GetSpiritAttractionTarget(this, false))
	{
		UE_LOG(LogTemp, Log, TEXT("[Atraccion] %s persigue a %s"), *GetName(), *Attracted->GetName());
		return Attracted;
	}
	
	if (ACharacterBase* Raged = UEgnisCombatLibrary::GetRageTarget(this); Raged && Raged->GetTeam() == 0)
	{
		UE_LOG(LogTemp, Log, TEXT("[Ira] %s persigue a %s"), *GetName(), *Raged->GetName());
		return Raged;
	}
	
	TArray<AActor*> Found;
	UGameplayStatics::GetAllActorsOfClass(GetWorld(), ACharacterBase::StaticClass(), Found);

	ACharacterBase* Best = nullptr;
	int32 BestDist = TNumericLimits<int32>::Max();

	for (AActor* Actor : Found)
	{
		ACharacterBase* Target = Cast<ACharacterBase>(Actor);
		if (!Target) continue;
		if (Target == this) continue;

		if (Target->GetTeam() != 0) continue;
		
		// Perfumar: un enemigo poseido ignora al perfumado
		if (UEnemyCombatLibrary::IsPerfumeIgnored(this, Target)) continue;

		const int32 Dist = ManhattanDistance(Target->CurrentTile, CurrentTile);
		if (Dist < BestDist)
		{
			BestDist = Dist;
			Best = Target;
		}
	}

	return Best;
}

int32 AEnemy::ManhattanDistance(const FTileCoord& A, const FTileCoord& B)
{
	return FMath::Abs(A.X - B.X) + FMath::Abs(A.Y - B.Y);
}

ACharacterBase* AEnemy::FindBestTarget(int32 _Range, int32 _BestRatio, int32 _Team)
{
	
	if (_Team == 0)
	{
		if (ACharacterBase* Provoker = UEnemyCombatLibrary::GetSpiritAttractionTarget(this, false))
		{
			if (ManhattanDistance(CurrentTile, Provoker->CurrentTile) <= _Range)
			{
				UE_LOG(LogTemp, Log, TEXT("[Atraccion] %s ataca a %s"), *GetName(), *Provoker->GetName());
				return Provoker;
			}
			// Provocado y fuera de alcance: no ataca a nadie mas, solo se acerca (FindClosestPlayer)
			return nullptr;
		}
		
		if (ACharacterBase* Raged = UEgnisCombatLibrary::GetRageTarget(this); Raged && Raged->GetTeam() == 0)
		{
			UE_LOG(LogTemp, Log, TEXT("[Ira] %s solo puede atacar a %s"), *GetName(), *Raged->GetName());
			return ManhattanDistance(CurrentTile, Raged->CurrentTile) <= _Range ? Raged : nullptr;
		}
	}
	
	auto HealthRatio = [](const ACharacterBase* Unit) -> float
	{
		if (!Unit)
		{
			return 1.0f;
		}
		if (Unit->GetMaxHealth() <= 0.f)
		{
			return 1.0f;
		}
		return Unit->GetCurrentHealth() / Unit->GetMaxHealth();
	};

	ACharacterBase* BestTarget = nullptr;
	float BestRatio = _BestRatio; // se establece a 1 para que busque por debajo (curar) o cualquiera <= 1 mejora (atacar)
	int32 BestDist = TNumericLimits<int32>::Max();

	TArray<AActor*> Found;
	UGameplayStatics::GetAllActorsOfClass(GetWorld(), ACharacterBase::StaticClass(), Found);

	for (AActor* A : Found)
	{
		ACharacterBase* Char = Cast<ACharacterBase>(A);
		if (!Char)
		{
			continue;
		}
		
		// Perfumar: no ataca a quien lo perfumo
		if (_Team == 0 && UEnemyCombatLibrary::IsPerfumeIgnored(this, Char)) continue;

		// Solo un team
		if (Char->GetTeam() != _Team)
		{
			continue;
		}
		
		// Perfumar: un enemigo poseido ignora al perfumado
		if (_Team == 0 && UEnemyCombatLibrary::IsPerfumeIgnored(this, Char))
		{
			continue;
		}

		const int32 Dist = ManhattanDistance(CurrentTile, Char->CurrentTile);
		if (Dist > _Range)
		{
			continue;
		}

		const float Ratio = HealthRatio(Char);

		// Atacar/curar al que menos vida tenga. Empate -> más cercano.
		const bool bBetter =
			(Ratio < BestRatio) ||
			(FMath::IsNearlyEqual(Ratio, BestRatio) && Dist < BestDist);

		if (bBetter)
		{
			BestRatio = Ratio;
			BestDist = Dist;
			BestTarget = Char;
		}
	}

	return BestTarget;
}

const UActionDataAsset* AEnemy::GetActionById(EActionId ActionId) const
{
	if (!ArchetypeData)
	{
		return nullptr;
	}

	for (const UActionDataAsset* Action : ArchetypeData->Actions)
	{
		if (Action && Action->ActionId == ActionId)
		{
			return Action;
		}
	}
	return nullptr;
}


bool AEnemy::ApplyStatsFromTable()
{
	if (StatsRow.IsNull())
	{
		UE_LOG(LogTemp, Log, TEXT("[Enemy] %s no tiene fila de estadisticas: usa sus valores por defecto."), *GetName());
		return false;
	}

	const FEnemyStatsRow* Row = StatsRow.GetRow<FEnemyStatsRow>(TEXT("AEnemy::ApplyStatsFromTable"));
	if (!Row)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Enemy] %s: no se encuentra la fila '%s' en la tabla."), *GetName(), *StatsRow.RowName.ToString());
		return false;
	}

	//Redondea hacia arriba en caso de modificar datos
	auto RoundUp = [](float Value) { return FMath::Max(0, FMath::CeilToInt(Value - KINDA_SMALL_NUMBER)); };

	MaxHealth = Row->Life;
	Health = Row->Life;
	Power = Row->Power;
	AttackDamage = Row->Power; //ataque actualizado con el poder de la tabla
	MoveRange = RoundUp(Row->Speed);
	AttackRange = RoundUp(Row->Range);

	UE_LOG(LogTemp, Log, TEXT("[Enemy] %s = %s -> vida %.0f, poder %.1f, movimiento %d, ataque %d"),
		*GetName(), *StatsRow.RowName.ToString(), MaxHealth, Power, MoveRange, AttackRange);
	return true;
}

void AEnemy::AddDamageBuff(float Percent, int32 Turns, bool bAppliedDuringOwnTurn)
{
	if (Percent <= 0.f || Turns <= 0)
	{
		return;
	}

	const float CurrentPercent = DamageBuffTurnsLeft > 0 ? DamageBuffPercent : 0.f;
	DamageBuffPercent = FMath::Max(CurrentPercent, Percent);
	DamageBuffTurnsLeft = FMath::Max(DamageBuffTurnsLeft, Turns);
	bSkipNextBuffDecrement = bAppliedDuringOwnTurn;

	UE_LOG(LogTemp, Log, TEXT("[EnemyCombat] %s recibe bufo de +%.0f%% de daño durante %d turno(s)."),
		*GetName(), DamageBuffPercent, DamageBuffTurnsLeft);
}

void AEnemy::OnOwnTurnFinished()
{
	if (DamageBuffTurnsLeft <= 0)
	{
		return;
	}
	if (bSkipNextBuffDecrement)
	{
		bSkipNextBuffDecrement = false;
		return;
	}

	--DamageBuffTurnsLeft;
	if (DamageBuffTurnsLeft == 0)
	{
		DamageBuffPercent = 0.f;
		UE_LOG(LogTemp, Log, TEXT("[EnemyCombat] A %s se le acaba el bufo de daño."), *GetName());
	}
}

void AEnemy::NotifyAction(EEnemyActionType Action, ACharacterBase* Target, float Amount)
{
	ACharacterBase* SafeTarget = IsValid(Target) ? Target : nullptr;
	OnEnemyAction(Action, SafeTarget, Amount);
	OnActionDone.Broadcast(this, Action, SafeTarget, Amount);
}

void AEnemy::NotifyMoved(const FTileCoord& From, const FTileCoord& To, int32 Steps)
{
	OnEnemyMoved(From, To, Steps);
	OnMovedDone.Broadcast(this, From, To, Steps);
}

UFMODEvent* AEnemy::GetAttackSoundEvent() const
{
	return AttackSound;
}

float AEnemy::GetAudioPitch() const
{
	return PitchModifier;
}