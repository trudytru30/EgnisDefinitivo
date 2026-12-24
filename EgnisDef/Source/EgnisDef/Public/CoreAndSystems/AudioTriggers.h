#pragma once

#include "CoreMinimal.h"
#include "AudioTriggers.generated.h"

// Lista de momentos del juego en los que puede sonar algo.
// Cada valor aparece como una fila en el AudioDataAsset (tabla "Trigger Events"): ahi se elige el evento FMOD
// que suena en ese momento. Para anadir un momento nuevo basta con anadir un valor aqui y llamar a
// UAudioManager::PlayTrigger desde donde ocurra (el AudioDataAsset rellena la fila nueva solo).
UENUM(BlueprintType)
enum class EEgnisAudioTrigger : uint8
{
	/** Se pasa el raton por encima de una carta de la mano. No lo lanza C++: lo llama la UI desde Blueprint. */
	CardHover UMETA(DisplayName = "UI - Hover sobre carta"),
	/** Se selecciona una carta de la mano. No lo lanza C++: lo llama la UI desde Blueprint. */
	CardSelect UMETA(DisplayName = "UI - Seleccionar carta"),
	/** Se roba una carta. */
	CardDraw UMETA(DisplayName = "UI - Robar carta"),

	/** El jugador hace clic en uno de sus personajes y lo selecciona. */
	AllySelected UMETA(DisplayName = "Tablero - Aliado seleccionado"),
	/** Un enemigo termina su movimiento (suena al llegar). */
	EnemyMove UMETA(DisplayName = "Tablero - Enemigo se mueve"),
	
	/** La pieza se levanta al empezar la animacion de moverse. No lo lanza C++: lo llama el Blueprint de la animacion. */
	PieceLift UMETA(DisplayName = "Pieza - Se levanta"),
	/** La pieza aterriza en la casilla al terminar la animacion de moverse. No lo lanza C++: lo llama el Blueprint. */
	PieceLand UMETA(DisplayName = "Pieza - Aterriza"),

	/** Efecto de ataque de una carta: Suena una vez por cada objetivo golpeado. */
	CardAttack UMETA(DisplayName = "Carta - Ataque"),
	/** Efecto de ataque en area: suena una vez por carta jugada. */
	CardAreaAttack UMETA(DisplayName = "Carta - Ataque en area"),
	/** Efecto de curacion de una carta. */
	CardHeal UMETA(DisplayName = "Carta - Curacion"),
	/** Efecto de escudo de una carta. */
	// TODO: ahora es el momento general "se aplica escudo": suena con las cartas, con los enemigos y con las habilidades (GrantShield). El nombre CardShield se conserva para no perder lo ya asignado
	CardShield UMETA(DisplayName = "Escudo - Se aplica"),
	/** Efecto de movimiento de una carta (el personaje que juega la carta se desplaza). */
	CardMove UMETA(DisplayName = "Carta - Movimiento"),
	/** Efecto de empujar/atraer: suena cuando el objetivo termina de desplazarse. */
	CardPushPull UMETA(DisplayName = "Carta - Empujar / Atraer"),
	/** Efecto de tiempo: suena cuando una carta añade tiempo al contador. */
	CardTimeEffect UMETA(DisplayName = "Carta - Modificar temporizador"),
	/** Intenta jugar una carta sin energia suficiente. */
	NotEnoughEnergy UMETA(DisplayName = "Carta - Energia insuficiente"),
	/** Carta rechazada por Aturdido, Asustado, Ira irrefrenable o fuera de rango. */
	CardDenied UMETA(DisplayName = "Carta - No se puede jugar"),
	
	/** Empieza el combate (justo despues de desplegar las tropas). */
	CombatStart UMETA(DisplayName = "Combate - Empieza"),
	/** Empieza el turno del jugador. */
	PlayerTurnStart UMETA(DisplayName = "Combate - Turno del jugador"),
	/** Empieza el turno de los enemigos. */
	EnemyTurnStart UMETA(DisplayName = "Combate - Turno enemigo"),
	/** El jugador gana el combate. */
	CombatVictory UMETA(DisplayName = "Combate - Victoria"),
	/** El jugador pierde el combate. */
	CombatDefeat UMETA(DisplayName = "Combate - Derrota"),
	/** El jugador pulsa fin de turno y se acepta. */
	EndTurnPressed UMETA(DisplayName = "Combate - Fin de turno (boton)"),
	/** El tiempo del combate baja del umbral Low Time Ratio (una vez; vuelve a sonar si el tiempo extra lo sube por encima). */
	TimeLow UMETA(DisplayName = "Combate - Poco tiempo"),
	
