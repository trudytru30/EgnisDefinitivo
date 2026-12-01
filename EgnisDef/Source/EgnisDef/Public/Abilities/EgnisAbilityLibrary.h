#pragma once

#include "CoreMinimal.h"
#include "CoreAndSystems/Board.h"
#include "GameplayTagContainer.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "EgnisAbilityLibrary.generated.h"

class AAlly;
class ACharacterBase;
class UBaseCard;
class UDeckManager;
class UGameplayEffect;
class UHeroDataAsset;

UCLASS()
class EGNISDEF_API UEgnisAbilityLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Abilities|Events", meta = (AutoCreateRefTerm = "InstigatorTags", AdvancedDisplay = "Instigator,Target,Magnitude,OptionalObject,InstigatorTags"))
	static void SendEvent(AActor* Receiver, FGameplayTag EventTag, AActor* Instigator, AActor* Target,
		float Magnitude, const UObject* OptionalObject, const FGameplayTagContainer& InstigatorTags);

	UFUNCTION(BlueprintCallable, Category = "Abilities|Events", meta = (WorldContext = "WorldContextObject", AdvancedDisplay = "Instigator,Target,Magnitude,Excluded"))
	static void SendEventToAllCharacters(const UObject* WorldContextObject, FGameplayTag EventTag, AActor* Instigator = nullptr,
		AActor* Target = nullptr, float Magnitude = 0.f, const AActor* Excluded = nullptr);

	UFUNCTION(BlueprintPure, Category = "Abilities|Rules")
	static bool HasRule(const AActor* Actor, FGameplayTag RuleTag);

	UFUNCTION(BlueprintPure, Category = "Abilities|Cards", meta = (WorldContext = "WorldContextObject"))
	static UDeckManager* GetDeckManager(const UObject* WorldContextObject);

	UFUNCTION(BlueprintPure, Category = "Abilities|Cards", meta = (WorldContext = "WorldContextObject"))
	static UBaseCard* GetCardInPlay(const UObject* WorldContextObject);

	UFUNCTION(BlueprintPure, Category = "Abilities|UI")
	static FText GetEnergyText(const AAlly* Ally);

	UFUNCTION(BlueprintPure, Category = "Abilities|Combat")
	static bool AreEnemies(AActor* A, AActor* B);

	UFUNCTION(BlueprintCallable, Category = "Abilities|Combat")
	static void DealDamage(ACharacterBase* Source, ACharacterBase* Target, TSubclassOf<UGameplayEffect> DamageEffect, float Amount);

	UFUNCTION(BlueprintCallable, Category = "Abilities|Combat", meta = (ToolTip = "Da escudo a Target durante un turno: caduca al empezar el siguiente turno de Target"))
	static void GrantShield(ACharacterBase* Source, ACharacterBase* Target, TSubclassOf<UGameplayEffect> ShieldEffect, float Amount);

	UFUNCTION(BlueprintCallable, Category = "Abilities|Combat")
	static AAlly* SpawnSummon(ACharacterBase* SummonOwner, TSubclassOf<AAlly> SummonClass, UHeroDataAsset* SummonData, FTileCoord Tile, float Health);

	UFUNCTION(BlueprintCallable, Category = "Abilities|Board")
	static TArray<ACharacterBase*> GetCharactersAround(ABoard* Board, FTileCoord Center, int32 Radius);

	UFUNCTION(BlueprintCallable, Category = "Abilities|Board")
	static TArray<ACharacterBase*> GetEnemiesBesideTarget(ACharacterBase* Source, ACharacterBase* Target);

	UFUNCTION(BlueprintCallable, Category = "Abilities|Board")
	static TArray<ACharacterBase*> GetSeedingTargets(ACharacterBase* Caster, bool bAllies);

	UFUNCTION(BlueprintCallable, Category = "Abilities|Status")
	static void SetBurnDamageTaken(ACharacterBase* Character, float Damage);

	UFUNCTION(BlueprintPure, Category = "Abilities|Effects")
	static int32 GetEffectStackLimit(TSubclassOf<UGameplayEffect> Effect);

	// Dirección del último movimiento (de PreviousTile a CurrentTile) con pasos de -1, 0 o 1.
	// bStraight = fue en línea recta (fila, columna o diagonal)
	UFUNCTION(BlueprintPure, Category = "Abilities|Board")
	static FTileCoord GetLastMoveDirection(const ACharacterBase* Character, bool& bStraight);

	// Si Target está en la casilla de al lado de Source en esa dirección
	UFUNCTION(BlueprintPure, Category = "Abilities|Board")
	static bool IsNextInDirection(const ACharacterBase* Source, const ACharacterBase* Target, FTileCoord Direction);

	// Empuja a Target hasta Distance casillas en esa dirección; se para en la primera casilla ocupada o fuera del tablero.
	// Devuelve cuántas casillas se ha movido
	UFUNCTION(BlueprintCallable, Category = "Abilities|Board")
	static int32 PushInDirection(ACharacterBase* Target, FTileCoord Direction, int32 Distance);
};
