#include "VFX/SoulChainVFXActor.h"

#include "VFX/SoulChainVFXSettings.h"
#include "ProceduralMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RandomStream.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "UObject/ObjectSaveContext.h"

DEFINE_LOG_CATEGORY_STATIC(LogSoulChainVFX, Log, All);

namespace SoulChainVFX
{
	const FVector Up(0.0, 0.0, 1.0);
	const FName IntensityParam(TEXT("Intensity"));
	const FName EdgePowerParam(TEXT("EdgePower"));
	constexpr int32 CircleSegments = 40;
	constexpr int32 WispPoints = 20;
	constexpr int32 OrbTrailPoints = 8;
	constexpr float Never = TNumericLimits<float>::Max();

	float EaseOutCubic(float X)
	{
		const float Inv = 1.f - X;
		return 1.f - Inv * Inv * Inv;
	}

	float Smooth(float X)
	{
		X = FMath::Clamp(X, 0.f, 1.f);
		return X * X * (3.f - 2.f * X);
	}

	// Seno sin picos negativos (vale 0 en los extremos), elevado a Power.
	float Bell(float U, float Power)
	{
		return FMath::Pow(FMath::Max(FMath::Sin(UE_PI * U), 0.f), Power);
	}

	float RandIn(FRandomStream& Rng, const FFloatInterval& Range)
	{
		return Rng.FRandRange(FMath::Min(Range.Min, Range.Max), FMath::Max(Range.Min, Range.Max));
	}

	int32 MixSeed(int32 A, int32 B, int32 C)
	{
		return static_cast<int32>(HashCombineFast(HashCombineFast(::GetTypeHash(A), ::GetTypeHash(B)), ::GetTypeHash(C)));
	}

	// Punto del camino en U (0..1 a lo largo de toda su longitud).
	FVector SamplePath(const TArray<FVector>& Path, float U)
	{
		const float X = FMath::Clamp(U, 0.f, 1.f) * (Path.Num() - 1);
		const int32 Index = FMath::Min(static_cast<int32>(X), Path.Num() - 2);
		return FMath::Lerp(Path[Index], Path[Index + 1], X - Index);
	}

	UWorld* WorldOf(const UObject* Context)
	{
		return GEngine ? GEngine->GetWorldFromContextObject(Context, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	}

	TArray<FSoulChainNode> ToNodes(const TArray<FVector>& Points)
	{
		TArray<FSoulChainNode> Nodes;
		Nodes.Reserve(Points.Num());
		for (const FVector& Point : Points)
		{
			Nodes.AddDefaulted_GetRef().Location = Point;
		}
		return Nodes;
	}

	// Actor transitorio que se destruye solo al acabar el efecto.
	ASoulChainVFXActor* SpawnChain(UWorld* World, USoulChainVFXSettings* Settings, const FVector& Location)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;

		ASoulChainVFXActor* Chain = World->SpawnActor<ASoulChainVFXActor>(ASoulChainVFXActor::StaticClass(), FTransform(Location), Params);
		if (Chain)
		{
			Chain->Settings = Settings;
			Chain->bAutoDestroy = true;
		}
		return Chain;
	}
}

using namespace SoulChainVFX;

ASoulChainVFXActor::ASoulChainVFXActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SceneRoot->SetMobility(EComponentMobility::Movable);
	SetRootComponent(SceneRoot);

	// Toda la geometria se escribe directamente en coordenadas de mundo, asi que la malla ignora la transformacion del actor.
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(SceneRoot);
	Mesh->SetUsingAbsoluteLocation(true);
	Mesh->SetUsingAbsoluteRotation(true);
	Mesh->SetUsingAbsoluteScale(true);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->CanCharacterStepUpOn = ECB_No;
	Mesh->bUseAsyncCooking = false;
	Mesh->SetCastShadow(false);

	PreviewPoints = { FVector(0.0, 0.0, 0.0), FVector(250.0, 0.0, 0.0), FVector(380.0, 180.0, 0.0), FVector(180.0, 320.0, 0.0) };
}

// ============================================================================
// Lanzar el efecto
// ============================================================================

ASoulChainVFXActor* ASoulChainVFXActor::SpawnSoulChainThroughNodes(const UObject* WorldContextObject, USoulChainVFXSettings* InSettings, const TArray<FSoulChainNode>& InNodes)
{
	UWorld* World = WorldOf(WorldContextObject);
	if (!World || !InSettings || InNodes.Num() == 0)
	{
		UE_LOG(LogSoulChainVFX, Warning, TEXT("SpawnSoulChain: falta el mundo, el DataAsset de Settings o la lista de puntos esta vacia."));
		return nullptr;
	}

	ASoulChainVFXActor* Chain = SpawnChain(World, InSettings, InNodes[0].Location);
	if (Chain)
	{
		Chain->PlayThroughNodes(InNodes);
	}
	return Chain;
}

ASoulChainVFXActor* ASoulChainVFXActor::SpawnSoulChainThroughPoints(const UObject* WorldContextObject, USoulChainVFXSettings* InSettings, const TArray<FVector>& Points)
{
	return SpawnSoulChainThroughNodes(WorldContextObject, InSettings, ToNodes(Points));
}

ASoulChainVFXActor* ASoulChainVFXActor::SpawnSoulChainThroughActors(const UObject* WorldContextObject, USoulChainVFXSettings* InSettings, const TArray<AActor*>& Actors)
{
	UWorld* World = WorldOf(WorldContextObject);
	AActor* const* FirstActor = Actors.FindByPredicate([](const AActor* Actor) { return IsValid(Actor); });
	if (!World || !InSettings || !FirstActor)
	{
		UE_LOG(LogSoulChainVFX, Warning, TEXT("SpawnSoulChainThroughActors: falta el mundo, el DataAsset de Settings o no hay ningun actor valido."));
		return nullptr;
	}

	ASoulChainVFXActor* Chain = SpawnChain(World, InSettings, MakeSoulChainNodeFromActor(*FirstActor, InSettings).Location);
	if (Chain)
	{
		Chain->PlayThroughActors(Actors);
	}
	return Chain;
}

