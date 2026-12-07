"""导入 Quaternius Farm Buildings 与 Medieval Village / Fantasy Props 牧场道具到 /Game/FarmVillage/，并测量尺寸。"""

import os
import glob
import unreal

AT = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary

FARM_ROOT = r"d:\Agent-workspace\xiaoma-logic\downloads\Quaternius\Farm_Buildings"
MV_ROOT = r"d:\Agent-workspace\xiaoma-logic\downloads\Quaternius\Medieval_Village"
FP_ROOT = r"d:\Agent-workspace\xiaoma-logic\downloads\Quaternius\Fantasy_Props_MegaKit"


def find_file(root: str, filename: str):
    hits = glob.glob(os.path.join(root, "**", filename), recursive=True)
    return hits[0] if hits else None


def import_mesh(src_path: str, dest_name: str, is_fbx: bool = False):
    full = f"/Game/FarmVillage/{dest_name}"
    if EAL.does_asset_exist(full):
        return full
    task = unreal.AssetImportTask()
    task.filename = src_path
    task.destination_path = "/Game/FarmVillage"
    task.destination_name = dest_name
    task.replace_existing = True
    task.automated = True
    task.save = True
    if is_fbx:
        opts = unreal.FbxImportUI()
        opts.import_mesh = True
        opts.import_as_skeletal = False
        opts.import_animations = False
        opts.import_materials = True
        opts.import_textures = True
        task.options = opts
    AT.import_asset_tasks([task])
    unreal.log(f"Imported FarmVillage: {full}")
    return full


def main():
    farm_fbxs = ["Barn.fbx", "SmallBarn.fbx", "Silo.fbx", "Well.fbx", "Fence.fbx", "ChickenCoop.fbx"]
    for fn in farm_fbxs:
        p = find_file(FARM_ROOT, fn)
        if p:
            import_mesh(p, os.path.splitext(fn)[0], is_fbx=True)

    prop_gltfs = [
        ("Barrel.gltf", FP_ROOT),
        ("Barrel_Apples.gltf", FP_ROOT),
        ("Bench.gltf", FP_ROOT),
        ("Bucket_Wooden_1.gltf", FP_ROOT),
        ("FarmCrate_Apple.gltf", FP_ROOT),
        ("FarmCrate_Carrot.gltf", FP_ROOT),
        ("Prop_WoodenFence_Extension1.gltf", MV_ROOT),
        ("Prop_WoodenFence_Single.gltf", MV_ROOT),
    ]
    for fn, root in prop_gltfs:
        p = find_file(root, fn) or find_file(FP_ROOT, fn) or find_file(MV_ROOT, fn)
        if p:
            import_mesh(p, os.path.splitext(fn)[0], is_fbx=False)
        else:
            unreal.log_warning(f"Not found: {fn}")

    # 测量边界尺寸写入 Previews/farm_bounds.txt
    lines = []
    for asset_path in EAL.list_assets("/Game/FarmVillage", recursive=False):
        obj = unreal.load_asset(asset_path)
        if isinstance(obj, unreal.StaticMesh):
            b = obj.get_bounds()
            sz = b.box_extent * 2.0
            mn = b.origin - b.box_extent
            lines.append(f"{asset_path.split('.')[0]} | size=({sz.x:.1f},{sz.y:.1f},{sz.z:.1f}) | min=({mn.x:.1f},{mn.y:.1f},{mn.z:.1f})")
    with open(r"d:\Agent-workspace\xiaoma-logic\Previews\farm_bounds.txt", "w", encoding="utf-8") as f:
        f.write("\n".join(lines))
    unreal.log(f"Measured {len(lines)} FarmVillage meshes")


if __name__ == "__main__":
    main()
