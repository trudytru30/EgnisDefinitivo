"""Writes the Blueprint graphs of the mountain map as clipboard text (Graphs/*.t3d), ready to paste in each EventGraph.

  python -I graphs.py            -> Scripts/MountainMap/Graphs/BP_MapTrail.t3d, BP_MountainMapManager.t3d, BP_MapNode_Dolmen.t3d

Logic summary (the same rules as the web prototype):
  - "Impossible" node: Locked and not reachable from the current node (BP_MountainMapManager.RecomputeImpossibleNodes).
  - Dolmen: rune glow by state (Locked dim, Available pulsing, InProgress bright, Completed/Impossible dark);
    a completed dolmen falls back, animated only for the node the player has just finished.
  - Trail: locked / open (drawn from its origin when it opens) / dead.
"""
import os
from t3d import *

MNT = "/Game/GameDesign/Luis/Level_Proto/MapaJuego/Mountain/Blueprints/"
MANAGER = bpc(MNT + "BP_MountainMapManager.BP_MountainMapManager_C")
TRAIL = bpc(MNT + "BP_MapTrail.BP_MapTrail_C")
MAPNODE = cls("/Script/EgnisDef.MapNode")
SUBSYS = "/Script/EgnisDef.MapProgressionSubsystem"
STATE = "/Script/EgnisDef.EMapNodeState"
MID = cls("/Script/Engine.MaterialInstanceDynamic")
WORLD_CTX = ("WorldContextObject", OBJ(cls("/Script/CoreUObject.Object")), {"hidden": True})
SELF = ("object", "self", None, None)
NODE_DATA = st("/Script/EgnisDef.MapNodeData")

def obj_default(path):  # class pin default
    return '"%s"' % path

def get_state(g, x, y, progression, node_id_pin=None, node_id=None):
    n = g.call(x, y, cls(SUBSYS), "GetNodeState", [("NodeID", NAME, {"default": node_id or "None"})],
               [("ReturnValue", ENUM(en(STATE)))], pure=True, self_type=OBJ(cls(SUBSYS)))
    g.link(progression["ReturnValue"], n["self"])
    if node_id_pin: g.link(node_id_pin, n["NodeID"])
    return n

def current_node(g, x, y, progression):
    n = g.call(x, y, cls(SUBSYS), "GetCurrentNode", [], [("ReturnValue", NAME)], pure=True, self_type=OBJ(cls(SUBSYS)))
    g.link(progression["ReturnValue"], n["self"])
    return n

def name_eq(g, x, y, a, b=None, b_default="None"):
    n = g.math(x, y, "EqualEqual_NameName", [("A", NAME, {"default": "None"}), ("B", NAME, {"default": b_default})], BOOL)
    g.link(a, n["A"])
    if b: g.link(b, n["B"])
    return n

def break_node_data(g, x, y, data_pin):
    n = Node(g, "/Script/BlueprintGraph.K2Node_BreakStruct", x, y, ["bMadeAfterOverridePinRemoval=True", "StructType=%s" % NODE_DATA])
    n.add("MapNodeData", "in", STRUCT(NODE_DATA))
    n.add("EventID", "out", NAME).add("NodeID", "out", NAME).add("Section", "out", ENUM(en("/Script/EgnisDef.EMapSection")))
    n.add("NodeType", "out", ENUM(en("/Script/EgnisDef.EMapNodeType"))).add("DifficultyLevel", "out", INT)
    n.add("Level", "out", ("softobject", "", cls("/Script/Engine.World"), None)).add("NextNodes", "out", ARRAY(NAME))
    g.link(data_pin, n["MapNodeData"])
    return n

def set_scalar(g, x, y, mid_pin, param, value_pin=None, value=None):
    n = g.call(x, y, MID, "SetScalarParameterValue", [("ParameterName", NAME, {"default": param}), ("Value", FLOAT, {"default": value or "0.0"})],
               self_type=OBJ(MID))
    g.link(mid_pin, n["self"])
    if value_pin: g.link(value_pin, n["Value"])
    return n

def actor_of_class(g, x, y, cls_quoted, cls_default, out_type):
    n = g.call(x, y, cls(LIB["stat"]), "GetActorOfClass", [WORLD_CTX, ("ActorClass", CLASS(cls_quoted), {"default_obj": obj_default(cls_default)})],
               [("ReturnValue", out_type)], static="stat")
    return n

def all_actors_of_class(g, x, y, cls_quoted, cls_default, elem_type):
    return g.call(x, y, cls(LIB["stat"]), "GetAllActorsOfClass", [WORLD_CTX, ("ActorClass", CLASS(cls_quoted), {"default_obj": obj_default(cls_default)})],
                  [("OutActors", ARRAY(elem_type))], static="stat")

