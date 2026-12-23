"""Stands the rune decals of BP_MapNode_Dolmen upright (roll = RUNE_ROLL). Run in the editor: py "<this file>" [roll]."""
import sys, unreal
ROLL = float(sys.argv[1]) if len(sys.argv) > 1 else 90.0
PATH = "/Game/GameDesign/Luis/Level_Proto/MapaJuego/Mountain/Blueprints/Nodes/BP_MapNode_Dolmen"
bp = unreal.load_asset(PATH)
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem); sdl = unreal.SubobjectDataBlueprintFunctionLibrary
for h in sds.k2_gather_subobject_data_for_blueprint(bp):
    obj = sdl.get_object(sdl.get_data(h))
    if isinstance(obj, unreal.DecalComponent):
        obj.set_editor_property("relative_rotation", unreal.Rotator(roll=ROLL))
        unreal.log("[MountainMap] rune rotation %s -> %s" % (obj.get_name(), obj.get_editor_property("relative_rotation")))
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
unreal.EditorAssetLibrary.save_asset(PATH, only_if_is_dirty=False)
