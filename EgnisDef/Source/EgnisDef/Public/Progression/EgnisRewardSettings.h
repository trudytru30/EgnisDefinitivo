#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Engine/World.h"
#include "Map/MapTypes.h"
#include "EgnisRewardSettings.generated.h"

class UBaseCard;
class UStartingLoadoutDataAsset;

//Que pasa con el nodo del mapa al perder el combate
UENUM(BlueprintType)
enum class EDefeatNodeRule : uint8
{
	RetrySameNode UMETA(DisplayName = "Repetir el mismo nodo"),
	ChooseAnyNode UMETA(DisplayName = "Repetirlo o elegir otro camino"),
	CompleteNode  UMETA(DisplayName = "Darlo por superado")
};

//Quien recibe heridas al perder (al ganar, siempre los que caen)
UENUM(BlueprintType)
enum class EDefeatWoundRule : uint8
{
	OnlyFallen   UMETA(DisplayName = "Solo los que caen"),
	RandomHeroes UMETA(DisplayName = "Heroes desplegados al azar")
};

//De que cultos salen las cartas (las comunes salen siempre)
UENUM(BlueprintType)
enum class ERewardCardPool : uint8
{
	RunHeroes      UMETA(DisplayName = "Cultos de los heroes de la run"),
	DeployedHeroes UMETA(DisplayName = "Cultos de los heroes desplegados"),
	AllCults       UMETA(DisplayName = "Todos los cultos")
};

//Que pasa con las cartas que ya estan en el mazo
UENUM(BlueprintType)
enum class ERewardDuplicateRule : uint8
{
	AddCopy      UMETA(DisplayName = "Anadir otra copia"),
	UpgradeOwned UMETA(DisplayName = "Mejorar la que ya se tiene"),
	ExcludeOwned UMETA(DisplayName = "No ofrecerlas")
};

