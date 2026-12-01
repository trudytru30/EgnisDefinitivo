#include "UI/StatusIconsSubsystem.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Characters/Enemy.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CapsuleComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "UI/EgnisStatusIconSettings.h"
#include "UI/StatusIconsWidget.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogEgnisStatusIcons, Log, All);

bool UStatusIconsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UStatusIconsSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	InWorld.GetTimerManager().SetTimer(ScanTimer, FTimerDelegate::CreateUObject(this, &UStatusIconsSubsystem::Scan), 0.25f, true, 0.1f);
}

void UStatusIconsSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ScanTimer);
	}
	Super::Deinitialize();
}

void UStatusIconsSubsystem::Scan()
{
	UWorld* World = GetWorld();
	const UEgnisStatusIconSettings* Settings = GetDefault<UEgnisStatusIconSettings>();
	if (!World || !Settings)
	{
		return;
	}

	if (Settings->bShowOnEnemies)
	{
		for (TActorIterator<AEnemy> It(World); It; ++It)
		{
			if (!HandledEnemies.Contains(*It))
			{
				HandledEnemies.Add(*It);
				AttachToEnemy(*It);
			}
		}
	}

	if (Settings->bShowOnHeroSlots)
	{
		UClass* SlotClass = Settings->HeroSlotClass.LoadSynchronous();
		if (!SlotClass)
		{
			return;
		}
		for (TObjectIterator<UUserWidget> It; It; ++It)
		{
			UUserWidget* Widget = *It;
			if (!Widget->IsA(SlotClass) || Widget->IsTemplate() || Widget->GetWorld() != World || HandledSlots.Contains(Widget))
			{
				continue;
			}
			HandledSlots.Add(Widget);
			AttachToHeroSlot(Widget);
		}
	}
}

void UStatusIconsSubsystem::AttachToEnemy(AEnemy* Enemy)
{
	const UEgnisStatusIconSettings* Settings = GetDefault<UEgnisStatusIconSettings>();
	USceneComponent* Root = Enemy ? Enemy->GetRootComponent() : nullptr;
	if (!Root)
	{
		return;
	}

	UWidgetComponent* HealthBar = nullptr;
	TArray<UWidgetComponent*> WidgetComponents;
	Enemy->GetComponents(WidgetComponents);
	for (UWidgetComponent* Component : WidgetComponents)
	{
		if (Component->GetFName() == Settings->EnemyHealthBarComponent)
		{
			HealthBar = Component;
			break;
		}
	}

	UWidgetComponent* Icons = NewObject<UWidgetComponent>(Enemy, TEXT("StatusIcons"));
	Icons->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Icons->SetGenerateOverlapEvents(false);
	Icons->SetCanEverAffectNavigation(false);
	Icons->SetDrawAtDesiredSize(false);
	Icons->SetWidgetClass(UStatusIconsWidget::StaticClass());

	const float Width = Settings->EnemyMaxWidth;
	const float Height = FMath::Max(Settings->EnemyIconSize, Settings->bShowEnemyShield ? Settings->EnemyShieldSize : 0.f) * 2.f + 4.f;
	Icons->SetDrawSize(FVector2D(Width, Height));

	if (HealthBar)
	{
		USceneComponent* Parent = HealthBar->GetAttachParent() ? HealthBar->GetAttachParent() : Root;
		Icons->SetupAttachment(Parent);
		Icons->SetRelativeLocation(HealthBar->GetRelativeLocation());
		Icons->SetWidgetSpace(HealthBar->GetWidgetSpace());

		const FVector2D BarSize = HealthBar->GetDrawSize();
		const FVector2D BarPivot = HealthBar->GetPivot();
		const float AboveBar = BarPivot.Y * BarSize.Y + Settings->EnemyVerticalOffset;
		Icons->SetPivot(FVector2D(BarPivot.X * BarSize.X / Width, (Height + AboveBar) / Height));
	}
	else
	{
		const UCapsuleComponent* Capsule = Enemy->FindComponentByClass<UCapsuleComponent>();
		const float Top = Capsule ? Capsule->GetUnscaledCapsuleHalfHeight() : 90.f;
		Icons->SetupAttachment(Root);
		Icons->SetRelativeLocation(FVector(0.f, 0.f, Top + Settings->EnemyHeightAboveCapsule));
		Icons->SetWidgetSpace(EWidgetSpace::Screen);
		Icons->SetPivot(FVector2D(0.5f, 1.f));
	}

	Icons->RegisterComponent();
	Enemy->AddInstanceComponent(Icons);
	Icons->InitWidget();

	if (UStatusIconsWidget* Widget = Cast<UStatusIconsWidget>(Icons->GetUserWidgetObject()))
	{
		Widget->bAlignBottom = true;
		Widget->bInteractive = false;
		Widget->SetStyle(Settings->EnemyIconSize, Settings->EnemyFontSize, Width);
		if (Settings->bShowEnemyShield)
		{
			Widget->SetShieldStyle(Settings->EnemyShieldSize, Settings->EnemyShieldFontSize);
		}
		Widget->SetCharacter(Enemy);
	}
	else
	{
		UE_LOG(LogEgnisStatusIcons, Warning, TEXT("[StatusIcons] no se pudo crear el widget de estados de %s."), *GetNameSafe(Enemy));
	}
}

void UStatusIconsSubsystem::AttachToHeroSlot(UUserWidget* HeroSlot)
{
	const UEgnisStatusIconSettings* Settings = GetDefault<UEgnisStatusIconSettings>();
	UCanvasPanel* Canvas = nullptr;
	if (HeroSlot && HeroSlot->WidgetTree)
	{
		Canvas = Cast<UCanvasPanel>(HeroSlot->WidgetTree->FindWidget(Settings->HeroSlotPanel));
		if (!Canvas)
		{
			TArray<UWidget*> Widgets;
			HeroSlot->WidgetTree->GetAllWidgets(Widgets);
			for (UWidget* Widget : Widgets)
			{
				if (UCanvasPanel* Found = Cast<UCanvasPanel>(Widget))
				{
					Canvas = Found;
					break;
				}
			}
		}
	}
	if (!Canvas)
	{
		UE_LOG(LogEgnisStatusIcons, Warning, TEXT("[StatusIcons] %s no tiene ningun Canvas Panel: no se ponen sus iconos de estado."), *GetNameSafe(HeroSlot));
		return;
	}

	UStatusIconsWidget* Widget = CreateWidget<UStatusIconsWidget>(HeroSlot, UStatusIconsWidget::StaticClass());
	if (!Widget)
	{
		return;
	}
	Widget->SetStyle(Settings->HeroIconSize, Settings->HeroFontSize, Settings->HeroMaxWidth);
	Widget->SetCharacterSource(HeroSlot, Settings->HeroSlotUnitVariable);

	if (UCanvasPanelSlot* CanvasSlot = Canvas->AddChildToCanvas(Widget))
	{
		CanvasSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		CanvasSlot->SetAlignment(FVector2D::ZeroVector);
		CanvasSlot->SetPosition(Settings->HeroSlotPosition);
		CanvasSlot->SetAutoSize(true);
		CanvasSlot->SetZOrder(100);
	}
}
