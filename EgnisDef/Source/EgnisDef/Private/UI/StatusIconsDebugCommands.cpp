#include "Characters/CharacterBase.h"
#include "Characters/Enemy.h"
#include "Characters/EnemyCombatLibrary.h"
#include "Components/StatusEffectComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "TimerManager.h"

namespace
{
	void ApplyTestStatuses(UWorld* World)
	{
		int32 Count = 0;
		for (TActorIterator<ACharacterBase> It(World); It; ++It)
		{
			if (!It->StatusComp)
			{
				continue;
			}
			It->StatusComp->ApplyStatus(EStatusType::Status_Burn, 3);
			It->StatusComp->ApplyStatus(EStatusType::Status_Weakened, 2);
			It->StatusComp->ApplyStatus(EStatusType::Status_Bleed, 1);
			if (AEnemy* Enemy = Cast<AEnemy>(*It))
			{
				UEnemyCombatLibrary::EnemyShield(Enemy, Enemy);
			}
			++Count;
		}
		UE_LOG(LogTemp, Log, TEXT("[StatusIcons] estados de prueba en %d personajes."), Count);
	}
}

FAutoConsoleCommandWithWorldAndArgs CmdStatusIconsTest(
	TEXT("Egnis.StatusIcons.Test"),
	TEXT("Egnis.StatusIcons.Test [segundos=0]: tras esos segundos aplica Quemadura 3, Debilidad 2, Sangrado 1 a todos los personajes, y escudo a los enemigos, para ver sus iconos."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World)
		{
			return;
		}
		const float Delay = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 0.f;
		if (Delay <= 0.f)
		{
			ApplyTestStatuses(World);
			return;
		}
		FTimerHandle Handle;
		TWeakObjectPtr<UWorld> WeakWorld = World;
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([WeakWorld]()
		{
			if (WeakWorld.IsValid())
			{
				ApplyTestStatuses(WeakWorld.Get());
			}
		}), Delay, false);
	}));
