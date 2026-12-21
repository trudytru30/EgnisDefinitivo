#include "CoreAndSystems/AudioManager.h"
#include "CoreAndSystems/AudioDataAsset.h"
#include "Kismet/GameplayStatics.h"
#include "Components/AudioComponent.h"
#include "FMODBlueprintStatics.h"
#include "FMODEvent.h"
#include "Characters/CharacterBase.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "TimerManager.h"

void UAudioManager::SetAudioData(UAudioDataAsset* Data)
{
	AudioData = Data;
}

// ──────────────────────────────────────── FMOD ────────────────────────────────────────
void UAudioManager::PlayTrigger(EEgnisAudioTrigger Trigger, UFMODEvent* OverrideEvent, AActor* Context)
{
	OnAudioTrigger.Broadcast(Trigger, Context);
	UE_LOG(LogTemp, Log, TEXT("[AudioManager]: Trigger %s"), *UEnum::GetValueAsString(Trigger));

	// Combate nuevo: el nivel del temporizador se vuelve a medir desde cero (asi no suena "sube de nivel" al empezar)
	if (Trigger == EEgnisAudioTrigger::CombatStart)
	{
		LastTimeLevel = 0;
	}

	// Reglas de musica: parametros globales de FMOD que cambian cuando ocurre este momento
	if (AudioData)
	{
		for (const FEgnisMusicParameterRule& Rule : AudioData->MusicRules)
		{
			if (Rule.Trigger == Trigger)
			{
				SetMusicParameter(Rule.Parameter, Rule.Value);
			}
		}

		// Victoria y derrota son musica: se manda el valor configurado a Type y AmbienceType (-1 = no hacer nada)
		if (Trigger == EEgnisAudioTrigger::CombatVictory && AudioData->VictoryMusicValue >= 0)
		{
			SendMusicStateValue(static_cast<float>(AudioData->VictoryMusicValue));
		}
		else if (Trigger == EEgnisAudioTrigger::CombatDefeat && AudioData->DefeatMusicValue >= 0)
		{
			SendMusicStateValue(static_cast<float>(AudioData->DefeatMusicValue));
		}
	}
	
	// Personaje que provoca el sonido (puede ser nulo): de el salen el pitch y su sonido de ataque propio
	const ACharacterBase* Character = Cast<ACharacterBase>(Context);
	const float Pitch = Character ? Character->GetAudioPitch() : 1.f;

	// Capa extra: el ataque propio del personaje suena a la vez que el evento general del momento
	if (Character && (Trigger == EEgnisAudioTrigger::CardAttack
		|| Trigger == EEgnisAudioTrigger::CardAreaAttack
		|| Trigger == EEgnisAudioTrigger::EnemyAttack))
	{
		if (UFMODEvent* CharacterEvent = Character->GetAttackSoundEvent())
		{
			PlayEvent2DWithPitch(CharacterEvent, Pitch);
		}
	}
	
	UFMODEvent* EventToPlay = OverrideEvent;
	if (!IsValid(EventToPlay) && AudioData)
	{
		EventToPlay = AudioData->GetTriggerEvent(Trigger);
	}

	if (IsValid(EventToPlay))
	{
		PlayEvent2DWithPitch(EventToPlay, Pitch);
		return;
	}

	// Respaldo: sonido antiguo del momento (se puede borrar cuando todos tengan evento FMOD)
	switch (Trigger)
	{
	case EEgnisAudioTrigger::CardHover:		PlayHoverSound(0);			break;
	case EEgnisAudioTrigger::CardSelect:	PlaySelectCardSound(0);		break;
	case EEgnisAudioTrigger::CardDraw:		PlayDrawCardSound(0);		break;
	case EEgnisAudioTrigger::AllySelected:	PlayElevateSound(0);		break;
	case EEgnisAudioTrigger::EnemyMove:
	case EEgnisAudioTrigger::CardMove:
	case EEgnisAudioTrigger::CardPushPull:	PlayLandSound(0);			break;
	case EEgnisAudioTrigger::CardAttack:
	case EEgnisAudioTrigger::CardAreaAttack:PlayAttackSound(0);			break;
	case EEgnisAudioTrigger::EnemyAttack:	PlayAttackSound(4);			break;
	case EEgnisAudioTrigger::CardHeal:
	case EEgnisAudioTrigger::CardShield:	PlayDoruSpellSound(0);		break;
	default:																break;
	}
}

