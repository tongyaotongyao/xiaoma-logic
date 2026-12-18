"""Import Spring from the generated GLB, or validate existing packages with -SpringValidateOnly."""
from pathlib import Path

import unreal


CLIPS = ("Idle", "Walking_A", "Running_A", "Jump_Idle", "Interact",
         "Spellcast_Summon", "Hit_A", "Cheer")
DESTINATION = "/Game/Characters/Spring"
SOURCE = (Path(__file__).resolve().parents[1] / "Content" / "ImportSource"
          / "Characters" / "Spring" / "Spring.glb")


def import_spring():
    if not SOURCE.is_file():
        raise FileNotFoundError(SOURCE)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(SOURCE))
    task.set_editor_property("destination_path", DESTINATION)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])


def validate_spring():
    library = unreal.EditorAssetLibrary
    mesh = library.load_asset(f"{DESTINATION}/Spring.Spring")
    if not isinstance(mesh, unreal.SkeletalMesh):
        raise RuntimeError("Spring skeletal mesh was not imported")
    skeleton = mesh.get_editor_property("skeleton")
    if not skeleton:
        raise RuntimeError("Spring mesh has no skeleton")
    preview = unreal.SkeletalMeshComponent()
    preview.set_skeletal_mesh_asset(mesh)
    for choices in (("hand_r", "hand.r"), ("foot_l", "foot.l"), ("toes_l", "toes.l")):
        bone = next((name for name in choices if preview.get_bone_index(name) >= 0), None)
        if not bone:
            raise RuntimeError(f"Spring skeleton is missing {choices}")
        unreal.log(f"Spring reference bone {bone}, index {preview.get_bone_index(bone)}")
    for name in CLIPS:
        clip = library.load_asset(f"{DESTINATION}/{name}.{name}")
        if not isinstance(clip, unreal.AnimSequence) or clip.get_play_length() <= 0:
            raise RuntimeError(f"Missing or empty animation {name}")
        if clip.get_editor_property("skeleton") != skeleton:
            raise RuntimeError(f"{name} uses a different skeleton")
        unreal.log(f"Spring animation {name}, {clip.get_play_length():.3f}s")
    unreal.log(f"Validated {mesh.get_path_name()} and {len(CLIPS)} compatible animation clips")


if __name__ == "__main__":
    if "-springvalidateonly" not in unreal.SystemLibrary.get_command_line().lower().split():
        import_spring()
    validate_spring()