# =================================================================================================== BP_MapTrail
def trail_graph():
    g = Graph()
    # --- Setup
    g.comment("EnsureTrailMaterial: crea el material propio del sendero (solo la primera vez).\\n"
              "Se llama en BeginPlay y al refrescar, porque un dolmen puede refrescar el sendero antes de su BeginPlay.", -40, -120, 1500, 320)
    bp = g.event(0, 0, cls("/Script/Engine.Actor"), "ReceiveBeginPlay")
    ensure_bp = g.call(220, 0, None, "EnsureTrailMaterial", [], self_type=SELF)
    g.link(bp["then"], ensure_bp["execute"])
    ens = g.custom_event(0, 160, "EnsureTrailMaterial")
    cur_mid = g.get(0, 260, "TrailMaterial", OBJ(MID))
    valid = g.call(220, 260, cls(LIB["sys"]), "IsValid", [("Object", OBJ(cls("/Script/CoreUObject.Object")))],
                   [("ReturnValue", BOOL)], pure=True, static="sys")
    g.link(cur_mid["TrailMaterial"], valid["Object"])
    has = g.branch(420, 160); g.link(valid["ReturnValue"], has["Condition"])
    trail = g.get(560, 300, "Trail", OBJ(cls("/Script/Engine.StaticMeshComponent")))
    dmi = g.call(660, 160, cls("/Script/Engine.PrimitiveComponent"), "CreateDynamicMaterialInstance",
                 [("ElementIndex", INT, {"default": "0"}), ("SourceMaterial", OBJ(cls("/Script/Engine.MaterialInterface"))),
                  ("OptionalName", NAME, {"default": "None"})], [("ReturnValue", OBJ(MID))],
                 self_type=OBJ(cls("/Script/Engine.PrimitiveComponent")))
    s = g.set(1000, 160, "TrailMaterial", OBJ(MID))
    g.link(trail["Trail"], dmi["self"]); g.link(ens["then"], has["execute"])
    g.chain(has["else"], dmi["execute"], dmi["then"], s["execute"]); g.link(dmi["ReturnValue"], s["TrailMaterial"])

    # --- RefreshTrail
    y0 = 400
    g.comment("RefreshTrail: lo llama el dolmen de destino cada vez que cambia el progreso del mapa.\\n"
              "Muerto = algun extremo es imposible. Abierto = el origen esta completado y el destino ya no esta bloqueado.", -40, y0 - 120, 2900, 980)
    ev = g.custom_event(0, y0, "RefreshTrail", [("Manager", OBJ(MANAGER))])
    prog = g.subsystem(0, y0 + 260, SUBSYS)
    frm = g.get(0, y0 + 380, "FromNode", NAME); to = g.get(0, y0 + 480, "ToNode", NAME)
    imp = g.get(240, y0 + 160, "ImpossibleNodes", ARRAY(NAME), owner_type=OBJ(MANAGER), owner_cls=MANAGER)
    g.link(ev["Manager"], imp["self"])
    c_from = g.array_fn(520, y0 + 140, "Array_Contains", NAME, "ItemToFind", BOOL, pure=True)
    c_to = g.array_fn(520, y0 + 260, "Array_Contains", NAME, "ItemToFind", BOOL, pure=True)
    g.link(imp["ImpossibleNodes"], c_from["TargetArray"]); g.link(frm["FromNode"], c_from["ItemToFind"])
    g.link(imp["ImpossibleNodes"], c_to["TargetArray"]); g.link(to["ToNode"], c_to["ItemToFind"])
    dead = g.math(820, y0 + 200, "BooleanOR", [("A", BOOL, {"default": "false"}), ("B", BOOL, {"default": "false"})], BOOL)
    g.link(c_from["ReturnValue"], dead["A"]); g.link(c_to["ReturnValue"], dead["B"])

    st_from = get_state(g, 240, y0 + 400, prog, frm["FromNode"]); st_to = get_state(g, 240, y0 + 520, prog, to["ToNode"])
    done = g.enum_eq(520, y0 + 400, STATE, "Completed"); g.link(st_from["ReturnValue"], done["A"])
    locked = g.enum_eq(520, y0 + 520, STATE, "Locked"); g.link(st_to["ReturnValue"], locked["A"])
    unlocked = g.math(720, y0 + 520, "Not_PreBool", [("A", BOOL, {"default": "false"})], BOOL); g.link(locked["ReturnValue"], unlocked["A"])
    opened = g.math(900, y0 + 440, "BooleanAND", [("A", BOOL, {"default": "false"}), ("B", BOOL, {"default": "false"})], BOOL)
    g.link(done["ReturnValue"], opened["A"]); g.link(unlocked["ReturnValue"], opened["B"])

    sel_open = g.math(1100, y0 + 380, "SelectFloat", [("A", DOUBLE, {"default": "1.0"}), ("B", DOUBLE, {"default": "0.0"}), ("bPickA", BOOL, {"default": "false"})], DOUBLE)
    g.link(opened["ReturnValue"], sel_open["bPickA"])
    new_state = g.math(1340, y0 + 260, "SelectFloat", [("A", DOUBLE, {"default": "2.0"}), ("B", DOUBLE, {"default": "0.0"}), ("bPickA", BOOL, {"default": "false"})], DOUBLE)
    g.link(sel_open["ReturnValue"], new_state["B"]); g.link(dead["ReturnValue"], new_state["bPickA"])
    cur_state = g.get(1340, y0 + 160, "TrailState", DOUBLE)
    changed = g.math(1580, y0 + 160, "NotEqual_DoubleDouble", [("A", DOUBLE, {"default": "0.0"}), ("B", DOUBLE, {"default": "0.0"})], BOOL)
    g.link(new_state["ReturnValue"], changed["A"]); g.link(cur_state["TrailState"], changed["B"])

    br = g.branch(1820, y0)
    s_state = g.set(2060, y0, "TrailState", DOUBLE); g.link(new_state["ReturnValue"], s_state["TrailState"])
    mid = g.get(2060, y0 + 200, "TrailMaterial", OBJ(MID))
    p_state = set_scalar(g, 2300, y0, mid["TrailMaterial"], "PathState", s_state["Output_Get"])
    # Reveal from the origin only if this trail opens from the node the player has just completed.
    from_is_current = name_eq(g, 2060, y0 + 420, frm["FromNode"], current_node(g, 1820, y0 + 480, prog)["ReturnValue"])
    animate = g.math(2300, y0 + 380, "BooleanAND", [("A", BOOL, {"default": "false"}), ("B", BOOL, {"default": "false"})], BOOL)
    g.link(opened["ReturnValue"], animate["A"]); g.link(from_is_current["ReturnValue"], animate["B"])
    now = g.call(2300, y0 + 560, cls(LIB["stat"]), "GetTimeSeconds", [WORLD_CTX], [("ReturnValue", DOUBLE)], pure=True, static="stat")
    start = g.math(2520, y0 + 380, "SelectFloat", [("A", DOUBLE, {"default": "0.0"}), ("B", DOUBLE, {"default": "-1000.0"}), ("bPickA", BOOL, {"default": "false"})], DOUBLE)
    g.link(now["ReturnValue"], start["A"]); g.link(animate["ReturnValue"], start["bPickA"])
    p_start = set_scalar(g, 2580, y0, mid["TrailMaterial"], "RevealStart", start["ReturnValue"])
    g.link(changed["ReturnValue"], br["Condition"])
    ensure = g.call(1580, y0 - 20, None, "EnsureTrailMaterial", [], self_type=SELF)
    g.chain(ev["then"], ensure["execute"], ensure["then"], br["execute"], br["then"], s_state["execute"], s_state["then"], p_state["execute"], p_state["then"], p_start["execute"])
    return g

# =================================================================================================== BP_MountainMapManager
def manager_graph():
    g = Graph()
    y0 = 0
    g.comment("RecomputeImpossibleNodes: casillas bloqueadas a las que ya no se puede llegar desde la casilla actual.\\n"
              "Recorre el grafo hacia delante desde la casilla actual (ReachableNodes) y marca el resto de bloqueadas como imposibles.", -40, -140, 3300, 1120)
    ev = g.custom_event(0, y0, "RecomputeImpossibleNodes")
    prog = g.subsystem(0, y0 + 200, SUBSYS)
    imp = g.get(260, y0 + 160, "ImpossibleNodes", ARRAY(NAME)); reach = g.get(260, y0 + 260, "ReachableNodes", ARRAY(NAME))
    clr_imp = g.array_fn(260, y0, "Array_Clear", NAME); clr_reach = g.array_fn(520, y0, "Array_Clear", NAME)
    g.link(imp["ImpossibleNodes"], clr_imp["TargetArray"]); g.link(reach["ReachableNodes"], clr_reach["TargetArray"])
    cur = current_node(g, 520, y0 + 220, prog)
    is_none = name_eq(g, 760, y0 + 180, cur["ReturnValue"])
    br = g.branch(800, y0)
    g.comment("Mapa recien empezado: todo es alcanzable", 1040, y0 - 60, 320, 120, (0.3, 0.3, 0.3))
    add_cur = g.array_fn(1080, y0 + 120, "Array_Add", NAME, "NewItem", INT)
    g.link(reach["ReachableNodes"], add_cur["TargetArray"]); g.link(cur["ReturnValue"], add_cur["NewItem"])
    s_idx0 = g.set(1340, y0 + 120, "SearchIndex", INT, default="0")
    # while SearchIndex < Length(ReachableNodes)
    idx = g.get(1340, y0 + 320, "SearchIndex", INT)
    length = g.array_fn(1340, y0 + 420, "Array_Length", NAME, ret=INT, pure=True); g.link(reach["ReachableNodes"], length["TargetArray"])
    less = g.math(1580, y0 + 340, "Less_IntInt", [("A", INT, {"default": "0"}), ("B", INT, {"default": "0"})], BOOL)
    g.link(idx["SearchIndex"], less["A"]); g.link(length["ReturnValue"], less["B"])
    wl = g.while_loop(1580, y0 + 120); g.link(less["ReturnValue"], wl["Condition"])
    item = g.array_item(1820, y0 + 340, NAME); g.link(reach["ReachableNodes"], item["Array"]); g.link(idx["SearchIndex"], item["Dimension 1"])
    data = g.call(2040, y0 + 340, cls(SUBSYS), "GetNodeData", [("NodeID", NAME, {"default": "None"})],
                  [("Data", STRUCT(NODE_DATA)), ("ReturnValue", BOOL)], pure=True, self_type=OBJ(cls(SUBSYS)))
    g.link(prog["ReturnValue"], data["self"]); g.link(item["Output"], data["NodeID"])
    brk = break_node_data(g, 2300, y0 + 340, data["Data"])
    fe = g.for_each(1840, y0 + 80, NAME); g.link(brk["NextNodes"], fe["Array"])
    add_next = g.array_fn(2120, y0 + 40, "Array_AddUnique", NAME, "NewItem", INT)
    g.link(reach["ReachableNodes"], add_next["TargetArray"]); g.link(fe["Array Element"], add_next["NewItem"])
    inc = g.math(2120, y0 + 220, "Add_IntInt", [("A", INT, {"default": "0"}), ("B", INT, {"default": "1"})], INT); g.link(idx["SearchIndex"], inc["A"])
    s_idx = g.set(2380, y0 + 180, "SearchIndex", INT); g.link(inc["ReturnValue"], s_idx["SearchIndex"])
    g.chain(ev["then"], clr_imp["execute"], clr_imp["then"], clr_reach["execute"], clr_reach["then"], br["execute"],
            br["else"], add_cur["execute"], add_cur["then"], s_idx0["execute"], s_idx0["then"], wl["execute"],
            wl["LoopBody"], fe["Exec"], fe["LoopBody"], add_next["execute"], fe["Completed"], s_idx["execute"])
    g.link(is_none["ReturnValue"], br["Condition"])

    # every locked node outside ReachableNodes is impossible
    y1 = y0 + 640
    all_nodes = all_actors_of_class(g, 1840, y1, MAPNODE, "/Script/EgnisDef.MapNode", OBJ(MAPNODE))
    fe2 = g.for_each(2120, y1, OBJ(MAPNODE)); g.link(all_nodes["OutActors"], fe2["Array"])
    ndata = g.get(2120, y1 + 200, "Data", STRUCT(NODE_DATA), owner_type=OBJ(MAPNODE), owner_cls=MAPNODE); g.link(fe2["Array Element"], ndata["self"])
    nbrk = break_node_data(g, 2340, y1 + 200, ndata["Data"])
    nstate = get_state(g, 2560, y1 + 160, prog, nbrk["NodeID"])
    is_locked = g.enum_eq(2780, y1 + 160, STATE, "Locked"); g.link(nstate["ReturnValue"], is_locked["A"])
    in_reach = g.array_fn(2560, y1 + 300, "Array_Contains", NAME, "ItemToFind", BOOL, pure=True)
    g.link(reach["ReachableNodes"], in_reach["TargetArray"]); g.link(nbrk["NodeID"], in_reach["ItemToFind"])
    not_reach = g.math(2780, y1 + 300, "Not_PreBool", [("A", BOOL, {"default": "false"})], BOOL); g.link(in_reach["ReturnValue"], not_reach["A"])
    both = g.math(2980, y1 + 220, "BooleanAND", [("A", BOOL, {"default": "false"}), ("B", BOOL, {"default": "false"})], BOOL)
    g.link(is_locked["ReturnValue"], both["A"]); g.link(not_reach["ReturnValue"], both["B"])
    br2 = g.branch(2420, y1)
    add_imp = g.array_fn(2680, y1, "Array_Add", NAME, "NewItem", INT)
    g.link(imp["ImpossibleNodes"], add_imp["TargetArray"]); g.link(nbrk["NodeID"], add_imp["NewItem"])
    g.link(both["ReturnValue"], br2["Condition"])
    g.chain(wl["Completed"], all_nodes["execute"], all_nodes["then"], fe2["Exec"], fe2["LoopBody"], br2["execute"], br2["then"], add_imp["execute"])
    return g

