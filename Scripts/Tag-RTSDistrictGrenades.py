import unreal


MAP = "/Game/Maps/RTS_District"
TAG = "RTSGrenadeStress"


levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
if not levels.load_level(MAP):
    raise RuntimeError(f"Could not load {MAP}")
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
starts = [actor for actor in actors.get_all_level_actors()
          if actor.actor_has_tag("RTSSoldierStart")]
if len(starts) != 1:
    raise RuntimeError("The district should have exactly one soldier start.")
tags = list(starts[0].get_editor_property("tags"))
if TAG not in tags:
    starts[0].set_editor_property("tags", tags + [TAG])
    if not levels.save_current_level():
        raise RuntimeError(f"Could not save {MAP}")
unreal.log(f"{MAP} has the grenade stress preset.")
