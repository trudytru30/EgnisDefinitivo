#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "StatusIconsWidget.generated.h"

class ACharacterBase;
class UWrapBox;

// Fila de iconos con los estados alterados de un personaje y los turnos que les quedan.
// Se monta sola desde código: no necesita Blueprint (la añade UStatusIconsSubsystem)
UCLASS()
class EGNISDEF_API UStatusIconsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Status Icons")
	void SetCharacter(ACharacterBase* InCharacter);

	// El personaje se lee de una variable de otro widget (el recuadro de héroe), por si cambia
	void SetCharacterSource(UUserWidget* InSourceWidget, FName InVariable);

	void SetStyle(float InIconSize, int32 InFontSize, float InMaxWidth);

	// Antes de que se construya: las filas crecen hacia arriba desde el borde de abajo (encima de un enemigo)
	bool bAlignBottom = false;

	// Si los iconos reciben el ratón (para ver su explicación al pasar por encima)
	bool bInteractive = true;

	// Escudito con el número delante de los estados (0 = no se muestra)
	void SetShieldStyle(float InShieldSize, int32 InShieldFontSize);

	UFUNCTION(BlueprintCallable, Category = "Status Icons")
	void Refresh();

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	ACharacterBase* ResolveCharacter() const;
	void Rebuild(const TArray<struct FActiveStatus>& Statuses, int32 Shield);
	UWidget* MakeShieldEntry(int32 Shield);

	TWeakObjectPtr<ACharacterBase> Character;
	TWeakObjectPtr<UUserWidget> SourceWidget;
	FName SourceVariable;

	float IconSize = 26.f;
	int32 FontSize = 14;
	float MaxWidth = 180.f;
	float ShieldSize = 0.f;
	int32 ShieldFontSize = 16;

	UPROPERTY(Transient)
	TObjectPtr<UWrapBox> Row;

	FString Signature;
	FTimerHandle RefreshTimer;
};
