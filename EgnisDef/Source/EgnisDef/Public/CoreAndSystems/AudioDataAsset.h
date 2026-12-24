#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "CoreAndSystems/AudioTriggers.h"
#include "GameplayTagContainer.h"
#include "Components/StatusEffectTypes.h"
#include "Map/MapTypes.h"
#include "AudioDataAsset.generated.h"

class UFMODEvent;

// Una regla de musica: cuando ocurre el momento Trigger, el parametro global de FMOD "Parameter" pasa a valer Value.
USTRUCT(BlueprintType)
struct FEgnisMusicParameterRule
{
	GENERATED_BODY()

	// Momento del juego que activa la regla
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	EEgnisAudioTrigger Trigger = EEgnisAudioTrigger::CombatStart;

	// Nombre exacto del parametro GLOBAL en FMOD Studio
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	FName Parameter;

	// Valor que se le da
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	float Value = 1.0f;
};

UCLASS(BlueprintType)
class EGNISDEF_API UAudioDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	
	// ───────────────────────────── FMOD ─────────────────────────────
#pragma region FMOD
	
	// Tabla general: que evento FMOD suena en cada momento del juego (ver EEgnisAudioTrigger).
	// Una fila vacia = ese momento no suena (o usa el sonido antiguo de los arrays de abajo, si lo tiene).
	// Las filas se crean solas, solo hay que elegir el evento FMOD de cada una.
	// TODO: antigua tabla general; los momentos viven ahora en las tablas por seccion de abajo. Se conserva (oculta) solo para migrar los datos ya guardados
	UPROPERTY()
	TMap<EEgnisAudioTrigger, TObjectPtr<UFMODEvent>> TriggerEvents;

	// Momentos del juego repartidos por secciones. Fila vacia = ese momento no suena.
	// Las filas se crean solas; cada momento esta en la tabla de su seccion (ver GetTriggerMap en el .cpp).
	UPROPERTY(EditAnywhere, EditFixedSize, BlueprintReadOnly, Category = "1 Momentos|1 Interfaz y tablero")
	TMap<EEgnisAudioTrigger, TObjectPtr<UFMODEvent>> BoardUIEvents;

	UPROPERTY(EditAnywhere, EditFixedSize, BlueprintReadOnly, Category = "1 Momentos|2 Cartas")
	TMap<EEgnisAudioTrigger, TObjectPtr<UFMODEvent>> CardEvents;

	UPROPERTY(EditAnywhere, EditFixedSize, BlueprintReadOnly, Category = "1 Momentos|3 Combate")
	TMap<EEgnisAudioTrigger, TObjectPtr<UFMODEvent>> CombatEvents;

	// Escudos: se aplica (de cualquier origen), bloquea el golpe entero y se rompe
	UPROPERTY(EditAnywhere, EditFixedSize, BlueprintReadOnly, Category = "1 Momentos|4 Escudos")
	TMap<EEgnisAudioTrigger, TObjectPtr<UFMODEvent>> ShieldEvents;

	// Temporizador del combate: poco tiempo y cambios de nivel (4 niveles de 25%)
	UPROPERTY(EditAnywhere, EditFixedSize, BlueprintReadOnly, Category = "1 Momentos|5 Temporizador")
	TMap<EEgnisAudioTrigger, TObjectPtr<UFMODEvent>> TimerEvents;

	UPROPERTY(EditAnywhere, EditFixedSize, BlueprintReadOnly, Category = "1 Momentos|6 Mapa")
	TMap<EEgnisAudioTrigger, TObjectPtr<UFMODEvent>> MapEvents;

	UPROPERTY(EditAnywhere, EditFixedSize, BlueprintReadOnly, Category = "1 Momentos|7 Dialogo")
	TMap<EEgnisAudioTrigger, TObjectPtr<UFMODEvent>> DialogueEvents;

	UPROPERTY(EditAnywhere, EditFixedSize, BlueprintReadOnly, Category = "1 Momentos|8 Entornos")
	TMap<EEgnisAudioTrigger, TObjectPtr<UFMODEvent>> EnvironmentEvents;
	
	// Sonido de culto: suena ademas del sonido base de la carta. Una fila por culto.
	// Las cartas grises no tienen culto, asi que solo suenan con el base.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "2 Capas extra")
	TMap<FGameplayTag, TObjectPtr<UFMODEvent>> CultEvents;
	
	// Sonido de cada estado alterado: suena ademas del general "Estado - Aplicado". Una fila por estado.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "2 Capas extra")
	TMap<EStatusType, TObjectPtr<UFMODEvent>> StatusEvents;
	
	// Sonido por tipo de nodo del mapa: suena ademas del general "Mapa - Elegir nodo". Una fila por tipo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "2 Capas extra")
	TMap<EMapNodeType, TObjectPtr<UFMODEvent>> NodeTypeEvents;

	// Sonidos que se lanzan desde la columna AudioCue del Excel de dialogos: nombre del cue -> evento.
	// Las filas NO se crean solas: se añaden a mano con el nombre exacto que diseño escribe en el Excel.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "2 Capas extra")
	TMap<FName, TObjectPtr<UFMODEvent>> DialogueCueEvents;

	// Segundos entre un sonido de "robar carta" y el siguiente cuando se roban varias a la vez. 0 = suenan todos juntos.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "1 Momentos|1 Interfaz y tablero", meta = (ClampMin = "0"))
	float DrawCardStagger = 0.08f;

	// Cuando el tiempo restante del combate baja de este valor (0 a 1) suena "Combate - Poco tiempo". 0 = nunca.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "1 Momentos|5 Temporizador", meta = (ClampMin = "0", ClampMax = "1"))
	float LowTimeRatio = 0.2f;
	
	// Evento de la musica del juego. Se arranca una sola vez y se controla con parametros globales de FMOD.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3 Musica")
	TObjectPtr<UFMODEvent> MusicEvent;

	// Evento del ambiente (por ejemplo Ambience_Zones). Se arranca una sola vez, junto a la musica, y se controla
	// con parametros globales de FMOD (MapZone y TimeRemaining). Vacio = no suena ambiente.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3 Musica")
	TObjectPtr<UFMODEvent> AmbienceEvent;

	// Cambios de parametros globales de FMOD que ocurren al lanzarse un momento (ver EEgnisAudioTrigger).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3 Musica")
	TArray<FEgnisMusicParameterRule> MusicRules;

	// Musica de victoria: valor que se manda a Map Node Type Parameter (y a los extra, es decir Type y AmbienceType) al ganar el combate.
	// Antes, audio tiene que crear en FMOD la etiqueta correspondiente al final de Type y AmbienceType (por ejemplo 7 = Victory).
	// -1 = desactivado (no se manda nada). Al abrir el mapa, la regla de "Mapa - Se abre" devuelve la musica del mapa.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3 Musica", meta = (ClampMin = "-1"))
	int32 VictoryMusicValue = -1;

	// Musica de derrota: igual que la de victoria, al perder el combate (por ejemplo 8 = Defeat). -1 = desactivado.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3 Musica", meta = (ClampMin = "-1"))
	int32 DefeatMusicValue = -1;

	// Parametro global que recibe la salud del equipo (0 = todos muertos, 1 = todos al maximo). Vacio = no se manda.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3 Musica|Combate")
	FName TeamHealthParameter;
	
	// Parametros globales extra de la musica vertical: nombre exacto del parametro GLOBAL en FMOD. Vacio = no se manda.
	// Vida restante de los enemigos (1 = al empezar el combate, 0 = todos muertos)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3 Musica|Combate")
	FName EnemyHealthParameter;

	// Numero de enemigos vivos
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3 Musica|Combate")
	FName EnemiesAliveParameter;

	// Numero de aliados vivos (las invocaciones no cuentan)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3 Musica|Combate")
	FName AlliesAliveParameter;

	// Tiempo restante del combate: 1 = completo, 0 = se acaba. Nunca pasa de 1 aunque haya tiempo extra
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3 Musica|Combate")
	FName TimeRemainingParameter;

	// 1 mientras haya un jefe vivo (Daewa o Ghol), 0 si no
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3 Musica|Combate")
	FName BossActiveParameter;

	// Zona del nodo elegido en el mapa: 0 primera, 1 segunda, 2 tercera
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3 Musica|Mapa")
	FName MapSectionParameter;

	// Tipo del nodo elegido: 0 Combate, 1 Jefe, 2 Campamento, 3 Evento, 4 Mision, 5 Tienda
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3 Musica|Mapa")
	FName MapNodeTypeParameter;
	
	// Otros parametros globales que reciben el mismo valor que MapNodeTypeParameter (por ejemplo, si FMOD usa dos parametros a la vez)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3 Musica|Mapa")
	TArray<FName> ExtraMapNodeTypeParameters;

	// Valor que se manda a Map Node Type Parameter (y a los extra) al elegir cada tipo de nodo en el mapa.
	// -1 = no se manda nada y la musica se queda como esta. Con el FMOD actual, MusicState: 0 Map, 1 Combat, 2 Event.
	// Las filas se crean solas: Combate y Jefe = 1, Evento = 2 y el resto -1.
	UPROPERTY(EditAnywhere, EditFixedSize, BlueprintReadOnly, Category = "3 Musica|Mapa")
	TMap<EMapNodeType, int32> NodeTypeMusicValues;

	// Dificultad (numero) del nodo elegido
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "3 Musica|Mapa")
	FName MapDifficultyParameter;
	
	virtual void PostInitProperties() override;
	virtual void PostLoad() override;

	// Anade a TriggerEvents una fila vacia por cada momento del enum que aun no la tenga
	void FillMissingTriggers();

	// Evento FMOD asignado a ese momento (nullptr si la fila esta vacia)
	UFMODEvent* GetTriggerEvent(EEgnisAudioTrigger Trigger) const;

	// Tabla de la seccion a la que pertenece el momento
	TMap<EEgnisAudioTrigger, TObjectPtr<UFMODEvent>>& GetTriggerMap(EEgnisAudioTrigger Trigger);
	const TMap<EEgnisAudioTrigger, TObjectPtr<UFMODEvent>>& GetTriggerMap(EEgnisAudioTrigger Trigger) const;

#pragma endregion FMOD
	
	//  ────────────────── Sonidos antiguos (USoundBase por indice) ──────────────────
	// Siguen funcionando como respaldo mientras un momento no tenga evento FMOD asignado.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SFX|Attack")
	TArray<TObjectPtr<USoundBase>> AttackSounds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SFX|UI")
	TArray<TObjectPtr<USoundBase>> HoverSounds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SFX|UI")
	TArray<TObjectPtr<USoundBase>> SelectCardSounds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SFX|UI")
	TArray<TObjectPtr<USoundBase>> DrawCardSounds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SFX|Movement")
	TArray<TObjectPtr<USoundBase>> ElevateSounds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SFX|Movement")
	TArray<TObjectPtr<USoundBase>> LandSounds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SFX|Spells")
	TArray<TObjectPtr<USoundBase>> DoruSpellSounds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SFX|Spells")
	TArray<TObjectPtr<USoundBase>> EgnisSpellSounds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SFX|Spells")
	TArray<TObjectPtr<USoundBase>> MenSpellSounds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SFX|Spells")
	TArray<TObjectPtr<USoundBase>> WersSpellSounds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	TArray<TObjectPtr<USoundBase>> MusicTracks;
};