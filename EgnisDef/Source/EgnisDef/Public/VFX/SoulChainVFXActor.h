#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SoulChainVFXActor.generated.h"

class USoulChainVFXSettings;
class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class UNiagaraSystem;
struct FRandomStream;

/** Una entidad por la que pasa el rayo (normalmente, una pieza). */
USTRUCT(BlueprintType)
struct FSoulChainNode
{
	GENERATED_BODY()

	// Posicion en el mundo de la BASE de la entidad (a ras de suelo).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SoulChain")
	FVector Location = FVector::ZeroVector;

	// Altura de la entidad (para saber por donde engancha el rayo). Negativo = usar AttachHeightFallback del DataAsset.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SoulChain")
	float Height = -1.f;

	// Radio de la entidad (para el tamano del sello del suelo). Negativo = usar SigilRadius del DataAsset.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SoulChain")
	float Radius = -1.f;

	// Solo importa en el primer punto (el origen, normalmente quien lanza el hechizo), que por defecto no lleva sello:
	// activalo si ese primer punto es en realidad un objetivo.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SoulChain")
	bool bAlwaysSigil = false;
};

UENUM(BlueprintType)
enum class ESoulChainPhase : uint8
{
	Idle UMETA(DisplayName = "Parado"),
	Growing UMETA(DisplayName = "Saltando entre entidades"),
	Holding UMETA(DisplayName = "Cadena completa"),
	Fading UMETA(DisplayName = "Apagandose"),
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FSoulChainNodeReachedSignature, int32, NodeIndex, FVector, Location);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FSoulChainSignature);

/**
 * VFX de cadena de almas: una cadena de energia espiritual azul violacea que recorre varias entidades una a una, deja un
 * sello de almas bajo cada una y suelta espiritus que se escapan hacia arriba.
 *
 * Uso desde gameplay (C++ o Blueprint):
 *   ASoulChainVFXActor::SpawnSoulChainThroughActors(this, Settings, { Lanzador, Objetivo1, Objetivo2 });
 *   ASoulChainVFXActor::SpawnSoulChainThroughPoints(this, Settings, { PosA, PosB, PosC });
 * El actor se destruye solo al terminar. OnNodeReached avisa cuando el rayo llega a cada entidad (el momento bueno
 * para aplicar el dano / estado de la carta).
 *
 * Uso para disenar: arrastra el actor a un nivel, asignale un DataAsset de Settings, mueve los Preview Points y pulsa
 * "Preview In Editor" en el panel de detalles (con Realtime activado en el viewport).
 */
UCLASS(Blueprintable)
class EGNISDEF_API ASoulChainVFXActor : public AActor
{
	GENERATED_BODY()

public:
	ASoulChainVFXActor();

	// ===== Lanzar el efecto =====

	/** Crea el efecto pasando posiciones sueltas (base de cada entidad, a ras de suelo). Se destruye solo al terminar. */
	UFUNCTION(BlueprintCallable, Category = "Soul Chain VFX", meta = (WorldContext = "WorldContextObject"))
	static ASoulChainVFXActor* SpawnSoulChainThroughPoints(const UObject* WorldContextObject, USoulChainVFXSettings* InSettings, const TArray<FVector>& Points);

	/** Crea el efecto pasando puntos con altura y radio propios. Se destruye solo al terminar. */
	UFUNCTION(BlueprintCallable, Category = "Soul Chain VFX", meta = (WorldContext = "WorldContextObject"))
	static ASoulChainVFXActor* SpawnSoulChainThroughNodes(const UObject* WorldContextObject, USoulChainVFXSettings* InSettings, const TArray<FSoulChainNode>& InNodes);

	/** Crea el efecto pasando actores (piezas), en orden: el primero es el origen. Se destruye solo al terminar. */
	UFUNCTION(BlueprintCallable, Category = "Soul Chain VFX", meta = (WorldContext = "WorldContextObject"))
	static ASoulChainVFXActor* SpawnSoulChainThroughActors(const UObject* WorldContextObject, USoulChainVFXSettings* InSettings, const TArray<AActor*>& Actors);

	/** Convierte un actor en un punto de la cadena (base del actor + altura y radio segun su colision). */
	UFUNCTION(BlueprintCallable, Category = "Soul Chain VFX")
	static FSoulChainNode MakeSoulChainNodeFromActor(const AActor* Actor, const USoulChainVFXSettings* InSettings);

	/** (Re)lanza el efecto en este actor con estos puntos. */
	UFUNCTION(BlueprintCallable, Category = "Soul Chain VFX")
	void PlayThroughNodes(const TArray<FSoulChainNode>& InNodes);

	UFUNCTION(BlueprintCallable, Category = "Soul Chain VFX")
	void PlayThroughPoints(const TArray<FVector>& Points);

