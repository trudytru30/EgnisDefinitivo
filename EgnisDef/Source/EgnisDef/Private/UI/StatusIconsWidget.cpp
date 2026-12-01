#include "UI/StatusIconsWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Cards/CardDisplaySettings.h"
#include "Characters/CharacterBase.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/StatusEffectComponent.h"
#include "Components/StatusEffectTypes.h"
#include "Components/TextBlock.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"
#include "UI/EgnisStatusIconSettings.h"

#define LOCTEXT_NAMESPACE "StatusIcons"

namespace
{
	const FCardKeyword* FindStatusKeyword(const UEgnisCardDisplaySettings* Display, EStatusType Type)
	{
		if (Display)
		{
			for (const FCardKeyword& Keyword : Display->Keywords)
			{
				if (Keyword.bIsStatus && Keyword.Status == Type)
				{
					return &Keyword;
				}
			}
		}
		return nullptr;
	}

	FString FallbackName(EStatusType Type)
	{
		FString Name = StaticEnum<EStatusType>()->GetNameStringByValue(static_cast<int64>(Type));
		Name.RemoveFromStart(TEXT("Status_"));
		return Name;
	}

	FSlateFontInfo MakeFont(int32 Size)
	{
		FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", Size);
		Font.OutlineSettings.OutlineSize = FMath::Max(1, Size / 12);
		Font.OutlineSettings.OutlineColor = FLinearColor::Black;
		return Font;
	}
}

void UStatusIconsWidget::SetCharacter(ACharacterBase* InCharacter)
{
	Character = InCharacter;
	SourceWidget.Reset();
	Refresh();
}

void UStatusIconsWidget::SetCharacterSource(UUserWidget* InSourceWidget, FName InVariable)
{
	SourceWidget = InSourceWidget;
	SourceVariable = InVariable;
	Refresh();
}

void UStatusIconsWidget::SetStyle(float InIconSize, int32 InFontSize, float InMaxWidth)
{
	IconSize = InIconSize;
	FontSize = InFontSize;
	MaxWidth = InMaxWidth;
	if (Row)
	{
		Row->SetWrapSize(MaxWidth);
	}
	Signature.Reset();
	Refresh();
}

void UStatusIconsWidget::SetShieldStyle(float InShieldSize, int32 InShieldFontSize)
{
	ShieldSize = InShieldSize;
	ShieldFontSize = InShieldFontSize;
	Signature.Reset();
	Refresh();
}

TSharedRef<SWidget> UStatusIconsWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("StatusRoot"));
		Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		WidgetTree->RootWidget = Root;

		Row = WidgetTree->ConstructWidget<UWrapBox>(UWrapBox::StaticClass(), TEXT("StatusRow"));
		Row->SetExplicitWrapSize(true);
		Row->SetWrapSize(MaxWidth);
		Row->SetInnerSlotPadding(FVector2D(4.f, 2.f));
		Row->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		if (UOverlaySlot* RowSlot = Root->AddChildToOverlay(Row))
		{
			RowSlot->SetHorizontalAlignment(HAlign_Left);
			RowSlot->SetVerticalAlignment(bAlignBottom ? VAlign_Bottom : VAlign_Top);
		}
	}
	return Super::RebuildWidget();
}

void UStatusIconsWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(RefreshTimer, FTimerDelegate::CreateUObject(this, &UStatusIconsWidget::Refresh), 0.2f, true);
	}
	Signature.Reset();
	Refresh();
}

void UStatusIconsWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RefreshTimer);
	}
	Super::NativeDestruct();
}

ACharacterBase* UStatusIconsWidget::ResolveCharacter() const
{
	if (SourceWidget.IsValid())
	{
		const FObjectPropertyBase* Property = FindFProperty<FObjectPropertyBase>(SourceWidget->GetClass(), SourceVariable);
		return Property ? Cast<ACharacterBase>(Property->GetObjectPropertyValue_InContainer(SourceWidget.Get())) : nullptr;
	}
	return Character.Get();
}