	/** Una invocacion entra en el tablero. */
	SummonCreated UMETA(DisplayName = "Invocacion - Aparece"),
	
	/** Un enemigo ataca a un aliado en su turno. */
	EnemyAttack UMETA(DisplayName = "Enemigo - Ataque"),
	
	/** Una pieza del jugador recibe un golpe (tambien si el escudo lo absorbe todo). */
	AllyDamaged UMETA(DisplayName = "Golpe - Pieza del jugador"),
	/** Una pieza enemiga recibe un golpe (tambien si el escudo lo absorbe todo). */
	EnemyDamaged UMETA(DisplayName = "Golpe - Pieza enemiga"),
	
	/** Se abre el mapa (BeginPlay del mapa). Pensado para Music Rules: devuelve la musica al estado del mapa. */
	MapEntered UMETA(DisplayName = "Mapa - Se abre"),
	/** El jugador elige un nodo del mapa. El sonido de cada tipo de nodo esta en Node Type Events. */
	MapNodeSelected UMETA(DisplayName = "Mapa - Elegir nodo"),
	
	/** Una pieza del jugador muere. Suena justo antes de desaparecer. */
	AllyDied UMETA(DisplayName = "Muerte - Pieza del jugador"),
	/** Una pieza enemiga muere. Suena justo antes de desaparecer. */
	EnemyDied UMETA(DisplayName = "Muerte - Pieza enemiga"),

	/** Un estado nuevo se aplica a un personaje. El sonido propio de cada estado esta en Status Events. */
	StatusApplied UMETA(DisplayName = "Estado - Aplicado"),
	
	/** Dialogo: empieza, aparece una linea nueva, el jugador elige una opcion, termina. */
	DialogueStarted UMETA(DisplayName = "Dialogo - Empieza"),
	DialogueLine UMETA(DisplayName = "Dialogo - Linea nueva"),
	DialogueChoice UMETA(DisplayName = "Dialogo - Elegir opcion"),
	DialogueEnded UMETA(DisplayName = "Dialogo - Termina"),
	
	/** Entornos de combate. */
	FogStarted UMETA(DisplayName = "Entorno - Niebla aparece"),
	FogEnded UMETA(DisplayName = "Entorno - Niebla se va"),
	EvilRainStarted UMETA(DisplayName = "Entorno - Lluvia de corrupcion"),
	GeyserWarning UMETA(DisplayName = "Entorno - Geiser aviso"),
	GeyserErupt UMETA(DisplayName = "Entorno - Geiser erupciona"),
	GeyserRetract UMETA(DisplayName = "Entorno - Geiser se retira"),

	/** El temporizador del combate baja de nivel. Hay 4 niveles de 25% (100-75, 75-50, 50-25, 25-0). Suena una vez por cada cambio. */
	TimerLevelDown UMETA(DisplayName = "Temporizador - Baja de nivel"),
	/** El temporizador del combate sube de nivel (por ejemplo con una carta que anade tiempo). */
	TimerLevelUp UMETA(DisplayName = "Temporizador - Sube de nivel"),

	/** El escudo absorbe el golpe entero: el personaje no pierde vida. Tambien si el escudo se queda justo a 0. */
	ShieldBlocked UMETA(DisplayName = "Escudo - Bloquea el golpe"),
	/** El escudo se rompe y deja pasar parte del dano: el personaje pierde vida. */
	ShieldBroken UMETA(DisplayName = "Escudo - Se rompe"),

	/** El temporizador se congela: empieza el turno enemigo y el tiempo se para. */
	TimerFrozen UMETA(DisplayName = "Temporizador - Se congela"),

	/** Un enemigo se sube el ataque (o se lo sube a un aliado suyo). Context = quien recibe el buff. */
	AttackBuffApplied UMETA(DisplayName = "Buff - Sube el ataque"),
};