void UAudioManager::StartFMODAmbience()
{
	// Ya suena o no hay evento de ambiente configurado: no se hace nada
	if (!AudioData || !IsValid(AudioData->AmbienceEvent))
	{
		return;
	}
	if (FMODAmbienceInstance.IsValid() && UFMODBlueprintStatics::EventInstanceIsValid(*FMODAmbienceInstance))
	{
		return;
	}

	FMODAmbienceInstance = MakeShared<FFMODEventInstance>(
		UFMODBlueprintStatics::PlayEvent2D(GetGameInstance(), AudioData->AmbienceEvent, true));
	UE_LOG(LogTemp, Log, TEXT("[AudioManager]: Ambiente FMOD arrancado: %s"), *AudioData->AmbienceEvent->GetName());
}

void UAudioManager::StartFMODMusic()
{
	// El ambiente va con la musica: se arranca aqui, antes de la comprobacion de abajo, para que no dependa de si la musica ya sonaba
	StartFMODAmbience();

	// Ya suena: no se reinicia. La instancia se invalida sola si el evento termina o se corta.
	if (FMODMusicInstance.IsValid() && UFMODBlueprintStatics::EventInstanceIsValid(*FMODMusicInstance))
	{
		return;
	}

	if (!AudioData || !IsValid(AudioData->MusicEvent))
	{
		UE_LOG(LogTemp, Warning, TEXT("[AudioManager]: StartFMODMusic: no hay MusicEvent en el AudioDataAsset"));
		return;
	}

	FMODMusicInstance = MakeShared<FFMODEventInstance>(
		UFMODBlueprintStatics::PlayEvent2D(GetGameInstance(), AudioData->MusicEvent, true));
	UE_LOG(LogTemp, Log, TEXT("[AudioManager]: Musica FMOD arrancada: %s"), *AudioData->MusicEvent->GetName());
}

void UAudioManager::StopFMODMusic()
{
	if (FMODMusicInstance.IsValid())
	{
		// Release = true: ademas de parar el evento, libera la instancia
		UFMODBlueprintStatics::EventInstanceStop(*FMODMusicInstance, true);
		FMODMusicInstance.Reset();
	}
	if (FMODAmbienceInstance.IsValid())
	{
		UFMODBlueprintStatics::EventInstanceStop(*FMODAmbienceInstance, true);
		FMODAmbienceInstance.Reset();
	}
}

void UAudioManager::SetMusicParameter(FName ParameterName, float Value)
{
	// Nombre vacio = regla o parametro sin configurar, se ignora
	if (ParameterName.IsNone())
	{
		return;
	}
	UE_LOG(LogTemp, Log, TEXT("[AudioManager]: Parametro de musica %s = %.2f"), *ParameterName.ToString(), Value);
	
	LastMusicParameterValues.Add(ParameterName, Value);
	
	UFMODBlueprintStatics::SetGlobalParameterByName(ParameterName, Value);
}

void UAudioManager::SetTeamHealthRatio(float Ratio)
{
	if (AudioData)
	{
		SetMusicParameter(AudioData->TeamHealthParameter, FMath::Clamp(Ratio, 0.0f, 1.0f));
	}
}

void UAudioManager::SetMusicParameterIfChanged(FName ParameterName, float Value, float Tolerance)
{
	if (ParameterName.IsNone())
	{
		return;
	}

	if (const float* Last = LastMusicParameterValues.Find(ParameterName))
	{
		// En 0 y 1 (y en contadores) cualquier cambio cuenta; entre medias se ignora lo menor que Tolerance
		const bool bAtEnd = Value <= 0.f || Value >= 1.f;
		if (FMath::Abs(*Last - Value) < (bAtEnd ? KINDA_SMALL_NUMBER : Tolerance))
		{
			return;
		}
	}
	SetMusicParameter(ParameterName, Value);
}

void UAudioManager::SetEnemyHealthRatio(float Ratio)
{
	if (AudioData)
	{
		SetMusicParameterIfChanged(AudioData->EnemyHealthParameter, FMath::Clamp(Ratio, 0.0f, 1.0f));
	}
}

void UAudioManager::SetUnitsAlive(int32 Allies, int32 Enemies)
{
	if (AudioData)
	{
		SetMusicParameterIfChanged(AudioData->AlliesAliveParameter, static_cast<float>(Allies));
		SetMusicParameterIfChanged(AudioData->EnemiesAliveParameter, static_cast<float>(Enemies));
	}
}

