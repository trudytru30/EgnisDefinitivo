#include "LevelDataAssetCustomization.h"
#include "CoreAndSystems/LevelDataAsset.h"
#include "CoreAndSystems/TileSetDataAsset.h"
#include "Environment/ObstacleBase.h"
#include "EgnisBlockoutImporter.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Editor.h"
#include "PropertyHandle.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSegmentedControl.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "LevelDataAssetCustomization"

namespace
{
    using FWeakLevel = TWeakObjectPtr<ULevelDataAsset>;

    constexpr float CellSize = 44.f;

    const FLinearColor AllowedColor(0.20f, 1.00f, 0.30f);
    const FLinearColor BlockedColor(1.00f, 0.15f, 0.15f);
    const FLinearColor BigObstacleColor(1.00f, 0.75f, 0.10f);

    enum class EGridEditMode : uint8
    {
        TileTypes,
        Paint,
        Placement,
        Objectives
    };

    enum class EObjective : uint8
    {
        None,
        EscortStart,
        EscortEnd,
        Protect,
        Destroy
    };

    // Se guardan fuera de la customización porque ésta se vuelve a crear cada vez que se refresca el panel
    EGridEditMode GEditMode = EGridEditMode::TileTypes;
    EObjective GObjectiveTool = EObjective::EscortStart;
    ETileType GPaintType = ETileType::Water;

    // ===== Tipos de casilla =====

    struct FTileStyle
    {
        ETileType Type;
        FText Name;
        FLinearColor Color;
        FLinearColor TextColor;
    };

    FLinearColor GetTileColor(ETileType Type)
    {
        switch (Type)
        {
        case ETileType::Void:              return FLinearColor(0.02f, 0.02f, 0.02f);
        case ETileType::Normal:            return FLinearColor(0.20f, 0.45f, 0.18f);
        case ETileType::Obstacle:          return FLinearColor(0.30f, 0.30f, 0.30f);
        case ETileType::DamagingObstacle:  return FLinearColor(0.65f, 0.10f, 0.10f);
        case ETileType::BreakableObstacle: return FLinearColor(0.45f, 0.28f, 0.12f);
        case ETileType::ExplosiveObstacle: return FLinearColor(0.90f, 0.45f, 0.05f);
        case ETileType::Water:             return FLinearColor(0.08f, 0.25f, 0.70f);
        case ETileType::WaterPlatform:     return FLinearColor(0.25f, 0.55f, 0.70f);
        case ETileType::Ice:               return FLinearColor(0.75f, 0.92f, 1.00f);
        case ETileType::Fog:               return FLinearColor(0.55f, 0.50f, 0.65f);
        case ETileType::Limited:           return FLinearColor(0.85f, 0.75f, 0.35f);
        case ETileType::BigObstacle:       return FLinearColor(0.16f, 0.12f, 0.22f);
        default:                           return FLinearColor::White;
        }
    }

    // Todos los tipos, en el orden del enum. Se calcula una vez: la cuadrícula lo consulta en cada fotograma
    const TArray<FTileStyle>& GetTileStyles()
    {
        static const TArray<FTileStyle> Styles = []()
        {
            TArray<FTileStyle> Result;
            const UEnum* TileEnum = StaticEnum<ETileType>();
            for (int32 Index = 0; Index < TileEnum->NumEnums() - 1; ++Index) // el último es ETileType_MAX
            {
                const ETileType Type = static_cast<ETileType>(TileEnum->GetValueByIndex(Index));
                const FLinearColor Color = GetTileColor(Type);
                Result.Add({ Type, TileEnum->GetDisplayNameTextByIndex(Index), Color,
                    Color.GetLuminance() > 0.5f ? FLinearColor::Black : FLinearColor::White });
            }
            return Result;
        }();
        return Styles;
    }

    int32 GetTileStyleIndex(ETileType Type)
    {
        return FMath::Max(0, GetTileStyles().IndexOfByPredicate([Type](const FTileStyle& Style) { return Style.Type == Type; }));
    }

    void SetTile(ULevelDataAsset& Level, const FTileCoord& Tile, ETileType Type, const FText& UndoText)
    {
        if (Level.GetTileType(Tile) == Type)
        {
            return;
        }

        const FScopedTransaction Transaction(UndoText);
        Level.Modify();
        Level.ResizeGrid();
        if (Level.GridRows.IsValidIndex(Tile.Y) && Level.GridRows[Tile.Y].Columns.IsValidIndex(Tile.X))
        {
            Level.GridRows[Tile.Y].Columns[Tile.X] = Type;
        }
    }

