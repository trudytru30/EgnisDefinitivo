#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "StatusIconsSubsystem.generated.h"

class AEnemy;
class UUserWidget;

// Pone los iconos de estado (UStatusIconsWidget) encima de cada enemigo y debajo de cada recuadro de héroe del HUD.
// Se configura en Project Settings > Egnis > Iconos de estado
UCLASS()
class EGNISDEF_API UStatusIconsSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void Scan();
	void AttachToEnemy(AEnemy* Enemy);
	void AttachToHeroSlot(UUserWidget* HeroSlot);

	TSet<TWeakObjectPtr<AActor>> HandledEnemies;
	TSet<TWeakObjectPtr<UUserWidget>> HandledSlots;
	FTimerHandle ScanTimer;
};