void UAudioManager::PlayCardDrawSounds(int32 Count)
{
	if (Count <= 0)
	{
		return;
	}

	PlayTrigger(EEgnisAudioTrigger::CardDraw);

	const float Stagger = AudioData ? AudioData->DrawCardStagger : 0.0f;
	UGameInstance* GI = GetGameInstance();
	for (int32 i = 1; i < Count; ++i)
	{
		if (Stagger <= 0.0f || !GI)
		{
			PlayTrigger(EEgnisAudioTrigger::CardDraw);
			continue;
		}

		FTimerHandle Handle;
		GI->GetTimerManager().SetTimer(
			Handle,
			FTimerDelegate::CreateWeakLambda(this, [this]() { PlayTrigger(EEgnisAudioTrigger::CardDraw); }),
			Stagger * i, false);
	}
}

void UAudioManager::SetTimeRemainingRatio(float Ratio)
{
	if (!AudioData)
	{
		return;
	}

	const float Clamped = FMath::Clamp(Ratio, 0.0f, 1.0f);
	SetMusicParameterIfChanged(AudioData->TimeRemainingParameter, Clamped);

	// Niveles del temporizador: 4 tramos de 25%. Suena un momento cada vez que se cambia de tramo
	const int32 TimeLevel = FMath::Clamp(FMath::CeilToInt(Clamped * 4.0f), 1, 4);
	if (LastTimeLevel == 0)
	{
		// Primera medida del combate: solo se guarda
		LastTimeLevel = TimeLevel;
	}
	else if (TimeLevel != LastTimeLevel)
	{
		const bool bDown = TimeLevel < LastTimeLevel;
		UE_LOG(LogTemp, Log, TEXT("[AudioManager]: Temporizador nivel %d -> %d"), LastTimeLevel, TimeLevel);
		LastTimeLevel = TimeLevel;
		// El parametro TimeRemaining se manda ya, sin esperar al umbral de cambio, para que FMOD lo tenga bien cuando suene el momento
		SetMusicParameter(AudioData->TimeRemainingParameter, Clamped);
		PlayTrigger(bDown ? EEgnisAudioTrigger::TimerLevelDown : EEgnisAudioTrigger::TimerLevelUp);
	}

	// "Poco tiempo": una vez al bajar del umbral; se rearma si el tiempo vuelve a subir (tiempo extra o combate nuevo)
	if (AudioData->LowTimeRatio > 0.f)
	{
		if (Clamped <= AudioData->LowTimeRatio)
		{
			if (!bLowTimeFired)
			{
				bLowTimeFired = true;
				PlayTrigger(EEgnisAudioTrigger::TimeLow);
			}
		}
		else
		{
			bLowTimeFired = false;
		}
	}
}

void UAudioManager::SetBossActive(bool bActive)
{
	if (AudioData)
	{
		SetMusicParameterIfChanged(AudioData->BossActiveParameter, bActive ? 1.0f : 0.0f);
	}
}

void UAudioManager::SetMapNodeType(EMapNodeType NodeType)
{
	SendMapNodeType(NodeType);
}

void UAudioManager::SendMapNodeType(EMapNodeType NodeType)
{
	// El AudioDataAsset traduce cada tipo de nodo a un valor de musica (Node Type Music Values); -1 = no mandar nada
	if (AudioData)
	{
		if (const int32* Mapped = AudioData->NodeTypeMusicValues.Find(NodeType))
		{
			if (*Mapped >= 0)
			{
				SendMusicStateValue(static_cast<float>(*Mapped));
			}
			return;
		}
	}
	// Sin tabla: el numero del tipo de nodo tal cual (comportamiento anterior)
	SendMusicStateValue(static_cast<float>(static_cast<int32>(NodeType)));
}

void UAudioManager::SendMusicStateValue(float Value)
{
	if (!AudioData)
	{
		return;
	}

	SetMusicParameter(AudioData->MapNodeTypeParameter, Value);
	for (const FName& Extra : AudioData->ExtraMapNodeTypeParameters)
	{
		SetMusicParameter(Extra, Value);
	}
}

void UAudioManager::SetMapState(EMapSection Section, EMapNodeType NodeType, int32 Difficulty)
{
	if (AudioData)
	{
		SetMusicParameter(AudioData->MapSectionParameter, static_cast<float>(static_cast<int32>(Section)));
		SendMapNodeType(NodeType);
		SetMusicParameter(AudioData->MapDifficultyParameter, static_cast<float>(Difficulty));
	}
}
// ──────────────────────────────────────── FMOD ────────────────────────────────────────

