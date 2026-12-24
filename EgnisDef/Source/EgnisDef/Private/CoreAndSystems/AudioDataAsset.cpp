#include "CoreAndSystems/AudioDataAsset.h"
#include "FMODEvent.h"
#include "GameplayTagsManager.h"
#include "CoreAndSystems/EgnisGameplayTags.h"

// Se ejecuta al crear el objeto: cubre los AudioDataAsset NUEVOS, que nacen ya con todas las filas.
void UAudioDataAsset::PostInitProperties()
{
	Super::PostInitProperties();

	// El objeto por defecto de la clase es solo una plantilla, no un asset real, asi que no se rellena
	if (!HasAnyFlags(RF_ClassDefaultObject))
	{
		FillMissingTriggers();
	}
}

// Se ejecuta tras cargar un asset ya guardado en disco: cubre los assets VIEJOS cuando se anade
// un momento nuevo al enum (esa fila aparece vacia al abrirlo). Hace falta ademas de PostInitProperties
// porque al cargar de disco los valores guardados sustituyen a lo que hubiera en la tabla.
void UAudioDataAsset::PostLoad()
{
	Super::PostLoad();

	FillMissingTriggers();
}

// Deja la tabla TriggerEvents con una fila por cada momento de EEgnisAudioTrigger.
// Las filas que ya existen no se tocan, asi que los eventos ya elegidos se conservan.
void UAudioDataAsset::FillMissingTriggers()
{
	// Informacion del enum en tiempo de ejecucion (cuantos valores tiene y cuales son)
	const UEnum* TriggerEnum = StaticEnum<EEgnisAudioTrigger>();
	if (!TriggerEnum)
	{
		return;
	}

	// Migracion: antes todos los momentos vivian en TriggerEvents. Se pasan a la tabla de su seccion
	// sin pisar lo que ya se haya elegido alli, y la tabla antigua queda vacia.
	if (TriggerEvents.Num() > 0)
	{
		for (const TPair<EEgnisAudioTrigger, TObjectPtr<UFMODEvent>>& Old : TriggerEvents)
		{
			TObjectPtr<UFMODEvent>& Slot = GetTriggerMap(Old.Key).FindOrAdd(Old.Key);
			if (!Slot)
			{
				Slot = Old.Value;
			}
		}
		TriggerEvents.Empty();
	}

	// Recolocacion: si un momento esta en una tabla que no es la de su seccion (porque se ha cambiado de seccion,
	// como "Escudo - Se aplica" o "Poco tiempo"), pasa a la correcta sin pisar lo que ya haya elegido alli.
	using FTriggerMap = TMap<EEgnisAudioTrigger, TObjectPtr<UFMODEvent>>;
	const TArray<FTriggerMap*> AllMaps = { &BoardUIEvents, &CardEvents, &CombatEvents, &ShieldEvents,
		&TimerEvents, &MapEvents, &DialogueEvents, &EnvironmentEvents };
	for (FTriggerMap* Map : AllMaps)
	{
		TArray<EEgnisAudioTrigger> Misplaced;
		for (const TPair<EEgnisAudioTrigger, TObjectPtr<UFMODEvent>>& Pair : *Map)
		{
			if (&GetTriggerMap(Pair.Key) != Map)
			{
				Misplaced.Add(Pair.Key);
			}
		}
		for (const EEgnisAudioTrigger Key : Misplaced)
		{
			const TObjectPtr<UFMODEvent> Value = Map->FindRef(Key);
			Map->Remove(Key);
			TObjectPtr<UFMODEvent>& Slot = GetTriggerMap(Key).FindOrAdd(Key);
			if (!Slot)
			{
				Slot = Value;
			}
		}
	}

	// NumEnums() - 1: el ultimo valor es el _MAX que genera Unreal solo, no es un momento real
	for (int32 i = 0; i < TriggerEnum->NumEnums() - 1; ++i)
	{
		// GetValueByIndex devuelve el numero del valor; se convierte de nuevo al enum
		const EEgnisAudioTrigger Trigger = static_cast<EEgnisAudioTrigger>(TriggerEnum->GetValueByIndex(i));

		// Solo se anade la fila si falta, con el evento FMOD vacio para que lo elija diseno
		TMap<EEgnisAudioTrigger, TObjectPtr<UFMODEvent>>& Section = GetTriggerMap(Trigger);
		if (!Section.Contains(Trigger))
		{
			Section.Add(Trigger, nullptr);
		}
	}
	
	// Una fila por cada culto registrado (hijos del tag "Cult"), igual que con los momentos
	const FGameplayTagContainer Cults = UGameplayTagsManager::Get().RequestGameplayTagChildren(TAG_Cult);
	for (const FGameplayTag& Cult : Cults)
	{
		if (!CultEvents.Contains(Cult))
		{
			CultEvents.Add(Cult, nullptr);
		}
	}
	
	// Una fila por cada estado alterado
	if (const UEnum* StatusEnum = StaticEnum<EStatusType>())
	{
		for (int32 i = 0; i < StatusEnum->NumEnums() - 1; ++i)
		{
			const EStatusType Status = static_cast<EStatusType>(StatusEnum->GetValueByIndex(i));
			if (!StatusEvents.Contains(Status))
			{
				StatusEvents.Add(Status, nullptr);
			}
		}
	}
	
	// Una fila por cada tipo de nodo del mapa
	if (const UEnum* NodeEnum = StaticEnum<EMapNodeType>())
	{
		for (int32 i = 0; i < NodeEnum->NumEnums() - 1; ++i)
		{
			const EMapNodeType NodeType = static_cast<EMapNodeType>(NodeEnum->GetValueByIndex(i));
			if (!NodeTypeEvents.Contains(NodeType))
			{
				NodeTypeEvents.Add(NodeType, nullptr);
			}

			// Valor de musica de cada tipo de nodo: Combate y Jefe = 1 (Combat), Evento = 2 (Event), el resto sin cambio (-1)
			if (!NodeTypeMusicValues.Contains(NodeType))
			{
				int32 DefaultValue = -1;
				if (NodeType == EMapNodeType::Combat || NodeType == EMapNodeType::Boss)
				{
					DefaultValue = 1;
				}
				else if (NodeType == EMapNodeType::Event)
				{
					DefaultValue = 2;
				}
				NodeTypeMusicValues.Add(NodeType, DefaultValue);
			}
		}
	}
}

