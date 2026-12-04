#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "SoulChainVFXSettings.generated.h"

class UMaterialInterface;
class UNiagaraSystem;

/** Como se reparte el rayo entre los puntos que le pasan. */
UENUM(BlueprintType)
enum class ESoulChainMode : uint8
{
	// 0 -> 1 -> 2 -> 3 ... El rayo salta de entidad en entidad, una a una y en orden.
	Chain UMETA(DisplayName = "Cadena (una a una)"),
	// 0 -> 1, 0 -> 2, 0 -> 3 ... Todos los rayos salen a la vez de la primera entidad.
	FromFirst UMETA(DisplayName = "Abanico (todo sale de la primera)"),
};

/** Como se calcula lo que tarda el rayo en ir de una entidad a la siguiente. */
UENUM(BlueprintType)
enum class ESoulChainTiming : uint8
{
	// Cada salto tarda siempre lo mismo, este lejos o cerca.
	FixedDurationPerLink UMETA(DisplayName = "Duracion fija por salto"),
	// El rayo viaja a velocidad constante: los saltos largos tardan mas.
	ConstantSpeed UMETA(DisplayName = "Velocidad constante"),
};

/**
 * Todos los parametros del VFX de cadena de almas (ASoulChainVFXActor): una cadena de energia espiritual, azul violacea, que
 * recorre varias entidades una a una. Crea uno desde el Content Browser: clic derecho > Miscellaneous > Data Asset >
 * SoulChainVFXSettings, o duplica DA_SoulChainVFX_Default. Distancias en centimetros (una casilla = 100), tiempos en segundos.
 */
UCLASS(BlueprintType)
class EGNISDEF_API USoulChainVFXSettings : public UDataAsset
{
	GENERATED_BODY()

public:

#pragma region Ritmo

	// Multiplicador global de velocidad de TODO el efecto (2 = el doble de rapido).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ritmo", meta = (ClampMin = "0.05", UIMax = "4"))
	float PlayRate = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ritmo")
	ESoulChainMode Mode = ESoulChainMode::Chain;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ritmo")
	ESoulChainTiming TimingMode = ESoulChainTiming::FixedDurationPerLink;

	// Segundos que tarda el rayo en ir de una entidad a la siguiente.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ritmo",
		meta = (ClampMin = "0.03", EditCondition = "TimingMode == ESoulChainTiming::FixedDurationPerLink", EditConditionHides))
	float LinkDuration = 0.22f;

	// Velocidad del rayo en cm por segundo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ritmo",
		meta = (ClampMin = "10", EditCondition = "TimingMode == ESoulChainTiming::ConstantSpeed", EditConditionHides))
	float TravelSpeed = 1800.f;

	// Pausa al llegar a cada entidad antes de saltar a la siguiente (solo en modo Cadena).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ritmo",
		meta = (ClampMin = "0", EditCondition = "Mode == ESoulChainMode::Chain", EditConditionHides))
	float NodePause = 0.08f;

	// Retraso entre rayo y rayo (solo en modo Abanico).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ritmo",
		meta = (ClampMin = "0", EditCondition = "Mode == ESoulChainMode::FromFirst", EditConditionHides))
	float FanStagger = 0.06f;

	// Si se activa, los rayos se quedan todos unidos (cadena completa) hasta el final. Si no, cada rayo se apaga solo
	// pasados LinkLifetime segundos desde que llega.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ritmo")
	bool bKeepChainUntilEnd = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ritmo", meta = (ClampMin = "0", EditCondition = "!bKeepChainUntilEnd"))
	float LinkLifetime = 0.5f;

	// Segundos que se mantiene la cadena completa antes de apagarse.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ritmo", meta = (ClampMin = "0", EditCondition = "!bStayUntilRelease"))
	float HoldDuration = 0.9f;

	// Si se activa, la cadena NO se apaga sola: se queda hasta que alguien llame a Release() en el actor.
	// Util para estados que duran varios turnos (por ejemplo, "unidos por el vinculo").
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ritmo")
	bool bStayUntilRelease = false;

	// Segundos que tarda cada rayo en apagarse.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ritmo", meta = (ClampMin = "0.02"))
	float LinkFade = 0.35f;

	// Desfase entre el apagado de un rayo y el siguiente (el apagado recorre la cadena en orden).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ritmo", meta = (ClampMin = "0"))
	float FadeStagger = 0.08f;