    void CycleTile(ULevelDataAsset& Level, const FTileCoord& Tile, int32 Step)
    {
        const TArray<FTileStyle>& Styles = GetTileStyles();
        const int32 NextIndex = (GetTileStyleIndex(Level.GetTileType(Tile)) + Step + Styles.Num()) % Styles.Num();
        SetTile(Level, Tile, Styles[NextIndex].Type, LOCTEXT("ChangeTileType", "Cambiar tipo de casilla"));
    }

    void PaintTile(ULevelDataAsset& Level, const FTileCoord& Tile, bool bErase)
    {
        SetTile(Level, Tile, bErase ? ETileType::Normal : GPaintType, LOCTEXT("PaintTile", "Pintar casilla"));
    }

    // ===== Enemigos y obstáculos grandes =====

    FText GetShortName(const UClass* Class, const TCHAR* Prefix)
    {
        FString Name = Class->GetName();
        Name.RemoveFromEnd(TEXT("_C"));
        Name.RemoveFromStart(Prefix);
        return FText::FromString(Name);
    }

    const FEnemySpawnInfo* FindEnemy(const ULevelDataAsset& Level, const FTileCoord& Tile)
    {
        return Level.EnemiesToSpawn.FindByPredicate([&Tile](const FEnemySpawnInfo& Enemy) { return Enemy.SpawnCoord == Tile; });
    }

    FText GetEnemyName(const FEnemySpawnInfo& Enemy)
    {
        return Enemy.EnemyClass ? GetShortName(Enemy.EnemyClass, TEXT("BP_Enemy_")) : LOCTEXT("EnemyWithoutClass", "Enemigo ?");
    }

    TArray<UTileSetDataAsset*> GetTileSets()
    {
        TArray<FAssetData> Found;
        IAssetRegistry::GetChecked().GetAssetsByClass(UTileSetDataAsset::StaticClass()->GetClassPathName(), Found, true);

        TArray<UTileSetDataAsset*> TileSets;
        for (const FAssetData& Data : Found)
        {
            if (UTileSetDataAsset* TileSet = Cast<UTileSetDataAsset>(Data.GetAsset()))
            {
                TileSets.Add(TileSet);
            }
        }
        return TileSets;
    }

    // Obstáculo que le toca a una casilla BigObstacle. Null = no encaja en ninguna forma del Tile Set
    const FBigObstaclePlacement* FindBigObstacle(const ULevelDataAsset& Level, const FTileCoord& Tile)
    {
        static TWeakObjectPtr<UTileSetDataAsset> TileSet;
        static TArray<FBigObstaclePlacement> Placements;
        static const ULevelDataAsset* LastLevel = nullptr;
        static uint64 LastFrame = 0;

        // Lo preguntan todas las casillas en cada fotograma: se calcula una vez para todas
        if (LastLevel != &Level || LastFrame != GFrameCounter)
        {
            LastLevel = &Level;
            LastFrame = GFrameCounter;

            if (!TileSet.IsValid())
            {
                const TArray<UTileSetDataAsset*> TileSets = GetTileSets();
                TileSet = TileSets.Num() > 0 ? TileSets[0] : nullptr;
            }

            Placements.Reset();
            if (TileSet.IsValid())
            {
                int32 UnmatchedTiles = 0;
                Placements = TileSet->FindBigObstacles(Level, UnmatchedTiles);
            }
        }
        return Placements.FindByPredicate([&Tile](const FBigObstaclePlacement& Placement) { return Placement.Tiles.Contains(Tile); });
    }

    // ===== Objetivos secundarios =====

    EObjective GetObjective(const ULevelDataAsset& Level, const FTileCoord& Tile)
    {
        const FSecondaryObjectives& Objectives = Level.SecondaryObjectives;
        if (Objectives.bEscort && Objectives.EscortStart == Tile) return EObjective::EscortStart;
        if (Objectives.bEscort && Objectives.EscortEnd == Tile)   return EObjective::EscortEnd;
        if (Objectives.TilesToProtect.Contains(Tile))             return EObjective::Protect;
        if (Objectives.TilesToDestroy.Contains(Tile))             return EObjective::Destroy;
        return EObjective::None;
    }