# =================================================================================================== BP_MapNode_Dolmen
def dolmen_graph():
    g = Graph()
    SM, DEC, LIGHT, SCENE = (cls("/Script/Engine." + c) for c in ("StaticMeshComponent", "DecalComponent", "PointLightComponent", "SceneComponent"))
    # ------------------------------------------------------------ BeginPlay: configure stone and rune for the node type
    g.comment("Configurar dolmen: malla, runa (decal) y luz segun las variables de cada tipo (BP_Dolmen_*)", -40, -120, 2860, 420)
    bp = g.event(0, 0, cls("/Script/Engine.Actor"), "ReceiveBeginPlay")
    stone = g.get(240, 160, "Stone", OBJ(SM)); mesh = g.get(240, 240, "StoneMesh", OBJ(cls("/Script/Engine.StaticMesh")))
    set_mesh = g.call(260, 0, SM, "SetStaticMesh", [("NewMesh", OBJ(cls("/Script/Engine.StaticMesh")))], [("ReturnValue", BOOL)], self_type=OBJ(SM))
    g.link(stone["Stone"], set_mesh["self"]); g.link(mesh["StoneMesh"], set_mesh["NewMesh"])
    rune = g.get(520, 180, "Rune", OBJ(DEC))
    dmi = g.call(560, 0, DEC, "CreateDynamicMaterialInstance", [], [("ReturnValue", OBJ(MID))], self_type=OBJ(DEC)); g.link(rune["Rune"], dmi["self"])
    s_mid = g.set(820, 0, "RuneMaterial", OBJ(MID)); g.link(dmi["ReturnValue"], s_mid["RuneMaterial"])
    tex = g.get(1060, 200, "RuneTexture", OBJ(cls("/Script/Engine.Texture2D")))
    set_tex = g.call(1060, 0, MID, "SetTextureParameterValue", [("ParameterName", NAME, {"default": "RuneTexture"}), ("Value", OBJ(cls("/Script/Engine.Texture")))], self_type=OBJ(MID))
    g.link(s_mid["Output_Get"], set_tex["self"]); g.link(tex["RuneTexture"], set_tex["Value"])
    color = g.get(1340, 200, "RuneColor", STRUCT(LINEAR))
    set_col = g.call(1340, 0, MID, "SetVectorParameterValue", [("ParameterName", NAME, {"default": "RuneColor"}), ("Value", STRUCT(LINEAR))], self_type=OBJ(MID))
    g.link(s_mid["Output_Get"], set_col["self"]); g.link(color["RuneColor"], set_col["Value"])
    rloc = g.get(1620, 200, "RuneLocation", STRUCT(VECTOR))
    def set_rel_loc(x, y, comp_pin, loc_pin):
        n = g.call(x, y, SCENE, "K2_SetRelativeLocation", [("NewLocation", STRUCT(VECTOR)), ("bSweep", BOOL, {"default": "false"}), ("bTeleport", BOOL, {"default": "false"})],
                   [("SweepHitResult", STRUCT(HIT))], self_type=OBJ(SCENE))
        g.link(comp_pin, n["self"]); g.link(loc_pin, n["NewLocation"]); return n
    loc_rune = set_rel_loc(1620, 0, rune["Rune"], rloc["RuneLocation"])
    rscale = g.get(1900, 200, "RuneScale", STRUCT(VECTOR))
    scale_rune = g.call(1900, 0, SCENE, "SetRelativeScale3D", [("NewScale3D", STRUCT(VECTOR))], self_type=OBJ(SCENE))
    g.link(rune["Rune"], scale_rune["self"]); g.link(rscale["RuneScale"], scale_rune["NewScale3D"])
    light = g.get(2160, 180, "RuneLight", OBJ(LIGHT)); lloc = g.get(2160, 260, "RuneLightLocation", STRUCT(VECTOR))
    loc_light = set_rel_loc(2160, 0, light["RuneLight"], lloc["RuneLightLocation"])
    set_lc = g.call(2440, 0, cls("/Script/Engine.LightComponent"), "SetLightColor", [("NewLightColor", STRUCT(LINEAR)), ("bSRGB", BOOL, {"default": "true"})],
                    self_type=OBJ(cls("/Script/Engine.LightComponent")))
    g.link(light["RuneLight"], set_lc["self"]); g.link(color["RuneColor"], set_lc["NewLightColor"])
    g.chain(bp["then"], set_mesh["execute"], set_mesh["then"], dmi["execute"], dmi["then"], s_mid["execute"], s_mid["then"], set_tex["execute"],
            set_tex["then"], set_col["execute"], set_col["then"], loc_rune["execute"], loc_rune["then"], scale_rune["execute"],
            scale_rune["then"], loc_light["execute"], loc_light["then"], set_lc["execute"])

    # ------------------------------------------------------------ RefreshVisualState
    y0 = 520
    data = g.get(540, y0 + 300, "Data", STRUCT(NODE_DATA))
    g.comment("RefreshVisualState (lo llama el LevelMapManager con el estado de la casilla).\\n"
              "Imposible = bloqueada e inalcanzable: runa apagada. Bloqueada: tenue. Disponible: late. En curso: intensa. Completada: se derrumba.",
              -40, y0 - 140, 2260, 1000)
    ev = g.event(0, y0, MAPNODE, "RefreshVisualState", [("NewState", ENUM(en(STATE)))])
    mgr = actor_of_class(g, 260, y0, MANAGER, MNT + "BP_MountainMapManager.BP_MountainMapManager_C", OBJ(MANAGER))
    recompute = g.call(540, y0, MANAGER, "RecomputeImpossibleNodes", [], self_type=OBJ(MANAGER)); g.link(mgr["ReturnValue"], recompute["self"])
    imp = g.get(540, y0 + 180, "ImpossibleNodes", ARRAY(NAME), owner_type=OBJ(MANAGER), owner_cls=MANAGER); g.link(mgr["ReturnValue"], imp["self"])
    brk =break_node_data(g, 760, y0 + 300, data["Data"])
    contains = g.array_fn(820, y0 + 180, "Array_Contains", NAME, "ItemToFind", BOOL, pure=True)
    g.link(imp["ImpossibleNodes"], contains["TargetArray"]); g.link(brk["NodeID"], contains["ItemToFind"])
    s_imp = g.set(820, y0, "bImpossible", BOOL); g.link(contains["ReturnValue"], s_imp["bImpossible"])
    br = g.branch(1080, y0); g.link(s_imp["Output_Get"], br["Condition"])
    sw = g.switch_enum(1080, y0 + 200, STATE, ["Locked", "Available", "InProgress", "Completed"]); g.link(ev["NewState"], sw["Selection"])
    g.chain(ev["then"], mgr["execute"], mgr["then"], recompute["execute"], recompute["then"], s_imp["execute"], s_imp["then"], br["execute"], br["else"], sw["execute"])

    # One row per case: SET Glow -> SET Pulse, then ApplyRuneGlow (Completed collapses first).
    rows = [("then", br, 0.0, 0.0), ("Locked", sw, 0.35, 0.0), ("Available", sw, 1.0, 1.0), ("InProgress", sw, 1.3, 0.0), ("Completed", sw, 0.0, 0.0)]
    apply = g.call(1980, y0 + 320, None, "ApplyRuneGlow", [], self_type=SELF)
    collapse = g.call(1980, y0 + 620, None, "Collapse", [], self_type=SELF)
    for i, (pin, src, glow, pulse) in enumerate(rows):
        y = y0 - 20 + i * 150
        s_g = g.set(1380, y, "Glow", DOUBLE, default=str(glow)); s_p = g.set(1640, y, "Pulse", DOUBLE, default=str(pulse))
        g.chain(src[pin], s_g["execute"], s_g["then"], s_p["execute"])
        g.link(s_p["then"], collapse["execute"] if pin == "Completed" else apply["execute"])
    g.link(collapse["then"], apply["execute"])

    # ------------------------------------------------------------ ApplyRuneGlow
    y1 = y0 + 1060
    g.comment("ApplyRuneGlow: aplica Glow/Pulse a la runa y su luz, y refresca los senderos que llegan a esta casilla", -40, y1 - 120, 2760, 640)
    ce = g.custom_event(0, y1, "ApplyRuneGlow")
    mid = g.get(240, y1 + 200, "RuneMaterial", OBJ(MID)); glow = g.get(240, y1 + 300, "Glow", DOUBLE); pulse = g.get(240, y1 + 400, "Pulse", DOUBLE)
    p_glow = set_scalar(g, 260, y1, mid["RuneMaterial"], "Glow", glow["Glow"])
    p_pulse = set_scalar(g, 540, y1, mid["RuneMaterial"], "Pulse", pulse["Pulse"])
    light = g.get(820, y1 + 200, "RuneLight", OBJ(LIGHT)); li = g.get(820, y1 + 300, "LightIntensity", DOUBLE)
    mul = g.math(1040, y1 + 260, "Multiply_DoubleDouble", [("A", DOUBLE, {"default": "0.0"}), ("B", DOUBLE, {"default": "0.0"})], DOUBLE)
    g.link(glow["Glow"], mul["A"]); g.link(li["LightIntensity"], mul["B"])
    set_int = g.call(820, y1, cls("/Script/Engine.LightComponent"), "SetIntensity", [("NewIntensity", FLOAT, {"default": "0.0"})], self_type=OBJ(cls("/Script/Engine.LightComponent")))
    g.link(light["RuneLight"], set_int["self"]); g.link(mul["ReturnValue"], set_int["NewIntensity"])
    mgr2 = actor_of_class(g, 1100, y1, MANAGER, MNT + "BP_MountainMapManager.BP_MountainMapManager_C", OBJ(MANAGER))
    trails = all_actors_of_class(g, 1380, y1, TRAIL, MNT + "BP_MapTrail.BP_MapTrail_C", OBJ(TRAIL))
    fe = g.for_each(1660, y1, OBJ(TRAIL)); g.link(trails["OutActors"], fe["Array"])
    to = g.get(1660, y1 + 260, "ToNode", NAME, owner_type=OBJ(TRAIL), owner_cls=TRAIL); g.link(fe["Array Element"], to["self"])
    data2 = g.get(1660, y1 + 380, "Data", STRUCT(NODE_DATA)); brk2 = break_node_data(g, 1860, y1 + 380, data2["Data"])
    mine = name_eq(g, 2080, y1 + 260, to["ToNode"], brk2["NodeID"])
    br2 = g.branch(1980, y1)
    refresh = g.call(2240, y1, TRAIL, "RefreshTrail", [("Manager", OBJ(MANAGER))], self_type=OBJ(TRAIL))
    g.link(fe["Array Element"], refresh["self"]); g.link(mgr2["ReturnValue"], refresh["Manager"]); g.link(mine["ReturnValue"], br2["Condition"])
    g.chain(ce["then"], p_glow["execute"], p_glow["then"], p_pulse["execute"], p_pulse["then"], set_int["execute"], set_int["then"], mgr2["execute"],
            mgr2["then"], trails["execute"], trails["then"], fe["Exec"], fe["LoopBody"], br2["execute"], br2["then"], refresh["execute"])

    # ------------------------------------------------------------ Collapse
    y2 = y1 + 700
    g.comment("Collapse: el dolmen cae hacia atras. Solo se anima en la casilla que el jugador acaba de completar; el resto ya aparece caido.",
              -40, y2 - 120, 1900, 560)
    ce2 = g.custom_event(0, y2, "Collapse")
    col = g.get(240, y2 + 200, "bCollapsed", BOOL)
    br3 = g.branch(260, y2); g.link(col["bCollapsed"], br3["Condition"])
    s_col = g.set(520, y2, "bCollapsed", BOOL, default="true")
    prog = g.subsystem(520, y2 + 300, SUBSYS)
    data3 = g.get(520, y2 + 200, "Data", STRUCT(NODE_DATA)); brk3 = break_node_data(g, 720, y2 + 160, data3["Data"])
    just_done = name_eq(g, 960, y2 + 220, brk3["NodeID"], current_node(g, 760, y2 + 360, prog)["ReturnValue"])
    br4 = g.branch(1000, y2); g.link(just_done["ReturnValue"], br4["Condition"])
    pivot = g.get(1000, y2 + 400, "Pivot", OBJ(SCENE)); rot = g.get(1000, y2 + 480, "CollapsedRotation", STRUCT(ROTATOR))
    move = g.call(1260, y2 - 40, cls(LIB["sys"]), "MoveComponentTo",
                  [("Move", EXEC), ("Stop", EXEC), ("Return", EXEC),  # MoveAction is expanded into exec inputs
                   ("Component", OBJ(cls("/Script/Engine.SceneComponent"))), ("TargetRelativeLocation", STRUCT(VECTOR), {"default": "0.000000,0.000000,0.000000"}),
                   ("TargetRelativeRotation", STRUCT(ROTATOR)), ("bEaseOut", BOOL, {"default": "true"}), ("bEaseIn", BOOL, {"default": "false"}),
                   ("OverTime", FLOAT, {"default": "1.400000"}), ("bForceShortestRotationPath", BOOL, {"default": "true"}),
                   ("LatentInfo", STRUCT(LATENT), {"hidden": True})],
                  [], pure=True, static="sys")
    move.add("then", "out", EXEC)
    g.link(pivot["Pivot"], move["Component"]); g.link(rot["CollapsedRotation"], move["TargetRelativeRotation"])
    snap = g.call(1260, y2 + 220, SCENE, "K2_SetRelativeRotation", [("NewRotation", STRUCT(ROTATOR)), ("bSweep", BOOL, {"default": "false"}), ("bTeleport", BOOL, {"default": "false"})],
                  [("SweepHitResult", STRUCT(HIT))], self_type=OBJ(SCENE))
    g.link(pivot["Pivot"], snap["self"]); g.link(rot["CollapsedRotation"], snap["NewRotation"])
    g.chain(ce2["then"], br3["execute"], br3["else"], s_col["execute"], s_col["then"], br4["execute"], br4["then"], move["Move"], br4["else"], snap["execute"])
    return g

