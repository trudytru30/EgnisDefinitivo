#include "Progression/RunStartWorldSubsystem.h"

#include "Engine/World.h"
#include "Progression/EgnisRewardSettings.h"
#include "Progression/RewardManager.h"

bool URunStartWorldSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void URunStartWorldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	const TSoftObjectPtr<UWorld>& MainMenu = GetDefault<UEgnisRewardSettings>()->MainMenuLevel;
	if (MainMenu.IsNull())
	{
		return;
	}

	// En PIE el paquete lleva el prefijo UEDPIE_N_: se compara sin él
	const FString MenuPackage = MainMenu.ToSoftObjectPath().GetLongPackageName();
	const FString WorldPackage = UWorld::RemovePIEPrefix(InWorld.GetOutermost()->GetName());
	if (WorldPackage == MenuPackage)
	{
		URewardManager::RequestNewRun();
	}
}