FSoulChainNode ASoulChainVFXActor::MakeSoulChainNodeFromActor(const AActor* Actor, const USoulChainVFXSettings* InSettings)
{
	FSoulChainNode Node;
	if (!IsValid(Actor))
	{
		return Node;
	}

	FVector Origin, Extent;
	Actor->GetActorBounds(true, Origin, Extent);
	if (Extent.IsNearlyZero())
	{
		Actor->GetActorBounds(false, Origin, Extent); // sin colision: todo lo visible
	}

	const FVector ActorLocation = Actor->GetActorLocation();
	const bool bHasBounds = !Extent.IsNearlyZero();

	// XY del actor, Z de la base de sus bounds (las piezas tienen el pivote en el centro de la capsula).
	Node.Location = FVector(ActorLocation.X, ActorLocation.Y, bHasBounds ? Origin.Z - Extent.Z : ActorLocation.Z);
	if (InSettings && InSettings->bUseActorBounds && bHasBounds)
	{
		Node.Height = 2.f * Extent.Z;
		Node.Radius = FMath::Max(Extent.X, Extent.Y);
	}
	return Node;
}

void ASoulChainVFXActor::PlayThroughNodes(const TArray<FSoulChainNode>& InNodes)
{
	StartEffect(InNodes);
}

void ASoulChainVFXActor::PlayThroughPoints(const TArray<FVector>& Points)
{
	StartEffect(ToNodes(Points));
}

void ASoulChainVFXActor::PlayThroughActors(const TArray<AActor*>& Actors)
{
	TArray<FSoulChainNode> NewNodes;
	for (AActor* Actor : Actors)
	{
		if (IsValid(Actor))
		{
			NewNodes.Add(MakeSoulChainNodeFromActor(Actor, Settings));
		}
	}
	StartEffect(NewNodes);
}

void ASoulChainVFXActor::PreviewInEditor()
{
	TArray<AActor*> ValidActors;
	for (AActor* Actor : PreviewActors)
	{
		if (IsValid(Actor))
		{
			ValidActors.Add(Actor);
		}
	}
	if (ValidActors.Num() > 0)
	{
		PlayThroughActors(ValidActors);
		return;
	}

	TArray<FVector> WorldPoints;
	const FTransform ActorTransform = GetActorTransform();
	for (const FVector& LocalPoint : PreviewPoints)
	{
		WorldPoints.Add(ActorTransform.TransformPosition(LocalPoint));
	}
	PlayThroughPoints(WorldPoints);
}

void ASoulChainVFXActor::BeginPlay()
{
	Super::BeginPlay();
	if (bPlayOnBeginPlay)
	{
		PreviewInEditor();
	}
}

void ASoulChainVFXActor::StartEffect(const TArray<FSoulChainNode>& InNodes)
{
	// Copia local: InNodes puede ser nuestro propio ActiveNodes (bucle) y ClearGeometry no debe pisarlo.
	const TArray<FSoulChainNode> NodesCopy = InNodes;

	Phase = ESoulChainPhase::Idle;
	ClearGeometry();

	if (!Settings)
	{
		UE_LOG(LogSoulChainVFX, Warning, TEXT("%s: no tiene DataAsset de Settings asignado, no se puede lanzar la cadena de almas."), *GetName());
		return;
	}
	if (NodesCopy.Num() == 0)
	{
		UE_LOG(LogSoulChainVFX, Warning, TEXT("%s: la lista de puntos esta vacia."), *GetName());
		return;
	}
	if (!Settings->RibbonMaterial || !Settings->SpriteMaterial)
	{
		UE_LOG(LogSoulChainVFX, Warning, TEXT("%s: al DataAsset le falta RibbonMaterial o SpriteMaterial, el rayo no se vera bien."), *GetName());
	}

	ActiveNodes = NodesCopy;
	BuildChain();

	EffectTime = 0.f;
	NextNodeEvent = 0;
	ReleaseTime = Never;
	Phase = ESoulChainPhase::Growing;
	EndTime = ComputeEndTime();
	UpdateVisuals();
}

void ASoulChainVFXActor::StopAndClear()
{
	Phase = ESoulChainPhase::Idle;
	ClearGeometry();
}

float ASoulChainVFXActor::GetNodeArrivalTime(int32 NodeIndex) const
{
	if (!NodeArrivalTimes.IsValidIndex(NodeIndex))
	{
		return -1.f;
	}
	return NodeArrivalTimes[NodeIndex] / (Settings ? FMath::Max(Settings->PlayRate, 0.05f) : 1.f);
}

// ============================================================================
// Generacion
// ============================================================================

void ASoulChainVFXActor::ClearGeometry()
{
	if (Mesh)
	{
		Mesh->ClearAllMeshSections();
	}
	for (FSection& Section : Sections)
	{
		Section = FSection();
	}
	ActiveNodes.Reset();
	Links.Reset();
	NodeFX.Reset();
	NodeArrivalTimes.Reset();
	NodeEventOrder.Reset();
	LastArrival = 0.f;
	bGeometryBuilt = false;
}

FVector ASoulChainVFXActor::AttachPoint(const FSoulChainNode& Node) const
{
	const float Height = Node.Height >= 0.f ? Node.Height * Settings->AttachHeightScale : Settings->AttachHeightFallback;
	return Node.Location + Up * Height;
}

float ASoulChainVFXActor::NodeSigilRadius(const FSoulChainNode& Node) const
{
	return Node.Radius >= 0.f ? FMath::Max(Node.Radius * Settings->SigilActorScale, 10.f) : Settings->SigilRadius;
}

ASoulChainVFXActor::FRibbon ASoulChainVFXActor::AllocRibbon(int32 Section, int32 Points, int32 Planes)
{
	FSection& S = Sections[Section];
	FRibbon Ribbon;
	Ribbon.Section = Section;
	Ribbon.First = S.V.Num();
	Ribbon.Points = Points;
	Ribbon.Planes = Planes;

	for (int32 Point = 0; Point < Points; ++Point)
	{
		const double V = Points > 1 ? static_cast<double>(Point) / (Points - 1) : 0.0;
		for (int32 Plane = 0; Plane < Planes; ++Plane)
		{
			for (int32 Side = 0; Side < 2; ++Side)
			{
				S.V.Add(FVector::ZeroVector);
				S.N.Add(Up);
				S.UV.Add(FVector2D(Side, V));
				S.C.Add(FLinearColor(0.f, 0.f, 0.f, 0.f));
			}
		}
	}
	for (int32 Point = 0; Point < Points - 1; ++Point)
	{
		for (int32 Plane = 0; Plane < Planes; ++Plane)
		{
			const int32 A = Ribbon.First + (Point * Planes + Plane) * 2;
			const int32 B = Ribbon.First + ((Point + 1) * Planes + Plane) * 2;
			S.T.Append({ A, A + 1, B, A + 1, B + 1, B });
		}
	}
	return Ribbon;
}

