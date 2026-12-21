#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "CoreAndSystems/AudioTriggers.h"
#include "GameplayTagContainer.h"
#include "Map/MapTypes.h"
#include "Components/StatusEffectTypes.h"
#include "AudioManager.generated.h"

class UAudioDataAsset;
class UAudioComponent;
class UFMODEvent;
class AActor;
struct FFMODEventInstance;	// tipo del plugin FMOD

// Se lanza cada vez que ocurre un momento de audio (PlayTrigger), suene algo o no.
// Sirve para reaccionar desde Blueprint: poner parametros globales de FMOD, cambiar la musica, etc.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnAudioTrigger, EEgnisAudioTrigger, Trigger, AActor*, Context);

UCLASS(BlueprintType)
class EGNISDEF_API UAudioManager : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:

	// Asigna el DataAsset con todos los sonidos. Llamar una vez al inicio (ej: BeginPlay del Level Blueprint).
	UFUNCTION(BlueprintCallable, Category = "Audio")
	void SetAudioData(UAudioDataAsset* Data);

	UFUNCTION(BlueprintCallable, Category = "Audio")
	UAudioDataAsset* GetAudioData() const { return AudioData; }

#pragma region FMOD
	
	// ──────────────────────── FMOD ────────────────────────
	// Hace sonar el momento indicado. Orden de prioridad:
	//  1. OverrideEvent, si se pasa uno (p. ej. el sonido propio de un efecto de carta)
	//  2. El evento FMOD de ese momento en la tabla Trigger Events del AudioDataAsset
	//  3. El sonido antiguo (USoundBase) de ese momento, si lo tiene
	// Siempre lanza OnAudioTrigger. Context es el personaje/actor que provoca el sonido (puede ser nulo).
	UFUNCTION(BlueprintCallable, Category = "Audio|FMOD")
	void PlayTrigger(EEgnisAudioTrigger Trigger, UFMODEvent* OverrideEvent = nullptr, AActor* Context = nullptr);
	
	// Devuelve el AudioManager del juego (o nullptr). Para engancharse desde cualquier clase con una linea.
	static UAudioManager* Get(const UObject* WorldContext);

	// Atajo: lanza un momento sin tener que buscar el AudioManager.
	static void FireTrigger(const UObject* WorldContext, EEgnisAudioTrigger Trigger, AActor* Context = nullptr);

	// Suena "Robar carta" Count veces, una cada Draw Card Stagger segundos (DA_Audio), para que robar varias cartas
	// no suene como un solo golpe. La primera suena al momento.
	void PlayCardDrawSounds(int32 Count);

	// Elegir un nodo del mapa: el momento general y el sonido de ese tipo de nodo (Node Type Events)
	void PlayNodeTypeSound(EMapNodeType NodeType);

	// Cue de la columna AudioCue del Excel de dialogos (Dialogue Cue Events)
	void PlayDialogueCue(const FString& Cue);
	
	// Suena el sonido del culto de una carta (el base lo lanza cada efecto). Context = quien juega la carta.
	UFUNCTION(BlueprintCallable, Category = "Audio|FMOD")
	void PlayCultSound(FGameplayTag Cult, AActor* Context = nullptr);
	
	// Suena un estado recien aplicado: el momento general "Estado - Aplicado" y, ademas, el evento de ese estado
	// en Status Events. Context = el personaje afectado.
	UFUNCTION(BlueprintCallable, Category = "Audio|FMOD")
	void PlayStatusSound(EStatusType Status, AActor* Context = nullptr);

	UPROPERTY(BlueprintAssignable, Category = "Audio|FMOD")
	FOnAudioTrigger OnAudioTrigger;
	
	// Arranca el evento de musica del AudioDataAsset. Si ya esta sonando no hace nada, asi que se puede llamar
	// al empezar cada nivel: la musica continua sin reiniciarse al cambiar de mapa a combate.
	UFUNCTION(BlueprintCallable, Category = "Audio|FMOD|Music")
	void StartFMODMusic();

	UFUNCTION(BlueprintCallable, Category = "Audio|FMOD|Music")
	void StopFMODMusic();

	// Cambia un parametro GLOBAL de FMOD por su nombre (capas on/off = 1/0, volumenes de capa, etc.).
	UFUNCTION(BlueprintCallable, Category = "Audio|FMOD|Music")
	void SetMusicParameter(FName ParameterName, float Value);

	// Manda la salud del equipo (0 a 1) al parametro indicado en TeamHealthParameter del AudioDataAsset.
	void SetTeamHealthRatio(float Ratio);
	
	// Parametros extra de la musica vertical. Cada uno va al parametro que diga el AudioDataAsset (vacio = no se manda).
	void SetEnemyHealthRatio(float Ratio);
	void SetUnitsAlive(int32 Allies, int32 Enemies);
	void SetTimeRemainingRatio(float Ratio);
	void SetBossActive(bool bActive);
	void SetMapState(EMapSection Section, EMapNodeType NodeType, int32 Difficulty);
	// Cambia solo el tipo de nodo (por ejemplo, un evento que pasa a combate)
	void SetMapNodeType(EMapNodeType NodeType);

	// Como SetMusicParameter, pero no manda nada si el valor casi no ha cambiado (para parametros que se actualizan muy a menudo)
	void SetMusicParameterIfChanged(FName ParameterName, float Value, float Tolerance = 0.01f);
	