	UFUNCTION(BlueprintCallable, Category = "Soul Chain VFX")
	void PlayThroughActors(const TArray<AActor*>& Actors);

	/** Empieza a apagar la cadena ya (aunque siga saltando). Necesario si el DataAsset tiene bStayUntilRelease. */
	UFUNCTION(BlueprintCallable, Category = "Soul Chain VFX")
	void Release();

	/** Corta el efecto en seco y borra todo. No lanza OnFinished. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Soul Chain VFX")
	void StopAndClear();

	/** Avanza el efecto a mano. Tick lo llama solo; sirve para previsualizar o para tests. */
	UFUNCTION(BlueprintCallable, Category = "Soul Chain VFX")
	void AdvanceEffect(float DeltaSeconds);

	/** Lanza el efecto en el editor usando Preview Actors (si hay) o Preview Points. El viewport debe estar en Realtime. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Soul Chain VFX")
	void PreviewInEditor();

	UFUNCTION(BlueprintPure, Category = "Soul Chain VFX")
	ESoulChainPhase GetPhase() const { return Phase; }

	/** Numero de entidades por las que pasa el rayo (el origen cuenta). */
	UFUNCTION(BlueprintPure, Category = "Soul Chain VFX")
	int32 GetNodeCount() const { return ActiveNodes.Num(); }

	/** Posicion en el mundo (base de la entidad) del punto NodeIndex. Vector cero si no existe. */
	UFUNCTION(BlueprintPure, Category = "Soul Chain VFX")
	FVector GetNodeLocation(int32 NodeIndex) const { return ActiveNodes.IsValidIndex(NodeIndex) ? ActiveNodes[NodeIndex].Location : FVector::ZeroVector; }

	/** Si la entidad NodeIndex lleva sello en el suelo. */
	UFUNCTION(BlueprintPure, Category = "Soul Chain VFX")
	bool HasSigil(int32 NodeIndex) const { return NodeFX.IsValidIndex(NodeIndex) && NodeFX[NodeIndex].SigilOuter.Points > 0; }

	/** Segundos (ya con PlayRate aplicado) desde que empezo el efecto hasta que el rayo llega a la entidad. -1 si no existe. */
	UFUNCTION(BlueprintPure, Category = "Soul Chain VFX")
	float GetNodeArrivalTime(int32 NodeIndex) const;

	// ===== Configuracion =====

	// DataAsset con todos los parametros visuales y de ritmo.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Soul Chain VFX")
	TObjectPtr<USoulChainVFXSettings> Settings;

	// Destruir el actor cuando el efecto termina. Los Spawn... lo activan solos; dejalo apagado en actores colocados a mano.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Soul Chain VFX")
	bool bAutoDestroy = false;

	// Lanzar el efecto al empezar la partida usando Preview Actors / Preview Points.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Soul Chain VFX|Preview")
	bool bPlayOnBeginPlay = false;

	// Repetir el efecto en bucle al terminar (para ajustar parametros mirando el resultado).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Soul Chain VFX|Preview")
	bool bLoop = false;

	// Puntos de prueba, relativos al actor. Se pueden mover con el gizmo en el viewport.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Soul Chain VFX|Preview", meta = (MakeEditWidget = true))
	TArray<FVector> PreviewPoints;

	// Actores de prueba del nivel. Si hay alguno, se usan en vez de los Preview Points.
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Soul Chain VFX|Preview")
	TArray<TObjectPtr<AActor>> PreviewActors;

	// ===== Eventos =====

	// El rayo acaba de llegar a la entidad NodeIndex (la 0 es el origen y salta nada mas empezar).
	UPROPERTY(BlueprintAssignable, Category = "Soul Chain VFX")
	FSoulChainNodeReachedSignature OnNodeReached;

	// El rayo ha pasado ya por todas las entidades.
	UPROPERTY(BlueprintAssignable, Category = "Soul Chain VFX")
	FSoulChainSignature OnChainComplete;

	// La cadena empieza a apagarse.
	UPROPERTY(BlueprintAssignable, Category = "Soul Chain VFX")
	FSoulChainSignature OnReleaseStarted;

	// El efecto ha terminado y ya no queda nada en pantalla.
	UPROPERTY(BlueprintAssignable, Category = "Soul Chain VFX")
	FSoulChainSignature OnFinished;

	// ===== AActor =====
	virtual void Tick(float DeltaSeconds) override;
	virtual bool ShouldTickIfViewportsOnly() const override;
	virtual void PreSave(FObjectPreSaveContext SaveContext) override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "Soul Chain VFX|Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, Category = "Soul Chain VFX|Components")
	TObjectPtr<UProceduralMeshComponent> Mesh;

private:
	// Secciones de la malla: cada una con su material (aura, brillo, nucleo, destellos).
	enum ESection { SecAura, SecGlow, SecCore, SecSprite, NumSections };