    FText GetObjectiveLabel(EObjective Objective)
    {
        switch (Objective)
        {
        case EObjective::EscortStart: return LOCTEXT("ObjA", "A");
        case EObjective::EscortEnd:   return LOCTEXT("ObjB", "B");
        case EObjective::Protect:     return LOCTEXT("ObjProtect", "Proteger");
        case EObjective::Destroy:     return LOCTEXT("ObjDestroy", "Destruir");
        default:                      return FText::GetEmpty();
        }
    }

    FLinearColor GetObjectiveColor(EObjective Objective)
    {
        switch (Objective)
        {
        case EObjective::EscortStart: return FLinearColor(0.10f, 0.85f, 1.00f);
        case EObjective::EscortEnd:   return FLinearColor(0.30f, 0.45f, 1.00f);
        case EObjective::Protect:     return FLinearColor(1.00f, 0.85f, 0.10f);
        case EObjective::Destroy:     return FLinearColor(1.00f, 0.40f, 0.10f);
        default:                      return FLinearColor::Transparent;
        }
    }

    // Una casilla solo tiene un objetivo: se quita el que hubiera (si era A o B, la escolta deja de estar completa)
    void RemoveObjectiveAt(FSecondaryObjectives& Objectives, const FTileCoord& Tile)
    {
        if (Objectives.EscortStart == Tile || Objectives.EscortEnd == Tile)
        {
            Objectives.bEscort = false;
        }
        Objectives.TilesToProtect.Remove(Tile);
        Objectives.TilesToDestroy.Remove(Tile);
    }

    void SetObjective(ULevelDataAsset& Level, const FTileCoord& Tile)
    {
        const FScopedTransaction Transaction(LOCTEXT("SetObjective", "Poner objetivo secundario"));
        Level.Modify();

        FSecondaryObjectives& Objectives = Level.SecondaryObjectives;
        RemoveObjectiveAt(Objectives, Tile);

        switch (GObjectiveTool)
        {
        case EObjective::Protect:
            Objectives.TilesToProtect.Add(Tile);
            break;
        case EObjective::Destroy:
            Objectives.TilesToDestroy.Add(Tile);
            break;
        default:
            // Hasta que se pone el otro extremo, A y B están en la misma casilla
            if (!Objectives.bEscort)
            {
                Objectives.EscortStart = Objectives.EscortEnd = Tile;
                Objectives.bEscort = true;
            }
            (GObjectiveTool == EObjective::EscortStart ? Objectives.EscortStart : Objectives.EscortEnd) = Tile;
            break;
        }
    }

    void ClearObjective(ULevelDataAsset& Level, const FTileCoord& Tile)
    {
        if (GetObjective(Level, Tile) == EObjective::None)
        {
            return;
        }

        const FScopedTransaction Transaction(LOCTEXT("ClearObjective", "Quitar objetivo secundario"));
        Level.Modify();
        RemoveObjectiveAt(Level.SecondaryObjectives, Tile);
    }

    // ===== Casilla de la cuadrícula =====

    class SLevelTile : public SCompoundWidget
    {
    public:
        SLATE_BEGIN_ARGS(SLevelTile) {}
        SLATE_END_ARGS()

        void Construct(const FArguments&, const FWeakLevel& InLevel, const FTileCoord& InTile)
        {
            WeakLevel = InLevel;
            Tile = InTile;
            SetToolTipText(TAttribute<FText>::CreateSP(this, &SLevelTile::GetTooltip));

            ChildSlot
            [
                SNew(SBox)
                .WidthOverride(CellSize)
                .HeightOverride(CellSize)
                [
                    SNew(SBorder)
                    .BorderImage(FAppStyle::GetBrush("WhiteBrush"))
                    .BorderBackgroundColor(this, &SLevelTile::GetFrameColor)
                    .Padding(4.f)
                    [
                        SNew(SBorder)
                        .BorderImage(FAppStyle::GetBrush("WhiteBrush"))
                        .BorderBackgroundColor_Lambda([this]() { return FSlateColor(GetStyle().Color); })
                        .HAlign(HAlign_Center)
                        .VAlign(VAlign_Center)
                        [
                            SNew(STextBlock)
                            .Font(FCoreStyle::GetDefaultFontStyle("Regular", 7))
                            .OverflowPolicy(ETextOverflowPolicy::Ellipsis)
                            .Text(this, &SLevelTile::GetLabel)
                            .ColorAndOpacity_Lambda([this]() { return FSlateColor(GetStyle().TextColor); })
                        ]
                    ]
                ]
            ];
        }

        virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& MouseEvent) override
        {
            ULevelDataAsset* Level = WeakLevel.Get();
            const bool bLeft = MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton;
            const bool bRight = MouseEvent.GetEffectingButton() == EKeys::RightMouseButton;
            if (!Level || (!bLeft && !bRight) || GEditMode == EGridEditMode::Placement)
            {
                return FReply::Unhandled();
            }

            if (GEditMode == EGridEditMode::TileTypes)
            {
                CycleTile(*Level, Tile, bLeft ? 1 : -1);
            }
            else if (GEditMode == EGridEditMode::Paint)
            {
                PaintTile(*Level, Tile, bRight);
            }
            else if (bLeft)
            {
                SetObjective(*Level, Tile);
            }
            else
            {
                ClearObjective(*Level, Tile);
            }
            return FReply::Handled();
        }

        virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent& MouseEvent) override
        {
            return MouseEvent.GetEffectingButton() == EKeys::RightMouseButton ? FReply::Handled() : FReply::Unhandled();
        }

        // Pintar arrastrando
        virtual void OnMouseEnter(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override
        {
            SCompoundWidget::OnMouseEnter(Geometry, MouseEvent);

            ULevelDataAsset* Level = WeakLevel.Get();
            const bool bLeft = MouseEvent.IsMouseButtonDown(EKeys::LeftMouseButton);
            if (Level && GEditMode == EGridEditMode::Paint && (bLeft || MouseEvent.IsMouseButtonDown(EKeys::RightMouseButton)))
            {
                PaintTile(*Level, Tile, !bLeft);
            }
        }

    private:
        ETileType GetType() const
        {
            const ULevelDataAsset* Level = WeakLevel.Get();
            return Level ? Level->GetTileType(Tile) : ETileType::Void;
        }

        const FTileStyle& GetStyle() const { return GetTileStyles()[GetTileStyleIndex(GetType())]; }

        // Marco: en Colocación verde/rojo, en Objetivos el color del objetivo y en el resto los enemigos y los obstáculos grandes
        FSlateColor GetFrameColor() const
        {
            const ULevelDataAsset* Level = WeakLevel.Get();
            if (!Level)
            {
                return FLinearColor::Transparent;
            }

            switch (GEditMode)
            {
            case EGridEditMode::Objectives:
                return GetObjectiveColor(GetObjective(*Level, Tile));
            case EGridEditMode::Placement:
                if (Level->CanDeployOnTile(Tile))
                {
                    return AllowedColor;
                }
                return ULevelDataAsset::IsDeployableTileType(GetType()) || FindEnemy(*Level, Tile) ? BlockedColor : FLinearColor::Transparent;
            default:
                if (FindEnemy(*Level, Tile))
                {
                    return BlockedColor;
                }
                if (GetType() == ETileType::BigObstacle)
                {
                    return FindBigObstacle(*Level, Tile) ? BigObstacleColor : BlockedColor;
                }
                return FLinearColor::Transparent;
            }
        }

        FText GetLabel() const
        {
            const ULevelDataAsset* Level = WeakLevel.Get();
            if (!Level)
            {
                return FText::GetEmpty();
            }

            const EObjective Objective = GEditMode == EGridEditMode::Objectives ? GetObjective(*Level, Tile) : EObjective::None;
            if (Objective != EObjective::None)
            {
                return GetObjectiveLabel(Objective);
            }
            if (const FEnemySpawnInfo* Enemy = FindEnemy(*Level, Tile))
            {
                return GetEnemyName(*Enemy);
            }
            if (GEditMode == EGridEditMode::Placement || GEditMode == EGridEditMode::Objectives)
            {
                return FText::GetEmpty();
            }
            if (GetType() != ETileType::BigObstacle)
            {
                return GetStyle().Name;
            }

            // Obstáculo grande: el nombre solo en su primera casilla
            const FBigObstaclePlacement* Placement = FindBigObstacle(*Level, Tile);
            if (!Placement)
            {
                return LOCTEXT("BigObstacleNoAsset", "Falta");
            }
            return Placement->Tiles[0] == Tile ? GetShortName(Placement->Obstacle, TEXT("BP_Obstacle_")) : FText::GetEmpty();
        }

        FText GetTooltip() const
        {
            const ULevelDataAsset* Level = WeakLevel.Get();
            if (!Level)
            {
                return FText::GetEmpty();
            }

            const FEnemySpawnInfo* Enemy = FindEnemy(*Level, Tile);
            const EObjective Objective = GetObjective(*Level, Tile);
            return FText::Format(LOCTEXT("TileTooltip", "({0}, {1}) {2}{3}{4}\n{5}"), Tile.X, Tile.Y, GetStyle().Name,
                Enemy ? FText::Format(LOCTEXT("TooltipEnemy", "\nEnemigo: {0}"), GetEnemyName(*Enemy)) : FText::GetEmpty(),
                Objective != EObjective::None ? FText::Format(LOCTEXT("TooltipObjective", "\nObjetivo: {0}"), GetObjectiveLabel(Objective)) : FText::GetEmpty(),
                Level->CanDeployOnTile(Tile) ? LOCTEXT("TooltipCanDeploy", "Se pueden colocar personajes") : LOCTEXT("TooltipCannotDeploy", "No se pueden colocar personajes"));
        }

        FWeakLevel WeakLevel;
        FTileCoord Tile;
    };

    // ===== Barras del panel =====

    EVisibility VisibleIn(EGridEditMode Mode)
    {
        return GEditMode == Mode ? EVisibility::Visible : EVisibility::Collapsed;
    }

    TSharedRef<SWidget> MakeImportBar(const FWeakLevel& WeakLevel, const FSimpleDelegate& RefreshPanel)
    {
        // Import devuelve si se ha importado algo: entonces se refresca el panel
        const auto ImportButton = [&](const FText& Text, const FText& ToolTip, TFunction<bool(ULevelDataAsset*)> Import)
        {
            return SNew(SButton)
                .Text(Text)
                .ToolTipText(ToolTip)
                .OnClicked_Lambda([WeakLevel, RefreshPanel, Import]()
                {
                    ULevelDataAsset* Level = WeakLevel.Get();
                    if (Level && Import(Level))
                    {
                        RefreshPanel.ExecuteIfBound();
                    }
                    return FReply::Handled();
                });
        };

        const TSharedRef<SButton> ReimportButton = ImportButton(LOCTEXT("Reimport", "Reimportar"),
            LOCTEXT("ReimportTip", "Vuelve a leer el último archivo importado"),
            [](ULevelDataAsset* Level) { return EgnisBlockout::Reimport(Level); });
        ReimportButton->SetEnabled(TAttribute<bool>::CreateLambda([WeakLevel]()
        {
            const ULevelDataAsset* Level = WeakLevel.Get();
            return Level && !Level->BlockoutSourceFile.IsEmpty();
        }));

        return SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
            [
                ImportButton(LOCTEXT("PasteJson", "Pegar JSON"),
                    LOCTEXT("PasteJsonTip", "Importa este nivel desde el JSON copiado en Egnis Blockout (Export -> Ver JSON de todos -> Copy text)"),
                    [](ULevelDataAsset* Level)
                    {
                        FString Json;
                        return EgnisBlockout::ReadClipboard(Json) && EgnisBlockout::ImportIntoAsset(Level, Json, FString());
                    })
            ]
            + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
            [
                ImportButton(LOCTEXT("ImportFile", "Importar archivo..."),
                    LOCTEXT("ImportFileTip", "Importa este nivel desde un .json descargado de Egnis Blockout y recuerda el archivo para reimportar"),
                    [](ULevelDataAsset* Level)
                    {
                        FString StoredPath;
                        FString Json;
                        return EgnisBlockout::PickJsonFile(StoredPath, Json) && EgnisBlockout::ImportIntoAsset(Level, Json, StoredPath);
                    })
            ]
            + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
            [
                ReimportButton
            ]
            + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
            [
                SNew(STextBlock)
                .Font(IDetailLayoutBuilder::GetDetailFont())
                .Text_Lambda([WeakLevel]()
                {
                    const ULevelDataAsset* Level = WeakLevel.Get();
                    if (!Level || Level->BlockoutLevelId.IsEmpty())
                    {
                        return LOCTEXT("NotImported", "Sin importar de Egnis Blockout");
                    }
                    return FText::Format(LOCTEXT("ImportedFrom", "Egnis Blockout: {0} · {1}"), FText::FromString(Level->BlockoutLevelName),
                        Level->BlockoutSourceFile.IsEmpty() ? LOCTEXT("FromClipboard", "pegado") : FText::FromString(Level->BlockoutSourceFile));
                })
            ];
    }

    TSharedRef<SWidget> MakeModeBar()
    {
        return SNew(SSegmentedControl<EGridEditMode>)
            .Value_Lambda([]() { return GEditMode; })
            .OnValueChanged_Lambda([](EGridEditMode NewMode) { GEditMode = NewMode; })
            + SSegmentedControl<EGridEditMode>::Slot(EGridEditMode::TileTypes).Text(LOCTEXT("ModeTiles", "Tipos de casilla"))
            + SSegmentedControl<EGridEditMode>::Slot(EGridEditMode::Paint).Text(LOCTEXT("ModePaint", "Pintar"))
            + SSegmentedControl<EGridEditMode>::Slot(EGridEditMode::Placement).Text(LOCTEXT("ModePlacement", "Colocación"))
            + SSegmentedControl<EGridEditMode>::Slot(EGridEditMode::Objectives).Text(LOCTEXT("ModeObjectives", "Objetivos"));
    }

    TSharedRef<SWidget> MakePaintBar()
    {
        TSharedRef<SWrapBox> Bar = SNew(SWrapBox)
            .UseAllottedSize(true)
            .Visibility_Lambda([]() { return VisibleIn(EGridEditMode::Paint); });

        for (const FTileStyle& Style : GetTileStyles())
        {
            const ETileType Type = Style.Type;
            Bar->AddSlot()
            .Padding(0.f, 0.f, 4.f, 4.f)
            [
                SNew(SBorder)
                .BorderImage(FAppStyle::GetBrush("WhiteBrush"))
                .Padding(2.f)
                .BorderBackgroundColor_Lambda([Type]() { return FSlateColor(GPaintType == Type ? FLinearColor::White : FLinearColor::Transparent); })
                .OnMouseButtonDown_Lambda([Type](const FGeometry&, const FPointerEvent&) { GPaintType = Type; return FReply::Handled(); })
                [
                    SNew(SBorder)
                    .BorderImage(FAppStyle::GetBrush("WhiteBrush"))
                    .BorderBackgroundColor(Style.Color)
                    .Padding(FMargin(8.f, 4.f))
                    [
                        SNew(STextBlock)
                        .Font(IDetailLayoutBuilder::GetDetailFont())
                        .Text(Style.Name)
                        .ColorAndOpacity(Style.TextColor)
                    ]
                ]
            ];
        }

        Bar->AddSlot()
        .Padding(8.f, 0.f, 0.f, 4.f)
        [
            SNew(SButton)
            .Text(LOCTEXT("OpenTileSet", "Piezas del Tile Set..."))
            .ToolTipText(LOCTEXT("OpenTileSetTip", "Abre el Tile Set. En el tipo de casilla (p. ej. Water), activa Auto Tile y pon las piezas de centro, lado y esquina: se colocan solas con la forma que pintes. Los obstáculos de varias casillas van en Big Obstacles, uno por forma"))
            .OnClicked_Lambda([]()
            {
                for (UTileSetDataAsset* TileSet : GetTileSets())
                {
                    GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(TileSet);
                }
                return FReply::Handled();
            })
        ];
        return Bar;
    }

    TSharedRef<SWidget> MakeObjectiveBar()
    {
        return SNew(SSegmentedControl<EObjective>)
            .Visibility_Lambda([]() { return VisibleIn(EGridEditMode::Objectives); })
            .Value_Lambda([]() { return GObjectiveTool; })
            .OnValueChanged_Lambda([](EObjective NewTool) { GObjectiveTool = NewTool; })
            + SSegmentedControl<EObjective>::Slot(EObjective::EscortStart).Text(LOCTEXT("ToolEscortStart", "Escolta A"))
            + SSegmentedControl<EObjective>::Slot(EObjective::EscortEnd).Text(LOCTEXT("ToolEscortEnd", "Escolta B"))
            + SSegmentedControl<EObjective>::Slot(EObjective::Protect).Text(LOCTEXT("ToolProtect", "Proteger"))
            + SSegmentedControl<EObjective>::Slot(EObjective::Destroy).Text(LOCTEXT("ToolDestroy", "Destruir"));
    }

    FText GetModeHint(const ULevelDataAsset* Level)
    {
        switch (GEditMode)
        {
        case EGridEditMode::Paint:
            return LOCTEXT("GridHintPaint", "Elige un tipo y arrastra con el clic izquierdo para pintarlo. Clic derecho: volver a Normal. Las casillas BigObstacle juntas ponen el obstáculo de esa forma: borde amarillo si lo hay en el Tile Set, rojo si falta.");
        case EGridEditMode::Placement:
            return FText::Format(LOCTEXT("GridHintPlacement", "Verde: se pueden colocar personajes. Rojo: a {0} casillas o menos de un enemigo (Deploy Min Distance To Enemies). Los enemigos se editan en Enemies To Spawn."),
                Level ? Level->DeployMinDistanceToEnemies : 0);
        case EGridEditMode::Objectives:
            return LOCTEXT("GridHintObjectives", "Clic izquierdo: poner el objetivo elegido. Clic derecho: quitarlo. La escolta necesita A y B.");
        default:
            return LOCTEXT("GridHintTiles", "Clic izquierdo: siguiente tipo. Clic derecho: tipo anterior. Borde rojo: hay un enemigo, o un BigObstacle sin asset para su forma.");
        }
    }

    TSharedRef<SWidget> MakeGrid(const FWeakLevel& WeakLevel)
    {
        TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
        for (int32 Y = 0; Y < WeakLevel->Height; ++Y)
        {
            for (int32 X = 0; X < WeakLevel->Width; ++X)
            {
                Grid->AddSlot(X, Y)
                .Padding(1.f)
                [
                    SNew(SLevelTile, WeakLevel, FTileCoord(X, Y))
                ];
            }
        }
        return Grid;
    }
}