void UStatusIconsWidget::Refresh()
{
	if (!Row)
	{
		return;
	}

	TArray<FActiveStatus> Statuses;
	int32 Shield = 0;
	if (ACharacterBase* Target = ResolveCharacter())
	{
		if (const UStatusEffectComponent* StatusComp = Target->FindComponentByClass<UStatusEffectComponent>())
		{
			Statuses = StatusComp->GetActiveStatuses();
		}
		if (ShieldSize > 0.f)
		{
			Shield = FMath::RoundToInt(Target->GetCurrentShield());
		}
	}

	FString NewSignature = Shield > 0 ? FString::Printf(TEXT("S%d;"), Shield) : FString();
	for (const FActiveStatus& Status : Statuses)
	{
		NewSignature += FString::Printf(TEXT("%d:%d:%d;"), static_cast<int32>(Status.Type), Status.TurnsLeft, Status.Stacks);
	}
	if (NewSignature == Signature && !Signature.IsEmpty())
	{
		return;
	}
	Signature = NewSignature.IsEmpty() ? TEXT("-") : NewSignature;
	Rebuild(Statuses, Shield);
}

UWidget* UStatusIconsWidget::MakeShieldEntry(int32 Shield)
{
	const UEgnisStatusIconSettings* Settings = GetDefault<UEgnisStatusIconSettings>();

	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Box->SetWidthOverride(ShieldSize);
	Box->SetHeightOverride(ShieldSize);
	Box->SetVisibility(bInteractive ? ESlateVisibility::Visible : ESlateVisibility::HitTestInvisible);
	Box->SetToolTipText(FText::Format(LOCTEXT("ShieldTooltip", "Shield: {0}"), FText::AsNumber(Shield)));

	UOverlay* Layers = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
	Box->SetContent(Layers);

	const FBox2d Crop(Settings->ShieldCropMin, Settings->ShieldCropMax);
	auto AddImage = [this, Layers, Crop](const TSoftObjectPtr<UTexture2D>& Texture, const FLinearColor& Color)
	{
		if (UTexture2D* Loaded = Texture.LoadSynchronous())
		{
			// Son texturas del grupo World: asi no se quedan en un mip pequeño dentro de la UI
			Loaded->SetForceMipLevelsToBeResident(600.f);
			UImage* Image = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			FSlateBrush Brush;
			Brush.SetResourceObject(Loaded);
			Brush.ImageSize = FVector2D(ShieldSize, ShieldSize);
			Brush.SetUVRegion(Crop);
			Image->SetBrush(Brush);
			Image->SetColorAndOpacity(Color);
			if (UOverlaySlot* ImageSlot = Layers->AddChildToOverlay(Image))
			{
				ImageSlot->SetHorizontalAlignment(HAlign_Fill);
				ImageSlot->SetVerticalAlignment(VAlign_Fill);
			}
		}
	};
	AddImage(Settings->ShieldBackground, Settings->ShieldBackgroundColor);
	AddImage(Settings->ShieldFrame, Settings->ShieldFrameColor);

	FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", ShieldFontSize);
	if (UObject* FontObject = Settings->ShieldFont.LoadSynchronous())
	{
		Font = FSlateFontInfo(FontObject, ShieldFontSize);
	}
	Font.OutlineSettings.OutlineSize = FMath::Max(1, ShieldFontSize / 8);
	Font.OutlineSettings.OutlineColor = Settings->ShieldTextOutlineColor;

	UTextBlock* Number = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Number->SetText(FText::AsNumber(Shield));
	Number->SetFont(Font);
	Number->SetColorAndOpacity(FSlateColor(Settings->ShieldTextColor));
	if (UOverlaySlot* NumberSlot = Layers->AddChildToOverlay(Number))
	{
		NumberSlot->SetHorizontalAlignment(HAlign_Center);
		NumberSlot->SetVerticalAlignment(VAlign_Center);
	}
	return Box;
}

