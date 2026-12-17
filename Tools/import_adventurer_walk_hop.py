"""Import and validate only the Adventurer's two hop animations in Unreal 5.5."""
from pathlib import Path

import unreal


DESTINATION = "/Game/Characters/Adventurer"
SOURCE = (Path(__file__).resolve().parents[1] / "Content/ImportSource/Characters"
          / "Adventurer/WalkHopA.glb")
LENGTHS = {"WalkHopA": 28 / 24, "RunHopA": 20 / 24}


def import_animations(source, destination, skeleton):
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    common = pipeline.get_editor_property("common_skeletal_meshes_and_animations_properties")
    common.set_editor_property("import_only_animations", True)
    common.set_editor_property("skeleton", skeleton)
    animation = pipeline.get_editor_property("animation_pipeline")
    animation.set_editor_property("add_curve_metadata_to_skeleton", False)
    animation.set_editor_property("custom_bone_animation_sample_rate", 24)

    params = unreal.ImportAssetParameters()
    params.set_editor_property("is_automated", True)
    params.set_editor_property("replace_existing", False)
    params.set_editor_property("override_pipelines", [unreal.SoftObjectPath(pipeline.get_path_name())])
    manager = unreal.InterchangeManager.get_interchange_manager_scripted()
    data = unreal.InterchangeManager.create_source_data(str(source))
    if not manager.import_asset(destination, data, params):
        raise RuntimeError(f"Interchange import failed: {source}")


def main():
    library = unreal.EditorAssetLibrary
    mesh = library.load_asset(f"{DESTINATION}/Adventurer.Adventurer")
    if not isinstance(mesh, unreal.SkeletalMesh):
        raise RuntimeError("Missing Adventurer skeletal mesh")
    skeleton = mesh.get_editor_property("skeleton")
    if not skeleton:
        raise RuntimeError("Missing Adventurer skeleton")

    validate_only = "-walkhopvalidateonly" in unreal.SystemLibrary.get_command_line().lower().split()
    if not validate_only:
        if not SOURCE.is_file():
            raise FileNotFoundError(SOURCE)
        for name in LENGTHS:
            if library.does_asset_exist(f"{DESTINATION}/{name}"):
                raise RuntimeError(f"{name} already exists. Move both clips out before importing again.")
        import_animations(SOURCE, DESTINATION, skeleton)

    clips = []
    for name, duration in LENGTHS.items():
        clip = library.load_asset(f"{DESTINATION}/{name}.{name}")
        if (not isinstance(clip, unreal.AnimSequence)
                or clip.get_editor_property("skeleton") != skeleton
                or abs(clip.get_play_length() - duration) > .001):
            raise RuntimeError(f"Missing, incompatible, or incorrectly sampled Adventurer clip: {name}")
        unreal.log(f"ADVENTURER_HOP_CLIP {name} {clip.get_play_length():.3f}s {skeleton.get_path_name()}")
        clips.append(clip)

    if not validate_only:
        for clip in clips:
            if not library.save_loaded_asset(clip):
                raise RuntimeError(f"Could not save {clip.get_path_name()}")


if __name__ == "__main__":
    main()