	struct FSection
	{
		TArray<FVector> V, N;
		TArray<FVector2D> UV;
		TArray<FLinearColor> C;
		TArray<int32> T;
		bool bDirty = false;
	};

	/** Cinta de varios puntos (con uno o varios planos cruzados) reservada en una seccion. */
	struct FRibbon
	{
		int32 Section = SecGlow, First = 0, Points = 0, Planes = 1;
		bool bShown = false;
	};

	/** Destello: tres planos cruzados con un circulo de luz. */
	struct FSprite
	{
		int32 First = 0;
		bool bShown = false;
	};

	struct FFork { int32 Index = 0; float Side = 1.f; FRibbon Glow, Core; };
	struct FOrb { float Phase = 0.f; FRibbon Trail; FSprite Head; };
	struct FWisp { float Delay = 0.f, Angle = 0.f, Dir = 1.f, RadiusScale = 1.f, HeightScale = 1.f; FRibbon Ribbon, Core; };
	struct FSpark { FVector Dir = FVector::UpVector; float Speed = 0.f; FRibbon Ribbon; };

	struct FLink
	{
		int32 From = 0, To = 0, NumSeg = 0, SeedKey = 0;
		float Start = 0.f, Duration = 0.f, Arrival = 0.f, Dist = 0.f;
		FVector A = FVector::ZeroVector, B = FVector::ZeroVector;
		FRibbon Aura, Glow, Core;
		FSprite HeadSprite;
		TArray<FFork> Forks;
		TArray<FOrb> Orbs;
		TArray<FVector> Points; // camino actual completo del rayo (mundo)
	};

	struct FNodeFX
	{
		float Time = 0.f, Radius = 0.f, BodyRadius = -1.f;
		FVector Base = FVector::ZeroVector, Attach = FVector::ZeroVector;
		float Height = 0.f;
		bool bHasFX = false;
		int32 FadeLink = -1; // rayo cuyo apagado marca el del sello (-1 = ninguno)
		FSprite Flash;
		FRibbon Ring, SigilOuter, SigilInner;
		TArray<FRibbon> SigilTicks;
		TArray<FWisp> Wisps;
		TArray<FSpark> Sparks;
	};

	TArray<FSoulChainNode> ActiveNodes;
	TArray<FLink> Links;
	TArray<FNodeFX> NodeFX;
	TArray<float> NodeArrivalTimes;
	TArray<int32> NodeEventOrder; // nodos ordenados por hora de llegada
	FSection Sections[NumSections];
	TArray<FVector> ScratchP, ScratchAura;
	TArray<float> ScratchW, ScratchA;

	ESoulChainPhase Phase = ESoulChainPhase::Idle;
	float EffectTime = 0.f;
	float LastArrival = 0.f;
	float HoldEndTime = 0.f;
	float ReleaseTime = 0.f;
	float EndTime = 0.f;
	int32 NextNodeEvent = 0;
	int32 BuildSeed = 0;
	bool bGeometryBuilt = false;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MIDs[4];

	// ---- Generacion ----
	void StartEffect(const TArray<FSoulChainNode>& InNodes);
	void ClearGeometry();
	void BuildChain();
	void BuildNodeFX(int32 NodeIndex, FRandomStream& Rng);
	void CommitGeometry();
	FRibbon AllocRibbon(int32 Section, int32 Points, int32 Planes);
	FSprite AllocSprite();
	FVector AttachPoint(const FSoulChainNode& Node) const;
	float NodeSigilRadius(const FSoulChainNode& Node) const;

	// ---- Escritura de geometria (mundo) ----
	void WriteRibbon(FRibbon& Ribbon, const TArray<FVector>& P, const TArray<float>& HalfWidth, const TArray<float>& Alpha, const FLinearColor& Color);
	void HideRibbon(FRibbon& Ribbon);
	void WriteSprite(FSprite& Sprite, const FVector& Center, float HalfSize, const FLinearColor& Color, float Alpha);
	void HideSprite(FSprite& Sprite);

	// ---- Animacion ----
	void UpdateVisuals();
	void UpdateLink(int32 LinkIndex);
	void UpdateNodeFX(int32 NodeIndex);
	void HideLink(FLink& Link);
	void HideNodeFX(FNodeFX& Node);
	float LinkFadeStart(int32 LinkIndex) const;
	float LinkFadeFactor(int32 LinkIndex) const;
	float NodeFadeFactor(const FNodeFX& Node) const;
	float ComputeEndTime() const;
	void SpawnNodeFX(int32 NodeIndex) const;
	void FinishEffect();
	bool IsEditorPreviewWorld() const;
};
