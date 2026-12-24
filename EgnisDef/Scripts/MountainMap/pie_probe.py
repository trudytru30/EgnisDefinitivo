"""Debug helper: run in the editor console BEFORE starting PIE. For 90 s it logs every 4 s the map node
progress, impossible nodes and non-locked trails of the running PIE world ([MapProbe] lines in the output log)."""
import unreal

def probe():
    world = unreal.EditorLevelLibrary.get_game_world()
    if not world:
        return
    actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
    mgr = [a for a in actors if a.get_class().get_name().startswith("BP_MountainMapManager")]
    if mgr:
        unreal.log("[MapProbe] impossible=%d reachable=%d" % (len(mgr[0].get_editor_property("ImpossibleNodes")),
                                                              len(mgr[0].get_editor_property("ReachableNodes"))))
    for a in actors:
        if a.get_class().get_name().startswith("BP_MapTrail"):
            s = a.get_editor_property("TrailState")
            if s > 0:
                unreal.log("[MapProbe] trail %s -> %s state %s" % (a.get_editor_property("FromNode"), a.get_editor_property("ToNode"), s))

_state = {"t": 0.0, "next": 4.0}
def _tick(dt):
    _state["t"] += dt
    if _state["t"] >= _state["next"]:
        _state["next"] += 4.0
        probe()
    if _state["t"] > 90:
        unreal.unregister_slate_post_tick_callback(_handle)
_handle = unreal.register_slate_post_tick_callback(_tick)