void UAudioManager::PlaySoundFromArray(const TArray<TObjectPtr<USoundBase>>& Sounds, int32 Index, const TCHAR* CategoryName)
{
	if (!Sounds.IsValidIndex(Index))
	{
		UE_LOG(LogTemp, Warning, TEXT("AudioManager: Índice %d fuera de rango en '%s' (tamaño: %d)"), Index, CategoryName, Sounds.Num());
		return;
	}

	USoundBase* Sound = Sounds[Index];
	if (!IsValid(Sound))
	{
		UE_LOG(LogTemp, Warning, TEXT("AudioManager: El sonido en índice %d de '%s' es null"), Index, CategoryName);
		return;
	}

	UGameplayStatics::PlaySound2D(GetGameInstance(), Sound);
}

void UAudioManager::PlayEvent2DWithPitch(UFMODEvent* Event, float Pitch)
{
	const FFMODEventInstance Instance = UFMODBlueprintStatics::PlayEvent2D(GetGameInstance(), Event, true);
	if (!FMath::IsNearlyEqual(Pitch, 1.f))
	{
		UFMODBlueprintStatics::EventInstanceSetPitch(Instance, Pitch);
	}
}

void UAudioManager::PlayCultSound(FGameplayTag Cult, AActor* Context)
{
	if (!AudioData || !Cult.IsValid())
	{
		return;
	}

	const TObjectPtr<UFMODEvent>* Found = AudioData->CultEvents.Find(Cult);
	if (!Found || !IsValid(Found->Get()))
	{
		return;
	}

	const ACharacterBase* Character = Cast<ACharacterBase>(Context);
	PlayEvent2DWithPitch(Found->Get(), Character ? Character->GetAudioPitch() : 1.f);
}

void UAudioManager::PlayStatusSound(EStatusType Status, AActor* Context)
{
	// El general pasa por PlayTrigger, asi que tambien lanza OnAudioTrigger y las reglas de musica
	PlayTrigger(EEgnisAudioTrigger::StatusApplied, nullptr, Context);
	UE_LOG(LogTemp, Log, TEXT("[AudioManager]: Estado %s"), *UEnum::GetValueAsString(Status));

	if (!AudioData)
	{
		return;
	}

	const TObjectPtr<UFMODEvent>* Found = AudioData->StatusEvents.Find(Status);
	if (!Found || !IsValid(Found->Get()))
	{
		return;
	}

	const ACharacterBase* Character = Cast<ACharacterBase>(Context);
	PlayEvent2DWithPitch(Found->Get(), Character ? Character->GetAudioPitch() : 1.f);
}

UAudioManager* UAudioManager::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UAudioManager>() : nullptr;
}

void UAudioManager::FireTrigger(const UObject* WorldContext, EEgnisAudioTrigger Trigger, AActor* Context)
{
	if (UAudioManager* AM = Get(WorldContext))
	{
		AM->PlayTrigger(Trigger, nullptr, Context);
	}
}

void UAudioManager::PlayNodeTypeSound(EMapNodeType NodeType)
{
	PlayTrigger(EEgnisAudioTrigger::MapNodeSelected);
	UE_LOG(LogTemp, Log, TEXT("[AudioManager]: Nodo %s"), *UEnum::GetValueAsString(NodeType));

	if (!AudioData)
	{
		return;
	}
	const TObjectPtr<UFMODEvent>* Found = AudioData->NodeTypeEvents.Find(NodeType);
	if (Found && IsValid(Found->Get()))
	{
		PlayEvent2DWithPitch(Found->Get(), 1.f);
	}
}

void UAudioManager::PlayDialogueCue(const FString& Cue)
{
	const FName CueName(*Cue.TrimStartAndEnd());
	if (CueName.IsNone())
	{
		return;
	}
	UE_LOG(LogTemp, Log, TEXT("[AudioManager]: Cue de dialogo %s"), *CueName.ToString());

	if (!AudioData)
	{
		return;
	}
	const TObjectPtr<UFMODEvent>* Found = AudioData->DialogueCueEvents.Find(CueName);
	if (!Found || !IsValid(Found->Get()))
	{
		UE_LOG(LogTemp, Warning, TEXT("[AudioManager]: El cue de dialogo '%s' no tiene evento en Dialogue Cue Events"), *CueName.ToString());
		return;
	}
	PlayEvent2DWithPitch(Found->Get(), 1.f);
}

// ── SFX ──────────────────────────────────────────────────────────────────────

