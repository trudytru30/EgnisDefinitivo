"""Builds the mountain map into MapaIntercativo (editor-only script; gameplay logic lives in Blueprints).

Run gen_mountain_meshes.py first (writes Saved/MountainMapGen), then launch the editor with:
  UnrealEditor.exe EgnisDef.uproject -ExecutePythonScript="<this file>"

What it does, in order:
  1. Backs up MapaIntercativo, DA_MapGraph_Zone1 and Character_Map to Saved/MountainMapBackup.
  2. Imports meshes and rune textures into MapaJuego/Mountain, creates the rune decal and trail materials.
  3. Creates the Blueprints (components and variables only; their graphs are pasted from Scripts/MountainMap/Graphs).
  4. Rewrites DA_MapGraph_Zone1 with the 48 dolmens of the branching diagram.
  5. Replaces the old hill in MapaIntercativo with the mountain, trails, forest, camera and fog.
Existing Blueprints are never overwritten, so it can be re-run after their graphs are in place.
"""
import json, os, shutil, time, traceback
import unreal

BASE = "/Game/GameDesign/Luis/Level_Proto/MapaJuego/"
MNT = BASE + "Mountain/"
GEN = os.path.join(unreal.Paths.project_saved_dir(), "MountainMapGen")
LAYOUT = json.load(open(os.path.join(GEN, "layout.json")))

assets = unreal.EditorAssetLibrary
bel = unreal.BlueprintEditorLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
sdl = unreal.SubobjectDataBlueprintFunctionLibrary
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LOG = []
def log(*a):
    LOG.append(" ".join(str(x) for x in a)); unreal.log("[MountainMap] " + LOG[-1])

TYPES = ["Combat", "Event", "Quest", "Shop", "Camp", "Boss"]
ENUM_TYPE = {"Combat": unreal.MapNodeType.COMBAT, "Event": unreal.MapNodeType.EVENT, "Quest": unreal.MapNodeType.QUEST,
             "Shop": unreal.MapNodeType.SHOP, "Camp": unreal.MapNodeType.CAMP, "Boss": unreal.MapNodeType.BOSS}
# Glow colours from the prototype (HDR, multiplied by EmissiveStrength in the material).
# Rune color per node type (designer's sketch): combat orange, event yellow, shop cyan, camp green, quest purple, boss red.
RUNE_COLOR = {"Combat": (3.4, 1.1, .15), "Event": (3.2, 2.7, .3), "Shop": (.35, 3.0, 2.6),
              "Camp": (.6, 3.2, .45), "Quest": (1.9, .55, 3.4), "Boss": (3.6, .3, .25)}
RUNE_DEFAULT = (1.15, 2.6, 3.4)
RUNE_ROLL = 90.0

# ------------------------------------------------------------------------------------------ 1. backup
def backup():
    dest = os.path.join(unreal.Paths.project_saved_dir(), "MountainMapBackup", time.strftime("%Y%m%d-%H%M%S"))
    os.makedirs(dest)
    content = unreal.Paths.project_content_dir()
    for rel in ["GameDesign/Luis/Level_Proto/MapaJuego/MapaIntercativo.umap", "GameDesign/Luis/Level_Proto/MapaJuego/Data/DA_MapGraph_Zone1.uasset",
                "GameDesign/Luis/Level_Proto/MapaJuego/Blueprints/Character_Map.uasset"]:
        shutil.copy2(os.path.join(content, rel), dest)
    log("backup ->", dest)

# ------------------------------------------------------------------------------------------ 2. assets
def import_file(path, folder, name=None):
    t = unreal.AssetImportTask()
    t.filename = path; t.destination_path = folder[:-1]; t.automated = True; t.replace_existing = True; t.save = False
    if name: t.destination_name = name
    tools.import_asset_tasks([t])
    asset_name = name or os.path.splitext(os.path.basename(path))[0]
    a = unreal.load_asset(folder + asset_name)
    assert a, "import failed: " + path
    return a