ASoulChainVFXActor::FSprite ASoulChainVFXActor::AllocSprite()
{
	FSection& S = Sections[SecSprite];
	FSprite Sprite;
	Sprite.First = S.V.Num();
	for (int32 Plane = 0; Plane < 3; ++Plane)
	{
		const int32 Base = S.V.Num();
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			S.V.Add(FVector::ZeroVector);
			S.N.Add(Up);
			S.UV.Add(FVector2D(Corner == 1 || Corner == 2 ? 1.0 : 0.0, Corner >= 2 ? 1.0 : 0.0));
			S.C.Add(FLinearColor(0.f, 0.f, 0.f, 0.f));
		}
		S.T.Append({ Base, Base + 1, Base + 2, Base, Base + 2, Base + 3 });
	}
	return Sprite;
}

void ASoulChainVFXActor::BuildChain()
{
	const USoulChainVFXSettings& S = *Settings;
	BuildSeed = S.Seed != 0 ? S.Seed : FMath::Rand();
	FRandomStream Rng(BuildSeed);

	const int32 NumNodes = ActiveNodes.Num();
	const bool bChain = S.Mode == ESoulChainMode::Chain;
	const int32 Planes = FMath::Clamp(S.RibbonPlanes, 1, 3);

	NodeArrivalTimes.Init(0.f, NumNodes);

	// ---- Rayos: de una entidad a la siguiente ----
	float PreviousArrival = 0.f;
	for (int32 To = 1; To < NumNodes; ++To)
	{
		const int32 LinkIndex = To - 1;
		FLink& L = Links.AddDefaulted_GetRef();
		L.From = bChain ? To - 1 : 0;
		L.To = To;
		L.SeedKey = LinkIndex + 1;
		L.A = AttachPoint(ActiveNodes[L.From]);
		L.B = AttachPoint(ActiveNodes[L.To]);
		L.Dist = FVector::Dist(L.A, L.B);
		L.Duration = FMath::Max(S.TimingMode == ESoulChainTiming::FixedDurationPerLink ? S.LinkDuration : L.Dist / S.TravelSpeed, 0.03f);
		L.Start = bChain ? (LinkIndex == 0 ? 0.f : PreviousArrival + S.NodePause) : LinkIndex * S.FanStagger;
		L.Arrival = L.Start + L.Duration;
		PreviousArrival = L.Arrival;
		NodeArrivalTimes[To] = L.Arrival;
		LastArrival = FMath::Max(LastArrival, L.Arrival);

		L.NumSeg = FMath::Clamp(FMath::CeilToInt(L.Dist / S.SegmentLength), 4, S.MaxSegmentsPerLink);
		L.Aura = AllocRibbon(SecAura, L.NumSeg + 1, Planes);
		L.Glow = AllocRibbon(SecGlow, L.NumSeg + 1, Planes);
		L.Core = AllocRibbon(SecCore, L.NumSeg + 1, Planes);
		L.HeadSprite = AllocSprite();

		const int32 ForkPoints = FMath::Clamp(S.ForkSegments, 2, 20) + 1;
		for (int32 Fork = 0; Fork < S.ForksPerLink; ++Fork)
		{
			FFork& F = L.Forks.AddDefaulted_GetRef();
			F.Index = Rng.RandRange(1, L.NumSeg - 1);
			F.Side = Rng.FRand() < 0.5f ? -1.f : 1.f;
			F.Glow = AllocRibbon(SecGlow, ForkPoints, Planes);
			F.Core = AllocRibbon(SecCore, ForkPoints, Planes);
		}
		for (int32 Orb = 0; Orb < S.OrbsPerLink; ++Orb)
		{
			FOrb& O = L.Orbs.AddDefaulted_GetRef();
			O.Phase = (Orb + Rng.FRand() * 0.5f) / S.OrbsPerLink;
			O.Trail = AllocRibbon(SecAura, OrbTrailPoints, Planes);
			O.Head = AllocSprite();
		}
	}

	// ---- Efectos de cada entidad (destello, onda, sello, espiritus, chispas) ----
	NodeFX.SetNum(NumNodes);
	for (int32 Node = 0; Node < NumNodes; ++Node)
	{
		BuildNodeFX(Node, Rng);
	}

	NodeEventOrder.Reset();
	for (int32 Node = 0; Node < NumNodes; ++Node)
	{
		NodeEventOrder.Add(Node);
	}
	NodeEventOrder.StableSort([this](int32 A, int32 B) { return NodeArrivalTimes[A] < NodeArrivalTimes[B]; });

	CommitGeometry();
	bGeometryBuilt = true;

	UE_LOG(LogSoulChainVFX, Verbose, TEXT("%s: cadena generada con %d entidades -> %d rayos, %d vertices. Llega al final en %.2fs."),
		*GetName(), NumNodes, Links.Num(), Sections[SecAura].V.Num() + Sections[SecGlow].V.Num() + Sections[SecCore].V.Num() + Sections[SecSprite].V.Num(), LastArrival);
}

void ASoulChainVFXActor::BuildNodeFX(int32 NodeIndex, FRandomStream& Rng)
{
	const USoulChainVFXSettings& S = *Settings;
	const FSoulChainNode& Node = ActiveNodes[NodeIndex];
	FNodeFX& N = NodeFX[NodeIndex];

	N.Time = NodeArrivalTimes[NodeIndex];
	N.Base = Node.Location;
	N.Attach = AttachPoint(Node);
	N.Radius = NodeSigilRadius(Node);
	N.BodyRadius = Node.Radius >= 0.f ? Node.Radius * 0.9f : S.WispRadius;
	N.Height = Node.Height >= 0.f ? Node.Height : S.AttachHeightFallback / FMath::Max(S.AttachHeightScale, 0.1f);
	N.bHasFX = NodeIndex > 0 || S.bFirstNodeFX || ActiveNodes.Num() == 1;
	N.FadeLink = Links.Num() > 0 ? FMath::Clamp(NodeIndex - 1, 0, Links.Num() - 1) : -1;
	if (!N.bHasFX)
	{
		return;
	}

	N.Flash = AllocSprite();
	if (S.RingRadius > 0.f)
	{
		N.Ring = AllocRibbon(SecGlow, CircleSegments + 1, 1);
	}
	// El origen (quien lanza) no lleva sello salvo que se pida.
	if (S.bSigil && (NodeIndex > 0 || S.bSigilOnOrigin || Node.bAlwaysSigil))
	{
		N.SigilOuter = AllocRibbon(SecGlow, CircleSegments + 1, 1);
		N.SigilInner = AllocRibbon(SecGlow, CircleSegments + 1, 1);
		for (int32 Tick = 0; Tick < S.SigilTicks; ++Tick)
		{
			N.SigilTicks.Add(AllocRibbon(SecGlow, 2, 1));
		}
	}
	for (int32 Wisp = 0; Wisp < S.WispsPerNode; ++Wisp)
	{
		FWisp& W = N.Wisps.AddDefaulted_GetRef();
		W.Delay = Rng.FRand() * S.WispSpawnSpread;
		W.Angle = Rng.FRandRange(0.f, 2.f * UE_PI);
		W.Dir = Rng.FRand() < 0.5f ? -1.f : 1.f;
		W.RadiusScale = Rng.FRandRange(0.7f, 1.2f);
		W.HeightScale = Rng.FRandRange(0.8f, 1.15f);
		W.Ribbon = AllocRibbon(SecAura, WispPoints, 2);
		W.Core = AllocRibbon(SecGlow, WispPoints, 2);
	}
	for (int32 Spark = 0; Spark < S.SparksPerNode; ++Spark)
	{
		FSpark& Sp = N.Sparks.AddDefaulted_GetRef();
		const float Azimuth = Rng.FRandRange(0.f, 2.f * UE_PI);
		const float Elevation = FMath::DegreesToRadians(Rng.FRandRange(15.f, 75.f));
		Sp.Dir = FVector(FMath::Cos(Azimuth) * FMath::Cos(Elevation), FMath::Sin(Azimuth) * FMath::Cos(Elevation), FMath::Sin(Elevation));
		Sp.Speed = RandIn(Rng, S.SparkSpeed);
		Sp.Ribbon = AllocRibbon(SecCore, 3, 2);
	}
}