void UAudioManager::PlayAttackSound(int32 Index)
{
	if (!AudioData) return;
	PlaySoundFromArray(AudioData->AttackSounds, Index, TEXT("AttackSounds"));
}

void UAudioManager::PlayHoverSound(int32 Index)
{
	if (!AudioData) return;
	PlaySoundFromArray(AudioData->HoverSounds, Index, TEXT("HoverSounds"));
}

void UAudioManager::PlaySelectCardSound(int32 Index)
{
	if (!AudioData) return;
	PlaySoundFromArray(AudioData->SelectCardSounds, Index, TEXT("SelectCardSounds"));
}

void UAudioManager::PlayDrawCardSound(int32 Index)
{
	if (!AudioData) return;
	PlaySoundFromArray(AudioData->DrawCardSounds, Index, TEXT("DrawCardSounds"));
}

void UAudioManager::PlayElevateSound(int32 Index)
{
	if (!AudioData) return;
	PlaySoundFromArray(AudioData->ElevateSounds, Index, TEXT("ElevateSounds"));
}

void UAudioManager::PlayLandSound(int32 Index)
{
	if (!AudioData) return;
	PlaySoundFromArray(AudioData->LandSounds, Index, TEXT("LandSounds"));
}

void UAudioManager::PlayDoruSpellSound(int32 Index)
{
	if (!AudioData) return;
	PlaySoundFromArray(AudioData->DoruSpellSounds, Index, TEXT("DoruSpellSounds"));
}

void UAudioManager::PlayEgnisSpellSound(int32 Index)
{
	if (!AudioData) return;
	PlaySoundFromArray(AudioData->EgnisSpellSounds, Index, TEXT("EgnisSpellSounds"));
}

void UAudioManager::PlayMenSpellSound(int32 Index)
{
	if (!AudioData) return;
	PlaySoundFromArray(AudioData->MenSpellSounds, Index, TEXT("MenSpellSounds"));
}

void UAudioManager::PlayWersSpellSound(int32 Index)
{
	if (!AudioData) return;
	PlaySoundFromArray(AudioData->WersSpellSounds, Index, TEXT("WersSpellSounds"));
}

void UAudioManager::PlaySound(USoundBase* Sound)
{
	if (!IsValid(Sound))
	{
		UE_LOG(LogTemp, Warning, TEXT("AudioManager: PlaySound recibió un sonido null"));
		return;
	}
	UGameplayStatics::PlaySound2D(GetGameInstance(), Sound);
}

// ── MÚSICA ───────────────────────────────────────────────────────────────────

void UAudioManager::PlayMusicByIndex(int32 Index)
{
	if (!AudioData) return;

	if (!AudioData->MusicTracks.IsValidIndex(Index))
	{
		UE_LOG(LogTemp, Warning, TEXT("AudioManager: Índice de música %d fuera de rango (tamaño: %d)"), Index, AudioData->MusicTracks.Num());
		return;
	}

	PlayMusic(AudioData->MusicTracks[Index]);
}

void UAudioManager::PlayMusic(USoundBase* Music)
{
	if (!IsValid(Music))
	{
		UE_LOG(LogTemp, Warning, TEXT("AudioManager: PlayMusic recibió un sonido null"));
		return;
	}

	StopMusic();

	MusicComponent = UGameplayStatics::SpawnSound2D(
		GetGameInstance(),
		Music,
		1.0f,    // VolumeMultiplier
		1.0f,    // PitchMultiplier
		0.0f,    // StartTime
		nullptr, // ConcurrencySettings
		true,    // bPersistAcrossLevelTransitions
		false    // bAutoDestroy — false para poder pausar/parar manualmente
	);
}

void UAudioManager::StopMusic()
{
	if (IsValid(MusicComponent))
	{
		MusicComponent->Stop();
		MusicComponent = nullptr;
	}
}

void UAudioManager::PauseMusic()
{
	if (IsValid(MusicComponent))
	{
		MusicComponent->SetPaused(true);
	}
}

void UAudioManager::ResumeMusic()
{
	if (IsValid(MusicComponent))
	{
		MusicComponent->SetPaused(false);
	}
}

void UAudioManager::SetMusicVolume(float Volume)
{
	if (IsValid(MusicComponent))
	{
		MusicComponent->SetVolumeMultiplier(FMath::Clamp(Volume, 0.0f, 1.0f));
	}
}

bool UAudioManager::IsMusicPlaying() const
{
	return IsValid(MusicComponent) && MusicComponent->IsPlaying();
}