# =================================================================================================== Character_Map (map camera)
INPUTS = "/Game/GameDesign/Luis/Level_Proto/MapaJuego/InputActions/"
ACTOR = cls("/Script/Engine.Actor")
PC = cls("/Script/Engine.PlayerController")
VEC, ROT = STRUCT(VECTOR), STRUCT(ROTATOR)

def player_controller(g, x, y):
    return g.call(x, y, cls(LIB["stat"]), "GetPlayerController", [WORLD_CTX, ("PlayerIndex", INT, {"default": "0"})],
                  [("ReturnValue", OBJ(PC))], pure=True, static="stat")

def set_on(g, x, y, owner, var, t, default, target_pin):
    """SET a variable of another object (e.g. PlayerController.bShowMouseCursor)."""
    n = Node(g, "/Script/BlueprintGraph.K2Node_VariableSet", x, y,
             ['VariableReference=(MemberParent=%s,MemberName="%s")' % (cls(owner), var), "SelfContextInfo=NotSelfContext"])
    n.add("execute", "in", EXEC).add("then", "out", EXEC).add(var, "in", t, default=default).add("Output_Get", "out", t)
    n.add("self", "in", OBJ(cls(owner)))
    g.link(target_pin, n["self"])
    return n

def input_action(g, x, y, name, value_type):
    n = Node(g, "/Script/InputBlueprintNodes.K2Node_EnhancedInputAction", x, y,
             ['InputAction="/Script/EnhancedInput.InputAction\'%s%s.%s\'"' % (INPUTS, name, name)])
    for p in ("Triggered", "Started", "Ongoing", "Canceled", "Completed"): n.add(p, "out", EXEC)
    n.add("ActionValue", "out", value_type).add("ElapsedSeconds", "out", DOUBLE).add("TriggeredSeconds", "out", DOUBLE)
    n.add("InputAction", "out", OBJ(cls("/Script/EnhancedInput.InputAction")))
    return n

