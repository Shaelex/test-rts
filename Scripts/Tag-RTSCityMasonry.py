import unreal


MAP = "/Game/Maps/RTS_City"
SHELL_LABELS = {"Kamienica", "Budynek usługowy"}
DETAIL_LABELS = {"Wejście", "Okno od ulicy", "Okno boczne"}
MASONRY_MATERIALS = ("M_Sandstone", "M_Brick")


def enable_instancing_materials():
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    for name in MASONRY_MATERIALS:
        material = assets.load_asset(f"/Game/Art/CityPrototype/{name}")
        if not material:
            raise RuntimeError(f"Missing material {name}")
        if not material.get_editor_property("used_with_instanced_static_meshes"):
            material.set_editor_property("used_with_instanced_static_meshes", True)
            unreal.MaterialEditingLibrary.recompile_material(material)
            if not assets.save_loaded_asset(material):
                raise RuntimeError(f"Could not save {name}")


def tag_masonry(actors, shell_labels=SHELL_LABELS):
    enable_instancing_materials()
    level_actors = actors.get_all_level_actors()
    shells = {actor.get_actor_label(): actor for actor in level_actors
              if actor.get_actor_label() in shell_labels}
    if set(shells) != shell_labels:
        raise RuntimeError(f"Missing city buildings: {sorted(shell_labels - set(shells))}")

    for shell in shells.values():
        existing_tags = list(shell.get_editor_property("tags"))
        if "RTSMasonryShell" not in existing_tags:
            shell.set_editor_property("tags", existing_tags + ["RTSMasonryShell"])
        details = [actor for actor in level_actors if actor.get_folder_path() == shell.get_folder_path()]
        roof = next(actor for actor in details if actor.get_actor_label() == "Dach")
        roof_tags = list(roof.get_editor_property("tags"))
        if "RTSMasonryRoof" not in roof_tags:
            roof.set_editor_property("tags", roof_tags + ["RTSMasonryRoof"])
        attach(roof, shell)
        for detail in details:
            if detail.get_actor_label() in DETAIL_LABELS:
                tags = list(detail.get_editor_property("tags"))
                if "RTSMasonryOpening" not in tags:
                    detail.set_editor_property("tags", tags + ["RTSMasonryOpening"])
                attach(detail, shell)
            elif detail.get_actor_label() == "Nadbudówka":
                attach(detail, roof)


def attach(actor, parent):
    if actor.get_attach_parent_actor() != parent:
        actor.attach_to_actor(parent, "", unreal.AttachmentRule.KEEP_WORLD,
                              unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD,
                              weld_simulated_bodies=False)


if __name__ == "__main__":
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not levels.load_level(MAP):
        raise RuntimeError(f"Could not load {MAP}")
    tag_masonry(unreal.get_editor_subsystem(unreal.EditorActorSubsystem))
    if not levels.save_current_level():
        raise RuntimeError(f"Could not save {MAP}")
    unreal.log("Saved the masonry tags and facade attachments.")