#pragma endregion
	
	// ────────────────────────── SFX ──────────────────────────
	// El índice corresponde a la posición en el array del DataAsset (0 = primero).

	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	void PlayAttackSound(int32 Index);

	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	void PlayHoverSound(int32 Index);

	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	void PlaySelectCardSound(int32 Index);

	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	void PlayDrawCardSound(int32 Index);

	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	void PlayElevateSound(int32 Index);

	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	void PlayLandSound(int32 Index);

	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	void PlayDoruSpellSound(int32 Index);

	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	void PlayEgnisSpellSound(int32 Index);

	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	void PlayMenSpellSound(int32 Index);

	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	void PlayWersSpellSound(int32 Index);

	// Reproduce cualquier sonido directamente en 2D (sin necesidad de DataAsset).
	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	void PlaySound(USoundBase* Sound);

	// ────────────────────────── MÚSICA ──────────────────────────

	// Reproduce una pista del array MusicTracks del DataAsset.
	UFUNCTION(BlueprintCallable, Category = "Audio|Music")
	void PlayMusicByIndex(int32 Index);

	// Reproduce cualquier sonido como música de fondo (referencia directa).
	UFUNCTION(BlueprintCallable, Category = "Audio|Music")
	void PlayMusic(USoundBase* Music);

	UFUNCTION(BlueprintCallable, Category = "Audio|Music")
	void StopMusic();

	UFUNCTION(BlueprintCallable, Category = "Audio|Music")
	void PauseMusic();

	UFUNCTION(BlueprintCallable, Category = "Audio|Music")
	void ResumeMusic();

	// Volumen de la música: 0.0 = silencio, 1.0 = volumen original.
	UFUNCTION(BlueprintCallable, Category = "Audio|Music")
	void SetMusicVolume(float Volume);

	UFUNCTION(BlueprintPure, Category = "Audio|Music")
	bool IsMusicPlaying() const;

private:

	// True si "Poco tiempo" ya ha sonado en este combate (se reinicia al subir el tiempo por encima del umbral)
	bool bLowTimeFired = false;

	// Ultimo nivel del temporizador (4 = 100-75%, 3 = 75-50%, 2 = 50-25%, 1 = 25-0%). 0 = aun sin medir en este combate
	int32 LastTimeLevel = 0;
	
	UPROPERTY()
	TObjectPtr<UAudioDataAsset> AudioData;

	UPROPERTY()
	TObjectPtr<UAudioComponent> MusicComponent;
	
	// Instancia del evento de musica que esta sonando (vacia si no suena). Puntero compartido para no tener
	// que incluir los headers de FMOD en este header.
	TSharedPtr<FFMODEventInstance> FMODMusicInstance;

	// Instancia del evento de ambiente (vacia si no suena)
	TSharedPtr<FFMODEventInstance> FMODAmbienceInstance;

	// Arranca el ambiente si no suena ya. Lo llama StartFMODMusic
	void StartFMODAmbience();
	
	// Ultimo valor enviado a cada parametro global (para no repetir envios)
	TMap<FName, float> LastMusicParameterValues;

	void PlaySoundFromArray(const TArray<TObjectPtr<USoundBase>>& Sounds, int32 Index, const TCHAR* CategoryName);
	// Reproduce un evento FMOD en 2D con un multiplicador de pitch (1 = sin cambio)
	void PlayEvent2DWithPitch(UFMODEvent* Event, float Pitch);
	
	// Manda el tipo de nodo a MapNodeTypeParameter y a los extra
	void SendMapNodeType(EMapNodeType NodeType);

	// Manda un valor al parametro de estado de la musica (Map Node Type Parameter) y a los extra
	void SendMusicStateValue(float Value);
};