def actor_fn(g, x, y, func, target_pin, inputs=(), outputs=(), pure=False):
    n = g.call(x, y, ACTOR, func, inputs, outputs, pure=pure, self_type=OBJ(ACTOR))
    g.link(target_pin, n["self"])
    return n

def dd(g, x, y, func, a=None, b=None, a_def="0.0", b_def="0.0"):
    """Double math with two inputs (Add/Subtract/Multiply/Divide_DoubleDouble, FMin, GreaterEqual...)."""
    out = BOOL if func.startswith(("Greater", "Less")) else DOUBLE
    n = g.math(x, y, func, [("A", DOUBLE, {"default": a_def}), ("B", DOUBLE, {"default": b_def})], out)
    if a: g.link(a, n["A"])
    if b: g.link(b, n["B"])
    return n

def break_vector(g, x, y, vec_pin):
    n = g.math(x, y, "BreakVector", [("InVec", VEC, {"default": "0, 0, 0"})], DOUBLE)
    n.pins = [p for p in n.pins if p.name != "ReturnValue"]
    n.add("X", "out", DOUBLE).add("Y", "out", DOUBLE).add("Z", "out", DOUBLE)
    g.link(vec_pin, n["InVec"])
    return n

def ground_trace(g, x, y, x_pin, y_pin):
    """Vertical line trace at (X, Y): returns the trace node (ReturnValue = hit) and the ground Z pin."""
    top = g.math(x, y + 120, "MakeVector", [("X", DOUBLE, {"default": "0.0"}), ("Y", DOUBLE, {"default": "0.0"}), ("Z", DOUBLE, {"default": "200000.0"})], VEC)
    bottom = g.math(x, y + 260, "MakeVector", [("X", DOUBLE, {"default": "0.0"}), ("Y", DOUBLE, {"default": "0.0"}), ("Z", DOUBLE, {"default": "-200000.0"})], VEC)
    for v in (top, bottom): g.link(x_pin, v["X"]); g.link(y_pin, v["Y"])
    tr = g.call(x + 220, y, cls(LIB["sys"]), "LineTraceSingle",
                [WORLD_CTX, ("Start", VEC, {"default": "0, 0, 0"}), ("End", VEC, {"default": "0, 0, 0"}),
                 ("TraceChannel", ENUM(en("/Script/Engine.ETraceTypeQuery")), {"default": "TraceTypeQuery1"}),
                 ("bTraceComplex", BOOL, {"default": "true"}), ("ActorsToIgnore", ARRAY(OBJ(ACTOR)), {"ref": True, "const": True}),
                 ("DrawDebugType", ENUM(en("/Script/Engine.EDrawDebugTrace")), {"default": "None"}), ("bIgnoreSelf", BOOL, {"default": "true"}),
                 ("TraceColor", STRUCT(LINEAR), {"default": "(R=1.000000,G=0.000000,B=0.000000,A=1.000000)"}),
                 ("TraceHitColor", STRUCT(LINEAR), {"default": "(R=0.000000,G=1.000000,B=0.000000,A=1.000000)"}),
                 ("DrawTime", FLOAT, {"default": "5.000000"})],
                [("OutHit", STRUCT(HIT)), ("ReturnValue", BOOL)], static="sys")
    g.link(top["ReturnValue"], tr["Start"]); g.link(bottom["ReturnValue"], tr["End"])
    hit = g.call(x + 480, y + 160, cls(LIB["stat"]), "BreakHitResult", [("Hit", STRUCT(HIT), {"ref": True, "const": True})],
                 [("Location", VEC)], pure=True, static="stat")
    g.link(tr["OutHit"], hit["Hit"])
    hz = break_vector(g, x + 700, y + 160, hit["Location"])
    return tr, hz["Z"]

