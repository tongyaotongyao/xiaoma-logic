"""导入 KayKit Forest Nature（纯 3D 无 Alpha 风格化草簇/灌木/圆石/树）与 KayKit Adventurers（Ranger 角色与动画）。"""

import os
import glob
import unreal

AT = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary

FOREST_ROOT = r"d:\Agent-workspace\xiaoma-logic\downloads\KayKit\Forest_Nature"
ADV_ROOT = r"d:\Agent-workspace\xiaoma-logic\downloads\KayKit\Adventurers\KayKit_Adventurers_2.0_FREE"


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

    # 导入 KayKit Ranger 骨骼角色与基础动画
    ranger_fbx = os.path.join(ADV_ROOT, "Characters", "fbx", "Ranger.fbx")
    if os.path.exists(ranger_fbx) and not EAL.does_asset_exist("/Game/KayKit/Characters/Ranger"):
        opts = unreal.FbxImportUI()
        opts.import_mesh = True
        opts.import_as_skeletal = True
        opts.import_animations = True
        opts.import_materials = True
        opts.import_textures = True
        task = unreal.AssetImportTask()
        task.filename = ranger_fbx
        task.destination_path = "/Game/KayKit/Characters"
        task.destination_name = "Ranger"
        task.replace_existing = True
        task.automated = True
        task.save = True
        task.options = opts
        AT.import_asset_tasks([task])
        unreal.log("Imported KayKit Ranger SK")

    anim_fbx = glob.glob(os.path.join(ADV_ROOT, "Animations", "**", "*Medium*General*.fbx"), recursive=True)
    if not anim_fbx:
        anim_fbx = glob.glob(os.path.join(ADV_ROOT, "Animations", "**", "*.fbx"), recursive=True)
    skel = unreal.load_asset("/Game/KayKit/Characters/Ranger_Skeleton")
    if anim_fbx and skel:
        for af in anim_fbx[:2]:
            aname = os.path.splitext(os.path.basename(af))[0]
            opts = unreal.FbxImportUI()
            opts.import_mesh = False
            opts.import_as_skeletal = True
            opts.import_animations = True
            opts.skeleton = skel
            task = unreal.AssetImportTask()
            task.filename = af
            task.destination_path = "/Game/KayKit/Characters/Anims"
            task.destination_name = aname
            task.replace_existing = True
            task.automated = True
            task.save = True
            task.options = opts
            AT.import_asset_tasks([task])
            unreal.log(f"Imported KayKit Anim pack: {aname}")


if __name__ == "__main__":
    main()