TSharedRef<IDetailCustomization> FLevelDataAssetCustomization::MakeInstance()
{
    return MakeShared<FLevelDataAssetCustomization>();
}

void FLevelDataAssetCustomization::CustomizeDetails(const TSharedPtr<IDetailLayoutBuilder>& DetailBuilder)
{
    CachedDetailBuilder = DetailBuilder;
    CustomizeDetails(*DetailBuilder);
}

void FLevelDataAssetCustomization::CustomizeDetails(IDetailLayoutBuilder& DetailBuilder)
{
    const TArray<FWeakLevel> Levels = DetailBuilder.GetObjectsOfTypeBeingCustomized<ULevelDataAsset>();
    if (Levels.Num() != 1 || !Levels[0].IsValid())
    {
        return;
    }
    const FWeakLevel WeakLevel = Levels[0];

    const FSimpleDelegate RefreshPanel = FSimpleDelegate::CreateLambda([WeakBuilder = CachedDetailBuilder]()
    {
        if (const TSharedPtr<IDetailLayoutBuilder> Builder = WeakBuilder.Pin())
        {
            Builder->ForceRefreshDetails();
        }
    });
    DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(ULevelDataAsset, Width))->SetOnPropertyValueChanged(RefreshPanel);
    DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(ULevelDataAsset, Height))->SetOnPropertyValueChanged(RefreshPanel);
    DetailBuilder.HideProperty(GET_MEMBER_NAME_CHECKED(ULevelDataAsset, GridRows));

    DetailBuilder.EditCategory("VisualGrid", FText::FromString("Editor de casillas del Nivel"))
    .AddCustomRow(FText::FromString("GridMap"))
    .WholeRowContent()
    [
        SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
        [
            MakeImportBar(WeakLevel, RefreshPanel)
        ]
        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 4.f)
        [
            MakeModeBar()
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
        [
            MakePaintBar()
        ]
        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 0.f, 0.f, 4.f)
        [
            MakeObjectiveBar()
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
        [
            SNew(STextBlock)
            .Font(IDetailLayoutBuilder::GetDetailFont())
            .AutoWrapText(true)
            .Text_Lambda([WeakLevel]() { return GetModeHint(WeakLevel.Get()); })
        ]
        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
        [
            MakeGrid(WeakLevel)
        ]
    ];
}

#undef LOCTEXT_NAMESPACE
