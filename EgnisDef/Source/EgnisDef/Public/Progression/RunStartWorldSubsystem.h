#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RunStartWorldSubsystem.generated.h"

// Al cargar el menú principal (Project Settings > Egnis > Recompensas > Run > Main Menu Level) pide una run nueva:
// así el botón Jugar siempre empieza partida con el Starting Loadout, aunque se volviera al menú con una run a medias
UCLASS()
class EGNISDEF_API URunStartWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
};
