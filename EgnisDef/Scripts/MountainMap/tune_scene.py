"""Lighting/fog tuning for the mountain in MapaIntercativo (editor-only). Run in the open editor: py "<this file>"."""
import unreal
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
by_label = {a.get_actor_label(): a for a in actors.get_all_level_actors()}

fog = by_label.get("ExponentialHeightFog")
if fog:
    c = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    fog.set_actor_location(unreal.Vector(0, 0, 0), False, False)
    c.set_editor_property("fog_density", 0.004)
    c.set_editor_property("fog_height_falloff", 0.02)
    c.set_editor_property("start_distance", 6000.0)
    c.set_editor_property("fog_inscattering_luminance", unreal.LinearColor(0.55, 0.62, 0.75, 1))

# Summit fog: only around the boss, not the whole mountain.
summit = by_label.get("Mountain_SummitFog")
if summit:
    # A local fog volume is 1000 cm per unit of scale: keep it behind the boss, clear of the camera at the top of the scroll.
    summit.set_actor_location(unreal.Vector(27000, 0, 25500), False, False)
    summit.set_actor_scale3d(unreal.Vector(6, 12, 4))
    summit.set_actor_hidden_in_game(False)

# Trail meshes must use the trail material (its state is driven by BP_MapTrail).
MNT = "/Game/GameDesign/Luis/Level_Proto/MapaJuego/Mountain/"
trail_mat = unreal.load_asset(MNT + "Materials/M_MapTrail")
trail_mat.set_editor_property("two_sided", True)  # the trail strips are thin and may face either way after the OBJ axis flip
unreal.MaterialEditingLibrary.recompile_material(trail_mat)
unreal.EditorAssetLibrary.save_loaded_asset(trail_mat)
rock = unreal.load_asset("/Game/GameDesign/Bruno/MainMenu/Materials/MI_CaveRock_Frosty")
snow = unreal.load_asset("/Game/GameDesign/Luis/Level_Proto/MapaJuego/Materials/M_MapSnowGround")
def assign(folder, material, recursive=False):
    for path in unreal.EditorAssetLibrary.list_assets(folder, recursive):
        mesh = unreal.load_asset(path)
        if not isinstance(mesh, unreal.StaticMesh): continue
        # Iterating static_materials yields copies, so assign each slot through the mesh itself.
        for i in range(len(mesh.get_editor_property("static_materials"))): mesh.set_material(i, material)
        unreal.EditorAssetLibrary.save_loaded_asset(mesh)
assign(MNT + "Meshes/Trails", trail_mat)
assign(MNT + "Meshes/Dolmens", rock)
for name in ("SM_MapMountain", "SM_MapFarPeaks"):
    m = unreal.load_asset(MNT + "Meshes/" + name)
    m.set_material(0, snow); unreal.EditorAssetLibrary.save_loaded_asset(m)

# Trees use instanced meshes: the material must allow it.
tree_mat = unreal.load_asset("/Game/Media/Visual/Gameplay/Environment/Micro/Materials/Snow/arbol03-04_Snow_ElPaso_M")
unreal.MaterialEditingLibrary.set_material_usage(tree_mat, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
unreal.EditorAssetLibrary.save_loaded_asset(tree_mat)
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
unreal.log("[MountainMap] scene tuned")