void ASoulChainVFXActor::CommitGeometry()
{
	const USoulChainVFXSettings& S = *Settings;

	Mesh->ClearAllMeshSections();
	for (int32 Section = 0; Section < NumSections; ++Section)
	{
		FSection& Sec = Sections[Section];
		if (Sec.V.Num() > 0)
		{
			Mesh->CreateMeshSection_LinearColor(Section, Sec.V, Sec.T, Sec.N, Sec.UV, Sec.C, TArray<FProcMeshTangent>(), false, false);
		}
	}

	// Un material dinamico por capa: mismo material, distinta nitidez e intensidad.
	struct FLayer { int32 Section; UMaterialInterface* Material; float Intensity, EdgePower; };
	const FLayer LayerList[NumSections] = {
		{ SecAura, S.RibbonMaterial, S.AuraIntensity, S.AuraEdgePower },
		{ SecGlow, S.RibbonMaterial, S.GlowIntensity, S.GlowEdgePower },
		{ SecCore, S.RibbonMaterial, S.CoreIntensity, S.CoreEdgePower },
		{ SecSprite, S.SpriteMaterial, S.SpriteIntensity, S.SpriteEdgePower },
	};
	for (const FLayer& Layer : LayerList)
	{
		MIDs[Layer.Section] = nullptr;
		if (Layer.Material && Sections[Layer.Section].V.Num() > 0)
		{
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Layer.Material, this);
			MID->SetScalarParameterValue(IntensityParam, Layer.Intensity);
			MID->SetScalarParameterValue(EdgePowerParam, Layer.EdgePower);
			Mesh->SetMaterial(Layer.Section, MID);
			MIDs[Layer.Section] = MID;
		}
	}
}

// ============================================================================
// Escritura de geometria (siempre en coordenadas de mundo)
// ============================================================================

void ASoulChainVFXActor::WriteRibbon(FRibbon& Ribbon, const TArray<FVector>& P, const TArray<float>& HalfWidth, const TArray<float>& Alpha, const FLinearColor& Color)
{
	FSection& S = Sections[Ribbon.Section];
	const int32 Num = Ribbon.Points;
	FVector PreviousTangent = FVector::ForwardVector;

	for (int32 Point = 0; Point < Num; ++Point)
	{
		FVector Tangent = (P[FMath::Min(Point + 1, Num - 1)] - P[FMath::Max(Point - 1, 0)]).GetSafeNormal();
		if (Tangent.IsNearlyZero())
		{
			Tangent = PreviousTangent;
		}
		PreviousTangent = Tangent;

		// Los planos giran alrededor del tangente: asi la cinta se ve desde cualquier camara.
		const FVector Reference = FMath::Abs(Tangent.Z) > 0.92 ? FVector::ForwardVector : Up;
		const FVector Axis1 = FVector::CrossProduct(Tangent, Reference).GetSafeNormal();
		const FVector Axis2 = FVector::CrossProduct(Tangent, Axis1);
		const FLinearColor Tint(Color.R, Color.G, Color.B, Alpha[Point]);

		for (int32 Plane = 0; Plane < Ribbon.Planes; ++Plane)
		{
			const double Angle = UE_DOUBLE_PI * Plane / Ribbon.Planes;
			const FVector Side = (Axis1 * FMath::Cos(Angle) + Axis2 * FMath::Sin(Angle)) * HalfWidth[Point];
			const int32 Index = Ribbon.First + (Point * Ribbon.Planes + Plane) * 2;
			S.V[Index] = P[Point] + Side;
			S.V[Index + 1] = P[Point] - Side;
			S.C[Index] = S.C[Index + 1] = Tint;
		}
	}
	S.bDirty = Ribbon.bShown = true;
}

void ASoulChainVFXActor::HideRibbon(FRibbon& Ribbon)
{
	if (!Ribbon.bShown)
	{
		return;
	}
	FSection& S = Sections[Ribbon.Section];
	for (int32 Index = Ribbon.First, End = Ribbon.First + Ribbon.Points * Ribbon.Planes * 2; Index < End; ++Index)
	{
		S.C[Index].A = 0.f;
	}
	S.bDirty = true;
	Ribbon.bShown = false;
}

void ASoulChainVFXActor::WriteSprite(FSprite& Sprite, const FVector& Center, float HalfSize, const FLinearColor& Color, float Alpha)
{
	FSection& S = Sections[SecSprite];
	// Tres planos cruzados: horizontal y dos verticales.
	static const FVector Axes[3][2] = {
		{ FVector(1, 0, 0), FVector(0, 1, 0) },
		{ FVector(1, 0, 0), FVector(0, 0, 1) },
		{ FVector(0, 1, 0), FVector(0, 0, 1) },
	};
	static const FVector2D Corners[4] = { FVector2D(-1, -1), FVector2D(1, -1), FVector2D(1, 1), FVector2D(-1, 1) };

	const FLinearColor Tint(Color.R, Color.G, Color.B, Alpha);
	for (int32 Plane = 0; Plane < 3; ++Plane)
	{
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			const int32 Index = Sprite.First + Plane * 4 + Corner;
			S.V[Index] = Center + (Axes[Plane][0] * Corners[Corner].X + Axes[Plane][1] * Corners[Corner].Y) * HalfSize;
			S.C[Index] = Tint;
		}
	}
	S.bDirty = Sprite.bShown = true;
}

