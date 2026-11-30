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
	CardShield UMETA(DisplayName = "Carta - Escudo"),
	/** Efecto de movimiento de una carta (el personaje que juega la carta se desplaza). */
	CardMove UMETA(DisplayName = "Carta - Movimiento"),
	/** Efecto de empujar/atraer: suena cuando el objetivo termina de desplazarse. */
	CardPushPull UMETA(DisplayName = "Carta - Empujar / Atraer"),
	/** Efecto de empujar/atraer: suena cuando el objetivo termina de desplazarse. */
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
	
	/** Un enemigo ataca a un aliado en su turno. */
	EnemyAttack UMETA(DisplayName = "Enemigo - Ataque"),
	
	/** Una pieza del jugador recibe un golpe (tambien si el escudo lo absorbe todo). */
	AllyDamaged UMETA(DisplayName = "Golpe - Pieza del jugador"),
	/** Una pieza enemiga recibe un golpe (tambien si el escudo lo absorbe todo). */
	EnemyDamaged UMETA(DisplayName = "Golpe - Pieza enemiga"),
	
	/** Se abre el mapa (BeginPlay del mapa). Pensado para Music Rules: devuelve la musica al estado del mapa. */
	MapEntered UMETA(DisplayName = "Mapa - Se abre"),
	
	/** Una pieza del jugador muere. Suena justo antes de desaparecer. */
	AllyDied UMETA(DisplayName = "Muerte - Pieza del jugador"),
	/** Una pieza enemiga muere. Suena justo antes de desaparecer. */
	EnemyDied UMETA(DisplayName = "Muerte - Pieza enemiga"),

	/** Un estado nuevo se aplica a un personaje. El sonido propio de cada estado esta en Status Events. */
	StatusApplied UMETA(DisplayName = "Estado - Aplicado"),
};