#pragma endregion

#pragma region Rayo

	// Por que punto de la entidad engancha el rayo, como fraccion de su altura (0 = pies, 1 = cabeza).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo", meta = (ClampMin = "0", UIMax = "1.2"))
	float AttachHeightScale = 0.6f;

	// Altura sobre el suelo del enganche cuando el punto no trae altura propia (por ejemplo, al pasar posiciones sueltas).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo", meta = (ClampMin = "0"))
	float AttachHeightFallback = 50.f;

	// Usar el tamano de cada actor para calcular el enganche y el sello del suelo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo")
	bool bUseActorBounds = true;

	// Cuanto se arquea el rayo entre dos entidades (0 = recto).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo")
	float ArcHeight = 28.f;

	// Longitud de cada tramo del rayo. Mas bajo = zigzag mas fino pero mas geometria.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo", meta = (ClampMin = "3", ClampMax = "60"))
	float SegmentLength = 6.f;

	// Cuanto se desvia el zigzag del rayo (se reparte distinto en cada parpadeo).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo", meta = (ClampMin = "0"))
	float JagAmplitude = 14.f;

	// 0 = curvas suaves (energia espiritual), 1 = muy quebrado (electrico).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo", meta = (ClampMin = "0", ClampMax = "1"))
	float Jaggedness = 0.06f;

	// Veces por segundo que el zigzag cambia de forma.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo", meta = (ClampMin = "1", ClampMax = "120"))
	float FlickerRate = 10.f;

	// Cuanto parpadea el brillo (0 = fijo).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo", meta = (ClampMin = "0", ClampMax = "1"))
	float FlickerDepth = 0.18f;

	// Ondulacion lenta y suave del rayo y de su aura (el aspecto "fantasmal").
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo", meta = (ClampMin = "0"))
	float WaveAmplitude = 22.f;

	// Ondas por metro de rayo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo", meta = (ClampMin = "0"))
	float WaveFrequency = 1.4f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo", meta = (ClampMin = "0"))
	float WaveSpeed = 1.6f;

	// Serpenteo: cuanto se desvia el rayo en curvas en S que fluyen hacia el objetivo. 0 = sin serpenteo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo", meta = (ClampMin = "0"))
	float SwirlAmplitude = 17.f;

	// Curvas en S completas por metro de rayo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo", meta = (ClampMin = "0"))
	float SwirlTurns = 0.9f;

	// Cuanto se concentra la desviacion en el centro (mas alto = mas pegado a las entidades en los extremos).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo", meta = (ClampMin = "0.1", ClampMax = "4"))
	float EnvelopePower = 0.7f;

	// Grosor del nucleo claro, del brillo azul y del aura fantasmal (anchura total).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo", meta = (ClampMin = "0.1"))
	float CoreWidth = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo", meta = (ClampMin = "0.1"))
	float GlowWidth = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo", meta = (ClampMin = "0.1"))
	float AuraWidth = 28.f;

	// Grosor en los extremos respecto al centro (menos de 1 = el rayo se afina al llegar a las entidades).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo", meta = (ClampMin = "0.05", ClampMax = "2"))
	float EndWidthScale = 0.45f;

	// Cuanto se ensancha y brilla la punta del rayo mientras avanza.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo", meta = (ClampMin = "0", UIMax = "3"))
	float HeadBoost = 1.2f;

	// Cruces de planos con los que se dibuja el rayo para que se vea desde cualquier camara (1 = solo plano horizontal).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rayo", meta = (ClampMin = "1", ClampMax = "3"))
	int32 RibbonPlanes = 2;

#pragma endregion