void ASoulChainVFXActor::HideSprite(FSprite& Sprite)
{
	if (!Sprite.bShown)
	{
		return;
	}
	FSection& S = Sections[SecSprite];
	for (int32 Index = Sprite.First; Index < Sprite.First + 12; ++Index)
	{
		S.C[Index].A = 0.f;
	}
	S.bDirty = true;
	Sprite.bShown = false;
}

// ============================================================================
// Animacion
// ============================================================================

float ASoulChainVFXActor::LinkFadeStart(int32 LinkIndex) const
{
	const float Natural = Settings->bKeepChainUntilEnd ? Never : Links[LinkIndex].Arrival + Settings->LinkLifetime;
	return FMath::Min(Natural, ReleaseTime + LinkIndex * Settings->FadeStagger);
}

float ASoulChainVFXActor::LinkFadeFactor(int32 LinkIndex) const
{
	return 1.f - Smooth((EffectTime - LinkFadeStart(LinkIndex)) / Settings->LinkFade);
}

// El sello va con el rayo que llega a la entidad; sin rayos (una sola entidad) se apaga por su cuenta.
float ASoulChainVFXActor::NodeFadeFactor(const FNodeFX& Node) const
{
	if (Node.FadeLink >= 0)
	{
		return LinkFadeFactor(Node.FadeLink);
	}
	const float Start = FMath::Min(Settings->bStayUntilRelease ? Never : Node.Time + Settings->HoldDuration, ReleaseTime);
	return 1.f - Smooth((EffectTime - Start) / Settings->LinkFade);
}

float ASoulChainVFXActor::ComputeEndTime() const
{
	const USoulChainVFXSettings& S = *Settings;
	float End = 0.f;
	for (int32 Index = 0; Index < Links.Num(); ++Index)
	{
		const float Start = LinkFadeStart(Index);
		if (Start >= Never * 0.5f)
		{
			return Never; // la cadena se queda hasta que alguien llame a Release()
		}
		End = FMath::Max(End, Start + S.LinkFade);
	}
	for (const FNodeFX& N : NodeFX)
	{
		if (!N.bHasFX || N.Time > ReleaseTime) // tras Release() las entidades a las que no se llego no cuentan
		{
			continue;
		}
		float Duration = FMath::Max(S.FlashDuration, S.RingRadius > 0.f ? S.RingDuration : 0.f);
		Duration = FMath::Max(Duration, S.WispsPerNode > 0 ? S.WispSpawnSpread + S.WispDuration * (1.f + S.WispLength) : 0.f);
		Duration = FMath::Max(Duration, S.SparksPerNode > 0 ? S.SparkLife : 0.f);
		End = FMath::Max(End, N.Time + Duration);

		if (N.SigilOuter.Points > 0)
		{
			const float Start = N.FadeLink >= 0 ? LinkFadeStart(N.FadeLink)
				: FMath::Min(S.bStayUntilRelease ? Never : N.Time + S.HoldDuration, ReleaseTime);
			if (Start >= Never * 0.5f)
			{
				return Never;
			}
			End = FMath::Max(End, Start + S.LinkFade);
		}
	}
	return End;
}

void ASoulChainVFXActor::HideLink(FLink& L)
{
	HideRibbon(L.Aura);
	HideRibbon(L.Glow);
	HideRibbon(L.Core);
	HideSprite(L.HeadSprite);
	for (FFork& F : L.Forks)
	{
		HideRibbon(F.Glow);
		HideRibbon(F.Core);
	}
	for (FOrb& O : L.Orbs)
	{
		HideRibbon(O.Trail);
		HideSprite(O.Head);
	}
}

void ASoulChainVFXActor::HideNodeFX(FNodeFX& N)
{
	HideSprite(N.Flash);
	HideRibbon(N.Ring);
	HideRibbon(N.SigilOuter);
	HideRibbon(N.SigilInner);
	for (FRibbon& Tick : N.SigilTicks)
	{
		HideRibbon(Tick);
	}
	for (FWisp& W : N.Wisps)
	{
		HideRibbon(W.Ribbon);
		HideRibbon(W.Core);
	}
	for (FSpark& Sp : N.Sparks)
	{
		HideRibbon(Sp.Ribbon);
	}
}

