"""Reimports the rune textures and applies each node type's rune color (RUNE_COLOR) to the BP_Dolmen_<Type> defaults
and to the dolmens placed in the open level. Run in the editor: py "<this file>"."""
import os, unreal
# Same values as build_mountain_map.py (importing it would run the whole build).
TYPES = ["Combat", "Event", "Quest", "Shop", "Camp", "Boss"]
RUNE_COLOR = {"Combat": (3.4, 1.1, .15), "Event": (3.2, 2.7, .3), "Shop": (.35, 3.0, 2.6),
              "Camp": (.6, 3.2, .45), "Quest": (1.9, .55, 3.4), "Boss": (3.6, .3, .25)}
MNT = "/Game/GameDesign/Luis/Level_Proto/MapaJuego/Mountain/"
GEN = os.path.join(unreal.Paths.project_saved_dir(), "MountainMapGen")
assets = unreal.EditorAssetLibrary
bel = unreal.BlueprintEditorLibrary

tasks = []
for ty in TYPES:
    t = unreal.AssetImportTask()
    t.filename = os.path.join(GEN, "icons", "T_Rune_%s.png" % ty)
    t.destination_path = MNT + "Textures"
    t.replace_existing = True; t.automated = True; t.save = True
    tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

colors = {}
for ty in TYPES:
    path = MNT + "Blueprints/Nodes/BP_Dolmen_" + ty
    bp = unreal.load_asset(path)
    cls = bel.generated_class(bp)
    cdo = unreal.get_default_object(cls)
    color = unreal.LinearColor(*RUNE_COLOR[ty], 1)
    cdo.set_editor_property("RuneTexture", unreal.load_asset(MNT + "Textures/T_Rune_" + ty))
    cdo.set_editor_property("RuneColor", color)
    bel.compile_blueprint(bp)
    assets.save_asset(path, only_if_is_dirty=False)
    colors[cls.get_name()] = (color, unreal.load_asset(MNT + "Textures/T_Rune_" + ty))

placed = 0
for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    entry = colors.get(a.get_class().get_name())
    if entry:
        a.set_editor_property("RuneColor", entry[0]); a.set_editor_property("RuneTexture", entry[1]); placed += 1
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
unreal.log("[MountainMap] rune icons/colors applied, %d dolmens in level" % placed)
