// Egnis.Camera.TopDown [instant] -> como la tecla E: pone o quita la vista cenital

#include "Camera/CameraComponent.h"
#include "Characters/BoardPlayerController.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"

namespace
{
	FAutoConsoleCommandWithWorldAndArgs CmdCameraTopDown(
		TEXT("Egnis.Camera.TopDown"), TEXT("Pone o quita la vista cenital, como la tecla E. Uso: Egnis.Camera.TopDown [instant]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ABoardPlayerController* Controller = World ? Cast<ABoardPlayerController>(World->GetFirstPlayerController()) : nullptr;
			if (!Controller)
			{
				return;
			}
			Controller->ToggleTopDownView(Args.Num() > 0 && Args[0].Equals(TEXT("instant"), ESearchCase::IgnoreCase));

			if (const UCameraComponent* Camera = Controller->GetPawn() ? Controller->GetPawn()->FindComponentByClass<UCameraComponent>() : nullptr)
			{
				UE_LOG(LogTemp, Log, TEXT("[Camera] rotacion %s, posicion %s"), *Camera->GetComponentRotation().ToString(), *Camera->GetComponentLocation().ToString());
			}
		}));
}