// Cada momento pertenece a una seccion. Un momento nuevo del enum hay que anadirlo tambien aqui;
// si se olvida, va a Combate y avisa en el log.
TMap<EEgnisAudioTrigger, TObjectPtr<UFMODEvent>>& UAudioDataAsset::GetTriggerMap(EEgnisAudioTrigger Trigger)
{
	switch (Trigger)
	{
	case EEgnisAudioTrigger::CardHover:
	case EEgnisAudioTrigger::CardSelect:
	case EEgnisAudioTrigger::CardDraw:
	case EEgnisAudioTrigger::AllySelected:
	case EEgnisAudioTrigger::EnemyMove:
	case EEgnisAudioTrigger::PieceLift:
	case EEgnisAudioTrigger::PieceLand:
		return BoardUIEvents;

	case EEgnisAudioTrigger::CardAttack:
	case EEgnisAudioTrigger::CardAreaAttack:
	case EEgnisAudioTrigger::CardHeal:
	case EEgnisAudioTrigger::CardMove:
	case EEgnisAudioTrigger::CardPushPull:
	case EEgnisAudioTrigger::CardTimeEffect:
	case EEgnisAudioTrigger::NotEnoughEnergy:
	case EEgnisAudioTrigger::CardDenied:
		return CardEvents;

	case EEgnisAudioTrigger::CombatStart:
	case EEgnisAudioTrigger::PlayerTurnStart:
	case EEgnisAudioTrigger::EnemyTurnStart:
	case EEgnisAudioTrigger::CombatVictory:
	case EEgnisAudioTrigger::CombatDefeat:
	case EEgnisAudioTrigger::EndTurnPressed:
	case EEgnisAudioTrigger::SummonCreated:
	case EEgnisAudioTrigger::EnemyAttack:
	case EEgnisAudioTrigger::AllyDamaged:
	case EEgnisAudioTrigger::EnemyDamaged:
	case EEgnisAudioTrigger::AllyDied:
	case EEgnisAudioTrigger::EnemyDied:
	case EEgnisAudioTrigger::StatusApplied:
	case EEgnisAudioTrigger::AttackBuffApplied:
		return CombatEvents;

	case EEgnisAudioTrigger::CardShield:
	case EEgnisAudioTrigger::ShieldBlocked:
	case EEgnisAudioTrigger::ShieldBroken:
		return ShieldEvents;

	case EEgnisAudioTrigger::TimeLow:
	case EEgnisAudioTrigger::TimerLevelDown:
	case EEgnisAudioTrigger::TimerLevelUp:
	case EEgnisAudioTrigger::TimerFrozen:
		return TimerEvents;

	case EEgnisAudioTrigger::MapEntered:
	case EEgnisAudioTrigger::MapNodeSelected:
		return MapEvents;

	case EEgnisAudioTrigger::DialogueStarted:
	case EEgnisAudioTrigger::DialogueLine:
	case EEgnisAudioTrigger::DialogueChoice:
	case EEgnisAudioTrigger::DialogueEnded:
		return DialogueEvents;

	case EEgnisAudioTrigger::FogStarted:
	case EEgnisAudioTrigger::FogEnded:
	case EEgnisAudioTrigger::EvilRainStarted:
	case EEgnisAudioTrigger::GeyserWarning:
	case EEgnisAudioTrigger::GeyserErupt:
	case EEgnisAudioTrigger::GeyserRetract:
		return EnvironmentEvents;

	default:
		break;
	}

	UE_LOG(LogTemp, Warning, TEXT("[AudioDataAsset] el momento %s no esta asignado a ninguna seccion en GetTriggerMap; se usa Combate."),
		*UEnum::GetValueAsString(Trigger));
	return CombatEvents;
}

const TMap<EEgnisAudioTrigger, TObjectPtr<UFMODEvent>>& UAudioDataAsset::GetTriggerMap(EEgnisAudioTrigger Trigger) const
{
	return const_cast<UAudioDataAsset*>(this)->GetTriggerMap(Trigger);
}

UFMODEvent* UAudioDataAsset::GetTriggerEvent(EEgnisAudioTrigger Trigger) const
{
	const TObjectPtr<UFMODEvent>* Found = GetTriggerMap(Trigger).Find(Trigger);
	return Found ? Found->Get() : nullptr;
}