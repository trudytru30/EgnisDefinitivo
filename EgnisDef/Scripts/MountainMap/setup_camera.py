"""Map camera setup for MapaIntercativo (editor-only). Run in the open editor: py "<this file>".

  - IA_MapScroll (Axis1D) mapped to the mouse wheel in IMC_CameraDrag.
  - New Character_Map variables for the sky intro and the wheel scroll along the slope, with their defaults.
  - Camera_01 placed further back and higher above the first dolmen.
The Character_Map EventGraph itself is pasted from Scripts/MountainMap/Graphs/Character_Map.t3d (graphs.py).
"""
import json, os
import unreal

BASE = "/Game/GameDesign/Luis/Level_Proto/MapaJuego/"
assets = unreal.EditorAssetLibrary
bel = unreal.BlueprintEditorLibrary

# ---------------------------------------------------------------- wheel input
ia_path = BASE + "InputActions/IA_MapScroll"
if assets.does_asset_exist(ia_path):
    ia = unreal.load_asset(ia_path)
else:
    ia = unreal.AssetToolsHelpers.get_asset_tools().create_asset("IA_MapScroll", BASE + "InputActions", unreal.InputAction, unreal.InputAction_Factory())
ia.set_editor_property("value_type", unreal.InputActionValueType.AXIS1D)
assets.save_loaded_asset(ia)

imc = unreal.load_asset(BASE + "InputActions/IMC_CameraDrag")
if not any(m.action == ia for m in imc.get_editor_property("mappings")):
    wheel = unreal.Key(); wheel.set_editor_property("key_name", "MouseWheelAxis")
    imc.map_key(ia, wheel)
assets.save_asset(BASE + "InputActions/IMC_CameraDrag", only_if_is_dirty=False)  # map_key does not mark the asset dirty

# ---------------------------------------------------------------- Character_Map variables
char_bp = unreal.load_asset(BASE + "Blueprints/Character_Map")
T = unreal.BlueprintEditorLibrary
def vt(kind):
    if kind == "bool": return T.get_basic_type_by_name("bool")
    if kind == "double": return T.get_basic_type_by_name("real")
    if kind == "vector": return T.get_struct_type(unreal.Vector.static_struct())
    if kind == "rotator": return T.get_struct_type(unreal.Rotator.static_struct())
NEW_VARS = [
    # intro: the camera comes down from the sky onto the board
    ("bIntroPlaying", "bool", False), ("IntroAlpha", "double", 0.0), ("IntroDuration", "double", 3.5),
    ("IntroOffset", "vector", unreal.Vector(3500, 0, 16000)), ("IntroPitch", "double", -82.0),
    ("IntroStartRotation", "rotator", unreal.Rotator()), ("IntroEndLocation", "vector", unreal.Vector()),
    ("IntroEndRotation", "rotator", unreal.Rotator()),
    # mouse wheel: move up and down the slope, smoothed and clamped
    ("ScrollRemaining", "double", 0.0), ("WheelStep", "double", 900.0), ("ScrollSmoothing", "double", 6.0),
    ("SlopeTravel", "double", 19000.0), ("SideLimit", "double", 6000.0),
    ("LookAhead", "double", 11800.0), ("CameraHeight", "double", 8000.0),
    ("CameraMinX", "double", 0.0), ("CameraMaxX", "double", 0.0), ("CameraStartY", "double", 0.0),
]
cdo = unreal.get_default_object(bel.generated_class(char_bp))
for name, kind, _ in NEW_VARS:
    try:
        cdo.get_editor_property(name)
    except Exception:
        bel.add_member_variable(char_bp, name, vt(kind))
bel.compile_blueprint(char_bp)
cdo = unreal.get_default_object(bel.generated_class(char_bp))
for name, kind, default in NEW_VARS:
    cdo.set_editor_property(name, default)
cdo.set_editor_property("DragSensitivity", 35.0)  # existing variable (was 20): mouse drag speed
assets.save_loaded_asset(char_bp)

# ---------------------------------------------------------------- camera further away
layout = json.load(open(os.path.join(unreal.Paths.project_saved_dir(), "MountainMapGen", "layout.json")))
n0 = layout["nodes"][0]["pos"]
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
cam = [a for a in actors.get_all_level_actors() if a.get_actor_label() == "Camera_01"][0]
cam.set_actor_location(unreal.Vector(n0[0] - 9800, n0[1], n0[2] + 8000), False, False)
cam.set_actor_rotation(unreal.Rotator(roll=0, pitch=-34, yaw=0), False)
cam.camera_component.set_editor_property("field_of_view", 50.0)
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
unreal.log("[MountainMap] camera setup done")