void ASoulChainVFXActor::UpdateLink(int32 LinkIndex)
{
	FLink& L = Links[LinkIndex];
	const USoulChainVFXSettings& S = *Settings;

	// Tras Release() el rayo que aun no habia llegado se queda donde estaba.
	const float Growth = FMath::Clamp((FMath::Min(EffectTime, ReleaseTime) - L.Start) / L.Duration, 0.f, 1.f);
	const float Fade = LinkFadeFactor(LinkIndex);
	if (Growth <= 0.f || Fade <= 0.f)
	{
		HideLink(L);
		return;
	}

	const int32 NumSeg = L.NumSeg;
	const int32 Step = FMath::FloorToInt(EffectTime * S.FlickerRate);
	FRandomStream Rng(MixSeed(BuildSeed, L.SeedKey, Step)); // la forma cambia a saltos, como un parpadeo
	const float Flicker = 1.f - S.FlickerDepth * Rng.FRand();

	const FVector Dir = L.B - L.A;
	const FVector Forward = Dir.GetSafeNormal(1.e-4, FVector::ForwardVector);
	const FVector Right = FVector::CrossProduct(Forward, Up).GetSafeNormal(1.e-4, FVector::RightVector);
	const FVector Vert = FVector::CrossProduct(Right, Forward);
	const float WaveFreq = S.WaveFrequency * L.Dist / 100.f;
	const float SeedOffset = L.SeedKey * 17.31f;

	// ---- Camino completo: arco + ondulacion suave (continua) + zigzag (a saltos) ----
	L.Points.SetNum(NumSeg + 1);
	ScratchAura.SetNum(NumSeg + 1);
	for (int32 Point = 0; Point <= NumSeg; ++Point)
	{
		const float U = static_cast<float>(Point) / NumSeg;
		const float Envelope = Bell(U, S.EnvelopePower);
		const FVector Base = L.A + Dir * U + Up * (4.f * U * (1.f - U) * S.ArcHeight);
		const float WaveR = FMath::PerlinNoise2D(FVector2D(U * WaveFreq + SeedOffset, EffectTime * S.WaveSpeed));
		const float WaveV = FMath::PerlinNoise2D(FVector2D(U * WaveFreq + SeedOffset + 57.3f, EffectTime * S.WaveSpeed * 1.1f + 11.7f));
		const FVector Smooth = (Right * WaveR + Vert * (WaveV * 0.6f)) * S.WaveAmplitude;
		const float JagR = Rng.FRandRange(-1.f, 1.f);
		const float JagV = Rng.FRandRange(-1.f, 1.f);
		const FVector Jag = (Right * JagR + Vert * (JagV * 0.7f)) * (S.JagAmplitude * S.Jaggedness);
		// Serpenteo en S que fluye hacia el objetivo: lo que da el aspecto de energia viva y no de descarga electrica.
		const float SwirlPhase = 2.f * UE_PI * (U * L.Dist / 100.f * S.SwirlTurns - EffectTime * S.WaveSpeed * 0.6f) + SeedOffset;
		const FVector Swirl = (Right * FMath::Sin(SwirlPhase) + Vert * (0.5f * FMath::Cos(SwirlPhase))) * S.SwirlAmplitude;
		L.Points[Point] = Base + (Smooth + Swirl + Jag) * Envelope;
		ScratchAura[Point] = Base + (Smooth * 0.6f + Swirl) * Envelope;
	}

	// ---- Punta: mientras crece solo se ve hasta ella ----
	const bool bFull = Growth >= 1.f;
	const float HeadIndex = Growth * NumSeg;
	const int32 Head0 = FMath::Clamp(FMath::FloorToInt(HeadIndex), 0, NumSeg - 1);
	const float HeadFrac = HeadIndex - Head0;
	const FVector Tip = FMath::Lerp(L.Points[Head0], L.Points[Head0 + 1], HeadFrac);
	const FVector TipAura = FMath::Lerp(ScratchAura[Head0], ScratchAura[Head0 + 1], HeadFrac);
	const int32 Visible = bFull ? NumSeg + 1 : Head0 + 2;

	const auto WriteLayer = [&](FRibbon& Ribbon, const TArray<FVector>& Source, const FVector& TipPosition, float Width, const FLinearColor& Color, float AlphaScale)
	{
		ScratchP.SetNum(NumSeg + 1);
		ScratchW.SetNum(NumSeg + 1);
		ScratchA.SetNum(NumSeg + 1);
		for (int32 Point = 0; Point <= NumSeg; ++Point)
		{
			const float U = static_cast<float>(Point) / NumSeg;
			const bool bShown = Point < Visible;
			const float HeadTerm = bFull ? 0.f : Smooth(1.f - (Growth - U) / 0.18f);
			const float EndScale = FMath::Lerp(S.EndWidthScale, 1.f, Bell(U, 0.5f));
			ScratchP[Point] = Point < Visible - 1 ? Source[Point] : TipPosition;
			ScratchW[Point] = bShown ? Width * 0.5f * EndScale * FMath::Lerp(0.6f, 1.f, Fade) * (1.f + S.HeadBoost * 0.5f * HeadTerm) : 0.f;
			ScratchA[Point] = bShown ? FMath::Min(Fade * AlphaScale, 1.f) : 0.f;
		}
		WriteRibbon(Ribbon, ScratchP, ScratchW, ScratchA, Color);
	};
	WriteLayer(L.Aura, ScratchAura, TipAura, S.AuraWidth, S.AuraColor, 0.5f * (0.6f + 0.4f * Flicker));
	WriteLayer(L.Glow, L.Points, Tip, S.GlowWidth, S.GlowColor, 0.9f * Flicker);
	WriteLayer(L.Core, L.Points, Tip, S.CoreWidth, S.CoreColor, Flicker);

	if (bFull)
	{
		HideSprite(L.HeadSprite);
	}
	else
	{
		WriteSprite(L.HeadSprite, Tip, S.GlowWidth * 1.1f, S.FlashColor, Fade * Flicker);
	}

	// ---- Ramas: chispazos que salen del rayo y aparecen y desaparecen al parpadear ----
	for (FFork& F : L.Forks)
	{
		// Siempre se gastan los mismos numeros al azar, se vea la rama o no.
		const bool bVisible = Rng.FRand() < S.ForkChance;
		const float Angle = RandIn(Rng, S.ForkAngle) * F.Side;
		const float Roll = Rng.FRandRange(0.f, 2.f * UE_PI);
		const float Length = RandIn(Rng, S.ForkLength);
		const int32 Segments = F.Glow.Points - 1;

		const FVector Origin = L.Points[F.Index];
		const FVector Tangent = (L.Points[F.Index + 1] - L.Points[F.Index - 1]).GetSafeNormal(1.e-4, Forward);
		const FVector ForkAxis = Right * FMath::Cos(Roll) + Vert * FMath::Sin(Roll);
		const FVector ForkDir = Tangent.RotateAngleAxis(Angle, ForkAxis);
		const FVector CurlDir = FVector::CrossProduct(ForkDir, ForkAxis).GetSafeNormal() * F.Side;
		ScratchP.SetNum(Segments + 1);
		ScratchW.SetNum(Segments + 1);
		ScratchA.SetNum(Segments + 1);
		for (int32 Point = 0; Point <= Segments; ++Point)
		{
			const float T = static_cast<float>(Point) / Segments;
			const float JagR = Rng.FRandRange(-1.f, 1.f);
			const float JagV = Rng.FRandRange(-1.f, 1.f);
			ScratchP[Point] = Origin + ForkDir * (Length * T) + CurlDir * (S.ForkCurl * T * T) + (Right * JagR + Vert * JagV) * (S.ForkJag * T);
			ScratchW[Point] = S.GlowWidth * 0.5f * S.ForkWidthScale * (1.f - 0.8f * T);
			ScratchA[Point] = FMath::Pow(1.f - T, 1.3f) * Fade * Flicker;
		}

		if (bVisible && F.Index < Visible - 1)
		{
			WriteRibbon(F.Glow, ScratchP, ScratchW, ScratchA, S.GlowColor);
			for (float& Width : ScratchW)
			{
				Width *= S.CoreWidth / S.GlowWidth;
			}
			WriteRibbon(F.Core, ScratchP, ScratchW, ScratchA, S.CoreColor);
		}
		else
		{
			HideRibbon(F.Glow);
			HideRibbon(F.Core);
		}
	}

	// ---- Orbes de alma: viajan por el rayo en bucle con una estela ----
	const float TrailU = S.OrbTrailLength / FMath::Max(L.Dist, 1.f);
	for (FOrb& O : L.Orbs)
	{
		const float U = FMath::Frac(O.Phase + S.OrbSpeed * (EffectTime - L.Start));
		if (U > Growth)
		{
			HideRibbon(O.Trail);
			HideSprite(O.Head);
			continue;
		}

		const float OrbAlpha = Fade * Bell(U, 0.5f);
		ScratchP.SetNum(OrbTrailPoints);
		ScratchW.SetNum(OrbTrailPoints);
		ScratchA.SetNum(OrbTrailPoints);
		for (int32 Point = 0; Point < OrbTrailPoints; ++Point)
		{
			const float Q = static_cast<float>(Point) / (OrbTrailPoints - 1);
			ScratchP[Point] = SamplePath(L.Points, FMath::Max(U - TrailU * Q, 0.f)) + Up * 3.f;
			ScratchW[Point] = S.OrbSize * 0.28f * (1.f - 0.9f * Q);
			ScratchA[Point] = OrbAlpha * FMath::Pow(1.f - Q, 1.5f);
		}
		WriteRibbon(O.Trail, ScratchP, ScratchW, ScratchA, S.SoulColor);
		WriteSprite(O.Head, SamplePath(L.Points, U) + Up * 3.f, S.OrbSize * 0.5f * (0.85f + 0.15f * FMath::Sin(EffectTime * 14.f + O.Phase * 6.28f)), S.SoulColor, OrbAlpha);
	}
}

