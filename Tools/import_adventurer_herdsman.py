"""Import the protagonist or reimport the hand shape with -AdventurerHandsReimport."""
from pathlib import Path
import runpy

import unreal


CLIPS = runpy.run_path(str(Path(__file__).with_name("import_spring_herdsman.py")))["CLIPS"]
DESTINATION = "/Game/Characters/Adventurer"
SOURCE = (Path(__file__).resolve().parents[1] / "Content/ImportSource"
          / "Characters/Adventurer/Adventurer.glb")
AUTHORED_LENGTHS = {
    "Idle": 2.4, "Walking_A": 1., "Running_A": .7, "Jump_Idle": 1.2,
    "Interact": 52 / 60, "Spellcast_Summon": 74 / 60, "Hit_A": .75, "Cheer": 1.2,
}


def main():
    library = unreal.EditorAssetLibrary
    flags = unreal.SystemLibrary.get_command_line().lower().split()
    reimport_hands = "-adventurerhandsreimport" in flags
    if "-adventurervalidateonly" not in flags:
        if not SOURCE.is_file():
            raise FileNotFoundError(SOURCE)
        if library.does_asset_exist(f"{DESTINATION}/Adventurer") and not reimport_hands:
            raise RuntimeError("Move the existing Adventurer asset folder aside before importing. "
                               "Interchange reimports only the mesh when the destination already exists.")
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", str(SOURCE))
        task.set_editor_property("destination_path", DESTINATION)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    mesh = library.load_asset(f"{DESTINATION}/Adventurer.Adventurer")
    if not isinstance(mesh, unreal.SkeletalMesh):
        raise RuntimeError("Adventurer did not import as a skeletal mesh")
    skeleton = mesh.get_editor_property("skeleton")
    if not skeleton:
        raise RuntimeError("Adventurer did not import with a skeleton")
    component = unreal.SkeletalMeshComponent()
    component.set_skeletal_mesh_asset(mesh)
    for name in ("hand_r", "foot_l", "toes_l"):
        if component.get_bone_index(name) < 0:
            raise RuntimeError(f"Missing Adventurer bone {name}")
    materials = mesh.get_editor_property("materials")
    if len(materials) != 1 or not materials[0].material_interface:
        raise RuntimeError("Adventurer's original PBR material did not import")
    for name in CLIPS:
        clip = library.load_asset(f"{DESTINATION}/{name}.{name}")
        if (not isinstance(clip, unreal.AnimSequence)
                or clip.get_editor_property("skeleton") != skeleton
                or abs(clip.get_play_length() - AUTHORED_LENGTHS[name]) > .018):
            raise RuntimeError(f"Missing or incompatible Adventurer clip {name}")
        unreal.log(f"ADVENTURER_CLIP {name} {clip.get_play_length():.3f}s")
    unreal.log(f"ADVENTURER_IMPORT_OK {mesh.get_path_name()}")


if __name__ == "__main__":
    main()