#pragma region Ramas

	// Chispazos que salen de cada rayo y aparecen y desaparecen al parpadear.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ramas", meta = (ClampMin = "0", ClampMax = "16"))
	int32 ForksPerLink = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ramas")
	FFloatInterval ForkLength = FFloatInterval(18.f, 46.f);

	// Angulo (grados) con el que la rama se separa del rayo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ramas")
	FFloatInterval ForkAngle = FFloatInterval(25.f, 65.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ramas", meta = (ClampMin = "2", ClampMax = "20"))
	int32 ForkSegments = 7;

	// Probabilidad de que cada rama este visible en cada parpadeo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ramas", meta = (ClampMin = "0", ClampMax = "1"))
	float ForkChance = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ramas", meta = (ClampMin = "0"))
	float ForkJag = 1.f;

	// Cuanto se riza cada rama (cm de desvio en la punta). 0 = ramas rectas.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ramas")
	float ForkCurl = 16.f;

	// Grosor de las ramas respecto al rayo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ramas", meta = (ClampMin = "0.1", ClampMax = "1"))
	float ForkWidthScale = 0.55f;

#pragma endregion

#pragma region Almas

	// Orbes de alma que viajan por cada rayo, con estela, en bucle.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Almas", meta = (ClampMin = "0", ClampMax = "8"))
	int32 OrbsPerLink = 2;

	// Recorridos completos del rayo por segundo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Almas", meta = (ClampMin = "0"))
	float OrbSpeed = 0.9f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Almas", meta = (ClampMin = "1"))
	float OrbSize = 16.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Almas", meta = (ClampMin = "1"))
	float OrbTrailLength = 70.f;

	// Espiritus que se desprenden de cada entidad golpeada y suben en espiral (las almas que se escapan).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Almas", meta = (ClampMin = "0", ClampMax = "12"))
	int32 WispsPerNode = 4;

	// Altura total que suben, desde la mitad de la entidad.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Almas", meta = (ClampMin = "1"))
	float WispHeight = 130.f;

	// Radio de la espiral cuando el punto no trae radio propio.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Almas", meta = (ClampMin = "1"))
	float WispRadius = 26.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Almas", meta = (ClampMin = "0", UIMax = "5"))
	float WispTurns = 1.2f;

	// Segundos que tarda un espiritu en subir.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Almas", meta = (ClampMin = "0.1"))
	float WispDuration = 1.3f;

	// Longitud de la estela del espiritu (fraccion del recorrido).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Almas", meta = (ClampMin = "0.05", ClampMax = "1"))
	float WispLength = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Almas", meta = (ClampMin = "0.5"))
	float WispWidth = 6.f;

	// Los espiritus de una entidad no salen todos a la vez: se reparten en este margen de segundos.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Almas", meta = (ClampMin = "0"))
	float WispSpawnSpread = 0.35f;

#pragma endregion

#pragma region Suelo

	// Sello de almas bajo cada entidad golpeada (no bajo quien lanza, ver Sigil On Origin) (el circulo del suelo): aparece al llegar el rayo, gira y se apaga con la cadena.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Suelo")
	bool bSigil = true;

	// Tambien hay sello bajo el primer punto (quien lanza el hechizo).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Suelo", meta = (EditCondition = "bSigil"))
	bool bSigilOnOrigin = false;

	// Radio del sello cuando el punto no trae radio propio.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Suelo", meta = (ClampMin = "5", EditCondition = "bSigil"))
	float SigilRadius = 58.f;

	// Con actores, radio del sello = radio del actor por este numero.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Suelo", meta = (ClampMin = "0.5", EditCondition = "bSigil"))
	float SigilActorScale = 1.15f;

	// Marcas radiales entre los dos aros del sello.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Suelo", meta = (ClampMin = "0", ClampMax = "32", EditCondition = "bSigil"))
	int32 SigilTicks = 10;

	// Grados por segundo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Suelo", meta = (EditCondition = "bSigil"))
	float SigilSpin = 40.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Suelo", meta = (ClampMin = "0.5", EditCondition = "bSigil"))
	float SigilWidth = 4.f;

	// Segundos que tarda en abrirse el sello al llegar el rayo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Suelo", meta = (ClampMin = "0.02", EditCondition = "bSigil"))
	float SigilRiseTime = 0.25f;

	// Separacion sobre el suelo para que no se meta dentro del tablero.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Suelo", meta = (EditCondition = "bSigil"))
	float GroundOffset = 2.5f;

#pragma endregion

#pragma region Impacto

	// Tambien hay impacto y espiritus en la primera entidad (la que lanza el efecto).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impacto")
	bool bFirstNodeFX = true;

	// Destello en el enganche al llegar el rayo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impacto", meta = (ClampMin = "1"))
	float FlashSize = 70.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impacto", meta = (ClampMin = "0.02"))
	float FlashDuration = 0.28f;

	// Onda que se expande por el suelo al llegar el rayo. 0 = sin onda.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impacto", meta = (ClampMin = "0"))
	float RingRadius = 120.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impacto", meta = (ClampMin = "0.05"))
	float RingDuration = 0.55f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impacto", meta = (ClampMin = "0.5"))
	float RingWidth = 7.f;

	// Chispas que salen disparadas en cada impacto.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impacto", meta = (ClampMin = "0", ClampMax = "40"))
	int32 SparksPerNode = 14;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impacto")
	FFloatInterval SparkSpeed = FFloatInterval(120.f, 320.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impacto", meta = (ClampMin = "0.05"))
	float SparkLife = 0.4f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impacto")
	float SparkGravity = 500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impacto", meta = (ClampMin = "0.5"))
	float SparkWidth = 2.4f;

#pragma endregion

#pragma region Color

	// Nucleo del rayo y chispas (casi blanco, tirando a azul lavanda).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Color")
	FLinearColor CoreColor = FLinearColor(0.62f, 0.8f, 1.f);

	// Brillo azul del rayo, ramas y ondas del suelo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Color")
	FLinearColor GlowColor = FLinearColor(0.05f, 0.3f, 1.f);

	// Aura violeta fantasmal alrededor del rayo.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Color")
	FLinearColor AuraColor = FLinearColor(0.22f, 0.2f, 1.f);

	// Orbes, espiritus y marcas del sello.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Color")
	FLinearColor SoulColor = FLinearColor(0.28f, 0.48f, 1.f);

	// Destellos y puntas de chispa.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Color")
	FLinearColor FlashColor = FLinearColor(0.55f, 0.72f, 1.f);

	// Los colores van de 0 a 1; la potencia real de luz se ajusta con estas intensidades (admiten valores altos).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Color", meta = (ClampMin = "0", UIMax = "30"))
	float CoreIntensity = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Color", meta = (ClampMin = "0", UIMax = "30"))
	float GlowIntensity = 2.6f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Color", meta = (ClampMin = "0", UIMax = "30"))
	float AuraIntensity = 1.1f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Color", meta = (ClampMin = "0", UIMax = "30"))
	float SpriteIntensity = 3.5f;

	// Nitidez del borde de cada capa (mas alto = linea mas fina y nitida, mas bajo = mas difuminada).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Color", meta = (ClampMin = "0.2", UIMax = "8"))
	float CoreEdgePower = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Color", meta = (ClampMin = "0.2", UIMax = "8"))
	float GlowEdgePower = 1.6f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Color", meta = (ClampMin = "0.2", UIMax = "8"))
	float AuraEdgePower = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Color", meta = (ClampMin = "0.2", UIMax = "8"))
	float SpriteEdgePower = 2.0f;

	// Material de rayos, espiritus y aros. Parametros: Intensity y EdgePower. Color por Vertex Color (RGB) y opacidad en su alfa.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Color")
	TObjectPtr<UMaterialInterface> RibbonMaterial;

	// Material de destellos y orbes (circulo de luz). Mismos parametros que el anterior.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Color")
	TObjectPtr<UMaterialInterface> SpriteMaterial;

#pragma endregion

#pragma region Extras

	// Sistema Niagara que se lanza en cada entidad justo cuando el rayo llega a ella.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Efectos extra (Niagara)")
	TObjectPtr<UNiagaraSystem> NodeReachedFX;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Efectos extra (Niagara)", meta = (ClampMin = "0.01"))
	float ExtraFXScale = 1.f;

	// Altura sobre la base de la entidad a la que se lanza NodeReachedFX.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Efectos extra (Niagara)")
	float ExtraFXHeight = 0.f;

#pragma endregion

#pragma region Avanzado

	// Semilla del azar. 0 = cada vez distinto. Otro numero = siempre la misma forma base (los parpadeos siguen cambiando).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Avanzado")
	int32 Seed = 0;

	// Limite de tramos por rayo para que una mala combinacion de parametros no genere una barbaridad de geometria.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Avanzado", meta = (ClampMin = "8", ClampMax = "400"))
	int32 MaxSegmentsPerLink = 120;

#pragma endregion
};