void ASoulChainVFXActor::UpdateNodeFX(int32 NodeIndex)
{
	FNodeFX& N = NodeFX[NodeIndex];
	if (!N.bHasFX)
	{
		return;
	}
	const float Tau = EffectTime - N.Time;
	if (Tau < 0.f || N.Time > ReleaseTime) // tras Release() las entidades a las que no se llego no se tocan
	{
		HideNodeFX(N);
		return;
	}
	const USoulChainVFXSettings& S = *Settings;

	// Aro horizontal (en el plano del suelo) alrededor del centro de la entidad.
	const auto FillCircle = [&](const FVector& Center, float Radius, float StartAngle, float HalfWidth, float Alpha)
	{
		ScratchP.SetNum(CircleSegments + 1);
		ScratchW.Init(HalfWidth, CircleSegments + 1);
		ScratchA.Init(Alpha, CircleSegments + 1);
		for (int32 Point = 0; Point <= CircleSegments; ++Point)
		{
			const float Angle = StartAngle + 2.f * UE_PI * Point / CircleSegments;
			ScratchP[Point] = Center + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Radius;
		}
	};

	// ---- Destello en el enganche ----
	if (Tau < S.FlashDuration)
	{
		const float X = Tau / S.FlashDuration;
		WriteSprite(N.Flash, N.Attach, S.FlashSize * 0.5f * (0.35f + 0.65f * EaseOutCubic(X)), S.FlashColor, FMath::Square(1.f - X));
	}
	else
	{
		HideSprite(N.Flash);
	}

	// ---- Onda que se expande por el suelo ----
	if (N.Ring.Points > 0)
	{
		if (Tau < S.RingDuration)
		{
			const float X = Tau / S.RingDuration;
			FillCircle(N.Base + Up * S.GroundOffset, S.RingRadius * (0.12f + 0.88f * EaseOutCubic(X)), 0.f, S.RingWidth * 0.5f * (1.f - 0.6f * X), FMath::Pow(1.f - X, 1.5f));
			WriteRibbon(N.Ring, ScratchP, ScratchW, ScratchA, S.GlowColor);
		}
		else
		{
			HideRibbon(N.Ring);
		}
	}

	// ---- Sello de almas: el circulo del suelo, se abre al llegar el rayo, gira y se apaga con la cadena ----
	if (N.SigilOuter.Points > 0)
	{
		const float Rise = Smooth(Tau / S.SigilRiseTime);
		const float Alpha = Rise * NodeFadeFactor(N);
		if (Alpha <= 0.f)
		{
			HideRibbon(N.SigilOuter);
			HideRibbon(N.SigilInner);
			for (FRibbon& Tick : N.SigilTicks)
			{
				HideRibbon(Tick);
			}
		}
		else
		{
			const float Radius = N.Radius * (0.6f + 0.4f * Rise);
			const float Spin = FMath::DegreesToRadians(S.SigilSpin) * Tau;
			const FVector Center = N.Base + Up * S.GroundOffset;

			FillCircle(Center, Radius, Spin, S.SigilWidth * 0.5f, Alpha * (0.85f + 0.15f * FMath::Sin(Tau * 5.f)));
			WriteRibbon(N.SigilOuter, ScratchP, ScratchW, ScratchA, S.GlowColor);
			FillCircle(Center, Radius * 0.72f, -Spin * 0.6f, S.SigilWidth * 0.3f, Alpha * 0.8f);
			WriteRibbon(N.SigilInner, ScratchP, ScratchW, ScratchA, S.SoulColor);

			for (int32 Tick = 0; Tick < N.SigilTicks.Num(); ++Tick)
			{
				const float Angle = Spin + 2.f * UE_PI * Tick / N.SigilTicks.Num();
				const FVector Radial(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
				ScratchP = { Center + Radial * (Radius * 0.76f), Center + Radial * (Radius * 0.97f) };
				ScratchW = { S.SigilWidth * 0.35f, S.SigilWidth * 0.35f };
				ScratchA = { Alpha * 0.9f, Alpha * 0.9f };
				WriteRibbon(N.SigilTicks[Tick], ScratchP, ScratchW, ScratchA, S.SoulColor);
			}
		}
	}

	// ---- Espiritus: las almas que se escapan de la entidad subiendo en espiral ----
	for (FWisp& W : N.Wisps)
	{
		const float Q = (Tau - W.Delay) / S.WispDuration; // posicion de la cabeza del espiritu en su recorrido (0..1)
		if (Q < 0.f || Q > 1.f + S.WispLength)
		{
			HideRibbon(W.Ribbon);
			HideRibbon(W.Core);
			continue;
		}

		const float StartHeight = N.Height * 0.35f;
		const float Radius = FMath::Max(N.BodyRadius, 1.f) * W.RadiusScale;
		ScratchP.SetNum(WispPoints);
		ScratchW.SetNum(WispPoints);
		ScratchA.SetNum(WispPoints);
		for (int32 Point = 0; Point < WispPoints; ++Point)
		{
			const float Along = static_cast<float>(Point) / (WispPoints - 1);
			const float Angle = W.Angle + W.Dir * S.WispTurns * 2.f * UE_PI * Along;
			const float Turn = Radius * (1.f - 0.45f * Along);
			ScratchP[Point] = N.Base + FVector(FMath::Cos(Angle) * Turn, FMath::Sin(Angle) * Turn, StartHeight + S.WispHeight * W.HeightScale * Along);
			const float Tail = Q - S.WispLength;
			const float Alpha = (Along <= Q && Along >= Tail) ? FMath::Pow((Along - Tail) / S.WispLength, 0.8f) : 0.f;
			ScratchA[Point] = Alpha;
			ScratchW[Point] = S.WispWidth * 0.5f * (0.25f + 0.75f * Alpha);
		}
		WriteRibbon(W.Ribbon, ScratchP, ScratchW, ScratchA, S.SoulColor);
		// Hilo brillante en el centro del halo: la llama del espiritu.
		for (float& Width : ScratchW)
		{
			Width *= 0.3f;
		}
		WriteRibbon(W.Core, ScratchP, ScratchW, ScratchA, S.FlashColor);
	}

	// ---- Chispas disparadas por el impacto ----
	for (FSpark& Sp : N.Sparks)
	{
		if (Tau >= S.SparkLife)
		{
			HideRibbon(Sp.Ribbon);
			continue;
		}
		const auto PositionAt = [&](float T)
		{
			T = FMath::Max(T, 0.f);
			return N.Attach + Sp.Dir * (Sp.Speed * T) - Up * (0.5f * S.SparkGravity * T * T);
		};
		const float X = Tau / S.SparkLife;
		const float TailTime = 0.06f;
		ScratchP = { PositionAt(Tau), PositionAt(Tau - TailTime * 0.5f), PositionAt(Tau - TailTime) };
		ScratchW = { S.SparkWidth * 0.5f * (1.f - X), S.SparkWidth * 0.35f * (1.f - X), S.SparkWidth * 0.1f * (1.f - X) };
		ScratchA = { 1.f - X, 0.8f * (1.f - X), 0.3f * (1.f - X) };
		WriteRibbon(Sp.Ribbon, ScratchP, ScratchW, ScratchA, S.CoreColor);
	}
}

void ASoulChainVFXActor::UpdateVisuals()
{
	if (!Settings || !bGeometryBuilt)
	{
		return;
	}
	for (int32 Index = 0; Index < Links.Num(); ++Index)
	{
		UpdateLink(Index);
	}
	for (int32 Index = 0; Index < NodeFX.Num(); ++Index)
	{
		UpdateNodeFX(Index);
	}

	static const TArray<FVector> NoNormals;
	static const TArray<FVector2D> NoUVs;
	static const TArray<FProcMeshTangent> NoTangents;
	for (int32 Section = 0; Section < NumSections; ++Section)
	{
		FSection& Sec = Sections[Section];
		if (Sec.bDirty)
		{
			Sec.bDirty = false;
			Mesh->UpdateMeshSection_LinearColor(Section, Sec.V, NoNormals, NoUVs, Sec.C, NoTangents, false);
		}
	}
}

void ASoulChainVFXActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AdvanceEffect(DeltaSeconds);
}