void UStatusIconsWidget::Rebuild(const TArray<FActiveStatus>& Statuses, int32 Shield)
{
	Row->ClearChildren();
	if (Shield > 0)
	{
		if (UWrapBoxSlot* ShieldSlot = Row->AddChildToWrapBox(MakeShieldEntry(Shield)))
		{
			ShieldSlot->SetVerticalAlignment(VAlign_Center);
		}
	}
	SetVisibility(Statuses.Num() == 0 && Shield <= 0 ? ESlateVisibility::Collapsed : (bInteractive ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::HitTestInvisible));

	const UEgnisCardDisplaySettings* Display = GetDefault<UEgnisCardDisplaySettings>();
	const UEgnisStatusIconSettings* Settings = GetDefault<UEgnisStatusIconSettings>();
	const FSlateFontInfo Font = MakeFont(FontSize);

	for (const FActiveStatus& Status : Statuses)
	{
		const FCardStatusDisplay* StatusDisplay = Display ? Display->Statuses.Find(Status.Type) : nullptr;
		const FCardKeyword* Keyword = FindStatusKeyword(Display, Status.Type);
		const FText Name = Keyword && !Keyword->Name.IsEmpty() ? Keyword->Name : FText::FromString(FallbackName(Status.Type));
		const FLinearColor Tint = StatusDisplay && StatusDisplay->bBeneficial
			? (Display ? Display->GoodColor : FLinearColor::Green)
			: (Display ? Display->BadColor : FLinearColor::Red);

		UHorizontalBox* Entry = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		Entry->SetVisibility(bInteractive ? ESlateVisibility::Visible : ESlateVisibility::HitTestInvisible);

		// 99 turnos o más: permanente, sin número
		const bool bTimed = Status.TurnsLeft > 0 && Status.TurnsLeft < 99;
		FText Turns;
		if (bTimed)
		{
			Turns = FText::AsNumber(Status.TurnsLeft);
		}
		else if (Status.Stacks > 1)
		{
			Turns = FText::Format(LOCTEXT("Stacks", "x{0}"), FText::AsNumber(Status.Stacks));
		}

		FText Tooltip = Keyword && !Keyword->Description.IsEmpty()
			? FText::Format(LOCTEXT("TooltipDesc", "{0}: {1}"), Name, Keyword->Description)
			: Name;
		if (bTimed)
		{
			Tooltip = FText::Format(LOCTEXT("TooltipTurns", "{0}\nTurns left: {1}"), Tooltip, FText::AsNumber(Status.TurnsLeft));
		}
		Entry->SetToolTipText(Tooltip);

		USizeBox* IconBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		IconBox->SetWidthOverride(IconSize);
		IconBox->SetHeightOverride(IconSize);
		if (UHorizontalBoxSlot* IconSlot = Entry->AddChildToHorizontalBox(IconBox))
		{
			IconSlot->SetVerticalAlignment(VAlign_Center);
		}

		UOverlay* IconOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
		IconBox->SetContent(IconOverlay);

		UImage* Background = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		Background->SetBrush(FSlateRoundedBoxBrush(Settings->BackgroundColor, IconSize * 0.5f));
		if (UOverlaySlot* BackgroundSlot = IconOverlay->AddChildToOverlay(Background))
		{
			BackgroundSlot->SetHorizontalAlignment(HAlign_Fill);
			BackgroundSlot->SetVerticalAlignment(VAlign_Fill);
		}

		UTexture2D* Texture = StatusDisplay ? StatusDisplay->Icon.LoadSynchronous() : nullptr;
		if (Texture)
		{
			UImage* Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			Icon->SetBrushFromTexture(Texture);
			Icon->SetColorAndOpacity(Tint);
			if (UOverlaySlot* IconSlot = IconOverlay->AddChildToOverlay(Icon))
			{
				IconSlot->SetPadding(FMargin(IconSize * 0.1f));
				IconSlot->SetHorizontalAlignment(HAlign_Fill);
				IconSlot->SetVerticalAlignment(VAlign_Fill);
			}
		}
		else
		{
			UTextBlock* Letters = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
			Letters->SetText(FText::FromString(Name.ToString().Left(2).ToUpper()));
			Letters->SetFont(MakeFont(FMath::Max(6, FMath::RoundToInt(IconSize * 0.4f))));
			Letters->SetColorAndOpacity(FSlateColor(Tint));
			if (UOverlaySlot* LettersSlot = IconOverlay->AddChildToOverlay(Letters))
			{
				LettersSlot->SetHorizontalAlignment(HAlign_Center);
				LettersSlot->SetVerticalAlignment(VAlign_Center);
			}
		}

		if (!Turns.IsEmpty())
		{
			UTextBlock* TurnsText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
			TurnsText->SetText(Turns);
			TurnsText->SetFont(Font);
			TurnsText->SetColorAndOpacity(FSlateColor(Settings->TurnsColor));
			if (UHorizontalBoxSlot* TurnsSlot = Entry->AddChildToHorizontalBox(TurnsText))
			{
				TurnsSlot->SetPadding(FMargin(2.f, 0.f, 0.f, 0.f));
				TurnsSlot->SetVerticalAlignment(VAlign_Center);
			}
		}

		Row->AddChildToWrapBox(Entry);
	}
}

#undef LOCTEXT_NAMESPACE