//Llama y recompensas de combate (Project Settings > Egnis > Recompensas)
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Recompensas"))
class EGNISDEF_API UEgnisRewardSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UEgnisRewardSettings();

	//Llama

	//Llamas con las que empieza la run y tope al recuperarlas
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Llama", meta = (ClampMin = "1"))
	int32 MaxCampfire = 3;

	//Llamas que se pierden en cada derrota
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Llama", meta = (ClampMin = "0"))
	int32 FlamesLostOnDefeat = 1;

	//Nivel que se abre al acabar la run (menu, fin de partida...). Vacio = volver al mapa y reiniciarlo
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Llama", meta = (AllowedClasses = "/Script/Engine.World"))
	TSoftObjectPtr<UWorld> LevelAfterRunEnds;

	//Derrota

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Derrota")
	EDefeatNodeRule DefeatNodeRule = EDefeatNodeRule::RetrySameNode;

	//Si es false, los eventos y misiones perdidos se dan por hechos (repetirlos volveria a dar lo del dialogo)
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Derrota")
	bool bApplyNodeRuleToEvents = false;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Derrota")
	EDefeatWoundRule DefeatWoundRule = EDefeatWoundRule::OnlyFallen;

	//Cuantos heroes reciben una herida si se eligen al azar
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Derrota", meta = (ClampMin = "0", EditCondition = "DefeatWoundRule == EDefeatWoundRule::RandomHeroes"))
	int32 RandomWoundsMin = 1;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Derrota", meta = (ClampMin = "0", EditCondition = "DefeatWoundRule == EDefeatWoundRule::RandomHeroes"))
	int32 RandomWoundsMax = 4;

	//Vida entre combates (editable por diseño)

	//Si es false, cada combate empieza con la vida completa (como antes)
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Vida")
	bool bPersistHealthBetweenCombats = true;

	//Vida con la que vuelve un héroe que cayó en el combate anterior, como fracción de su máxima (0 = 1 de vida)
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Vida", meta = (ClampMin = "0", ClampMax = "1", EditCondition = "bPersistHealthBetweenCombats"))
	float FallenHeroHealthPercent = 0.f;
	
	//Si es true, al perder el combate la vida de todos vuelve a la que tenían al empezarlo (reintentar no castiga la vida; las heridas y la llama sí)
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Vida", meta = (EditCondition = "bPersistHealthBetweenCombats"))
	bool bRestoreHealthOnDefeat = true;

	//Vida que recuperan los héroes vivos al ganar un combate, como fracción de su máxima (0 = nada)
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Vida", meta = (ClampMin = "0", ClampMax = "1", EditCondition = "bPersistHealthBetweenCombats"))
	float HealOnVictoryPercent = 0.f;
	
	//Si es true, la acción Heal también puede curar a un héroe caído y hacerlo volver
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Vida", meta = (EditCondition = "bPersistHealthBetweenCombats"))
	bool bHealCanReviveFallen = true;
	
	//Si es true, Heal con randomCharacter (y choiceCharacter mientras no haya UI) solo elige entre héroes que han perdido vida
	//(los caídos cuentan solo si bHealCanReviveFallen está activo)
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Vida", meta = (EditCondition = "bPersistHealthBetweenCombats"))
	bool bHealRandomOnlyHurt = true;
	
	//Huesos: base al azar entre minimo y maximo

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Huesos", meta = (ClampMin = "0"))
	int32 VictoryBonesMin = 1500;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Huesos", meta = (ClampMin = "0"))
	int32 VictoryBonesMax = 2000;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Huesos", meta = (ClampMin = "0"))
	int32 DefeatBonesMin = 500;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Huesos", meta = (ClampMin = "0"))
	int32 DefeatBonesMax = 1000;

	//Tope del total con los extras incluidos (0 = sin tope)
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Huesos", meta = (ClampMin = "0"))
	int32 VictoryTotalLimit = 0;

	//Tope del total al perder (0 = sin tope)
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Huesos", meta = (ClampMin = "0"))
	int32 DefeatTotalLimit = 0;

	//Si es true, al perder tambien se dan los extras
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Huesos|Extras")
	bool bExtrasOnDefeat = false;

	//Extra por fichas vivas (no cuentan las invocaciones)
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Huesos|Extras", meta = (ClampMin = "1"))
	int32 HeroesForHighBonus = 4;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Huesos|Extras", meta = (ClampMin = "0"))
	int32 HeroesHighBonus = 500;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Huesos|Extras", meta = (ClampMin = "1"))
	int32 HeroesForLowBonus = 3;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Huesos|Extras", meta = (ClampMin = "0"))
	int32 HeroesLowBonus = 250;

	//Extra por tiempo: tienen que quedar MAS segundos que estos
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Huesos|Extras", meta = (ClampMin = "0"))
	float SecondsForHighBonus = 60.f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Huesos|Extras", meta = (ClampMin = "0"))
	int32 TimeHighBonus = 500;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Huesos|Extras", meta = (ClampMin = "0"))
	float SecondsForLowBonus = 30.f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Huesos|Extras", meta = (ClampMin = "0"))
	int32 TimeLowBonus = 250;

	//Cartas

	//Cuantas cartas se ofrecen (0 = ninguna)
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Cartas", meta = (ClampMin = "0"))
	int32 NumCardChoices = 3;

	//Si es true, al perder tambien se ofrecen cartas
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Cartas")
	bool bCardsOnDefeat = false;

	//Si se puede no elegir ninguna
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Cartas")
	bool bCanSkipCard = true;

	//Si es true, no se puede salir del combate sin elegir o saltar. Activar cuando este la pantalla final
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Cartas")
	bool bRequireCardDecision = false;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Cartas")
	ERewardCardPool CardPool = ERewardCardPool::RunHeroes;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Cartas")
	ERewardDuplicateRule DuplicateRule = ERewardDuplicateRule::AddCopy;

	//Carpeta de cartas de cada zona. Solo salen cartas de estas carpetas
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Cartas")
	TMap<EMapSection, FString> CardFolders;

	//Si es true, solo salen cartas de la zona del nodo y de las anteriores
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Cartas")
	bool bOnlyReachedZones = false;

	//Cartas que no pueden salir nunca
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Cartas")
	TArray<TSoftObjectPtr<UBaseCard>> ExcludedCards;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Cartas", meta = (ToolTip = "Ofrece una carta de cada color: una de cada culto de Project Settings > Egnis > Cartas (Cult Colors) y una comun. Si esta activado no se usan Num Card Choices ni Card Pool"))
	bool bOneCardPerColor = true;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Run", meta = (ToolTip = "Equipo inicial (personajes y cartas) con el que empieza una run nueva"))
	TSoftObjectPtr<UStartingLoadoutDataAsset> StartingLoadout;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Run", meta = (ToolTip = "Si se entra en el mapa sin ninguna run empezada, empieza una con Starting Loadout. Si su mazo esta vacio, se llena en el primer combate con el Initial Deck del BP_BattleSceneManager"))
	bool bStartRunOnMap = true;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Run", meta = (AllowedClasses = "/Script/Engine.World", ToolTip = "Menu principal. Al pasar por el, la siguiente entrada al mapa empieza una run nueva con Starting Loadout aunque hubiera una a medias"))
	TSoftObjectPtr<UWorld> MainMenuLevel;
};
