"""Import KayKit Forest Nature meshes."""

import os
import glob
import unreal

AT = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary

FOREST_ROOT = r"d:\Agent-workspace\xiaoma-logic\downloads\KayKit\Forest_Nature"


def find_gltf(name: str):
    hits = glob.glob(os.path.join(FOREST_ROOT, "**", f"{name}.gltf"), recursive=True)
    return hits[0] if hits else None


def import_static_mesh(src_path: str, dest_pkg: str, dest_name: str):
    full = f"{dest_pkg}/{dest_name}"
    if EAL.does_asset_exist(full):
        return full
    task = unreal.AssetImportTask()
    task.filename = src_path
    task.destination_path = dest_pkg
    task.destination_name = dest_name
    task.replace_existing = True
    task.automated = True
    task.save = True
    AT.import_asset_tasks([task])
    unreal.log(f"Imported KayKit SM: {full}")
    return full


def main():
    nature_names = [
        "Grass_1_A_Color1", "Grass_1_B_Color1", "Grass_1_C_Color1", "Grass_1_D_Color1",
        "Grass_2_A_Color1", "Grass_2_B_Color1", "Grass_2_C_Color1", "Grass_2_D_Color1",
        "Bush_1_A_Color1", "Bush_1_B_Color1", "Bush_2_A_Color1", "Bush_2_B_Color1",
        "Bush_3_A_Color1", "Bush_4_A_Color1",
        "Rock_1_A_Color1", "Rock_1_B_Color1", "Rock_1_C_Color1", "Rock_1_D_Color1",
        "Tree_1_A_Color1", "Tree_2_A_Color1", "Tree_3_A_Color1", "Tree_4_A_Color1",
    ]
    for name in nature_names:
        p = find_gltf(name)
        if p:
            import_static_mesh(p, "/Game/KayKit/Nature", name)
        else:
            unreal.log_warning(f"KayKit nature gltf not found: {name}")


if __name__ == "__main__":
    main()