def character_map_graph():
    g = Graph()
    # ------------------------------------------------------------ BeginPlay
    g.comment("Inicio: raton visible, input del mapa y vista desde Camera_01. Despues arranca la intro desde el cielo.", -40, -120, 2340, 420)
    bp = g.event(0, 0, ACTOR, "ReceiveBeginPlay")
    pc = player_controller(g, 0, 160)
    cursor = set_on(g, 240, 0, "/Script/Engine.PlayerController", "bShowMouseCursor", BOOL, "true", pc["ReturnValue"])
    sub = Node(g, "/Script/BlueprintGraph.K2Node_GetSubsystemFromPC", 240, 200,
               ["CustomClass=%s" % cls("/Script/EnhancedInput.EnhancedInputLocalPlayerSubsystem")])
    sub.add("PlayerController", "in", OBJ(PC)).add("ReturnValue", "out", OBJ(cls("/Script/EnhancedInput.EnhancedInputLocalPlayerSubsystem")))
    g.link(pc["ReturnValue"], sub["PlayerController"])
    imc = g.call(480, 0, cls("/Script/EnhancedInput.EnhancedInputSubsystemInterface"), "AddMappingContext",
                 [("MappingContext", OBJ(cls("/Script/EnhancedInput.InputMappingContext")), {"default_obj": '"%sIMC_CameraDrag.IMC_CameraDrag"' % INPUTS}),
                  ("Priority", INT, {"default": "0"}),
                  ("Options", STRUCT(st("/Script/EnhancedInput.ModifyContextOptions")),
                   {"default": "(bIgnoreAllPressedKeysUntilRelease=True,bForceImmediately=False,bNotifyUserSettings=False)"})],
                 self_type=OBJ(cls("/Script/EnhancedInput.EnhancedInputLocalPlayerSubsystem")))
    g.link(sub["ReturnValue"], imc["self"])
    mode = Node(g, "/Script/BlueprintGraph.K2Node_CallFunction", 720, 0,
                ['FunctionReference=(MemberParent=%s,MemberName="SetInputMode_GameAndUIEx")' % cls("/Script/UMG.WidgetBlueprintLibrary")])
    mode.add("execute", "in", EXEC).add("then", "out", EXEC)
    mode.add("self", "in", OBJ(cls("/Script/UMG.WidgetBlueprintLibrary")), default_obj='"/Script/UMG.Default__WidgetBlueprintLibrary"', hidden=True)
    mode.add("PlayerController", "in", OBJ(PC)).add("InWidgetToFocus", "in", OBJ(cls("/Script/UMG.Widget")))
    mode.add("InMouseLockMode", "in", ENUM(en("/Script/Engine.EMouseLockMode")), default="DoNotLock")
    mode.add("bHideCursorDuringCapture", "in", BOOL, default="true").add("bFlushInput", "in", BOOL, default="false")
    g.link(pc["ReturnValue"], mode["PlayerController"])
    clicks = set_on(g, 960, 0, "/Script/Engine.PlayerController", "bEnableClickEvents", BOOL, "true", pc["ReturnValue"])
    tagged = g.call(1180, 0, cls(LIB["stat"]), "GetAllActorsWithTag", [WORLD_CTX, ("Tag", NAME, {"default": "Camera_01"})],
                    [("OutActors", ARRAY(OBJ(ACTOR)))], static="stat")
    first = g.array_item(1180, 200, OBJ(ACTOR)); g.link(tagged["OutActors"], first["Array"])
    s_cam = g.set(1400, 0, "FixedCamera", OBJ(ACTOR)); g.link(first["Output"], s_cam["FixedCamera"])
    view = g.call(1620, 0, PC, "SetViewTargetWithBlend",
                  [("NewViewTarget", OBJ(ACTOR)), ("BlendTime", FLOAT, {"default": "0.000000"}),
                   ("BlendFunc", ENUM(en("/Script/Engine.EViewTargetBlendFunction")), {"default": "VTBlend_Linear"}),
                   ("BlendExp", FLOAT, {"default": "0.000000"}), ("bLockOutgoing", BOOL, {"default": "false"})], self_type=OBJ(PC))
    g.link(pc["ReturnValue"], view["self"]); g.link(s_cam["Output_Get"], view["NewViewTarget"])
    start = g.call(1880, 0, None, "StartIntro", [], self_type=SELF)
    g.chain(bp["then"], cursor["execute"], cursor["then"], imc["execute"], imc["then"], mode["execute"], mode["then"], clicks["execute"],
            clicks["then"], tagged["execute"], tagged["then"], s_cam["execute"], s_cam["then"], view["execute"], view["then"], start["execute"])

    # ------------------------------------------------------------ StartIntro
    y0 = 520
    g.comment("StartIntro: guarda la posicion final de la camara y los limites de la ladera,\\n"
              "y la sube al cielo mirando hacia abajo. El Tick la baja hasta el tablero.", -40, y0 - 120, 2340, 1060)
    ce = g.custom_event(0, y0, "StartIntro")
    cam = g.get(0, y0 + 180, "FixedCamera", OBJ(ACTOR))
    loc = actor_fn(g, 200, y0 + 180, "K2_GetActorLocation", cam["FixedCamera"], outputs=[("ReturnValue", VEC)], pure=True)
    rot = actor_fn(g, 200, y0 + 300, "K2_GetActorRotation", cam["FixedCamera"], outputs=[("ReturnValue", ROT)], pure=True)
    bv = break_vector(g, 420, y0 + 180, loc["ReturnValue"])
    s_end_loc = g.set(260, y0, "IntroEndLocation", VEC); g.link(loc["ReturnValue"], s_end_loc["IntroEndLocation"])
    s_end_rot = g.set(480, y0, "IntroEndRotation", ROT); g.link(rot["ReturnValue"], s_end_rot["IntroEndRotation"])
    min_x = dd(g, 640, y0 + 160, "Subtract_DoubleDouble", bv["X"], b_def="1000.0")
    travel = g.get(640, y0 + 280, "SlopeTravel", DOUBLE)
    max_x = dd(g, 860, y0 + 220, "Add_DoubleDouble", bv["X"], travel["SlopeTravel"])
    s_min = g.set(700, y0, "CameraMinX", DOUBLE); g.link(min_x["ReturnValue"], s_min["CameraMinX"])
    s_max = g.set(920, y0, "CameraMaxX", DOUBLE); g.link(max_x["ReturnValue"], s_max["CameraMaxX"])
    s_y = g.set(1140, y0, "CameraStartY", DOUBLE); g.link(bv["Y"], s_y["CameraStartY"])
    # Height above the ground the camera looks at (LookAhead in front of it); MoveCamera keeps it constant.
    look = g.get(0, y0 + 600, "LookAhead", DOUBLE)
    ahead0 = dd(g, 180, y0 + 600, "Add_DoubleDouble", bv["X"], look["LookAhead"])
    tr0, ground0 = ground_trace(g, 360, y0 + 560, ahead0["ReturnValue"], bv["Y"])
    above = dd(g, 1300, y0 + 720, "Subtract_DoubleDouble", bv["Z"], ground0)
    keep_h = g.get(1300, y0 + 840, "CameraHeight", DOUBLE)
    h_sel = g.math(1500, y0 + 760, "SelectFloat", [("A", DOUBLE, {"default": "0.0"}), ("B", DOUBLE, {"default": "0.0"}), ("bPickA", BOOL, {"default": "false"})], DOUBLE)
    g.link(above["ReturnValue"], h_sel["A"]); g.link(keep_h["CameraHeight"], h_sel["B"]); g.link(tr0["ReturnValue"], h_sel["bPickA"])
    s_h = g.set(1700, y0 + 560, "CameraHeight", DOUBLE); g.link(h_sel["ReturnValue"], s_h["CameraHeight"])
    # Start pose: above the board, same yaw, looking down.
    brk = g.math(1100, y0 + 300, "BreakRotator", [("InRot", ROT, {"default": "0, 0, 0"})], DOUBLE)
    brk.pins = [p for p in brk.pins if p.name != "ReturnValue"]
    brk.add("Roll", "out", FLOAT).add("Pitch", "out", FLOAT).add("Yaw", "out", FLOAT)
    g.link(rot["ReturnValue"], brk["InRot"])
    pitch = g.get(1100, y0 + 440, "IntroPitch", DOUBLE)
    mk = g.math(1320, y0 + 320, "MakeRotator", [("Roll", FLOAT, {"default": "0.0"}), ("Pitch", FLOAT, {"default": "0.0"}), ("Yaw", FLOAT, {"default": "0.0"})], ROT)
    g.link(pitch["IntroPitch"], mk["Pitch"]); g.link(brk["Yaw"], mk["Yaw"])
    s_start_rot = g.set(1360, y0, "IntroStartRotation", ROT); g.link(mk["ReturnValue"], s_start_rot["IntroStartRotation"])
    offset = g.get(1320, y0 + 200, "IntroOffset", VEC)
    sky = g.math(1560, y0 + 200, "Add_VectorVector", [("A", VEC, {"default": "0, 0, 0"}), ("B", VEC, {"default": "0, 0, 0"})], VEC)
    g.link(loc["ReturnValue"], sky["A"]); g.link(offset["IntroOffset"], sky["B"])
    place = actor_fn(g, 1600, y0, "K2_SetActorLocationAndRotation", cam["FixedCamera"],
                     [("NewLocation", VEC), ("NewRotation", ROT), ("bSweep", BOOL, {"default": "false"}), ("bTeleport", BOOL, {"default": "true"})],
                     [("SweepHitResult", STRUCT(HIT)), ("ReturnValue", BOOL)])
    g.link(sky["ReturnValue"], place["NewLocation"]); g.link(s_start_rot["Output_Get"], place["NewRotation"])
    s_alpha0 = g.set(1860, y0, "IntroAlpha", DOUBLE, default="0.0")
    s_play = g.set(2080, y0, "bIntroPlaying", BOOL, default="true")
    g.chain(ce["then"], s_end_loc["execute"], s_end_loc["then"], s_end_rot["execute"], s_end_rot["then"], s_min["execute"], s_min["then"],
            s_max["execute"], s_max["then"], s_y["execute"], s_y["then"], tr0["execute"], tr0["then"], s_h["execute"], s_h["then"], s_start_rot["execute"], s_start_rot["then"], place["execute"],
            place["then"], s_alpha0["execute"], s_alpha0["then"], s_play["execute"])

    # ------------------------------------------------------------ Tick: intro or wheel scroll
    y1 = 1640
    g.comment("Tick: durante la intro la camara baja del cielo (frena al llegar: 1 - (1 - alpha)^3).\\n"
              "Despues aplica poco a poco el desplazamiento pendiente de la rueda (ScrollRemaining).", -40, y1 - 120, 2700, 1060)
    tick = g.event(0, y1, ACTOR, "ReceiveTick", [("DeltaSeconds", FLOAT)])
    playing = g.get(0, y1 + 160, "bIntroPlaying", BOOL)
    br = g.branch(220, y1); g.link(playing["bIntroPlaying"], br["Condition"])
    # intro
    dur = g.get(220, y1 + 180, "IntroDuration", DOUBLE)
    step_a = dd(g, 420, y1 + 160, "Divide_DoubleDouble", tick["DeltaSeconds"], dur["IntroDuration"], b_def="1.0")
    alpha = g.get(420, y1 + 280, "IntroAlpha", DOUBLE)
    sum_a = dd(g, 620, y1 + 200, "Add_DoubleDouble", alpha["IntroAlpha"], step_a["ReturnValue"])
    cap = dd(g, 820, y1 + 200, "FMin", sum_a["ReturnValue"], b_def="1.0")
    s_alpha = g.set(480, y1, "IntroAlpha", DOUBLE); g.link(cap["ReturnValue"], s_alpha["IntroAlpha"])
    # Ease-out cubic: left = (1 - alpha)^3 is how much of the sky offset remains; eased = 1 - left.
    inv = dd(g, 1000, y1 + 300, "Subtract_DoubleDouble", None, s_alpha["Output_Get"], a_def="1.0")
    inv2 = dd(g, 1000, y1 + 420, "Multiply_DoubleDouble", inv["ReturnValue"], inv["ReturnValue"])
    left = dd(g, 1200, y1 + 340, "Multiply_DoubleDouble", inv2["ReturnValue"], inv["ReturnValue"])
    ease = dd(g, 1200, y1 + 460, "Subtract_DoubleDouble", None, left["ReturnValue"], a_def="1.0")
    off = g.get(1380, y1 + 440, "IntroOffset", VEC)
    scaled = g.math(1560, y1 + 380, "Multiply_VectorFloat", [("A", VEC, {"default": "0, 0, 0"}), ("B", DOUBLE, {"default": "0.0"})], VEC)
    g.link(off["IntroOffset"], scaled["A"]); g.link(left["ReturnValue"], scaled["B"])
    end_loc = g.get(1560, y1 + 520, "IntroEndLocation", VEC)
    pos = g.math(1760, y1 + 440, "Add_VectorVector", [("A", VEC, {"default": "0, 0, 0"}), ("B", VEC, {"default": "0, 0, 0"})], VEC)
    g.link(end_loc["IntroEndLocation"], pos["A"]); g.link(scaled["ReturnValue"], pos["B"])
    r_a = g.get(1200, y1 + 160, "IntroStartRotation", ROT); r_b = g.get(1200, y1 + 220, "IntroEndRotation", ROT)
    rl = g.math(1400, y1 + 160, "RLerp", [("A", ROT, {"default": "0, 0, 0"}), ("B", ROT, {"default": "0, 0, 0"}), ("Alpha", FLOAT, {"default": "0.0"}),
                                         ("bShortestPath", BOOL, {"default": "true"})], ROT)
    g.link(r_a["IntroStartRotation"], rl["A"]); g.link(r_b["IntroEndRotation"], rl["B"]); g.link(ease["ReturnValue"], rl["Alpha"])
    cam_t = g.get(1760, y1 + 160, "FixedCamera", OBJ(ACTOR))
    move = actor_fn(g, 1980, y1, "K2_SetActorLocationAndRotation", cam_t["FixedCamera"],
                    [("NewLocation", VEC), ("NewRotation", ROT), ("bSweep", BOOL, {"default": "false"}), ("bTeleport", BOOL, {"default": "true"})],
                    [("SweepHitResult", STRUCT(HIT)), ("ReturnValue", BOOL)])
    g.link(pos["ReturnValue"], move["NewLocation"]); g.link(rl["ReturnValue"], move["NewRotation"])
    done = dd(g, 2000, y1 + 320, "GreaterEqual_DoubleDouble", s_alpha["Output_Get"], b_def="1.0")
    br_done = g.branch(2220, y1); g.link(done["ReturnValue"], br_done["Condition"])
    s_stop = g.set(2420, y1, "bIntroPlaying", BOOL, default="false")
    g.chain(tick["then"], br["execute"], br["then"], s_alpha["execute"], s_alpha["then"], move["execute"], move["then"], br_done["execute"],
            br_done["then"], s_stop["execute"])
    # wheel scroll (when the intro is over)
    y2 = y1 + 560
    rem = g.get(220, y2 + 160, "ScrollRemaining", DOUBLE)
    smooth = g.get(220, y2 + 260, "ScrollSmoothing", DOUBLE)
    k = dd(g, 420, y2 + 240, "Multiply_DoubleDouble", tick["DeltaSeconds"], smooth["ScrollSmoothing"])
    k1 = dd(g, 600, y2 + 240, "FMin", k["ReturnValue"], b_def="1.0")
    step = dd(g, 780, y2 + 180, "Multiply_DoubleDouble", rem["ScrollRemaining"], k1["ReturnValue"])
    left_s = dd(g, 960, y2 + 160, "Subtract_DoubleDouble", rem["ScrollRemaining"], step["ReturnValue"])
    s_rem = g.set(1000, y2, "ScrollRemaining", DOUBLE); g.link(left_s["ReturnValue"], s_rem["ScrollRemaining"])
    go = g.call(1240, y2, None, "MoveCamera", [("Forward", DOUBLE, {"default": "0.0"}), ("Side", DOUBLE, {"default": "0.0"})], self_type=SELF)
    g.link(step["ReturnValue"], go["Forward"])
    g.chain(br["else"], s_rem["execute"], s_rem["then"], go["execute"])

    # ------------------------------------------------------------ MoveCamera
    y3 = 2880
    g.comment("MoveCamera: mueve la camara por la ladera (Forward = subir/bajar, Side = lateral).\\n"
              "Limitada entre CameraMinX/CameraMaxX y SideLimit; la altura se mantiene a CameraHeight sobre el suelo que mira (traza vertical).", -40, y3 - 120, 3420, 1180)
    mv = g.custom_event(0, y3, "MoveCamera", [("Forward", DOUBLE), ("Side", DOUBLE)])
    cam_m = g.get(0, y3 + 220, "FixedCamera", OBJ(ACTOR))
    here = actor_fn(g, 200, y3 + 220, "K2_GetActorLocation", cam_m["FixedCamera"], outputs=[("ReturnValue", VEC)], pure=True)
    hv = break_vector(g, 400, y3 + 220, here["ReturnValue"])
    want_x = dd(g, 600, y3 + 140, "Add_DoubleDouble", hv["X"], mv["Forward"])
    lo = g.get(600, y3 + 260, "CameraMinX", DOUBLE); hi = g.get(600, y3 + 340, "CameraMaxX", DOUBLE)
    cx = g.math(820, y3 + 180, "FClamp", [("Value", DOUBLE, {"default": "0.0"}), ("Min", DOUBLE, {"default": "0.0"}), ("Max", DOUBLE, {"default": "0.0"})], DOUBLE)
    g.link(want_x["ReturnValue"], cx["Value"]); g.link(lo["CameraMinX"], cx["Min"]); g.link(hi["CameraMaxX"], cx["Max"])
    dx = dd(g, 1020, y3 + 180, "Subtract_DoubleDouble", cx["ReturnValue"], hv["X"])
    want_y = dd(g, 600, y3 + 420, "Add_DoubleDouble", hv["Y"], mv["Side"])
    y_mid = g.get(600, y3 + 520, "CameraStartY", DOUBLE); y_lim = g.get(600, y3 + 600, "SideLimit", DOUBLE)
    y_lo = dd(g, 820, y3 + 520, "Subtract_DoubleDouble", y_mid["CameraStartY"], y_lim["SideLimit"])
    y_hi = dd(g, 820, y3 + 620, "Add_DoubleDouble", y_mid["CameraStartY"], y_lim["SideLimit"])
    cy = g.math(1020, y3 + 440, "FClamp", [("Value", DOUBLE, {"default": "0.0"}), ("Min", DOUBLE, {"default": "0.0"}), ("Max", DOUBLE, {"default": "0.0"})], DOUBLE)
    g.link(want_y["ReturnValue"], cy["Value"]); g.link(y_lo["ReturnValue"], cy["Min"]); g.link(y_hi["ReturnValue"], cy["Max"])
    dy = dd(g, 1220, y3 + 440, "Subtract_DoubleDouble", cy["ReturnValue"], hv["Y"])
    # Height: same CameraHeight above the ground it looks at; if the trace misses, follow CameraSlopeFactor.
    look = g.get(1220, y3 + 700, "LookAhead", DOUBLE)
    ahead = dd(g, 1220, y3 + 600, "Add_DoubleDouble", cx["ReturnValue"], look["LookAhead"])
    tr, ground = ground_trace(g, 1420, y3 + 560, ahead["ReturnValue"], cy["ReturnValue"])
    height = g.get(2120, y3 + 860, "CameraHeight", DOUBLE)
    want_z = dd(g, 2340, y3 + 760, "Add_DoubleDouble", ground, height["CameraHeight"])
    dz_ground = dd(g, 2540, y3 + 760, "Subtract_DoubleDouble", want_z["ReturnValue"], hv["Z"])
    slope = g.get(2340, y3 + 400, "CameraSlopeFactor", DOUBLE)
    dz_slope = dd(g, 2540, y3 + 400, "Multiply_DoubleDouble", dx["ReturnValue"], slope["CameraSlopeFactor"])
    dz = g.math(2740, y3 + 560, "SelectFloat", [("A", DOUBLE, {"default": "0.0"}), ("B", DOUBLE, {"default": "0.0"}), ("bPickA", BOOL, {"default": "false"})], DOUBLE)
    g.link(dz_ground["ReturnValue"], dz["A"]); g.link(dz_slope["ReturnValue"], dz["B"]); g.link(tr["ReturnValue"], dz["bPickA"])
    delta = g.math(2940, y3 + 220, "MakeVector", [("X", DOUBLE, {"default": "0.0"}), ("Y", DOUBLE, {"default": "0.0"}), ("Z", DOUBLE, {"default": "0.0"})], VEC)
    g.link(dx["ReturnValue"], delta["X"]); g.link(dy["ReturnValue"], delta["Y"]); g.link(dz["ReturnValue"], delta["Z"])
    offs = actor_fn(g, 3140, y3, "K2_AddActorWorldOffset", cam_m["FixedCamera"],
                    [("DeltaLocation", VEC, {"default": "0, 0, 0"}), ("bSweep", BOOL, {"default": "false"}), ("bTeleport", BOOL, {"default": "true"})],
                    [("SweepHitResult", STRUCT(HIT))])
    g.link(delta["ReturnValue"], offs["DeltaLocation"])
    g.chain(mv["then"], tr["execute"], tr["then"], offs["execute"])

    # ------------------------------------------------------------ Input
    y4 = 4120
    g.comment("Input: arrastrar con el raton mueve la camara (solo mientras se mantiene pulsado);\\n"
              "la rueda acumula desplazamiento por la ladera, que el Tick aplica suavizado.", -40, y4 - 120, 2340, 1080)
    drag = input_action(g, 0, y4, "IA_DragCamera", BOOL)
    s_on = g.set(300, y4, "bDragging", BOOL, default="true")
    s_off = g.set(300, y4 + 160, "bDragging", BOOL, default="false")
    g.link(drag["Started"], s_on["execute"]); g.link(drag["Completed"], s_off["execute"])
    delta_in = input_action(g, 0, y4 + 320, "IA_MouseDelta", VEC)
    dragging = g.get(240, y4 + 480, "bDragging", BOOL); intro = g.get(240, y4 + 560, "bIntroPlaying", BOOL)
    free = g.math(440, y4 + 560, "Not_PreBool", [("A", BOOL, {"default": "false"})], BOOL); g.link(intro["bIntroPlaying"], free["A"])
    can = g.math(620, y4 + 500, "BooleanAND", [("A", BOOL, {"default": "false"}), ("B", BOOL, {"default": "false"})], BOOL)
    g.link(dragging["bDragging"], can["A"]); g.link(free["ReturnValue"], can["B"])
    br_drag = g.branch(820, y4 + 320); g.link(can["ReturnValue"], br_drag["Condition"])
    mouse = break_vector(g, 300, y4 + 700, delta_in["ActionValue"])
    sens = g.get(500, y4 + 800, "DragSensitivity", DOUBLE)
    # Grab-and-drag: mouse up moves the view down the slope, mouse right moves it left.
    fwd = g.math(820, y4 + 700, "Multiply_DoubleDouble", [("A", DOUBLE, {"default": "0.0"}), ("B", DOUBLE, {"default": "-1.0"})], DOUBLE)
    side = g.math(820, y4 + 820, "Multiply_DoubleDouble", [("A", DOUBLE, {"default": "0.0"}), ("B", DOUBLE, {"default": "-1.0"})], DOUBLE)
    f_s = dd(g, 640, y4 + 700, "Multiply_DoubleDouble", mouse["Y"], sens["DragSensitivity"])
    s_s = dd(g, 640, y4 + 820, "Multiply_DoubleDouble", mouse["X"], sens["DragSensitivity"])
    g.link(f_s["ReturnValue"], fwd["A"]); g.link(s_s["ReturnValue"], side["A"])
    go_drag = g.call(1060, y4 + 320, None, "MoveCamera", [("Forward", DOUBLE, {"default": "0.0"}), ("Side", DOUBLE, {"default": "0.0"})], self_type=SELF)
    g.link(fwd["ReturnValue"], go_drag["Forward"]); g.link(side["ReturnValue"], go_drag["Side"])
    g.chain(delta_in["Triggered"], br_drag["execute"], br_drag["then"], go_drag["execute"])
    # wheel
    wheel = input_action(g, 1300, y4, "IA_MapScroll", DOUBLE)
    playing_w = g.get(1300, y4 + 220, "bIntroPlaying", BOOL)
    br_w = g.branch(1560, y4); g.link(playing_w["bIntroPlaying"], br_w["Condition"])
    wstep = g.get(1560, y4 + 220, "WheelStep", DOUBLE)
    add = dd(g, 1760, y4 + 200, "Multiply_DoubleDouble", wheel["ActionValue"], wstep["WheelStep"])
    rem_w = g.get(1760, y4 + 320, "ScrollRemaining", DOUBLE)
    tot = dd(g, 1960, y4 + 240, "Add_DoubleDouble", rem_w["ScrollRemaining"], add["ReturnValue"])
    s_w = g.set(1960, y4, "ScrollRemaining", DOUBLE); g.link(tot["ReturnValue"], s_w["ScrollRemaining"])
    g.chain(wheel["Triggered"], br_w["execute"], br_w["else"], s_w["execute"])
    return g

if __name__ == "__main__":
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "Graphs")
    os.makedirs(out, exist_ok=True)
    for name, fn in (("BP_MapTrail", trail_graph), ("BP_MountainMapManager", manager_graph), ("BP_MapNode_Dolmen", dolmen_graph),
                     ("Character_Map", character_map_graph)):
        g = fn()
        with open(os.path.join(out, name + ".t3d"), "w", encoding="utf-8", newline="\r\n") as fh: fh.write(g.text())
        print(name, len(g.nodes), "nodes")