bool ASoulChainVFXActor::ShouldTickIfViewportsOnly() const
{
	return Phase != ESoulChainPhase::Idle && IsEditorPreviewWorld();
}

bool ASoulChainVFXActor::IsEditorPreviewWorld() const
{
	const UWorld* World = GetWorld();
	return World && (World->WorldType == EWorldType::Editor || World->WorldType == EWorldType::EditorPreview);
}

void ASoulChainVFXActor::PreSave(FObjectPreSaveContext SaveContext)
{
	// Que una previsualizacion en el editor no se quede guardada dentro del nivel.
	if (Phase != ESoulChainPhase::Idle && IsEditorPreviewWorld())
	{
		StopAndClear();
	}
	Super::PreSave(SaveContext);
}

void ASoulChainVFXActor::AdvanceEffect(float DeltaSeconds)
{
	if (Phase == ESoulChainPhase::Idle || !Settings || !bGeometryBuilt)
	{
		return;
	}

	EffectTime += FMath::Max(DeltaSeconds, 0.f) * FMath::Max(Settings->PlayRate, 0.05f);

	// Los listeners de los eventos pueden parar o destruir el efecto: se comprueba tras cada aviso.
	const auto Stopped = [this]() { return !IsValid(this) || Phase == ESoulChainPhase::Idle || !Settings; };

	// Avisos de llegada a cada entidad (las que quedan tras un Release() ya no llegan).
	while (NextNodeEvent < NodeEventOrder.Num() && EffectTime >= NodeArrivalTimes[NodeEventOrder[NextNodeEvent]])
	{
		const int32 NodeIndex = NodeEventOrder[NextNodeEvent++];
		if (NodeArrivalTimes[NodeIndex] > ReleaseTime)
		{
			continue;
		}
		if (NodeFX[NodeIndex].bHasFX)
		{
			SpawnNodeFX(NodeIndex);
		}
		OnNodeReached.Broadcast(NodeIndex, ActiveNodes[NodeIndex].Location);
		if (Stopped())
		{
			return;
		}
	}

	if (Phase == ESoulChainPhase::Growing && EffectTime >= LastArrival && NextNodeEvent >= NodeEventOrder.Num())
	{
		Phase = ESoulChainPhase::Holding;
		HoldEndTime = EffectTime + Settings->HoldDuration;
		OnChainComplete.Broadcast();
		if (Stopped())
		{
			return;
		}
	}

	if (Phase == ESoulChainPhase::Holding && !Settings->bStayUntilRelease && EffectTime >= HoldEndTime)
	{
		Release();
		if (Stopped())
		{
			return;
		}
	}

	if (EffectTime >= EndTime)
	{
		FinishEffect();
		return;
	}
	UpdateVisuals();
}

void ASoulChainVFXActor::Release()
{
	if (Phase == ESoulChainPhase::Idle || Phase == ESoulChainPhase::Fading || !Settings)
	{
		return;
	}
	ReleaseTime = EffectTime;
	Phase = ESoulChainPhase::Fading;
	EndTime = ComputeEndTime();
	OnReleaseStarted.Broadcast();
}

void ASoulChainVFXActor::FinishEffect()
{
	const TArray<FSoulChainNode> LoopNodes = ActiveNodes;

	Phase = ESoulChainPhase::Idle;
	ClearGeometry();

	OnFinished.Broadcast();
	if (!IsValid(this) || Phase != ESoulChainPhase::Idle)
	{
		return; // un listener nos ha destruido o ha relanzado el efecto
	}

	if (bAutoDestroy)
	{
		Destroy();
	}
	else if (bLoop && Settings && LoopNodes.Num() > 0)
	{
		StartEffect(LoopNodes);
	}
}

void ASoulChainVFXActor::SpawnNodeFX(int32 NodeIndex) const
{
	if (!Settings || !Settings->NodeReachedFX || !ActiveNodes.IsValidIndex(NodeIndex))
	{
		return;
	}
	const FVector Location = ActiveNodes[NodeIndex].Location + Up * Settings->ExtraFXHeight;
	UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Settings->NodeReachedFX, Location, FRotator::ZeroRotator, FVector(Settings->ExtraFXScale));
}
