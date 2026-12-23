"""Opens the mountain map Blueprints in the editor so their graphs can be pasted (editor-only helper)."""
import unreal
MNT = "/Game/GameDesign/Luis/Level_Proto/MapaJuego/Mountain/Blueprints/"
subsystem = unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)
for path in ["BP_MapTrail"]:
    subsystem.open_editor_for_assets([unreal.load_asset(MNT + path)])