def set_mesh_material(mesh, material):
    # Iterating static_materials yields copies, so assign each slot through the mesh itself.
    for i in range(len(mesh.get_editor_property("static_materials"))): mesh.set_material(i, material)
    assets.save_loaded_asset(mesh)

def new_material(name, folder):
    path = folder + name
    if assets.does_asset_exist(path):
        m = unreal.load_asset(path); mel.delete_all_material_expressions(m); return m
    return tools.create_asset(name, folder[:-1], unreal.Material, unreal.MaterialFactoryNew())

def expr(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items(): e.set_editor_property(k, v)
    return e

def scalar(m, name, value, x, y, group="Map"):
    return expr(m, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=value, group=group)

def vector(m, name, rgb, x, y, group="Map"):
    return expr(m, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=unreal.LinearColor(*rgb, 1), group=group)

def custom(m, x, y, desc, code, inputs, out_type):
    c = expr(m, unreal.MaterialExpressionCustom, x, y, description=desc, code=code, output_type=out_type)
    pins = []
    for n in inputs:
        ci = unreal.CustomInput(); ci.set_editor_property("input_name", n); pins.append(ci)
    c.set_editor_property("inputs", pins)
    return c

def build_rune_decal_material(default_tex):
    """Carved rune: dark engraving that glows by state. Params: RuneTexture, RuneColor, Glow, Pulse."""
    m = new_material("M_MapRuneDecal", MNT + "Materials/")
    m.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    tex = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -900, 0, parameter_name="RuneTexture", texture=default_tex, group="Rune")
    color = vector(m, "RuneColor", RUNE_DEFAULT, -900, 260, "Rune")
    glow = scalar(m, "Glow", 1.0, -900, 460, "State")
    pulse = scalar(m, "Pulse", 0.0, -900, 560, "State")
    strength = scalar(m, "EmissiveStrength", 6.0, -900, 660, "Rune")
    carve = scalar(m, "CarveOpacity", 0.85, -900, 760, "Rune")
    t = expr(m, unreal.MaterialExpressionTime, -900, 860)
    gf = custom(m, -560, 460, "Brillo segun estado (Pulse = latido de las casillas disponibles)",
                "return Glow * (1.0 + Pulse * 0.3 * sin(Time * 2.4));", ["Glow", "Pulse", "Time"], unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    for src, pin in ((glow, "Glow"), (pulse, "Pulse"), (t, "Time")): mel.connect_material_expressions(src, "", gf, pin)
    e1 = expr(m, unreal.MaterialExpressionMultiply, -560, 200); mel.connect_material_expressions(color, "", e1, "A"); mel.connect_material_expressions(tex, "A", e1, "B")
    e2 = expr(m, unreal.MaterialExpressionMultiply, -360, 260); mel.connect_material_expressions(e1, "", e2, "A"); mel.connect_material_expressions(gf, "", e2, "B")
    e3 = expr(m, unreal.MaterialExpressionMultiply, -180, 260); mel.connect_material_expressions(e2, "", e3, "A"); mel.connect_material_expressions(strength, "", e3, "B")
    op = expr(m, unreal.MaterialExpressionMultiply, -360, 700); mel.connect_material_expressions(tex, "A", op, "A"); mel.connect_material_expressions(carve, "", op, "B")
    base = expr(m, unreal.MaterialExpressionConstant3Vector, -360, -120, constant=unreal.LinearColor(.02, .022, .028, 1))
    rough = expr(m, unreal.MaterialExpressionConstant, -360, 0, r=1.0)
    mel.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(e3, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(op, "", unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(m)
    return m

def build_trail_material():
    """Trodden snow trail. PathState: 0 locked, 1 open, 2 dead. RevealStart: game time when the open trail starts to draw."""
    m = new_material("M_MapTrail", MNT + "Materials/")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    uv = expr(m, unreal.MaterialExpressionTextureCoordinate, -1100, 0)
    state = scalar(m, "PathState", 0.0, -1100, 120, "State")
    start = scalar(m, "RevealStart", -1000.0, -1100, 220, "State")
    dur = scalar(m, "RevealDuration", 1.8, -1100, 320, "State")
    t = expr(m, unreal.MaterialExpressionTime, -1100, 420)
    locked = vector(m, "LockedColor", (.50, .56, .64), -1100, 520, "Colors")
    opened = vector(m, "OpenColor", (.30, .22, .15), -1100, 720, "Colors")
    dead = vector(m, "DeadColor", (.16, .17, .19), -1100, 920, "Colors")
    noise = expr(m, unreal.MaterialExpressionNoise, -1100, 1120, scale=0.02, output_min=0.0, output_max=1.0, levels=3)
    col = custom(m, -650, 300, "Color del sendero: bloqueado / abierto (se dibuja desde el origen) / muerto",
                 "float reveal = saturate((Time - RevealStart) / max(RevealDuration, 0.01));\n"
                 "float openAmt = saturate(1.0 - abs(State - 1.0)) * step(UV.x, reveal * 1.02);\n"
                 "float3 c = lerp(Locked, Open, openAmt);\n"
                 "c = lerp(c, Dead, saturate(State - 1.0));\n"
                 "return c * (0.8 + 0.4 * Noise);",
                 ["UV", "State", "RevealStart", "RevealDuration", "Time", "Locked", "Open", "Dead", "Noise"], unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    for src, pin in ((uv, "UV"), (state, "State"), (start, "RevealStart"), (dur, "RevealDuration"), (t, "Time"),
                     (locked, "Locked"), (opened, "Open"), (dead, "Dead"), (noise, "Noise")):
        mel.connect_material_expressions(src, "", col, pin)
    mask = custom(m, -650, 800, "Bordes irregulares: el sendero se funde con la nieve",
                  "float profile = 1.0 - abs(UV.y * 2.0 - 1.0);\nreturn profile * 1.7 - 0.35 + (Noise - 0.5) * 0.6;",
                  ["UV", "Noise"], unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    mel.connect_material_expressions(uv, "", mask, "UV"); mel.connect_material_expressions(noise, "", mask, "Noise")
    rough = expr(m, unreal.MaterialExpressionConstant, -300, 500, r=0.92)
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(mask, "", unreal.MaterialProperty.MP_OPACITY_MASK)
    mel.recompile_material(m)
    return m

def import_assets():
    out = {"textures": {}, "dolmens": {}, "trails": {}}
    for ty in TYPES:
        tex = import_file(os.path.join(GEN, "icons", "T_Rune_%s.png" % ty), MNT + "Textures/")
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
        out["textures"][ty] = tex
    out["rune_mat"] = build_rune_decal_material(out["textures"]["Combat"])
    out["trail_mat"] = build_trail_material()
    rock = unreal.load_asset("/Game/GameDesign/Bruno/MainMenu/Materials/MI_CaveRock_Frosty")
    snow = unreal.load_asset(BASE + "Materials/M_MapSnowGround")
    assert rock and snow
    for ty in TYPES:
        mesh = import_file(LAYOUT["dolmens"][ty]["obj"], MNT + "Meshes/Dolmens/")
        set_mesh_material(mesh, rock); out["dolmens"][ty] = mesh
    out["terrain"] = import_file(LAYOUT["terrain"], MNT + "Meshes/"); set_mesh_material(out["terrain"], snow)
    out["peaks"] = import_file(LAYOUT["far_peaks"], MNT + "Meshes/"); set_mesh_material(out["peaks"], snow)
    for p in LAYOUT["paths"]:
        mesh = import_file(p["obj"], MNT + "Meshes/Trails/")
        set_mesh_material(mesh, out["trail_mat"]); out["trails"][p["name"]] = mesh
    log("imported", len(out["dolmens"]), "dolmens,", len(out["trails"]), "trails, terrain, peaks, textures, materials")
    return out

# ------------------------------------------------------------------------------------------ 3. blueprints
def pin_type(kind, arg=None):
    if kind == "object": return bel.get_object_reference_type(arg)
    if kind == "struct": return bel.get_struct_type(arg)
    if kind == "array": return bel.get_array_type(arg)
    for name in ([kind] if kind != "float" else ["real", "float", "double"]):
        try:
            t = bel.get_basic_type_by_name(name)
            if t: return t
        except Exception: pass
    raise RuntimeError("no pin type " + kind)

def add_vars(bp, spec):
    for name, t, editable in spec:
        assert bel.add_member_variable(bp, name, t), "variable " + name
        if editable: bel.set_blueprint_variable_instance_editable(bp, name, True)

def handles(bp):
    return list(sds.k2_gather_subobject_data_for_blueprint(bp))

def handle_named(bp, name):
    for h in handles(bp):
        obj = sdl.get_object(sdl.get_data(h))
        if obj and (obj.get_name() == name or obj.get_name() == name + "_GEN_VARIABLE"): return h
    return None

def add_component(bp, cls, name, parent):
    h, fail = sds.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=parent, new_class=cls, blueprint_context=bp))
    assert sdl.is_handle_valid(h), "component %s: %s" % (name, fail)
    sds.rename_subobject(h, unreal.Text(name))
    return h, sdl.get_object(sdl.get_data(h))

def make_bp(path, parent):
    if assets.does_asset_exist(path):
        log("keep existing", path); return unreal.load_asset(path), False
    folder, name = path.rsplit("/", 1)
    bp = bel.create_blueprint_asset_with_parent(path, parent)
    assert bp, path
    return bp, True

def build_blueprints(a):
    bps = {}
    folder = MNT + "Blueprints/"
    # Manager: same as BP_DataMapManager plus the set of unreachable ("impossible") nodes.
    mgr_parent = bel.generated_class(unreal.load_asset(BASE + "Blueprints/DataDriven/BP_DataMapManager"))
    bp, new = make_bp(folder + "BP_MountainMapManager", mgr_parent)
    if new:
        name_t = pin_type("name")
        add_vars(bp, [("ReachableNodes", pin_type("array", name_t), False), ("ImpossibleNodes", pin_type("array", name_t), False),
                      ("SearchIndex", pin_type("int"), False)])
    bel.compile_blueprint(bp); bps["manager"] = bp

    # Trail between two dolmens.
    bp, new = make_bp(folder + "BP_MapTrail", unreal.Actor)
    if new:
        root = handles(bp)[0]
        _, trail = add_component(bp, unreal.StaticMeshComponent, "Trail", root)
        trail.set_editor_property("cast_shadow", False)
        trail.set_collision_profile_name("NoCollision")
        add_vars(bp, [("FromNode", pin_type("name"), True), ("ToNode", pin_type("name"), True),
                      ("TrailMaterial", pin_type("object", unreal.MaterialInstanceDynamic), False), ("TrailState", pin_type("float"), False)])
    bel.compile_blueprint(bp)
    unreal.get_default_object(bel.generated_class(bp)).set_editor_property("TrailState", -1.0)
    bps["trail"] = bp

    # Dolmen node: a MapNode whose stone falls when completed and whose rune decal glows by state.
    bp, new = make_bp(folder + "Nodes/BP_MapNode_Dolmen", unreal.MapNode)
    if new:
        root = handle_named(bp, "ClickTarget") or handles(bp)[0]
        hp, pivot = add_component(bp, unreal.SceneComponent, "Pivot", root)
        _, stone = add_component(bp, unreal.StaticMeshComponent, "Stone", hp)
        stone.set_editor_property("static_mesh", a["dolmens"]["Combat"])
        _, rune = add_component(bp, unreal.DecalComponent, "Rune", hp)
        rune.set_editor_property("decal_material", a["rune_mat"])
        rune.set_editor_property("decal_size", unreal.Vector(25, 50, 50))
        rune.set_editor_property("fade_screen_size", 0.0)
        rune.set_editor_property("relative_rotation", unreal.Rotator(roll=RUNE_ROLL))  # without the roll the rune lies on its side
        _, light = add_component(bp, unreal.PointLightComponent, "RuneLight", hp)
        light.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
        light.set_editor_property("intensity", 0.0)
        light.set_editor_property("attenuation_radius", 900.0)
        light.set_editor_property("cast_shadows", False)
        add_vars(bp, [("StoneMesh", pin_type("object", unreal.StaticMesh), True), ("RuneTexture", pin_type("object", unreal.Texture2D), True),
                      ("RuneColor", pin_type("struct", unreal.LinearColor.static_struct()), True),
                      ("RuneLocation", pin_type("struct", unreal.Vector.static_struct()), True),
                      ("RuneScale", pin_type("struct", unreal.Vector.static_struct()), True),
                      ("RuneLightLocation", pin_type("struct", unreal.Vector.static_struct()), True),
                      ("LightIntensity", pin_type("float"), True),
                      ("CollapsedRotation", pin_type("struct", unreal.Rotator.static_struct()), True),
                      ("RuneMaterial", pin_type("object", unreal.MaterialInstanceDynamic), False),
                      ("Glow", pin_type("float"), False), ("Pulse", pin_type("float"), False),
                      ("bImpossible", pin_type("bool"), False), ("bCollapsed", pin_type("bool"), False)])
    bel.compile_blueprint(bp)
    cdo = unreal.get_default_object(bel.generated_class(bp))
    cdo.get_editor_property("ClickTarget").set_editor_property("sphere_radius", 330.0)
    cdo.set_editor_property("LightIntensity", 60.0)
    cdo.set_editor_property("CollapsedRotation", unreal.Rotator(roll=0, pitch=-80, yaw=0))
    bps["dolmen"] = bp

    bps["types"] = {}
    for ty in TYPES:
        child, _ = make_bp(folder + "Nodes/BP_Dolmen_" + ty, bel.generated_class(bps["dolmen"]))
        bel.compile_blueprint(child)
        rune = LAYOUT["dolmens"][ty]["rune"]
        c = unreal.get_default_object(bel.generated_class(child))
        c.set_editor_property("StoneMesh", a["dolmens"][ty])
        c.set_editor_property("RuneTexture", a["textures"][ty])
        c.set_editor_property("RuneColor", unreal.LinearColor(*RUNE_COLOR.get(ty, RUNE_DEFAULT), 1))
        c.set_editor_property("RuneLocation", unreal.Vector(rune["x"], 0, rune["z"]))
        c.set_editor_property("RuneScale", unreal.Vector(1, rune["size"] / 100.0, rune["size"] / 100.0))
        c.set_editor_property("RuneLightLocation", unreal.Vector(rune["x"] - 140, 0, rune["z"]))
        bps["types"][ty] = child

    # Forest: the existing ElPaso snowy trees as instances.
    bp, new = make_bp(folder + "BP_MapForest", unreal.Actor)
    if new:
        root = handles(bp)[0]
        mat = unreal.load_asset("/Game/Media/Visual/Gameplay/Environment/Micro/Materials/Snow/arbol03-04_Snow_ElPaso_M")
        for comp_name, mesh in (("PinesA", "arbol03_ElPaso"), ("PinesB", "arbol04_ElPaso")):
            _, c = add_component(bp, unreal.HierarchicalInstancedStaticMeshComponent, comp_name, root)
            c.set_editor_property("static_mesh", unreal.load_asset("/Game/Media/Visual/Gameplay/Environment/Micro/Models/ElPaso/" + mesh))
            c.set_editor_property("override_materials", [mat])
            c.set_collision_profile_name("NoCollision")
    bel.compile_blueprint(bp); bps["forest"] = bp

    for b in [bps["manager"], bps["trail"], bps["dolmen"], bps["forest"]] + list(bps["types"].values()):
        assets.save_loaded_asset(b)
    log("blueprints ready")
    return bps

# ------------------------------------------------------------------------------------------ 4. data asset
def build_graph(bps):
    graph = unreal.load_asset(BASE + "Data/DA_MapGraph_Zone1")
    camp = unreal.load_asset(BASE + "L_TestPartida")
    dialogue = unreal.load_asset("/Game/Maps/L_DialogueTest")
    # The validator needs the three sections. Third = the summit after the last camp (no combats there,
    # as DefaultCombatScenes only defines First and Second). Every edge goes uphill, so sections never go back.
    summit = {"Camp_26", "Shop_45", "Quest_46", "Boss_47"}
    entries = []
    for n in LAYOUT["nodes"]:
        ty = n["type"]; f = n["progress"]
        section = unreal.MapSection.THIRD if n["id"] in summit else unreal.MapSection.FIRST if f < .5 else unreal.MapSection.SECOND
        data = unreal.MapNodeData()
        props = {"node_id": n["id"], "node_type": ENUM_TYPE[ty], "next_nodes": n["next"], "section": section,
                 "difficulty_level": 10 if ty == "Boss" else max(1, min(9, 1 + round(f * 8)))}
        if ty == "Event":
            props["level"] = dialogue; props["event_id"] = "General_FightForRewards_01"
        elif ty != "Combat":
            props["level"] = camp            # placeholder scene, as in the previous map
        data.set_editor_properties(props)
        tr = unreal.Transform(location=unreal.Vector(*n["pos"]), rotation=unreal.Rotator(roll=0, pitch=0, yaw=n["yaw"]))
        e = unreal.MapNodeDefinition()
        e.set_editor_properties({"data": data, "local_transform": tr, "node_class": bel.generated_class(bps["types"][ty])})
        entries.append(e)
    graph.set_editor_properties({"root_node_id": LAYOUT["root"], "nodes": entries, "default_node_class": bel.generated_class(bps["dolmen"])})
    valid = graph.validate_definition()   # Python returns None when the bool is false
    assert valid is not None, "DA_MapGraph_Zone1 does not validate"
    assert assets.save_loaded_asset(graph)
    log("graph valid,", len(entries), "nodes")
    return graph

# ------------------------------------------------------------------------------------------ 5. level
OLD_LABELS = ("Landscape_MapHill", "Landscape_MapHill_Extended", "Floor", "Cube", "image_Sprite", "BlockingVolume")

def spawn_mesh(mesh, label, folder):
    a = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0))
    a.static_mesh_component.set_static_mesh(mesh)
    a.set_actor_label(label); a.set_folder_path(folder)
    return a

def build_level(a, bps, graph):
    assert levels.load_level(BASE + "MapaIntercativo")
    all_actors = actors.get_all_level_actors()
    by_label = {x.get_actor_label(): x for x in all_actors}
    old_mgr = [x for x in all_actors if isinstance(x, unreal.LevelMapManager)]
    keep = {}
    if old_mgr:
        for p in ("audio_data", "open_level_on_selection"):
            try: keep[p] = old_mgr[0].get_editor_property(p)
            except Exception: pass
    doomed = [x for x in all_actors if x.get_actor_label() in OLD_LABELS or x.get_actor_label().startswith("PathDecal_")
              or isinstance(x, unreal.LevelMapManager) or str(x.get_folder_path()).startswith("Mountain")]
    for x in doomed: actors.destroy_actor(x)
    log("removed", len(doomed), "old actors")

    spawn_mesh(a["terrain"], "Mountain_Terrain", "Mountain")
    spawn_mesh(a["peaks"], "Mountain_FarPeaks", "Mountain")

    mgr = actors.spawn_actor_from_class(bel.generated_class(bps["manager"]), unreal.Vector(0, 0, 0))
    mgr.set_actor_label("BP_MountainMapManager"); mgr.set_folder_path("Mountain")
    mgr.set_editor_property("graph_definition", graph)
    for p, v in keep.items(): mgr.set_editor_property(p, v)

    trail_cls = bel.generated_class(bps["trail"])
    for p in LAYOUT["paths"]:
        t = actors.spawn_actor_from_class(trail_cls, unreal.Vector(0, 0, 0))
        t.set_actor_label("Trail_%s_%s" % (p["from"], p["to"])); t.set_folder_path("Mountain/Trails")
        t.set_editor_property("FromNode", p["from"]); t.set_editor_property("ToNode", p["to"])
        t.get_component_by_class(unreal.StaticMeshComponent).set_static_mesh(a["trails"][p["name"]])

    forest = actors.spawn_actor_from_class(bel.generated_class(bps["forest"]), unreal.Vector(0, 0, 0))
    forest.set_actor_label("Mountain_Forest"); forest.set_folder_path("Mountain")
    comps = {c.get_name(): c for c in forest.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent)}
    groups = {0: [], 1: []}
    for tr in LAYOUT["trees"]:
        groups[tr["mesh"]].append(unreal.Transform(location=unreal.Vector(*tr["pos"]), rotation=unreal.Rotator(roll=0, pitch=0, yaw=tr["yaw"]),
                                                   scale=unreal.Vector(tr["scale"], tr["scale"], tr["scale"])))
    for key, name in ((0, "PinesA"), (1, "PinesB")):
        comp = next(c for n, c in comps.items() if n.startswith(name))
        comp.add_instances(groups[key], False, True)
    log("forest", {k: len(v) for k, v in groups.items()})

    # Camera: behind and above the first dolmen, looking up the slope. Character_Map drags it along X/Y.
    n0 = LAYOUT["nodes"][0]["pos"]
    cam = by_label.get("Camera_01")
    if cam:
        cam.set_actor_location(unreal.Vector(n0[0] - 4600, n0[1], n0[2] + 2600), False, False)
        cam.set_actor_rotation(unreal.Rotator(roll=0, pitch=-24, yaw=0), False)
        cam.camera_component.set_editor_property("field_of_view", 55.0)
    snow = by_label.get("FX_MapSnow")
    if snow: snow.set_actor_location(unreal.Vector(n0[0] + 3000, n0[1], n0[2] + 3500), False, False)

    # Fog over the summit: the rest of the mountain is still unknown.
    summit = LAYOUT["nodes"][-1]["pos"]
    fog = actors.spawn_actor_from_class(unreal.LocalFogVolume, unreal.Vector(summit[0] + 9000, 0, summit[2] + 3000))
    fog.set_actor_label("Mountain_SummitFog"); fog.set_folder_path("Mountain")
    fog.set_actor_scale3d(unreal.Vector(160, 260, 60))

    # Camera drag: the slope rises ~0.77 cm per cm and the map is ~2.6x longer than the old hill.
    char_bp = unreal.load_asset(BASE + "Blueprints/Character_Map")
    ccdo = unreal.get_default_object(bel.generated_class(char_bp))
    ccdo.set_editor_property("CameraSlopeFactor", 0.77)
    ccdo.set_editor_property("DragSensitivity", 20.0)
    assets.save_loaded_asset(char_bp)

    assert levels.save_current_level()
    log("level saved")

# ------------------------------------------------------------------------------------------ main
try:
    backup()
    a = import_assets()
    bps = build_blueprints(a)
    graph = build_graph(bps)
    build_level(a, bps, graph)
    assets.save_directory(MNT, only_if_is_dirty=True, recursive=True)
    log("DONE")
except Exception:
    log("ERROR", traceback.format_exc())
finally:
    with open(os.path.join(GEN, "build_report.txt"), "w", encoding="utf-8") as fh: fh.write("\n".join(LOG))
    if os.environ.get("MOUNTAIN_MAP_QUIT", "1") == "1": unreal.SystemLibrary.quit_editor()
