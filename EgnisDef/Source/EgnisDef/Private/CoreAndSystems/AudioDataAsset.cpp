#include "CoreAndSystems/AudioDataAsset.h"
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

	// NumEnums() - 1: el ultimo valor es el _MAX que genera Unreal solo, no es un momento real
	for (int32 i = 0; i < TriggerEnum->NumEnums() - 1; ++i)
	{
		// GetValueByIndex devuelve el numero del valor; se convierte de nuevo al enum
		const EEgnisAudioTrigger Trigger = static_cast<EEgnisAudioTrigger>(TriggerEnum->GetValueByIndex(i));

		// Solo se anade la fila si falta, con el evento FMOD vacio para que lo elija diseno
		if (!TriggerEvents.Contains(Trigger))
		{
			TriggerEvents.Add(Trigger, nullptr);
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
		}
	}
}